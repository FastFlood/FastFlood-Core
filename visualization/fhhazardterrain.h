#ifndef FHHAZARDTERRAIN_H
#define FHHAZARDTERRAIN_H
/*
 * Terrain for hazard models:
 *  - BreachDepressions: least-cost breaching of depressions (Lindsay 2016): from every pit a cheapest path (the least
 *    lowering of the terrain) to a lower cell or the edge is cut into the elevation, so flow follows roads, culverts
 *    and narrow valleys instead of filling the depression; pits that need a cut deeper or longer than allowed are
 *    filled (or left)
 *  - BurnCulverts: where streams cross roads, a culvert is cut through the road embankment, from the stream above the
 *    road to the stream below it
 *  - LandslideSusceptibility: the susceptibility workflow: mapping units (cells or slope units), statistics of the
 *    factors per unit, the factor of safety of the FastSlide model (infinite slope, with the water table and an
 *    earthquake), a model (logistic regression, random forest, boosting) trained on a landslide inventory, validation on
 *    units left out (ROC curve and AUC), the susceptibility and its classes
 */
#include <vector>
#include <queue>
#include <cmath>
#include <algorithm>
#include <random>
#include "fhgisutil.h"
#include "fhflownetwork.h"
#include "fhstreamtools.h"
#include "fhstream.h"
#include "fhml.h"
#include "../algorithms/rasteralgorithms/derivatives.h"
#include "../algorithms/rasteralgorithms/priorityflood.h"
#include "../model/fastslide/stability.h"

