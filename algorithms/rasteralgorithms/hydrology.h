#ifndef HYDROLOGY_H
#define HYDROLOGY_H

/*
 * Drainage networks and what follows from them, for elevation models of any size:
 *  - Ldd: local drain direction (PCRaster codes, the numeric keypad: 7 8 9 / 4 5 6 / 1 2 3, 5 a pit), steepest descent
 *    over 8 neighbours, or 4 (Ldd4)
 *  - LddPit, LddCatchment, LddSubcatchments, LddAccuflux, LddUpstreamArea, LddStreamOrder (Strahler), LddDistance (flow
 *    length to the outlet)
 *  - HydroSpread: the cost distance from source cells over a friction map (8 neighbours, Dijkstra)
 *  - geographic grids (degrees) are measured in meters with the latitude of each row
 * Every network function orders the cells once (upstream before downstream, Kahn's algorithm), so each is a single pass
 * over the cells. A drain direction map from elsewhere may have loops: their cells get a missing value and are counted.
 * The fill (monotonic reconstruction) and the 4 gradient network are in spread.h and dinfinite.h.
 */

#include <vector>
#include <queue>
#include <cmath>
#include <string>
#include <algorithm>
#include <stdexcept>
#include <limits>
#include "../../geospatial/map/map.h"

namespace fhhydro
{

// row and column offsets of the drain directions 1..9 (index 0 unused)
inline const int * LddDR() { static const int d[10] = {0, 1,1,1, 0,0,0, -1,-1,-1}; return d; }
inline const int * LddDC() { static const int d[10] = {0, -1,0,1, -1,0,1, -1,0,1}; return d; }

// the size of a cell in meters (dx, dy) on a row: for a geographic grid from the latitude of the row
struct CellSize
{
    bool geographic = false;
    double csx = 1.0, csy = 1.0, north = 0.0;

    explicit CellSize(const GeoMapf * m)
    {
        csx = std::fabs(m->cellSizeX());
        csy = std::fabs(m->cellSizeY());
        north = m->north();
        GeoProjection p = const_cast<GeoMapf *>(m)->GetProjection();
        //(degrees: a valid projection that is not projected, or no projection with cells and extent that look like degrees)
        geographic = (p.IsValid() && !p.IsGeneric() && !p.IsProjected()) || (!p.IsValid() && csx < 0.5 && std::fabs(north) <= 90.0);
    }

