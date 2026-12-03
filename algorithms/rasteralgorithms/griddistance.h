#ifndef GRIDDISTANCE_H
#define GRIDDISTANCE_H

/*
 * Distance transforms of grids in rows: the distance of every cell to the nearest target cell, with cells of dx by dy
 * (target: 1 for a target cell). One place for the methods, used by the tools (Proximity, fhgistools.h), the bathymetry
 * (bathymetry.h), DistanceTransform (mapdistance.h) and the GPU version of jump flooding (fhdistance.h):
 *  - NearestSite, ExactDistance: exact Euclidean (Felzenszwalb and Huttenlocher; the nearest target row per column,
 *    then the lower envelope of parabolas along the rows); also gives the nearest target of every cell.
 *  - SweepDistance: fast sweeping (the eikonal equation |grad d| = 1 in four sweeps over the grid, twice); within about
 *    a cell of the exact distance (first order).
 *  - JumpSteps, JumpPass, JumpFloodCpu: jump flooding (Rong and Tan 2006): every cell keeps the nearest target it
 *    knows and looks at the targets known by the cells at k cells in eight directions, k = N/2, N/4, ... 1, then once
 *    more at k = 1; nearly always exact. Every pass is the same for all cells (the GPU runs the same passes).
 * Without targets the distances are 1e30 and the nearest targets -1.
 */

#include <vector>
#include <cmath>
#include <algorithm>
#include <cstddef>

