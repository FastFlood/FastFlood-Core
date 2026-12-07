#ifndef FF_INPUTHELPERS_H
#define FF_INPUTHELPERS_H

#include <string>
#include <cmath>
#include <memory>
#include <algorithm>
#include "map/map.h"
#include "../../geospatial/shape/shapefile.h"
#include "../../util/textnumber.h"

/*
 * Small generic steps of model input preparation: domain size and cell size estimates, choices of dataset resolution and
 * event duration, and the use of attributes in user vector input.
 */

//cell size in meters, for geographic rasters estimated from the cell size in degrees at the mean latitude
inline double FFApproxCellSizeMeters(GeoMapf * m)
{
    double est_dx = m->CellSizeXApproximateMeters();
    if(est_dx < 0.5)
    {
        float ymin = m->North();
        float ymax = m->North() + (((float)m->Rows()) * m->cellSizeY());
        est_dx = std::fabs(m->cellSizeX()) * 111321.0 * std::cos(0.5 * (ymin + ymax) * 3.141592653589793 / 180.0);
    }
    return est_dx;
}

//typical size (square root of the area) of the domain in km, from the elevation model if there is one, otherwise from the bounding box (100 km if that fails)
inline double FFDomainSizeKm(GeoMapf * dem, double ulx, double uly, double brx, double bry)
{
    double kmeters_size;
    if(dem)
    {
        double dx_m = FFApproxCellSizeMeters(dem);
        double width_km = (dem->nrCols() * dx_m) / 1000.0;
        double height_km = (dem->nrRows() * dx_m) / 1000.0;
        kmeters_size = std::sqrt(width_km * height_km);
    }else
    {
        try
        {
            kmeters_size = std::sqrt(GetDomainSizeKMetersSquare(ulx, uly, brx, bry));
        }catch(...)
        {
            kmeters_size = 100;
        }
    }
    return kmeters_size;
}

/*
 * @brief
 * Elevation model resolution for a domain of kmeters_size km: the coarsest resolution of 300, 150, 80, 40, 20, 10 and 5 m
 * for which the domain is larger than 128, 64, 32, 16, 8, 4 or 2 times factor km. Smaller domains keep the given resolution.
 */
inline void FFSelectDemResolution(double kmeters_size, double factor, std::string &resolution, float &resolution_size)
{
    if(kmeters_size > 128.0 * factor)
    {
        resolution = "300m";
        resolution_size = 300;
    }else if(kmeters_size > 64.0 * factor)
    {
        resolution = "150m";
        resolution_size = 150;
    }else if(kmeters_size > 32.0 * factor)
    {
        resolution = "80m";
        resolution_size = 80;
    } else if(kmeters_size > 16.0 * factor)
    {
        resolution = "40m";
        resolution_size = 40;
    }else if(kmeters_size > 8.0 * factor)
    {
        resolution = "20m";
        resolution_size = 20;
    }else if(kmeters_size > 4.0 * factor)
    {
        resolution = "10m";
        resolution_size = 10;
    }else if(kmeters_size > 2.0 * factor)
    {
        resolution = "5m";
        resolution_size = 5;
    }
}

//resolution size in meters from a resolution string such as "20m" (unchanged when it can not be read)
inline void FFResolutionSizeFromString(const std::string &resolution, float &resolution_size)
{
    float v = 0.0f;
    if(TryParseNumber(resolution,v) && v > 0.0f)
    {
        resolution_size = v;
    }
}

//design storm duration (hours) and design spatial scale duration (days) for an event duration in days
inline void FFDesignStormDurationFromDays(double duration, std::string &duration_arg, std::string &duration_arg2)
{
    if(duration > 14)
    {
        duration_arg = "240";
        duration_arg2 = "14";
    }else if(duration > 7)
    {
        duration_arg = "120";
        duration_arg2 = "7";
    }else if(duration > 3)
    {
        duration_arg = "72";
        duration_arg2 = "3";
    }else if(duration > 1)
    {
        duration_arg = "24";
        duration_arg2 = "1";
    }else if(duration > 0.5)
    {
        duration_arg = "12";
        duration_arg2 = "1";
    }else if(duration > 0.25)
    {
        duration_arg = "6";
        duration_arg2 = "1";
    }else if(duration > 0.1)
    {
        duration_arg = "3";
        duration_arg2 = "1";
    }else
    {
        duration_arg = "1";
        duration_arg2 = "1";
    }
}

