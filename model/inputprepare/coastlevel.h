#ifndef FF_COASTLEVEL_H
#define FF_COASTLEVEL_H

/*
 * The level of the sea at the coast of an area for a return period: the tide and the storm surge of the global coastal
 * data of FastFlood (dataset COAST), with the sea level rise of a climate scenario. Used by the flood model (-d_ocean,
 * FFPrepWorkerOcean) and by the forms of FastHazard (the value of a return period for a sea level field).
 */

#include "datasource.h"
#include "sealevel.h"
#include "../../math/spline.h"
#include "../../web/glbdownload.h"
#include "../../util/listhelpers.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

struct FFCoastLevel
{
    double level = 0.0;   // the sea level of the return period (m): tide, surge and sea level rise
    double tide = 0.0;    // the tide of a year (m)
    double slr = 0.0;     // the sea level rise of the climate scenario (m)
};

// climate: empty, or the scenario (ssp245), the year and the quantile of the sea level rise; the surge then comes from the
// climate layers of the data
inline bool FFCoastLevelOf(const std::shared_ptr<GeoMapf> & ref, double return_period, const std::string & token, const std::string & customurl,
                           const std::string & clim_scenario, double clim_year, const std::string & clim_quantile, FFCoastLevel & out, std::string & err)
{
    out = FFCoastLevel();
    const bool climate = !clim_scenario.empty();
    std::vector<GeoMapf *> coastdata = FFFetchGlobalTiledAlt("COAST",20,ref.get(),token,1.0,customurl);
    size_t n_coast = climate? 18 : 10;
    if(coastdata.size() < n_coast || AnyNullPtr(coastdata))
    {
        Safe_Delete_MapVector(coastdata);
        err = "the coastal data (tide and storm surge) could not be downloaded";
        return false;
    }
    size_t climi = climate? 8 : 0;
    double tide_1 = GetGlobalWGSTiledMapAverage(coastdata[0],ref);
    double tide_10 = GetGlobalWGSTiledMapAverage(coastdata[1],ref);
    std::vector<double> y;
    for(size_t k = 0; k < 8; k++) y.push_back(GetGlobalWGSTiledMapAverage(coastdata[2 + k + climi],ref));
    Safe_Delete_MapVector(coastdata);
    const double surge_50 = y[5], surge_100 = y[7];
    std::vector<double> x = {1.0,2.0,5.0,10.0,25.0,50.0,75.0,100.0};
    spline s(x,y);

    std::vector<double> x2 = {1.0,50.0,100.0};
    std::vector<double> y2 = {tide_1, tide_1 + 0.75 * (tide_10-tide_1), tide_10};
    spline s2(x2,y2);

    // the surge data go up to 100 years: above that the surge grows linearly with the log of the return period, with
    // the slope between 50 and 100 years, instead of extrapolating the spline; the tide part stays at its 100 year value
    double rp = std::max(1.0,return_period);
    double surge_rp = s(std::min(100.0,rp));
    if(rp > 100.0)
    {
        double slope = std::max(0.0,(surge_100 - surge_50)/std::log(2.0));
        surge_rp = surge_100 + slope * std::log(rp/100.0);
    }
    out.level = s2(std::min(100.0,rp)) + surge_rp;
    out.tide = tide_1;
    if(climate)
    {
        out.slr = InterpolateSeaLevelRise(clim_scenario,clim_year,clim_quantile);
        out.level += out.slr;
    }
    return true;
}

#endif // FF_COASTLEVEL_H
