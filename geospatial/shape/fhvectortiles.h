#ifndef FHVECTORTILES_H
#define FHVECTORTILES_H

/*
 * The display cache of a large vector layer (fhvectorsource.h): the features cut in tiles that are ready to draw, so the
 * map only reads and draws what is in view, at the detail the view needs, whatever the size of the file.
 *
 * The tiles are the nodes of a loose quadtree over a square around the data. A feature belongs to one node: the node at
 * the depth whose cells are about the size of the feature (a feature of 300 m to a node of cells of 300 to 600 m), that
 * holds the center of the feature. A feature lies within its cell widened by half a cell on each side, it is stored once,
 * not cut, and no tile draws it twice. Small features (and points) go to the deepest level, which is chosen so that its
 * cells hold some thousands of features where the data is densest.
 * Every node holds two parts:
 *  - own: its features in full detail,
 *  - overview: all features of the nodes below it, simplified to a pixel at the size where the node is drawn at most
 *    OVERVIEW_PIXELS wide (Douglas-Peucker), and the features smaller than that as marks on a grid of a few pixels
 *    (a small square for polygons, a short dash for lines, a dot for points; one per grid cell, the first feature keeps
 *    its color).
 * Drawing a view (Select): from the root down, every node in view adds its own features; a node that is drawn at most
 * OVERVIEW_PIXELS wide adds its overview and stops, a larger one goes on to its children. So the amount drawn depends on
 * the size of the screen, not on the size of the data.
 * The parts are stored as the arrays the map draws (fhvectordraw.h: segments of lines and outlines, triangles of fills,
 * points), relative to the corner of their node (float precision over a node only), with the feature id of every
 * feature (colors from an attribute, hiding features that changed), compressed with zlib.
 *
 * Building (Build) reads the file twice and holds a bounded part of it in memory: once to see where the features are
 * (a grid of counts, and the few large features), and then bucket by bucket (nodes of some tens of thousands of features,
 * read with the spatial index of the source) on several threads. The overviews of the nodes above the buckets are made
 * from the overviews of their children, so the file is not read for them again.
 *
 * The cache is a file in the temporary folder (cache files can be thrown away at any time: they are made again), valid
 * as long as the size and time of the source file do not change. Changes saved by the application itself are kept in a
 * journal next to it (fhlargevector.h), so the cache stays in use after an edit.
 */

#include <algorithm>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <cstring>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>
#include "cpl_conv.h"
#include "cpl_vsi.h"
#include "fhvectorsource.h"
#include "vectorgeometrylist.h"

namespace fhvec
{

// a node is drawn from its overview when it is at most this many pixels wide
constexpr int OVERVIEW_PIXELS = 512;
// the most shapes in an overview (the smallest of more become marks): bounds the memory of the build and the drawing
// where many features of some pixels overlap
constexpr size_t OVERVIEW_SHAPES = 40000;
// features read and built in memory at once (a bucket)
constexpr int64_t BUCKET_FEATURES = 40000;
// about the number of features in a node of the deepest level, where the data is densest
constexpr int64_t LEAF_FEATURES = 3000;
// the grid of counts of the first pass (2^GRID_DEPTH cells per side)
constexpr int GRID_DEPTH = 10;
constexpr int MAX_DEPTH = 26;
constexpr uint32_t CACHE_VERSION = 2;

// --- keys of nodes -----------------------------------------------------------------------------------------------------

inline uint64_t NodeKey(int d, int64_t ix, int64_t iy)
{
    return ((uint64_t)(d) << 58) | ((uint64_t)(ix) << 29) | (uint64_t)(iy);
}
inline int KeyDepth(uint64_t k) { return (int)(k >> 58); }
inline int64_t KeyX(uint64_t k) { return (int64_t)((k >> 29) & ((1ull << 29) - 1)); }
inline int64_t KeyY(uint64_t k) { return (int64_t)(k & ((1ull << 29) - 1)); }
inline uint64_t KeyParent(uint64_t k) { return NodeKey(KeyDepth(k) - 1,KeyX(k) >> 1,KeyY(k) >> 1); }
inline uint64_t KeyChild(uint64_t k, int i) { return NodeKey(KeyDepth(k) + 1,KeyX(k) * 2 + (i & 1),KeyY(k) * 2 + (i >> 1)); }

// the square of the quadtree
struct Root
{
    double x0 = 0.0, y0 = 0.0, size = 1.0;
    int bucket_depth = 0;     // the depth of the buckets of the build
    int max_depth = 0;        // the deepest level

