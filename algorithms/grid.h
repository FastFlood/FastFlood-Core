#ifndef FHALG_GRID_H
#define FHALG_GRID_H

/*
 * A plain grid of values for the algorithms (row major, NaN: no value) with the cell size, so that the algorithms do
 * not depend on the map classes of the program; the tools copy their maps in and out.
 */

#include <vector>
#include <cmath>
#include <limits>
#include <algorithm>

namespace fhalg
{

struct Grid
{
    int rows = 0, cols = 0;
    double dx = 1.0, dy = 1.0;            // cell size (m), both positive
    std::vector<float> v;

    Grid() {}
    Grid(int r, int c, double cell, float fill = std::numeric_limits<float>::quiet_NaN()) : rows(r), cols(c), dx(cell), dy(cell), v((size_t)(r) * c,fill) {}
    float & at(int r, int c) { return v[(size_t)(r) * cols + c]; }
    float at(int r, int c) const { return v[(size_t)(r) * cols + c]; }
    bool in(int r, int c) const { return r >= 0 && c >= 0 && r < rows && c < cols; }
    bool ok(int r, int c) const { return in(r,c) && std::isfinite(at(r,c)); }
    size_t size() const { return v.size(); }
    Grid like(float fill = std::numeric_limits<float>::quiet_NaN()) const { Grid g(rows,cols,dx,fill); g.dy = dy; return g; }
};

inline float NaNf() { return std::numeric_limits<float>::quiet_NaN(); }

// the eight neighbours: row and column offsets, and the distance in cells
static const int N8R[8] = {-1,-1,-1,0,0,1,1,1};
static const int N8C[8] = {-1,0,1,-1,1,-1,0,1};
static const double N8D[8] = {1.41421356,1.0,1.41421356,1.0,1.0,1.41421356,1.0,1.41421356};

// the gradient (dz/dx east, dz/dy north) of a cell by the 3 x 3 window of Horn, missing neighbours as the centre
inline bool Gradient(const Grid & g, int r, int c, double & gx, double & gy)
{
    if(!g.ok(r,c)) return false;
    float z0 = g.at(r,c);
    auto z = [&](int dr, int dc) { int rr = r + dr, cc = c + dc; return g.ok(rr,cc)? (double)(g.at(rr,cc)) : (double)(z0); };
    gx = ((z(-1,1) + 2 * z(0,1) + z(1,1)) - (z(-1,-1) + 2 * z(0,-1) + z(1,-1))) / (8.0 * g.dx);
    gy = ((z(-1,-1) + 2 * z(-1,0) + z(-1,1)) - (z(1,-1) + 2 * z(1,0) + z(1,1))) / (8.0 * g.dy);
    return true;
}

// the mean of blocks of f x f cells (a coarser grid)
inline Grid Coarsen(const Grid & g, int f)
{
    if(f <= 1) return g;
    Grid o((g.rows + f - 1) / f,(g.cols + f - 1) / f,g.dx * f);
    o.dy = g.dy * f;
    for(int r = 0; r < o.rows; r++) for(int c = 0; c < o.cols; c++)
    {
        double s = 0;
        int n = 0;
        for(int i = r * f; i < std::min(g.rows,(r + 1) * f); i++) for(int j = c * f; j < std::min(g.cols,(c + 1) * f); j++) if(std::isfinite(g.at(i,j))) { s += g.at(i,j); n++; }
        if(n > 0) o.at(r,c) = (float)(s / n);
    }
    return o;
}

// a coarse grid back to the fine one (bilinear between the centres of the coarse cells; f: the factor)
inline Grid Refine(const Grid & coarse, int f, int rows, int cols)
{
    Grid o(rows,cols,coarse.dx / f);
    o.dy = coarse.dy / f;
    for(int r = 0; r < rows; r++) for(int c = 0; c < cols; c++)
    {
        double y = (r + 0.5) / f - 0.5, x = (c + 0.5) / f - 0.5;
        int r0 = (int)(std::floor(y)), c0 = (int)(std::floor(x));
        double fy = y - r0, fx = x - c0;
        double s = 0, w = 0;
        for(int i = 0; i < 2; i++) for(int j = 0; j < 2; j++)
        {
            int rr = std::clamp(r0 + i,0,coarse.rows - 1), cc = std::clamp(c0 + j,0,coarse.cols - 1);
            float v = coarse.at(rr,cc);
            if(!std::isfinite(v)) continue;
            double ww = (i? fy : 1 - fy) * (j? fx : 1 - fx);
            s += ww * v; w += ww;
        }
        if(w > 0) o.at(r,c) = (float)(s / w);
    }
    return o;
}

}

#endif
