//
// Created for FastHeat CLI
//

#ifndef FHMODELINPUT_H
#define FHMODELINPUT_H

#include <memory>
#include <optional>
#include <string>

#include "../common/defines.h"
#include "cl/clargparser.h"
#include "map/map.h"

struct FHInputs
{
    // Input rasters
    std::shared_ptr<GeoMapf> DEM = nullptr;      // Digital Elevation Model (bare ground)
    std::shared_ptr<GeoMapf> BH = nullptr;       // Building Height
    std::shared_ptr<GeoMapf> CH = nullptr;       // Canopy / Forest Height
    std::shared_ptr<GeoMapf> LU = nullptr;       // Land Use (ESA WorldCover)
    std::shared_ptr<GeoMapf> TEMP = nullptr;     // Ambient Air Temperature [deg C]
    std::shared_ptr<GeoMapf> RH = nullptr;       // Relative Humidity [%]
    std::shared_ptr<GeoMapf> WIND = nullptr;     // Wind velocity map (v10) [m/s]
    std::shared_ptr<GeoMapf> ALBEDO = nullptr;   // Surface Albedo / Reflectivity [0.0 - 1.0]
    std::shared_ptr<GeoMapf> delta_T_map = nullptr; // Climate change delta-T map [deg C]

    // Climate change scenario settings
    bool has_clim_scenario = false;
    std::string auto_climate_scenario = "";
    std::string auto_climate_period = "2080";
    std::string auto_climate_quantile = "50";

    // Model parameters
    float canopy_transmissivity = 0.1f;         // Forest direct beam transmissivity (default 10%)
    double wind_speed_v10 = 1.8;                // Reference 10m wind velocity (default 1.8 m/s)
    double latitude = 0.0;                      // Domain central latitude [deg]
    double longitude = 0.0;                     // Domain central longitude [deg]
    int year = 2026;                            // Simulation year
    int month = 7;                              // Simulation month (7 for North, 1 for South)
    int day = 15;                               // Simulation day
    double hour_local = 15.0;                   // Local Daylight Time hour (default 15:00)
    double hour_utc = 14.0;                     // Solar/UTC hour
    double return_period = 50.0;                // Hazard return period [years]
    bool legacy = false;                        // Reproduce the original model exactly
    bool temp_from_reanalysis = false;          // TEMP came from ERA5-Land GEV / placeholder (coarse grid)
    double lapse_rate_k_per_km = 0.0;           // Elevation downscaling of TEMP (0 = off)
    double wbgt_threshold = 28.0;               // Threshold for the WBGT hours output [deg C]

    // Output rasters
    std::shared_ptr<GeoMapf> fh_ret_UTCI = nullptr;     // Peak Universal Thermal Climate Index [deg C]
    std::shared_ptr<GeoMapf> fh_ret_WBGT = nullptr;     // Peak Wet Bulb Globe Temperature [deg C]
    std::shared_ptr<GeoMapf> fh_ret_SUNHOURS = nullptr; // Non-shaded daily sun hours [hours]
    std::shared_ptr<GeoMapf> fh_ret_WBGT_H38 = nullptr; // Hours in day with UTCI/WBGT >= 38 C [hours]
    std::shared_ptr<GeoMapf> fh_ret_SVF = nullptr;      // Sky View Factor [-]
    std::shared_ptr<GeoMapf> fh_ret_TMRT = nullptr;     // Peak Mean Radiant Temperature [deg C]
    std::shared_ptr<GeoMapf> fh_ret_TMRT_AVG = nullptr; // Daylight average Mean Radiant Temperature [deg C]
    std::shared_ptr<GeoMapf> fh_ret_UTCI_AVG = nullptr; // Daylight average UTCI [deg C]
    std::shared_ptr<GeoMapf> fh_ret_PET = nullptr;      // Peak Physiological Equivalent Temperature (PET) [deg C]
    std::shared_ptr<GeoMapf> fh_ret_PET_AVG = nullptr;  // Daylight average PET [deg C]
    std::shared_ptr<GeoMapf> fh_ret_UHI = nullptr;      // Urban Heat Island effect (UHI_max) [deg C]
    std::shared_ptr<GeoMapf> fh_ret_TA = nullptr;       // Peak Atmospheric Temperature [deg C]
    std::shared_ptr<GeoMapf> fh_ret_UTCI_H38 = nullptr;   // Daylight hours with UTCI >= 38 C [hours]
    std::shared_ptr<GeoMapf> fh_ret_WBGT_HOURS = nullptr; // Daylight hours with WBGT >= threshold [hours]