    double Cell(int d) const { return size / (double)(1ull << d); }
    Box CellBox(uint64_t k) const
    {
        double c = Cell(KeyDepth(k));
        double x = x0 + c * (double)(KeyX(k)), y = y0 + c * (double)(KeyY(k));
        return Box(x,y,x + c,y + c);
    }
    // the cell widened by half a cell: all features of the node (and of the nodes below it) are within it
    Box LooseBox(uint64_t k) const
    {
        Box b = CellBox(k);
        double h = 0.5 * Cell(KeyDepth(k));
        return Box(b.minx - h,b.miny - h,b.maxx + h,b.maxy + h);
    }
    // the depth that fits a feature of this size (larger features higher up)
    int DepthForSize(double m) const
    {
        if(!(m > 0.0)) return MAX_DEPTH + 1;
        double d = std::floor(std::log2(size / m));
        return (int)(std::max(0.0,std::min((double)(MAX_DEPTH + 1),d)));
    }
    int64_t Index(double v, double v0, int d) const
    {
        int64_t n = (int64_t)(1ull << d);
        int64_t i = (int64_t)(std::floor((v - v0) / Cell(d)));
        return std::max<int64_t>(0,std::min<int64_t>(n - 1,i));
    }
    uint64_t KeyAt(double x, double y, int d) const { return NodeKey(d,Index(x,x0,d),Index(y,y0,d)); }
};

// a compressed part of a node in the file
struct Blob
{
    uint64_t offset = 0;
    uint32_t bytes = 0;       // compressed
    uint32_t raw = 0;         // uncompressed
    uint32_t features = 0;
    uint32_t vertices = 0;
};

struct Node
{
    uint64_t key = 0;
    Blob own;
    Blob over;
    uint64_t subtree = 0;     // the features of this node and of all nodes below it
};

// a part of a node as arrays for drawing, relative to (ox, oy) in the coordinates of the data
struct TileGeometry
{
    double ox = 0.0, oy = 0.0;
    std::vector<int64_t> fids;          // the id of every feature (index in the arrays: the place in this list)
    GLGeometryList g;                   // Line_Lines, Polygon_Lines, Polygon_Triangles, PointPoint (with point_index)
    std::vector<int> point_index;
    size_t Vertices() const { return g.Line_Lines_x.size() + g.Polygon_Lines_x.size() + g.Polygon_Triangles_x.size() + g.PointPoint_x.size(); }
};

// --- geometry helpers --------------------------------------------------------------------------------------------------

namespace detail
{

// Douglas-Peucker on a list of points (keeps the first and last)
inline void SimplifyPoints(const std::vector<double> & x, const std::vector<double> & y, double tol, std::vector<char> & keep)
{
    size_t n = x.size();
    keep.assign(n,0);
    if(n == 0) return;
    keep[0] = 1;
    keep[n - 1] = 1;
    double tol2 = tol * tol;
    std::vector<std::pair<size_t,size_t>> stack{{0,n - 1}};
    while(!stack.empty())
    {
        auto [a,b] = stack.back();
        stack.pop_back();
        if(b <= a + 1) continue;
        double dx = x[b] - x[a], dy = y[b] - y[a];
        double l2 = dx * dx + dy * dy;
        double best = -1.0;
        size_t bi = a;
        for(size_t i = a + 1; i < b; i++)
        {
            double px = x[i] - x[a], py = y[i] - y[a];
            double d2;
            if(l2 <= 0.0) d2 = px * px + py * py;
            else
            {
                double t = std::max(0.0,std::min(1.0,(px * dx + py * dy) / l2));
                double qx = px - t * dx, qy = py - t * dy;
                d2 = qx * qx + qy * qy;
            }
            if(d2 > best) { best = d2; bi = i; }
        }
        if(best > tol2)
        {
            keep[bi] = 1;
            stack.push_back({a,bi});
            stack.push_back({bi,b});
        }
    }
}

// a simplified copy of a curve of straight segments (nullptr: fewer points left than min_points)
template<typename T>
inline std::unique_ptr<T> SimplifyCurve(const OGRSimpleCurve * c, double tol, int min_points)
{
    int n = c->getNumPoints();
    std::vector<double> x((size_t)(n)), y((size_t)(n));
    for(int i = 0; i < n; i++) { x[(size_t)(i)] = c->getX(i); y[(size_t)(i)] = c->getY(i); }
    std::vector<char> keep;
    SimplifyPoints(x,y,tol,keep);
    auto r = std::make_unique<T>();
    for(int i = 0; i < n; i++)
    {
        if(keep[(size_t)(i)]) r->addPoint(x[(size_t)(i)],y[(size_t)(i)]);
    }
    if(r->getNumPoints() < min_points) return nullptr;
    return r;
}

inline double SizeOf(const OGRGeometry * g)
{
    OGREnvelope e;
    g->getEnvelope(&e);
    return std::max(e.MaxX - e.MinX,e.MaxY - e.MinY);
}

// a simplified copy of a geometry for a tolerance; nullptr: smaller than min_size (it becomes a mark; the parts of a
// collection and the holes of a polygon go below the tolerance)
inline std::unique_ptr<OGRGeometry> Simplify(const OGRGeometry * g, double tol, double min_size)
{
    if(g == nullptr || g->IsEmpty()) return nullptr;
    OGRwkbGeometryType t = wkbFlatten(g->getGeometryType());
    if(t == wkbPoint || t == wkbMultiPoint) return nullptr;
    if(SizeOf(g) < min_size) return nullptr;
    switch(t)
    {
        case wkbLineString:
            return SimplifyCurve<OGRLineString>(g->toLineString(),tol,2);
        case wkbPolygon:
        {
            const OGRPolygon * p = g->toPolygon();
            const OGRLinearRing * ext = p->getExteriorRing();
            if(ext == nullptr || SizeOf(ext) < min_size) return nullptr;
            std::unique_ptr<OGRLinearRing> e = SimplifyCurve<OGRLinearRing>(ext,tol,4);
            if(!e) return nullptr;
            auto r = std::make_unique<OGRPolygon>();
            r->addRingDirectly(e.release());
            for(int i = 0; i < p->getNumInteriorRings(); i++)
            {
                const OGRLinearRing * in = p->getInteriorRing(i);
                if(in == nullptr || SizeOf(in) < tol) continue;
                if(std::unique_ptr<OGRLinearRing> s = SimplifyCurve<OGRLinearRing>(in,tol,4)) r->addRingDirectly(s.release());
            }
            return r;
        }
        case wkbMultiLineString:
        case wkbMultiPolygon:
        case wkbGeometryCollection:
        {
            const OGRGeometryCollection * c = g->toGeometryCollection();
            std::unique_ptr<OGRGeometryCollection> r;
            if(t == wkbMultiLineString) r = std::make_unique<OGRMultiLineString>();
            else if(t == wkbMultiPolygon) r = std::make_unique<OGRMultiPolygon>();
            else r = std::make_unique<OGRGeometryCollection>();
            for(int i = 0; i < c->getNumGeometries(); i++)
            {
                if(std::unique_ptr<OGRGeometry> s = Simplify(c->getGeometryRef(i),tol,tol)) r->addGeometryDirectly(s.release());
            }
            if(r->getNumGeometries() == 0) return nullptr;
            return r;
        }
        default:
            return std::unique_ptr<OGRGeometry>(g->clone());
    }
}

// moves a geometry by (-dx, -dy) (in place)
inline void Translate(OGRGeometry * g, double dx, double dy)
{
    if(g == nullptr) return;
    OGRwkbGeometryType t = wkbFlatten(g->getGeometryType());
    if(t == wkbPoint)
    {
        OGRPoint * p = g->toPoint();
        p->setX(p->getX() - dx);
        p->setY(p->getY() - dy);
    }else if(t == wkbLineString || t == wkbLinearRing)
    {
        OGRSimpleCurve * c = g->toSimpleCurve();
        for(int i = 0; i < c->getNumPoints(); i++) c->setPoint(i,c->getX(i) - dx,c->getY(i) - dy);
    }else if(t == wkbPolygon)
    {
        OGRPolygon * p = g->toPolygon();
        Translate(p->getExteriorRing(),dx,dy);
        for(int i = 0; i < p->getNumInteriorRings(); i++) Translate(p->getInteriorRing(i),dx,dy);
    }else if(OGR_GT_IsSubClassOf(t,wkbGeometryCollection))
    {
        OGRGeometryCollection * c = g->toGeometryCollection();
        for(int i = 0; i < c->getNumGeometries(); i++) Translate(c->getGeometryRef(i),dx,dy);
    }
}

// 0 points, 1 lines, 2 polygons
inline int KindOf(const OGRGeometry * g)
{
    OGRwkbGeometryType t = wkbFlatten(g->getGeometryType());
    if(t == wkbPoint || t == wkbMultiPoint) return 0;
    if(t == wkbLineString || t == wkbMultiLineString || t == wkbLinearRing) return 1;
    if(t == wkbGeometryCollection)
    {
        const OGRGeometryCollection * c = g->toGeometryCollection();
        int k = 0;
        for(int i = 0; i < c->getNumGeometries(); i++) k = std::max(k,KindOf(c->getGeometryRef(i)));
        return k;
    }
    return 2;
}

// --- binary writing and reading ----------------------------------------------------------------------------------------

struct Writer
{
    std::vector<unsigned char> b;
    template<typename T> void Put(const T & v) { const unsigned char * p = (const unsigned char *)(&v); b.insert(b.end(),p,p + sizeof(T)); }
    template<typename T> void PutVec(const std::vector<T> & v)
    {
        Put<uint32_t>((uint32_t)(v.size()));
        const unsigned char * p = (const unsigned char *)(v.data());
        b.insert(b.end(),p,p + v.size() * sizeof(T));
    }
    void PutStr(const std::string & s) { Put<uint32_t>((uint32_t)(s.size())); b.insert(b.end(),s.begin(),s.end()); }
    void PutVarint(uint64_t v)
    {
        while(v >= 0x80) { b.push_back((unsigned char)(v | 0x80)); v >>= 7; }
        b.push_back((unsigned char)(v));
    }
    // signed values as differences to the previous one, zigzag coded (small differences take a byte)
    void PutDeltas(const int64_t * v, size_t n)
    {
        PutVarint(n);
        int64_t prev = 0;
        for(size_t i = 0; i < n; i++)
        {
            int64_t d = v[i] - prev;
            prev = v[i];
            PutVarint(((uint64_t)(d) << 1) ^ (uint64_t)(d >> 63));
        }
    }
};

struct Reader
{
    const unsigned char * p = nullptr;
    size_t n = 0, at = 0;
    bool ok = true;
    template<typename T> T Get()
    {
        T v{};
        if(at + sizeof(T) > n) { ok = false; return v; }
        std::memcpy(&v,p + at,sizeof(T));
        at += sizeof(T);
        return v;
    }
    template<typename T> void GetVec(std::vector<T> & v)
    {
        uint32_t c = Get<uint32_t>();
        if(!ok || at + (size_t)(c) * sizeof(T) > n) { ok = false; v.clear(); return; }
        v.resize(c);
        std::memcpy(v.data(),p + at,(size_t)(c) * sizeof(T));
        at += (size_t)(c) * sizeof(T);
    }
    uint64_t GetVarint()
    {
        uint64_t v = 0;
        for(int shift = 0; shift < 64; shift += 7)
        {
            if(at >= n) { ok = false; return 0; }
            unsigned char c = p[at++];
            v |= (uint64_t)(c & 0x7f) << shift;
            if(!(c & 0x80)) return v;
        }
        ok = false;
        return 0;
    }
    void GetDeltas(std::vector<int64_t> & v)
    {
        uint64_t c = GetVarint();
        if(!ok || c > n - at) { ok = false; v.clear(); return; }
        v.resize((size_t)(c));
        int64_t prev = 0;
        for(size_t i = 0; i < v.size() && ok; i++)
        {
            uint64_t z = GetVarint();
            prev += (int64_t)(z >> 1) ^ -(int64_t)(z & 1);
            v[i] = prev;
        }
    }
    std::string GetStr()
    {
        uint32_t c = Get<uint32_t>();
        if(!ok || at + c > n) { ok = false; return ""; }
        std::string s((const char *)(p + at),c);
        at += c;
        return s;
    }
};

inline bool Deflate(const std::vector<unsigned char> & in, std::vector<unsigned char> & out)
{
    out.resize(in.size() + in.size() / 8 + 1024);
    //(level 6: a little smaller than the default for these arrays, at a similar speed)
    size_t got = 0;
    if(CPLZLibDeflate(in.data(),in.size(),6,out.data(),out.size(),&got) == nullptr) return false;
    out.resize(got);
    return true;
}

inline bool Inflate(const unsigned char * in, size_t bytes, size_t raw, std::vector<unsigned char> & out)
{
    out.resize(raw);
    size_t got = 0;
    if(raw == 0) return true;
    if(CPLZLibInflate(in,bytes,out.data(),out.size(),&got) == nullptr || got != raw) return false;
    return true;
}

} // namespace detail

// --- a part of a node: encoding -----------------------------------------------------------------------------------------

// one feature of a part (an owned GDAL geometry in the coordinates of the data)
struct PartItem
{
    int64_t fid = -1;
    std::unique_ptr<OGRGeometry> geometry;    // a shape (none for a mark)
    bool mark = false;
    int kind = 0;                             // a mark: 0 a dot, 1 a dash, 2 a square
    double mx = 0.0, my = 0.0, msize = 0.0;   // a mark: its center and size
};

// the arrays of a part for drawing, relative to (ox, oy)
inline TileGeometry Encode(std::vector<PartItem> & items, double ox, double oy)
{
    TileGeometry t;
    t.ox = ox;
    t.oy = oy;
    for(PartItem & it : items)
    {
        //(marks straight into the arrays: a square of two triangles and its outline, a dash, a dot)
        if(it.mark)
        {
            double h = 0.5 * it.msize;
            float x0 = (float)(it.mx - h - ox), y0 = (float)(it.my - h - oy), x1 = (float)(it.mx + h - ox), y1 = (float)(it.my + h - oy);
            int local = (int)(t.fids.size());
            t.fids.push_back(it.fid);
            if(it.kind == 0)
            {
                t.g.AddPoint_Point((float)(it.mx - ox),(float)(it.my - oy));
                t.point_index.push_back(local);
            }else if(it.kind == 1)
            {
                float ym = (float)(it.my - oy);
                t.g.AddLine_Line(local,x0,ym,x1,ym);
            }else
            {
                t.g.AddPolygon_Triangle(local,x0,y0,x1,y0,x1,y1);
                t.g.AddPolygon_Triangle(local,x0,y0,x1,y1,x0,y1);
                t.g.AddPolygon_Line(local,x0,y0,x1,y0);
                t.g.AddPolygon_Line(local,x1,y0,x1,y1,true);
                t.g.AddPolygon_Line(local,x1,y1,x0,y1,true);
                t.g.AddPolygon_Line(local,x0,y1,x0,y0,true);
            }
            continue;
        }
        if(!it.geometry) continue;
        std::unique_ptr<OGRGeometry> g;
        if(it.geometry->hasCurveGeometry()) g.reset(it.geometry->getLinearGeometry());
        else g.reset(it.geometry->clone());
        if(!g) continue;
        detail::Translate(g.get(),ox,oy);
        LSMShape * s = FromGDALShape(g.get());
        if(s == nullptr) continue;
        int local = (int)(t.fids.size());
        t.fids.push_back(it.fid);
        size_t np = t.g.PointPoint_x.size();
        Feature::AddShapeToGlGeometryList(&t.g,local,s);
        for(size_t i = np; i < t.g.PointPoint_x.size(); i++) t.point_index.push_back(local);
        s->Destroy();
        delete s;
    }
    //(only what is drawn is kept)
    GLGeometryList & g = t.g;
    for(std::vector<float> * v : {&g.VertexPoint_x,&g.VertexPoint_y,&g.Point_Triangles_x,&g.Point_Triangles_y,&g.Point_Lines_x,&g.Point_Lines_y,
                                   &g.Point_Triangles_rx,&g.Point_Triangles_ry,&g.Point_Lines_rx,&g.Point_Lines_ry,
                                   &g.Point_Triangles_attr,&g.Point_Lines_attr,&g.Line_Lines_attr,&g.Polygon_Triangles_attr,&g.Polygon_Lines_attr,&g.Vertex_Point_attr})
    {
        std::vector<float>().swap(*v);
    }
    for(std::vector<int> * v : {&g.Point_Triangles_index,&g.Point_Lines_index,&g.Vertex_Point_index,&g.Point_Lines_connect,&g.Line_Lines_connect,&g.Polygon_Lines_connect})
    {
        std::vector<int>().swap(*v);
    }
    return t;
}

// the part as bytes. Every group (lines, outlines, triangles, points) is stored as its distinct vertices (whole steps of
// quantum relative to the origin; quantum: a 2^24th of the node, the precision of a float over it), the vertex numbers of
// its segments, triangles or points, and the feature of every segment, triangle or point; all as zigzag coded differences
// to the previous value, so zlib packs them well. Reading gives the arrays for drawing again.
namespace detail
{
inline void PutGroup(Writer & w, const std::vector<float> & x, const std::vector<float> & y, const std::vector<int> & idx, size_t per, double quantum)
{
    size_t n = std::min(x.size(),y.size());
    std::vector<int64_t> vx, vy, refs, feats;
    std::unordered_map<uint64_t,int64_t> seen;
    refs.reserve(n);
    for(size_t i = 0; i < n; i++)
    {
        int64_t qx = std::llround((double)(x[i]) / quantum), qy = std::llround((double)(y[i]) / quantum);
        uint64_t key = ((uint64_t)(qx + (1ll << 31)) << 32) | (uint64_t)((qy + (1ll << 31)) & 0xffffffffll);
        auto it = seen.find(key);
        if(it == seen.end())
        {
            it = seen.emplace(key,(int64_t)(vx.size())).first;
            vx.push_back(qx);
            vy.push_back(qy);
        }
        refs.push_back(it->second);
    }
    for(size_t i = 0; i + per <= n; i += per) feats.push_back(i < idx.size()? idx[i] : -1);
    w.PutDeltas(vx.data(),vx.size());
    w.PutDeltas(vy.data(),vy.size());
    w.PutDeltas(refs.data(),refs.size());
    w.PutDeltas(feats.data(),feats.size());
}

inline void GetGroup(Reader & r, std::vector<float> & x, std::vector<float> & y, std::vector<int> & idx, size_t per, double quantum)
{
    std::vector<int64_t> vx, vy, refs, feats;
    r.GetDeltas(vx);
    r.GetDeltas(vy);
    r.GetDeltas(refs);
    r.GetDeltas(feats);
    if(!r.ok || vx.size() != vy.size() || feats.size() * per != refs.size()) { r.ok = false; return; }
    x.resize(refs.size());
    y.resize(refs.size());
    idx.resize(refs.size());
    for(size_t i = 0; i < refs.size(); i++)
    {
        int64_t v = refs[i];
        if(v < 0 || (size_t)(v) >= vx.size()) { r.ok = false; return; }
        x[i] = (float)((double)(vx[(size_t)(v)]) * quantum);
        y[i] = (float)((double)(vy[(size_t)(v)]) * quantum);
        idx[i] = (int)(feats[i / per]);
    }
}
} // namespace detail

inline std::vector<unsigned char> Serialize(const TileGeometry & t, double quantum)
{
    detail::Writer w;
    w.Put<uint32_t>(0x32544846u);     // FHT2
    w.Put<double>(t.ox);
    w.Put<double>(t.oy);
    w.Put<double>(quantum);
    w.PutDeltas(t.fids.data(),t.fids.size());
    detail::PutGroup(w,t.g.Line_Lines_x,t.g.Line_Lines_y,t.g.Line_Lines_index,2,quantum);
    detail::PutGroup(w,t.g.Polygon_Lines_x,t.g.Polygon_Lines_y,t.g.Polygon_Lines_index,2,quantum);
    detail::PutGroup(w,t.g.Polygon_Triangles_x,t.g.Polygon_Triangles_y,t.g.Polygon_Triangles_index,3,quantum);
    detail::PutGroup(w,t.g.PointPoint_x,t.g.PointPoint_y,t.point_index,1,quantum);
    return std::move(w.b);
}

inline bool Deserialize(const std::vector<unsigned char> & raw, TileGeometry & t)
{
    detail::Reader r{raw.data(),raw.size()};
    if(r.Get<uint32_t>() != 0x32544846u) return false;
    t.ox = r.Get<double>();
    t.oy = r.Get<double>();
    double quantum = r.Get<double>();
    if(!(quantum > 0.0)) return false;
    r.GetDeltas(t.fids);
    detail::GetGroup(r,t.g.Line_Lines_x,t.g.Line_Lines_y,t.g.Line_Lines_index,2,quantum);
    detail::GetGroup(r,t.g.Polygon_Lines_x,t.g.Polygon_Lines_y,t.g.Polygon_Lines_index,2,quantum);
    detail::GetGroup(r,t.g.Polygon_Triangles_x,t.g.Polygon_Triangles_y,t.g.Polygon_Triangles_index,3,quantum);
    detail::GetGroup(r,t.g.PointPoint_x,t.g.PointPoint_y,t.point_index,1,quantum);
    return r.ok;
}

// --- the cache file: reading --------------------------------------------------------------------------------------------

struct CacheHeader
{
    FileStamp stamp;
    Root root;
    int64_t features = 0;
    std::string layer;
    std::string source;
};

// a node to draw: its own features or its overview
struct DrawPart
{
    uint64_t key = 0;
    bool overview = false;
    bool operator==(const DrawPart & o) const { return key == o.key && overview == o.overview; }
};

class Cache
{
    std::string m_Path;
    CacheHeader m_Header;
    std::unordered_map<uint64_t,Node> m_Nodes;

public:
    // reads the table of a cache file (false: no valid cache)
    bool Open(const std::string & path, std::string & err)
    {
        m_Path = path;
        m_Nodes.clear();
        VSILFILE * f = VSIFOpenL(path.c_str(),"rb");
        if(f == nullptr) { err = "no cache"; return false; }
        bool ok = false;
        char magic[10] = {0};
        uint32_t version = 0;
        uint64_t table = 0, tbytes = 0;
        if(VSIFReadL(magic,1,10,f) == 10 && std::memcmp(magic,"FHVXCACHE",9) == 0 && VSIFReadL(&version,4,1,f) == 1 && version == CACHE_VERSION &&
           VSIFReadL(&table,8,1,f) == 1 && VSIFReadL(&tbytes,8,1,f) == 1 && table > 0 && tbytes > 0 && tbytes < (1ull << 34))
        {
            std::vector<unsigned char> b((size_t)(tbytes));
            if(VSIFSeekL(f,table,SEEK_SET) == 0 && VSIFReadL(b.data(),1,b.size(),f) == b.size())
            {
                detail::Reader r{b.data(),b.size()};
                m_Header.stamp.size = r.Get<uint64_t>();
                m_Header.stamp.mtime = r.Get<int64_t>();
                m_Header.root.x0 = r.Get<double>();
                m_Header.root.y0 = r.Get<double>();
                m_Header.root.size = r.Get<double>();
                m_Header.root.bucket_depth = r.Get<int32_t>();
                m_Header.root.max_depth = r.Get<int32_t>();
                m_Header.features = r.Get<int64_t>();
                m_Header.layer = r.GetStr();
                m_Header.source = r.GetStr();
                uint64_t n = r.Get<uint64_t>();
                for(uint64_t i = 0; i < n && r.ok; i++)
                {
                    Node nd;
                    nd.key = r.Get<uint64_t>();
                    for(Blob * bl : {&nd.own,&nd.over})
                    {
                        bl->offset = r.Get<uint64_t>();
                        bl->bytes = r.Get<uint32_t>();
                        bl->raw = r.Get<uint32_t>();
                        bl->features = r.Get<uint32_t>();
                        bl->vertices = r.Get<uint32_t>();
                    }
                    nd.subtree = r.Get<uint64_t>();
                    m_Nodes[nd.key] = nd;
                }
                ok = r.ok;
            }
        }
        VSIFCloseL(f);
        if(!ok) { err = "the cache file is damaged or of another version"; m_Nodes.clear(); }
        return ok;
    }

