#ifndef FHVECTORTILEDRAW_H
#define FHVECTORTILEDRAW_H

/*
 * Drawing of a large vector layer (fhlargevector.h) from its display cache: the parts of the tiles that a view needs
 * (fhvec::Cache::Select) are read and prepared by worker threads (decompressed, features hidden that are drawn from
 * memory, converted to the coordinate system of the map, colors from an attribute) and put on the gpu by the thread of
 * the map, a few milliseconds of it per frame, as FHVectorDraw meshes (the same drawing, styles and colors as small
 * layers).
 *  - the meshes stay on the gpu while there is room (GPU_BUDGET); the least recently drawn go first,
 *  - a part that is not ready yet is replaced by the overview of the nearest parent that is, so zooming in shows the
 *    coarse drawing at once and the detail as it comes,
 *  - a mesh made for other colors, another coordinate system or other hidden features is drawn until its replacement
 *    is ready (no flicker when the style or the data changes),
 *  - when features are hidden or shown (editing, saved changes), only the meshes that hold them are made again.
 */

#include "../../../common/defines.h"

#if FF_HAS_VISUAL

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include "fhvectordraw.h"
#include "../maplayerstyle.h"
#include "../../../geospatial/geoprojection.h"
#include "../../../geospatial/geocoordtransform.h"
#include "../../../geospatial/shape/fhlargevector.h"

class FHVectorTileDraw
{
public:
    // the gpu memory of the meshes kept (bytes)
    static constexpr size_t GPU_BUDGET = 384ull * 1024ull * 1024ull;
    // the time per frame for putting meshes on the gpu (s)
    static constexpr double UPLOAD_SECONDS = 0.006;

private:
    // what a mesh was made for, besides its part: colors, coordinate system and hidden features
    struct Variant
    {
        std::string colors;          // attribute, range and gradient (empty: the colors of the style)
        std::string crs;             // the coordinate system of the map
        uint64_t hidden = 0;         // the version of the hidden features
        bool operator==(const Variant & o) const { return colors == o.colors && crs == o.crs && hidden == o.hidden; }
    };
    struct Inputs
    {
        Variant v;
        std::string attribute;
        ColorGradient gradient;
        double vmin = 0.0, vmax = 1.0;
        GeoProjection map;
        GeoProjection data;
        std::string data_wkt;
        bool reproject = false;      // the map has another coordinate system than the data
        std::shared_ptr<const std::unordered_set<int64_t>> hidden;
    };
    struct PartKey
    {
        bool operator()(const fhvec::DrawPart & a, const fhvec::DrawPart & b) const { return a.key < b.key || (a.key == b.key && a.overview < b.overview); }
    };
    struct Entry
    {
        std::unique_ptr<FHVectorDraw> draw;
        Variant v;
        std::vector<int64_t> fids;   // the features in it (to find the meshes that hold a hidden feature)
        uint64_t used = 0;           // the frame it was last drawn
        size_t bytes = 0;
        bool stale = false;          // drawn, but made again (hidden features changed)
    };
    struct Job
    {
        fhvec::DrawPart part;
        std::shared_ptr<const Inputs> in;
    };
    struct Result
    {
        fhvec::DrawPart part;
        std::shared_ptr<const Inputs> in;
        fhvec::TileGeometry tile;
        std::vector<float> values;
        bool ok = false;
    };

    std::shared_ptr<fhvec::LargeVector> m_Data;
    std::map<fhvec::DrawPart,Entry,PartKey> m_Entries;
    uint64_t m_Frame = 0;
    size_t m_Bytes = 0;
    std::shared_ptr<const Inputs> m_In;
    std::shared_ptr<const std::unordered_set<int64_t>> m_HiddenSeen;
    uint64_t m_HiddenVersion = 0;
    std::shared_ptr<const fhvec::Cache> m_CacheSeen;
    std::shared_ptr<GeoCoordTransformer> m_ToData;   // the map to the data (for the view), and what it was made for
    std::string m_ToDataKey;

    // the workers
    std::mutex m_Mutex;
    std::condition_variable m_Cv;
    std::deque<Job> m_Queue;
    std::set<fhvec::DrawPart,PartKey> m_InFlight;
    std::deque<Result> m_Results;
    std::vector<std::thread> m_Threads;
    bool m_Stop = false;