namespace griddist
{

// the nearest site of every cell (exact Euclidean, with cell sizes dx and dy, Felzenszwalb and Huttenlocher): the index
// of the site (r * cols + c, -1 when there is none) and its distance (in the units of dx and dy)
inline void NearestSite(const std::vector<char> & site, int rows, int cols, double dx, double dy, std::vector<int> & nearest, std::vector<float> & dist)
{
    const double INF = 1e30;
    //along the columns: the nearest site row in the same column
    std::vector<int> col_row((size_t)(rows) * cols,-1);
    for(int c = 0; c < cols; c++)
    {
        int last = -1;
        for(int r = 0; r < rows; r++)
        {
            if(site[(size_t)(r) * cols + c]) last = r;
            col_row[(size_t)(r) * cols + c] = last;
        }
        last = -1;
        for(int r = rows - 1; r >= 0; r--)
        {
            size_t i = (size_t)(r) * cols + c;
            if(site[i]) last = r;
            if(last >= 0 && (col_row[i] < 0 || (last - r) < (r - col_row[i]))) col_row[i] = last;
        }
    }
    //along the rows: the lower envelope of the parabolas of the columns
    nearest.assign((size_t)(rows) * cols,-1);
    dist.assign((size_t)(rows) * cols,(float)(INF));
    std::vector<double> h(cols), z(cols + 1);
    std::vector<int> v(cols);
    for(int r = 0; r < rows; r++)
    {
        for(int c = 0; c < cols; c++)
        {
            int sr = col_row[(size_t)(r) * cols + c];
            h[c] = sr < 0? INF : ((sr - r) * dy) * ((sr - r) * dy);
        }
        int k = -1;
        for(int q = 0; q < cols; q++)
        {
            if(h[q] >= INF) continue;
            double fq = h[q] + (q * dx) * (q * dx);
            while(k >= 0)
            {
                double fv = h[v[k]] + (v[k] * dx) * (v[k] * dx);
                double s = (fq - fv)/(2.0 * dx * dx * (q - v[k]));
                if(s <= z[k]) k--;
                else
                {
                    k++;
                    v[k] = q;
                    z[k] = s;
                    z[k + 1] = INF;
                    break;
                }
            }
            if(k < 0)
            {
                k = 0;
                v[0] = q;
                z[0] = -INF;
                z[1] = INF;
            }
        }
        if(k < 0) continue;
        int j = 0;
        for(int c = 0; c < cols; c++)
        {
            //(the breakpoints are in column units)
            while(j < k && z[j + 1] < c) j++;
            int q = v[j];
            int sr = col_row[(size_t)(r) * cols + q];
            size_t i = (size_t)(r) * cols + c;
            nearest[i] = sr * cols + q;
            dist[i] = (float)(std::sqrt(h[q] + ((c - q) * dx) * ((c - q) * dx)));
        }
    }
}


// the exact distance of every cell to the nearest target
inline std::vector<float> ExactDistance(const std::vector<char> & target, int rows, int cols, double dx, double dy)
{
    std::vector<int> nearest;
    std::vector<float> dist;
    NearestSite(target,rows,cols,dx,dy,nearest,dist);
    return dist;
}

// fast sweeping; returns the distance
inline std::vector<float> SweepDistance(const std::vector<char> & target, int R, int C, double dx, double dy, int cycles = 2)
{
    const float INF = 1e30f;
    size_t N = (size_t)(R) * (size_t)(C);
    std::vector<float> d(N,INF);
    for(size_t i = 0; i < N; i++) if(target[i]) d[i] = 0.0f;
    double ix2 = 1.0 / (dx * dx), iy2 = 1.0 / (dy * dy);
    auto update = [&](int r, int c)
    {
        size_t i = (size_t)(r) * C + c;
        if(d[i] == 0.0f) return;
        double a = INF, b = INF;
        if(c > 0) a = std::min(a,(double)(d[i - 1]));
        if(c < C - 1) a = std::min(a,(double)(d[i + 1]));
        if(r > 0) b = std::min(b,(double)(d[i - (size_t)(C)]));
        if(r < R - 1) b = std::min(b,(double)(d[i + (size_t)(C)]));
        if(a >= INF && b >= INF) return;
        double u = std::min(a + dx,b + dy);
        if(a < INF && b < INF)
        {
            //((u - a) / dx)^2 + ((u - b) / dy)^2 = 1
            double qa = ix2 + iy2, qb = -2.0 * (a * ix2 + b * iy2), qc = a * a * ix2 + b * b * iy2 - 1.0;
            double disc = qb * qb - 4.0 * qa * qc;
            if(disc >= 0.0)
            {
                double s = (-qb + std::sqrt(disc)) / (2.0 * qa);
                if(s > a && s > b) u = std::min(u,s);
            }
        }
        if(u < d[i]) d[i] = (float)(u);
    };
    for(int it = 0; it < cycles; it++)
    {
        for(int r = 0; r < R; r++) for(int c = 0; c < C; c++) update(r,c);
        for(int r = R - 1; r >= 0; r--) for(int c = 0; c < C; c++) update(r,c);
        for(int r = R - 1; r >= 0; r--) for(int c = C - 1; c >= 0; c--) update(r,c);
        for(int r = 0; r < R; r++) for(int c = C - 1; c >= 0; c--) update(r,c);
    }
    return d;
}

// the steps of jump flooding: N/2, N/4, ... 1 (N the power of two at least the larger side), then 1 once more
inline std::vector<int> JumpSteps(int R, int C)
{
    int n = 1;
    while(n < std::max(R,C)) n *= 2;
    std::vector<int> st;
    for(int k = std::max(1,n / 2); k >= 1; k /= 2) st.push_back(k);
    st.push_back(1);
    return st;
}

// one pass of jump flooding on the CPU (all cores)
inline void JumpPass(const std::vector<int> & src, std::vector<int> & dst, int R, int C, double dx, double dy, int k)
{
    #pragma omp parallel for schedule(static)
    for(int r = 0; r < R; r++)
    {
        for(int c = 0; c < C; c++)
        {
            size_t i = (size_t)(r) * C + c;
            int best = src[i];
            double bd = 1e300;
            if(best >= 0)
            {
                double a = (double)(r - best / C) * dy, b = (double)(c - best % C) * dx;
                bd = a * a + b * b;
            }
            for(int y = -1; y <= 1; y++) for(int x = -1; x <= 1; x++)
            {
                if(x == 0 && y == 0) continue;
                int rr = r + y * k, cc = c + x * k;
                if(rr < 0 || cc < 0 || rr >= R || cc >= C) continue;
                int s = src[(size_t)(rr) * C + cc];
                if(s < 0 || s == best) continue;
                double a = (double)(r - s / C) * dy, b = (double)(c - s % C) * dx;
                double dd = a * a + b * b;
                if(dd < bd) { bd = dd; best = s; }
            }
            dst[i] = best;
        }
    }
}

// the distance of every cell to the nearest target given per cell (-1: none, distance 1e30)
inline std::vector<float> NearestDistance(const std::vector<int> & nearest, int R, int C, double dx, double dy)
{
    std::vector<float> d(nearest.size(),1e30f);
    for(size_t i = 0; i < nearest.size(); i++)
    {
        int s = nearest[i];
        if(s < 0) continue;
        double a = (double)((int)(i / (size_t)(C)) - s / C) * dy, b = (double)((int)(i % (size_t)(C)) - s % C) * dx;
        d[i] = (float)(std::sqrt(a * a + b * b));
    }
    return d;
}

// jump flooding on the CPU: nearest (in: the targets, r * cols + c, -1 for the others; out: the nearest target of
// every cell); returns the distance
inline std::vector<float> JumpFloodCpu(std::vector<int> & nearest, int R, int C, double dx, double dy)
{
    size_t N = (size_t)(R) * (size_t)(C);
    std::vector<int> tmp(N,-1);
    for(int k : JumpSteps(R,C))
    {
        JumpPass(nearest,tmp,R,C,dx,dy,k);
        nearest.swap(tmp);
    }
    return NearestDistance(nearest,R,C,dx,dy);
}

} // namespace griddist

#endif // GRIDDISTANCE_H
