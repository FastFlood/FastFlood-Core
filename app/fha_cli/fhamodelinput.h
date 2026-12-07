//
// Created for FastHail CLI
//

#ifndef FHAMODELINPUT_H
#define FHAMODELINPUT_H

#include <memory>
#include <optional>
#include <string>

#include "../common/defines.h"
#include "cl/clargparser.h"
#include "map/map.h"

struct FHAInputs
{
    // Input rasters
    std::shared_ptr<GeoMapf> DEM = nullptr;                 // Digital Elevation Model (bare ground) [m]
    std::shared_ptr<GeoMapf> BH = nullptr;                  // Building Height [m]
    std::shared_ptr<GeoMapf> CH = nullptr;                  // Canopy / Forest Height [m]
    std::shared_ptr<GeoMapf> LU = nullptr;                  // Land Use (ESA WorldCover)
    std::shared_ptr<GeoMapf> HAIL_SIZE = nullptr;           // Meteorological GEV Hailstone Diameter [cm]
    std::shared_ptr<GeoMapf> WIND = nullptr;                // Storm Wind Speed at 10m [m/s] (default 2-year RP)
    std::shared_ptr<GeoMapf> ADAPT_PROT = nullptr;          // Roof/Adaptation protection factor [0.0 - 1.0]
    std::shared_ptr<GeoMapf> ADAPT_THRESH_J = nullptr;      // Roof impact resistance threshold [J] (UL 2218 Class 1-4)
    std::shared_ptr<GeoMapf> CLIM_RELCHANGE_SIZE = nullptr; // Climate change relative change ratio for hail size
    std::shared_ptr<GeoMapf> CLIM_RELCHANGE_OCC = nullptr;  // Climate change relative change ratio for >=5cm hail occurrence
    std::shared_ptr<GeoMapf> AEP = nullptr;                 // Annual Exceedance Probability for threshold size
    std::shared_ptr<GeoMapf> EVENT_RATE = nullptr;          // Mean Annual Event Rate [events/yr] for threshold size

    // Climate change scenario settings
    bool has_clim_scenario = false;
    std::string auto_climate_scenario = "";
    std::string auto_climate_period = "2080";
    std::string auto_climate_quantile = "50";

    // Model parameters
    double return_period = 50.0;            // Hail size return period [years] (default 50 yr)
    double wind_return_period = 2.0;        // Co-occurring storm wind return period [years] (default 2 yr)
    double wind_speed_v10 = 14.0;           // Reference 10m storm wind velocity fallback [m/s]
    float canopy_interception = 0.65f;      // Max tree canopy hail interception factor [0.0 - 1.0]
    double threshold_cm = 5.0;              // Hail diameter threshold [cm] for AEP / Event Rate (2,3,4,5,6,7,8,10)
    bool use_direct_rp = false;             // Prefer Direct Poisson-Mixture band (Band 2) over GEV (Band 1)
    double latitude = 0.0;                  // Domain central latitude [deg]
    double longitude = 0.0;                 // Domain central longitude [deg]

    // Output rasters
    std::shared_ptr<GeoMapf> fha_ret_SIZE_EFF = nullptr;          // Effective hailstone diameter [cm] (wind + protection adjusted)
    std::shared_ptr<GeoMapf> fha_ret_SIZE_RAW = nullptr;          // Meteorological GEV hailstone diameter [cm]
    std::shared_ptr<GeoMapf> fha_ret_KE = nullptr;                // Protected single-stone kinetic impact energy [J]
    std::shared_ptr<GeoMapf> fha_ret_KE_RAW = nullptr;            // Unprotected single-stone kinetic impact energy [J]
    std::shared_ptr<GeoMapf> fha_ret_IMPACT_ENERGY = nullptr;     // Protected cumulative storm impact energy density [J/m2]
    std::shared_ptr<GeoMapf> fha_ret_IMPACT_ENERGY_RAW = nullptr; // Unprotected cumulative storm impact energy density [J/m2]
    std::shared_ptr<GeoMapf> fha_ret_V_IMPACT = nullptr;          // Resultant 3D hailstone impact velocity [m/s]
    std::shared_ptr<GeoMapf> fha_ret_V_TERMINAL = nullptr;        // Vertical terminal fall velocity [m/s]
    std::shared_ptr<GeoMapf> fha_ret_WIND_LOCAL = nullptr;        // Local storm wind speed at impact height [m/s]
    std::shared_ptr<GeoMapf> fha_ret_PROTECTION = nullptr;        // Combined adaptation & canopy protection factor [0.0 - 1.0]
    std::shared_ptr<GeoMapf> fha_ret_TORRO = nullptr;             // TORRO Hailstorm Intensity Scale [0 - 10]
    std::shared_ptr<GeoMapf> fha_ret_DAMAGE = nullptr;            // Standardized roof/structure damage ratio proxy [0.0 - 1.0]