    // a part made ready for the gpu (on a worker)
    static Result Prepare(const fhvec::Cache & cache, const fhvec::Source * src, const Job & job, std::map<std::string,std::shared_ptr<GeoCoordTransformer>> & transformers)
    {
        Result r;
        r.part = job.part;
        r.in = job.in;
        if(!cache.Read(job.part,r.tile)) return r;
        fhvec::TileGeometry & t = r.tile;
        const Inputs & in = *job.in;
        //(features drawn from memory are left out)
        if(in.hidden && !in.hidden->empty())
        {
            std::vector<char> keep(t.fids.size(),1);
            bool any = false;
            for(size_t i = 0; i < t.fids.size(); i++)
            {
                if(in.hidden->count(t.fids[i])) { keep[i] = 0; any = true; }
            }
            if(any) Filter(t,keep);
        }
        //(the coordinate system of the map)
        if(in.reproject)
        {
            std::string key = in.data_wkt + "|" + in.v.crs;
            std::shared_ptr<GeoCoordTransformer> & tr = transformers[key];
            if(!tr) tr = GeoCoordTransformer::GetCoordTransformerSP(in.data,in.map);
            if(tr && !tr->IsGeneric()) Reproject(t,*tr);
        }
        //(colors from an attribute: the values of the features of this part)
        if(!in.attribute.empty() && src != nullptr) src->Values(in.attribute,t.fids,r.values);
        r.ok = true;
        return r;
    }

    // keeps the features with keep[i] (by their index in the arrays)
    static void Filter(fhvec::TileGeometry & t, const std::vector<char> & keep)
    {
        auto pairs = [&](std::vector<float> & x, std::vector<float> & y, std::vector<int> & idx, size_t step)
        {
            size_t o = 0;
            for(size_t i = 0; i + step <= x.size() && i + step <= idx.size(); i += step)
            {
                int f = idx[i];
                if(f < 0 || (size_t)(f) >= keep.size() || !keep[(size_t)(f)]) continue;
                for(size_t k = 0; k < step; k++)
                {
                    x[o + k] = x[i + k];
                    y[o + k] = y[i + k];
                    idx[o + k] = idx[i + k];
                }
                o += step;
            }
            x.resize(o);
            y.resize(o);
            idx.resize(o);
        };
        GLGeometryList & g = t.g;
        pairs(g.Line_Lines_x,g.Line_Lines_y,g.Line_Lines_index,2);
        pairs(g.Polygon_Lines_x,g.Polygon_Lines_y,g.Polygon_Lines_index,2);
        pairs(g.Polygon_Triangles_x,g.Polygon_Triangles_y,g.Polygon_Triangles_index,3);
        pairs(g.PointPoint_x,g.PointPoint_y,t.point_index,1);
    }

    // to the coordinate system of the map: absolute coordinates in double, then relative to a new origin
    static void Reproject(fhvec::TileGeometry & t, GeoCoordTransformer & tr)
    {
        double ox = t.ox, oy = t.oy;
        double nx = ox, ny = oy;
        tr.Transform(1,&nx,&ny);
        if(!std::isfinite(nx) || !std::isfinite(ny)) { nx = 0.0; ny = 0.0; }
        std::vector<double> x, y;
        auto one = [&](std::vector<float> & fx, std::vector<float> & fy)
        {
            size_t n = std::min(fx.size(),fy.size());
            if(n == 0) return;
            x.resize(n);
            y.resize(n);
            for(size_t i = 0; i < n; i++) { x[i] = ox + (double)(fx[i]); y[i] = oy + (double)(fy[i]); }
            tr.Transform((int)(n),x.data(),y.data());
            for(size_t i = 0; i < n; i++) { fx[i] = (float)(x[i] - nx); fy[i] = (float)(y[i] - ny); }
        };
        GLGeometryList & g = t.g;
        one(g.Line_Lines_x,g.Line_Lines_y);
        one(g.Polygon_Lines_x,g.Polygon_Lines_y);
        one(g.Polygon_Triangles_x,g.Polygon_Triangles_y);
        one(g.PointPoint_x,g.PointPoint_y);
        t.ox = nx;
        t.oy = ny;
    }

    void Worker()
    {
        std::map<std::string,std::shared_ptr<GeoCoordTransformer>> transformers;
        for(;;)
        {
            Job job;
            {
                std::unique_lock<std::mutex> l(m_Mutex);
                m_Cv.wait(l,[this]{ return m_Stop || !m_Queue.empty(); });
                if(m_Stop) return;
                job = m_Queue.front();
                m_Queue.pop_front();
                m_InFlight.insert(job.part);
            }
            std::shared_ptr<const fhvec::Cache> cache = m_Data->GetCache();
            std::shared_ptr<fhvec::Source> src = m_Data->GetSource();
            Result r;
            if(cache)
            {
                try { r = Prepare(*cache,src.get(),job,transformers); }
                catch(...) { r = Result(); r.part = job.part; r.in = job.in; }
            }
            std::lock_guard<std::mutex> l(m_Mutex);
            m_InFlight.erase(job.part);
            m_Results.push_back(std::move(r));
        }
    }

