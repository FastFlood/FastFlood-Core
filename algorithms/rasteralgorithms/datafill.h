#ifndef DATAFILL_H
#define DATAFILL_H

#include "map/map.h"
#include "spread.h"
#include "spreadflow.h"
#include <thread>
#include <atomic>

inline std::vector<GeoMapf*> DirectionSpread(GeoMapf * DEM, GeoMapf * MASK, int dx, int dy ,int iters =20)
{
    GeoMapf * value = DEM->GetCopy();
    GeoMapf * distance = DEM->GetCopy0();

    {
        if(dx < 0)
        {
            for(int r = 0; r < DEM->nrRows(); r++)
            {
                for(int c = 1; c < DEM->nrCols()-1; c++)
                {
                    if(pcr::isMV(MASK->data[r][c]))
                    {
                        if(!pcr::isMV(value->data[r+dy][c+dx]))
                        {
                            float value_in = value->data[r+dy][c+dx];
                            float w_in = 1.0;
                            distance->data[r][c] = distance->data[r+dy][c+dx] + 1;
                            if(r+dy+dx > -1 && r+dy+dx < DEM->nrRows() && c+dx+dy > -1 && c+dx+dy < DEM->nrCols())
                            {
                                if(!pcr::isMV(value->data[r+dy+dx][c+dx+dy]))
                                {
                                    value_in += 1.0*value->data[r+dy+dx][c+dx+dy];
                                    w_in += 1.0;
                                }
                            }
                            if(r+dy-dx > -1 && r+dy-dx < DEM->nrRows() && c+dx-dy > -1 && c+dx-dy < DEM->nrCols())
                            {
                                if(!pcr::isMV(value->data[r+dy-dx][c+dx-dy]))
                                {
                                    value_in += 1.0*value->data[r+dy-dx][c+dx-dy];
                                    w_in += 1.0;
                                }
                            }
                            value->data[r][c] = value_in/w_in;
                        }
                    }
                }
            }
        }else if (dx > 0)
        {
            for(int r = 0; r < DEM->nrRows(); r++)
            {
                for(int c = DEM->nrCols()-2; c > 0; c--)
                {
                    if(pcr::isMV(MASK->data[r][c]))
                    {
                        if(!pcr::isMV(value->data[r+dy][c+dx]))
                        {
                            float value_in = value->data[r+dy][c+dx];
                            float w_in = 1.0;
                            distance->data[r][c] = distance->data[r+dy][c+dx] + 1;
                            if(r+dy+dx > -1 && r+dy+dx < DEM->nrRows() && c+dx+dy > -1 && c+dx+dy < DEM->nrCols())
                            {
                                if(!pcr::isMV(value->data[r+dy+dx][c+dx+dy]))
                                {
                                    value_in += 1.0*value->data[r+dy+dx][c+dx+dy];
                                    w_in += 1.0;
                                }
                            }
                            if(r+dy-dx > -1 && r+dy-dx < DEM->nrRows() && c+dx-dy > -1 && c+dx-dy < DEM->nrCols())
                            {
                                if(!pcr::isMV(value->data[r+dy-dx][c+dx-dy]))
                                {
                                    value_in += 1.0*value->data[r+dy-dx][c+dx-dy];
                                    w_in += 1.0;
                                }
                            }
                            value->data[r][c] = value_in/w_in;
                        }
                    }
                }
            }
        }else if(dy < 0)
        {
            for(int r = 1; r < DEM->nrRows(); r++)
            {
                for(int c = 0; c < DEM->nrCols(); c++)
                {
                    if(pcr::isMV(MASK->data[r][c]))
                    {
                        if(!pcr::isMV(value->data[r+dy][c+dx]))
                        {
                            float value_in = value->data[r+dy][c+dx];
                            float w_in = 1.0;
                            distance->data[r][c] = distance->data[r+dy][c+dx] + 1;
                            if(r+dy+dx > -1 && r+dy+dx < DEM->nrRows() && c+dx+dy > -1 && c+dx+dy < DEM->nrCols())
                            {
                                if(!pcr::isMV(value->data[r+dy+dx][c+dx+dy]))
                                {
                                    value_in += 1.0*value->data[r+dy+dx][c+dx+dy];
                                    w_in += 1.0;
                                }
                            }
                            if(r+dy-dx > -1 && r+dy-dx < DEM->nrRows() && c+dx-dy > -1 && c+dx-dy < DEM->nrCols())
                            {
                                if(!pcr::isMV(value->data[r+dy-dx][c+dx-dy]))
                                {
                                    value_in += 1.0*value->data[r+dy-dx][c+dx-dy];
                                    w_in += 1.0;
                                }
                            }
                            value->data[r][c] = value_in/w_in;
                        }
                    }
                }
            }
        }else if(dy > 0)
        {
            for(int r = DEM->nrRows()-2; r >-1; r--)
            {
                for(int c = 0; c < DEM->nrCols(); c++)
                {
                    if(pcr::isMV(MASK->data[r][c]))
                    {
                        if(!pcr::isMV(value->data[r+dy][c+dx]))
                        {
                            float value_in = value->data[r+dy][c+dx];
                            float w_in = 1.0;
                            distance->data[r][c] = distance->data[r+dy][c+dx] + 1;
                            if(r+dy+dx > -1 && r+dy+dx < DEM->nrRows() && c+dx+dy > -1 && c+dx+dy < DEM->nrCols())
                            {
                                if(!pcr::isMV(value->data[r+dy+dx][c+dx+dy]))
                                {
                                    value_in += 1.0*value->data[r+dy+dx][c+dx+dy];
                                    w_in += 1.0;
                                }
                            }
                            if(r+dy-dx > -1 && r+dy-dx < DEM->nrRows() && c+dx-dy > -1 && c+dx-dy < DEM->nrCols())
                            {
                                if(!pcr::isMV(value->data[r+dy-dx][c+dx-dy]))
                                {
                                    value_in += 1.0*value->data[r+dy-dx][c+dx-dy];
                                    w_in += 1.0;
                                }
                            }
                            value->data[r][c] = value_in/w_in;
                        }
                    }
                }
            }
        }

    }


    return {value,distance};
}
inline std::vector<GeoMapf*> DirectionSpreadApproxSlopes(GeoMapf * DEM, GeoMapf * MASK, GeoMapf* SLOPES,int dx, int dy ,int iters =20)
{
    GeoMapf * value = DEM->GetCopy();
    GeoMapf * distance = DEM->GetCopy0();

    {
        if(dx < 0)
        {
            for(int r = 0; r < DEM->nrRows(); r++)
            {
                for(int c = 1; c < DEM->nrCols()-1; c++)
                {
                    if(!pcr::isMV(DEM->data[r][c]))
                    {
                        if(!pcr::isMV(value->data[r+dy][c+dx]))
                        {
                            float demdif = 0;
                            if(!pcr::isMV(SLOPES->data[r+dy][c+dx]))
                            {
                                demdif = SLOPES->data[r][c] - SLOPES->data[r+dy][c+dx];
                            }
                            float value_in = (MASK->data[r][c])*(value->data[r+dy][c+dx] + demdif )+ (1.0- MASK->data[r][c])* DEM->data[r][c];
                            float w_in = 1.0;
                            distance->data[r][c] = distance->data[r+dy][c+dx] + MASK->data[r][c];
                            /*if(r+dy+dx > -1 && r+dy+dx < DEM->nrRows() && c+dx+dy > -1 && c+dx+dy < DEM->nrCols())
                            {
                                if(!pcr::isMV(value->data[r+dy+dx][c+dx+dy]))
                                {
                                    value_in += 1.0*value->data[r+dy+dx][c+dx+dy];
                                    w_in += 1.0;
                                }
                            }
                            if(r+dy-dx > -1 && r+dy-dx < DEM->nrRows() && c+dx-dy > -1 && c+dx-dy < DEM->nrCols())
                            {
                                if(!pcr::isMV(value->data[r+dy-dx][c+dx-dy]))
                                {
                                    value_in += 1.0*value->data[r+dy-dx][c+dx-dy];
                                    w_in += 1.0;
                                }
                            }*/
                            value->data[r][c] = value_in/w_in;
                        }else
                        {
                            value->data[r][c] = DEM->data[r][c];
                            distance->data[r][c] = 0;
                        }
                    }
                }
            }
        }else if (dx > 0)
        {
            for(int r = 0; r < DEM->nrRows(); r++)
            {
                for(int c = DEM->nrCols()-2; c > 0; c--)
                {
                    if(!pcr::isMV(DEM->data[r][c]))
                    {
                        if(!pcr::isMV(value->data[r+dy][c+dx]))
                        {
                            float demdif = 0;
                            if(!pcr::isMV(SLOPES->data[r+dy][c+dx]))
                            {
                                demdif = SLOPES->data[r][c] - SLOPES->data[r+dy][c+dx];
                            }
                            float value_in = (MASK->data[r][c])*(value->data[r+dy][c+dx] + demdif )+ (1.0- MASK->data[r][c])* DEM->data[r][c];
                            float w_in = 1.0;
                            distance->data[r][c] = distance->data[r+dy][c+dx] + MASK->data[r][c];
                            /*if(r+dy+dx > -1 && r+dy+dx < DEM->nrRows() && c+dx+dy > -1 && c+dx+dy < DEM->nrCols())
                            {
                                if(!pcr::isMV(value->data[r+dy+dx][c+dx+dy]))
                                {
                                    value_in += 1.0*value->data[r+dy+dx][c+dx+dy];
                                    w_in += 1.0;
                                }
                            }
                            if(r+dy-dx > -1 && r+dy-dx < DEM->nrRows() && c+dx-dy > -1 && c+dx-dy < DEM->nrCols())
                            {
                                if(!pcr::isMV(value->data[r+dy-dx][c+dx-dy]))
                                {
                                    value_in += 1.0*value->data[r+dy-dx][c+dx-dy];
                                    w_in += 1.0;
                                }
                            }*/
                            value->data[r][c] = value_in/w_in;
                        }else
                        {
                            value->data[r][c] = DEM->data[r][c];
                            distance->data[r][c] = 0;
                        }
                    }
                }
            }
        }else if(dy < 0)
        {
            for(int r = 1; r < DEM->nrRows(); r++)
            {
                for(int c = 0; c < DEM->nrCols(); c++)
                {
                    if(!pcr::isMV(DEM->data[r][c]))
                    {
                        if(!pcr::isMV(value->data[r+dy][c+dx]))
                        {
                            float demdif = 0;
                            if(!pcr::isMV(SLOPES->data[r+dy][c+dx]))
                            {
                                demdif = SLOPES->data[r][c] - SLOPES->data[r+dy][c+dx];
                            }
                            float value_in = (MASK->data[r][c])*(value->data[r+dy][c+dx] + demdif )+ (1.0- MASK->data[r][c])* DEM->data[r][c];
                            float w_in = 1.0;
                            distance->data[r][c] = distance->data[r+dy][c+dx] + MASK->data[r][c];
                            /*if(r+dy+dx > -1 && r+dy+dx < DEM->nrRows() && c+dx+dy > -1 && c+dx+dy < DEM->nrCols())
                            {
                                if(!pcr::isMV(value->data[r+dy+dx][c+dx+dy]))
                                {
                                    value_in += 1.0*value->data[r+dy+dx][c+dx+dy];
                                    w_in += 1.0;
                                }
                            }
                            if(r+dy-dx > -1 && r+dy-dx < DEM->nrRows() && c+dx-dy > -1 && c+dx-dy < DEM->nrCols())
                            {
                                if(!pcr::isMV(value->data[r+dy-dx][c+dx-dy]))
                                {
                                    value_in += 1.0*value->data[r+dy-dx][c+dx-dy];
                                    w_in += 1.0;
                                }
                            }*/
                            value->data[r][c] = value_in/w_in;
                        }else
                        {
                            value->data[r][c] = DEM->data[r][c];
                            distance->data[r][c] = 0;
                        }
                    }
                }
            }
        }else if(dy > 0)
        {
            for(int r = DEM->nrRows()-2; r >-1; r--)
            {
                for(int c = 0; c < DEM->nrCols(); c++)
                {
                    if(!pcr::isMV(DEM->data[r][c]))
                    {
                        if(!pcr::isMV(value->data[r+dy][c+dx]))
                        {
                            float demdif = 0;
                            if(!pcr::isMV(SLOPES->data[r+dy][c+dx]))
                            {
                                demdif = SLOPES->data[r][c] - SLOPES->data[r+dy][c+dx];
                            }
                            float value_in = (MASK->data[r][c])*(value->data[r+dy][c+dx] + demdif )+ (1.0- MASK->data[r][c])* DEM->data[r][c];
                            float w_in = 1.0;
                            distance->data[r][c] = distance->data[r+dy][c+dx] + MASK->data[r][c];
                            /*if(r+dy+dx > -1 && r+dy+dx < DEM->nrRows() && c+dx+dy > -1 && c+dx+dy < DEM->nrCols())
                            {
                                if(!pcr::isMV(value->data[r+dy+dx][c+dx+dy]))
                                {
                                    value_in += 1.0*value->data[r+dy+dx][c+dx+dy];
                                    w_in += 1.0;
                                }
                            }
                            if(r+dy-dx > -1 && r+dy-dx < DEM->nrRows() && c+dx-dy > -1 && c+dx-dy < DEM->nrCols())
                            {
                                if(!pcr::isMV(value->data[r+dy-dx][c+dx-dy]))
                                {
                                    value_in += 1.0*value->data[r+dy-dx][c+dx-dy];
                                    w_in += 1.0;
                                }
                            }*/
                            value->data[r][c] = value_in/w_in;
                        }else
                        {
                            value->data[r][c] = DEM->data[r][c];
                            distance->data[r][c] = 0;
                        }
                    }
                }
            }
        }

    }


    return {value,distance};
}
inline float Get3x3ValueAvg(GeoMapf* DEM, int r, int c)
{
    float val_tot = 0.0;
    float w_tot = 0.0;

    if(!OUTORMV(DEM,r,c))
    {
        val_tot += DEM->data[r][c];
        w_tot += 1.0;
    }
    if(!OUTORMV(DEM,r,c+1))
    {
        val_tot += DEM->data[r][c+1];
        w_tot += 1.0;
    }
    if(!OUTORMV(DEM,r,c-1))
    {
        val_tot += DEM->data[r][c-1];
        w_tot += 1.0;
    }
    if(!OUTORMV(DEM,r-1,c))
    {
        val_tot += DEM->data[r-1][c];
        w_tot += 1.0;
    }
    if(!OUTORMV(DEM,r+1,c))
    {
        val_tot += DEM->data[r+1][c];
        w_tot += 1.0;
    }
    if(!OUTORMV(DEM,r-1,c-1))
    {
        val_tot += DEM->data[r-1][c-1];
        w_tot += 1.0;
    }
    if(!OUTORMV(DEM,r+1,c+1))
    {
        val_tot += DEM->data[r+1][c+1];
        w_tot += 1.0;
    }
    if(!OUTORMV(DEM,r-1,c+1))
    {
        val_tot += DEM->data[r-1][c+1];
        w_tot += 1.0;
    }
    if(!OUTORMV(DEM,r+1,c-1))
    {
        val_tot += DEM->data[r+1][c-1];
        w_tot += 1.0;
    }
    float zn = (val_tot)/std::max(1.0f,w_tot);
    if(w_tot < 1e-12f)
    {
        pcr::setMV(zn);
    }
    return zn;
}
inline void MapDataFill(GeoMapf* DEM, int max_size = 10, int iters = 10, bool onesided = false, bool limit_dist =false)
{
    GeoMapf * DEMORG = DEM;
    GeoMapf * MASK = DEM->GetCopy1Masked();
    DEM = DEM->GetCopy();

    //the 4 sweeps are independent: each on its own core
    std::vector<GeoMapf*> spread_x1, spread_y1, spread_x2, spread_y2;
    {
        std::thread t1([&](){ spread_x1 = DirectionSpread(DEM,MASK,-1,0,4); });
        std::thread t2([&](){ spread_y1 = DirectionSpread(DEM,MASK,0,-1,4); });
        std::thread t3([&](){ spread_x2 = DirectionSpread(DEM,MASK,1,0,4); });
        spread_y2 = DirectionSpread(DEM,MASK,0,1,4);
        t1.join(); t2.join(); t3.join();
    }


    //focus on values at edges of valid data
    for(int r = 0; r < DEM->nrRows(); r++)
    {
        for(int c= 0; c < DEM->nrCols(); c++)
        {
            if(pcr::isMV(MASK->data[r][c]))
            {
                /*float w_x1 = 1.0/std::max(1.0f,spread_x1[1]->data[r][c] * spread_x1[1]->data[r][c]);
                float w_y1 = 1.0/std::max(1.0f,spread_y1[1]->data[r][c]*spread_y1[1]->data[r][c]);
                float w_x2 = 1.0/std::max(1.0f,spread_x2[1]->data[r][c]*spread_x2[1]->data[r][c]);
                float w_y2 = 1.0/std::max(1.0f,spread_y2[1]->data[r][c]*spread_y2[1]->data[r][c]);
                float val_x1 = pcr::isMV(spread_x1[0]->data[r][c])?0.0:spread_x1[0]->data[r][c];
                float val_x2 = pcr::isMV(spread_x2[0]->data[r][c])?0.0:spread_x2[0]->data[r][c];
                float val_y1 = pcr::isMV(spread_y1[0]->data[r][c])?0.0:spread_y1[0]->data[r][c];
                float val_y2 = pcr::isMV(spread_y2[0]->data[r][c])?0.0:spread_y2[0]->data[r][c];

                if(!onesided || (onesided && !(pcr::isMV(spread_x1[0]->data[r][c]) || pcr::isMV(spread_x2[0]->data[r][c]) || pcr::isMV(spread_y1[0]->data[r][c]) || pcr::isMV(spread_y2[0]->data[r][c]))))
                {
                    float w_tot = w_x1 + w_x2 + w_y1 + w_y2;
                    if(w_tot > 1e-12)
                    {
                        DEM->data[r][c] = (w_x1 * val_x1 + w_x2 * val_x2 + w_y1 * val_y1 + w_y2 * val_y2)/w_tot;
                    }
                }else
                {
                    pcr::setMV(MASK->data[r][c]);
                    pcr::setMV(DEM->data[r][c]);
                }*/

                // Step 1: Read and sanitize values
                float val_x1 = pcr::isMV(spread_x1[0]->data[r][c]) ? NAN : spread_x1[0]->data[r][c];
                float val_x2 = pcr::isMV(spread_x2[0]->data[r][c]) ? NAN : spread_x2[0]->data[r][c];
                float val_y1 = pcr::isMV(spread_y1[0]->data[r][c]) ? NAN : spread_y1[0]->data[r][c];
                float val_y2 = pcr::isMV(spread_y2[0]->data[r][c]) ? NAN : spread_y2[0]->data[r][c];

                // Step 2: Get min and max ignoring NaNs
                float vals[] = {val_x1, val_x2, val_y1, val_y2};
                float min_val = FLT_MAX, max_val = -FLT_MAX;
                for (float v : vals) {
                    if (!std::isnan(v)) {
                        min_val = std::min(min_val, v);
                        max_val = std::max(max_val, v);
                    }
                }
                float val_range = std::max(1e-6f, max_val - min_val); // avoid division by zero

                // Step 3: Compute scaled distance weights
                auto weight = [&](float dist_sq, float val) -> float {
                    if (std::isnan(val)) return 0.0f;
                    float norm_val = (val - min_val) / val_range;          // 0..1
                    float scale = 0.05f + std::max(0.0f,std::min(1.0f, norm_val))* 0.95f;          // 0.1 (low val) to 1.0 (high val)
                    return 1.0 / std::max(1.0f, scale*scale*dist_sq);                 // value-influenced weight
                };

                float dist_x1 = spread_x1[1]->data[r][c];
                float dist_x2 = spread_x2[1]->data[r][c];
                float dist_y1 = spread_y1[1]->data[r][c];
                float dist_y2 = spread_y2[1]->data[r][c];

                float w_x1 = weight(dist_x1 * dist_x1, val_x1);
                float w_x2 = weight(dist_x2 * dist_x2, val_x2);
                float w_y1 = weight(dist_y1 * dist_y1, val_y1);
                float w_y2 = weight(dist_y2 * dist_y2, val_y2);

                // Step 4: Interpolate or set MV
                if (!onesided || (onesided && !(std::isnan(val_x1) || std::isnan(val_x2) || std::isnan(val_y1) || std::isnan(val_y2)))) {
                    float w_tot = w_x1 + w_x2 + w_y1 + w_y2;
                    if(!limit_dist || ((dist_x1 < max_size && dist_x1 >0 ) || (dist_y1 < max_size && dist_y1 >0 ) || (dist_x2 < max_size && dist_x2 >0 ) || (dist_y2 < max_size && dist_y2 >0 ))) {
                        if (w_tot > 1e-12f) {
                            float interp = 0.0;
                            if(std::isnormal(val_x1))
                            {
                                interp += w_x1 * val_x1;
                            }
                            if(std::isnormal(val_x2))
                            {
                                interp += w_x2 * val_x2;
                            }
                            if(std::isnormal(val_y1))
                            {
                                interp += w_y1 * val_y1;
                            }
                            if(std::isnormal(val_y2))
                            {
                                interp += w_y2 * val_y2;
                            }
                            DEM->data[r][c] = interp/w_tot;
                        }
                    }

                } else {
                    pcr::setMV(MASK->data[r][c]);
                    pcr::setMV(DEM->data[r][c]);
                }

            }
        }
    }

    //writeRaster(*(DEM),"test3.tif");

    //writeRaster(*(spread_x1[1]),"test_x1.tif");
    //writeRaster(*(spread_x2[1]),"test_x2.tif");
    //writeRaster(*(spread_y1[1]),"test_y1.tif");
    //writeRaster(*(spread_y2[1]),"test_y2.tif");

    //smoothing of the filled cells: every iteration reads one copy and writes the other (before, the copy that was
    //written in place was swapped for the copy that was not, so every other iteration started from old values), all
    //rows at once
    GeoMapf * DEM2 = DEM->GetCopy();
    for(int i = 0; i < iters; i++)
    {
        const int rows = DEM->nrRows();
        std::atomic<int> next_row{0};
        std::vector<std::thread> pool;
        unsigned nthreads = std::max(1u,std::min(std::thread::hardware_concurrency(),(unsigned)(std::max(1,rows))));
        for(unsigned t = 0; t < nthreads; t++)
        {
            pool.emplace_back([&]()
            {
                int r;
                while((r = next_row.fetch_add(1)) < rows)
                {
                    for(int c = 0; c < DEM->nrCols(); c++)
                    {
                        if(pcr::isMV(MASK->data[r][c]) && (!limit_dist || !pcr::isMV(DEM->data[r][c])))
                        {
                            //get surrounding values
                            DEM2->data[r][c] = Get3x3ValueAvg(DEM,r,c);
                        }else
                        {
                            DEM2->data[r][c] = DEM->data[r][c];
                        }
                    }
                }
            });
        }
        for(auto & t : pool) t.join();

        GeoMapf* DEMt = DEM;
        DEM = DEM2;
        DEM2 = DEMt;
    }



    for(int r = 0; r < DEM->nrRows(); r++)
    {
        for(int c = 0; c < DEM->nrCols(); c++)
        {
            if(pcr::isMV(MASK->data[r][c]))
            {
                //get surrounding values
                DEMORG->data[r][c] = DEM->data[r][c];

            }

        }
    }

    for(int r = 0; r < DEM->nrRows(); r++)
    {
        for(int c= 0; c < DEM->nrCols(); c++)
        {
            if(pcr::isMV(MASK->data[r][c]))
            {
                if(!onesided || (onesided && !(pcr::isMV(spread_x1[0]->data[r][c]) || pcr::isMV(spread_x2[0]->data[r][c]) || pcr::isMV(spread_y1[0]->data[r][c]) || pcr::isMV(spread_y2[0]->data[r][c]))))
                {


                }else if(((spread_x1[1]->data[r][c] + spread_x2[1]->data[r][c]) < max_size*2) && !pcr::isMV(spread_x1[0]->data[r][c]) && !pcr::isMV(spread_x2[0]->data[r][c]))
                {

                }else if(((spread_y1[1]->data[r][c] + spread_y2[1]->data[r][c]) < max_size*2) && !pcr::isMV(spread_y1[0]->data[r][c]) && !pcr::isMV(spread_y2[0]->data[r][c]))
                {

                }else
                {
                    pcr::setMV(DEMORG->data[r][c]);
                }

            }
        }
    }

    //writeRaster(*(DEMORG),"test4.tif");

    //free low res version
    delete spread_x1[0];
    delete spread_x2[0];
    delete spread_y1[0];
    delete spread_y2[0];
    delete spread_x1[1];
    delete spread_x2[1];
    delete spread_y1[1];
    delete spread_y2[1];
    delete MASK;
    delete DEM;
    delete DEM2;

}

