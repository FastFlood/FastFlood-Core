#ifndef FF_FLOODEXTEND_H
#define FF_FLOODEXTEND_H

/*
 * Physics-based extension of an observed flood extent.
 *
 * Flood maps from satellites miss much of a flood: under vegetation and in towns, outside the image, between
 * overpasses, and where the water had already gone. The terrain tells where the water must also have been: the
 * water level along the observed waterline is the elevation there, and water at that level fills the connected
 * lower land around it.
 *
 *  1. Waterline: observed flood cells next to cells observed dry (cells without observation are not a waterline).
 *  2. Water level along the waterline: the elevation of the waterline cells, averaged over `window` cells around
 *     each (a normalized box filter over the waterline cells only), against noise and small misalignments.
 *  3. Spreading (Dijkstra from the observed flood, 8 neighbours): a cell is added when its elevation is below the
 *     level of the water it is connected to minus `falloff` metres per kilometre of distance from the observed
 *     flood (the further from the observation, the less certain, so the level drops), up to `max_distance` metres.
 *     Only land connected to the observed flood through lower land is added; observed dry cells can be added too
 *     (the observation may be wrong there), holes inside the observed flood are filled when they are low enough.
 *
 * Result: 0 = dry, 1 = observed flood, 2 = added by the extension; missing values where the elevation is missing.
 * PhysicsFloodObservedDepth: the water depth (level - elevation) of that extent, 0 outside.
 */

#include <vector>
#include <queue>
#include <cmath>
#include <limits>
#include <algorithm>
#include <stdexcept>
#include "../../geospatial/map/map.h"

namespace ffextend
{
inline double CellMeters(GeoMapf * m)
{
    double d = 0.0;
    try { d = std::fabs(m->CellSizeXApproximateMeters()); } catch(...) { d = 0.0; }
    if(!(d > 0.0) || !std::isfinite(d)) d = std::fabs(m->cellSizeX());
    return d > 0.0? d : 1.0;
}
}