    // the current inputs (a new object when anything changed: older meshes are made again)
    std::shared_ptr<const Inputs> CurrentInputs(MapLayerStyle & st, const GeoProjection & map)
    {
        auto in = std::make_shared<Inputs>();
        std::shared_ptr<fhvec::Source> src = m_Data->GetSource();
        in->data_wkt = src? src->GetInfo().wkt : std::string();
        in->data = GeoProjection::FromString(in->data_wkt);
        in->map = map;
        in->v.crs = in->map.GetWKT();
        in->reproject = !in->data_wkt.empty() && !in->v.crs.empty() && !in->map.IsGeneric() && !in->data.IsGeneric() && !in->map.IsEqualTo(in->data);
        in->hidden = m_Data->Hidden();
        in->v.hidden = m_Data->HiddenVersion();
        const std::string & attr = st.m_FillStyle.m_AttributeName;
        if(!attr.empty() && src && src->FieldIndex(attr) >= 0)
        {
            double vmin = st.m_FillStyle.m_Range.GetMin(), vmax = st.m_FillStyle.m_Range.GetMax();
            bool known = vmax > vmin;
            if(!known)
            {
                //(no range set: the range of the data, known after a moment)
                double a, b;
                if(m_Data->AttributeRange(attr,a,b)) { vmin = a; vmax = b > a? b : a + 1.0; known = true; }
            }
            if(known)
            {
                in->attribute = attr;
                in->gradient = st.m_FillStyle.m_ColorGradient1;
                in->vmin = vmin;
                in->vmax = vmax;
                in->v.colors = attr + "|" + std::to_string(vmin) + "|" + std::to_string(vmax);
                for(size_t k = 0; k < in->gradient.m_Gradient_Stops.size(); k++)
                {
                    const ColorF & c = in->gradient.m_Gradient_Colors[k];
                    in->v.colors += "|" + std::to_string(in->gradient.m_Gradient_Stops[k]) + "," + std::to_string(c.r) + "," + std::to_string(c.g) + "," + std::to_string(c.b) + "," + std::to_string(c.a);
                }
            }
        }
        if(m_In && m_In->v == in->v) return m_In;
        return in;
    }

    // the meshes that hold features whose hiding changed are made again
    void MarkHiddenChanges()
    {
        std::shared_ptr<const std::unordered_set<int64_t>> h = m_Data->Hidden();
        if(m_Data->HiddenVersion() == m_HiddenVersion) return;
        std::unordered_set<int64_t> diff;
        if(m_HiddenSeen) for(int64_t f : *m_HiddenSeen) if(!h->count(f)) diff.insert(f);
        for(int64_t f : *h) if(!m_HiddenSeen || !m_HiddenSeen->count(f)) diff.insert(f);
        for(auto & kv : m_Entries)
        {
            Entry & e = kv.second;
            bool touched = false;
            for(int64_t f : e.fids) if(diff.count(f)) { touched = true; break; }
            if(touched) e.stale = true;
            else e.v.hidden = m_Data->HiddenVersion();     // (nothing of it changed: it is still current)
        }
        m_HiddenSeen = h;
        m_HiddenVersion = m_Data->HiddenVersion();
    }

    void Evict()
    {
        while(m_Bytes > GPU_BUDGET)
        {
            auto oldest = m_Entries.end();
            for(auto it = m_Entries.begin(); it != m_Entries.end(); ++it)
            {
                if(it->second.used == m_Frame) continue;
                if(oldest == m_Entries.end() || it->second.used < oldest->second.used) oldest = it;
            }
            if(oldest == m_Entries.end()) return;
            m_Bytes -= std::min(m_Bytes,oldest->second.bytes);
            m_Entries.erase(oldest);
        }
    }

public:
    explicit FHVectorTileDraw(std::shared_ptr<fhvec::LargeVector> data) : m_Data(std::move(data))
    {
        int n = (int)(std::max(1u,std::min(4u,std::thread::hardware_concurrency() / 2)));
        for(int i = 0; i < n; i++) m_Threads.emplace_back([this]{ Worker(); });
    }
    FHVectorTileDraw(const FHVectorTileDraw &) = delete;
    FHVectorTileDraw & operator=(const FHVectorTileDraw &) = delete;
    ~FHVectorTileDraw()
    {
        {
            std::lock_guard<std::mutex> l(m_Mutex);
            m_Stop = true;
            m_Queue.clear();
        }
        m_Cv.notify_all();
        for(std::thread & t : m_Threads) t.join();
    }

