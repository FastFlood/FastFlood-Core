#ifndef FHALG_TERRAININDICES_H
#define FHALG_TERRAININDICES_H

/*
 * Indices of the shape of the terrain:
 *  - the convergence index (Koethe and Lehmeier 1996, Kiss 2004): for the cells on a ring around a cell, the angle
 *    between the direction a neighbour drains to and the direction from it to the cell, averaged, minus 90 degrees:
 *    -90 where everything drains to the cell (a channel, a hollow), +90 where everything drains away (a ridge, a nose),
 *    0 on a plane; optionally weighted by the slope of the neighbours (a flat neighbour says little)
 *  - the multi-resolution valley bottom flatness (MrVBF) and ridge top flatness (MrRTF) of Gallant and Dowling (2003):
 *    flat and low in its neighbourhood, from fine to ever coarser scales (each three times coarser, the slope threshold
 *    halved); 0 erosional slopes, about 1 small valley bottoms, higher values ever broader depositional floors
 */

#include <vector>
#include <cmath>
#include <algorithm>
#include "../grid.h"

namespace fhalg
{

// the convergence index (degrees, -90 to 90) on a ring of radius cells (1: the eight neighbours)
// (GCC 14 warns -Wfree-nonheap-object about the vectors of this function when it is inlined with optimisation, a false
// positive of GCC's analysis of std::vector: switched off for this function only)
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wfree-nonheap-object"
#endif
inline Grid ConvergenceIndex(const Grid & dem, int radius = 1, bool slope_weighted = false)
{
    Grid out = dem.like();
    radius = std::max(1,radius);
    // the cells of the ring
    std::vector<std::pair<int,int>> ring;
    for(int dr = -radius; dr <= radius; dr++) for(int dc = -radius; dc <= radius; dc++)
    {
        double d = std::hypot((double)(dr),(double)(dc));
        if(d > radius - 0.5 && d <= radius + 0.5) ring.push_back({dr,dc});
    }
    //the drainage direction and slope of every cell
    std::vector<float> gx(dem.size(),NaNf()), gy(dem.size(),NaNf());
    #pragma omp parallel for
    for(int r = 0; r < dem.rows; r++) for(int c = 0; c < dem.cols; c++)
    {
        double a, b;
        if(Gradient(dem,r,c,a,b)) { gx[(size_t)(r) * dem.cols + c] = (float)(a); gy[(size_t)(r) * dem.cols + c] = (float)(b); }
    }
    #pragma omp parallel for
    for(int r = 0; r < dem.rows; r++) for(int c = 0; c < dem.cols; c++)
    {
        if(!dem.ok(r,c)) continue;
        double sum = 0.0, wsum = 0.0;
        for(const auto & o : ring)
        {
            int rr = r + o.first, cc = c + o.second;
            if(!dem.ok(rr,cc)) continue;
            size_t k = (size_t)(rr) * dem.cols + cc;
            double ax = -gx[k], ay = -gy[k];                    // downslope: east, north
            double s = std::hypot(ax,ay);
            if(!(s > 1e-12)) continue;
            double tx = -o.second, ty = o.first;                // from the neighbour to the cell: east, north; rows go south
            double cosang = (ax * tx + ay * ty) / (s * std::hypot(tx,ty));
            double ang = std::acos(std::clamp(cosang,-1.0,1.0)) * 57.29577951;
            double w = slope_weighted? s : 1.0;
            sum += w * ang; wsum += w;
        }
        if(wsum > 0) out.at(r,c) = (float)(sum / wsum - 90.0);
    }
    return out;
}
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic pop
#endif

// the share of the cells within radius cells that are lower than the cell (0 lowest, 1 highest)
inline Grid Lowness(const Grid & g, int radius)
{
    Grid out = g.like();
    #pragma omp parallel for schedule(monotonic:dynamic,8)
    for(int r = 0; r < g.rows; r++) for(int c = 0; c < g.cols; c++)
    {
        if(!g.ok(r,c)) continue;
        float z = g.at(r,c);
        int lower = 0, n = 0;
        for(int i = std::max(0,r - radius); i <= std::min(g.rows - 1,r + radius); i++)
            for(int j = std::max(0,c - radius); j <= std::min(g.cols - 1,c + radius); j++)
            {
                if((i - r) * (i - r) + (j - c) * (j - c) > radius * radius || !g.ok(i,j)) continue;
                n++;
                if(g.at(i,j) < z) lower++;
            }
        if(n > 1) out.at(r,c) = (float)(lower) / (float)(n - 1);
    }
    return out;
}

// the box mean of a radius (cells), for smoothing before coarsening
inline Grid BoxMean(const Grid & g, int radius)
{
    Grid out = g.like();
    #pragma omp parallel for
    for(int r = 0; r < g.rows; r++) for(int c = 0; c < g.cols; c++)
    {
        double s = 0;
        int n = 0;
        for(int i = std::max(0,r - radius); i <= std::min(g.rows - 1,r + radius); i++)
            for(int j = std::max(0,c - radius); j <= std::min(g.cols - 1,c + radius); j++) if(g.ok(i,j)) { s += g.at(i,j); n++; }
        if(n > 0 && g.ok(r,c)) out.at(r,c) = (float)(s / n);
    }
    return out;
}

// MrVBF (ridge false) or MrRTF (ridge true); slope_threshold: the slope of the first step (percent, 16 for a DEM of
// 25 m); steps: the number of steps (0: as many as the grid allows)
inline Grid MultiResolutionFlatness(const Grid & dem, bool ridge = false, double slope_threshold = 16.0, int steps = 0)
{
    int R = dem.rows, C = dem.cols;
    Grid z = dem;
    if(ridge) for(float & v : z.v) if(std::isfinite(v)) v = -v;
    if(steps <= 0) { steps = 1; for(int f = 3; f * 3 <= std::min(R,C); f *= 3) steps++; steps = std::min(steps,8); }
    auto shape = [](double x, double t, double p) { return 1.0 / (1.0 + std::pow(std::max(0.0,x) / t,p)); };
    Grid mr(R,C,dem.dx,0.0f);
    std::vector<double> cf((size_t)(R) * C,1.0);        // the combined flatness
    Grid level = z;
    int factor = 1;
    for(int L = 1; L <= steps; L++)
    {
        // the grid of this step: smoothed and three times coarser than the step before, from the second step on
        if(L > 1)
        {
            level = Coarsen(BoxMean(level,1),3);
            factor *= 3;
        }
        double t = slope_threshold / std::pow(2.0,L - 1);
        //slope (percent) and lowness of this step on its grid
        Grid slope = level.like();
        for(int r = 0; r < level.rows; r++) for(int c = 0; c < level.cols; c++) { double a, b; if(Gradient(level,r,c,a,b)) slope.at(r,c) = (float)(100.0 * std::hypot(a,b)); }
        Grid low = Lowness(level,L == 1? 3 : 6);
        Grid sf = factor > 1? Refine(slope,factor,R,C) : slope;
        Grid lf = factor > 1? Refine(low,factor,R,C) : low;
        double p = L == 1? 1.0 : std::log((L - 0.5) / 0.1) / std::log(1.5);
        for(int r = 0; r < R; r++) for(int c = 0; c < C; c++)
        {
            size_t k = (size_t)(r) * C + c;
            if(!dem.ok(r,c) || !std::isfinite(sf.v[k]) || !std::isfinite(lf.v[k])) continue;
            double f = shape(sf.v[k],t,4.0);
            cf[k] *= f;
            double vf = cf[k] * shape(lf.v[k],0.4,3.0);
            if(L == 1) { mr.v[k] = (float)(vf); continue; }
            double w = 1.0 - shape(vf,0.5,p);
            mr.v[k] = (float)(w * (L - 1 + vf) + (1.0 - w) * mr.v[k]);
        }
    }
    for(int r = 0; r < R; r++) for(int c = 0; c < C; c++) if(!dem.ok(r,c)) mr.at(r,c) = NaNf();
    return mr;
}

}

#endif
