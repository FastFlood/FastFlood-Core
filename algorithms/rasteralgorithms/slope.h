#ifndef SLOPE_H
#define SLOPE_H
#include "../geospatial/map/map.h"

extern "C"
{
    
inline GeoMapf * SlopeFlow(GeoMapf * dem)
{
    float dx = dem->cellSizeX();

    GeoMapf * DEM = dem;
    GeoMapf * ret = dem->GetCopy0();
    #pragma omp parallel for collapse(2)
    for (int r = 0; r < dem->nrRows(); r++) {
        for (int c = 0; c < dem->nrCols(); c++) {
            if(!pcr::isMV(dem->data[r][c]))
            {
               float  dem =DEM->data[r][c];
                float dem_xl = dem;
                float dem_xr = dem;
                float dem_yl = dem;
                float dem_yr = dem;

                //slope
                if(c > 0)
                {
                    dem_xl = pcr::isMV(DEM->data[r][c-1])?dem:DEM->data[r][c-1];
                }else {
                    dem_xl = dem;
                }
                if(c < DEM->nrCols()-1)
                {
                    dem_xr = pcr::isMV(DEM->data[r][c+1])?dem:DEM->data[r][c+1];
                }else {
                    dem_xr = dem;
                }
                if(r > 0)
                {
                    dem_yl = pcr::isMV(DEM->data[r-1][c])?dem:DEM->data[r-1][c];
                }else {
                    dem_yl = dem;
                }
                if(r < DEM->nrRows()-1)
                {
                    dem_yr = pcr::isMV(DEM->data[r+1][c])?dem:DEM->data[r+1][c];
                }else {
                    dem_yr = dem;
                }

                float minx =std::min(std::min(dem,dem_xl),dem_xr);
                float miny =std::min(std::min(dem,dem_yl),dem_yr);

                float sx = (minx - dem)/dx;
                float sy = (miny - dem)/dx;

                ret->data[r][c] = std::sqrt(sx*sx + sy*sy);

            }else
            {
                pcr::setMV(ret->data[r][c]);
            }
        }
    }

    return ret;

}

}
#endif
