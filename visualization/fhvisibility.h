#ifndef FHVISIBILITY_H
#define FHVISIBILITY_H

/*
 * Visibility from elevation models:
 *  - Viewshed: what can be seen from one or more observers (a height above the ground, targets at a height, up to a
 *    distance): 1 visible, 0 not; with several observers the number of observers that see a cell
 *  - SkyViewFactor: the part of the sky that is visible (0 to 1) from the horizon angles in directions around a cell
 *    (Zaksek et al. 2011), and Openness (positive: the mean of 90 degrees minus the horizon angle; negative: of the
 *    depression angle; Yokoyama et al. 2002)
 * The cells are computed on all cores.
 */

#include <string>
#include <vector>
#include <cmath>
#include <thread>
#include <atomic>
#include <algorithm>
#include "../geospatial/map/map.h"
#include "../common/registry/toolregistry.h"
#include "../algorithms/rasteralgorithms/vectorwarp.h"
#include "../geospatial/shape/shapefile.h"

namespace fhvis
{

inline void ParallelRows(int rows, const std::function<void(int)> & f)
{
    std::atomic<int> next{0};
    std::vector<std::thread> th;
    for(unsigned k = 0; k < std::max(1u,std::thread::hardware_concurrency()); k++)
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

// the cell size in meters (grids in degrees: at the middle latitude)
inline void CellMeters(const GeoMapf * dem, double & dx, double & dy)
{
    dx = std::fabs(dem->cellSizeX());
    dy = std::fabs(dem->cellSizeY());
    if(dx < 0.1 && std::fabs(dem->north()) <= 90.0)
    {
        double lat = dem->north() + 0.5 * dem->nrRows() * dem->cellSizeY();
        dy *= 111320.0;
        dx *= 111320.0 * std::cos(lat * 3.14159265358979 / 180.0);
    }
}

// adds the cells visible from an observer at (r0, c0) to vis; the ray to every cell is sampled each half cell
inline void Viewshed(const GeoMapf * dem, int r0, int c0, double oh, double th, double maxd, GeoMapf * vis)
{
    double dx, dy;
    CellMeters(dem,dx,dy);
    float z0 = dem->data[r0][c0];
    if(pcr::isMV(z0)) return;
    double eye = z0 + oh;
    int R = dem->nrRows(), C = dem->nrCols();
    int rr = maxd > 0? (int)(std::ceil(maxd / dy)) : R, rc = maxd > 0? (int)(std::ceil(maxd / dx)) : C;
    int ra = std::max(0,r0 - rr), rb = std::min(R - 1,r0 + rr), ca = std::max(0,c0 - rc), cb = std::min(C - 1,c0 + rc);
    ParallelRows(rb - ra + 1,[&](int k)
    {
        int r = ra + k;
        for(int c = ca; c <= cb; c++)
        {
            float zt = dem->data[r][c];
            if(pcr::isMV(zt)) continue;
            double ddx = (c - c0) * dx, ddy = (r - r0) * dy;
            double dist = std::hypot(ddx,ddy);
            if(maxd > 0 && dist > maxd) continue;
            bool visible = true;
            if(dist > 0)
            {
                double target = (zt + th - eye) / dist;     //(the slope of the line of sight to the target)
                int n = (int)(std::max(std::fabs((double)(c - c0)),std::fabs((double)(r - r0))) * 2);
                for(int i = 1; i < n; i++)
                {
                    double t = (double)(i) / n;
                    int ri = (int)(std::lround(r0 + t * (r - r0))), ci = (int)(std::lround(c0 + t * (c - c0)));
                    //(the samples near the ends fall in the cells of the observer or the target: those do not hide it)
                    if((ri == r && ci == c) || (ri == r0 && ci == c0)) continue;
                    float z = dem->data[ri][ci];
                    if(pcr::isMV(z)) continue;
                    if((z - eye) / (t * dist) > target) { visible = false; break; }
                }
            }
            if(visible) vis->data[r][c] = (pcr::isMV(vis->data[r][c])? 0.0f : vis->data[r][c]) + 1.0f;
        }
    });
}

// the sky view factor, positive and negative openness: per cell the horizon in n directions within radius (m)
inline void SkyView(const GeoMapf * dem, double radius, int ndir, GeoMapf * svf, GeoMapf * pos, GeoMapf * neg)
{
    double dx, dy;
    CellMeters(dem,dx,dy);
    double cs = std::min(dx,dy);
    int steps = std::max(1,(int)(radius / cs));
    ParallelRows(dem->nrRows(),[&](int r)
    {
        for(int c = 0; c < dem->nrCols(); c++)
        {
            float z0 = dem->data[r][c];
            if(pcr::isMV(z0)) { if(svf) pcr::setMV(svf->data[r][c]); if(pos) pcr::setMV(pos->data[r][c]); if(neg) pcr::setMV(neg->data[r][c]); continue; }
            double s_svf = 0, s_pos = 0, s_neg = 0;
            for(int d = 0; d < ndir; d++)
            {
                double a = 2.0 * 3.14159265358979 * d / ndir;
                double sx = std::sin(a), sy = -std::cos(a);
                double up = -1e9, down = -1e9;
                for(int k = 1; k <= steps; k++)
                {
                    double dist = k * cs;
                    int cc = (int)(std::lround(c + sx * dist / dx)), rr = (int)(std::lround(r + sy * dist / dy));
                    if(rr < 0 || cc < 0 || rr >= dem->nrRows() || cc >= dem->nrCols()) break;
                    float z = dem->data[rr][cc];
                    if(pcr::isMV(z)) continue;
                    double ang = std::atan((z - z0) / dist);
                    up = std::max(up,ang);
                    down = std::max(down,-ang);
                }
                if(up < -1e8) up = 0;
                if(down < -1e8) down = 0;
                s_svf += 1.0 - std::sin(std::max(0.0,up));
                s_pos += 3.14159265358979 / 2 - up;
                s_neg += 3.14159265358979 / 2 - down;
            }
            if(svf) svf->data[r][c] = (float)(s_svf / ndir);
            if(pos) pos->data[r][c] = (float)(s_pos / ndir * 180.0 / 3.14159265358979);
            if(neg) neg->data[r][c] = (float)(s_neg / ndir * 180.0 / 3.14159265358979);
        }
    });
}

} // namespace fhvis

// (defined in fhvisibility.cpp: the tools are registered in one file, not compiled in every file that includes
// this one)
void FHRegisterVisibilityTools();

#endif // FHVISIBILITY_H
