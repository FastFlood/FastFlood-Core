#ifndef MPCOAST_H
#define MPCOAST_H

// the sea of a coastal run of the multiphase solver (mpsolver.h): filling the sea to a level from the edges of the
// grid, and finding the seaward edge

#include "mpsolver.h"

namespace mp
{

// the sea of a coastal run: every cell below the level that is connected to an edge of the grid (or to the edge given:
// 0 west, 1 east, 2 south (first row), 3 north (last row); -1 any) is filled to the level; inland depressions stay dry.
// data_edge: where the data end inside the grid counts as an edge too
inline int MPFillSea(MPSolver & s, double level, int edge = -1, bool data_edge = false)
{
    std::vector<uint8_t> sea(s.h.size(),0);
    std::vector<size_t> stack;
    auto seed = [&](int r, int c)
    {
        size_t i = s.Id(r,c);
        if(s.active[i] && s.z[i] < level && !sea[i]) { sea[i] = 1; stack.push_back(i); }
    };
    for(int r = 0; r < s.nr; r++) { if(edge < 0 || edge == 0) seed(r,0); if(edge < 0 || edge == 1) seed(r,s.nc - 1); }
    for(int c = 0; c < s.nc; c++) { if(edge < 0 || edge == 2) seed(0,c); if(edge < 0 || edge == 3) seed(s.nr - 1,c); }
    const int dr[4] = {1,-1,0,0}, dc[4] = {0,0,1,-1};
    if(data_edge)
        for(int r = 1; r < s.nr - 1; r++) for(int c = 1; c < s.nc - 1; c++) for(int k = 0; k < 4; k++)
            if(!s.active[s.Id(r + dr[k],c + dc[k])]) seed(r,c);
    while(!stack.empty())
    {
        size_t i = stack.back(); stack.pop_back();
        int r = (int)(i / s.nc), c = (int)(i % s.nc);
        for(int k = 0; k < 4; k++)
        {
            int rr = r + dr[k], cc = c + dc[k];
            if(rr >= 0 && cc >= 0 && rr < s.nr && cc < s.nc) seed(rr,cc);
        }
    }
    int n = 0;
    for(size_t i = 0; i < sea.size(); i++) if(sea[i]) { s.SetMaterial((int)(i / s.nc),(int)(i % s.nc),level - s.z[i],0.0); n++; }
    s.still_level = level;
    return n;
}

// the edge of the grid with the most sea below a level (0 west, 1 east, 2 south, 3 north)
inline int MPSeawardEdge(const MPSolver & s, double level)
{
    int best = 0, nb = -1;
    for(int e = 0; e < 4; e++)
    {
        int n = 0;
        int len = e < 2? s.nr : s.nc;
        for(int k = 0; k < len; k++)
        {
            int r = e < 2? k : (e == 2? 0 : s.nr - 1), c = e < 2? (e == 0? 0 : s.nc - 1) : k;
            size_t i = s.Id(r,c);
            if(s.active[i] && s.z[i] < level) n++;
        }
        if(n > nb) { nb = n; best = e; }
    }
    return best;
}

}

#endif // MPCOAST_H
