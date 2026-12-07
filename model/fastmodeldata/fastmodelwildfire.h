#ifndef FASTMODELWILDFIRE_H
#define FASTMODELWILDFIRE_H

// FastWildfire: the quantiles of temperature and wind (ERA5-Land) of the weather of fires.
// The data of the model, shared by its command lines, the tools of the application and scripts
// (fhmodeldatatools.h) and Python; moved here from the command line (app/fwf_cli/fwfinputprepare.h).

#include <string>
#include <vector>
#include <memory>
#include <algorithm>
#include <cmath>
#include <cctype>
#include <iostream>
#include <cstdio>
#include <filesystem>
#include "../../algorithms/rasteralgorithms/derivatives.h"
#include "../../io/iogdal.h"
#include "../../geospatial/map/map.h"
#include "../../geospatial/map/algorithms.h"
#include "../../geospatial/shape/shapefile.h"
#include "../../web/cogtif/cogtif.h"
#include "../../common/fferror.h"
#include "../../common/defines.h"
#include "../../common/globalffdataconstants.h"
#include "../../algorithms/rasteralgorithms/distancefield.h"
#include "../../algorithms/rasteralgorithms/datafill.h"
#include "fastmodelclimate.h"
#include "../fastwildfire/fastwildfire.h"

namespace FWFPrep
{

inline std::string GetWindSectorPrefix(int sector_idx)
{
    if (sector_idx >= 0 && sector_idx < 12)
    {
        int d0 = sector_idx * 30;
        int d1 = (sector_idx + 1) * 30;
        char buf[64];
        snprintf(buf, sizeof(buf), "corr_dir_%03d_%03d_", d0, d1);
        return std::string(buf);
    }
    return "corr_omnidirectional_";
}

inline std::string GetWindSectorName(int sector_idx)
{
    if (sector_idx >= 0 && sector_idx < 12)
    {
        int d0 = sector_idx * 30;
        int d1 = (sector_idx + 1) * 30;
        char buf[64];
        snprintf(buf, sizeof(buf), "dir_%03d_%03d", d0, d1);
        return std::string(buf);
    }
    return "omnidirectional";
}

// Fetch ERA5-Land GEV Temperature rasters and compute quantiles for return periods R_ext and R_comp
bool FetchERA5LTemperatureQuantiles(
    const std::shared_ptr<GeoMapf>& ref_dem,
    double r_ext,
    double r_comp,
    const std::string& token,
    const std::string& customurl,
    std::shared_ptr<GeoMapf>& out_t_ext,
    std::shared_ptr<GeoMapf>& out_t_comp);

// Fetch ERA5-Land GEV 10m Wind Speed for sector k and compute quantiles (in km/h)
bool FetchERA5LWindQuantilesForSector(
    const std::shared_ptr<GeoMapf>& ref_dem,
    int sector_idx,
    double r_ext,
    double r_comp,
    const std::string& token,
    const std::string& customurl,
    std::shared_ptr<GeoMapf>& out_w_ext,
    std::shared_ptr<GeoMapf>& out_w_comp);

} // namespace FWFPrep

#endif // FASTMODELWILDFIRE_H
