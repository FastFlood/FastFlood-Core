#ifndef FHALG_COSTINTERP_H
#define FHALG_COSTINTERP_H

/*
 * Inverse cost-weighted interpolation (in the spirit of v.surf.icw): as inverse distance weighting, but the distance
 * from a point to a cell is the least cost path over a cost surface (the length times the cost of the cells passed;
 * cells without a cost are barriers). So values of points spread through water around islands and peninsulas, or along
 * valleys, and not straight over land or ridges. Every point gets a cost distance over the grid (Dijkstra, eight
 * neighbours, up to a largest cost distance), in parallel; the value of a cell is the weighted mean of the points
 * with weights 1 / d^power. Cells a point can not reach do not get its value.
 */

#include <vector>
#include <queue>
#include <cmath>
#include <algorithm>
#include <limits>
#include "../grid.h"

namespace fhalg
{

struct CostPoint { int r = 0, c = 0; double v = 0.0; };

// the cost distance from one cell over the grid (up to max_cost; cost <= 0 or NaN: barrier)
inline void CostDistance(const Grid & cost, int r0, int c0, double max_cost, std::vector<float> & dist)
{
    int R = cost.rows, C = cost.cols;
    dist.assign((size_t)(R) * C,std::numeric_limits<float>::infinity());
    if(!cost.in(r0,c0) || !(cost.at(r0,c0) > 0)) return;
    typedef std::pair<float,int> E;
    std::priority_queue<E,std::vector<E>,std::greater<E>> q;
    dist[(size_t)(r0) * C + c0] = 0.0f;
    q.push({0.0f,r0 * C + c0});
    double cell = 0.5 * (cost.dx + cost.dy);
    while(!q.empty())
    {
        E e = q.top();
        q.pop();
        int k = e.second;
        if(e.first > dist[(size_t)k]) continue;
        int r = k / C, c = k % C;
        float ck = cost.v[(size_t)k];
        for(int i = 0; i < 8; i++)
        {
            int rr = r + N8R[i], cc = c + N8C[i];
            if(!cost.in(rr,cc)) continue;
            float cn = cost.at(rr,cc);
            if(!(cn > 0)) continue;
            float nd = e.first + (float)(0.5 * (ck + cn) * N8D[i] * cell);
            if(nd > max_cost) continue;
            size_t j = (size_t)(rr) * C + cc;
            if(nd < dist[j]) { dist[j] = nd; q.push({nd,(int)(j)}); }
        }
    }
}

// the interpolated grid; max_cost: the largest cost distance of a point (0: no limit); points: at most this many
// nearest (by cost) contribute to a cell (0: all)
inline Grid CostWeightedInterpolation(const Grid & cost, const std::vector<CostPoint> & pts, double power = 2.0, double max_cost = 0.0, int nearest = 0)
{
    int R = cost.rows, C = cost.cols;
    size_t N = (size_t)(R) * C;
    if(max_cost <= 0) max_cost = std::numeric_limits<double>::infinity();
    std::vector<std::vector<float>> all(pts.size());
    #pragma omp parallel for schedule(monotonic:dynamic,1)
    for(long long p = 0; p < (long long)(pts.size()); p++) CostDistance(cost,pts[(size_t)p].r,pts[(size_t)p].c,max_cost,all[(size_t)p]);
    Grid out = cost.like();
    #pragma omp parallel for
    for(long long k = 0; k < (long long)(N); k++)
    {
        if(!(cost.v[(size_t)k] > 0)) continue;
        std::vector<std::pair<float,size_t>> d;
        for(size_t p = 0; p < pts.size(); p++) { float x = all[p][(size_t)k]; if(std::isfinite(x)) d.push_back({x,p}); }
        if(d.empty()) continue;
        if(nearest > 0 && (int)(d.size()) > nearest) { std::nth_element(d.begin(),d.begin() + nearest,d.end()); d.resize((size_t)(nearest)); }
        double s = 0, w = 0;
        bool exact = false;
        for(const auto & q : d)
        {
            if(q.first <= 1e-9f) { out.v[(size_t)k] = (float)(pts[q.second].v); exact = true; break; }
            double wi = 1.0 / std::pow((double)(q.first),power);
            s += wi * pts[q.second].v; w += wi;
        }
        if(!exact && w > 0) out.v[(size_t)k] = (float)(s / w);
    }
    return out;
}

}

#endif
