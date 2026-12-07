#ifndef RASTERREDUCE_H
#define RASTERREDUCE_H



#include <algorithm>
#include "../geospatial/map/map.h"


inline GeoMapf * MapTotal(GeoMapf * Other)
{
    MaskedRaster<float> raster_data(Other->data.nr_rows(), Other->data.nr_cols(), Other->data.north(), Other->data.west(), Other->data.cell_size(),Other->data.cell_sizeY());
    GeoMapf *map = new GeoMapf(std::move(raster_data),Other->projectionstring(),"");

    double total = 0.0;


    #pragma omp parallel for collapse(2) reduction(+:total)
    for(int r = 0; r < Other->data.nr_rows();r++)
    {
        for(int c = 0; c < Other->data.nr_cols();c++)
        {
            if(pcr::isMV(Other->data[r][c]))
            {
            }else
            {
                total += Other->data[r][c];

            }
        }
    }


    #pragma omp parallel for collapse(2)
    for(int r = 0; r < Other->data.nr_rows();r++)
    {
        for(int c = 0; c < Other->data.nr_cols();c++)
        {
            if(pcr::isMV(Other->data[r][c]))
            {
                pcr::setMV(map->data[r][c]);
            }else
            {
                map->data[r][c] = total;
            }
        }
    }

    return map;

}

inline float MapTotalRed(GeoMapf * Other)
{

    double total = 0.0;


    #pragma omp parallel for collapse(2) reduction(+:total)
    for(int r = 0; r < Other->data.nr_rows();r++)
    {
        for(int c = 0; c < Other->data.nr_cols();c++)
        {
            if(pcr::isMV(Other->data[r][c]))
            {
            }else
            {
                total += Other->data[r][c];

            }
        }
    }

   return total;

}

inline GeoMapf * MapAverage(GeoMapf * Other)
{

    MaskedRaster<float> raster_data(Other->data.nr_rows(), Other->data.nr_cols(), Other->data.north(), Other->data.west(), Other->data.cell_size(),Other->data.cell_sizeY());
    GeoMapf *map = new GeoMapf(std::move(raster_data),Other->projectionstring(),"");

    double total = 0.0;
    double n = 0.0;


    #pragma omp parallel for collapse(2) reduction(+:total,n)
    for(int r = 0; r < Other->data.nr_rows();r++)
    {
        for(int c = 0; c < Other->data.nr_cols();c++)
        {
            if(pcr::isMV(Other->data[r][c]))
            {
            }else
            {
                total += Other->data[r][c];
                n = n+ 1.0;

            }
        }
    }
    if(n > 0)
    {
        total = total/n;
    }



    #pragma omp parallel for collapse(2)
    for(int r = 0; r < Other->data.nr_rows();r++)
    {
        for(int c = 0; c < Other->data.nr_cols();c++)
        {
            if(pcr::isMV(Other->data[r][c]))
            {
                pcr::setMV(map->data[r][c]);
            }else
            {
                map->data[r][c] = total;
            }
        }
    }


   return map;
}
inline float MapAverageRedRP(GeoMapf* Other)
{

    double total = 0.0;
    double n = 0.0;


    #pragma omp parallel for collapse(2) reduction(+:total,n)
    for(int r = 0; r < Other->data.nr_rows();r++)
    {
        for(int c = 0; c < Other->data.nr_cols();c++)
        {
            if(pcr::isMV(Other->data[r][c]))
            {
            }else
            {
                total += Other->data[r][c];
                n = n+ 1.0;

            }
        }
    }
    if(n > 0)
    {
        total = total/n;
    }

   return total;

}

inline float MapAverageRed(std::shared_ptr<GeoMapf> Other)
{
    return MapAverageRedRP(Other.get());

}

inline GeoMapf * MapMaximum(GeoMapf * Other)
{
    MaskedRaster<float> raster_data(Other->data.nr_rows(), Other->data.nr_cols(), Other->data.north(), Other->data.west(), Other->data.cell_size(),Other->data.cell_sizeY());
    GeoMapf *map = new GeoMapf(std::move(raster_data),Other->projectionstring(),"");

    float maxv = -1e31;
    double n = 0.0;
    bool found = false;

    #pragma omp parallel for collapse(2) shared(found) reduction(max:maxv)
    for(int r = 0; r < Other->data.nr_rows();r++)
    {
        for(int c = 0; c < Other->data.nr_cols();c++)
        {
            if(pcr::isMV(Other->data[r][c]))
            {
            }else
            {
                maxv = std::max(maxv,Other->data[r][c]);
                found = true;

            }
        }
    }

    if(found)
    {

    }else {
        pcr::setMV(maxv);
    }

    for(int r = 0; r < Other->data.nr_rows();r++)
    {
        for(int c = 0; c < Other->data.nr_cols();c++)
        {
            if(pcr::isMV(Other->data[r][c]))
            {
                pcr::setMV(map->data[r][c]);
            }else
            {
                map->data[r][c] = maxv;
            }
        }
    }

    return map;
}

inline float MapMaximumRed(GeoMapf * Other)
{
    float maxv = -1e31;
    double n = 0.0;
    bool found = false;

    #pragma omp parallel for collapse(2) shared(found) reduction(max:maxv)
    for(int r = 0; r < Other->data.nr_rows();r++)
    {
        for(int c = 0; c < Other->data.nr_cols();c++)
        {
            if(pcr::isMV(Other->data[r][c]))
            {
            }else
            {
                maxv = std::max(maxv,Other->data[r][c]);
                found = true;

            }
        }
    }

    if(found)
    {
        return maxv;
    }else {
        return maxv;
    }

}

inline GeoMapf * MapMinimum(GeoMapf * Other)
{

    MaskedRaster<float> raster_data(Other->data.nr_rows(), Other->data.nr_cols(), Other->data.north(), Other->data.west(), Other->data.cell_size(),Other->data.cell_sizeY());
    GeoMapf *map = new GeoMapf(std::move(raster_data),Other->projectionstring(),"");

    float minv = 1e31;
    double n = 0.0;
    bool found = false;


    #pragma omp parallel for shared(found) collapse(2) reduction(min:minv)
    for(int r = 0; r < Other->data.nr_rows();r++)
    {
        for(int c = 0; c < Other->data.nr_cols();c++)
        {
            if(pcr::isMV(Other->data[r][c]))
            {
            }else
            {
                minv = std::min(minv,Other->data[r][c]);
                found = true;

            }
        }
    }

    if(found)
    {

    }else {
        pcr::setMV(minv);
    }

    #pragma omp parallel for collapse(2)
    for(int r = 0; r < Other->data.nr_rows();r++)
    {
        for(int c = 0; c < Other->data.nr_cols();c++)
        {
            if(pcr::isMV(Other->data[r][c]))
            {
                pcr::setMV(map->data[r][c]);
            }else
            {
                map->data[r][c] = minv;
            }
        }
    }

    return map;
}

inline float MapMinimumRed(GeoMapf * Other)
{
    float minv = 1e31;
    double n = 0.0;
    bool found = false;

    #pragma omp parallel for shared(found) collapse(2) reduction(min:minv)
    for(int r = 0; r < Other->data.nr_rows();r++)
    {
        for(int c = 0; c < Other->data.nr_cols();c++)
        {
            if(pcr::isMV(Other->data[r][c]))
            {
            }else
            {
                minv = std::min(minv,Other->data[r][c]);
                found = true;

            }
        }
    }

    if(found)
    {
        return minv;
    }else {
        return minv;
    }


}


#endif // RASTERREDUCE_H