inline GeoMapf * DEMFilterHydroCut(GeoMapf* DEM, int iters = 15)
{
    float delta = 0.001;

    GeoMapf* map = DEM;
    //for monotonic reconstruction delta doesnt matter anymore
    GeoMapf * DEM2 = SpreadMonotonicReconstruct(DEM,/*0.00001*/delta,iters);
    GeoMapf * GradX1 = DEM->GetCopy();
    GeoMapf * GradX2 = DEM->GetCopy();
    GeoMapf * GradY1 = DEM->GetCopy();
    GeoMapf * GradY2 = DEM->GetCopy();



    //get new normalized flux network
    //#pragma omp parallel for collapse(2)
    GetTPool().parallel_for(0,map->nrRows(),[&](size_t j){

        size_t r = j;
        for (int c = 0; c < DEM->Cols(); c++) {
            if (!pcr::isMV(DEM->data[r][c])) {

                float gx1 =std::min(0.0,-UF2D_Derivative_scaled_filldelta(DEM2,r,c,UF_DIRECTION_X,1.0,UF_DERIVATIVE_L));
                float gx2 =std::max(0.0,-UF2D_Derivative_scaled_filldelta(DEM2,r,c,UF_DIRECTION_X,1.0,UF_DERIVATIVE_R));
                float gy1 =std::min(0.0,-UF2D_Derivative_scaled_filldelta(DEM2,r,c,UF_DIRECTION_Y,1.0,UF_DERIVATIVE_L));
                float gy2 =std::max(0.0,-UF2D_Derivative_scaled_filldelta(DEM2,r,c,UF_DIRECTION_Y,1.0,UF_DERIVATIVE_R));

                float gtot = std::max(1e-12f,std::fabs(gx1) + std::fabs(gx2) + std::fabs(gy1) + std::fabs(gy2));

                GradX1->data[r][c] = gx1/gtot;
                GradX2->data[r][c] = gx2/gtot;
                GradY1->data[r][c] = gy1/gtot;
                GradY2->data[r][c] = gy2/gtot;

            } else
            {
                pcr::setMV(GradX1->data[r][c]);
                pcr::setMV(GradX2->data[r][c]);
                pcr::setMV(GradY1->data[r][c]);
                pcr::setMV(GradY2->data[r][c]);
            }
        }
    });

    GetTPool().waitext();

    //now do about 10 iterations or so to sweep enfore monotonic decreasing DEM over the landscape

    //we keep iterating through this algorithm untill there is no change left to make
    bool change = true;
    bool first = true;

    int iter = 0;

    for(int r = 0; r < map->data.nr_rows();r++)
    {
        for(int c = 0; c < map->data.nr_cols();c++)
        {
            DEM2->data[r][c] = DEM->data[r][c];
        }
    }

    while(change && ((iters <= 0) || (iters > 0 && iter < iters)))
    {
        iter ++;
        //change = false;

        if(iter%2 == 0)
        {

            //if northern or eastern cell are flowing in, that means our elevation must be equal or smaller
            for(int r = 1; r < map->data.nr_rows()-1;r++)
            {
                for(int c = 1; c < map->data.nr_cols()-1;c++)
                {

                    if(!pcr::isMV(DEM2->data[r][c]))
                    {
                        //check if we have only outflow to higher cells
                        bool only_flow_high = true;
                        float dem_min = 1e31;
                        if(!pcr::isMV(DEM2->data[r][c-1]))
                        {
                            if(GradX1->data[r][c] < -1e-12 && DEM2->data[r][c] >= DEM2->data[r][c-1])
                            {
                                only_flow_high=false;
                                continue;
                            }else if(GradX1->data[r][c] < -1e-12)
                            {
                                 dem_min = std::min(DEM2->data[r][c-1],dem_min);
                            }
                        }
                        if(!pcr::isMV(DEM2->data[r][c+1]))
                        {
                            if(GradX2->data[r][c] > 1e-12 && DEM2->data[r][c] >= DEM2->data[r][c+1])
                            {
                                only_flow_high=false;
                                continue;
                            }else if(GradX2->data[r][c] > 1e-12)
                            {
                                 dem_min = std::min(DEM2->data[r][c+1],dem_min);
                            }
                        }
                        if(!pcr::isMV(DEM2->data[r-1][c]))
                        {
                            if(GradY1->data[r][c] < -1e-12 && DEM2->data[r][c] >= DEM2->data[r-1][c])
                            {
                                only_flow_high=false;
                                continue;
                            }else if(GradY1->data[r][c] < -1e-12)
                            {
                                 dem_min = std::min(DEM2->data[r-1][c],dem_min);
                            }
                        }
                        if(!pcr::isMV(DEM2->data[r+1][c]))
                        {
                            if(GradY2->data[r][c] > 1e-12 && DEM2->data[r][c] >= DEM2->data[r+1][c])
                            {
                                only_flow_high=false;
                                continue;
                            }else if(GradY2->data[r][c] > 1e-12)
                            {
                                 dem_min = std::min(DEM2->data[r+1][c],dem_min);
                            }
                        }

                        if(!pcr::isMV(DEM2->data[r][c-1]) && GradX1->data[r][c] < -1e-12 && DEM2->data[r][c-1] == dem_min)
                        {
                            DEM2->data[r][c-1] = std::min(DEM2->data[r][c],DEM2->data[r][c-1]);
                        }
                        if(!pcr::isMV(DEM2->data[r][c+1]) && GradX2->data[r][c] > 1e-12 && DEM2->data[r][c+1] == dem_min)
                        {
                            DEM2->data[r][c+1] = std::min(DEM2->data[r][c],DEM2->data[r][c+1]);
                        }
                        if(!pcr::isMV(DEM2->data[r-1][c]) && GradY1->data[r][c] < -1e-12 && DEM2->data[r-1][c] == dem_min)
                        {
                            DEM2->data[r-1][c] = std::min(DEM2->data[r][c],DEM2->data[r-1][c]);
                        }
                        if(!pcr::isMV(DEM2->data[r+1][c]) && GradY2->data[r][c] > 1e-12 && DEM2->data[r+1][c] == dem_min)
                        {
                            DEM2->data[r+1][c] = std::min(DEM2->data[r][c],DEM2->data[r+1][c]);
                        }
                    }
                }
            }
            for(int r = map->data.nr_rows()-2; r > 0 ;r--)
            {
                for(int c = map->data.nr_cols()-2; c > 0 ;c--)
                {
                    if(!pcr::isMV(DEM2->data[r][c]))
                    {
                        //check if we have only outflow to higher cells
                        bool only_flow_high = true;
                        float dem_min = 1e31;
                        if(!pcr::isMV(DEM2->data[r][c-1]))
                        {
                            if(GradX1->data[r][c] < -1e-12 && DEM2->data[r][c] >= DEM2->data[r][c-1])
                            {
                                only_flow_high=false;
                                continue;
                            }else if(GradX1->data[r][c] < -1e-12)
                            {
                                 dem_min = std::min(DEM2->data[r][c-1],dem_min);
                            }
                        }
                        if(!pcr::isMV(DEM2->data[r][c+1]))
                        {
                            if(GradX2->data[r][c] > 1e-12 && DEM2->data[r][c] >= DEM2->data[r][c+1])
                            {
                                only_flow_high=false;
                                continue;
                            }else if(GradX2->data[r][c] > 1e-12)
                            {
                                 dem_min = std::min(DEM2->data[r][c+1],dem_min);
                            }
                        }
                        if(!pcr::isMV(DEM2->data[r-1][c]))
                        {
                            if(GradY1->data[r][c] < -1e-12 && DEM2->data[r][c] >= DEM2->data[r-1][c])
                            {
                                only_flow_high=false;
                                continue;
                            }else if(GradY1->data[r][c] < -1e-12)
                            {
                                 dem_min = std::min(DEM2->data[r-1][c],dem_min);
                            }
                        }
                        if(!pcr::isMV(DEM2->data[r+1][c]))
                        {
                            if(GradY2->data[r][c] > 1e-12 && DEM2->data[r][c] >= DEM2->data[r+1][c])
                            {
                                only_flow_high=false;
                                continue;
                            }else if(GradY2->data[r][c] > 1e-12)
                            {
                                 dem_min = std::min(DEM2->data[r+1][c],dem_min);
                            }
                        }

                        if(!pcr::isMV(DEM2->data[r][c-1]) && GradX1->data[r][c] < -1e-12 && DEM2->data[r][c-1] == dem_min)
                        {
                            DEM2->data[r][c-1] = std::min(DEM2->data[r][c],DEM2->data[r][c-1]);
                        }
                        if(!pcr::isMV(DEM2->data[r][c+1]) && GradX2->data[r][c] > 1e-12 && DEM2->data[r][c+1] == dem_min)
                        {
                            DEM2->data[r][c+1] = std::min(DEM2->data[r][c],DEM2->data[r][c+1]);
                        }
                        if(!pcr::isMV(DEM2->data[r-1][c]) && GradY1->data[r][c] < -1e-12 && DEM2->data[r-1][c] == dem_min)
                        {
                            DEM2->data[r-1][c] = std::min(DEM2->data[r][c],DEM2->data[r-1][c]);
                        }
                        if(!pcr::isMV(DEM2->data[r+1][c]) && GradY2->data[r][c] > 1e-12 && DEM2->data[r+1][c] == dem_min)
                        {
                            DEM2->data[r+1][c] = std::min(DEM2->data[r][c],DEM2->data[r+1][c]);
                        }
                    }
                }
            }


        }else
        {
            for(int r = 1; r < map->data.nr_rows()-1;r++)
            {
                for(int c = map->data.nr_cols()-2; c > 0 ;c--)
                {
                    if(!pcr::isMV(DEM2->data[r][c]))
                    {
                        //check if we have only outflow to higher cells
                        bool only_flow_high = true;
                        float dem_min = 1e31;
                        if(!pcr::isMV(DEM2->data[r][c-1]))
                        {
                            if(GradX1->data[r][c] < -1e-12 && DEM2->data[r][c] >= DEM2->data[r][c-1])
                            {
                                only_flow_high=false;
                                continue;
                            }else if(GradX1->data[r][c] < -1e-12)
                            {
                                 dem_min = std::min(DEM2->data[r][c-1],dem_min);
                            }
                        }
                        if(!pcr::isMV(DEM2->data[r][c+1]))
                        {
                            if(GradX2->data[r][c] > 1e-12 && DEM2->data[r][c] >= DEM2->data[r][c+1])
                            {
                                only_flow_high=false;
                                continue;
                            }else if(GradX2->data[r][c] > 1e-12)
                            {
                                 dem_min = std::min(DEM2->data[r][c+1],dem_min);
                            }
                        }
                        if(!pcr::isMV(DEM2->data[r-1][c]))
                        {
                            if(GradY1->data[r][c] < -1e-12 && DEM2->data[r][c] >= DEM2->data[r-1][c])
                            {
                                only_flow_high=false;
                                continue;
                            }else if(GradY1->data[r][c] < -1e-12)
                            {
                                 dem_min = std::min(DEM2->data[r-1][c],dem_min);
                            }
                        }
                        if(!pcr::isMV(DEM2->data[r+1][c]))
                        {
                            if(GradY2->data[r][c] > 1e-12 && DEM2->data[r][c] >= DEM2->data[r+1][c])
                            {
                                only_flow_high=false;
                                continue;
                            }else if(GradY2->data[r][c] > 1e-12)
                            {
                                 dem_min = std::min(DEM2->data[r+1][c],dem_min);
                            }
                        }

                        if(!pcr::isMV(DEM2->data[r][c-1]) && GradX1->data[r][c] < -1e-12 && DEM2->data[r][c-1] == dem_min)
                        {
                            DEM2->data[r][c-1] = std::min(DEM2->data[r][c],DEM2->data[r][c-1]);
                        }
                        if(!pcr::isMV(DEM2->data[r][c+1]) && GradX2->data[r][c] > 1e-12 && DEM2->data[r][c+1] == dem_min)
                        {
                            DEM2->data[r][c+1] = std::min(DEM2->data[r][c],DEM2->data[r][c+1]);
                        }
                        if(!pcr::isMV(DEM2->data[r-1][c]) && GradY1->data[r][c] < -1e-12 && DEM2->data[r-1][c] == dem_min)
                        {
                            DEM2->data[r-1][c] = std::min(DEM2->data[r][c],DEM2->data[r-1][c]);
                        }
                        if(!pcr::isMV(DEM2->data[r+1][c]) && GradY2->data[r][c] > 1e-12 && DEM2->data[r+1][c] == dem_min)
                        {
                            DEM2->data[r+1][c] = std::min(DEM2->data[r][c],DEM2->data[r+1][c]);
                        }
                    }
                }
            }
            for(int r = map->data.nr_rows()-2; r > 0 ;r--)
            {
                for(int c = 1; c < map->data.nr_cols()-1;c++)
                {
                    if(!pcr::isMV(DEM2->data[r][c]))
                    {
                        //check if we have only outflow to higher cells
                        bool only_flow_high = true;
                        float dem_min = 1e31;
                        if(!pcr::isMV(DEM2->data[r][c-1]))
                        {
                            if(GradX1->data[r][c] < -1e-12 && DEM2->data[r][c] >= DEM2->data[r][c-1])
                            {
                                only_flow_high=false;
                                continue;
                            }else if(GradX1->data[r][c] < -1e-12)
                            {
                                 dem_min = std::min(DEM2->data[r][c-1],dem_min);
                            }
                        }
                        if(!pcr::isMV(DEM2->data[r][c+1]))
                        {
                            if(GradX2->data[r][c] > 1e-12 && DEM2->data[r][c] >= DEM2->data[r][c+1])
                            {
                                only_flow_high=false;
                                continue;
                            }else if(GradX2->data[r][c] > 1e-12)
                            {
                                 dem_min = std::min(DEM2->data[r][c+1],dem_min);
                            }
                        }
                        if(!pcr::isMV(DEM2->data[r-1][c]))
                        {
                            if(GradY1->data[r][c] < -1e-12 && DEM2->data[r][c] >= DEM2->data[r-1][c])
                            {
                                only_flow_high=false;
                                continue;
                            }else if(GradY1->data[r][c] < -1e-12)
                            {
                                 dem_min = std::min(DEM2->data[r-1][c],dem_min);
                            }
                        }
                        if(!pcr::isMV(DEM2->data[r+1][c]))
                        {
                            if(GradY2->data[r][c] > 1e-12 && DEM2->data[r][c] >= DEM2->data[r+1][c])
                            {
                                only_flow_high=false;
                                continue;
                            }else if(GradY2->data[r][c] > 1e-12)
                            {
                                 dem_min = std::min(DEM2->data[r+1][c],dem_min);
                            }
                        }


                        if(!pcr::isMV(DEM2->data[r][c-1]) && GradX1->data[r][c] < -1e-12 && DEM2->data[r][c-1] == dem_min)
                        {
                            DEM2->data[r][c-1] = std::min(DEM2->data[r][c],DEM2->data[r][c-1]);
                        }
                        if(!pcr::isMV(DEM2->data[r][c+1]) && GradX2->data[r][c] > 1e-12 && DEM2->data[r][c+1] == dem_min)
                        {
                            DEM2->data[r][c+1] = std::min(DEM2->data[r][c],DEM2->data[r][c+1]);
                        }
                        if(!pcr::isMV(DEM2->data[r-1][c]) && GradY1->data[r][c] < -1e-12 && DEM2->data[r-1][c] == dem_min)
                        {
                            DEM2->data[r-1][c] = std::min(DEM2->data[r][c],DEM2->data[r-1][c]);
                        }
                        if(!pcr::isMV(DEM2->data[r+1][c]) && GradY2->data[r][c] > 1e-12 && DEM2->data[r+1][c] == dem_min)
                        {
                            DEM2->data[r+1][c] = std::min(DEM2->data[r][c],DEM2->data[r+1][c]);
                        }
                    }

                }
            }
        }

    }

    //oke, so this DEM is corrected, but has some downsides, it over-corrects within depressions
    //try to emplace back values, as long as they dont disrupt monotonic order
    change = true;
    first = true;

    iter = 0;

    while(change && ((iters <= 0) || (iters > 0 && iter < iters*2)))
    {
        iter ++;
        //change = false;

        //if(iter%2 == 0)
        {
            for(int r = 1; r < map->data.nr_rows()-1;r++)
            {
                for(int c = 1; c < map->data.nr_cols()-1;c++)
                {
                    if(!pcr::isMV(DEM2->data[r][c]))
                    {
                        //if we did a correction here
                        if(DEM2->data[r][c] < DEM->data[r][c])
                        {
                            //see if we can put this back to the original DEM, without influencing monotonic order
                            float dem = DEM2->data[r][c];
                            float dem_x1 = !OUTORMV(DEM2,r,c-1)?DEM2->data[r][c-1]:dem;
                            float dem_x2 = !OUTORMV(DEM2,r,c+1)?DEM2->data[r][c+1]:dem;
                            float dem_y1 = !OUTORMV(DEM2,r-1,c)?DEM2->data[r-1][c]:dem;
                            float dem_y2 = !OUTORMV(DEM2,r+1,c)?DEM2->data[r+1][c]:dem;

                            float dem_x1y1 = !OUTORMV(DEM2,r-1,c-1)?DEM2->data[r-1][c-1]:dem;
                            float dem_x2y1 = !OUTORMV(DEM2,r-1,c+1)?DEM2->data[r-1][c+1]:dem;
                            float dem_x1y2 = !OUTORMV(DEM2,r+1,c-1)?DEM2->data[r+1][c-1]:dem;
                            float dem_x2y2 = !OUTORMV(DEM2,r+1,c+1)?DEM2->data[r+1][c+1]:dem;

                            float dem_allowed_nb4 = std::min(std::max(dem_x1,dem_x2),std::max(dem_y1,dem_y2));

                            if(dem_x1 < dem_x2 && dem_y1 < dem_y2 && dem >= dem_x1y1)
                            {
                                DEM2->data[r][c] = std::max(DEM2->data[r][c],std::min(dem_allowed_nb4,DEM->data[r][c]));
                            }
                            if(dem_x1 > dem_x2 && dem_y1 < dem_y2 && dem >= dem_x2y1)
                            {
                                DEM2->data[r][c] = std::max(DEM2->data[r][c],std::min(dem_allowed_nb4,DEM->data[r][c]));
                            }
                            if(dem_x1 < dem_x2 && dem_y1 > dem_y2 && dem >= dem_x1y2)
                            {
                                DEM2->data[r][c] = std::max(DEM2->data[r][c],std::min(dem_allowed_nb4,DEM->data[r][c]));
                            }
                            if(dem_x1 > dem_x2 && dem_y1 > dem_y2 && dem >= dem_x2y2)
                            {
                                DEM2->data[r][c] = std::max(DEM2->data[r][c],std::min(dem_allowed_nb4,DEM->data[r][c]));
                            }

                            //float dem_allowed_nb4 = std::min(std::max(dem_x1,dem_x2),std::max(dem_y1,dem_y2));

                            //DEM2->data[r][c] = std::max(DEM2->data[r][c],std::min(dem_allowed_nb4,DEM->data[r][c]));


                            /*float bypass_left = std::max(dem_x1,std::max(dem_y1,std::max(dem_y2,std::max(dem_x1y2,dem_x1y1))));
                            float bypass_right = std::max(dem_x2,std::max(dem_y1,std::max(dem_y2,std::max(dem_x2y2,dem_x2y1))));
                            float bypass_top = std::max(dem_y1,std::max(dem_x1,std::max(dem_x2,std::max(dem_x1y1,dem_x2y1))));
                            float bypass_bottom = std::max(dem_y2,std::max(dem_x1,std::max(dem_x2,std::max(dem_x1y2,dem_x2y2))));
                            float bypass_x = std::min(bypass_left,bypass_right);
                            float bypass_y = std::min(bypass_top,bypass_bottom);

                            float dem_allowed_nb8 = std::min(bypass_x,bypass_y);
                            DEM2->data[r][c] = std::max(DEM2->data[r][c],std::min(dem_allowed_nb8,DEM->data[r][c]));*/


                        }
                    }
                }
            }
        }//else
        {


        }
    }
    delete GradX1;
    delete GradX2;
    delete GradY1;
    delete GradY2;
    return DEM2;

}
#endif // DATAFILL_H