    const CacheHeader & Header() const { return m_Header; }
    const Root & GetRoot() const { return m_Header.root; }
    const std::string & Path() const { return m_Path; }
    bool Empty() const { return m_Nodes.empty(); }
    const Node * Find(uint64_t key) const
    {
        auto it = m_Nodes.find(key);
        return it == m_Nodes.end()? nullptr : &it->second;
    }

    // reads a part of a node (false: nothing there, or the file can not be read)
    bool Read(const DrawPart & p, TileGeometry & out) const
    {
        const Node * n = Find(p.key);
        if(n == nullptr) return false;
        const Blob & b = p.overview? n->over : n->own;
        if(b.bytes == 0) return false;
        VSILFILE * f = VSIFOpenL(m_Path.c_str(),"rb");
        if(f == nullptr) return false;
        std::vector<unsigned char> z(b.bytes), raw;
        bool ok = VSIFSeekL(f,b.offset,SEEK_SET) == 0 && VSIFReadL(z.data(),1,z.size(),f) == z.size();
        VSIFCloseL(f);
        return ok && detail::Inflate(z.data(),z.size(),b.raw,raw) && Deserialize(raw,out);
    }

    // the parts to draw for a view (in the coordinates of the data; upp: units of the data per pixel), top down
    void Select(const Box & view, double upp, std::vector<DrawPart> & out) const
    {
        out.clear();
        if(m_Nodes.empty() || !view.Valid() || !(upp > 0.0)) return;
        std::vector<uint64_t> stack{NodeKey(0,0,0)};
        const Root & r = m_Header.root;
        while(!stack.empty())
        {
            uint64_t k = stack.back();
            stack.pop_back();
            const Node * n = Find(k);
            if(n == nullptr || n->subtree == 0 || !r.LooseBox(k).Intersects(view)) continue;
            if(n->own.features > 0) out.push_back({k,false});
            int d = KeyDepth(k);
            if(r.Cell(d) / upp <= (double)(OVERVIEW_PIXELS) || d >= r.max_depth)
            {
                if(n->over.features > 0) out.push_back({k,true});
                continue;
            }
            for(int i = 3; i >= 0; i--) stack.push_back(KeyChild(k,i));
        }
    }

