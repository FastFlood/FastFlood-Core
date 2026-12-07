#pragma once


extern "C"
{

#include "../geospatial/map/map.h"
#include "../algorithms/rasteralgorithms/derivatives.h"
#include "../algorithms/rasteralgorithms/distancefield.h"
#include "../algorithms/rasteralgorithms/datafill.h"

inline GeoMapf * WindowMaximum(GeoMapf * Other,float WindowSize, float dx)
{

    GeoMapf *map = Other->GetCopy();

    for(int r = 0; r < Other->data.nr_rows();r++)
    {
        for(int c = 0; c < Other->data.nr_cols();c++)
        {
            if(pcr::isMV(Other->data[r][c]))
            {
                pcr::setMV(map->data[r][c]);
            }else
            {
                float windowsize = WindowSize;
                int cells = std::max(0,(int)(std::floor(0.5*windowsize/dx)));

                int rbegin = std::max(r-cells,0);
                int rend = std::min(r+cells,Other->nrRows()-1);
                int cbegin = std::max(c-cells,0);
                int cend = std::min(c+cells,Other->nrCols()-1);

                float val = -1e31;

                for(int rn = rbegin; rn < rend + 1; rn++)
                {
                    for(int cn = cbegin; cn < cend + 1; cn++)
                    {
                        if(!pcr::isMV(Other->data[rn][cn]))
                        {

                                val = std::max(val,Other->data[rn][cn]);
                        }
                    }
                }
                map->data[r][c] = val;
            }
        }
    }
    return map;


}

inline GeoMapf * WindowMinimumM(GeoMapf * Other,GeoMapf * WindowSize, float dx)
{

    GeoMapf *map = Other->GetCopy();

    for(int r = 0; r < Other->data.nr_rows();r++)
    {
        for(int c = 0; c < Other->data.nr_cols();c++)
        {
            if(pcr::isMV(Other->data[r][c]))
            {
                pcr::setMV(map->data[r][c]);
            }else
            {
                float windowsize = WindowSize->data[r][c];
                int cells = std::max(0,(int)(std::floor(0.5*windowsize/dx)));

                int rbegin = std::max(r-cells,0);
                int rend = std::min(r+cells,Other->nrRows()-1);
                int cbegin = std::max(c-cells,0);
                int cend = std::min(c+cells,Other->nrCols()-1);

                float val = 1e31;

                for(int rn = rbegin; rn < rend + 1; rn++)
                {
                    for(int cn = cbegin; cn < cend + 1; cn++)
                    {
                        if(!pcr::isMV(Other->data[rn][cn]))
                        {

                            if(Other->data[rn][cn] > -1e29)
                            {

                                val = std::min(val,Other->data[rn][cn]);
                            }
                        }
                    }
                }
                map->data[r][c] = val;
            }
        }
    }
    return map;


}


inline GeoMapf * WindowMinimum(GeoMapf * Other,float WindowSize, float dx)
{

    GeoMapf *map = Other->GetCopy();

    for(int r = 0; r < Other->data.nr_rows();r++)
    {
        for(int c = 0; c < Other->data.nr_cols();c++)
        {
            if(pcr::isMV(Other->data[r][c]))
            {
                pcr::setMV(map->data[r][c]);
            }else
            {
                float windowsize = WindowSize;
                int cells = std::max(0,(int)(std::floor(0.5*windowsize/dx)));

                int rbegin = std::max(r-cells,0);
                int rend = std::min(r+cells,Other->nrRows()-1);
                int cbegin = std::max(c-cells,0);
                int cend = std::min(c+cells,Other->nrCols()-1);

                float val = 1e31;

                for(int rn = rbegin; rn < rend + 1; rn++)
                {
                    for(int cn = cbegin; cn < cend + 1; cn++)
                    {
                        if(!pcr::isMV(Other->data[rn][cn]))
                        {

                            if(Other->data[rn][cn] > -1e29)
                            {

                                val = std::min(val,Other->data[rn][cn]);
                            }
                        }
                    }
                }
                map->data[r][c] = val;
            }
        }
    }
    return map;


}

inline GeoMapf * ZonalWindowAverage(GeoMapf * Other,GeoMapf * Zones,float WindowSize,float dx)
{

    GeoMapf *map = Other->GetCopy();

    for(int r = 0; r < Other->data.nr_rows();r++)
    {
        for(int c = 0; c < Other->data.nr_cols();c++)
        {
            if(pcr::isMV(Other->data[r][c]))
            {
                pcr::setMV(map->data[r][c]);
            }else
            {
                float windowsize = WindowSize;
                int cells = std::max(0,(int)(std::floor(0.5*windowsize/dx)));
                float zone = Zones->data[r][c];

                int rbegin = std::max(r-cells,0);
                int rend = std::min(r+cells,Other->nrRows()-1);
                int cbegin = std::max(c-cells,0);
                int cend = std::min(c+cells,Other->nrCols()-1);

                float val = 0.0f;
                float w = 0.0f;

                for(int rn = rbegin; rn < rend + 1; rn++)
                {
                    for(int cn = cbegin; cn < cend + 1; cn++)
                    {
                        if(!pcr::isMV(Other->data[rn][cn]))
                        {
                             if(Other->data[rn][cn] > -1e29)
                            {

                                if (Zones->data[rn][cn] == zone) {
                                    if(rn == r && cn == c)
                                    {
                                        w += 1.0f;
                                        val += Other->data[rn][cn];
                                    }else
                                    {
                                        float dist = (float)(std::min(std::abs(c - cn),std::abs(r - rn))) * Other->cellSize();
                                        float wrncn = std::max(0.0,std::min(1.0,(((windowsize-dist)/Other->cellSize()) + 0.5f)));
                                        w += wrncn;
                                        val += wrncn * Other->data[rn][cn];
                                    }
                                }

                            }
                        }
                    }
                }

                if(w > 0.0f)
                {
                    map->data[r][c] = val/w;
                }else {
                    pcr::setMV(map->data[r][c]);
                }
            }
        }
    }
    return map;


}



inline GeoMapf * WindowAverage(GeoMapf * Other,float WindowSize,float dx)
{

    GeoMapf *map = Other->GetCopy();

    for(int r = 0; r < Other->data.nr_rows();r++)
    {
        for(int c = 0; c < Other->data.nr_cols();c++)
        {
            if(pcr::isMV(Other->data[r][c]))
            {
                pcr::setMV(map->data[r][c]);
            }else
            {
                float windowsize = WindowSize;
                int cells = std::max(0,(int)(std::floor(0.5*windowsize/dx)));

                int rbegin = std::max(r-cells,0);
                int rend = std::min(r+cells,Other->nrRows()-1);
                int cbegin = std::max(c-cells,0);
                int cend = std::min(c+cells,Other->nrCols()-1);

                float val = 0.0f;
                float w = 0.0f;

                for(int rn = rbegin; rn < rend + 1; rn++)
                {
                    for(int cn = cbegin; cn < cend + 1; cn++)
                    {
                        if(!pcr::isMV(Other->data[rn][cn]))
                        {
                             if(Other->data[rn][cn] > -1e29)
                            {


                                if(rn == r && cn == c)
                                {
                                    w += 1.0f;
                                    val += Other->data[rn][cn];
                                }else
                                {
                                    float dist = (float)(std::min(std::abs(c - cn),std::abs(r - rn))) * Other->cellSize();
                                    float wrncn = std::max(0.0,std::min(1.0,(((windowsize-dist)/Other->cellSize()) + 0.5f)));
                                    w += wrncn;
                                    val += wrncn * Other->data[rn][cn];
                                }
                            }
                        }

                    }
                }

                if(w > 0.0f)
                {
                    map->data[r][c] = val/w;
                }else {
                    pcr::setMV(map->data[r][c]);
                }
            }
        }
    }
    return map;


}

//This function does a windowaveraging but then a bit more efficient.
inline static float CubicInterpolate(float p0, float p1, float p2, float p3, float t)
{
    float a0 = -0.5f*p0 + 1.5f*p1 - 1.5f*p2 + 0.5f*p3;
    float a1 = p0 - 2.5f*p1 + 2.0f*p2 - 0.5f*p3;
    float a2 = -0.5f*p0 + 0.5f*p2;
    float a3 = p1;

    return ((a0*t + a1)*t + a2)*t + a3;
}

inline GeoMapf * WindowAverageCasc(
        GeoMapf * Other,
        float WindowSize,
        float dx,
        float casc_ratio = 1.0f)
{
    int scale = std::max(1,(int)std::round(casc_ratio * WindowSize/dx));

    GeoMapf *map = Other->GetCopy();

    // Create low-resolution map
    GeoMapf *map_lr = Other->GetCopy0Cascade(scale);

    // Downsample by block averaging
    #pragma omp parallel for
    for(int rlr = 0; rlr < map_lr->nrRows(); rlr++)
    {
        for(int clr = 0; clr < map_lr->nrCols(); clr++)
        {
            float val = 0.0f;
            float n = 0.0f;

            int r0 = rlr * scale;
            int c0 = clr * scale;

            int r1 = std::min(r0 + scale, Other->nrRows());
            int c1 = std::min(c0 + scale, Other->nrCols());

            for(int r = r0; r < r1; r++)
            {
                for(int c = c0; c < c1; c++)
                {
                    if(!pcr::isMV(Other->data[r][c]))
                    {
                        val += Other->data[r][c];
                        n += 1.0f;
                    }
                }
            }

            if(n > 0.0f)
            {
                map_lr->data[rlr][clr] = val/n;
            }else
            {
                pcr::setMV(map_lr->data[rlr][clr]);
            }
        }
    }

    // Window average on low-resolution map
    float dx_lr = dx * scale;

    GeoMapf *avg_lr = WindowAverage(
                map_lr,
                WindowSize,
                dx_lr);

    // Upsample to original resolution
    #pragma omp parallel for
    for(int r = 0; r < Other->nrRows(); r++)
    {
        for(int c = 0; c < Other->nrCols(); c++)
        {
            if(pcr::isMV(Other->data[r][c]))
            {
                pcr::setMV(map->data[r][c]);
                continue;
            }

            float lr_r = ((float)r)/((float)scale);
            float lr_c = ((float)c)/((float)scale);

            int r0 = (int)std::floor(lr_r);
            int c0 = (int)std::floor(lr_c);

            float fy = lr_r - r0;
            float fx = lr_c - c0;

            // Bicubic interpolation
            if(r0 >= 1 &&
               r0 < avg_lr->nrRows()-2 &&
               c0 >= 1 &&
               c0 < avg_lr->nrCols()-2)
            {
                bool valid = true;
                float rows[4];

                for(int rr = -1; rr <= 2; rr++)
                {
                    float p[4];

                    for(int cc = -1; cc <= 2; cc++)
                    {
                        float v =
                                avg_lr->data[r0 + rr]
                                            [c0 + cc];

                        if(pcr::isMV(v))
                        {
                            valid = false;
                            break;
                        }

                        p[cc+1] = v;
                    }

                    if(!valid)
                    {
                        break;
                    }

                    rows[rr+1] =
                            CubicInterpolate(
                                p[0],p[1],p[2],p[3],fx);
                }

                if(valid)
                {
                    map->data[r][c] =
                            CubicInterpolate(
                                rows[0],
                                rows[1],
                                rows[2],
                                rows[3],
                                fy);

                    continue;
                }
            }

            // Bilinear fallback
            int r1 = std::min(r0 + 1, avg_lr->nrRows()-1);
            int c1 = std::min(c0 + 1, avg_lr->nrCols()-1);

            if(r0 < 0 || c0 < 0)
            {
                pcr::setMV(map->data[r][c]);
                continue;
            }

            float q00 = avg_lr->data[r0][c0];
            float q10 = avg_lr->data[r0][c1];
            float q01 = avg_lr->data[r1][c0];
            float q11 = avg_lr->data[r1][c1];

            if(pcr::isMV(q00) ||
               pcr::isMV(q10) ||
               pcr::isMV(q01) ||
               pcr::isMV(q11))
            {
                pcr::setMV(map->data[r][c]);
                continue;
            }

            map->data[r][c] =
                    q00*(1.0f-fx)*(1.0f-fy) +
                    q10*(fx)*(1.0f-fy) +
                    q01*(1.0f-fx)*(fy) +
                    q11*(fx)*(fy);
        }
    }

    delete map_lr;
    delete avg_lr;

    return map;
}


inline GeoMapf * WindowVariance(GeoMapf * Other,float WindowSize, float dx)
{
    GeoMapf *map = Other->GetCopy();

    for(int r = 0; r < Other->data.nr_rows();r++)
    {
        for(int c = 0; c < Other->data.nr_cols();c++)
        {
            if(pcr::isMV(Other->data[r][c]))
            {
                pcr::setMV(map->data[r][c]);
            }else
            {
                float windowsize =  WindowSize;
                int cells = std::max(0,(int)(std::floor(0.5*windowsize/dx)));

                int rbegin = std::max(r-cells,0);
                int rend = std::min(r+cells,Other->nrRows()-1);
                int cbegin = std::max(c-cells,0);
                int cend = std::min(c+cells,Other->nrCols()-1);

                float val = 0.0f;
                float w = 0.0f;

                for(int rn = rbegin; rn < rend + 1; rn++)
                {
                    for(int cn = cbegin; cn < cend + 1; cn++)
                    {
                        if(!pcr::isMV(Other->data[rn][cn]))
                        {
                             if(Other->data[rn][cn] > -1e29)
                            {

                                if(rn == r && cn == c)
                                {
                                    w += 1.0f;
                                    val += Other->data[rn][cn];
                                }else
                                {
                                    float dist = (float)(std::min(std::abs(c - cn),std::abs(r - rn))) * Other->cellSize();
                                    float wrncn = std::max(0.0,std::min(1.0,(((windowsize-dist)/Other->cellSize()) + 0.5f)));
                                    w += wrncn;
                                    val += wrncn * Other->data[rn][cn];
                                }
                            }
                        }

                    }
                }

                float mean =val/w;

                float variance = 0.0;

                for(int rn = rbegin; rn < rend + 1; rn++)
                {
                    for(int cn = cbegin; cn < cend + 1; cn++)
                    {
                        if(!pcr::isMV(Other->data[rn][cn]))
                        {
                             if(Other->data[rn][cn] > -1e29)
                            {

                                if(rn == r && cn == c)
                                {

                                    variance += (Other->data[rn][cn]-mean)*(Other->data[rn][cn]-mean);
                                }else
                                {
                                    float dist = (float)(std::min(std::abs(c - cn),std::abs(r - rn))) * Other->cellSize();
                                    float wrncn = std::max(0.0,std::min(1.0,(((windowsize-dist)/Other->cellSize()) + 0.5f)));

                                    variance += wrncn *(Other->data[rn][cn]-mean)*(Other->data[rn][cn]-mean);
                                }
                            }
                        }

                    }
                }

                variance = variance/w;

                if(w > 0.0f)
                {
                    map->data[r][c] =variance;
                }else {
                    pcr::setMV(map->data[r][c]);
                }
            }
        }
    }
    return map;


}

inline GeoMapf * DTMFillSlopeMaskLimitedDiffused(GeoMapf * DEM, GeoMapf * Mask_Limit, float dx, float min_slope = 0.01, int iters = 100, bool do_both_sign = false)
{

    //get boundary pixel-perfect gradients
    GeoMapf * GRADX1 = DEM->GetCopy0();
    GeoMapf * GRADX2 = DEM->GetCopy0();
    GeoMapf * GRADY1 = DEM->GetCopy0();
    GeoMapf * GRADY2 = DEM->GetCopy0();

    GeoMapf * DEMN = DEM->GetCopy0();

    for(int r = 0; r < DEM->Rows(); r++)
    {
        for(int c = 0; c < DEM->Cols(); c++)
        {
            //if(!pcr::isMV(DEMN->data[r][c]))
            {
                pcr::setMV(DEMN->data[r][c]);
            }

            if(!pcr::isMV(DEM->data[r][c]))
            {

                float z = DEM->data[r][c];

                float z_x1 = z;
                float z_x2 = z;
                float z_y1 = z;
                float z_y2 = z;

                if(r > 0)
                {
                    if(!pcr::isMV(DEM->data[r-1][c]))
                    {
                        z_y1 =DEM->data[r-1][c];
                    }
                }
                if(r < DEM->Rows() -1)
                {
                    if(!pcr::isMV(DEM->data[r+1][c]))
                    {
                        z_y2 = DEM->data[r+1][c];
                    }
                }
                if(c > 0)
                {
                    if(!pcr::isMV(DEM->data[r][c-1]))
                    {
                        z_x1 = DEM->data[r][c-1];
                    }
                }
                if(c < DEM->Cols() -1)
                {
                    if(!pcr::isMV(DEM->data[r][c+1]))
                    {
                        z_x2 = DEM->data[r][c+1];
                    }
                }
                GRADY1->data[r][c] = z_y1-z;
                GRADY2->data[r][c] = z_y2-z;
                GRADX1->data[r][c] = z_x1-z;
                GRADX2->data[r][c] = z_x2-z;

                /*if(r > 0)
                {
                    if(!pcr::isMV(DEM->data[r-1][c]))
                    {
                        z_y1 = Mask_Limit->data[r-1][c];
                    }
                }
                if(r < DEM->Rows() -1)
                {
                    if(!pcr::isMV(DEM->data[r+1][c]))
                    {
                        z_y2 = Mask_Limit->data[r+1][c];
                    }
                }
                if(c > 0)
                {
                    if(!pcr::isMV(DEM->data[r][c-1]))
                    {
                        z_x1 = Mask_Limit->data[r][c-1];
                    }
                }
                if(c < DEM->Cols() -1)
                {
                    if(!pcr::isMV(DEM->data[r][c+1]))
                    {
                        z_x2 = Mask_Limit->data[r][c+1];
                    }
                }
                GRADY1->data[r][c] = z_y1;//-z;
                GRADY2->data[r][c] = z_y2;//-z;
                GRADX1->data[r][c] = z_x1;//-z;
                GRADX2->data[r][c] = z_x2;//-z;*/

            }
        }
    }

    if(do_both_sign)
    {
         for(int r = 0; r < DEM->data.nr_rows();r++)
        {
            for(int c = 0; c < DEM->data.nr_cols();c++)
            {   
                if(!pcr::isMV(DEM->data[r][c]) &&  Mask_Limit->data[r][c] < 0.01)
                {
                    DEMN->data[r][c] = DEM->data[r][c];
                }
            }
        }
        for(int r = DEM->data.nr_rows()-1; r > -1 ;r--)
        {
            for(int c = DEM->data.nr_cols()-1; c > -1 ;c--)
            {
                 if(!pcr::isMV(DEM->data[r][c])  &&  Mask_Limit->data[r][c] < 0.01)
                {
                    DEMN->data[r][c] = DEM->data[r][c];
                }
            }
        }
        
        for(int c = DEM->data.nr_cols()-1; c > -1 ;c--)
        {
            for(int r = 0; r < DEM->data.nr_rows();r++)
            {   
                if(!pcr::isMV(DEM->data[r][c]) &&  Mask_Limit->data[r][c] < 0.01)
                {
                    DEMN->data[r][c] = DEM->data[r][c];
                }
            }
        }
        
        for(int c = 0; c < DEM->data.nr_cols();c++)
        {
            for(int r = DEM->data.nr_rows()-1; r > -1 ;r--)
            {
                if(!pcr::isMV(DEM->data[r][c]) &&  Mask_Limit->data[r][c] < 0.01)
                {
                    DEMN->data[r][c] = DEM->data[r][c];
                }
            }
        }
    }else
    {
         for(int r = 0; r < DEM->data.nr_rows();r++)
        {
            for(int c = 0; c < DEM->data.nr_cols();c++)
            {   
                if(!pcr::isMV(DEM->data[r][c]))
                {
                    DEMN->data[r][c] = 0.0;//DEM->data[r][c];
                    break;
                }
            }
        }
        for(int r = DEM->data.nr_rows()-1; r > -1 ;r--)
        {
            for(int c = DEM->data.nr_cols()-1; c > -1 ;c--)
            {
                 if(!pcr::isMV(DEM->data[r][c]))
                {
                    DEMN->data[r][c] = 0.0;//DEM->data[r][c];
                    break;
                }
            }
        }
        
        for(int c = DEM->data.nr_cols()-1; c > -1 ;c--)
        {
            for(int r = 0; r < DEM->data.nr_rows();r++)
            {   
                if(!pcr::isMV(DEM->data[r][c]))
                {
                    DEMN->data[r][c] = 0.0;//DEM->data[r][c];
                    break;
                }
            }
        }
        
        for(int c = 0; c < DEM->data.nr_cols();c++)
        {
            for(int r = DEM->data.nr_rows()-1; r > -1 ;r--)
            {
                if(!pcr::isMV(DEM->data[r][c]))
                {
                    DEMN->data[r][c] = 0.0;//DEM->data[r][c];
                    break;
                }
            }
        }
    }

   


    auto lambda = [](GeoMapf * DEM, GeoMapf * DEMN, GeoMapf * GRADX1, GeoMapf * GRADY1, GeoMapf * GRADX2, GeoMapf * GRADY2, GeoMapf * MASK, int r, int c, float limit_dh)
    {

        //accept all outside boundary pixels
        //4-sweep, first pixel to be found gets in

        if(!pcr::isMV(DEM->data[r][c]))
        {
                bool found = false;
                float mask = MASK->data[r][c];
                float z = DEMN->data[r][c];
                float z_x1 = z;
                float z_x2 = z;
                float z_y1 = z;
                float z_y2 = z;

                float zn = 0.0;
                float n_zn = 1.0;
                float g_x1 = 0;
                float g_y1 = 0;
                float g_x2 = 0;
                float g_y2 = 0;
                if(r > 0)
                {
                    if(!pcr::isMV(DEMN->data[r-1][c]))
                    {
                        float maskh = std::max(mask,MASK->data[r-1][c]);
                        
                        z_y1 =std::max(0.0f,maskh * GRADY2->data[r-1][c]) + DEMN->data[r-1][c];//
                        if(!found)
                        {
                            zn = z_y1;
                        }else{
                            zn = std::min(zn,z_y1);
                            n_zn += 1.0;
                        }
                        found  = true;
                    }
                }
                if(r < DEM->Rows() -1)
                {
                    if(!pcr::isMV(DEMN->data[r+1][c]))
                    {
                        float maskh = std::max(mask,MASK->data[r+1][c]);
                        z_y2 = std::max(0.0f,maskh *GRADY1->data[r+1][c]) + DEMN->data[r+1][c];//
                        if(!found)
                        {
                            zn = z_y2;
                        }else{
                            zn = std::min(zn,z_y2);
                            n_zn += 1.0;
                        }
                        found  = true;
                    }
                }
                if(c > 0)
                {
                    if(!pcr::isMV(DEMN->data[r][c-1]))
                    {
                        float maskh = std::max(mask,MASK->data[r][c-1]);
                        z_x1 =std::max(0.0f,maskh *GRADX2->data[r][c-1])+  DEMN->data[r][c-1];//
                        if(!found)
                        {
                            zn = z_x1;
                        }else{
                            zn = std::min(zn,z_x1);
                            n_zn += 1.0;
                        }
                        found  = true;
                    }
                }
                if(c < DEMN->Cols() -1)
                {
                    if(!pcr::isMV(DEMN->data[r][c+1]))
                    {
                        float maskh = std::max(mask,MASK->data[r][c+1]);
                        z_x2 = std::max(0.0f,maskh *GRADX1->data[r][c+1]) + DEMN->data[r][c+1];//
                        if(!found)
                        {
                            zn = z_x2;
                        }else{
                            zn = std::min(zn,z_x2);
                            n_zn += 1.0;
                        }
                        found  = true;
                    }
                }

                zn = std::max(0.0f,zn);
                if(found)
                {
                    DEMN->data[r][c] = zn ;
                }


        }

        return 0.0;
    };


auto lambda3 = [](GeoMapf * DEM, GeoMapf * DEMN, GeoMapf * GRADX1, GeoMapf * GRADY1, GeoMapf * GRADX2, GeoMapf * GRADY2, GeoMapf * MASK, int r, int c, float limit_dh)
    {

        //accept all outside boundary pixels
        //4-sweep, first pixel to be found gets in

        if(!pcr::isMV(DEM->data[r][c]))
        {
                bool found = false;
                float mask = MASK->data[r][c];
                float z = DEMN->data[r][c];
                float z_x1 = z;
                float z_x2 = z;
                float z_y1 = z;
                float z_y2 = z;

                float zn = 0.0;
                float n_zn = 1.0;
                float g_x1 = 0;
                float g_y1 = 0;
                float g_x2 = 0;
                float g_y2 = 0;
                if(r > 0)
                {
                    if(!pcr::isMV(DEMN->data[r-1][c]))
                    {
                        float maskh = 0.0;//std::max(mask,MASK->data[r-1][c]);
                        
                        z_y1 =maskh * GRADY2->data[r-1][c] + DEMN->data[r-1][c];//
                        if(!found)
                        {
                            zn = z_y1;
                        }else{
                            zn = std::max(zn,z_y1);
                            n_zn += 1.0;
                        }
                        found  = true;
                    }
                }
                if(r < DEM->Rows() -1)
                {
                    if(!pcr::isMV(DEMN->data[r+1][c]))
                    {
                        float maskh = 0.0;//std::max(mask,MASK->data[r+1][c]);
                        z_y2 = maskh *GRADY1->data[r+1][c] + DEMN->data[r+1][c];//
                        if(!found)
                        {
                            zn = z_y2;
                        }else{
                            zn = std::max(zn,z_y2);
                            n_zn += 1.0;
                        }
                        found  = true;
                    }
                }
                if(c > 0)
                {
                    if(!pcr::isMV(DEMN->data[r][c-1]))
                    {
                        float maskh = 0.0;//std::max(mask,MASK->data[r][c-1]);
                        z_x1 = maskh *GRADX2->data[r][c-1]+  DEMN->data[r][c-1];//
                        if(!found)
                        {
                            zn = z_x1;
                        }else{
                            zn = std::max(zn,z_x1);
                            n_zn += 1.0;
                        }
                        found  = true;
                    }
                }
                if(c < DEMN->Cols() -1)
                {
                    if(!pcr::isMV(DEMN->data[r][c+1]))
                    {
                        float maskh = 0.0;//std::max(mask,MASK->data[r][c+1]);
                        z_x2 = maskh *GRADX1->data[r][c+1] + DEMN->data[r][c+1];//
                        if(!found)
                        {
                            zn = z_x2;
                        }else{
                            zn = std::max(zn,z_x2);
                            n_zn += 1.0;
                        }
                        found  = true;
                    }
                }

                zn = std::min(zn,DEM->data[r][c]);
                if(found)
                {
                    DEMN->data[r][c] = zn ;
                }


        }

        return 0.0;
    };



    auto lambda2 = [](GeoMapf * DEM, GeoMapf * DEMN, GeoMapf * GRADX1, GeoMapf * GRADY1, GeoMapf * GRADX2, GeoMapf * GRADY2, GeoMapf * MASK, int r, int c, float limit_dh)
    {

        //accept all outside boundary pixels
        //4-sweep, first pixel to be found gets in

        if(!pcr::isMV(DEM->data[r][c]))
        {
                bool found = false;
                float mask = MASK->data[r][c];
                float z = DEMN->data[r][c];
                float z_x1 = z;
                float z_x2 = z;
                float z_y1 = z;
                float z_y2 = z;

                float zn = 0.0;
                float n_zn = 1.0;
                float g_x1 = 0;
                float g_y1 = 0;
                float g_x2 = 0;
                float g_y2 = 0;
                if(r > 0)
                {
                    if(!pcr::isMV(DEMN->data[r-1][c]))
                    {
                        float maskh = std::max(mask,MASK->data[r-1][c]);
                        
                        z_y1 =std::min(0.0f,maskh * GRADY2->data[r-1][c]) + DEMN->data[r-1][c];//
                        if(!found)
                        {
                            zn = z_y1;
                        }else{
                            zn = std::max(zn,z_y1);
                            n_zn += 1.0;
                        }
                        found  = true;
                    }
                }
                if(r < DEM->Rows() -1)
                {
                    if(!pcr::isMV(DEMN->data[r+1][c]))
                    {
                        float maskh = std::max(mask,MASK->data[r+1][c]);
                        z_y2 = std::min(0.0f,maskh *GRADY1->data[r+1][c]) + DEMN->data[r+1][c];//
                        if(!found)
                        {
                            zn = z_y2;
                        }else{
                            zn = std::max(zn,z_y2);
                            n_zn += 1.0;
                        }
                        found  = true;
                    }
                }
                if(c > 0)
                {
                    if(!pcr::isMV(DEMN->data[r][c-1]))
                    {
                        float maskh = std::max(mask,MASK->data[r][c-1]);
                        z_x1 =std::min(0.0f,maskh *GRADX2->data[r][c-1])+  DEMN->data[r][c-1];//
                        if(!found)
                        {
                            zn = z_x1;
                        }else{
                            zn = std::max(zn,z_x1);
                            n_zn += 1.0;
                        }
                        found  = true;
                    }
                }
                if(c < DEMN->Cols() -1)
                {
                    if(!pcr::isMV(DEMN->data[r][c+1]))
                    {
                        float maskh = std::max(mask,MASK->data[r][c+1]);
                        z_x2 = std::min(0.0f,maskh *GRADX1->data[r][c+1]) + DEMN->data[r][c+1];//
                        if(!found)
                        {
                            zn = z_x2;
                        }else{
                            zn = std::max(zn,z_x2);
                            n_zn += 1.0;
                        }
                        found  = true;
                    }
                }

                zn = std::min(0.0f,zn);
                if(found)
                {
                    DEMN->data[r][c] = zn ;
                }


        }


        //now start sweeping inland, reconstruct terrain but limit up-slope slope where appropriate

        //take the maximum of any sweep that comes in and the old value

        //take the minimum of hte actual DEM and the new attempt 
    

        return 0.0;
    };


    if(do_both_sign )
    {
        
    float limit_dh = 0.0*min_slope * dx;

    int i = 0;
    while(i < iters)
    {
        i++;

        if(i%4 == 0)
        {

            for(int r = 0; r < DEM->data.nr_rows();r++)
            {
                for(int c = 0; c < DEM->data.nr_cols();c++)
                {   
                    lambda3(DEM, DEMN, GRADX1, GRADY1, GRADX2, GRADY2,Mask_Limit, r,c,limit_dh);
                }
            }
        }
         if(i%4 == 1)
        {
            for(int r = DEM->data.nr_rows()-1; r > -1 ;r--)
            {
                for(int c = DEM->data.nr_cols()-1; c > -1 ;c--)
                {
                    lambda3(DEM, DEMN, GRADX1, GRADY1, GRADX2, GRADY2,Mask_Limit,r,c,limit_dh);
                }
            }
        }
         if(i%4 == 2)
        {
            for(int r = 0; r < DEM->data.nr_rows();r++)
            {
                for(int c = DEM->data.nr_cols()-1; c > -1 ;c--)
                {
                    lambda3(DEM, DEMN,GRADX1, GRADY1, GRADX2, GRADY2,Mask_Limit, r,c,limit_dh);
                }
            }
        }
         if(i%4 == 3)
        {
            for(int r = DEM->data.nr_rows()-1; r > -1 ;r--)
            {
                for(int c = 0; c < DEM->data.nr_cols();c++)
                {
                    lambda3(DEM, DEMN, GRADX1, GRADY1, GRADX2, GRADY2,Mask_Limit,r,c,limit_dh);
                }
            }
        }
    }
    }else
    {

    float limit_dh = 0.0*min_slope * dx;

    int i = 0;
    while(i < iters)
    {
        i++;

        if(i%4 == 0)
        {

            for(int r = 0; r < DEM->data.nr_rows();r++)
            {
                for(int c = 0; c < DEM->data.nr_cols();c++)
                {   
                    lambda(DEM, DEMN, GRADX1, GRADY1, GRADX2, GRADY2,Mask_Limit, r,c,limit_dh);
                }
            }
        }
         if(i%4 == 1)
        {
            for(int r = DEM->data.nr_rows()-1; r > -1 ;r--)
            {
                for(int c = DEM->data.nr_cols()-1; c > -1 ;c--)
                {
                    lambda(DEM, DEMN, GRADX1, GRADY1, GRADX2, GRADY2,Mask_Limit,r,c,limit_dh);
                }
            }
        }
         if(i%4 == 2)
        {
            for(int r = 0; r < DEM->data.nr_rows();r++)
            {
                for(int c = DEM->data.nr_cols()-1; c > -1 ;c--)
                {
                    lambda(DEM, DEMN,GRADX1, GRADY1, GRADX2, GRADY2,Mask_Limit, r,c,limit_dh);
                }
            }
        }
         if(i%4 == 3)
        {
            for(int r = DEM->data.nr_rows()-1; r > -1 ;r--)
            {
                for(int c = 0; c < DEM->data.nr_cols();c++)
                {
                    lambda(DEM, DEMN, GRADX1, GRADY1, GRADX2, GRADY2,Mask_Limit,r,c,limit_dh);
                }
            }
        }
    }
    }

    
    
    return DEMN;

    delete GRADX1;
    delete GRADX2;
    delete GRADY1;
    delete GRADY2;

}



inline GeoMapf * DTMFillSlopeMaskLimitedDiffusedEnforce0(GeoMapf * DEM, GeoMapf * Mask_Limit, GeoMapf * Enforce_0,GeoMapf* max_h, float max_h_add,GeoMapf * regionslopes,float dx, float min_slope = 0.01, int iters = 100, float sens_mult = 1.0,bool do_both_sign = false)
{

    //get boundary pixel-perfect gradients
    GeoMapf * GRADX1 = DEM->GetCopy0();
    GeoMapf * GRADX2 = DEM->GetCopy0();
    GeoMapf * GRADY1 = DEM->GetCopy0();
    GeoMapf * GRADY2 = DEM->GetCopy0();

    GeoMapf * DEMN = DEM->GetCopy0();

    for(int r = 0; r < DEM->Rows(); r++)
    {
        for(int c = 0; c < DEM->Cols(); c++)
        {
            //if(!pcr::isMV(DEMN->data[r][c]))
            {
                pcr::setMV(DEMN->data[r][c]);
            }

            if(!pcr::isMV(DEM->data[r][c]))
            {

                float z = DEM->data[r][c];

                float z_x1 = z;
                float z_x2 = z;
                float z_y1 = z;
                float z_y2 = z;

                if(r > 0)
                {
                    if(!pcr::isMV(DEM->data[r-1][c]))
                    {
                        z_y1 =DEM->data[r-1][c];
                    }
                }
                if(r < DEM->Rows() -1)
                {
                    if(!pcr::isMV(DEM->data[r+1][c]))
                    {
                        z_y2 = DEM->data[r+1][c];
                    }
                }
                if(c > 0)
                {
                    if(!pcr::isMV(DEM->data[r][c-1]))
                    {
                        z_x1 = DEM->data[r][c-1];
                    }
                }
                if(c < DEM->Cols() -1)
                {
                    if(!pcr::isMV(DEM->data[r][c+1]))
                    {
                        z_x2 = DEM->data[r][c+1];
                    }
                }
                if(!regionslopes)
                {
                    GRADY1->data[r][c] = (z_y1-z);//std::max(-(max_h->data[r][c]/(sens_mult*15.0f)) -2.5f/(sens_mult*dx),z_y1-z);
                    GRADY2->data[r][c] = (z_y2-z);//std::max(-(max_h->data[r][c]/(sens_mult*15.0f)) -2.5f/(sens_mult*dx),z_y2-z);
                    GRADX1->data[r][c] = (z_x1-z);//std::max(-(max_h->data[r][c]/(sens_mult*15.0f)) -2.5f/(sens_mult*dx),z_x1-z);
                    GRADX2->data[r][c] = (z_x2-z);//std::max(-(max_h->data[r][c]/(sens_mult*15.0f)) -2.5f/(sens_mult*dx),z_x2-z);

                }else
                {
                    float zr = regionslopes->data[r][c];

                    if(pcr::isMV(zr))
                    {
                        zr = z;
                    }
                    float zr_x1 = zr;
                    float zr_x2 = zr;
                    float zr_y1 = zr;
                    float zr_y2 = zr;

                    if(r > 0)
                    {
                        if(!pcr::isMV(regionslopes->data[r-1][c]))
                        {
                            zr_y1 =regionslopes->data[r-1][c];
                        }
                    }
                    if(r < DEM->Rows() -1)
                    {
                        if(!pcr::isMV(regionslopes->data[r+1][c]))
                        {
                            zr_y2 = regionslopes->data[r+1][c];
                        }
                    }
                    if(c > 0)
                    {
                        if(!pcr::isMV(regionslopes->data[r][c-1]))
                        {
                            zr_x1 = regionslopes->data[r][c-1];
                        }
                    }
                    if(c < DEM->Cols() -1)
                    {
                        if(!pcr::isMV(regionslopes->data[r][c+1]))
                        {
                            zr_x2 = regionslopes->data[r][c+1];
                        }
                    }

                    GRADY1->data[r][c] = (z_y1-z) - minabs(zr_y1-zr,0.025*dx);//std::min(zr_y1-zr,0.0f);//std::max(-(max_h->data[r][c]/(sens_mult*15.0f)) -2.5f/(sens_mult*dx),z_y1-z);
                    GRADY2->data[r][c] = (z_y2-z) - minabs(zr_y2-zr,0.025*dx);//std::min(zr_y2-zr,0.0f);//std::max(-(max_h->data[r][c]/(sens_mult*15.0f)) -2.5f/(sens_mult*dx),z_y2-z);
                    GRADX1->data[r][c] = (z_x1-z) - minabs(zr_x1-zr,0.025*dx);//std::min(zr_x1-zr,0.0f);//std::max(-(max_h->data[r][c]/(sens_mult*15.0f)) -2.5f/(sens_mult*dx),z_x1-z);
                    GRADX2->data[r][c] = (z_x2-z) - minabs(zr_x2-zr,0.025*dx);//std::min(zr_x2-zr,0.0f);//std::max(-(max_h->data[r][c]/(sens_mult*15.0f)) -2.5f/(sens_mult*dx),z_x2-z);

                }

            }
        }
    }


    {
         for(int r = 0; r < DEM->data.nr_rows();r++)
        {
            for(int c = 0; c < DEM->data.nr_cols();c++)
            {
                if(!pcr::isMV(DEM->data[r][c]))
                {
                    DEMN->data[r][c] = 0.0;//DEM->data[r][c];
                    break;
                }
            }
        }
        for(int r = DEM->data.nr_rows()-1; r > -1 ;r--)
        {
            for(int c = DEM->data.nr_cols()-1; c > -1 ;c--)
            {
                 if(!pcr::isMV(DEM->data[r][c]))
                {
                    DEMN->data[r][c] = 0.0;//DEM->data[r][c];
                    break;
                }
            }
        }

        for(int c = DEM->data.nr_cols()-1; c > -1 ;c--)
        {
            for(int r = 0; r < DEM->data.nr_rows();r++)
            {
                if(!pcr::isMV(DEM->data[r][c]))
                {
                    DEMN->data[r][c] = 0.0;//DEM->data[r][c];
                    break;
                }
            }
        }

        for(int c = 0; c < DEM->data.nr_cols();c++)
        {
            for(int r = DEM->data.nr_rows()-1; r > -1 ;r--)
            {
                if(!pcr::isMV(DEM->data[r][c]))
                {
                    DEMN->data[r][c] = 0.0;//DEM->data[r][c];
                    break;
                }
            }
        }
    }




    auto lambda = [&](GeoMapf * DEM, GeoMapf * DEMN, GeoMapf * GRADX1, GeoMapf * GRADY1, GeoMapf * GRADX2, GeoMapf * GRADY2, GeoMapf * MASK, int r, int c, float limit_dh)
    {

        //accept all outside boundary pixels
        //4-sweep, first pixel to be found gets in

        if(!pcr::isMV(DEM->data[r][c]))
        {
                bool found = false;
                float mask = MASK->data[r][c];
                float z = DEMN->data[r][c];
                float z_x1 = z;
                float z_x2 = z;
                float z_y1 = z;
                float z_y2 = z;

                float zn = 0.0;
                float n_zn = 1.0;
                float g_x1 = 0;
                float g_y1 = 0;
                float g_x2 = 0;
                float g_y2 = 0;
                if(r > 0)
                {
                    if(!pcr::isMV(DEMN->data[r-1][c]))
                    {
                        float maskh = std::min(1.0f,std::max(mask,MASK->data[r-1][c]));

                        z_y1 =(maskh * GRADY2->data[r-1][c]) + DEMN->data[r-1][c];//
                        if(!found)
                        {
                            zn = z_y1;
                        }else{
                            zn = std::min(zn,z_y1);
                            n_zn += 1.0;
                        }
                        found  = true;
                    }
                }
                if(r < DEM->Rows() -1)
                {
                    if(!pcr::isMV(DEMN->data[r+1][c]))
                    {
                        float maskh = std::min(1.0f,std::max(mask,MASK->data[r+1][c]));
                        z_y2 = (maskh *GRADY1->data[r+1][c]) + DEMN->data[r+1][c];//
                        if(!found)
                        {
                            zn = z_y2;
                        }else{
                            zn = std::min(zn,z_y2);
                            n_zn += 1.0;
                        }
                        found  = true;
                    }
                }
                if(c > 0)
                {
                    if(!pcr::isMV(DEMN->data[r][c-1]))
                    {
                        float maskh = std::min(1.0f,std::max(mask,MASK->data[r][c-1]));
                        z_x1 =(maskh *GRADX2->data[r][c-1])+  DEMN->data[r][c-1];//
                        if(!found)
                        {
                            zn = z_x1;
                        }else{
                            zn = std::min(zn,z_x1);
                            n_zn += 1.0;
                        }
                        found  = true;
                    }
                }
                if(c < DEMN->Cols() -1)
                {
                    if(!pcr::isMV(DEMN->data[r][c+1]))
                    {
                        float maskh = std::min(1.0f,std::max(mask,MASK->data[r][c+1]));
                        z_x2 = (maskh *GRADX1->data[r][c+1]) + DEMN->data[r][c+1];//
                        if(!found)
                        {
                            zn = z_x2;
                        }else{
                            zn = std::min(zn,z_x2);
                            n_zn += 1.0;
                        }
                        found  = true;
                    }
                }

                zn = std::max(0.0f,zn);
                if(found)
                {
                    DEMN->data[r][c] = std::max(0.0f,zn);//std::min(max_h->data[r][c] + max_h_add,zn ));
                }
                if(Enforce_0->data[r][c] <1e-12f)
                {
                    DEMN->data[r][c] = 0.0;
                }


        }

        return 0.0;
    };



    float limit_dh = 0.0*min_slope * dx;

    int i = 0;
    while(i < iters)
    {
        i++;

        if(i%4 == 0)
        {

            for(int r = 0; r < DEM->data.nr_rows();r++)
            {
                for(int c = 0; c < DEM->data.nr_cols();c++)
                {
                    lambda(DEM, DEMN, GRADX1, GRADY1, GRADX2, GRADY2,Mask_Limit, r,c,limit_dh);
                }
            }
        }
         if(i%4 == 1)
        {
            for(int r = DEM->data.nr_rows()-1; r > -1 ;r--)
            {
                for(int c = DEM->data.nr_cols()-1; c > -1 ;c--)
                {
                    lambda(DEM, DEMN, GRADX1, GRADY1, GRADX2, GRADY2,Mask_Limit,r,c,limit_dh);
                }
            }
        }
         if(i%4 == 2)
        {
            for(int r = 0; r < DEM->data.nr_rows();r++)
            {
                for(int c = DEM->data.nr_cols()-1; c > -1 ;c--)
                {
                    lambda(DEM, DEMN,GRADX1, GRADY1, GRADX2, GRADY2,Mask_Limit, r,c,limit_dh);
                }
            }
        }
         if(i%4 == 3)
        {
            for(int r = DEM->data.nr_rows()-1; r > -1 ;r--)
            {
                for(int c = 0; c < DEM->data.nr_cols();c++)
                {
                    lambda(DEM, DEMN, GRADX1, GRADY1, GRADX2, GRADY2,Mask_Limit,r,c,limit_dh);
                }
            }
        }
    }




    return DEMN;

    delete GRADX1;
    delete GRADX2;
    delete GRADY1;
    delete GRADY2;

}


inline GeoMapf * SpreadMonotonicReconstructLimitSlope(GeoMapf * DEM, GeoMapf * MASK, float delta_max,int iter_max = 0)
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

    auto l = [&](int r,int c,int r2,int c2)
    {
        if(MASK->data[r][c] < 0.1f)
        {
            return DEM->data[r][c];
        }
        float demh;
        float valh = DEM->data[r][c];
        float deml = DEM->data[r2][c2];
        if(!pcr::isMV(map->data[r2][c2]))
        {
            deml = map->data[r2][c2];
            valh = (1.0-std::max(MASK->data[r][c],MASK->data[r2][c2])) *DEM->data[r][c]
                +(std::max(MASK->data[r][c],MASK->data[r2][c2]))*(map->data[r2][c2] + (DEM->data[r][c] - DEM->data[r2][c2]));
        }

        demh = std::min(deml + (10.0f - 9.0f*std::max(MASK->data[r][c],MASK->data[r2][c2]))*delta_max,std::max(deml + (float)std::max(0.0001,0.00002*(double)map->data[r][c]) ,valh));

        demh = std::max(DEM->data[r][c] - 25.0f,std::min(0.85f*demh + 0.15f * DEM->data[r][c],DEM->data[r][c]));
        return demh;
    };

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
                                float demh = l(r,c,r-1,c);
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

                                float demh = l(r,c,r,c-1);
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

                                float demh = l(r,c,r+1,c);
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

                                float demh = l(r,c,r,c+1);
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

                                    float demh = l(r,c,r-1,c);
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

                                    float demh = l(r,c,r,c+1);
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

                                    float demh = l(r,c,r+1,c);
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

                                    float demh = l(r,c,r,c-1);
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
inline GeoMapf * FillIterativeLaplace(GeoMapf * DEM,int iters_ui)
{
    GeoMapf * DEM2 = DEM->GetCopy();
    GeoMapf * DEM2N = DEM->GetCopy();

    for(int i = 0; i < iters_ui; i++)
    {
            for(int r = 0; r < DEM->nrRows(); r++)
            {
                for(int c = 0; c < DEM->nrCols(); c++)
                {
                    if(pcr::isMV(DEM->data[r][c]))
                    {
                        
                        float z = 0.0;//DEM2->data[r][c];
                        float zn = 0.0;
                        bool found = false;
                        if(r > 0)
                        {
                            if(!pcr::isMV(DEM2->data[r-1][c]))
                            {
                                found = true;
                                z += DEM2->data[r-1][c];
                                zn += 1.0;
                            }
                        }
                        if(r < DEM->Rows() -1)
                        {
                            if(!pcr::isMV(DEM2->data[r+1][c]))
                            {
                                found = true;
                                z += DEM2->data[r+1][c];
                                zn += 1.0;
                            }
                        }
                        if(c > 0)
                        {
                            if(!pcr::isMV(DEM2->data[r][c-1]))
                            {
                                found = true;
                                z += DEM2->data[r][c-1];
                                zn += 1.0;
                            }
                        }
                        if(c < DEM->Cols() -1)
                        {
                            if(!pcr::isMV(DEM2->data[r][c+1]))
                            {
                                found = true;
                                z += DEM2->data[r][c+1];
                                zn += 1.0;
                            }
                        }

                        if(zn > 0.0f){
                            float z_av = (z )/zn;
                            DEM2N->data[r][c] = z_av;
                        }
                    }
                }
            }

        for(int r = 0; r < DEM->nrRows(); r++)
        {
            for(int c = 0; c < DEM->nrCols(); c++)
            {
                DEM2->data[r][c] =DEM2N->data[r][c];
            }
        }

    }

    return DEM2;

}


inline GeoMapf * FillIterativeLaplaceGradientBiased(GeoMapf * DEM,GeoMapf * GUIDE, int iters_ui, float w)
{
    GeoMapf * DEM2 = DEM->GetCopy();
    GeoMapf * DEM2N = DEM->GetCopy();

    for(int i = 0; i < iters_ui; i++)
    {
            for(int r = 0; r < DEM->nrRows(); r++)
            {
                for(int c = 0; c < DEM->nrCols(); c++)
                {
                    if(pcr::isMV(DEM->data[r][c]))
                    {
                        float z_max = 1e31;
                        float z_min = -1e31;
                        float z = 0.00;//DEM2->data[r][c];
                        float zn = 0.00;
                        bool found = false;
                        if(r > 0)
                        {
                            if(!pcr::isMV(DEM2->data[r-1][c]) && !pcr::isMV(GUIDE->data[r][c]) && !pcr::isMV(GUIDE->data[r-1][c]) && !pcr::isMV(DEM2->data[r-1][c]))
                            {
                                found = true;
                                z += DEM2->data[r-1][c] + w*(GUIDE->data[r][c] - GUIDE->data[r-1][c]);
                                z_max = std::max(z_max,DEM2->data[r-1][c]);
                                z_min = std::min(z_min,DEM2->data[r-1][c]);
                                zn += 1.0;
                            }
                        }
                        if(r < DEM->Rows() -1)
                        {
                            if(!pcr::isMV(DEM2->data[r+1][c]) && !pcr::isMV(GUIDE->data[r][c]) && !pcr::isMV(GUIDE->data[r+1][c]) && !pcr::isMV(DEM2->data[r+1][c]))
                            {
                                found = true;
                                z += DEM2->data[r+1][c] + w*(GUIDE->data[r][c] - GUIDE->data[r+1][c]);
                                z_max = std::max(z_max,DEM2->data[r+1][c]);
                                z_min = std::min(z_min,DEM2->data[r+1][c]);
                                zn += 1.0;
                            }
                        }
                        if(c > 0)
                        {
                            if(!pcr::isMV(DEM2->data[r][c-1]) && !pcr::isMV(GUIDE->data[r][c]) && !pcr::isMV(GUIDE->data[r][c-1]) && !pcr::isMV(DEM2->data[r][c-1]))
                            {
                                found = true;
                                z += DEM2->data[r][c-1] + w*(GUIDE->data[r][c] - GUIDE->data[r][c-1]);
                                z_max = std::max(z_max,DEM2->data[r][c-1]);
                                z_min = std::min(z_min,DEM2->data[r][c-1]);
                                zn += 1.0;
                            }
                        }
                        if(c < DEM->Cols() -1)
                        {
                            if(!pcr::isMV(DEM2->data[r][c+1]) && !pcr::isMV(GUIDE->data[r][c]) && !pcr::isMV(GUIDE->data[r][c+1]) && !pcr::isMV(DEM2->data[r][c+1]))
                            {
                                found = true;
                                z += DEM2->data[r][c+1] + w*(GUIDE->data[r][c] - GUIDE->data[r][c+1]);
                                z_max = std::max(z_max,DEM2->data[r][c+1]);
                                z_min = std::min(z_min,DEM2->data[r][c+1]);
                                zn += 1.0;
                            }
                        }

                        if(found){
                            float z_av = (z )/zn;
                            DEM2N->data[r][c] = std::min(z_max,std::max(z_min,z_av));
                        }
                    }
                }
            }

        for(int r = 0; r < DEM->nrRows(); r++)
        {
            for(int c = 0; c < DEM->nrCols(); c++)
            {
                DEM2->data[r][c] =DEM2N->data[r][c];
            }
        }

    }

    return DEM2;

}


inline void EMSCRIPTEN_KEEPALIVE do_algo_dtmfilter(float * data_dem, float * ret, float * data_ch, float * data_bh, int w, int h, float dx, float sens_mult, int iters_ui)
{
    //still not fully happy with results, but its getting to be usefull.
    //can be aided from multi-sensor data merging

    //Works like this:

    //Edge detected by sudden slopes, that are deviating from regional slopes
    //Fill in areas within slope regions, but limit to maximum object size
    //For the objects, find the probably terrain around the edges (WindowMinimum)
    //Do a Laplacian operator solution (linear infilling of missing pixels)
    //Bias the laplacian solution by the windowAverage(...) of the terrain slopes to mimic the natural terrain propagation
    //underneath forests etc..
    //finally a little bit of blur filter to smoothen the artifacts.=

    //Note: some constants are scaled based on cellsize to make it work between 30m and 0.5m resolution
    //tested at 30, 20, 10, 5 and 0.5

    ////////////////////////
    /// initial input maps, dont delete at end
    ///////////////////////
    GeoMapf * DEM = new GeoMapf(data_dem,w,h,0.0,0.0, dx,- dx);
    GeoMapf * BH = new GeoMapf(data_bh,w,h,0.0,0.0, dx,- dx);
    GeoMapf * CH = new GeoMapf(data_ch,w,h,0.0,0.0, dx,- dx);

    sens_mult = sens_mult *5.0;

    //writeRaster(*DEM,"dem_before.tif");
    ////////////////////////
    /// Convolution and edge detection
    /// auto-scale based on grid cell size
    ///////////////////////

    //filter object prototype with h = 0.1*dx and angle tan(theta) = 0.3 radians
    GeoMapf * Average3 = WindowAverage(DEM,dx * 3.0,dx);
    GeoMapf * Average6 = WindowAverage(DEM,dx * 6.0,dx);

    float scale_minbuf = std::max(2.0f,6.0f/dx);//scale_minbuf =12 for dx = 0.5
    float scale_minbuf2 = std::max(2.0f,3.0f/dx);//scale_minbuf2 =6 for dx = 0.5
    float scale_minbuf3  = std::max(4.0f,10.0f/dx);//scale_minbuf2 =6 for dx = 0.5
    float scale_aveo = std::min(40.0,std::max(2.0,20.0 * 12.0/dx));

    //GeoMapf * Max6_O = WindowMaximum(DEM,dx * scale_minbuf3,dx);
    //GeoMapf * Average6_O = WindowAverage(Max6_O,dx * scale_aveo,dx);

    for(int r = 0; r < Average3->nrRows(); r++)
    {
        for(int c = 0; c < Average3->nrCols(); c++)
        {
            if(!pcr::isMV(DEM->data[r][c]))
            {
                Average3->data[r][c] = std::max(0.0f,DEM->data[r][c] - Average3->data[r][c]);
                Average6->data[r][c] = std::max(0.0f,DEM->data[r][c] - Average6->data[r][c]);
            }
        }
    }
    GeoMapf * Variance3 = WindowVariance(Average3,dx * 3.0,dx);
    GeoMapf * Variance6 = WindowVariance(Average6,dx * 6.0,dx);
    float mins = 3.0/dx;
    GeoMapf * Slopem = Slope(DEM, dx);
    GeoMapf * SlopemAv = WindowAverage(Slopem, dx * 6.0,dx);




    ////////////////////////
    /// Final edge weights
    ///////////////////////

    for(int r = 0; r < Average3->nrRows(); r++)
    {
        for(int c = 0; c < Average3->nrCols(); c++)
        {
            if(!pcr::isMV(DEM->data[r][c]))
            {
                float mult_data = 1.0;
                if(!pcr::isMV(BH->data[r][c]))
                {
                    mult_data *= std::max(1.0f,std::sqrt(BH->data[r][c]));
                }
                if(!pcr::isMV(CH->data[r][c]))
                {
                    mult_data *= std::max(1.0f,std::sqrt(CH->data[r][c]));
                }

                Average3->data[r][c] = std::max(0.0f,std::min(1.0f,sens_mult * 5.0f * mult_data * (Variance3->data[r][c] + 0.1f*Variance6->data[r][c]) - 0.1f));

                float minsh = mins;
                if(BH)
                {
                    if(!pcr::isMV(BH->data[r][c]))
                    {
                        float bhf = std::min(1.0f,std::max(0.0f,(BH->data[r][c] - 5.0f)/30));
                        minsh = minsh + 0.5 * dx * bhf*bhf;
                    }
                }
                Average3->data[r][c] = Average3->data[r][c]/std::pow(1.0 + 1.0 * dx * std::max(0.0f,SlopemAv->data[r][c]-minsh),5.0f);
            }
        }
    }

    //writeRaster(*BH,"BH.tif");
    //writeRaster(*CH,"CH.tif");
    //writeRaster(*Average3,"EdgeW.tif");

    ////////////////////////
    /// Do a sweep-accumulated version of this
    /// to get a object susceptibility
    /// more obstacles in the way means more certain
    ///////////////////////
    GeoMapf * Average3O = Average3->GetCopy();

    //this gets us the initial building/tree mask
    GeoMapf * DEMN2 = DTMFillSlopeMaskLimitedDiffused(DEM, Average3, dx,0.00,iters_ui);

    //writeRaster(*DEMN2,"maskb.tif");

    ////////////////////////
    /// Do object mask based on this
    ///////////////////////
    std::shared_ptr<GeoMapf> mask = std::shared_ptr<GeoMapf>(DEM->GetCopy());
    for(int r = 0; r < Average3->nrRows(); r++)
    {
        for(int c = 0; c < Average3->nrCols(); c++)
        {
            if(!pcr::isMV(DEM->data[r][c]))
            {
                Average3->data[r][c] = std::min(1.0f,std::max(Average3->data[r][c],DEMN2->data[r][c] > 1.0f? 1.0f:0.0f ));
                mask->data[r][c] = Average3O->data[r][c] > 0.5?1.0:0.0;
            }else
            {
                mask->data[r][c] = 0.0;
            }
        }
    }

    ////////////////////////
    /// also do a distance estimation from the source edge areas
    ///////////////////////

    std::shared_ptr<GeoMapf> dist = EikonalSolve(mask,dx,4);

    //writeRaster(*dist,"maskeikonal.tif");


    ////////////////////////
    /// Based on object size and distance to edge, remove those areas that are too big
    ///////////////////////
    for(int r = 0; r < Average3->nrRows(); r++)
    {
        for(int c = 0; c < Average3->nrCols(); c++)
        {
            if(!pcr::isMV(dist->data[r][c]))
            {

                float max_object_size = 150.0; //400m maximum size of object or patch of forest that is continuously filtered

                if(BH)
                {
                    if(!pcr::isMV(BH->data[r][c]))
                    {
                        max_object_size += std::max(0.0f,(BH->data[r][c]-5.0f) * 50.0f);
                    }
                }
                if(CH)
                {
                    if(!pcr::isMV(CH->data[r][c]))
                    {
                        max_object_size += std::max(0.0f,(CH->data[r][c]-2.0f) * 50.0f);
                    }
                }

                //if we are too far away from an edge of a filtered object the object is too big to be part of an object, but might be surrounded by a fence-like object
                //in this case, ignore these pixels


                float minsh = mins;
                if(BH)
                {
                    if(!pcr::isMV(BH->data[r][c]))
                    {
                        float bhf = std::min(1.0f,std::max(0.0f,(BH->data[r][c] - 5.0f)/30));
                        minsh = minsh + 0.5 * dx * bhf*bhf;
                    }
                }

                Average3->data[r][c] =Average3->data[r][c]*(1.0 -std::min(1.0,std::max(0.0, (dist->data[r][c] -max_object_size*0.75)/(max_object_size*0.25))));
                Average3->data[r][c] =Average3->data[r][c]/std::pow(1.0 + 1.0 * dx * std::max(0.0f,SlopemAv->data[r][c]-minsh),5.0f);
            }else
            {
                Average3->data[r][c] =0.0;
            }
        }
    }

    //writeRaster(*Average3,"maskeikonalpost.tif");

    ////////////////////////
    /// This is the key part, we sweep-integrate a data-fusione enhanced, limited abs-value min obstacle path integral over
    /// the landscape
    ///////////////////////
    GeoMapf * DEMN5 = DTMFillSlopeMaskLimitedDiffusedEnforce0(DEM, Average3 ,Average3, BH,0.5,nullptr, dx,0.00,iters_ui,sens_mult,false);

    GeoMapf* DEM_MaskB = DEM->GetCopy();
    //writeRaster(*DEMN5,"maskb2.tif");
    for(int r = 0; r < Average3->nrRows(); r++)
    {
        for(int c = 0; c < Average3->nrCols(); c++)
        {
            if(pcr::isMV(DEM->data[r][c]))
            {
                SlopemAv->data[r][c] = std::max(250.0f * (1.0f-SlopemAv->data[r][c]),dx * 5.0f);
            }else
            {
                if(Average3->data[r][c]< 0.05)
                {
                    pcr::setMV(DEM_MaskB->data[r][c]);
                }
            }
        }
    }

    GeoMapf * Min6 = WindowMinimumM(DEM_MaskB,SlopemAv ,dx);
    GeoMapf * Minregional = WindowAverage(Min6,std::max(dx * 5.0f,200.0f),dx);

    GeoMapf * DEMN4 = SpreadMonotonicReconstructLimitSlope(DEM,Average3, 0.5f * dx/5.0,25);

    //writeRaster(*DEMN4,"maskb3.tif");

    //writeRaster(*RegionSlopes,"RegionSlopes.tif");
    ////////////////////////
    /// Finally, we want to have a low-res WindowAverage(WindowMin()) to approximate terrain trends
    /// and apply these on top of the flat regions resulting of the sweep-integrated result below
    ///////////////////////
    GeoMapf * DEMN3 = DEM->GetCopy0();

    std::shared_ptr<GeoMapf> ZERO = DEM->GetCopySP0();
    std::shared_ptr<GeoMapf> BHT = DEM->GetCopySP0();
    std::shared_ptr<GeoMapf> MASKSP = DEM->GetCopySP0();
    GeoMapf * Average33 = WindowAverage(Average3,dx * 3.0,dx);
    for(int r = 0; r < Average3->nrRows(); r++)
    {
        for(int c = 0; c < Average3->nrCols(); c++)
        {
            if(!pcr::isMV(DEM->data[r][c]))
            {
                float w_bh2 =std::min(1.0f,2.0f * std::max(0.0f,Average33->data[r][c] - 0.5f));

                float bh2 = std::max(0.0f,DEM->data[r][c] -DEMN4->data[r][c]);
                float bh_max = std::max(w_bh2 * bh2,DEMN5->data[r][c]);

                if(BH)
                {
                    if(!pcr::isMV(BH->data[r][c]))
                    {
                        float bhf = std::min(1.0f,std::max(0.0f,(BH->data[r][c] - 5.0f)/30));

                        bh_max = bh_max * (1.0f-bhf*bhf);
                    }
                }
                if(bh_max < 0.1)
                {
                    MASKSP->data[r][c] = 1.0;
                }

                BHT->data[r][c] = bh_max;//std::min(DEM->data[r][c],DEM->data[r][c] -bh_max);
                DEMN2->data[r][c] = 0.0;
            }
        }
    }

    //spread to get accumulated filter influence
    //then merge in the low-res terrain approximation, but only if its higher than the filter we did
    std::shared_ptr<GeoMapf> spread_bh = MapSpreadM(MASKSP,ZERO,BHT);
    for(int r = 0; r < Average3->nrRows(); r++)
    {
        for(int c = 0; c < Average3->nrCols(); c++)
        {
            if(!pcr::isMV(DEM->data[r][c]))
            {

                float w_bh2 =std::min(1.0f,2.0f * std::max(0.0f,Average33->data[r][c] - 0.5f));

                float bh2 = std::max(0.0f,DEM->data[r][c] -DEMN4->data[r][c]);
                float bh_max = std::max(w_bh2 * bh2,DEMN5->data[r][c]);


                float w = std::exp(-spread_bh->data[r][c]/(100.0f * dx));
                float dem_n = std::min(DEM->data[r][c],DEM->data[r][c] - bh_max);

                BHT->data[r][c] = w;

                DEMN3->data[r][c] =std::min(DEM->data[r][c],std::max(dem_n,w * dem_n + (1.0f - w) * Minregional->data[r][c]));
            }
        }
    }

    //writeRaster(*(spread_bh.get()),"filtereffort.tif");
    //writeRaster(*BHT,"w_interpterrain.tif");
    //test.tif = exp(-Spread(dif.tif << 0.1,dif.tif*0.0,dif.tif)/2000)
    //test.tif = dem_filter.tif * test.tif + (1.0-test.tif) * WindowAverage(WindowMinimum(dem_nofilter.tif,100),200)

    /*
    for(int r = 0; r < Average3->nrRows(); r++)
    {
        for(int c = 0; c < Average3->nrCols(); c++)
        {
            DEMN2->data[r][c] = DEMN3->data[r][c];
            DEMN->data[r][c] = DEMN3->data[r][c];
        }
    }


    for(int i = 0; i < 5; i++)
    {
        for(int r = 0; r < Average3->nrRows(); r++)
            {
                for(int c = 0; c < Average3->nrCols(); c++)
                {
                    DEMN2->data[r][c] = DEMN->data[r][c];
                }
            }

        for(int r = 0; r < Average3->nrRows(); r++)
            {
                for(int c = 0; c < Average3->nrCols(); c++)
                {
                    if(!pcr::isMV(DEM->data[r][c]))
                    {
                        float z = DEMN2->data[r][c];

                        float z_x1 = z;
                        float z_x2 = z;
                        float z_y1 = z;
                        float z_y2 = z;

                        if(r > 0)
                        {
                            if(!pcr::isMV(DEMN2->data[r-1][c]))
                            {
                                z_y1 = DEMN2->data[r-1][c] + 0.25*(RegionSlopes->data[r][c] - RegionSlopes->data[r-1][c]);
                            }
                        }
                        if(r < DEMN2->Rows() -1)
                        {
                            if(!pcr::isMV(DEMN2->data[r+1][c]))
                            {
                                z_y2 = DEMN2->data[r+1][c] + 0.25*(RegionSlopes->data[r][c] - RegionSlopes->data[r+1][c]);
                            }
                        }
                        if(c > 0)
                        {
                            if(!pcr::isMV(DEMN2->data[r][c-1]))
                            {
                                z_x1 = DEMN2->data[r][c-1] + 0.25*(RegionSlopes->data[r][c] - RegionSlopes->data[r][c-1]);
                            }
                        }
                        if(c < DEMN2->Cols() -1)
                        {
                            if(!pcr::isMV(DEMN2->data[r][c+1]))
                            {
                                z_x2 = DEMN2->data[r][c+1] + 0.25*(RegionSlopes->data[r][c] - RegionSlopes->data[r][c+1]);
                            }
                        }

                        if(Average33->data[r][c] > 0.0f){
                            float z_av = (z + z_y1 + z_y2 + z_x1 + z_x2)/5.0f;
                            float w = 0.5;
                            DEMN->data[r][c] = std::min(DEM->data[r][c],w * DEMN2->data[r][c] + (1.0f-w) * z_av);
                        }
                    }
                }
            }
    }*/


    //writeRaster(*DEM,"demdtmprefinal.tif");
    //writeRaster(*DEMN3,"demdtmfinal.tif");

    //set hte output
    for(int r = 0; r < Average3->nrRows(); r++)
    {
        for(int c = 0; c < Average3->nrCols(); c++)
        {

            int index = r* Average3->Cols() + c;

            if(!pcr::isMV(DEM->data[r][c]))
            {
                ret[index] = std::min(DEM->data[r][c],DEMN3->data[r][c]);

            }else{
                pcr::setMV(ret[index]);

            }
        }
    }

    delete Average3;
    delete Average6;
    //delete Max6_O;
    //delete Average6_O;
    //delete Min6;
    delete DEMN5;
    delete DEM_MaskB;
    delete Variance3;
    delete Variance6;
    delete Slopem;
    delete SlopemAv;
    //delete Minregional;
    //delete RegionSlopes;

    delete Average3O;
    delete DEMN2;
    //delete DEMN;
    delete DEMN3;
    delete DEMN4;
    delete Average33;


}

}
