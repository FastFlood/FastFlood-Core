#ifndef SPREAD_H
#define SPREAD_H

#include "../geospatial/map/map.h"
//standard headers keep C++ linkage, also when this file is included inside an extern "C" block (dtmfilter.h)
extern "C++"
{
#include <queue>
#include <vector>
#include <functional>
}

#define FF_MULT_DELT 0.0000002
//(-flatres 0: the flats of the routing elevation drain only towards their outlet, see SpreadMonotonicReconstructFlatRes)
extern "C++"
{
inline int g_ff_flatres = 1;
}
extern "C"
{

    
//monotonic reconstruction by alternating sweeps until nothing changes (the original method, see SpreadMonotonicReconstruct)
inline GeoMapf * SpreadMonotonicReconstructSweep(GeoMapf * DEM, float delta,int iter_max = 0)
{



    //MaskedRaster<float> raster_data(DEM->data.nr_rows(), DEM->data.nr_cols(), DEM->data.north(), DEM->data.west(), DEM->data.cell_size(),DEM->data.cell_sizeY());
    GeoMapf *map = DEM->GetCopy0();

    //initialize the map with friction values
    for(int r = 0; r < map->data.nr_rows();r++)
    {
        for(int c = 0; c < map->data.nr_cols();c++)
        {
            if(pcr::isMV(DEM->data[r][c]))
            {
                pcr::setMV(map->data[r][c]);
            }else {
                map->data[r][c] = 1e31;
            }
        }
    }


    float dx = map->cellSize();

    //we keep iterating through this algorithm untill there is no change left to make
    bool change = true;
    bool first = true;

    int iter = 0;

    while(change && ((iter_max <= 0) || (iter_max > 0 && iter < iter_max)))
    {
        iter ++;
        change = false;

        if(iter%2 == 0)
        {
            //first we move in right-lower direction
            for(int r = 0; r < map->data.nr_rows();r++)
            {
                for(int c = 0; c < map->data.nr_cols();c++)
                {
                    float v_points = DEM->data[r][c];

                    if(!pcr::isMV(v_points))
                    {
                        if((r-1 > -1))
                        {
                            float vn_points = DEM->data[r-1][c];
                            if(pcr::isMV(vn_points))
                            {
                                map->data[r][c] = DEM->data[r][c];
                            }else
                            {
                                float demh;

                                    demh = std::max(map->data[r-1][c] + (float)std::max(0.0001,FF_MULT_DELT*(double)map->data[r][c]) ,DEM->data[r][c]);

                                float mapn = std::min(demh,map->data[r][c]);
                                if(mapn < map->data[r][c])
                                {
                                    change = true;
                                    map->data[r][c] = mapn;
                                }
                            }
                        }else
                        {
                            map->data[r][c] = DEM->data[r][c];
                        }

                        if((c-1 > -1))
                        {
                            float vn_points = DEM->data[r][c-1];
                            if(pcr::isMV(vn_points))
                            {
                                map->data[r][c] = DEM->data[r][c];
                            }else
                            {
                                float demh;

                                    demh = std::max(map->data[r][c-1]+ (float)std::max(0.0001,FF_MULT_DELT*(double)map->data[r][c]),DEM->data[r][c]);

                                float mapn = std::min(demh,map->data[r][c]);
                                if(mapn < map->data[r][c])
                                {
                                    change = true;
                                    map->data[r][c] = mapn;
                                }
                            }
                        }else
                        {
                            map->data[r][c] = DEM->data[r][c];
                        }
                    }
                }
            }

            //then we move in left-upper direction
            for(int r = map->data.nr_rows()-1; r > -1 ;r--)
            {
                for(int c = map->data.nr_cols()-1; c > -1 ;c--)
                {
                    float v_points = DEM->data[r][c];

                    if(!pcr::isMV(v_points))
                    {
                        if((r+1 < map->data.nr_rows()))
                        {
                            float vn_points = DEM->data[r+1][c];
                            if(pcr::isMV(vn_points))
                            {
                                map->data[r][c] = DEM->data[r][c];
                            }else
                            {
                                float demh;

                                    demh = std::max(map->data[r+1][c]+ (float)std::max(0.0001,FF_MULT_DELT*(double)map->data[r][c]),DEM->data[r][c]);

                                float mapn = std::min(demh,map->data[r][c]);
                                if(mapn < map->data[r][c])
                                {
                                    change = true;
                                    map->data[r][c] = mapn;
                                }
                            }
                        }else
                        {
                            map->data[r][c] = DEM->data[r][c];
                        }

                        if((c+1 < map->data.nr_cols()))
                        {
                            float vn_points = DEM->data[r][c+1];
                            if(pcr::isMV(vn_points))
                            {
                                map->data[r][c] = DEM->data[r][c];
                            }else
                            {
                                float demh;

                                    demh = std::max(map->data[r][c+1]+ (float)std::max(0.0001,FF_MULT_DELT*(double)map->data[r][c]),DEM->data[r][c]);

                                float mapn = std::min(demh,map->data[r][c]);
                                if(mapn < map->data[r][c])
                                {
                                    change = true;
                                    map->data[r][c] = mapn;
                                }
                            }
                        }else
                        {
                            map->data[r][c] = DEM->data[r][c];
                        }
                    }

                }

            }
        }else
            {
                //first we move in right-lower direction
                for(int r = 0; r < map->data.nr_rows();r++)
                {
                    for(int c = map->data.nr_cols()-1; c > -1 ;c--)
                    {
                        float v_points = DEM->data[r][c];

                        if(!pcr::isMV(v_points))
                        {
                            if((r-1 > -1))
                            {
                                float vn_points = DEM->data[r-1][c];
                                if(pcr::isMV(vn_points))
                                {
                                    map->data[r][c] = DEM->data[r][c];
                                }else
                                {
                                    float demh;

                                        demh = std::max(map->data[r-1][c]+ (float)std::max(0.0001,FF_MULT_DELT*(double)map->data[r][c]),DEM->data[r][c]);

                                    float mapn = std::min(demh,map->data[r][c]);
                                    if(mapn < map->data[r][c])
                                    {
                                        change = true;
                                        map->data[r][c] = mapn;
                                    }
                                }
                            }else
                            {
                                map->data[r][c] = DEM->data[r][c];
                            }


                            if((c+1 < map->data.nr_cols()))
                            {
                                float vn_points = DEM->data[r][c+1];
                                if(pcr::isMV(vn_points))
                                {
                                    map->data[r][c] = DEM->data[r][c];
                                }else
                                {
                                    float demh;

                                        demh = std::max(map->data[r][c+1]+ (float)std::max(0.0001,FF_MULT_DELT*(double)map->data[r][c]),DEM->data[r][c]);

                                    float mapn = std::min(demh,map->data[r][c]);
                                    if(mapn < map->data[r][c])
                                    {
                                        change = true;
                                        map->data[r][c] = mapn;
                                    }
                                }
                            }else
                            {
                                map->data[r][c] = DEM->data[r][c];
                            }
                        }
                    }
                }


                //then we move in left-upper direction
                for(int r = map->data.nr_rows()-1; r > -1 ;r--)
                {
                    for(int c = 0; c < map->data.nr_cols();c++)
                    {
                        float v_points = DEM->data[r][c];

                        if(!pcr::isMV(v_points))
                        {
                            if((r+1 < map->data.nr_rows()))
                            {
                                float vn_points = DEM->data[r+1][c];
                                if(pcr::isMV(vn_points))
                                {
                                    map->data[r][c] = DEM->data[r][c];
                                }else
                                {
                                    float demh;

                                        demh = std::max(map->data[r+1][c]+ (float)std::max(0.0001,FF_MULT_DELT*(double)map->data[r][c]),DEM->data[r][c]);

                                    float mapn = std::min(demh,map->data[r][c]);
                                    if(mapn < map->data[r][c])
                                    {
                                        change = true;
                                        map->data[r][c] = mapn;
                                    }
                                }
                            }else
                            {
                                map->data[r][c] = DEM->data[r][c];
                            }

                            if((c-1 > -1))
                            {
                                float vn_points = DEM->data[r][c-1];
                                if(pcr::isMV(vn_points))
                                {
                                    map->data[r][c] = DEM->data[r][c];
                                }else
                                {
                                    float demh;


                                        demh = std::max(map->data[r][c-1]+ (float)std::max(0.0001,FF_MULT_DELT*(double)map->data[r][c]),DEM->data[r][c]);

                                    float mapn = std::min(demh,map->data[r][c]);
                                    if(mapn < map->data[r][c])
                                    {
                                        change = true;
                                        map->data[r][c] = mapn;
                                    }
                                }
                            }else
                            {
                                map->data[r][c] = DEM->data[r][c];
                            }
                        }

                    }
            }


        }


        first = false;

    }

    return map;

}

/*
 * @brief
 * Level of a cell filled from a neighbor at level m: the lowest level, at least the bed z, that lies an increment above
 * m, the increment being max(0.0001, FF_MULT_DELT * level). This is the value the sweeps converge to (they lower the
 * level from 1e31 with the increment of the level before each update), computed with the same steps.
 */
inline float MonotonicFillLevel(float m, float z)
{
    float x = 1e31f;
    for(int i = 0; i < 64; i++)
    {
        float demh = std::max(m + (float)std::max(0.0001,FF_MULT_DELT*(double)x),z);
        float xn = std::min(demh,x);
        if(!(xn < x))
        {
            break;
        }
        x = xn;
    }
    return x;
}

/*
 * @brief
 * Monotonic reconstruction of the elevation model: every cell gets the lowest level, at least its own elevation, from
 * which a path of strictly decreasing levels (by at least the increment of MonotonicFillLevel) leads to the edge of the
 * grid or a missing value. Cells on the edge or next to a missing value keep their elevation.
 * Computed with a priority queue (priority flood, Barnes et al. 2014): cells are finalized from the lowest level up, each
 * filling its unfinished neighbors. This is the state the alternating sweeps of SpreadMonotonicReconstructSweep converge
 * to, in one pass instead of many (the sweeps need several visits per cell, and a sweep pair for every change of
 * direction along a path). delta and iter_max are not used (as in the sweeps).
 */
inline GeoMapf * SpreadMonotonicReconstruct(GeoMapf * DEM, float delta,int iter_max = 0)
{
    GeoMapf *map = DEM->GetCopy0();
    int rows = map->data.nr_rows();
    int cols = map->data.nr_cols();

    typedef std::pair<float,int> FFPQItem;
    std::priority_queue<FFPQItem,std::vector<FFPQItem>,std::greater<FFPQItem>> pq;
    std::vector<unsigned char> done(((size_t)(rows)) * ((size_t)(cols)),0);

    auto is_mv = [&](int r, int c)
    {
        return r < 0 || c < 0 || r >= rows || c >= cols || pcr::isMV(DEM->data[r][c]);
    };

    for(int r = 0; r < rows; r++)
    {
        for(int c = 0; c < cols; c++)
        {
            if(pcr::isMV(DEM->data[r][c]))
            {
                pcr::setMV(map->data[r][c]);
                continue;
            }
            //edge of the grid or next to a missing value: keeps its elevation
            if(is_mv(r-1,c) || is_mv(r+1,c) || is_mv(r,c-1) || is_mv(r,c+1))
            {
                map->data[r][c] = DEM->data[r][c];
                pq.push(FFPQItem(map->data[r][c],r * cols + c));
            }else
            {
                map->data[r][c] = 1e31f;
            }
        }
    }

    const int dr[4] = {-1,1,0,0};
    const int dc[4] = {0,0,-1,1};
    while(!pq.empty())
    {
        FFPQItem it = pq.top();
        pq.pop();
        int i = it.second;
        if(done[i])
        {
            continue;
        }
        int r = i / cols;
        int c = i % cols;
        if(it.first > map->data[r][c])
        {
            continue;
        }
        done[i] = 1;
        float m = map->data[r][c];
        for(int k = 0; k < 4; k++)
        {
            int r2 = r + dr[k];
            int c2 = c + dc[k];
            if(is_mv(r2,c2) || done[r2 * cols + c2])
            {
                continue;
            }
            float x = MonotonicFillLevel(m,DEM->data[r2][c2]);
            if(x < map->data[r2][c2])
            {
                map->data[r2][c2] = x;
                pq.push(FFPQItem(x,r2 * cols + c2));
            }
        }
    }
    return map;
}



/*
 * @brief
 * Monotonic reconstruction of the elevation model for the routing, with the flats resolved towards lower and away from
 * higher terrain (Garbrecht and Martz 1997, in the linear form of Barnes, Lehman and Mulla 2014), instead of only towards
 * the outlet of each flat.
 *
 * 1. The depressions are filled to their spill level (priority flood, no increment).
 * 2. A flat is a connected set of cells of the same filled level without a lower neighbor (cells on the edge of the grid
 *    or next to a missing value are outlets, never part of a flat). Per flat two distances (in cells, 4-connected):
 *    from its low edge (the cells next to a cell of the same level that drains) and from its high edge (the cells next
 *    to higher terrain). The level of a flat cell is raised by eps * (4 * distance to the low edge + 3 * (largest distance
 *    to the high edge in the flat - distance to the high edge)): the water then drains towards the outlet along the
 *    middle of the flat (a flat valley floor, a hydro-flattened river, a filled depression), following the shape of
 *    the flat instead of the radial pattern of the distance to the outlet cell alone, which follows the grid.
 * 3. The result goes through SpreadMonotonicReconstruct, which guarantees the drainage of every cell (it changes
 *    nothing where the raised flats already drain by the increment, and lifts the few cells beside a flat that became
 *    lower than the raised flat).
 * Linear in the number of cells apart from the two priority floods. g_ff_flatres 0: SpreadMonotonicReconstruct alone.
 */
inline GeoMapf * SpreadMonotonicReconstructFlatRes(GeoMapf * DEM, float delta,int iter_max = 0)
{
    if(g_ff_flatres <= 0)
    {
        return SpreadMonotonicReconstruct(DEM,delta,iter_max);
    }
    const int rows = DEM->data.nr_rows();
    const int cols = DEM->data.nr_cols();
    const size_t N = (size_t)rows * (size_t)cols;
    if(rows < 3 || cols < 3)
    {
        return SpreadMonotonicReconstruct(DEM,delta,iter_max);
    }
    auto is_mv = [&](int r, int c)
    {
        return r < 0 || c < 0 || r >= rows || c >= cols || pcr::isMV(DEM->data[r][c]);
    };
    const int dr[4] = {-1,1,0,0};
    const int dc[4] = {0,0,-1,1};
    //1. the filled level (no increment); edge cells keep their elevation
    std::vector<float> F(N,1e31f);
    std::vector<unsigned char> edge(N,0), done(N,0);
    {
        typedef std::pair<float,int> PQI;
        std::priority_queue<PQI,std::vector<PQI>,std::greater<PQI>> pq;
        for(int r = 0; r < rows; r++)
        {
            for(int c = 0; c < cols; c++)
            {
                size_t i = (size_t)r * cols + c;
                if(pcr::isMV(DEM->data[r][c])) { done[i] = 1; continue; }
                if(is_mv(r-1,c) || is_mv(r+1,c) || is_mv(r,c-1) || is_mv(r,c+1))
                {
                    edge[i] = 1;
                    F[i] = DEM->data[r][c];
                    pq.push(PQI(F[i],(int)i));
                }
            }
        }
        while(!pq.empty())
        {
            PQI it = pq.top();
            pq.pop();
            int i = it.second;
            if(done[(size_t)i] || it.first > F[(size_t)i]) continue;
            done[(size_t)i] = 1;
            int r = i / cols, c = i % cols;
            for(int k = 0; k < 4; k++)
            {
                int r2 = r + dr[k], c2 = c + dc[k];
                if(is_mv(r2,c2)) continue;
                size_t j = (size_t)r2 * cols + c2;
                if(done[j]) continue;
                float x = std::max(F[(size_t)i],DEM->data[r2][c2]);
                if(x < F[j]) { F[j] = x; pq.push(PQI(x,(int)j)); }
            }
        }
    }
    //2. the flats, their labels, low and high edges
    std::vector<int> label(N,-1);
    std::vector<int> tow(N,0), awy(N,0);
    std::vector<int> qlow, qhigh, stack;
    std::vector<int> maxaway;
    auto isflat = [&](size_t i, int r, int c) -> bool
    {
        if(edge[i] || pcr::isMV(DEM->data[r][c]) || !(F[i] < 1e30f)) return false;
        for(int k = 0; k < 4; k++)
        {
            int r2 = r + dr[k], c2 = c + dc[k];
            if(is_mv(r2,c2)) continue;
            if(F[(size_t)r2 * cols + c2] < F[i]) return false;
        }
        return true;
    };
    std::vector<unsigned char> flat(N,0);
    size_t nflat = 0;
    for(int r = 0; r < rows; r++)
    {
        for(int c = 0; c < cols; c++)
        {
            size_t i = (size_t)r * cols + c;
            if(isflat(i,r,c)) { flat[i] = 1; nflat++; }
        }
    }
    int nlab = 0;
    for(size_t i0 = 0; i0 < N; i0++)
    {
        if(!flat[i0] || label[i0] >= 0) continue;
        label[i0] = nlab;
        stack.clear();
        stack.push_back((int)i0);
        while(!stack.empty())
        {
            int i = stack.back(); stack.pop_back();
            int r = i / cols, c = i % cols;
            bool low = false, high = false;
            for(int k = 0; k < 4; k++)
            {
                int r2 = r + dr[k], c2 = c + dc[k];
                if(is_mv(r2,c2)) continue;
                size_t j = (size_t)r2 * cols + c2;
                if(F[j] == F[(size_t)i])
                {
                    if(flat[j]) { if(label[j] < 0) { label[j] = nlab; stack.push_back((int)j); } }
                    else low = true;
                }else if(F[j] > F[(size_t)i])
                {
                    high = true;
                }
            }
            if(low) { tow[(size_t)i] = 1; qlow.push_back(i); }
            if(high) { awy[(size_t)i] = 1; qhigh.push_back(i); }
        }
        nlab++;
    }
    maxaway.assign((size_t)nlab,0);
    //(breadth first from the low edges and from the high edges, inside each flat)
    for(size_t h = 0; h < qlow.size(); h++)
    {
        int i = qlow[h], r = i / cols, c = i % cols;
        for(int k = 0; k < 4; k++)
        {
            int r2 = r + dr[k], c2 = c + dc[k];
            if(r2 < 0 || c2 < 0 || r2 >= rows || c2 >= cols) continue;
            size_t j = (size_t)r2 * cols + c2;
            if(label[j] == label[(size_t)i] && tow[j] == 0) { tow[j] = tow[(size_t)i] + 1; qlow.push_back((int)j); }
        }
    }
    for(size_t h = 0; h < qhigh.size(); h++)
    {
        int i = qhigh[h], r = i / cols, c = i % cols;
        int l = label[(size_t)i];
        maxaway[(size_t)l] = std::max(maxaway[(size_t)l],awy[(size_t)i]);
        for(int k = 0; k < 4; k++)
        {
            int r2 = r + dr[k], c2 = c + dc[k];
            if(r2 < 0 || c2 < 0 || r2 >= rows || c2 >= cols) continue;
            size_t j = (size_t)r2 * cols + c2;
            if(label[j] == l && awy[j] == 0) { awy[j] = awy[(size_t)i] + 1; qhigh.push_back((int)j); }
        }
    }
    //3. the raised flats, then the guaranteed drainage
    GeoMapf * Z = DEM->GetCopy();
    for(int r = 0; r < rows; r++)
    {
        for(int c = 0; c < cols; c++)
        {
            size_t i = (size_t)r * cols + c;
            if(pcr::isMV(DEM->data[r][c])) continue;
            float f = F[i] < 1e30f? F[i] : DEM->data[r][c];
            if(flat[i] && tow[i] > 0)
            {
                int l = label[i];
                //(4 : 3, Barnes et al. use 2 : 1 for single flow directions; with the divergent routing a stronger pull to
                //the middle; still at least 1 unit lower along the drainage: 4 - 3)
                double v = 4.0 * tow[i] + (awy[i] > 0? 3.0 * (double)(maxaway[(size_t)l] - awy[i]) : 0.0);
                //(the increment per unit: at least the one of the reconstruction, at the level of the flat)
                double eps = 1.05 * std::max(0.0001,FF_MULT_DELT * (std::fabs((double)f) + 1.0));
                Z->data[r][c] = (float)((double)f + eps * v);
            }else
            {
                Z->data[r][c] = f;
            }
        }
    }
    GeoMapf * res = SpreadMonotonicReconstruct(Z,delta,iter_max);
    delete Z;
    return res;
}


inline GeoMapf * SpreadMonotonicReconstructIncr(GeoMapf * DEM, float delta, int iter_max = 0)
{
    GeoMapf *map = DEM->GetCopy0();

    // initialize the map with friction values
    for(int r = 0; r < map->data.nr_rows(); r++)
    {
        for(int c = 0; c < map->data.nr_cols(); c++)
        {
            if(pcr::isMV(DEM->data[r][c]))
            {
                pcr::setMV(map->data[r][c]);
            } else {
                map->data[r][c] = 1e31;
            }
        }
    }

    bool change = true;
    int iter = 0;

    while(change && ((iter_max <= 0) || (iter_max > 0 && iter < iter_max)))
    {
        iter++;
        change = false;

        if(iter % 2 == 0)
        {
            // --- First Pass: Right-Lower Direction (r++, c++) ---
            for(int r = 0; r < map->data.nr_rows(); r++)
            {
                for(int c = 0; c < map->data.nr_cols(); c++)
                {
                    if(!pcr::isMV(DEM->data[r][c]))
                    {
                        // Check North neighbor (r-1)
                        if(r - 1 > -1)
                        {
                            if(pcr::isMV(DEM->data[r-1][c])) { map->data[r][c] = DEM->data[r][c]; }
                            else {
                                float z_h = DEM->data[r-1][c];
                                float z_x1 = OUTORMV(DEM, r-1, c-1) ? z_h : DEM->data[r-1][c-1];
                                float z_x2 = OUTORMV(DEM, r-1, c+1) ? z_h : DEM->data[r-1][c+1];
                                float z_y1 = OUTORMV(DEM, r-2, c) ? z_h : DEM->data[r-2][c];
                                float z_y2 = OUTORMV(DEM, r, c) ? z_h : DEM->data[r][c];
                                float sx1 = std::max(0.0f, z_x1 - z_h); float sx2 = std::max(0.0f, z_x2 - z_h);
                                float sy1 = std::max(0.0f, z_y1 - z_h); float sy2 = std::max(0.0f, z_y2 - z_h);
                                double sh = sy1 / std::max(0.00001f, sx1 + sx2 + sy1 + sy2);

                                float demh = std::max(map->data[r-1][c] + (float)std::max(0.0001+ 0.0001f * (float)sh, FF_MULT_DELT* (double)map->data[r][c]) + 0.0001f * (float)sh, DEM->data[r][c]);
                                float mapn = std::min(demh, map->data[r][c]);
                                if(mapn < map->data[r][c]) { change = true; map->data[r][c] = mapn; }
                            }
                        } else { map->data[r][c] = DEM->data[r][c]; }

                        // Check West neighbor (c-1)
                        if(c - 1 > -1)
                        {
                            if(pcr::isMV(DEM->data[r][c-1])) { map->data[r][c] = DEM->data[r][c]; }
                            else {
                                float z_h = DEM->data[r][c-1];
                                float z_x1 = OUTORMV(DEM, r, c-2) ? z_h : DEM->data[r][c-2];
                                float z_x2 = OUTORMV(DEM, r, c) ? z_h : DEM->data[r][c];
                                float z_y1 = OUTORMV(DEM, r-1, c-1) ? z_h : DEM->data[r-1][c-1];
                                float z_y2 = OUTORMV(DEM, r+1, c-1) ? z_h : DEM->data[r+1][c-1];
                                float sx1 = std::max(0.0f, z_x1 - z_h); float sx2 = std::max(0.0f, z_x2 - z_h);
                                float sy1 = std::max(0.0f, z_y1 - z_h); float sy2 = std::max(0.0f, z_y2 - z_h);
                                double sh = sx1 / std::max(0.00001f, sx1 + sx2 + sy1 + sy2);

                                float demh = std::max(map->data[r][c-1] + (float)std::max(0.0001+ 0.0001f * (float)sh, FF_MULT_DELT * (double)map->data[r][c]) + 0.0001f * (float)sh, DEM->data[r][c]);
                                float mapn = std::min(demh, map->data[r][c]);
                                if(mapn < map->data[r][c]) { change = true; map->data[r][c] = mapn; }
                            }
                        } else { map->data[r][c] = DEM->data[r][c]; }
                    }
                }
            }

            // --- Second Pass: Left-Upper Direction (r--, c--) ---
            for(int r = map->data.nr_rows() - 1; r > -1; r--)
            {
                for(int c = map->data.nr_cols() - 1; c > -1; c--)
                {
                    if(!pcr::isMV(DEM->data[r][c]))
                    {
                        // Check South neighbor (r+1)
                        if(r + 1 < map->data.nr_rows())
                        {
                            if(pcr::isMV(DEM->data[r+1][c])) { map->data[r][c] = DEM->data[r][c]; }
                            else {
                                float z_h = DEM->data[r+1][c];
                                float z_x1 = OUTORMV(DEM, r+1, c-1) ? z_h : DEM->data[r+1][c-1];
                                float z_x2 = OUTORMV(DEM, r+1, c+1) ? z_h : DEM->data[r+1][c+1];
                                float z_y1 = OUTORMV(DEM, r, c) ? z_h : DEM->data[r][c];
                                float z_y2 = OUTORMV(DEM, r+2, c) ? z_h : DEM->data[r+2][c];
                                float sx1 = std::max(0.0f, z_x1 - z_h); float sx2 = std::max(0.0f, z_x2 - z_h);
                                float sy1 = std::max(0.0f, z_y1 - z_h); float sy2 = std::max(0.0f, z_y2 - z_h);
                                double sh = sy2 / std::max(0.00001f, sx1 + sx2 + sy1 + sy2);

                                float demh = std::max(map->data[r+1][c] + (float)std::max(0.0001+ 0.0001f * (float)sh, FF_MULT_DELT * (double)map->data[r][c]) + + 0.0001f * (float)sh, DEM->data[r][c]);
                                float mapn = std::min(demh, map->data[r][c]);
                                if(mapn < map->data[r][c]) { change = true; map->data[r][c] = mapn; }
                            }
                        } else { map->data[r][c] = DEM->data[r][c]; }

                        // Check East neighbor (c+1)
                        if(c + 1 < map->data.nr_cols())
                        {
                            if(pcr::isMV(DEM->data[r][c+1])) { map->data[r][c] = DEM->data[r][c]; }
                            else {
                                float z_h = DEM->data[r][c+1];
                                float z_x1 = OUTORMV(DEM, r, c) ? z_h : DEM->data[r][c];
                                float z_x2 = OUTORMV(DEM, r, c+2) ? z_h : DEM->data[r][c+2];
                                float z_y1 = OUTORMV(DEM, r-1, c+1) ? z_h : DEM->data[r-1][c+1];
                                float z_y2 = OUTORMV(DEM, r+1, c+1) ? z_h : DEM->data[r+1][c+1];
                                float sx1 = std::max(0.0f, z_x1 - z_h); float sx2 = std::max(0.0f, z_x2 - z_h);
                                float sy1 = std::max(0.0f, z_y1 - z_h); float sy2 = std::max(0.0f, z_y2 - z_h);
                                double sh = sx2 / std::max(0.00001f, sx1 + sx2 + sy1 + sy2);

                                float demh = std::max(map->data[r][c+1] + (float)std::max(0.0001+ 0.0001f * (float)sh, FF_MULT_DELT * (double)map->data[r][c]) + 0.0001f * (float)sh, DEM->data[r][c]);
                                float mapn = std::min(demh, map->data[r][c]);
                                if(mapn < map->data[r][c]) { change = true; map->data[r][c] = mapn; }
                            }
                        } else { map->data[r][c] = DEM->data[r][c]; }
                    }
                }
            }
        } else {
            // --- First Pass: Right-Upper Direction (r++, c--) ---
            for(int r = 0; r < map->data.nr_rows(); r++)
            {
                for(int c = map->data.nr_cols() - 1; c > -1; c--)
                {
                    if(!pcr::isMV(DEM->data[r][c]))
                    {
                        // Check North neighbor (r-1)
                        if(r - 1 > -1)
                        {
                            if(pcr::isMV(DEM->data[r-1][c])) { map->data[r][c] = DEM->data[r][c]; }
                            else {
                                float z_h = DEM->data[r-1][c];
                                float z_x1 = OUTORMV(DEM, r-1, c-1) ? z_h : DEM->data[r-1][c-1];
                                float z_x2 = OUTORMV(DEM, r-1, c+1) ? z_h : DEM->data[r-1][c+1];
                                float z_y1 = OUTORMV(DEM, r-2, c) ? z_h : DEM->data[r-2][c];
                                float z_y2 = OUTORMV(DEM, r, c) ? z_h : DEM->data[r][c];
                                float sx1 = std::max(0.0f, z_x1 - z_h); float sx2 = std::max(0.0f, z_x2 - z_h);
                                float sy1 = std::max(0.0f, z_y1 - z_h); float sy2 = std::max(0.0f, z_y2 - z_h);
                                double sh = sy1 / std::max(0.00001f, sx1 + sx2 + sy1 + sy2);

                                float demh = std::max(map->data[r-1][c] + (float)std::max(0.0001+ 0.0001f * (float)sh, FF_MULT_DELT * (double)map->data[r][c]) + 0.0001f * (float)sh, DEM->data[r][c]);
                                float mapn = std::min(demh, map->data[r][c]);
                                if(mapn < map->data[r][c]) { change = true; map->data[r][c] = mapn; }
                            }
                        } else { map->data[r][c] = DEM->data[r][c]; }

                        // Check East neighbor (c+1)
                        if(c + 1 < map->data.nr_cols())
                        {
                            if(pcr::isMV(DEM->data[r][c+1])) { map->data[r][c] = DEM->data[r][c]; }
                            else {
                                float z_h = DEM->data[r][c+1];
                                float z_x1 = OUTORMV(DEM, r, c) ? z_h : DEM->data[r][c];
                                float z_x2 = OUTORMV(DEM, r, c+2) ? z_h : DEM->data[r][c+2];
                                float z_y1 = OUTORMV(DEM, r-1, c+1) ? z_h : DEM->data[r-1][c+1];
                                float z_y2 = OUTORMV(DEM, r+1, c+1) ? z_h : DEM->data[r+1][c+1];
                                float sx1 = std::max(0.0f, z_x1 - z_h); float sx2 = std::max(0.0f, z_x2 - z_h);
                                float sy1 = std::max(0.0f, z_y1 - z_h); float sy2 = std::max(0.0f, z_y2 - z_h);
                                double sh = sx2 / std::max(0.00001f, sx1 + sx2 + sy1 + sy2);

                                float demh = std::max(map->data[r][c+1] + (float)std::max(0.0001+ 0.0001f * (float)sh, FF_MULT_DELT * (double)map->data[r][c]) + 0.0001f * (float)sh, DEM->data[r][c]);
                                float mapn = std::min(demh, map->data[r][c]);
                                if(mapn < map->data[r][c]) { change = true; map->data[r][c] = mapn; }
                            }
                        } else { map->data[r][c] = DEM->data[r][c]; }
                    }
                }
            }

            // --- Second Pass: Left-Lower Direction (r--, c++) ---
            for(int r = map->data.nr_rows() - 1; r > -1; r--)
            {
                for(int c = 0; c < map->data.nr_cols(); c++)
                {
                    if(!pcr::isMV(DEM->data[r][c]))
                    {
                        // Check South neighbor (r+1)
                        if(r + 1 < map->data.nr_rows())
                        {
                            if(pcr::isMV(DEM->data[r+1][c])) { map->data[r][c] = DEM->data[r][c]; }
                            else {
                                float z_h = DEM->data[r+1][c];
                                float z_x1 = OUTORMV(DEM, r+1, c-1) ? z_h : DEM->data[r+1][c-1];
                                float z_x2 = OUTORMV(DEM, r+1, c+1) ? z_h : DEM->data[r+1][c+1];
                                float z_y1 = OUTORMV(DEM, r, c) ? z_h : DEM->data[r][c];
                                float z_y2 = OUTORMV(DEM, r+2, c) ? z_h : DEM->data[r+2][c];
                                float sx1 = std::max(0.0f, z_x1 - z_h); float sx2 = std::max(0.0f, z_x2 - z_h);
                                float sy1 = std::max(0.0f, z_y1 - z_h); float sy2 = std::max(0.0f, z_y2 - z_h);
                                double sh = sy2 / std::max(0.00001f, sx1 + sx2 + sy1 + sy2);

                                float demh = std::max(map->data[r+1][c] + (float)std::max(0.0001+ 0.0001f * (float)sh, FF_MULT_DELT * (double)map->data[r][c])+ 0.0001f * (float)sh, DEM->data[r][c]);
                                float mapn = std::min(demh, map->data[r][c]);
                                if(mapn < map->data[r][c]) { change = true; map->data[r][c] = mapn; }
                            }
                        } else { map->data[r][c] = DEM->data[r][c]; }

                        // Check West neighbor (c-1)
                        if(c - 1 > -1)
                        {
                            if(pcr::isMV(DEM->data[r][c-1])) { map->data[r][c] = DEM->data[r][c]; }
                            else {
                                float z_h = DEM->data[r][c-1];
                                float z_x1 = OUTORMV(DEM, r, c-2) ? z_h : DEM->data[r][c-2];
                                float z_x2 = OUTORMV(DEM, r, c) ? z_h : DEM->data[r][c];
                                float z_y1 = OUTORMV(DEM, r-1, c-1) ? z_h : DEM->data[r-1][c-1];
                                float z_y2 = OUTORMV(DEM, r+1, c-1) ? z_h : DEM->data[r+1][c-1];
                                float sx1 = std::max(0.0f, z_x1 - z_h); float sx2 = std::max(0.0f, z_x2 - z_h);
                                float sy1 = std::max(0.0f, z_y1 - z_h); float sy2 = std::max(0.0f, z_y2 - z_h);
                                double sh = sx1 / std::max(0.00001f, sx1 + sx2 + sy1 + sy2);

                                float demh = std::max(map->data[r][c-1] + (float)std::max(0.0001+ 0.0001f * (float)sh, FF_MULT_DELT * (double)map->data[r][c]) + 0.0001f * (float)sh, DEM->data[r][c]);
                                float mapn = std::min(demh, map->data[r][c]);
                                if(mapn < map->data[r][c]) { change = true; map->data[r][c] = mapn; }
                            }
                        } else { map->data[r][c] = DEM->data[r][c]; }
                    }
                }
            }
        }
    }
    return map;
}



inline GeoMapf * SpreadDepressionFind(GeoMapf * DEM, int iter_max = 0)
{

    //MaskedRaster<float> raster_data(DEM->data.nr_rows(), DEM->data.nr_cols(), DEM->data.north(), DEM->data.west(), DEM->data.cell_size(),DEM->data.cell_sizeY());
     GeoMapf *map = new GeoMapf(nullptr,DEM->data.nr_cols(),DEM->data.nr_rows(),  DEM->data.north(), DEM->data.west(), DEM->data.cell_size(),DEM->data.cell_sizeY());//std::move(raster_data),DEM->projection(),"");


    //initialize the map with friction values
    for(int r = 0; r < map->data.nr_rows();r++)
    {
        for(int c = 0; c < map->data.nr_cols();c++)
        {
            if(pcr::isMV(DEM->data[r][c]))
            {
                pcr::setMV(map->data[r][c]);
            }else {
                map->data[r][c] = 1e31;
            }
        }
    }


    float dx = map->cellSize();

    //we keep iterating through this algorithm untill there is no change left to make
    bool change = true;
    bool first = true;

    int iter = 0;

    while(change && ((iter_max <= 0) || (iter_max > 0 && iter < iter_max)))
    {
        iter ++;
        change = false;

        if(iter%2 == 0)
        {
            //first we move in right-lower direction
            for(int r = 0; r < map->data.nr_rows();r++)
            {
                for(int c = 0; c < map->data.nr_cols();c++)
                {
                    float v_points = DEM->data[r][c];

                    if(!pcr::isMV(v_points))
                    {
                        if((r-1 > -1))
                        {
                            float vn_points = DEM->data[r-1][c];
                            if(pcr::isMV(vn_points))
                            {
                                map->data[r][c] = DEM->data[r][c];
                            }else
                            {
                                float demh;

                                    demh = std::max(map->data[r-1][c],DEM->data[r][c]);

                                float mapn = std::min(demh,map->data[r][c]);
                                if(mapn < map->data[r][c])
                                {
                                    change = true;
                                    map->data[r][c] = mapn;
                                }
                            }
                        }else
                        {
                            map->data[r][c] = DEM->data[r][c];
                        }

                        if((c-1 > -1))
                        {
                            float vn_points = DEM->data[r][c-1];
                            if(pcr::isMV(vn_points))
                            {
                                map->data[r][c] = DEM->data[r][c];
                            }else
                            {
                                float demh;

                                    demh = std::max(map->data[r][c-1],DEM->data[r][c]);

                                float mapn = std::min(demh,map->data[r][c]);
                                if(mapn < map->data[r][c])
                                {
                                    change = true;
                                    map->data[r][c] = mapn;
                                }
                            }
                        }else
                        {
                            map->data[r][c] = DEM->data[r][c];
                        }
                    }
                }
            }

            //then we move in left-upper direction
            for(int r = map->data.nr_rows()-1; r > -1 ;r--)
            {
                for(int c = map->data.nr_cols()-1; c > -1 ;c--)
                {
                    float v_points = DEM->data[r][c];

                    if(!pcr::isMV(v_points))
                    {
                        if((r+1 < map->data.nr_rows()))
                        {
                            float vn_points = DEM->data[r+1][c];
                            if(pcr::isMV(vn_points))
                            {
                                map->data[r][c] = DEM->data[r][c];
                            }else
                            {
                                float demh;

                                    demh = std::max(map->data[r+1][c],DEM->data[r][c]);

                                float mapn = std::min(demh,map->data[r][c]);
                                if(mapn < map->data[r][c])
                                {
                                    change = true;
                                    map->data[r][c] = mapn;
                                }
                            }
                        }else
                        {
                            map->data[r][c] = DEM->data[r][c];
                        }

                        if((c+1 < map->data.nr_cols()))
                        {
                            float vn_points = DEM->data[r][c+1];
                            if(pcr::isMV(vn_points))
                            {
                                map->data[r][c] = DEM->data[r][c];
                            }else
                            {
                                float demh;

                                    demh = std::max(map->data[r][c+1],DEM->data[r][c]);

                                float mapn = std::min(demh,map->data[r][c]);
                                if(mapn < map->data[r][c])
                                {
                                    change = true;
                                    map->data[r][c] = mapn;
                                }
                            }
                        }else
                        {
                            map->data[r][c] = DEM->data[r][c];
                        }
                    }

                }

            }
        }else
            {
                //first we move in right-lower direction
                for(int r = 0; r < map->data.nr_rows();r++)
                {
                    for(int c = map->data.nr_cols()-1; c > -1 ;c--)
                    {
                        float v_points = DEM->data[r][c];

                        if(!pcr::isMV(v_points))
                        {
                            if((r-1 > -1))
                            {
                                float vn_points = DEM->data[r-1][c];
                                if(pcr::isMV(vn_points))
                                {
                                    map->data[r][c] = DEM->data[r][c];
                                }else
                                {
                                    float demh;

                                        demh = std::max(map->data[r-1][c],DEM->data[r][c]);

                                    float mapn = std::min(demh,map->data[r][c]);
                                    if(mapn < map->data[r][c])
                                    {
                                        change = true;
                                        map->data[r][c] = mapn;
                                    }
                                }
                            }else
                            {
                                map->data[r][c] = DEM->data[r][c];
                            }


                            if((c+1 < map->data.nr_cols()))
                            {
                                float vn_points = DEM->data[r][c+1];
                                if(pcr::isMV(vn_points))
                                {
                                    map->data[r][c] = DEM->data[r][c];
                                }else
                                {
                                    float demh;

                                        demh = std::max(map->data[r][c+1],DEM->data[r][c]);

                                    float mapn = std::min(demh,map->data[r][c]);
                                    if(mapn < map->data[r][c])
                                    {
                                        change = true;
                                        map->data[r][c] = mapn;
                                    }
                                }
                            }else
                            {
                                map->data[r][c] = DEM->data[r][c];
                            }
                        }
                    }
                }


                //then we move in left-upper direction
                for(int r = map->data.nr_rows()-1; r > -1 ;r--)
                {
                    for(int c = 0; c < map->data.nr_cols();c++)
                    {
                        float v_points = DEM->data[r][c];

                        if(!pcr::isMV(v_points))
                        {
                            if((r+1 < map->data.nr_rows()))
                            {
                                float vn_points = DEM->data[r+1][c];
                                if(pcr::isMV(vn_points))
                                {
                                    map->data[r][c] = DEM->data[r][c];
                                }else
                                {
                                    float demh;

                                        demh = std::max(map->data[r+1][c],DEM->data[r][c]);

                                    float mapn = std::min(demh,map->data[r][c]);
                                    if(mapn < map->data[r][c])
                                    {
                                        change = true;
                                        map->data[r][c] = mapn;
                                    }
                                }
                            }else
                            {
                                map->data[r][c] = DEM->data[r][c];
                            }

                            if((c-1 > -1))
                            {
                                float vn_points = DEM->data[r][c-1];
                                if(pcr::isMV(vn_points))
                                {
                                    map->data[r][c] = DEM->data[r][c];
                                }else
                                {
                                    float demh;


                                        demh = std::max(map->data[r][c-1],DEM->data[r][c]);

                                    float mapn = std::min(demh,map->data[r][c]);
                                    if(mapn < map->data[r][c])
                                    {
                                        change = true;
                                        map->data[r][c] = mapn;
                                    }
                                }
                            }else
                            {
                                map->data[r][c] = DEM->data[r][c];
                            }
                        }

                    }
            }


        }


        first = false;

    }

    return map;

}



}

#endif
