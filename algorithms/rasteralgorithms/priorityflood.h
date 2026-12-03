#ifndef PRIORITYFLOOD_H
#define PRIORITYFLOOD_H

/*
 * Priority flood (Barnes, Lehman and Mulla 2014) on a grid of floats in rows (NaN: missing): water rises from start
 * cells (the edges of the map, or the edges of gaps), lowest first; every cell that is entered gets at least the height
 * of the cell it was entered from plus eps (at least the next float), so every cell keeps a way down to a start cell
 * (eps 0: flat filled areas).
 * Cells of equal height are taken in the order they were reached, so the result does not depend on the queue.
 * Used by: the flow networks (fhflownetwork.h), breaching (fhhazardterrain.h), the filling of terrain (fhterraininpaint.h).
 */

#include <vector>
#include <queue>
#include <cmath>
#include <cstddef>
#include <utility>

namespace pflood
{

// the eight neighbours: rows and columns
const int NR[8] = {-1,-1,-1,0,0,1,1,1};
const int NC[8] = {-1,0,1,-1,1,-1,0,1};

// the cells at the edge of the grid, or next to a missing cell (not missing themselves)
inline std::vector<size_t> EdgeCells(const std::vector<float> & z, int R, int C)
{
    std::vector<size_t> e;
    for(int r = 0; r < R; r++) for(int c = 0; c < C; c++)
    {
        size_t i = (size_t)(r) * C + c;
        if(std::isnan(z[i])) continue;
        bool edge = r == 0 || c == 0 || r == R - 1 || c == C - 1;
        for(int k = 0; k < 8 && !edge; k++) if(std::isnan(z[(size_t)(r + NR[k]) * C + c + NC[k]])) edge = true;
        if(edge) e.push_back(i);
    }
    return e;
}

// floods z from the start cells into the cells for which enter(j) is true (never into missing cells); eps: the least
// rise per cell (times the square root of 2 across a corner when diagonal); from: per cell the cell it was entered from
// (-1: a start cell or not reached); order: the cells in the order they were taken (start cells too)
template<class Enter>
void Flood(std::vector<float> & z, int R, int C, const std::vector<size_t> & start, Enter enter, double eps = 0.0,
           bool diagonal = false, std::vector<int> * from = nullptr, std::vector<int> * order = nullptr)
{
    size_t N = (size_t)(R) * C;
    std::vector<char> done(N,0);
    if(from) from->assign(N,-1);
    if(order) { order->clear(); order->reserve(N); }
    //(lowest first; of equal heights the first reached)
    using Key = std::pair<float,unsigned long long>;
    using Item = std::pair<Key,size_t>;
    std::priority_queue<Item,std::vector<Item>,std::greater<Item>> pq;
    unsigned long long count = 0;
    for(size_t i : start)
    {
        if(done[i] || std::isnan(z[i])) continue;
        done[i] = 1;
        pq.push({{z[i],count++},i});
    }
    while(!pq.empty())
    {
        Item t = pq.top();
        pq.pop();
        size_t i = t.second;
        if(order) order->push_back((int)(i));
        int r = (int)(i / (size_t)(C)), c = (int)(i % (size_t)(C));
        for(int k = 0; k < 8; k++)
        {
            int rr = r + NR[k], cc = c + NC[k];
            if(rr < 0 || cc < 0 || rr >= R || cc >= C) continue;
            size_t j = (size_t)(rr) * C + cc;
            if(done[j] || std::isnan(z[j]) || !enter(j)) continue;
            done[j] = 1;
            double step = (diagonal && NR[k] != 0 && NC[k] != 0)? eps * 1.4142135623730951 : eps;
            float lo = (float)((double)(z[i]) + step);
            //(a rise smaller than the precision of the heights: the next float up, so the way down stays)
            if(eps > 0.0 && lo <= z[i]) lo = std::nextafter(z[i],INFINITY);
            if(z[j] < lo) z[j] = lo;
            if(from) (*from)[j] = (int)(i);
            pq.push({{z[j],count++},j});
        }
    }
}

// the whole grid flooded from its edges and missing cells
inline void FillFromEdges(std::vector<float> & z, int R, int C, double eps = 0.0, std::vector<int> * from = nullptr,
                          std::vector<int> * order = nullptr)
{
    Flood(z,R,C,EdgeCells(z,R,C),[](size_t){ return true; },eps,false,from,order);
}

} // namespace pflood

#endif // PRIORITYFLOOD_H
