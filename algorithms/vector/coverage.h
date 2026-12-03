#ifndef FHALG_COVERAGE_H
#define FHALG_COVERAGE_H

/*
 * Generalization of a polygon coverage that keeps its topology (in the spirit of v.generalize on a topological map):
 * polygons that share borders (administrative units, land cover polygonized from a raster, parcels) are broken into
 * arcs: the pieces of boundary between nodes (vertices where three or more arcs meet, or where a shared border meets
 * an outer border). Every arc is simplified (Douglas-Peucker with fixed ends, or a tolerance as area of Visvalingam)
 * or smoothed (Chaikin) once, and every polygon is rebuilt from the same arcs, so neighbours keep sharing their border:
 * no gaps and no overlaps appear, unlike simplifying every polygon on its own. Rings without nodes (islands and the
 * holes they fill) are closed arcs; a ring that collapses below 3 points is dropped (with its polygon if it is the
 * outer ring).
 * Vertices are matched exactly after rounding to a snapping distance, so coverages must share their vertices (as
 * polygonized rasters and topological data do).
 */

#include <vector>
#include <map>
#include <unordered_map>
#include <cmath>
#include <cstdint>
#include <algorithm>
#include <string>

namespace fhalg
{

struct P2 { double x = 0, y = 0; };
using Ring2 = std::vector<P2>;                     // open: the last point is not the first
struct Poly2 { std::vector<Ring2> rings; };        // the outer ring, then the holes
using Shape2 = std::vector<Poly2>;                 // a multipolygon

inline double SegDist2(const P2 & p, const P2 & a, const P2 & b)
{
    double dx = b.x - a.x, dy = b.y - a.y, l = dx * dx + dy * dy;
    double t = l > 0? std::clamp(((p.x - a.x) * dx + (p.y - a.y) * dy) / l,0.0,1.0) : 0.0;
    double qx = a.x + t * dx - p.x, qy = a.y + t * dy - p.y;
    return qx * qx + qy * qy;
}

// Douglas-Peucker of an open polyline with fixed ends
inline std::vector<P2> DouglasPeucker(const std::vector<P2> & p, double tol)
{
    if(p.size() <= 2) return p;
    std::vector<char> keep(p.size(),0);
    keep[0] = 1;
    keep[p.size() - 1] = 1;
    std::vector<std::pair<size_t,size_t>> st = {{0,p.size() - 1}};
    double t2 = tol * tol;
    while(!st.empty())
    {
        auto [a,b] = st.back();
        st.pop_back();
        double dm = -1;
        size_t im = a;
        for(size_t i = a + 1; i < b; i++) { double d = SegDist2(p[i],p[a],p[b]); if(d > dm) { dm = d; im = i; } }
        if(dm > t2) { keep[im] = 1; st.push_back({a,im}); st.push_back({im,b}); }
    }
    std::vector<P2> o;
    for(size_t i = 0; i < p.size(); i++) if(keep[i]) o.push_back(p[i]);
    return o;
}

// Visvalingam-Whyatt of an open polyline with fixed ends: removes the point of the smallest triangle until all
// triangles are larger than the area
inline std::vector<P2> Visvalingam(const std::vector<P2> & p, double area)
{
    if(p.size() <= 2) return p;
    std::vector<P2> o = p;
    auto tri = [&](size_t i) { const P2 & a = o[i - 1], & b = o[i], & c = o[i + 1]; return 0.5 * std::fabs((b.x - a.x) * (c.y - a.y) - (c.x - a.x) * (b.y - a.y)); };
    while(o.size() > 2)
    {
        double mn = 1e300;
        size_t im = 0;
        for(size_t i = 1; i + 1 < o.size(); i++) { double t = tri(i); if(t < mn) { mn = t; im = i; } }
        if(mn >= area) break;
        o.erase(o.begin() + (long)(im));
    }
    return o;
}

// Chaikin corner cutting of an open polyline with fixed ends
inline std::vector<P2> Chaikin(std::vector<P2> p, int iterations)
{
    for(int it = 0; it < iterations && p.size() > 2; it++)
    {
        std::vector<P2> o = {p.front()};
        for(size_t i = 0; i + 1 < p.size(); i++)
        {
            const P2 & a = p[i], & b = p[i + 1];
            P2 q{0.75 * a.x + 0.25 * b.x,0.75 * a.y + 0.25 * b.y}, r{0.25 * a.x + 0.75 * b.x,0.25 * a.y + 0.75 * b.y};
            if(i > 0) o.push_back(q);
            if(i + 2 < p.size()) o.push_back(r);
        }
        o.push_back(p.back());
        p = o;
    }
    return p;
}

struct CoverageOptions
{
    std::string method = "douglas";     // douglas, visvalingam, chaikin, douglas+chaikin
    double tolerance = 1.0;             // distance (douglas), area (visvalingam: tolerance^2)
    int iterations = 2;                 // chaikin
    double snap = 0.0;                  // vertices closer than this are the same (0: 1e-9 of the extent)
};

struct CoverageReport { size_t arcs = 0, nodes = 0, vertices_in = 0, vertices_out = 0, rings_dropped = 0, polygons_dropped = 0; };

inline std::vector<Shape2> GeneralizeCoverage(const std::vector<Shape2> & in, const CoverageOptions & opt, CoverageReport & rep)
{
    rep = CoverageReport();
    //the vertices as numbers (rounded to the snapping distance)
    double x0 = 1e300, y0 = 1e300, x1 = -1e300, y1 = -1e300;
    for(auto & s : in) for(auto & p : s) for(auto & r : p.rings) for(auto & q : r) { x0 = std::min(x0,q.x); y0 = std::min(y0,q.y); x1 = std::max(x1,q.x); y1 = std::max(y1,q.y); }
    if(x0 > x1) return in;
    double snap = opt.snap > 0? opt.snap : std::max(1e-12,1e-9 * std::max(x1 - x0,y1 - y0));
    std::map<std::pair<int64_t,int64_t>,int> ids;
    std::vector<P2> pts;
    auto id = [&](const P2 & q)
    {
        std::pair<int64_t,int64_t> k{(int64_t)(std::llround((q.x - x0) / snap)),(int64_t)(std::llround((q.y - y0) / snap))};
        auto it = ids.find(k);
        if(it != ids.end()) return it->second;
        int n = (int)(pts.size());
        ids[k] = n;
        pts.push_back(q);
        return n;
    };
    //every ring as vertex numbers (no repeats, no closing point)
    struct RingRef { size_t s, p, r; std::vector<int> v; };
    std::vector<RingRef> rings;
    for(size_t s = 0; s < in.size(); s++) for(size_t p = 0; p < in[s].size(); p++) for(size_t r = 0; r < in[s][p].rings.size(); r++)
    {
        RingRef rr{s,p,r,{}};
        for(const P2 & q : in[s][p].rings[r]) { int i = id(q); if(rr.v.empty() || rr.v.back() != i) rr.v.push_back(i); rep.vertices_in++; }
        while(rr.v.size() > 1 && rr.v.front() == rr.v.back()) rr.v.pop_back();
        rings.push_back(rr);
    }
    //the neighbours of every vertex (over all rings): a node has not exactly 2
    std::vector<std::vector<int>> nb(pts.size());
    for(auto & rr : rings)
    {
        size_t n = rr.v.size();
        for(size_t i = 0; i < n && n >= 2; i++)
        {
            int a = rr.v[i], b = rr.v[(i + 1) % n];
            if(std::find(nb[(size_t)a].begin(),nb[(size_t)a].end(),b) == nb[(size_t)a].end()) nb[(size_t)a].push_back(b);
            if(std::find(nb[(size_t)b].begin(),nb[(size_t)b].end(),a) == nb[(size_t)b].end()) nb[(size_t)b].push_back(a);
        }
    }
    std::vector<char> node(pts.size(),0);
    for(size_t i = 0; i < pts.size(); i++) if(nb[i].size() != 2) { node[i] = 1; rep.nodes++; }
    //the arcs, simplified once each (by the sequence of vertices, either way round)
    std::map<std::vector<int>,std::vector<P2>> done;
    auto simplify = [&](const std::vector<P2> & a) -> std::vector<P2>
    {
        std::vector<P2> o = a;
        if(opt.method == "douglas" || opt.method == "douglas+chaikin") o = DouglasPeucker(o,opt.tolerance);
        else if(opt.method == "visvalingam") o = Visvalingam(o,opt.tolerance * opt.tolerance);
        if(opt.method == "chaikin" || opt.method == "douglas+chaikin") o = Chaikin(o,opt.iterations);
        return o;
    };
    auto arc = [&](const std::vector<int> & seq) -> std::vector<P2>
    {
        std::vector<int> rev(seq.rbegin(),seq.rend());
        bool flip = rev < seq;
        const std::vector<int> & key = flip? rev : seq;
        auto it = done.find(key);
        if(it == done.end())
        {
            std::vector<P2> a;
            for(int i : key) a.push_back(pts[(size_t)i]);
            std::vector<P2> o;
            if(key.front() == key.back() && key.size() > 3)
            {
                //(a closed arc: split at the vertex farthest from the start, so both halves have fixed ends)
                size_t im = 1;
                double dm = -1;
                for(size_t i = 1; i + 1 < a.size(); i++) { double d = (a[i].x - a[0].x) * (a[i].x - a[0].x) + (a[i].y - a[0].y) * (a[i].y - a[0].y); if(d > dm) { dm = d; im = i; } }
                std::vector<P2> h1(a.begin(),a.begin() + (long)(im) + 1), h2(a.begin() + (long)(im),a.end());
                o = simplify(h1);
                std::vector<P2> o2 = simplify(h2);
                o.insert(o.end(),o2.begin() + 1,o2.end());
            }
            else o = simplify(a);
            it = done.emplace(key,o).first;
            rep.arcs++;
        }
        std::vector<P2> o = it->second;
        if(flip) std::reverse(o.begin(),o.end());
        return o;
    };
    //every ring rebuilt from its arcs
    std::vector<Shape2> out(in.size());
    for(size_t s = 0; s < in.size(); s++) { out[s].resize(in[s].size()); for(size_t p = 0; p < in[s].size(); p++) out[s][p].rings.resize(in[s][p].rings.size()); }
    for(auto & rr : rings)
    {
        size_t n = rr.v.size();
        Ring2 res;
        if(n >= 3)
        {
            //(start at a node; a ring without nodes starts at its smallest vertex number, the same for both sides)
            size_t st = n;
            for(size_t i = 0; i < n; i++) if(node[(size_t)(rr.v[i])]) { st = i; break; }
            if(st == n) st = (size_t)(std::min_element(rr.v.begin(),rr.v.end()) - rr.v.begin());
            std::vector<int> seq = {rr.v[st]};
            for(size_t k = 1; k <= n; k++)
            {
                int v = rr.v[(st + k) % n];
                seq.push_back(v);
                if(node[(size_t)v] || k == n)
                {
                    std::vector<P2> a = arc(seq);
                    res.insert(res.end(),a.begin(),a.end() - 1);
                    seq = {v};
                }
            }
        }
        if(res.size() < 3) { rep.rings_dropped++; continue; }
        rep.vertices_out += res.size();
        out[rr.s][rr.p].rings[rr.r] = res;
    }
    //(dropped rings: a polygon without its outer ring goes, holes that went are removed)
    for(auto & s : out)
    {
        Shape2 keep;
        for(auto & p : s)
        {
            if(p.rings.empty() || p.rings[0].size() < 3) { rep.polygons_dropped++; continue; }
            Poly2 q;
            for(auto & r : p.rings) if(r.size() >= 3) q.rings.push_back(r);
            keep.push_back(q);
        }
        s = keep;
    }
    return out;
}

}

#endif