    std::string ff_input_token = "";
    std::string ff_input_out_dir = "";

    FHInputs() = default;

    FHInputs(const FHInputs& other)
    {
        this->operator=(other);
    }

    FHInputs& operator=(const FHInputs& other)
    {
        if (this == &other) return *this;

        DEM = other.DEM ? std::make_shared<GeoMapf>(*other.DEM) : nullptr;
        BH = other.BH ? std::make_shared<GeoMapf>(*other.BH) : nullptr;
        CH = other.CH ? std::make_shared<GeoMapf>(*other.CH) : nullptr;
        LU = other.LU ? std::make_shared<GeoMapf>(*other.LU) : nullptr;
        TEMP = other.TEMP ? std::make_shared<GeoMapf>(*other.TEMP) : nullptr;
        RH = other.RH ? std::make_shared<GeoMapf>(*other.RH) : nullptr;
        WIND = other.WIND ? std::make_shared<GeoMapf>(*other.WIND) : nullptr;
        ALBEDO = other.ALBEDO ? std::make_shared<GeoMapf>(*other.ALBEDO) : nullptr;
        delta_T_map = other.delta_T_map ? std::make_shared<GeoMapf>(*other.delta_T_map) : nullptr;

        has_clim_scenario = other.has_clim_scenario;
        auto_climate_scenario = other.auto_climate_scenario;
        auto_climate_period = other.auto_climate_period;
        auto_climate_quantile = other.auto_climate_quantile;

        canopy_transmissivity = other.canopy_transmissivity;
        wind_speed_v10 = other.wind_speed_v10;
        latitude = other.latitude;
        longitude = other.longitude;
        year = other.year;
        month = other.month;
        day = other.day;
        hour_local = other.hour_local;
        hour_utc = other.hour_utc;
        return_period = other.return_period;

        fh_ret_UTCI = other.fh_ret_UTCI ? std::make_shared<GeoMapf>(*other.fh_ret_UTCI) : nullptr;
        fh_ret_WBGT = other.fh_ret_WBGT ? std::make_shared<GeoMapf>(*other.fh_ret_WBGT) : nullptr;
        fh_ret_SUNHOURS = other.fh_ret_SUNHOURS ? std::make_shared<GeoMapf>(*other.fh_ret_SUNHOURS) : nullptr;
        fh_ret_WBGT_H38 = other.fh_ret_WBGT_H38 ? std::make_shared<GeoMapf>(*other.fh_ret_WBGT_H38) : nullptr;
        fh_ret_SVF = other.fh_ret_SVF ? std::make_shared<GeoMapf>(*other.fh_ret_SVF) : nullptr;
        fh_ret_TMRT = other.fh_ret_TMRT ? std::make_shared<GeoMapf>(*other.fh_ret_TMRT) : nullptr;
        fh_ret_TMRT_AVG = other.fh_ret_TMRT_AVG ? std::make_shared<GeoMapf>(*other.fh_ret_TMRT_AVG) : nullptr;
        fh_ret_UTCI_AVG = other.fh_ret_UTCI_AVG ? std::make_shared<GeoMapf>(*other.fh_ret_UTCI_AVG) : nullptr;
        fh_ret_PET = other.fh_ret_PET ? std::make_shared<GeoMapf>(*other.fh_ret_PET) : nullptr;
        fh_ret_PET_AVG = other.fh_ret_PET_AVG ? std::make_shared<GeoMapf>(*other.fh_ret_PET_AVG) : nullptr;
        fh_ret_UHI = other.fh_ret_UHI ? std::make_shared<GeoMapf>(*other.fh_ret_UHI) : nullptr;
        fh_ret_TA = other.fh_ret_TA ? std::make_shared<GeoMapf>(*other.fh_ret_TA) : nullptr;
        fh_ret_UTCI_H38 = other.fh_ret_UTCI_H38 ? std::make_shared<GeoMapf>(*other.fh_ret_UTCI_H38) : nullptr;
        fh_ret_WBGT_HOURS = other.fh_ret_WBGT_HOURS ? std::make_shared<GeoMapf>(*other.fh_ret_WBGT_HOURS) : nullptr;
        legacy = other.legacy;
        temp_from_reanalysis = other.temp_from_reanalysis;
        lapse_rate_k_per_km = other.lapse_rate_k_per_km;
        wbgt_threshold = other.wbgt_threshold;

        ff_input_token = other.ff_input_token;
        ff_input_out_dir = other.ff_input_out_dir;

        return *this;
    }
};

#endif // FHMODELINPUT_H