    std::string ff_input_token = "";
    std::string ff_input_out_dir = "";

    FHAInputs() = default;

    FHAInputs(const FHAInputs& other)
    {
        this->operator=(other);
    }

    FHAInputs& operator=(const FHAInputs& other)
    {
        if (this == &other) return *this;

        DEM = other.DEM ? std::make_shared<GeoMapf>(*other.DEM) : nullptr;
        BH = other.BH ? std::make_shared<GeoMapf>(*other.BH) : nullptr;
        CH = other.CH ? std::make_shared<GeoMapf>(*other.CH) : nullptr;
        LU = other.LU ? std::make_shared<GeoMapf>(*other.LU) : nullptr;
        HAIL_SIZE = other.HAIL_SIZE ? std::make_shared<GeoMapf>(*other.HAIL_SIZE) : nullptr;
        WIND = other.WIND ? std::make_shared<GeoMapf>(*other.WIND) : nullptr;
        ADAPT_PROT = other.ADAPT_PROT ? std::make_shared<GeoMapf>(*other.ADAPT_PROT) : nullptr;
        ADAPT_THRESH_J = other.ADAPT_THRESH_J ? std::make_shared<GeoMapf>(*other.ADAPT_THRESH_J) : nullptr;
        CLIM_RELCHANGE_SIZE = other.CLIM_RELCHANGE_SIZE ? std::make_shared<GeoMapf>(*other.CLIM_RELCHANGE_SIZE) : nullptr;
        CLIM_RELCHANGE_OCC = other.CLIM_RELCHANGE_OCC ? std::make_shared<GeoMapf>(*other.CLIM_RELCHANGE_OCC) : nullptr;
        AEP = other.AEP ? std::make_shared<GeoMapf>(*other.AEP) : nullptr;
        EVENT_RATE = other.EVENT_RATE ? std::make_shared<GeoMapf>(*other.EVENT_RATE) : nullptr;

        has_clim_scenario = other.has_clim_scenario;
        auto_climate_scenario = other.auto_climate_scenario;
        auto_climate_period = other.auto_climate_period;
        auto_climate_quantile = other.auto_climate_quantile;

        return_period = other.return_period;
        wind_return_period = other.wind_return_period;
        wind_speed_v10 = other.wind_speed_v10;
        canopy_interception = other.canopy_interception;
        threshold_cm = other.threshold_cm;
        use_direct_rp = other.use_direct_rp;
        latitude = other.latitude;
        longitude = other.longitude;

        fha_ret_SIZE_EFF = other.fha_ret_SIZE_EFF ? std::make_shared<GeoMapf>(*other.fha_ret_SIZE_EFF) : nullptr;
        fha_ret_SIZE_RAW = other.fha_ret_SIZE_RAW ? std::make_shared<GeoMapf>(*other.fha_ret_SIZE_RAW) : nullptr;
        fha_ret_KE = other.fha_ret_KE ? std::make_shared<GeoMapf>(*other.fha_ret_KE) : nullptr;
        fha_ret_KE_RAW = other.fha_ret_KE_RAW ? std::make_shared<GeoMapf>(*other.fha_ret_KE_RAW) : nullptr;
        fha_ret_IMPACT_ENERGY = other.fha_ret_IMPACT_ENERGY ? std::make_shared<GeoMapf>(*other.fha_ret_IMPACT_ENERGY) : nullptr;
        fha_ret_IMPACT_ENERGY_RAW = other.fha_ret_IMPACT_ENERGY_RAW ? std::make_shared<GeoMapf>(*other.fha_ret_IMPACT_ENERGY_RAW) : nullptr;
        fha_ret_V_IMPACT = other.fha_ret_V_IMPACT ? std::make_shared<GeoMapf>(*other.fha_ret_V_IMPACT) : nullptr;
        fha_ret_V_TERMINAL = other.fha_ret_V_TERMINAL ? std::make_shared<GeoMapf>(*other.fha_ret_V_TERMINAL) : nullptr;
        fha_ret_WIND_LOCAL = other.fha_ret_WIND_LOCAL ? std::make_shared<GeoMapf>(*other.fha_ret_WIND_LOCAL) : nullptr;
        fha_ret_PROTECTION = other.fha_ret_PROTECTION ? std::make_shared<GeoMapf>(*other.fha_ret_PROTECTION) : nullptr;
        fha_ret_TORRO = other.fha_ret_TORRO ? std::make_shared<GeoMapf>(*other.fha_ret_TORRO) : nullptr;
        fha_ret_DAMAGE = other.fha_ret_DAMAGE ? std::make_shared<GeoMapf>(*other.fha_ret_DAMAGE) : nullptr;

        ff_input_token = other.ff_input_token;
        ff_input_out_dir = other.ff_input_out_dir;

        return *this;
    }
};

#endif // FHAMODELINPUT_H