    void Row(int r, const GeoMapf * m, double & dx, double & dy) const
    {
        if(!geographic)
        {
            dx = csx;
            dy = csy;
            return;
        }
        double lat = north + (m->cellSizeY() < 0.0? -1.0 : 1.0) * (r + 0.5) * csy;
        lat = std::max(-89.9,std::min(89.9,lat));
        dx = csx * 111320.0 * std::cos(lat * 3.14159265358979/180.0);
        dy = csy * 110574.0;
    }
};

inline void SameSize(const GeoMapf * a, const GeoMapf * b, const char * what)
{
    if(a->nrRows() != b->nrRows() || a->nrCols() != b->nrCols())
    {
        throw std::runtime_error(std::string(what) + ": the maps need the same number of rows and columns (" + std::to_string(a->nrRows()) + " x " + std::to_string(a->nrCols()) + " and " + std::to_string(b->nrRows()) + " x " + std::to_string(b->nrCols()) + ")");
    }
}

// a new map on the grid of another, every cell a missing value
inline GeoMapf * NewMV(const GeoMapf * like)
{
    GeoMapf * m = like->GetCopy();
    for(int r = 0; r < m->nrRows(); r++)
    {
        for(int c = 0; c < m->nrCols(); c++) pcr::setMV(m->data[r][c]);
    }
    return m;
}

// drain directions by steepest descent (d4: only the 4 sides); cells without a lower neighbour are pits (5)
inline GeoMapf * Ldd(const GeoMapf * dem, bool d4)
{
    GeoMapf * ldd = NewMV(dem);
    CellSize cs(dem);
    const int rows = dem->nrRows(), cols = dem->nrCols();
    const int * dr = LddDR();
    const int * dc = LddDC();
    for(int r = 0; r < rows; r++)
    {
        double dx, dy;
        cs.Row(r,dem,dx,dy);
        double dd = std::sqrt(dx * dx + dy * dy);
        for(int c = 0; c < cols; c++)
        {
            float z = dem->data[r][c];
            if(pcr::isMV(z) || !std::isfinite(z)) continue;
            int best = 5;
            double best_s = 0.0;
            for(int k = 1; k <= 9; k++)
            {
                if(k == 5) continue;
                bool diag = dr[k] != 0 && dc[k] != 0;
                if(d4 && diag) continue;
                int rn = r + dr[k], cn = c + dc[k];
                if(rn < 0 || cn < 0 || rn >= rows || cn >= cols) continue;
                float zn = dem->data[rn][cn];
                if(pcr::isMV(zn) || !std::isfinite(zn)) continue;
                double dist = diag? dd : (dr[k] != 0? dy : dx);
                double s = (z - zn)/dist;
                if(s > best_s)
                {
                    best_s = s;
                    best = k;
                }
            }
            ldd->data[r][c] = (float)(best);
        }
    }
    return ldd;
}

// the order of the cells of a drain direction map (upstream first) and the cell each drains to (-1: a pit or the edge)
struct Network
{
    int rows = 0, cols = 0;
    std::vector<int> down;      // per cell
    std::vector<int> order;     // valid cells, upstream before downstream
    std::vector<char> valid;
    size_t loops = 0;           // cells in loops (not in the order)
};

inline Network BuildNetwork(const GeoMapf * ldd)
{
    Network n;
    n.rows = ldd->nrRows();
    n.cols = ldd->nrCols();
    size_t N = (size_t)(n.rows) * n.cols;
    n.down.assign(N,-1);
    n.valid.assign(N,0);
    std::vector<int> inflow(N,0);
    const int * dr = LddDR();
    const int * dc = LddDC();
    size_t nvalid = 0;
    for(int r = 0; r < n.rows; r++)
    {
        for(int c = 0; c < n.cols; c++)
        {
            float v = ldd->data[r][c];
            if(pcr::isMV(v) || !std::isfinite(v)) continue;
            int k = (int)(std::lround(v));
            if(k < 1 || k > 9)
            {
                throw std::runtime_error("The drain direction map has a value " + std::to_string(v) + " (row " + std::to_string(r) + ", column " + std::to_string(c) + "); drain directions are 1 to 9 (5: a pit)");
            }
            size_t i = (size_t)(r) * n.cols + c;
            n.valid[i] = 1;
            nvalid++;
            if(k == 5) continue;
            int rn = r + dr[k], cn = c + dc[k];
            if(rn < 0 || cn < 0 || rn >= n.rows || cn >= n.cols) continue;
            float vn = ldd->data[rn][cn];
            if(pcr::isMV(vn) || !std::isfinite(vn)) continue;
            n.down[i] = rn * n.cols + cn;
        }
    }
    for(size_t i = 0; i < N; i++)
    {
        if(n.valid[i] && n.down[i] >= 0) inflow[(size_t)(n.down[i])]++;
    }
    n.order.reserve(nvalid);
    for(size_t i = 0; i < N; i++)
    {
        if(n.valid[i] && inflow[i] == 0) n.order.push_back((int)(i));
    }
    for(size_t h = 0; h < n.order.size(); h++)
    {
        int d = n.down[(size_t)(n.order[h])];
        if(d >= 0 && --inflow[(size_t)(d)] == 0) n.order.push_back(d);
    }
    n.loops = nvalid - n.order.size();
    return n;
}

inline float At(const GeoMapf * m, int i, int cols)
{
    return m->data[i / cols][i % cols];
}

inline void Set(GeoMapf * m, int i, int cols, float v)
{
    m->data[i / cols][i % cols] = v;
}

// the sum of the material of every cell upstream, the cell itself included (missing material counts as 0)
inline GeoMapf * Accuflux(const GeoMapf * ldd, const GeoMapf * material, size_t * loops = nullptr)
{
    SameSize(ldd,material,"Accuflux");
    Network n = BuildNetwork(ldd);
    if(loops) *loops = n.loops;
    std::vector<double> acc((size_t)(n.rows) * n.cols,0.0);
    for(int i : n.order)
    {
        float m = At(material,i,n.cols);
        if(!pcr::isMV(m) && std::isfinite(m)) acc[(size_t)(i)] += m;
        int d = n.down[(size_t)(i)];
        if(d >= 0) acc[(size_t)(d)] += acc[(size_t)(i)];
    }
    GeoMapf * out = NewMV(ldd);
    for(int i : n.order) Set(out,i,n.cols,(float)(acc[(size_t)(i)]));
    return out;
}

// the area (m²) that drains through every cell, the cell included
inline GeoMapf * UpstreamArea(const GeoMapf * ldd, size_t * loops = nullptr)
{
    GeoMapf * area = ldd->GetCopy();
    CellSize cs(ldd);
    for(int r = 0; r < area->nrRows(); r++)
    {
        double dx, dy;
        cs.Row(r,ldd,dx,dy);
        for(int c = 0; c < area->nrCols(); c++) area->data[r][c] = (float)(dx * dy);
    }
    GeoMapf * out = Accuflux(ldd,area,loops);
    delete area;
    return out;
}

// pits (and cells that drain off the grid) numbered 1, 2, ... row by row; 0 elsewhere
inline GeoMapf * Pit(const GeoMapf * ldd)
{
    Network n = BuildNetwork(ldd);
    GeoMapf * out = NewMV(ldd);
    int id = 0;
    for(size_t i = 0; i < n.down.size(); i++)
    {
        if(!n.valid[i]) continue;
        Set(out,(int)(i),n.cols,n.down[i] < 0? (float)(++id) : 0.0f);
    }
    return out;
}

// every cell gets the value of the first cell with a value (not 0) it drains to: the catchments of those cells; 0 when it
// drains to none
inline GeoMapf * Catchment(const GeoMapf * ldd, const GeoMapf * points, size_t * loops = nullptr)
{
    SameSize(ldd,points,"Catchment");
    Network n = BuildNetwork(ldd);
    if(loops) *loops = n.loops;
    GeoMapf * out = NewMV(ldd);
    for(auto it = n.order.rbegin(); it != n.order.rend(); ++it)
    {
        int i = *it;
        float p = At(points,i,n.cols);
        if(!pcr::isMV(p) && std::isfinite(p) && p != 0.0f)
        {
            Set(out,i,n.cols,p);
        }else
        {
            int d = n.down[(size_t)(i)];
            Set(out,i,n.cols,d >= 0? At(out,d,n.cols) : 0.0f);
        }
    }
    return out;
}

// the catchment of every pit or outlet, numbered as by Pit
inline GeoMapf * Subcatchments(const GeoMapf * ldd, size_t * loops = nullptr)
{
    GeoMapf * pits = Pit(ldd);
    GeoMapf * out = Catchment(ldd,pits,loops);
    delete pits;
    return out;
}

// Strahler stream order: 1 at the sources, one higher where two streams of the same order meet
inline GeoMapf * StreamOrder(const GeoMapf * ldd, size_t * loops = nullptr)
{
    Network n = BuildNetwork(ldd);
    if(loops) *loops = n.loops;
    size_t N = (size_t)(n.rows) * n.cols;
    std::vector<int> ord(N,0), maxin(N,0), nmax(N,0);
    for(int i : n.order)
    {
        size_t u = (size_t)(i);
        ord[u] = maxin[u] == 0? 1 : (nmax[u] >= 2? maxin[u] + 1 : maxin[u]);
        int d = n.down[u];
        if(d >= 0)
        {
            size_t dv = (size_t)(d);
            if(ord[u] > maxin[dv]) { maxin[dv] = ord[u]; nmax[dv] = 1; }
            else if(ord[u] == maxin[dv]) nmax[dv]++;
        }
    }
    GeoMapf * out = NewMV(ldd);
    for(int i : n.order) Set(out,i,n.cols,(float)(ord[(size_t)(i)]));
    return out;
}

// the distance along the drain directions to the outlet (m)
inline GeoMapf * FlowLength(const GeoMapf * ldd, size_t * loops = nullptr)
{
    Network n = BuildNetwork(ldd);
    if(loops) *loops = n.loops;
    CellSize cs(ldd);
    std::vector<double> dist((size_t)(n.rows) * n.cols,0.0);
    for(auto it = n.order.rbegin(); it != n.order.rend(); ++it)
    {
        size_t i = (size_t)(*it);
        int d = n.down[i];
        if(d < 0) continue;
        int r = (int)(i / (size_t)(n.cols)), c = (int)(i % (size_t)(n.cols));
        int rd = d / n.cols, cd = d % n.cols;
        double dx, dy;
        cs.Row(r,ldd,dx,dy);
        double step = std::sqrt((double)((rd - r) * (rd - r)) * dy * dy + (double)((cd - c) * (cd - c)) * dx * dx);
        dist[i] = dist[(size_t)(d)] + step;
    }
    GeoMapf * out = NewMV(ldd);
    for(int i : n.order) Set(out,i,n.cols,(float)(dist[(size_t)(i)]));
    return out;
}

// the least accumulated cost from the source cells (points not 0), moving over 8 neighbours with the friction (cost per
// meter, the mean of the two cells); start: the cost at the sources. Missing friction blocks the way.
inline GeoMapf * Spread(const GeoMapf * points, const GeoMapf * friction, double start)
{
    SameSize(points,friction,"Spread");
    const int rows = points->nrRows(), cols = points->nrCols();
    size_t N = (size_t)(rows) * cols;
    CellSize cs(points);
    std::vector<double> cost(N,std::numeric_limits<double>::infinity());
    typedef std::pair<double,int> QI;
    std::priority_queue<QI,std::vector<QI>,std::greater<QI>> q;
    auto fr = [&](int r, int c) -> double
    {
        float f = friction->data[r][c];
        return (pcr::isMV(f) || !std::isfinite(f) || f < 0.0f)? -1.0 : (double)(f);
    };
    for(int r = 0; r < rows; r++)
    {
        for(int c = 0; c < cols; c++)
        {
            float p = points->data[r][c];
            if(!pcr::isMV(p) && std::isfinite(p) && p != 0.0f && fr(r,c) >= 0.0)
            {
                size_t i = (size_t)(r) * cols + c;
                cost[i] = start;
                q.push({start,(int)(i)});
            }
        }
    }
    const int * dr = LddDR();
    const int * dc = LddDC();
    while(!q.empty())
    {
        QI t = q.top();
        q.pop();
        size_t i = (size_t)(t.second);
        if(t.first > cost[i]) continue;
        int r = (int)(i / (size_t)(cols)), c = (int)(i % (size_t)(cols));
        double fi = fr(r,c);
        double dx, dy;
        cs.Row(r,points,dx,dy);
        for(int k = 1; k <= 9; k++)
        {
            if(k == 5) continue;
            int rn = r + dr[k], cn = c + dc[k];
            if(rn < 0 || cn < 0 || rn >= rows || cn >= cols) continue;
            double fn = fr(rn,cn);
            if(fn < 0.0) continue;
            double len = (dr[k] != 0 && dc[k] != 0)? std::sqrt(dx * dx + dy * dy) : (dr[k] != 0? dy : dx);
            double nc = t.first + 0.5 * (fi + fn) * len;
            size_t j = (size_t)(rn) * cols + cn;
            if(nc < cost[j])
            {
                cost[j] = nc;
                q.push({nc,(int)(j)});
            }
        }
    }
    GeoMapf * out = NewMV(points);
    for(size_t i = 0; i < N; i++)
    {
        if(std::isfinite(cost[i])) Set(out,(int)(i),cols,(float)(cost[i]));
    }
    return out;
}

// slope as a fraction (rise over run) or in degrees, from the 3 x 3 neighbourhood (Horn), in meters also for degrees grids
inline GeoMapf * SlopeMap(const GeoMapf * dem, bool degrees)
{
    GeoMapf * out = NewMV(dem);
    CellSize cs(dem);
    const int rows = dem->nrRows(), cols = dem->nrCols();
    auto z = [&](int r, int c, float self) -> float
    {
        if(r < 0 || c < 0 || r >= rows || c >= cols) return self;
        float v = dem->data[r][c];
        return (pcr::isMV(v) || !std::isfinite(v))? self : v;
    };
    for(int r = 0; r < rows; r++)
    {
        double dx, dy;
        cs.Row(r,dem,dx,dy);
        for(int c = 0; c < cols; c++)
        {
            float s = dem->data[r][c];
            if(pcr::isMV(s) || !std::isfinite(s)) continue;
            double a = z(r-1,c-1,s), b = z(r-1,c,s), cc = z(r-1,c+1,s), d = z(r,c-1,s), f = z(r,c+1,s), g = z(r+1,c-1,s), h = z(r+1,c,s), i = z(r+1,c+1,s);
            double gx = ((cc + 2.0 * f + i) - (a + 2.0 * d + g))/(8.0 * dx);
            double gy = ((g + 2.0 * h + i) - (a + 2.0 * b + cc))/(8.0 * dy);
            double sl = std::sqrt(gx * gx + gy * gy);
            out->data[r][c] = (float)(degrees? std::atan(sl) * 180.0/3.14159265358979 : sl);
        }
    }
    return out;
}

} // namespace fhhydro

#endif // HYDROLOGY_H
