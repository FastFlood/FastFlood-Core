#ifndef FHALG_VISIBILITY_H
#define FHALG_VISIBILITY_H

/*
 * The intervisibility of points over a terrain (a visibility network): for every pair of points within a largest
 * distance, whether the line of sight between an observer height above the one and a target height above the other
 * clears the terrain (sampled every half cell, bilinear heights, with the curvature of the earth and refraction).
 * Gives the visible pairs with their distance, and for every point the number of points it sees.
 */

#include <vector>
#include <cmath>
#include <algorithm>
#include "../grid.h"

namespace fhalg
{

struct SightPoint { double x = 0, y = 0; };      // in cells (column, row from the top left corner, centres at .5)
struct SightPair { int a = 0, b = 0; double distance = 0.0; };

inline double HeightAt(const Grid & g, double x, double y)
{
    double cx = x - 0.5, cy = y - 0.5;
    int c0 = (int)(std::floor(cx)), r0 = (int)(std::floor(cy));
    double fx = cx - c0, fy = cy - r0, s = 0, w = 0;
    for(int i = 0; i < 2; i++) for(int j = 0; j < 2; j++)
    {
        int r = std::clamp(r0 + i,0,g.rows - 1), c = std::clamp(c0 + j,0,g.cols - 1);
        float v = g.at(r,c);
        if(!std::isfinite(v)) continue;
        double ww = (i? fy : 1 - fy) * (j? fx : 1 - fx);
        s += ww * v; w += ww;
    }
    return w > 0? s / w : NAN;
}

inline bool LineOfSight(const Grid & dem, const SightPoint & a, const SightPoint & b, double ha, double hb, bool curvature = true)
{
    double za = HeightAt(dem,a.x,a.y), zb = HeightAt(dem,b.x,b.y);
    if(!std::isfinite(za) || !std::isfinite(zb)) return false;
    za += ha; zb += hb;
    double dxm = (b.x - a.x) * dem.dx, dym = (b.y - a.y) * dem.dy;
    double D = std::hypot(dxm,dym);
    if(D <= 0) return true;
    int steps = std::max(2,(int)(std::ceil(std::hypot(b.x - a.x,b.y - a.y) * 2.0)));
    const double Rk = 6371000.0 / (1.0 - 0.13);     // the radius of the earth with refraction
    for(int i = 1; i < steps; i++)
    {
        double t = (double)(i) / steps;
        double z = HeightAt(dem,a.x + t * (b.x - a.x),a.y + t * (b.y - a.y));
        if(!std::isfinite(z)) continue;
        double d = t * D;
        if(curvature) z -= d * (D - d) / (2.0 * Rk);
        if(z > za + t * (zb - za)) return false;
    }
    return true;
}

inline std::vector<SightPair> VisibilityNetwork(const Grid & dem, const std::vector<SightPoint> & pts, double observer, double target, double max_distance, std::vector<int> & seen)
{
    size_t n = pts.size();
    seen.assign(n,0);
    std::vector<std::vector<SightPair>> per(n);
    #pragma omp parallel for schedule(monotonic:dynamic,4)
    for(long long i = 0; i < (long long)(n); i++)
    {
        for(size_t j = (size_t)(i) + 1; j < n; j++)
        {
            double d = std::hypot((pts[j].x - pts[(size_t)i].x) * dem.dx,(pts[j].y - pts[(size_t)i].y) * dem.dy);
            if(max_distance > 0 && d > max_distance) continue;
            // seen both ways when observer and target are the same height; else from the first to the second
            if(LineOfSight(dem,pts[(size_t)i],pts[j],observer,target)) per[(size_t)i].push_back({(int)(i),(int)(j),d});
        }
    }
    std::vector<SightPair> out;
    for(auto & v : per) for(auto & p : v) { out.push_back(p); seen[(size_t)(p.a)]++; seen[(size_t)(p.b)]++; }
    return out;
}

}

#endif