    // about the number of features in a region (at most a few times too many: whole nodes are counted)
    uint64_t EstimateCount(const Box & view) const
    {
        if(m_Nodes.empty() || !view.Valid()) return 0;
        const Root & r = m_Header.root;
        double target = std::max(view.Width(),view.Height()) / 4.0;
        uint64_t total = 0;
        std::vector<uint64_t> stack{NodeKey(0,0,0)};
        while(!stack.empty())
        {
            uint64_t k = stack.back();
            stack.pop_back();
            const Node * n = Find(k);
            if(n == nullptr || n->subtree == 0 || !r.LooseBox(k).Intersects(view)) continue;
            int d = KeyDepth(k);
            if(r.Cell(d) <= target || d >= r.max_depth)
            {
                total += n->subtree;
                continue;
            }
            total += n->own.features;
            for(int i = 0; i < 4; i++) stack.push_back(KeyChild(k,i));
        }
        return total;
    }
};

// --- building ----------------------------------------------------------------------------------------------------------

// the state of a build, shared with the interface (progress 0 to 1)
struct BuildState
{
    std::atomic<double> progress{0.0};
    std::atomic<bool> cancel{false};
    std::atomic<bool> done{false};
    std::atomic<bool> failed{false};
    std::mutex mutex;
    std::string message;     // what it is doing, or why it failed
    void Say(const std::string & m) { std::lock_guard<std::mutex> l(mutex); message = m; }
    std::string Message() { std::lock_guard<std::mutex> l(mutex); return message; }
};

class Builder
{
    std::shared_ptr<const Source> m_Src;
    std::string m_Target;
    BuildState & m_State;
    Root m_Root;
    int m_Threads = 1;

