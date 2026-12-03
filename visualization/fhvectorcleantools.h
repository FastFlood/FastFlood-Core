#ifndef FHVECTORCLEANTOOLS_H
#define FHVECTORCLEANTOOLS_H

/*
 * Repairing and smoothing vector data:
 *  - CleanLines:    snaps vertices that are close, splits lines where they cross or touch, removes duplicate and
 *                   zero length segments and short dangles, and joins the pieces between junctions again (as v.clean);
 *                   the pieces keep the attributes of their line
 *  - SmoothShapes:  smooths lines and polygons (Chaikin corner cutting or a sliding average; as v.generalize)
 */

#include "fhgisutil.h"

namespace fhclean
{

using fhgis::XY;
using fhgis::Path;

struct Seg { XY a, b; int fid; };

struct Report { int snapped = 0, splits = 0, duplicates = 0, zero = 0, dangles = 0, pieces = 0; };

// the key of a snapped coordinate
inline std::pair<long long,long long> Key(const XY & p, double tol)
{
    return {(long long)(std::llround(p.first / tol)),(long long)(std::llround(p.second / tol))};
}

inline bool Intersect(const XY & p1, const XY & p2, const XY & p3, const XY & p4, double & t, double & u)
{
    double d = (p2.first - p1.first) * (p4.second - p3.second) - (p2.second - p1.second) * (p4.first - p3.first);
    if(std::fabs(d) < 1e-300) return false;
    t = ((p3.first - p1.first) * (p4.second - p3.second) - (p3.second - p1.second) * (p4.first - p3.first)) / d;
    u = ((p3.first - p1.first) * (p2.second - p1.second) - (p3.second - p1.second) * (p2.first - p1.first)) / d;
    return true;
}

// cleans lines: tol snaps vertices (and splits at ends that touch another line within tol), dangle: removes dangles
// (pieces with a free end that join the rest at a junction) shorter than this
inline std::vector<std::pair<Path,int>> Clean(const std::vector<std::pair<Path,int>> & lines, double tol, double dangle, bool split, Report & rep)
{
    //snapping: every vertex to the first vertex within tol (a grid of cells of tol)
    std::map<std::pair<long long,long long>,std::vector<XY>> grid;
    auto snap = [&](const XY & p) -> XY
    {
        if(tol <= 0) return p;
        long long gx = (long long)(std::floor(p.first / tol)), gy = (long long)(std::floor(p.second / tol));
        for(long long a = gx - 1; a <= gx + 1; a++) for(long long b = gy - 1; b <= gy + 1; b++)
        {
            auto it = grid.find({a,b});
            if(it == grid.end()) continue;
            for(const XY & q : it->second) if(std::hypot(q.first - p.first,q.second - p.second) <= tol) { if(q != p) rep.snapped++; return q; }
        }
        grid[{gx,gy}].push_back(p);
        return p;
    };
    std::vector<Seg> segs;
    for(auto & l : lines)
    {
        Path p;
        for(const XY & v : l.first) p.push_back(snap(v));
        for(size_t i = 0; i + 1 < p.size(); i++)
        {
            if(p[i] == p[i + 1]) { rep.zero++; continue; }
            segs.push_back({p[i],p[i + 1],l.second});
        }
    }
    //splitting where segments cross, and where an end lies on another segment
    if(split && !segs.empty())
    {
        double x0 = 1e300, y0 = 1e300, x1 = -1e300, y1 = -1e300, tl = 0;
        for(auto & s : segs) { x0 = std::min({x0,s.a.first,s.b.first}); y0 = std::min({y0,s.a.second,s.b.second}); x1 = std::max({x1,s.a.first,s.b.first}); y1 = std::max({y1,s.a.second,s.b.second}); tl += std::hypot(s.b.first - s.a.first,s.b.second - s.a.second); }
        double cs = std::max(tol * 4,std::max(2.0 * tl / segs.size(),std::max(x1 - x0,y1 - y0) / 2048.0));
        std::map<std::pair<long long,long long>,std::vector<int>> sg;
        for(size_t i = 0; i < segs.size(); i++)
        {
            auto & s = segs[i];
            long long a0 = (long long)(std::floor((std::min(s.a.first,s.b.first) - tol - x0) / cs)), a1 = (long long)(std::floor((std::max(s.a.first,s.b.first) + tol - x0) / cs));
            long long b0 = (long long)(std::floor((std::min(s.a.second,s.b.second) - tol - y0) / cs)), b1 = (long long)(std::floor((std::max(s.a.second,s.b.second) + tol - y0) / cs));
            for(long long a = a0; a <= a1; a++) for(long long b = b0; b <= b1; b++) sg[{a,b}].push_back((int)(i));
        }
        std::vector<std::vector<double>> cuts(segs.size());
        std::set<std::pair<int,int>> tested;
        for(auto & kv : sg)
        {
            auto & v = kv.second;
            for(size_t x = 0; x < v.size(); x++) for(size_t y = x + 1; y < v.size(); y++)
            {
                int i = std::min(v[x],v[y]), j = std::max(v[x],v[y]);
                if(!tested.insert({i,j}).second) continue;
                const Seg & s = segs[(size_t)(i)], & q = segs[(size_t)(j)];
                double t, u;
                double li = std::hypot(s.b.first - s.a.first,s.b.second - s.a.second), lj = std::hypot(q.b.first - q.a.first,q.b.second - q.a.second);
                double ti = tol / li, tj = tol / lj;
                if(Intersect(s.a,s.b,q.a,q.b,t,u) && t >= -ti && t <= 1 + ti && u >= -tj && u <= 1 + tj)
                {
                    if(t > ti && t < 1 - ti) cuts[(size_t)(i)].push_back(t);
                    if(u > tj && u < 1 - tj) cuts[(size_t)(j)].push_back(u);
                }
                else
                {
                    //(ends that lie on the other segment: parallel touching)
                    auto onto = [&](const Seg & a, const XY & p, double & tt) { double ex = a.b.first - a.a.first, ey = a.b.second - a.a.second, l2 = ex * ex + ey * ey; tt = ((p.first - a.a.first) * ex + (p.second - a.a.second) * ey) / l2; double qx = a.a.first + tt * ex, qy = a.a.second + tt * ey; return std::hypot(p.first - qx,p.second - qy) <= tol; };
                    double tt;
                    if(onto(s,q.a,tt) && tt > ti && tt < 1 - ti) cuts[(size_t)(i)].push_back(tt);
                    if(onto(s,q.b,tt) && tt > ti && tt < 1 - ti) cuts[(size_t)(i)].push_back(tt);
                    if(onto(q,s.a,tt) && tt > tj && tt < 1 - tj) cuts[(size_t)(j)].push_back(tt);
                    if(onto(q,s.b,tt) && tt > tj && tt < 1 - tj) cuts[(size_t)(j)].push_back(tt);
                }
            }
        }
        std::vector<Seg> out;
        for(size_t i = 0; i < segs.size(); i++)
        {
            std::vector<double> ts = cuts[i];
            ts.push_back(0.0); ts.push_back(1.0);
            std::sort(ts.begin(),ts.end());
            ts.erase(std::unique(ts.begin(),ts.end()),ts.end());
            rep.splits += (int)(ts.size()) - 2;
            const Seg & s = segs[i];
            XY prev = s.a;
            for(size_t k = 1; k < ts.size(); k++)
            {
                XY p = k + 1 == ts.size()? s.b : XY(s.a.first + ts[k] * (s.b.first - s.a.first),s.a.second + ts[k] * (s.b.second - s.a.second));
                if(tol > 0) p = snap(p);
                if(p != prev) out.push_back({prev,p,s.fid});
                prev = p;
            }
        }
        segs = out;
    }
    //duplicates
    {
        std::set<std::pair<std::pair<double,double>,std::pair<double,double>>> seen;
        std::vector<Seg> out;
        for(auto & s : segs)
        {
            auto a = s.a < s.b? std::make_pair(s.a,s.b) : std::make_pair(s.b,s.a);
            if(!seen.insert(a).second) { rep.duplicates++; continue; }
            out.push_back(s);
        }
        segs = out;
    }
    //the graph of nodes
    std::map<XY,int> node;
    std::vector<XY> pos;
    auto id = [&](const XY & p) { auto it = node.find(p); if(it != node.end()) return it->second; int k = (int)(pos.size()); node[p] = k; pos.push_back(p); return k; };
    std::vector<std::pair<int,int>> e;
    std::vector<int> efid;
    for(auto & s : segs) { e.push_back({id(s.a),id(s.b)}); efid.push_back(s.fid); }
    std::vector<char> alive(e.size(),1);
    std::vector<std::vector<int>> inc(pos.size());
    for(size_t k = 0; k < e.size(); k++) { inc[(size_t)(e[k].first)].push_back((int)(k)); inc[(size_t)(e[k].second)].push_back((int)(k)); }
    auto deg = [&](int v) { int d = 0; for(int k : inc[(size_t)(v)]) if(alive[(size_t)(k)]) d++; return d; };
    auto other = [&](int k, int v) { return e[(size_t)(k)].first == v? e[(size_t)(k)].second : e[(size_t)(k)].first; };
    auto len = [&](int k) { return std::hypot(pos[(size_t)(e[(size_t)(k)].first)].first - pos[(size_t)(e[(size_t)(k)].second)].first,pos[(size_t)(e[(size_t)(k)].first)].second - pos[(size_t)(e[(size_t)(k)].second)].second); };
    if(dangle > 0)
    {
        for(int pass = 0; pass < 20; pass++)
        {
            int removed = 0;
            for(size_t v = 0; v < pos.size(); v++)
            {
                if(deg((int)(v)) != 1) continue;
                //(walk to a junction)
                std::vector<int> chain;
                int cur = (int)(v), prevk = -1;
                double L = 0;
                while(true)
                {
                    int nk = -1;
                    for(int k : inc[(size_t)(cur)]) if(alive[(size_t)(k)] && k != prevk) { nk = k; break; }
                    if(nk < 0) break;
                    chain.push_back(nk);
                    L += len(nk);
                    cur = other(nk,cur);
                    prevk = nk;
                    if(deg(cur) != 2) break;
                }
                if(L < dangle && deg(cur) >= 3) { for(int k : chain) alive[(size_t)(k)] = 0; removed++; rep.dangles++; }
            }
            if(removed == 0) break;
        }
    }
    //joining the pieces between junctions (and changes of the line they came from)
    std::vector<std::pair<Path,int>> out;
    std::vector<char> used(e.size(),0);
    auto walk = [&](int start, int k0)
    {
        Path p = {pos[(size_t)(start)]};
        int cur = start, k = k0, fid = efid[(size_t)(k0)];
        while(true)
        {
            used[(size_t)(k)] = 1;
            cur = other(k,cur);
            p.push_back(pos[(size_t)(cur)]);
            if(deg(cur) != 2) break;
            int nk = -1;
            for(int q : inc[(size_t)(cur)]) if(alive[(size_t)(q)] && !used[(size_t)(q)]) { nk = q; break; }
            if(nk < 0 || efid[(size_t)(nk)] != fid) break;
            k = nk;
        }
        out.push_back({p,fid});
    };
    for(size_t v = 0; v < pos.size(); v++)
    {
        if(deg((int)(v)) == 2) continue;
        for(int k : inc[v]) if(alive[(size_t)(k)] && !used[(size_t)(k)]) walk((int)(v),k);
    }
    for(size_t v = 0; v < pos.size(); v++) for(int k : inc[v]) if(alive[(size_t)(k)] && !used[(size_t)(k)]) walk((int)(v),k);
    rep.pieces = (int)(out.size());
    return out;
}

// Chaikin corner cutting (closed rings keep their closing vertex), or a sliding average of window vertices
inline Path Smooth(const Path & p, const std::string & method, int iterations, int window, bool closed)
{
    if(p.size() < 3) return p;
    Path q = p;
    if(closed && q.front() == q.back()) q.pop_back();
    if(method == "sliding_average")
    {
        int h = std::max(1,window / 2);
        for(int it = 0; it < iterations; it++)
        {
            Path r = q;
            int n = (int)(q.size());
            for(int i = 0; i < n; i++)
            {
                if(!closed && (i == 0 || i == n - 1)) continue;
                double sx = 0, sy = 0;
                int c = 0;
                for(int k = -h; k <= h; k++)
                {
                    int j = i + k;
                    if(closed) j = ((j % n) + n) % n;
                    else if(j < 0 || j >= n) continue;
                    sx += q[(size_t)(j)].first; sy += q[(size_t)(j)].second; c++;
                }
                r[(size_t)(i)] = {sx / c,sy / c};
            }
            q = r;
        }
    }
    else
    {
        for(int it = 0; it < iterations; it++)
        {
            Path r;
            size_t n = q.size();
            if(!closed) r.push_back(q.front());
            for(size_t i = 0; i < (closed? n : n - 1); i++)
            {
                const XY & a = q[i], & b = q[(i + 1) % n];
                r.push_back({0.75 * a.first + 0.25 * b.first,0.75 * a.second + 0.25 * b.second});
                r.push_back({0.25 * a.first + 0.75 * b.first,0.25 * a.second + 0.75 * b.second});
            }
            if(!closed) r.push_back(q.back());
            q = r;
        }
    }
    if(closed) q.push_back(q.front());
    return q;
}

} // namespace fhclean

// (defined in fhvectorcleantools.cpp: the tools are registered in one file, not compiled in every file that includes
// this one)
void FHRegisterVectorCleanTools();

#endif // FHVECTORCLEANTOOLS_H
