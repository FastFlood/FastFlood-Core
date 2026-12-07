#ifndef FHGISUTIL_H
#define FHGISUTIL_H

/*
 * Shared helpers of the GIS tools (terrain, solar, streams, surfaces, imagery, vector cleaning, series):
 * registering a tool, maps and shapes of the arguments, cells in meters for maps in degrees, the coordinates of a map
 * in longitude and latitude, the vertices of lines, points and polygons, and new layers of points, lines and polygons.
 */

#include <string>
#include <vector>
#include <map>
#include <cmath>
#include <limits>
#include <thread>
#include <atomic>
#include <functional>
#include <algorithm>
#include <sstream>
#include <set>
#include <random>
#include <numeric>
#include <ctime>
#include <memory>
#include <cstdio>
#include "ogr_spatialref.h"
#include "../geospatial/map/map.h"
#include "../geospatial/shape/shapefile.h"
#include "../algorithms/rasteralgorithms/vectorwarp.h"
#include "../common/registry/toolregistry.h"
#include "../common/registry/datacatalog.h"

namespace fhgis
{

using XY = std::pair<double,double>;
using Path = std::vector<XY>;

// progress and cancelling of long algorithms: every tool registered with Add runs with a hook on its thread; the
// algorithms call Tick(fraction) (from that thread, or with the hook they took from it for their worker threads) and
// stop early when it returns false (the run was cancelled)
struct ProgressHook { ToolContext * ctx = nullptr; double lo = 0.0, hi = 1.0; };
inline thread_local ProgressHook * g_Progress = nullptr;
inline bool TickWith(ProgressHook * p, double f)
{
    if(p == nullptr || p->ctx == nullptr) return true;
    p->ctx->Progress(p->lo + (p->hi - p->lo) * std::max(0.0,std::min(1.0,f)));
    return !p->ctx->Cancelled();
}
inline bool Tick(double f) { return TickWith(g_Progress,f); }
inline ProgressHook * Hook() { return g_Progress; }
struct ProgressScope
{
    ProgressHook h;
    ProgressHook * prev;
    ProgressScope(ToolContext & c, double lo = 0.0, double hi = 1.0) { h.ctx = &c; h.lo = lo; h.hi = hi; prev = g_Progress; g_Progress = &h; }
    ~ProgressScope() { g_Progress = prev; }
};

// registers a tool (when there is none with the id yet)
inline void Add(const std::string & id, const std::string & name, const std::string & category, const std::string & description,
                std::vector<std::string> keywords, std::vector<ToolParam> params, std::vector<ToolOutputInfo> outputs, std::function<bool(ToolContext &)> run)
{
    if(GetToolRegistry().Find(id) != nullptr)
    {
        return;
    }
    ToolInfo t;
    t.id = id;
    t.name = name;
    t.category = category;
    t.description = description;
    t.keywords = keywords;
    t.origin = "C++";
    //(text parameters without a default may be left empty)
    for(ToolParam & p : params) if(p.type == ParamType::Text && p.default_value.empty()) p.optional = true;
    t.params = params;
    t.outputs = outputs;
    t.run = [run](ToolContext & ctx) -> bool
    {
        ProgressScope ps(ctx);
        bool ok = run(ctx);
        if(ctx.Cancelled())
        {
            if(ctx.error.empty()) ctx.error = "Cancelled";
            return false;
        }
        return ok;
    };
    GetToolRegistry().Register(t);
}

// a map argument, or an error that names it
inline GeoMapf * NeedMap(ToolContext & ctx, const char * name, const char * what)
{
    GeoMapf * m = ctx.args.GetData<GeoMapf>(name);
    if(m == nullptr)
    {
        ctx.error = std::string("No ") + what + " (" + name + ")";
    }
    return m;
}
inline ShapeFile * NeedShapes(ToolContext & ctx, const char * name, const char * what)
{
    ShapeFile * s = ctx.args.GetData<ShapeFile>(name);
    if(s == nullptr)
    {
        ctx.error = std::string("No ") + what + " (" + name + ")";
    }
    return s;
}

// maps of the data catalog by name (separated by , or ;)
inline std::vector<const GeoMapf *> MapsOfNames(const std::string & names, std::string & err)
{
    std::vector<const GeoMapf *> v;
    std::string cur;
    auto flush = [&]()
    {
        size_t a = cur.find_first_not_of(" \t\r\n"), b = cur.find_last_not_of(" \t\r\n");
        std::string n = a == std::string::npos? std::string() : cur.substr(a,b - a + 1);
        cur.clear();
        if(n.empty() || !err.empty()) return;
        std::shared_ptr<DataItem> it = GetDataCatalog().Find(n);
        const GeoMapf * m = it? it->As<GeoMapf>() : nullptr;
        if(m == nullptr) { err = "No map " + n + " in the data"; return; }
        v.push_back(m);
    };
    for(char ch : names) { if(ch == ',' || ch == ';') flush(); else cur += ch; }
    flush();
    if(!err.empty()) return {};
    return v;
}

// numbers separated by , or ; (1/3 is allowed: fractions of pairwise comparisons)
inline std::vector<double> Numbers(const std::string & s)
{
    std::vector<double> v;
    std::string cur;
    auto flush = [&]()
    {
        size_t a = cur.find_first_not_of(" \t\r\n");
        if(a != std::string::npos)
        {
            std::string t = cur.substr(a);
            size_t sl = t.find('/');
            if(sl != std::string::npos) v.push_back(std::atof(t.substr(0,sl).c_str()) / std::atof(t.substr(sl + 1).c_str()));
            else v.push_back(std::atof(t.c_str()));
        }
        cur.clear();
    };
    for(char ch : s) { if(ch == ',' || ch == ';' || ch == ' ') flush(); else cur += ch; }
    flush();
    return v;
}

inline bool SameGrid(const GeoMapf * a, const GeoMapf * b)
{
    return a && b && a->nrRows() == b->nrRows() && a->nrCols() == b->nrCols();
}

// a map like another, all missing values
inline GeoMapf * NewMV(const GeoMapf * like)
{
    GeoMapf * m = like->GetCopy0();
    for(int r = 0; r < m->nrRows(); r++) for(int c = 0; c < m->nrCols(); c++) pcr::setMV(m->data[r][c]);
    return m;
}
inline GeoMapf * NewValue(const GeoMapf * like, float v)
{
    GeoMapf * m = like->GetCopy0();
    for(int r = 0; r < m->nrRows(); r++) for(int c = 0; c < m->nrCols(); c++) m->data[r][c] = v;
    return m;
}

inline bool IsMV(float v) { return pcr::isMV(v) || !std::isfinite(v); }

// is the map in degrees (longitude, latitude)
inline bool Geographic(const GeoMapf * m)
{
    std::string wkt = m->projectionstring();
    if(!wkt.empty())
    {
        OGRSpatialReference s;
        if(s.importFromWkt(wkt.c_str()) == OGRERR_NONE) return s.IsGeographic();
    }
    return std::fabs(m->cellSizeX()) < 0.1 && std::fabs(m->north()) <= 90.0 && std::fabs(m->west()) <= 360.0;
}

// the size of the cells in meters (dx, dy positive), for maps in degrees at the middle of the map
inline void CellMeters(const GeoMapf * m, double & dx, double & dy)
{
    dx = std::fabs(m->cellSizeX());
    dy = std::fabs(m->cellSizeY());
    if(Geographic(m))
    {
        double lat = m->north() + 0.5 * m->nrRows() * m->cellSizeY();
        dy *= 111320.0;
        dx *= 111320.0 * std::cos(lat * 3.14159265358979 / 180.0);
    }
}

// the area of a cell in m²
inline double CellArea(const GeoMapf * m)
{
    double dx, dy;
    CellMeters(m,dx,dy);
    return dx * dy;
}

// a copy with the cells in meters (for algorithms that use the size of the cells as distances), the caller deletes it
inline GeoMapf * MetricCopy(const GeoMapf * m)
{
    double dx, dy;
    CellMeters(m,dx,dy);
    GeoMapf * c = new GeoMapf(MaskedRaster<float>(m->nrRows(),m->nrCols(),0.0,0.0,dx,-dy),m->projectionstring(),"");
    for(int r = 0; r < m->nrRows(); r++) for(int k = 0; k < m->nrCols(); k++) c->data[r][k] = m->data[r][k];
    return c;
}

// the cell of a coordinate (false: outside)
inline bool CellOf(const GeoMapf * m, double x, double y, int & r, int & c)
{
    c = (int)(std::floor((x - m->west()) / m->cellSizeX()));
    r = (int)(std::floor((y - m->north()) / m->cellSizeY()));
    return r >= 0 && c >= 0 && r < m->nrRows() && c < m->nrCols();
}
inline XY CenterOf(const GeoMapf * m, int r, int c)
{
    return {m->west() + (c + 0.5) * m->cellSizeX(),m->north() + (r + 0.5) * m->cellSizeY()};
}

// the longitude and latitude of a coordinate of a map (a map without a projection: the coordinates as they are)
inline XY LonLat(const GeoMapf * m, double x, double y)
{
    std::string wkt = m->projectionstring();
    if(wkt.empty()) return {x,y};
    OGRSpatialReference a, b;
    if(a.importFromWkt(wkt.c_str()) != OGRERR_NONE) return {x,y};
    if(a.IsGeographic()) return {x,y};
    b.importFromEPSG(4326);
    a.SetAxisMappingStrategy(OAMS_TRADITIONAL_GIS_ORDER);
    b.SetAxisMappingStrategy(OAMS_TRADITIONAL_GIS_ORDER);
    OGRCoordinateTransformation * t = OGRCreateCoordinateTransformation(&a,&b);
    if(t) { t->Transform(1,&x,&y); OGRCoordinateTransformation::DestroyCT(t); }
    return {x,y};
}
inline XY MapLonLat(const GeoMapf * m)
{
    return LonLat(m,m->west() + 0.5 * m->nrCols() * m->cellSizeX(),m->north() + 0.5 * m->nrRows() * m->cellSizeY());
}

// runs f(row) for all rows on all cores
inline void ParallelRows(int rows, const std::function<void(int)> & f)
{
    std::atomic<int> next{0};
    std::vector<std::thread> th;
    unsigned n = std::max(1u,std::min(std::thread::hardware_concurrency(),(unsigned)(std::max(1,rows))));
    for(unsigned k = 0; k < n; k++)
    {
        th.emplace_back([&]()
        {
            while(true)
            {
                int r = next.fetch_add(1);
                if(r >= rows) break;
                f(r);
            }
        });
    }
    for(auto & t : th) t.join();
}

// a shapefile in the projection of a map (warped when needed); warped: the caller deletes the result
inline ShapeFile * LikeMap(ShapeFile * s, const GeoMapf * m, bool & warped)
{
    warped = false;
    std::string wkt = m->projectionstring();
    if(wkt.empty() || !s->GetProjection().IsValid() || s->GetProjection().IsGeneric()) return s;
    GeoProjection p = GeoProjection::FromString(wkt);
    if(!p.IsValid() || p.IsGeneric() || s->GetProjection().IsEqualTo(p)) return s;
    warped = true;
    return VectorWarp(s,GeoProjection::GetFromWKT(wkt));
}
inline void Free(ShapeFile * s, bool warped)
{
    if(warped && s) { s->Destroy(); delete s; }
}
inline ShapeFile * LikeShapes(ShapeFile * s, ShapeFile * ref, bool & warped)
{
    warped = false;
    if(s->GetProjection().IsValid() && !s->GetProjection().IsGeneric() && ref->GetProjection().IsValid() && !ref->GetProjection().IsGeneric() && !s->GetProjection().IsEqualTo(ref->GetProjection()))
    {
        warped = true;
        return VectorWarp(s,ref->GetProjection());
    }
    return s;
}

// --- vertices of shapes ------------------------------------------------------------------------------------------------

// one point per feature: the point, else the middle of the bounding box of the shapes (nan: no shape)
inline std::vector<XY> FeaturePoints(ShapeFile * s, std::vector<int> * fid = nullptr)
{
    std::vector<XY> p;
    for(int li = 0; li < s->GetLayerCount(); li++) for(int fi = 0; fi < s->GetLayer(li)->GetFeatureCount(); fi++)
    {
        Feature * f = s->GetLayer(li)->GetFeature(fi);
        double sx = 0, sy = 0;
        int n = 0;
        for(int si = 0; si < f->GetShapeCount(); si++)
        {
            LSMShape * sh = f->GetShape(si);
            if(sh == nullptr) continue;
            if(sh->GetType() == FH_SHAPE_POINT) { sx += ((LSMPoint *)(sh))->GetX(); sy += ((LSMPoint *)(sh))->GetY(); n++; }
            else
            {
                BoundingBox b = sh->GetBoundingBox();
                sx += 0.5 * (b.GetMinX() + b.GetMaxX()); sy += 0.5 * (b.GetMinY() + b.GetMaxY()); n++;
            }
        }
        p.push_back(n > 0? XY(sx / n,sy / n) : XY(std::nan(""),std::nan("")));
        if(fid) fid->push_back(fi);
    }
    return p;
}

inline Path RingPath(Ring * r)
{
    Path p;
    if(r == nullptr) return p;
    int n = r->GetVertexCount();
    double * v = r->GetVertexData();
    for(int i = 0; i < n; i++) p.push_back({v[2 * i],v[2 * i + 1]});
    return p;
}

// a polygon: the outer ring and the holes
struct Poly { Path outer; std::vector<Path> holes; };

// the lines of a feature, the polygons of a feature
inline void FeatureLines(Feature * f, std::vector<Path> & out)
{
    auto add = [&out](LSMLine * l)
    {
        Path p;
        int n = l->GetVertexCount();
        double * v = l->GetVertexData();
        if(v == nullptr) return;
        for(int i = 0; i < n; i++) p.push_back({v[2 * i],v[2 * i + 1]});
        if(p.size() >= 2) out.push_back(p);
    };
    for(int si = 0; si < f->GetShapeCount(); si++)
    {
        LSMShape * sh = f->GetShape(si);
        if(sh == nullptr) continue;
        if(sh->GetType() == FH_SHAPE_LINE) add((LSMLine *)(sh));
        else if(sh->GetType() == FH_SHAPE_MULTILINE) { LSMMultiLine * ml = (LSMMultiLine *)(sh); for(int k = 0; k < ml->GetLineCount(); k++) add(ml->GetLine(k)); }
    }
}
inline void FeaturePolys(Feature * f, std::vector<Poly> & out)
{
    auto add = [&out](LSMPolygon * p)
    {
        Poly q;
        q.outer = RingPath(p->GetExtRing());
        for(int i = 0; i < p->GetIntRingCount(); i++) q.holes.push_back(RingPath(p->GetIntRing(i)));
        if(q.outer.size() >= 3) out.push_back(q);
    };
    for(int si = 0; si < f->GetShapeCount(); si++)
    {
        LSMShape * sh = f->GetShape(si);
        if(sh == nullptr) continue;
        if(sh->GetType() == FH_SHAPE_POLYGON) add((LSMPolygon *)(sh));
        else if(sh->GetType() == FH_SHAPE_MULTIPOLYGON) { LSMMultiPolygon * mp = (LSMMultiPolygon *)(sh); for(int k = 0; k < mp->GetPolygonCount(); k++) add(mp->GetPolygon(k)); }
    }
}

// --- new layers --------------------------------------------------------------------------------------------------------

// a shapefile with one layer and numeric attributes, in the projection of a map or another shapefile
inline ShapeFile * NewLayer(const std::string & wkt, const std::vector<std::string> & attributes, ShapeLayer *& layer)
{
    ShapeFile * s = new ShapeFile();
    if(!wkt.empty()) s->SetProjection(GeoProjection::GetFromWKT(wkt));
    layer = new ShapeLayer();
    s->AddLayer(layer);
    for(const std::string & a : attributes) layer->AddAttribute(a,ATTRIBUTE_TYPE_FLOAT64);
    return s;
}
inline ShapeFile * NewLayerLike(ShapeFile * like, const std::vector<std::string> & attributes, ShapeLayer *& layer)
{
    ShapeFile * s = new ShapeFile();
    s->SetProjection(like->GetProjection());
    layer = new ShapeLayer();
    s->AddLayer(layer);
    for(const std::string & a : attributes) layer->AddAttribute(a,ATTRIBUTE_TYPE_FLOAT64);
    return s;
}
inline int AddPoint(ShapeLayer * l, double x, double y)
{
    Feature * f = new Feature();
    f->AddShape(new LSMPoint(x,y));
    return l->AddFeature(f);
}
inline int AddLine(ShapeLayer * l, const Path & p)
{
    Feature * f = new Feature();
    LSMLine * line = new LSMLine();
    for(const XY & q : p) line->AddVertex(q.first,q.second);
    f->AddShape(line);
    return l->AddFeature(f);
}
inline Ring * MakeRing(const Path & p)
{
    Ring * r = new Ring();
    for(const XY & q : p) r->AddVertex(q.first,q.second);
    if(!p.empty() && (p.front().first != p.back().first || p.front().second != p.back().second)) r->AddVertex(p.front().first,p.front().second);
    return r;
}
inline LSMPolygon * MakePolygon(const Poly & q)
{
    LSMPolygon * p = new LSMPolygon();
    p->SetExtRing(MakeRing(q.outer));
    for(const Path & h : q.holes) p->AddIntRing(MakeRing(h));
    return p;
}
inline int AddPolygon(ShapeLayer * l, const Poly & q)
{
    Feature * f = new Feature();
    f->AddShape(MakePolygon(q));
    return l->AddFeature(f);
}
// copies the attributes of feature fi of layer src to feature fo of layer dst (the attributes are added to dst first)
inline void AddAttributesOf(ShapeLayer * src, ShapeLayer * dst)
{
    for(int a = 0; a < (int)(src->GetAttributeCount()); a++)
    {
        std::string n = src->GetAttributeName(a);
        if(dst->GetAttributeIndex(n) < 0) dst->AddAttribute(n,src->GetAttributeType(a));
    }
}
inline void CopyAttributes(ShapeLayer * src, int fi, ShapeLayer * dst, int fo)
{
    for(int a = 0; a < (int)(src->GetAttributeCount()); a++)
    {
        std::string n = src->GetAttributeName(a);
        int t = src->GetAttributeType(a);
        std::string v = src->GetAttributeValue(a,fi);
        if(t == ATTRIBUTE_TYPE_FLOAT64) dst->SetFeatureAttribute(fo,n,std::atof(v.c_str()));
        else if(t == ATTRIBUTE_TYPE_INT32 || t == ATTRIBUTE_TYPE_INT64) dst->SetFeatureAttribute(fo,n,(int64_t)(std::atoll(v.c_str())));
        else dst->SetFeatureAttribute(fo,n,v);
    }
}
inline double Attribute(ShapeLayer * l, const std::string & name, int fi, double def)
{
    int i = l->GetAttributeIndex(name);
    if(i < 0) return def;
    std::string v = l->GetAttributeValue(i,fi);
    if(v.empty()) return def;
    char * e = nullptr;
    double d = std::strtod(v.c_str(),&e);
    return e == v.c_str()? def : d;
}

// --- geometry ----------------------------------------------------------------------------------------------------------

inline double RingArea(const Path & p)
{
    double a = 0;
    for(size_t i = 0; i + 1 < p.size(); i++) a += p[i].first * p[i + 1].second - p[i + 1].first * p[i].second;
    if(!p.empty() && (p.front() != p.back())) a += p.back().first * p.front().second - p.front().first * p.back().second;
    return 0.5 * a;
}
inline double PolyArea(const Poly & q)
{
    double a = std::fabs(RingArea(q.outer));
    for(const Path & h : q.holes) a -= std::fabs(RingArea(h));
    return a;
}
inline double PathLength(const Path & p)
{
    double l = 0;
    for(size_t i = 0; i + 1 < p.size(); i++) l += std::hypot(p[i + 1].first - p[i].first,p[i + 1].second - p[i].second);
    return l;
}

// clips a polygon (any shape) by a convex polygon (counter clockwise), Sutherland-Hodgman; the area of the result is
// the area of the intersection
inline Path ClipConvex(const Path & subject, const Path & clip)
{
    Path out = subject;
    if(!out.empty() && out.front() == out.back()) out.pop_back();
    Path c = clip;
    if(!c.empty() && c.front() == c.back()) c.pop_back();
    for(size_t i = 0; i < c.size() && !out.empty(); i++)
    {
        XY a = c[i], b = c[(i + 1) % c.size()];
        auto inside = [&](const XY & p) { return (b.first - a.first) * (p.second - a.second) - (b.second - a.second) * (p.first - a.first) >= 0; };
        auto cut = [&](const XY & p, const XY & q)
        {
            double x1 = p.first, y1 = p.second, x2 = q.first, y2 = q.second;
            double x3 = a.first, y3 = a.second, x4 = b.first, y4 = b.second;
            double d = (x1 - x2) * (y3 - y4) - (y1 - y2) * (x3 - x4);
            if(std::fabs(d) < 1e-300) return p;
            double t = ((x1 - x3) * (y3 - y4) - (y1 - y3) * (x3 - x4)) / d;
            return XY(x1 + t * (x2 - x1),y1 + t * (y2 - y1));
        };
        Path in = out;
        out.clear();
        for(size_t k = 0; k < in.size(); k++)
        {
            XY p = in[k], q = in[(k + 1) % in.size()];
            bool pi = inside(p), qi = inside(q);
            if(pi && qi) out.push_back(q);
            else if(pi && !qi) out.push_back(cut(p,q));
            else if(!pi && qi) { out.push_back(cut(p,q)); out.push_back(q); }
        }
    }
    return out;
}

inline bool PointInRing(const Path & p, double x, double y)
{
    bool in = false;
    size_t n = p.size();
    for(size_t i = 0, j = n - 1; i < n; j = i++)
    {
        if(((p[i].second > y) != (p[j].second > y)) && (x < (p[j].first - p[i].first) * (y - p[i].second) / (p[j].second - p[i].second) + p[i].first)) in = !in;
    }
    return in;
}
inline bool PointInPoly(const Poly & q, double x, double y)
{
    if(!PointInRing(q.outer,x,y)) return false;
    for(const Path & h : q.holes) if(PointInRing(h,x,y)) return false;
    return true;
}

// names of classes kept with a map, shown with the value under the mouse ("1=Flat;2=Peak")
inline void SetClassNames(const std::shared_ptr<DataItem> & it, const std::vector<std::pair<int,std::string>> & names)
{
    if(!it) return;
    std::string s;
    for(size_t i = 0; i < names.size(); i++) s += (i? ";" : "") + std::to_string(names[i].first) + "=" + names[i].second;
    it->SetMeta("classes",s);
}

// a date (yyyy-mm-dd) and a time (hh:mm[:ss])
inline bool ParseDate(const std::string & s, int & y, int & m, int & d)
{
    return std::sscanf(s.c_str(),"%d-%d-%d",&y,&m,&d) == 3 && m >= 1 && m <= 12 && d >= 1 && d <= 31;
}
inline double ParseHour(const std::string & s)
{
    int h = 0, mi = 0;
    double sec = 0;
    int n = std::sscanf(s.c_str(),"%d:%d:%lf",&h,&mi,&sec);
    if(n < 1) return std::nan("");
    return h + mi / 60.0 + sec / 3600.0;
}

} // namespace fhgis

#endif // FHGISUTIL_H