    // the file being written (appended under a lock)
    VSILFILE * m_File = nullptr;
    uint64_t m_At = 0;
    std::mutex m_FileMutex;
    std::map<uint64_t,Node> m_Nodes;     // by key, under m_FileMutex
    bool m_WriteFailed = false;

    // the grid of counts: level d has 4^d cells (d up to GRID_DEPTH)
    std::vector<std::vector<uint32_t>> m_Counts;
    // the features larger than a bucket (they belong to the nodes above the buckets): node key and id
    std::vector<std::pair<uint64_t,int64_t>> m_Upper;

    using Summary = std::vector<PartItem>;

    Blob WriteBlob(std::vector<PartItem> & items, uint64_t key)
    {
        Blob b;
        if(items.empty()) return b;
        Box cell = m_Root.CellBox(key);
        TileGeometry t = Encode(items,cell.minx,cell.miny);
        if(t.fids.empty()) return b;
        //(a 2^24th of the loose cell: the coordinates are within it)
        std::vector<unsigned char> raw = Serialize(t,2.0 * m_Root.Cell(KeyDepth(key)) / 16777216.0), z;
        if(!detail::Deflate(raw,z)) { m_WriteFailed = true; return b; }
        b.raw = (uint32_t)(raw.size());
        b.bytes = (uint32_t)(z.size());
        b.features = (uint32_t)(t.fids.size());
        b.vertices = (uint32_t)(t.Vertices());
        std::lock_guard<std::mutex> lock(m_FileMutex);
        b.offset = m_At;
        if(VSIFWriteL(z.data(),1,z.size(),m_File) != z.size()) m_WriteFailed = true;
        m_At += z.size();
        return b;
    }

    void StoreNode(uint64_t key, const Blob & own, const Blob & over, uint64_t subtree)
    {
        std::lock_guard<std::mutex> lock(m_FileMutex);
        Node & n = m_Nodes[key];
        n.key = key;
        n.own = own;
        n.over = over;
        n.subtree = subtree;
    }

