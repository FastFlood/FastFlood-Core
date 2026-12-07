#ifndef FHSTREAMTOOLS_H
#define FHSTREAMTOOLS_H

/*
 * Hydrology on flow networks with one or more directions per cell (fhflownetwork.h: an elevation model, a drain
 * direction map, or the 4 flow fractions of FastFlood):
 *  - Watershed:          r.watershed: accumulation through depressions (priority flood), drain directions,
 *                        streams, basins, half basins, the RUSLE LS and S factors
 *  - FlowAccumulation:   sum, maximum, minimum or average of a material over the network
 *  - OutletCatchments:   catchments of outlets (points or a map of ids, snapped to the streams) with the share of
 *                        every cell that reaches an outlet (several flow directions)
 *  - StreamExtract:      streams from an upstream area, as segments with ids
 *  - HeightAboveStream:  the height above and the distance (along the flow) to the nearest stream (HAND)
 *  - StreamOrders:       Strahler, Horton, Shreve, Hack and topological orders (r.stream.order)
 *  - SnapToStream:       outlets moved to the largest accumulation within a radius (r.stream.snap)
 *  - FlowPath:           the paths of water from points down the terrain, as lines (r.drain)
 *  - LongestFlowPath:    the longest flow path of the catchment of every outlet (r.accumulate, r.lfp)
 *  - BasinStatistics:    the shape, relief, hypsometry, drainage density and time of concentration (r.basin)
 *  - Lake:               a lake filled from a point up to a water level (r.lake)
 *  - ShallowLandslide:   the stability of the soil on slopes with the wetness from the upslope area (SHALSTAB,
 *                        SINMAP; the infinite slope)
 *  - SlopeUnits:         slope units, half basins split until the aspect is uniform (Alvioli et al. 2016)
 */

#include "fhflownetwork.h"
#include <unordered_map>