    // parts still being read for the last view
    bool Loading()
    {
        std::lock_guard<std::mutex> l(m_Mutex);
        return !m_Queue.empty() || !m_InFlight.empty() || !m_Results.empty();
    }

    // draws a view (view: the extent of the map in its coordinate system, pixels: the width of the target)
    void Draw(std::shared_ptr<GLMSAARenderTarget> target, const BoundingBox & view, MapLayerStyle & st, const GeoProjection & map)
    {
        std::shared_ptr<const fhvec::Cache> cache = m_Data->GetCache();
        if(!cache || !target) return;
        m_Frame++;
        //(a new cache (built again): its parts are other parts)
        if(cache != m_CacheSeen)
        {
            m_Entries.clear();
            m_Bytes = 0;
            m_CacheSeen = cache;
            std::lock_guard<std::mutex> l(m_Mutex);
            m_Queue.clear();
            m_Results.clear();
        }
        MarkHiddenChanges();
        m_In = CurrentInputs(st,map);

        //(the meshes that the workers finished, for a few milliseconds)
        auto t0 = std::chrono::steady_clock::now();
        for(;;)
        {
            Result r;
            {
                std::lock_guard<std::mutex> l(m_Mutex);
                if(m_Results.empty()) break;
                r = std::move(m_Results.front());
                m_Results.pop_front();
            }
            if(!r.ok || !(r.in->v == m_In->v)) continue;
            Entry & e = m_Entries[r.part];
            m_Bytes -= std::min(m_Bytes,e.bytes);
            e.draw = std::make_unique<FHVectorDraw>();
            e.draw->BuildAt(r.tile.g,r.tile.ox,r.tile.oy,r.values.empty()? nullptr : &r.values,&r.in->gradient,r.in->vmin,r.in->vmax);
            e.v = r.in->v;
            e.fids = std::move(r.tile.fids);
            e.bytes = e.draw->GpuBytes() + e.fids.size() * sizeof(int64_t);
            e.stale = false;
            e.used = m_Frame;
            m_Bytes += e.bytes;
            if(std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() > UPLOAD_SECONDS) break;
        }

        //(the parts of the view, in the coordinates of the data)
        BoundingBox vd = view;
        if(m_In->reproject)
        {
            std::string key = m_In->v.crs + "|" + m_In->data_wkt;
            if(key != m_ToDataKey)
            {
                m_ToData = GeoCoordTransformer::GetCoordTransformerSP(m_In->map,m_In->data);
                m_ToDataKey = key;
            }
            if(m_ToData) vd = m_ToData->Transform(view);
        }
        fhvec::Box box(vd.GetMinX(),vd.GetMinY(),vd.GetMaxX(),vd.GetMaxY());
        double upp = box.Width() / std::max(1,target->GetWidth());
        std::vector<fhvec::DrawPart> parts;
        cache->Select(box,upp,parts);

        //(what is missing is asked for, coarse parts first; the rest of the queue is dropped)
        std::vector<Job> wanted;
        std::set<fhvec::DrawPart,PartKey> fallback;
        std::vector<const Entry *> draw;
        for(const fhvec::DrawPart & p : parts)
        {
            auto it = m_Entries.find(p);
            bool current = it != m_Entries.end() && it->second.draw && it->second.v == m_In->v && !it->second.stale;
            if(!current) wanted.push_back({p,m_In});
            if(it != m_Entries.end() && it->second.draw)
            {
                it->second.used = m_Frame;
                draw.push_back(&it->second);
                continue;
            }
            //(not there at all: the overview of the nearest parent that is there)
            for(uint64_t k = p.key; fhvec::KeyDepth(k) > 0; )
            {
                k = fhvec::KeyParent(k);
                fhvec::DrawPart pp{k,true};
                auto pit = m_Entries.find(pp);
                if(pit != m_Entries.end() && pit->second.draw)
                {
                    if(fallback.insert(pp).second) pit->second.used = m_Frame;
                    break;
                }
            }
        }
        {
            std::lock_guard<std::mutex> l(m_Mutex);
            m_Queue.clear();
            for(Job & j : wanted)
            {
                if(!m_InFlight.count(j.part)) m_Queue.push_back(j);
            }
        }
        m_Cv.notify_all();

        //(the fallbacks below, then the parts of the view from the top of the tree down)
        for(const fhvec::DrawPart & p : fallback)
        {
            if(std::find_if(parts.begin(),parts.end(),[&](const fhvec::DrawPart & q){ return q == p; }) != parts.end()) continue;
            m_Entries[p].draw->Draw(target,view,st);
        }
        for(const Entry * e : draw) e->draw->Draw(target,view,st);
        Evict();
    }
};

#endif // FF_HAS_VISUAL
#endif // FHVECTORTILEDRAW_H