    // the items of the children (their summaries) simplified for a node: geometry of at least two pixels stays a
    // simplified shape (at most OVERVIEW_SHAPES, the largest), smaller ones become marks on a grid (one per cell and
    // kind, the first feature keeps its color)
    Summary Reduce(std::vector<Summary> & parts, uint64_t key)
    {
        double tol = m_Root.Cell(KeyDepth(key)) / (double)(OVERVIEW_PIXELS);
        Summary shapes, marks;
        //(the grid of the marks: 2 pixels for lines and polygons, 4 for points (drawn as dots of 10 pixels))
        std::unordered_map<uint64_t,size_t> grid;
        Box lb = m_Root.LooseBox(key);
        auto add_mark = [&](int kind, double cx, double cy, int64_t fid)
        {
            double cell = tol * (kind == 0? 4.0 : 2.0);
            int64_t gx = (int64_t)(std::floor((cx - lb.minx) / cell)), gy = (int64_t)(std::floor((cy - lb.miny) / cell));
            uint64_t mk = ((uint64_t)(kind) << 62) | (((uint64_t)(gx) & 0x7fffffffull) << 31) | ((uint64_t)(gy) & 0x7fffffffull);
            if(!grid.emplace(mk,marks.size()).second) return;
            PartItem it;
            it.fid = fid;
            it.mark = true;
            it.kind = kind;
            it.mx = lb.minx + (gx + 0.5) * cell;
            it.my = lb.miny + (gy + 0.5) * cell;
            it.msize = kind == 0? 0.0 : cell;
            marks.push_back(std::move(it));
        };
        for(Summary & s : parts)
        {
            for(PartItem & it : s)
            {
                if(it.mark)
                {
                    add_mark(it.kind,it.mx,it.my,it.fid);
                    continue;
                }
                if(!it.geometry) continue;
                OGREnvelope e;
                it.geometry->getEnvelope(&e);
                double cx = 0.5 * (e.MinX + e.MaxX), cy = 0.5 * (e.MinY + e.MaxY);
                //(a feature under two pixels is a mark: its shape can not be seen, its place can)
                std::unique_ptr<OGRGeometry> g = detail::Simplify(it.geometry.get(),tol,2.0 * tol);
                if(!g)
                {
                    add_mark(detail::KindOf(it.geometry.get()),cx,cy,it.fid);
                    continue;
                }
                PartItem n;
                n.fid = it.fid;
                n.msize = std::max(e.MaxX - e.MinX,e.MaxY - e.MinY);
                n.mx = cx;
                n.my = cy;
                n.geometry = std::move(g);
                shapes.push_back(std::move(n));
            }
            Summary().swap(s);
        }
        //(too many shapes: the smallest become marks)
        if(shapes.size() > OVERVIEW_SHAPES)
        {
            std::nth_element(shapes.begin(),shapes.begin() + (long)(OVERVIEW_SHAPES),shapes.end(),[](const PartItem & a, const PartItem & b){ return a.msize > b.msize; });
            for(size_t i = OVERVIEW_SHAPES; i < shapes.size(); i++) add_mark(detail::KindOf(shapes[i].geometry.get()),shapes[i].mx,shapes[i].my,shapes[i].fid);
            shapes.resize(OVERVIEW_SHAPES);
        }
        for(PartItem & m : marks) shapes.push_back(std::move(m));
        return shapes;
    }

    // a node: its own features (full detail) and the summaries of its children; returns its summary for its parent
    Summary FinishNode(uint64_t key, std::vector<PartItem> & own, std::vector<Summary> & children, uint64_t subtree)
    {
        Summary over = Reduce(children,key);
        Blob bo = WriteBlob(own,key);
        Blob bv = WriteBlob(over,key);
        if(subtree > 0) StoreNode(key,bo,bv,subtree);
        //(the summary for the parent: the overview and the own features, both are simplified again there)
        for(PartItem & it : own) over.push_back(std::move(it));
        return over;
    }

    // a bucket: all features whose center is in its cell and that fit below it, built in memory
    Summary BuildBucket(uint64_t bkey, uint64_t & subtree_out)
    {
        Box cell = m_Root.CellBox(bkey);
        int B = KeyDepth(bkey);
        struct Item { int64_t fid; uint64_t key; std::unique_ptr<OGRGeometry> g; };
        std::vector<Item> items;
        m_Src->ForEach(&cell,"",[&](OGRFeature & f) -> bool
        {
            OGRGeometry * g = f.GetGeometryRef();
            if(g == nullptr || g->IsEmpty()) return true;
            OGREnvelope e;
            g->getEnvelope(&e);
            double cx = 0.5 * (e.MinX + e.MaxX), cy = 0.5 * (e.MinY + e.MaxY);
            //(the center decides the cell, as in the grid of counts: a feature on the edge of two cells is in one)
            if(m_Root.KeyAt(cx,cy,B) != bkey) return true;
            int d = m_Root.DepthForSize(std::max(e.MaxX - e.MinX,e.MaxY - e.MinY));
            if(d < B) return true;
            d = std::min(d,m_Root.max_depth);
            Item it;
            it.fid = f.GetFID();
            it.key = m_Root.KeyAt(cx,cy,d);
            it.g.reset(f.StealGeometry());
            items.push_back(std::move(it));
            return !m_State.cancel.load();
        });
        //(the nodes: those with features and all above them up to the bucket)
        std::map<uint64_t,std::vector<size_t>> own;
        for(size_t i = 0; i < items.size(); i++) own[items[i].key].push_back(i);
        std::map<uint64_t,uint64_t> subtree;
        for(auto & kv : own)
        {
            for(uint64_t k = kv.first; ; k = KeyParent(k))
            {
                subtree[k] += kv.second.size();
                if(KeyDepth(k) <= B) break;
            }
        }
        //(deepest first, so the summaries of the children are there when their parent is made)
        std::vector<uint64_t> keys;
        for(auto & kv : subtree) keys.push_back(kv.first);
        std::sort(keys.begin(),keys.end(),[](uint64_t a, uint64_t b){ return KeyDepth(a) > KeyDepth(b) || (KeyDepth(a) == KeyDepth(b) && a < b); });
        std::unordered_map<uint64_t,Summary> sums;
        Summary result;
        for(uint64_t k : keys)
        {
            std::vector<PartItem> mine;
            auto it = own.find(k);
            if(it != own.end())
            {
                for(size_t i : it->second)
                {
                    PartItem p;
                    p.fid = items[i].fid;
                    p.geometry = std::move(items[i].g);
                    mine.push_back(std::move(p));
                }
            }
            std::vector<Summary> ch;
            if(KeyDepth(k) < m_Root.max_depth)
            {
                for(int c = 0; c < 4; c++)
                {
                    auto s = sums.find(KeyChild(k,c));
                    if(s != sums.end()) { ch.push_back(std::move(s->second)); sums.erase(s); }
                }
            }
            Summary s = FinishNode(k,mine,ch,subtree[k]);
            if(k == bkey) result = std::move(s);
            else sums[k] = std::move(s);
        }
        subtree_out = subtree.count(bkey)? subtree[bkey] : 0;
        return result;
    }