//the same, for a requested duration in hours
inline void FFDesignStormDurationFromHours(int durh, std::string &duration_arg, std::string &duration_arg2)
{
    if(durh > 160)
    {
        duration_arg = "240";
        duration_arg2 = "14";
    }else if(durh > 90)
    {
        duration_arg = "120";
        duration_arg2 = "7";
    }else if(durh > 45)
    {
        duration_arg = "72";
        duration_arg2 = "3";
    }else if(durh > 18)
    {
        duration_arg = "24";
        duration_arg2 = "1";
    }else if(durh > 9)
    {
        duration_arg = "12";
        duration_arg2 = "1";
    }else if(durh> 4)
    {
        duration_arg = "6";
        duration_arg2 = "1";
    }else if(durh > 2)
    {
        duration_arg = "3";
        duration_arg2 = "1";
    }else
    {
        duration_arg = "1";
        duration_arg2 = "1";
    }
}

//design snowmelt duration (hours, minimum one day) and scale duration (days) for an event duration in days
inline void FFDesignSnowDurationFromDays(double duration, std::string &duration_arg, std::string &duration_arg2)
{
    if(duration > 14)
    {
        duration_arg = "240";
        duration_arg2 = "14";
    }else if(duration > 7)
    {
        duration_arg = "120";
        duration_arg2 = "7";
    }else if(duration > 3)
    {
        duration_arg = "72";
        duration_arg2 = "3";
    }else
    {
        duration_arg = "24";
        duration_arg2 = "1";
    }
}

//the same, for a requested duration in hours
inline void FFDesignSnowDurationFromHours(int durh, std::string &duration_arg, std::string &duration_arg2)
{
    if (durh > 150) {
        duration_arg = "240";
        duration_arg2 = "14";
    }else if (durh > 90)
    {
        duration_arg = "120";
        duration_arg2 = "7";
    }else if(durh > 45)
    {
        duration_arg = "72";
        duration_arg2 = "3";
    }else
    {
        duration_arg = "24";
        duration_arg2 = "1";
    }
}

//the features with attribute name, or when there are none, with attribute alias
inline std::shared_ptr<ShapeFile> FFGetFeaturesWithAttributeAlias(ShapeFile * s, const std::string &name, const std::string &alias, bool skipzeros = false)
{
    std::shared_ptr<ShapeFile> items = GetValidFeaturesWithAttribute(s,name,skipzeros);
    if(items->GetFeatureCount() == 0) items = GetValidFeaturesWithAttribute(s,alias,skipzeros);
    return items;
}

//true if there are features
inline bool FFHasFeatures(const std::shared_ptr<ShapeFile> &items)
{
    return items && items->GetFeatureCount() > 0;
}

//burn the attribute name (or alias, when the first layer does not have name) of the features into a raster, add or replace values
inline void FFRasterizeAttributeAlias(GeoMapf * m, ShapeFile * items, const std::string &name, const std::string &alias, bool add)
{
    std::string att = items->GetLayer(0)->GetAttributeIndex(name) >= 0 ? name : alias;
    Rasterize(m, items, att, false, 0.0, false, false, add);
}

//set all values that are not normal numbers (also zero) to missing value
inline void FFSetNonNormalToMV(GeoMapf * m)
{
    for(int r = 0; r < m->nrRows();r++)
    {
        for(int c = 0; c < m->nrCols();c++)
        {
            if(!std::isnormal(m->data[r][c]))
            {
                pcr::setMV(m->data[r][c]);
            }
        }
    }
}

/*
 * @brief
 * Rainfall in one time step from accumulated rainfall: (acc - acc_prev) * unit, at least 0 (for example unit 1000 for
 * accumulations in m to rainfall in mm). Without a previous map (the first time step) the rainfall is 0. Missing values
 * count as no rainfall.
 */
inline std::shared_ptr<GeoMapf> FFRainIncrementMap(std::shared_ptr<GeoMapf> acc, std::shared_ptr<GeoMapf> acc_prev, double unit)
{
    std::shared_ptr<GeoMapf> incr = acc->GetCopySP0();
    for(int r = 0; r < incr->nrRows(); r++)
    {
        for(int c = 0; c < incr->nrCols(); c++)
        {
            float v = 0.0;
            if(acc_prev && r < acc_prev->nrRows() && c < acc_prev->nrCols())
            {
                float a1 = acc->data[r][c];
                float a0 = acc_prev->data[r][c];
                if(!pcr::isMV(a1) && !pcr::isMV(a0) && std::isfinite(a1) && std::isfinite(a0))
                {
                    v = std::max(0.0,(a1 - a0) * unit);
                }
            }
            incr->data[r][c] = v;
        }
    }
    return incr;
}

#endif // FF_INPUTHELPERS_H