namespace fhhazterrain
{

using fhgis::IsMV;

// --- breaching -------------------------------------------------------------------------------------------------------

struct BreachResult { int pits = 0, breached = 0, filled = 0, left = 0; double cut_volume = 0; };

// least-cost breaching: max_length (cells) and max_depth (m) limit a cut (0: no limit); fill: pits that can not be
// breached are filled; eps: the drop per cell along a cut (m)
inline std::vector<float> Breach(const GeoMapf * dem, int max_length, double max_depth, bool fill, double eps, BreachResult & res)
{
    int R = dem->nrRows(), C = dem->nrCols();
    size_t N = (size_t)(R) * C;
    std::vector<float> z(N);
    for(int r = 0; r < R; r++) for(int c = 0; c < C; c++) { float v = dem->data[r][c]; z[(size_t)(r) * C + c] = IsMV(v)? NAN : v; }
    double dx = std::fabs(dem->cellSizeX()), dy = std::fabs(dem->cellSizeY());
    const int DR[8] = {-1,-1,-1,0,0,1,1,1}, DC[8] = {-1,0,1,-1,1,-1,0,1};
    auto edge = [&](int r, int c)
    {
        if(r == 0 || c == 0 || r == R - 1 || c == C - 1) return true;
        for(int k = 0; k < 8; k++) if(std::isnan(z[(size_t)(r + DR[k]) * C + c + DC[k]])) return true;
        return false;
    };
    auto pit = [&](size_t i)
    {
        int r = (int)(i / C), c = (int)(i % C);
        if(std::isnan(z[i]) || edge(r,c)) return false;
        for(int k = 0; k < 8; k++) if(z[(size_t)(r + DR[k]) * C + c + DC[k]] < z[i]) return false;
        return true;
    };
    std::vector<size_t> pits;
    for(size_t i = 0; i < N; i++) if(pit(i)) pits.push_back(i);
    std::sort(pits.begin(),pits.end(),[&](size_t a, size_t b){ return z[a] < z[b]; });
    res.pits = (int)(pits.size());
    //(the search of a pit: a window of max_length around it; cost: the lowering of the cells on the path)
    std::vector<double> cost;
    std::vector<int> from, steps;
    std::vector<size_t> touched;
    std::vector<size_t> unresolved;
    size_t visited = 0;
    for(size_t p : pits)
    {
        if(((++visited) & 255) == 0 && !fhgis::Tick(0.9 * visited / pits.size())) break;
        if(!pit(p)) continue;
        float zp = z[p];
        int pr = (int)(p / C), pc = (int)(p % C);
        int lim = max_length > 0? max_length : std::max(R,C);
        if(cost.size() != N) { cost.assign(N,1e300); from.assign(N,-1); steps.assign(N,0); }
        using Item = std::pair<double,size_t>;
        std::priority_queue<Item,std::vector<Item>,std::greater<Item>> pq;
        cost[p] = 0; steps[p] = 0; touched.push_back(p);
        pq.push({0.0,p});
        long found = -1;
        while(!pq.empty())
        {
            auto [cst,i] = pq.top(); pq.pop();
            if(cst > cost[i]) continue;
            int r = (int)(i / C), c = (int)(i % C);
            //(an outlet: lower than the pit, or the edge)
            if(i != p && (z[i] < zp - eps * steps[i] || edge(r,c))) { found = (long)(i); break; }
            for(int k = 0; k < 8; k++)
            {
                int rr = r + DR[k], cc = c + DC[k];
                if(rr < 0 || cc < 0 || rr >= R || cc >= C) continue;
                if(std::abs(rr - pr) > lim || std::abs(cc - pc) > lim) continue;
                size_t j = (size_t)(rr) * C + cc;
                if(std::isnan(z[j])) continue;
                int st = steps[i] + 1;
                if(st > lim) continue;
                double target = zp - eps * st;
                double cut = std::max(0.0,(double)(z[j]) - target);
                if(max_depth > 0 && cut > max_depth) continue;
                double nc = cst + cut;
                if(nc < cost[j]) { if(cost[j] >= 1e299) touched.push_back(j); cost[j] = nc; from[j] = (int)(i); steps[j] = st; pq.push({nc,j}); }
            }
        }
        if(found >= 0)
        {
            //(the cut: from the outlet back to the pit, every cell at most the elevation of the pit minus eps per step)
            std::vector<size_t> path;
            for(long i = found; i >= 0 && (size_t)(i) != p; i = from[(size_t)(i)]) path.push_back((size_t)(i));
            std::reverse(path.begin(),path.end());
            double cellarea = dx * dy;
            for(size_t k = 0; k < path.size(); k++)
            {
                size_t i = path[k];
                float t = (float)(zp - eps * (k + 1));
                if(z[i] > t) { res.cut_volume += (z[i] - t) * cellarea; z[i] = t; }
            }
            res.breached++;
        }else unresolved.push_back(p);
        for(size_t i : touched) { cost[i] = 1e300; from[i] = -1; steps[i] = 0; }
        touched.clear();
    }
    if(fill && !unresolved.empty())
    {
        //(priority flood from the edges: what still can not drain is raised to its spill level plus eps)
        pflood::FillFromEdges(z,R,C,eps);
        res.filled = (int)(unresolved.size());
    }else res.left = (int)(unresolved.size());
    return z;
}

// --- culverts --------------------------------------------------------------------------------------------------------

// the cells of lines (sampled at a quarter of a cell), grown to a width (m)
inline std::vector<char> LineCells(const GeoMapf * like, ShapeFile * lines, double width, std::vector<fhgis::Path> * paths_out = nullptr)
{
    int R = like->nrRows(), C = like->nrCols();
    std::vector<char> m((size_t)(R) * C,0);
    bool warped = false;
    ShapeFile * s = fhgis::LikeMap(lines,like,warped);
    double cs = std::fabs(like->cellSizeX());
    for(int li = 0; s && li < s->GetLayerCount(); li++)
    {
        ShapeLayer * l = s->GetLayer(li);
        for(int fi = 0; fi < l->GetFeatureCount(); fi++)
        {
            std::vector<fhgis::Path> paths;
            fhgis::FeatureLines(l->GetFeature(fi),paths);
            if(paths_out) paths_out->insert(paths_out->end(),paths.begin(),paths.end());
            for(const fhgis::Path & p : paths) for(size_t k = 1; k < p.size(); k++)
            {
                double len = std::hypot(p[k].first - p[k - 1].first,p[k].second - p[k - 1].second);
                int n = std::max(1,(int)(std::ceil(len / (0.25 * cs))));
                for(int q = 0; q <= n; q++)
                {
                    double x = p[k - 1].first + (p[k].first - p[k - 1].first) * q / n, y = p[k - 1].second + (p[k].second - p[k - 1].second) * q / n;
                    int r, c;
                    if(fhgis::CellOf(like,x,y,r,c)) m[(size_t)(r) * C + c] = 1;
                }
            }
        }
    }
    fhgis::Free(s,warped);
    int rad = (int)(std::floor(0.5 * width / cs));
    if(rad > 0)
    {
        std::vector<char> g = m;
        for(int r = 0; r < R; r++) for(int c = 0; c < C; c++)
        {
            if(!m[(size_t)(r) * C + c]) continue;
            for(int a = -rad; a <= rad; a++) for(int b = -rad; b <= rad; b++)
            {
                int rr = r + a, cc = c + b;
                if(rr >= 0 && cc >= 0 && rr < R && cc < C && a * a + b * b <= rad * rad) g[(size_t)(rr) * C + cc] = 1;
            }
        }
        m = g;
    }
    return m;
}

struct Culvert { int r0, c0, r1, c1; double z0, z1; };

// culverts where streams cross roads: along the stream (the D8 directions of the filled terrain) the first cell above
// and the first cell below the road; the cells between them are lowered to a straight line from the lower of the
// elevations above to the elevation below
// the side of a point to the nearest segment of lines (-1 or 1; 0 when there are none)
inline int SideOf(const std::vector<fhgis::Path> & lines, const fhgis::XY & mid, const fhgis::XY & p)
{
    double best = 1e300;
    const fhgis::XY * a = nullptr, * b = nullptr;
    for(const fhgis::Path & l : lines) for(size_t k = 1; k < l.size(); k++)
    {
        double dx = l[k].first - l[k-1].first, dy = l[k].second - l[k-1].second, len2 = dx * dx + dy * dy;
        double t = len2 > 0? std::max(0.0,std::min(1.0,((mid.first - l[k-1].first) * dx + (mid.second - l[k-1].second) * dy) / len2)) : 0.0;
        double d = std::hypot(l[k-1].first + t * dx - mid.first,l[k-1].second + t * dy - mid.second);
        if(d < best) { best = d; a = &l[k-1]; b = &l[k]; }
    }
    if(a == nullptr) return 0;
    double cr = (b->first - a->first) * (p.second - a->second) - (b->second - a->second) * (p.first - a->first);
    return cr > 0? 1 : (cr < 0? -1 : 0);
}

inline std::vector<float> Culverts(const GeoMapf * dem, const std::vector<char> & road, const std::vector<fhgis::Path> & lines, const GeoMapf * streams_map, double threshold_m2, int max_cells,
                                   std::vector<Culvert> & found)
{
    int R = dem->nrRows(), C = dem->nrCols();
    size_t N = (size_t)(R) * C;
    fhflow::Network n = fhflow::FromDem(dem,"d8");
    std::vector<double> area = fhstream::AreaOf(n);
    std::vector<char> stream(N,0);
    for(size_t i = 0; i < N; i++)
    {
        int r = (int)(i / C), c = (int)(i % C);
        if(streams_map) { float v = streams_map->data[r][c]; stream[i] = !IsMV(v) && v > 0; }
        else stream[i] = n.valid[i] && area[i] >= threshold_m2;
    }
    std::vector<float> z(N);
    for(int r = 0; r < R; r++) for(int c = 0; c < C; c++) { float v = dem->data[r][c]; z[(size_t)(r) * C + c] = IsMV(v)? NAN : v; }
    std::vector<char> seen(N,0);
    //(a crossing: a stream cell on the road whose upstream stream cell is not on the road)
    for(size_t i = 0; i < N; i++)
    {
        if(!stream[i] || !road[i] || seen[i]) continue;
        bool entry = true;
        int up = -1;
        double best = -1;
        for(int k = n.istart[i]; k < n.istart[i + 1]; k++)
        {
            int u = n.ifrom[(size_t)(k)];
            if(stream[(size_t)(u)] && area[(size_t)(u)] > best) { best = area[(size_t)(u)]; up = u; }
        }
        if(up >= 0 && road[(size_t)(up)]) entry = false;
        if(!entry) continue;
        //(down the stream until off the road)
        std::vector<int> under;
        int j = (int)(i);
        while(j >= 0 && road[(size_t)(j)] && (int)(under.size()) < max_cells) { under.push_back(j); seen[(size_t)(j)] = 1; j = n.parent[(size_t)(j)]; }
        if(j < 0 || road[(size_t)(j)]) continue;
        int a = up >= 0? up : (int)(i);
        //(a crossing: the stream above and below the road on either side of it, not a stream along the road)
        if(!lines.empty())
        {
            int mc = under[under.size() / 2];
            fhgis::XY mid = fhgis::CenterOf(dem,mc / C,mc % C);
            int s0 = SideOf(lines,mid,fhgis::CenterOf(dem,a / C,a % C)), s1 = SideOf(lines,mid,fhgis::CenterOf(dem,j / C,j % C));
            if(s0 == 0 || s0 == s1) continue;
        }
        double za = z[(size_t)(a)], zb = z[(size_t)(j)];
        if(std::isnan(za) || std::isnan(zb)) continue;
        double top = std::max(za,zb), low = std::min(za,zb);
        //(the bed goes down from above to below the road; a stream that rises over the road runs flat at the lower level)
        double z0 = za >= zb? top : low, z1 = low;
        int m = (int)(under.size());
        for(int k = 0; k < m; k++)
        {
            double t = z0 + (z1 - z0) * (k + 1.0) / (m + 1.0);
            size_t q = (size_t)(under[(size_t)(k)]);
            if(z[q] > t) z[q] = (float)(t);
        }
        found.push_back({(int)(a / C),(int)(a % C),j / C,j % C,z0,z1});
    }
    return z;
}

// --- susceptibility --------------------------------------------------------------------------------------------------

struct RocPoint { double threshold, tpr, fpr; };

inline std::vector<RocPoint> Roc(const std::vector<double> & p, const std::vector<float> & y, int steps = 50)
{
    std::vector<RocPoint> roc;
    double np = 0, nn = 0;
    for(float v : y) (v > 0.5? np : nn) += 1;
    for(int s = 0; s <= steps; s++)
    {
        double t = 1.0 - (double)(s) / steps;
        double tp = 0, fp = 0;
        for(size_t i = 0; i < p.size(); i++) if(p[i] >= t) (y[i] > 0.5? tp : fp) += 1;
        roc.push_back({t,np > 0? tp / np : 0,nn > 0? fp / nn : 0});
    }
    return roc;
}

} // namespace fhhazterrain

// (defined in fhhazardterrain.cpp: the tools are registered in one file, not compiled in every file that includes
// this one)
void FHRegisterHazardTerrainTools();

#endif // FHHAZARDTERRAIN_H