inline void PhysicsExtendFloodObservedCompute(GeoMapf * DEM, GeoMapf * OBS, float falloff, float max_distance, int window,
                                              GeoMapf ** extent_out, GeoMapf ** depth_out)
{
    const int rows = DEM->nrRows(), cols = DEM->nrCols();
    const size_t N = (size_t)(rows) * cols;
    const double dx = ffextend::CellMeters(DEM);
    const float NaNf = std::numeric_limits<float>::quiet_NaN();
    if(OBS->nrRows() != rows || OBS->nrCols() != cols)
    {
        throw std::runtime_error("PhysicsExtendFloodObservedExtent: the elevation and the observed extent must have the same size");
    }
    std::vector<float> z(N, NaNf);
    std::vector<signed char> obs(N, -1);   // -1 no observation, 0 observed dry, 1 observed flood
    for(int r = 0; r < rows; r++)
        for(int c = 0; c < cols; c++)
        {
            size_t i = (size_t)(r) * cols + c;
            float zv = DEM->data[r][c];
            if(!pcr::isMV(zv) && std::isfinite(zv)) z[i] = zv;
            float ov = OBS->data[r][c];
            if(!pcr::isMV(ov) && std::isfinite(ov)) obs[i] = ov > 0.5f? 1 : 0;
        }
    // 1. the waterline
    std::vector<char> edge(N, 0);
    const int d4r[4] = {-1, 1, 0, 0}, d4c[4] = {0, 0, -1, 1};
    for(int r = 0; r < rows; r++)
        for(int c = 0; c < cols; c++)
        {
            size_t i = (size_t)(r) * cols + c;
            if(obs[i] != 1 || !std::isfinite(z[i])) continue;
            for(int k = 0; k < 4; k++)
            {
                int rr = r + d4r[k], cc = c + d4c[k];
                if(rr < 0 || cc < 0 || rr >= rows || cc >= cols) continue;
                if(obs[(size_t)(rr) * cols + cc] == 0) { edge[i] = 1; break; }
            }
        }
    // 2. the water level along the waterline: box mean of the waterline elevations (summed-area tables)
    const int w = std::max(0, window);
    std::vector<double> sz((size_t)(rows + 1) * (cols + 1), 0.0), sn((size_t)(rows + 1) * (cols + 1), 0.0);
    auto S = [&](std::vector<double> & a, int r, int c) -> double & { return a[(size_t)(r) * (cols + 1) + c]; };
    for(int r = 0; r < rows; r++)
        for(int c = 0; c < cols; c++)
        {
            size_t i = (size_t)(r) * cols + c;
            double vz = edge[i]? z[i] : 0.0, vn = edge[i]? 1.0 : 0.0;
            S(sz, r + 1, c + 1) = vz + S(sz, r, c + 1) + S(sz, r + 1, c) - S(sz, r, c);
            S(sn, r + 1, c + 1) = vn + S(sn, r, c + 1) + S(sn, r + 1, c) - S(sn, r, c);
        }
    std::vector<float> level(N, -std::numeric_limits<float>::infinity());
    std::vector<double> dist(N, std::numeric_limits<double>::infinity());
    std::vector<char> flood(N, 0);
    typedef std::pair<double, size_t> QE;
    std::priority_queue<QE, std::vector<QE>, std::greater<QE>> q;
    for(int r = 0; r < rows; r++)
        for(int c = 0; c < cols; c++)
        {
            size_t i = (size_t)(r) * cols + c;
            if(obs[i] == 1) flood[i] = 1;
            if(!edge[i]) continue;
            int r0 = std::max(0, r - w), r1 = std::min(rows - 1, r + w), c0 = std::max(0, c - w), c1 = std::min(cols - 1, c + w);
            double n = S(sn, r1 + 1, c1 + 1) - S(sn, r0, c1 + 1) - S(sn, r1 + 1, c0) + S(sn, r0, c0);
            double s = S(sz, r1 + 1, c1 + 1) - S(sz, r0, c1 + 1) - S(sz, r1 + 1, c0) + S(sz, r0, c0);
            level[i] = (float)(n > 0.0? s / n : z[i]);
            dist[i] = 0.0;
            q.push(QE(0.0, i));
        }
    // 3. spreading from the observed flood into connected lower land (and the levels through the observed flood)
    const double diag = std::sqrt(2.0);
    while(!q.empty())
    {
        QE e = q.top();
        q.pop();
        size_t i = e.second;
        if(e.first > dist[i]) continue;
        int r = (int)(i / cols), c = (int)(i % cols);
        for(int a = -1; a <= 1; a++)
            for(int b = -1; b <= 1; b++)
            {
                if(a == 0 && b == 0) continue;
                int rr = r + a, cc = c + b;
                if(rr < 0 || cc < 0 || rr >= rows || cc >= cols) continue;
                size_t j = (size_t)(rr) * cols + cc;
                if(!std::isfinite(z[j])) continue;
                double d = (obs[j] == 1)? 0.0 : dist[i] + dx * ((a != 0 && b != 0)? diag : 1.0);
                if(d >= dist[j]) continue;
                if(obs[j] != 1)
                {
                    if(d > max_distance) continue;
                    double allowed = level[i] - (double)(falloff) * d / 1000.0;
                    if(!((double)(z[j]) <= allowed)) continue;
                }
                dist[j] = d;
                level[j] = level[i];
                flood[j] = 1;
                q.push(QE(d, j));
            }
    }
    GeoMapf * ext = DEM->GetCopy0();
    GeoMapf * dep = DEM->GetCopy0();
    for(int r = 0; r < rows; r++)
        for(int c = 0; c < cols; c++)
        {
            size_t i = (size_t)(r) * cols + c;
            if(!std::isfinite(z[i]))
            {
                pcr::setMV(ext->data[r][c]);
                pcr::setMV(dep->data[r][c]);
                continue;
            }
            ext->data[r][c] = obs[i] == 1? 1.0f : (flood[i]? 2.0f : 0.0f);
            dep->data[r][c] = (flood[i] && std::isfinite(level[i]))? std::max(0.0f, level[i] - z[i]) : 0.0f;
        }
    if(extent_out) *extent_out = ext; else delete ext;
    if(depth_out) *depth_out = dep; else delete dep;
}

inline GeoMapf * PhysicsExtendFloodObservedExtent(GeoMapf * DEM, GeoMapf * OBS, float falloff = 0.5f, float max_distance = 5000.0f, int window = 5)
{
    GeoMapf * ext = nullptr;
    PhysicsExtendFloodObservedCompute(DEM, OBS, falloff, max_distance, window, &ext, nullptr);
    return ext;
}

inline GeoMapf * PhysicsFloodObservedDepth(GeoMapf * DEM, GeoMapf * OBS, float falloff = 0.5f, float max_distance = 5000.0f, int window = 5)
{
    GeoMapf * dep = nullptr;
    PhysicsExtendFloodObservedCompute(DEM, OBS, falloff, max_distance, window, nullptr, &dep);
    return dep;
}

#endif // FF_FLOODEXTEND_H