    uint32_t CountAt(uint64_t key) const
    {
        int d = KeyDepth(key);
        if(d > GRID_DEPTH) return 0;
        return m_Counts[(size_t)(d)][(size_t)(KeyY(key) * ((int64_t)(1) << d) + KeyX(key))];
    }

public:
    Builder(std::shared_ptr<const Source> src, const std::string & target, BuildState & state)
        : m_Src(std::move(src)), m_Target(target), m_State(state)
    {
        //(one core is left to the window and the drawing)
        unsigned int hw = std::max(2u,std::thread::hardware_concurrency());
        m_Threads = (int)(std::max(1u,std::min(8u,hw - 1)));
    }

    // builds the cache file (false: failed or stopped; the reason in the state)
    bool Run()
    {
        const Info info = m_Src->GetInfo();
        FileStamp stamp = StampOf(info.path);
        //(a source without a spatial index (a shapefile without .qix) would be read whole for every bucket: the tiles are
        //made from an indexed copy that keeps the feature ids, thrown away after)
        std::string copy;
        if(!m_Src->HasFastSpatialFilter())
        {
            m_State.Say("Indexing a copy of the data (the file has no spatial index)");
            copy = m_Target + ".index.gpkg";
            std::string err;
            bool ok = Source::Translate(info.path,info.layer,copy,"GPKG",[&](double p){ m_State.progress = 0.2 * p; return !m_State.cancel.load(); },err,true);
            std::shared_ptr<Source> c = ok? Source::Open(copy,"",0,err) : nullptr;
            if(!c)
            {
                VSIUnlink(copy.c_str());
                m_State.Say(m_State.cancel? std::string("Stopped") : "The data could not be indexed: " + err);
                return false;
            }
            m_Src = c;
        }
        struct Cleanup
        {
            std::string path;
            ~Cleanup() { if(!path.empty()) VSIUnlink(path.c_str()); }
        } cleanup{copy};
        Box ext = info.extent;
        if(!ext.Valid())
        {
            m_State.Say("The data has no extent (no geometry)");
            return false;
        }
        m_Root.size = std::max(ext.Width(),ext.Height());
        if(!(m_Root.size > 0.0)) m_Root.size = 1.0;
        m_Root.size *= 1.0 + 1e-9;
        m_Root.x0 = ext.minx;
        m_Root.y0 = ext.miny;
        //(the first pass: a grid of counts of the centers, and the features larger than a cell of the grid)
        m_State.Say("Looking where the features are");
        m_Counts.resize(GRID_DEPTH + 1);
        for(int d = 0; d <= GRID_DEPTH; d++) m_Counts[(size_t)(d)].assign((size_t)(1) << (2 * d),0);
        std::vector<std::tuple<double,double,int,int64_t>> large;     // center, depth, id
        int64_t total = std::max<int64_t>(1,info.features), seen = 0;
        m_Src->ForEach(nullptr,"",[&](OGRFeature & f) -> bool
        {
            OGRGeometry * g = f.GetGeometryRef();
            seen++;
            if((seen & 4095) == 0) m_State.progress = (copy.empty()? 0.0 : 0.2) + (copy.empty()? 0.25 : 0.1) * (double)(seen) / (double)(total);
            if(g == nullptr || g->IsEmpty()) return !m_State.cancel.load();
            OGREnvelope e;
            g->getEnvelope(&e);
            double cx = 0.5 * (e.MinX + e.MaxX), cy = 0.5 * (e.MinY + e.MaxY);
            uint64_t k = m_Root.KeyAt(cx,cy,GRID_DEPTH);
            m_Counts[GRID_DEPTH][(size_t)(KeyY(k) * ((int64_t)(1) << GRID_DEPTH) + KeyX(k))]++;
            int d = m_Root.DepthForSize(std::max(e.MaxX - e.MinX,e.MaxY - e.MinY));
            if(d < GRID_DEPTH) large.emplace_back(cx,cy,d,f.GetFID());
            return !m_State.cancel.load();
        });
        if(m_State.cancel) { m_State.Say("Stopped"); return false; }
        for(int d = GRID_DEPTH - 1; d >= 0; d--)
        {
            int64_t n = (int64_t)(1) << d;
            for(int64_t y = 0; y < n; y++)
            {
                for(int64_t x = 0; x < n; x++)
                {
                    uint32_t s = 0;
                    for(int c = 0; c < 4; c++) s += m_Counts[(size_t)(d + 1)][(size_t)((2 * y + (c >> 1)) * 2 * n + 2 * x + (c & 1))];
                    m_Counts[(size_t)(d)][(size_t)(y * n + x)] = s;
                }
            }
        }
        //(the buckets: the first level where no cell holds more than BUCKET_FEATURES; the deepest level: cells of about
        //LEAF_FEATURES where the data is densest)
        int B = GRID_DEPTH;
        for(int d = 0; d <= GRID_DEPTH; d++)
        {
            uint32_t mx = *std::max_element(m_Counts[(size_t)(d)].begin(),m_Counts[(size_t)(d)].end());
            if(mx <= (uint32_t)(BUCKET_FEATURES)) { B = d; break; }
        }
        uint32_t cmax = *std::max_element(m_Counts[GRID_DEPTH].begin(),m_Counts[GRID_DEPTH].end());
        int D = GRID_DEPTH;
        if(cmax > (uint32_t)(LEAF_FEATURES)) D += (int)(std::ceil(std::log((double)(cmax) / (double)(LEAF_FEATURES)) / std::log(4.0)));
        else
        {
            //(sparse data: no deeper than needed for LEAF_FEATURES per cell)
            for(int d = 0; d <= GRID_DEPTH; d++)
            {
                uint32_t mx = *std::max_element(m_Counts[(size_t)(d)].begin(),m_Counts[(size_t)(d)].end());
                if(mx <= (uint32_t)(LEAF_FEATURES)) { D = d; break; }
            }
        }
        D = std::max(B,std::min(MAX_DEPTH,D));
        m_Root.bucket_depth = B;
        m_Root.max_depth = D;
        for(auto & t : large)
        {
            if(std::get<2>(t) < B) m_Upper.emplace_back(m_Root.KeyAt(std::get<0>(t),std::get<1>(t),std::get<2>(t)),std::get<3>(t));
        }
        std::vector<std::tuple<double,double,int,int64_t>>().swap(large);
        std::sort(m_Upper.begin(),m_Upper.end());

        //(the file: a header with the place of the table, the parts, the table at the end)
        std::string tmp = m_Target + ".part";
        m_File = VSIFOpenL(tmp.c_str(),"wb");
        if(m_File == nullptr)
        {
            m_State.Say("The cache file can not be written: " + tmp);
            return false;
        }
        const char magic[10] = "FHVXCACHE";
        uint64_t zero = 0;
        VSIFWriteL(magic,1,10,m_File);
        VSIFWriteL(&CACHE_VERSION,4,1,m_File);
        VSIFWriteL(&zero,8,1,m_File);
        VSIFWriteL(&zero,8,1,m_File);
        m_At = 10 + 4 + 8 + 8;

        //(the buckets in Z order, several at a time; four done siblings make their parent at once, so few summaries wait)
        m_State.Say("Building the tiles");
        std::vector<uint64_t> buckets;
        {
            int64_t n = (int64_t)(1) << B;
            for(int64_t y = 0; y < n; y++)
                for(int64_t x = 0; x < n; x++)
                    if(m_Counts[(size_t)(B)][(size_t)(y * n + x)] > 0) buckets.push_back(NodeKey(B,x,y));
            auto morton = [](uint64_t k)
            {
                uint64_t x = (uint64_t)(KeyX(k)), y = (uint64_t)(KeyY(k)), m = 0;
                for(int i = 0; i < 29; i++) m |= ((x >> i) & 1ull) << (2 * i) | ((y >> i) & 1ull) << (2 * i + 1);
                return m;
            };
            std::sort(buckets.begin(),buckets.end(),[&](uint64_t a, uint64_t b){ return morton(a) < morton(b); });
        }
        struct Done { Summary sum; uint64_t subtree = 0; };
        std::map<uint64_t,Done> waiting;      // summaries of nodes whose parent is not made yet
        std::map<uint64_t,int> pending;       // children still to come per parent
        auto children_with_data = [&](uint64_t k)
        {
            int c = 0;
            for(int i = 0; i < 4; i++) c += CountAt(KeyChild(k,i)) > 0? 1 : 0;
            return c;
        };
        // a node above the buckets is made when all its children with data are done
        std::function<void(uint64_t,Done &&)> finished = [&](uint64_t key, Done && d)
        {
            if(KeyDepth(key) == 0)
            {
                waiting[key] = std::move(d);
                return;
            }
            uint64_t p = KeyParent(key);
            waiting[key] = std::move(d);
            if(!pending.count(p)) pending[p] = children_with_data(p);
            if(--pending[p] > 0) return;
            pending.erase(p);
            std::vector<Summary> ch;
            uint64_t sub = 0;
            for(int i = 0; i < 4; i++)
            {
                auto it = waiting.find(KeyChild(p,i));
                if(it != waiting.end())
                {
                    sub += it->second.subtree;
                    ch.push_back(std::move(it->second.sum));
                    waiting.erase(it);
                }
            }
            std::vector<PartItem> own;
            auto lo = std::lower_bound(m_Upper.begin(),m_Upper.end(),std::make_pair(p,std::numeric_limits<int64_t>::min()));
            std::vector<int64_t> fids;
            for(auto it = lo; it != m_Upper.end() && it->first == p; ++it) fids.push_back(it->second);
            m_Src->ForFids(fids,[&](OGRFeature & f) -> bool
            {
                PartItem it;
                it.fid = f.GetFID();
                it.geometry.reset(f.StealGeometry());
                if(it.geometry) own.push_back(std::move(it));
                return true;
            });
            sub += own.size();
            Done pd;
            pd.subtree = sub;
            pd.sum = FinishNode(p,own,ch,sub);
            finished(p,std::move(pd));
        };
        //(the workers take the next bucket as soon as they are free; the nodes above are made here, as their children come)
        std::atomic<size_t> next{0};
        std::mutex qm;
        std::condition_variable qcv;
        std::deque<std::pair<uint64_t,Done>> ready;
        std::vector<std::thread> workers;
        for(int w = 0; w < m_Threads; w++)
        {
            workers.emplace_back([&]()
            {
                for(;;)
                {
                    size_t i = next++;
                    if(i >= buckets.size() || m_State.cancel) break;
                    Done d;
                    d.sum = BuildBucket(buckets[i],d.subtree);
                    {
                        std::lock_guard<std::mutex> l(qm);
                        ready.emplace_back(buckets[i],std::move(d));
                    }
                    qcv.notify_one();
                }
                std::lock_guard<std::mutex> l(qm);
                qcv.notify_one();
            });
        }
        //(the progress by features, not by buckets: the dense buckets take longer)
        uint64_t total_features = 0, done_features = 0;
        for(uint64_t k : buckets) total_features += CountAt(k);
        size_t done_buckets = 0;
        while(done_buckets < buckets.size() && !m_State.cancel)
        {
            std::deque<std::pair<uint64_t,Done>> got;
            {
                std::unique_lock<std::mutex> l(qm);
                qcv.wait_for(l,std::chrono::milliseconds(200),[&]{ return !ready.empty(); });
                got.swap(ready);
            }
            for(auto & r : got)
            {
                done_features += CountAt(r.first);
                finished(r.first,std::move(r.second));
                done_buckets++;
            }
            m_State.progress = (copy.empty()? 0.25 : 0.3) + (copy.empty()? 0.7 : 0.65) * (double)(done_features) / (double)(std::max<uint64_t>(1,total_features));
        }
        for(std::thread & t : workers) t.join();
        //(every node above the buckets is made when its last child with data is done: the counts of the grid hold the
        //centers of all features, so none can be left waiting)
        if(!m_State.cancel && !pending.empty())
        {
            VSIFCloseL(m_File);
            VSIUnlink(tmp.c_str());
            m_State.Say("The tiles are not complete (internal error)");
            return false;
        }
        if(m_State.cancel)
        {
            VSIFCloseL(m_File);
            VSIUnlink(tmp.c_str());
            m_State.Say("Stopped");
            return false;
        }
        //(the table)
        detail::Writer w;
        w.Put<uint64_t>(stamp.size);
        w.Put<int64_t>(stamp.mtime);
        w.Put<double>(m_Root.x0);
        w.Put<double>(m_Root.y0);
        w.Put<double>(m_Root.size);
        w.Put<int32_t>(m_Root.bucket_depth);
        w.Put<int32_t>(m_Root.max_depth);
        w.Put<int64_t>(info.features);
        w.PutStr(info.layer);
        w.PutStr(info.original);
        w.Put<uint64_t>((uint64_t)(m_Nodes.size()));
        for(auto & kv : m_Nodes)
        {
            const Node & n = kv.second;
            w.Put<uint64_t>(n.key);
            for(const Blob * b : {&n.own,&n.over})
            {
                w.Put<uint64_t>(b->offset);
                w.Put<uint32_t>(b->bytes);
                w.Put<uint32_t>(b->raw);
                w.Put<uint32_t>(b->features);
                w.Put<uint32_t>(b->vertices);
            }
            w.Put<uint64_t>(n.subtree);
        }
        uint64_t table = m_At, tbytes = (uint64_t)(w.b.size());
        bool ok = !m_WriteFailed && VSIFWriteL(w.b.data(),1,w.b.size(),m_File) == w.b.size();
        ok = ok && VSIFSeekL(m_File,14,SEEK_SET) == 0 && VSIFWriteL(&table,8,1,m_File) == 1 && VSIFWriteL(&tbytes,8,1,m_File) == 1;
        ok = VSIFCloseL(m_File) == 0 && ok;
        m_File = nullptr;
        if(!ok)
        {
            VSIUnlink(tmp.c_str());
            m_State.Say("The cache file could not be written (is the disk full?)");
            return false;
        }
        VSIUnlink(m_Target.c_str());
        if(VSIRename(tmp.c_str(),m_Target.c_str()) != 0)
        {
            VSIUnlink(tmp.c_str());
            m_State.Say("The cache file could not be written: " + m_Target);
            return false;
        }
        m_State.progress = 1.0;
        return true;
    }
};

} // namespace fhvec

#endif // FHVECTORTILES_H