namespace fhstream
{

using fhflow::Network;

// the cells with a value of a map (true) or of an accumulation at least the threshold
inline std::vector<char> StreamsOf(const Network & n, const GeoMapf * streams, const std::vector<double> & area, double threshold)
{
    std::vector<char> s(n.N(),0);
    for(size_t i = 0; i < n.N(); i++)
    {
        if(!n.valid[i]) continue;
        if(streams) { float v = streams->data[(int)(i) / n.C][(int)(i) % n.C]; s[i] = !fhgis::IsMV(v) && v != 0.0f; }
        else s[i] = std::isfinite(area[i]) && area[i] >= threshold;
    }
    return s;
}

// the upstream area (m²) of every cell
inline std::vector<double> AreaOf(const Network & n)
{
    std::vector<double> a = fhflow::Accumulate(n,{},"sum");
    for(double & v : a) v *= n.dx * n.dy;
    return a;
}

// stream segments along the dominant directions: a segment starts at a source or below a junction
inline std::vector<int> Segments(const Network & n, const std::vector<char> & stream, int & count)
{
    std::vector<int> id(n.N(),0);
    std::vector<int> nup(n.N(),0), up1(n.N(),-1);
    for(size_t i = 0; i < n.N(); i++)
    {
        if(!stream[i]) continue;
        int p = n.parent[i];
        if(p >= 0 && stream[(size_t)(p)]) { nup[(size_t)(p)]++; up1[(size_t)(p)] = (int)(i); }
    }
    count = 0;
    for(int i : n.order)
    {
        if(!stream[(size_t)(i)]) continue;
        if(nup[(size_t)(i)] == 1) id[(size_t)(i)] = id[(size_t)(up1[(size_t)(i)])];
        else id[(size_t)(i)] = ++count;
    }
    return id;
}

// the stream cells upstream of every stream cell (along the dominant directions)
inline std::vector<std::vector<int>> StreamUpstream(const Network & n, const std::vector<char> & stream)
{
    std::vector<std::vector<int>> up(n.N());
    for(size_t i = 0; i < n.N(); i++)
    {
        if(!stream[i]) continue;
        int p = n.parent[i];
        if(p >= 0 && stream[(size_t)(p)]) up[(size_t)(p)].push_back((int)(i));
    }
    return up;
}

inline double StepLength(const Network & n, int a, int b)
{
    return std::hypot((a / n.C - b / n.C) * n.dy,(a % n.C - b % n.C) * n.dx);
}

// orders of the stream cells: strahler, horton, shreve, hack, topological
inline std::vector<int> Orders(const Network & n, const std::vector<char> & stream, const std::string & method)
{
    size_t N = n.N();
    std::vector<std::vector<int>> up = StreamUpstream(n,stream);
    std::vector<int> strahler(N,0), shreve(N,0);
    std::vector<double> ulen(N,0.0);
    for(int i : n.order)
    {
        if(!stream[(size_t)(i)]) continue;
        int mx = 0, cnt = 0, sh = 0;
        double ul = 0;
        for(int u : up[(size_t)(i)])
        {
            int o = strahler[(size_t)(u)];
            if(o > mx) { mx = o; cnt = 1; } else if(o == mx) cnt++;
            sh += shreve[(size_t)(u)];
            ul = std::max(ul,ulen[(size_t)(u)] + StepLength(n,u,i));
        }
        strahler[(size_t)(i)] = up[(size_t)(i)].empty()? 1 : (cnt >= 2? mx + 1 : mx);
        shreve[(size_t)(i)] = up[(size_t)(i)].empty()? 1 : sh;
        ulen[(size_t)(i)] = ul;
    }
    if(method == "strahler") return strahler;
    if(method == "shreve") return shreve;
    std::vector<int> res(N,0);
    //from the outlets up (reverse order)
    for(auto it = n.order.rbegin(); it != n.order.rend(); ++it)
    {
        int i = *it;
        if(!stream[(size_t)(i)]) continue;
        int p = n.parent[(size_t)(i)];
        bool outlet = p < 0 || !stream[(size_t)(p)];
        if(outlet) res[(size_t)(i)] = method == "horton"? strahler[(size_t)(i)] : 1;
        const std::vector<int> & u = up[(size_t)(i)];
        if(u.empty()) continue;
        //(the main branch: the highest Strahler order, then the longest)
        int main = u[0];
        for(int k : u)
        {
            bool better = method == "hack"? ulen[(size_t)(k)] + StepLength(n,k,i) > ulen[(size_t)(main)] + StepLength(n,main,i)
                                          : (strahler[(size_t)(k)] > strahler[(size_t)(main)] || (strahler[(size_t)(k)] == strahler[(size_t)(main)] && ulen[(size_t)(k)] > ulen[(size_t)(main)]));
            if(better) main = k;
        }
        for(int k : u)
        {
            if(method == "hack") res[(size_t)(k)] = k == main? res[(size_t)(i)] : res[(size_t)(i)] + 1;
            else if(method == "horton") res[(size_t)(k)] = k == main? res[(size_t)(i)] : strahler[(size_t)(k)];
            else res[(size_t)(k)] = u.size() > 1? res[(size_t)(i)] + 1 : res[(size_t)(i)];
        }
    }
    return res;
}

// outlets of a tool: a map of ids (> 0) or points (snapped within a radius to the largest upstream area)
inline bool Outlets(ToolContext & ctx, const Network & n, const GeoMapf * like, const std::vector<double> & area, std::vector<int> & target, std::vector<std::pair<int,int>> & cells)
{
    target.assign(n.N(),0);
    GeoMapf * om = ctx.args.GetData<GeoMapf>("outlets_map");
    ShapeFile * pts = ctx.args.GetData<ShapeFile>("outlets");
    double radius = ctx.args.GetNumber("snap",0.0);
    if(om)
    {
        if(!fhgis::SameGrid(om,like)) { ctx.error = "The map of outlets needs the rows and columns of the network"; return false; }
        for(int r = 0; r < n.R; r++) for(int c = 0; c < n.C; c++)
        {
            float v = om->data[r][c];
            if(!fhgis::IsMV(v) && v > 0) { target[(size_t)(n.Index(r,c))] = (int)(v); cells.push_back({r,c}); }
        }
    }
    else if(pts)
    {
        bool w = false;
        ShapeFile * p = fhgis::LikeMap(pts,like,w);
        std::vector<fhgis::XY> xy = fhgis::FeaturePoints(p);
        fhgis::Free(p,w);
        int id = 0;
        int rad = (int)(std::ceil(radius / std::min(n.dx,n.dy)));
        for(auto & q : xy)
        {
            id++;
            int r, c;
            if(!std::isfinite(q.first) || !fhgis::CellOf(like,q.first,q.second,r,c)) { ctx.Log("Outlet " + std::to_string(id) + " is outside the map"); continue; }
            int br = r, bc = c;
            double best = area.empty()? 0 : (std::isfinite(area[(size_t)(n.Index(r,c))])? area[(size_t)(n.Index(r,c))] : -1);
            for(int a = -rad; a <= rad; a++) for(int b = -rad; b <= rad; b++)
            {
                int rr = r + a, cc = c + b;
                if(rr < 0 || cc < 0 || rr >= n.R || cc >= n.C || std::hypot(a * n.dy,b * n.dx) > radius) continue;
                double v = area[(size_t)(n.Index(rr,cc))];
                if(std::isfinite(v) && v > best) { best = v; br = rr; bc = cc; }
            }
            if(!n.valid[(size_t)(n.Index(br,bc))]) continue;
            target[(size_t)(n.Index(br,bc))] = id;
            cells.push_back({br,bc});
        }
    }
    else { ctx.error = "Give outlets (points) or a map of outlets (ids)"; return false; }
    if(cells.empty()) { ctx.error = "No outlets on the map"; return false; }
    return true;
}

// slope (radians) with the kernel of Horn
inline std::vector<double> SlopeOf(const GeoMapf * dem)
{
    int R = dem->nrRows(), C = dem->nrCols();
    double dx, dy;
    fhgis::CellMeters(dem,dx,dy);
    std::vector<double> s((size_t)(R) * C,std::nan(""));
    auto z = [&](int r, int c, float self) { r = std::clamp(r,0,R - 1); c = std::clamp(c,0,C - 1); float v = dem->data[r][c]; return fhgis::IsMV(v)? self : v; };
    fhgis::ParallelRows(R,[&](int r)
    {
        for(int c = 0; c < C; c++)
        {
            float o = dem->data[r][c];
            if(fhgis::IsMV(o)) continue;
            double gx = ((z(r - 1,c + 1,o) + 2 * z(r,c + 1,o) + z(r + 1,c + 1,o)) - (z(r - 1,c - 1,o) + 2 * z(r,c - 1,o) + z(r + 1,c - 1,o))) / (8 * dx);
            double gy = ((z(r - 1,c - 1,o) + 2 * z(r - 1,c,o) + z(r - 1,c + 1,o)) - (z(r + 1,c - 1,o) + 2 * z(r + 1,c,o) + z(r + 1,c + 1,o))) / (8 * dy);
            s[(size_t)(r) * C + c] = std::atan(std::hypot(gx,gy));
        }
    });
    return s;
}
inline std::vector<double> AspectOf(const GeoMapf * dem)
{
    int R = dem->nrRows(), C = dem->nrCols();
    double dx, dy;
    fhgis::CellMeters(dem,dx,dy);
    std::vector<double> s((size_t)(R) * C,std::nan(""));
    auto z = [&](int r, int c, float self) { r = std::clamp(r,0,R - 1); c = std::clamp(c,0,C - 1); float v = dem->data[r][c]; return fhgis::IsMV(v)? self : v; };
    for(int r = 0; r < R; r++) for(int c = 0; c < C; c++)
    {
        float o = dem->data[r][c];
        if(fhgis::IsMV(o)) continue;
        double gx = ((z(r - 1,c + 1,o) + 2 * z(r,c + 1,o) + z(r + 1,c + 1,o)) - (z(r - 1,c - 1,o) + 2 * z(r,c - 1,o) + z(r + 1,c - 1,o))) / (8 * dx);
        double gy = ((z(r - 1,c - 1,o) + 2 * z(r - 1,c,o) + z(r - 1,c + 1,o)) - (z(r + 1,c - 1,o) + 2 * z(r + 1,c,o) + z(r + 1,c + 1,o))) / (8 * dy);
        if(std::hypot(gx,gy) < 1e-9) continue;
        double a = std::atan2(-gx,-gy);
        if(a < 0) a += 2 * 3.14159265358979;
        s[(size_t)(r) * C + c] = a;
    }
    return s;
}

// half basins: the cells that drain to a stream segment, split into its two sides (labels 2 id - 1 and 2 id), cells
// that leave the area without a stream get the label of their exit. Only the given cells are visited (in the order of
// the network, upstream first), with work arrays that are kept between calls: the cost is that of the cells, not of the
// map, so slope units split many small parts quickly. The labels are in w.hb; Clear(cells) resets the work arrays.
struct HalfBasinWork
{
    std::vector<char> s;
    std::vector<int> seg, nup, up1, hb;
    void Size(size_t N) { if(s.size() != N) { s.assign(N,0); seg.assign(N,0); nup.assign(N,0); up1.assign(N,-1); hb.assign(N,0); } }
    void Clear(const std::vector<int> & cells) { for(int i : cells) { size_t k = (size_t)(i); s[k] = 0; seg[k] = 0; nup[k] = 0; up1[k] = -1; hb[k] = 0; } }
};
inline void HalfBasinsOf(const Network & n, const std::vector<int> & cells, const std::vector<char> & stream, const std::vector<char> & inside, HalfBasinWork & w, int & labels)
{
    w.Size(n.N());
    for(int i : cells) w.s[(size_t)(i)] = stream[(size_t)(i)] && inside[(size_t)(i)];
    int nseg = 0;
    for(int i : cells)
    {
        if(!w.s[(size_t)(i)]) continue;
        int p = n.parent[(size_t)(i)];
        if(p >= 0 && w.s[(size_t)(p)]) { w.nup[(size_t)(p)]++; w.up1[(size_t)(p)] = i; }
    }
    for(int i : cells) if(w.s[(size_t)(i)]) w.seg[(size_t)(i)] = w.nup[(size_t)(i)] == 1? w.seg[(size_t)(w.up1[(size_t)(i)])] : ++nseg;
    std::unordered_map<int,int> exits;
    labels = 2 * nseg;
    auto dirAt = [&](int p, double & ex, double & ey)
    {
        //(the direction of the stream at p: to its next cell, else from the stream cell above it)
        int q = n.parent[(size_t)(p)];
        if(q >= 0) { ex = (q % n.C - p % n.C) * n.dx; ey = -(q / n.C - p / n.C) * n.dy; return; }
        for(int k = n.istart[(size_t)(p)]; k < n.istart[(size_t)(p) + 1]; k++)
        {
            int u = n.ifrom[(size_t)(k)];
            if(w.s[(size_t)(u)]) { ex = (p % n.C - u % n.C) * n.dx; ey = -(p / n.C - u / n.C) * n.dy; return; }
        }
        ex = 1; ey = 0;
    };
    for(auto it = cells.rbegin(); it != cells.rend(); ++it)
    {
        int i = *it;
        if(!inside[(size_t)(i)] || n.level[(size_t)(i)] < 0) continue;
        if(w.s[(size_t)(i)]) { w.hb[(size_t)(i)] = 2 * w.seg[(size_t)(i)] - 1; continue; }
        int p = n.parent[(size_t)(i)];
        if(p < 0 || !inside[(size_t)(p)])
        {
            auto e = exits.find(p);
            if(e == exits.end()) e = exits.insert({p,++labels}).first;
            w.hb[(size_t)(i)] = e->second;
            continue;
        }
        if(w.s[(size_t)(p)])
        {
            double ex, ey;
            dirAt(p,ex,ey);
            double vx = (i % n.C - p % n.C) * n.dx, vy = -(i / n.C - p / n.C) * n.dy;
            double cr = ex * vy - ey * vx;
            w.hb[(size_t)(i)] = cr > 0? 2 * w.seg[(size_t)(p)] - 1 : 2 * w.seg[(size_t)(p)];
        }
        else w.hb[(size_t)(i)] = w.hb[(size_t)(p)];
    }
}
// the half basins of all cells inside (labels per cell, 0 outside)
inline std::vector<int> HalfBasins(const Network & n, const std::vector<char> & stream, const std::vector<char> & inside, int & labels)
{
    std::vector<int> cells;
    for(int i : n.order) if(inside[(size_t)(i)]) cells.push_back(i);
    HalfBasinWork w;
    HalfBasinsOf(n,cells,stream,inside,w,labels);
    return w.hb;
}

// the circular variance of an aspect (1 - the length of the mean direction)
inline double CircularVariance(const std::vector<int> & cells, const std::vector<double> & aspect)
{
    double sx = 0, sy = 0;
    int n = 0;
    for(int i : cells) { double a = aspect[(size_t)(i)]; if(!std::isfinite(a)) continue; sx += std::sin(a); sy += std::cos(a); n++; }
    if(n == 0) return 0.0;
    return 1.0 - std::hypot(sx,sy) / n;
}

// slope units (Alvioli et al. 2016): half basins of streams from an upstream area threshold, split again with the
// threshold times the reduction factor until a unit is smaller than area_min or its circular variance of the aspect
// is below cv_min; units smaller than clean_size are merged with the neighbour they share the longest border with
inline std::vector<int> SlopeUnits(const GeoMapf * dem, double threshold, double area_min, double cv_min, double rf, int iterations, double clean_size, int & units, std::vector<double> * cv_out = nullptr)
{
    Network n = fhflow::FromDem(dem,"d8");
    size_t N = n.N();
    double ca = n.dx * n.dy;
    std::vector<double> area = AreaOf(n);
    std::vector<double> aspect = AspectOf(dem);
    std::vector<int> unit(N,0);
    struct Job { std::vector<int> cells; double t; int it; };
    std::vector<Job> jobs;
    HalfBasinWork work;
    {
        //(the cells in the order of the network: the parts of a job keep it)
        Job j;
        for(int i : n.order) if(n.valid[(size_t)(i)]) j.cells.push_back(i);
        for(size_t i = 0; i < N; i++) if(n.valid[i] && n.level[i] < 0) j.cells.push_back((int)(i));   //(cells in loops: one part)
        j.t = threshold;
        j.it = 0;
        jobs.push_back(j);
    }
    int next = 0;
    std::vector<char> inside(N,0), stream(N,0);
    size_t assigned = 0, steps = 0;
    //(when cancelled the parts not split yet stay whole: every cell keeps a unit)
    bool stop = false;
    while(!jobs.empty())
    {
        if(!stop && ((++steps) & 63) == 0 && !fhgis::Tick(0.9 * assigned / std::max<size_t>(1,N))) stop = true;
        Job j = std::move(jobs.back());
        jobs.pop_back();
        double a = j.cells.size() * ca;
        double cv = stop? 0.0 : CircularVariance(j.cells,aspect);
        if(stop || a <= area_min || cv <= cv_min || j.it >= iterations || j.t < 2 * ca)
        {
            next++;
            for(int i : j.cells) unit[(size_t)(i)] = next;
            assigned += j.cells.size();
            continue;
        }
        for(int i : j.cells) { inside[(size_t)(i)] = 1; stream[(size_t)(i)] = area[(size_t)(i)] >= j.t; }
        int labels = 0;
        HalfBasinsOf(n,j.cells,stream,inside,work,labels);
        std::map<int,std::vector<int>> parts;
        for(int i : j.cells) parts[work.hb[(size_t)(i)]].push_back(i);
        work.Clear(j.cells);
        for(int i : j.cells) { inside[(size_t)(i)] = 0; stream[(size_t)(i)] = 0; }
        if(parts.size() <= 1)
        {
            j.t *= rf; j.it++;
            jobs.push_back(std::move(j));
            continue;
        }
        for(auto & kv : parts)
        {
            Job k;
            k.cells = std::move(kv.second);
            k.t = j.t * rf;
            k.it = j.it + 1;
            jobs.push_back(std::move(k));
        }
    }
    //merging the small units into the neighbour with the longest common border
    if(clean_size > 0)
    {
        for(int pass = 0; pass < 10; pass++)
        {
            //(sizes per unit; borders only of the small units)
            std::vector<size_t> size((size_t)(next) + 1,0);
            for(size_t i = 0; i < N; i++) if(unit[i] > 0) size[(size_t)(unit[i])]++;
            std::vector<char> small((size_t)(next) + 1,0);
            bool any = false;
            for(int u = 1; u <= next; u++) if(size[(size_t)(u)] > 0 && size[(size_t)(u)] * ca < clean_size) { small[(size_t)(u)] = 1; any = true; }
            if(!any) break;
            std::unordered_map<int,std::map<int,int>> border;
            auto add = [&](int u, int v) { if(v > 0 && v != u) { if(small[(size_t)(u)]) border[u][v]++; if(small[(size_t)(v)]) border[v][u]++; } };
            for(int r = 0; r < n.R; r++) for(int c = 0; c < n.C; c++)
            {
                int u = unit[(size_t)(n.Index(r,c))];
                if(u <= 0) continue;
                if(c + 1 < n.C) add(u,unit[(size_t)(n.Index(r,c + 1))]);
                if(r + 1 < n.R) add(u,unit[(size_t)(n.Index(r + 1,c))]);
            }
            std::map<int,int> into;
            for(int u = 1; u <= next; u++)
            {
                if(!small[(size_t)(u)]) continue;
                auto b = border.find(u);
                if(b == border.end()) continue;
                int best = -1, bl = -1;
                for(auto & e : b->second) if(e.second > bl && into.find(e.first) == into.end()) { bl = e.second; best = e.first; }
                if(best > 0) into[u] = best;
            }
            if(into.empty()) break;
            std::vector<int> to((size_t)(next) + 1,0);
            for(auto & kv : into) to[(size_t)(kv.first)] = kv.second;
            for(size_t i = 0; i < N; i++) if(unit[i] > 0 && to[(size_t)(unit[i])] > 0) unit[i] = to[(size_t)(unit[i])];
        }
    }
    //(numbered 1..units)
    std::vector<int> renum((size_t)(next) + 1,0);
    int k = 0;
    for(size_t i = 0; i < N; i++) if(unit[i] > 0 && renum[(size_t)(unit[i])] == 0) renum[(size_t)(unit[i])] = ++k;
    for(size_t i = 0; i < N; i++) if(unit[i] > 0) unit[i] = renum[(size_t)(unit[i])];
    units = k;
    if(cv_out)
    {
        std::vector<std::vector<int>> cells((size_t)(units) + 1);
        for(size_t i = 0; i < N; i++) if(unit[i] > 0) cells[(size_t)(unit[i])].push_back((int)(i));
        cv_out->assign(N,std::nan(""));
        for(int u = 1; u <= units; u++) { double v = CircularVariance(cells[(size_t)(u)],aspect); for(int i : cells[(size_t)(u)]) (*cv_out)[(size_t)(i)] = v; }
    }
    return unit;
}

// the infinite slope with the wetness of TOPMODEL: the factor of safety, the wetness, the critical recharge (mm/day)
// and the stability class (1 unconditionally unstable, 2 unstable at the recharge, 3 stable at the recharge,
// 4 unconditionally stable)
struct Stability { double fs, wetness, critical, cls; };
inline Stability InfiniteSlope(double slope, double sca, double cohesion_pa, double phi_deg, double depth, double rho_s, double transmissivity, double recharge_mm)
{
    const double g = 9.81, rho_w = 1000.0;
    Stability s;
    double th = std::max(slope,1e-6);
    double tphi = std::tan(phi_deg * 3.14159265358979 / 180.0);
    double c2 = std::cos(th) * std::cos(th);
    double q = recharge_mm / 1000.0;
    double w = std::min(1.0,q * sca / (transmissivity * std::sin(th)));
    auto fs = [&](double wet) { return (cohesion_pa + (rho_s - wet * rho_w) * g * depth * c2 * tphi) / (rho_s * g * depth * std::sin(th) * std::cos(th)); };
    s.fs = fs(w);
    s.wetness = w;
    double f0 = fs(0.0), f1 = fs(1.0);
    double wc = (cohesion_pa + rho_s * g * depth * c2 * tphi - rho_s * g * depth * std::sin(th) * std::cos(th)) / (rho_w * g * depth * c2 * tphi);
    s.critical = f1 >= 1.0? std::nan("") : (f0 < 1.0? 0.0 : wc * transmissivity * std::sin(th) / sca * 1000.0);
    s.cls = f0 < 1.0? 1 : (f1 >= 1.0? 4 : (s.fs < 1.0? 2 : 3));
    return s;
}

// a lake from seed cells up to a level: the depth of the connected cells below the level
inline GeoMapf * Lake(const GeoMapf * dem, double level, const std::vector<std::pair<int,int>> & seeds, double & area, double & volume)
{
    int R = dem->nrRows(), C = dem->nrCols();
    double dx, dy;
    fhgis::CellMeters(dem,dx,dy);
    GeoMapf * d = fhgis::NewMV(dem);
    std::vector<char> seen((size_t)(R) * C,0);
    std::vector<std::pair<int,int>> st;
    for(auto & s : seeds)
    {
        float z = dem->data[s.first][s.second];
        if(fhgis::IsMV(z) || z >= level) continue;
        seen[(size_t)(s.first) * C + s.second] = 1;
        st.push_back(s);
    }
    area = volume = 0;
    static const int DR[8] = {-1,-1,0,1,1,1,0,-1}, DC[8] = {0,1,1,1,0,-1,-1,-1};
    while(!st.empty())
    {
        auto p = st.back();
        st.pop_back();
        float z = dem->data[p.first][p.second];
        d->data[p.first][p.second] = (float)(level - z);
        area += dx * dy;
        volume += (level - z) * dx * dy;
        for(int k = 0; k < 8; k++)
        {
            int rr = p.first + DR[k], cc = p.second + DC[k];
            if(rr < 0 || cc < 0 || rr >= R || cc >= C) continue;
            size_t j = (size_t)(rr) * C + cc;
            if(seen[j]) continue;
            float zz = dem->data[rr][cc];
            if(fhgis::IsMV(zz) || zz >= level) continue;
            seen[j] = 1;
            st.push_back({rr,cc});
        }
    }
    return d;
}

// the path of the dominant direction from a cell to the end of the network
inline std::vector<int> PathDown(const Network & n, int i, size_t max_cells)
{
    std::vector<int> p;
    while(i >= 0 && p.size() < max_cells)
    {
        p.push_back(i);
        i = n.parent[(size_t)(i)];
    }
    return p;
}

} // namespace fhstream

// (defined in fhstreamtools.cpp: the tools are registered in one file, not compiled in every file that includes
// this one)
void FHRegisterStreamTools();

#endif // FHSTREAMTOOLS_H
