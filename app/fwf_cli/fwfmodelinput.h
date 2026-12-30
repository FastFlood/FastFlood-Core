//
// Created for FastWildFire (FastFire) CLI
//

#ifndef FWFMODELINPUT_H
#define FWFMODELINPUT_H

#include "../../model/fastmodeldata/fastmodelforecast.h"
#include <memory>
#include <string>
#include <vector>

#include "../common/defines.h"
#include "map/map.h"
#include "../../model/fastwildfire/fastwildfire.h"

struct FWFInputs
{
    // Input rasters
    std::shared_ptr<GeoMapf> DEM = nullptr;          // Digital Elevation Model [m]
    std::shared_ptr<GeoMapf> FUEL = nullptr;         // Fuel flammability layer F(x) in [0.01, 1.0]
    std::shared_ptr<GeoMapf> LU = nullptr;           // Land Use (ESA WorldCover)
    std::shared_ptr<GeoMapf> TEMP_EXT = nullptr;     // Extreme ambient temperature [deg C]
    std::shared_ptr<GeoMapf> TEMP_COMP = nullptr;    // Companion baseline temperature [deg C]
    std::shared_ptr<GeoMapf> DEWPOINT = nullptr;     // Warm-season dew point [deg C]
    std::shared_ptr<GeoMapf> RH_EXT = nullptr;       // Extreme relative humidity [%]
    std::shared_ptr<GeoMapf> RH_COMP = nullptr;      // Companion relative humidity [%]
    std::shared_ptr<GeoMapf> IGNITION = nullptr;     // Ignition source mask / points
    std::shared_ptr<GeoMapf> FUELCODES = nullptr;    // Scott and Burgan fuel models (101 .. 204)
    std::shared_ptr<GeoMapf> FUEL_PRECIP = nullptr, FUEL_TMEAN = nullptr, FUEL_DRY = nullptr; // WorldClim climate of the fuels
    FFForecast::Run forecast_run;                   // -forecast (not valid: none)
    FFForecast::RegionReader forecast_reader;
    double forecast_hour = 0.0;

    // Soil moisture inputs [m3/m3]
    std::shared_ptr<GeoMapf> SOIL_MOISTURE = nullptr; // Target fire-season soil moisture [m3/m3]
    std::shared_ptr<GeoMapf> SM_MIN = nullptr;        // Annual minimum soil moisture [m3/m3]
    std::shared_ptr<GeoMapf> SM_MAX = nullptr;        // Annual maximum soil moisture [m3/m3]
    std::shared_ptr<GeoMapf> SM_MEAN = nullptr;       // Annual mean soil moisture [m3/m3]
    std::shared_ptr<GeoMapf> SM_VAR = nullptr;        // Seasonal range (max - min) [m3/m3]

    // Directional wind rasters (12 sectors, km/h)
    std::vector<std::shared_ptr<GeoMapf>> WIND_EXT;
    std::vector<std::shared_ptr<GeoMapf>> WIND_COMP;
    std::vector<std::shared_ptr<GeoMapf>> FASTWIND;

    // Model parameters
    double return_period_ext = 50.0;    // Target extreme return period [years]
    double return_period_comp = 2.0;    // Companion baseline return period [years]
    double drought_factor = 10.0;       // McArthur Drought Factor (1.0 to 10.0)
    double omega = 0.5;                 // Fosberg vs McArthur blend weight [0.0 to 1.0]
    double tau_0 = 3600.0;              // Fast Sweeping decay scale [seconds / resistance units]
    double delta_T_cc = 0.0;            // Climate change additive temperature offset [deg C]
    double gamma_U = 1.0;               // Climate change multiplicative wind scaling factor
    double delta_Td_cc = 0.0;           // Climate change additive dew point offset [deg C]
    int single_sector = -1;             // -1 for all 12 sectors, or 0..11
    bool output_all_sectors = false;    // Whether to output individual sector GeoTIFFs

    // Legacy switch: reproduces the original model and input preparation exactly
    bool legacy = false;

    // Joint (design-event) return period handling
    int joint_rp_mode = 1;                  // 0 = legacy component quantiles, 1 = design-event consistent
    double sm_companion_quantile = 0.10;    // soil moisture quantile used as companion (dry-season typical)
    int joint_sector_events = 1;            // effective number of independent directional wind events
    double return_period_ext_design = 50.0; // primary-driver return period actually used for T_ext / W_ext
    double sm_quantile_design = 0.10;       // soil moisture quantile actually used

    // Spatial connectivity & exposure parameters (see FastWildfireModel::WildfireParameters)
    double fetch_length_m = 750.0;
    double fetch_weight = 1.0;
    double ember_length_m = 500.0;
    double radiant_distance_m = 100.0;
    bool use_grass_fdi = true;

    // Metadata
    std::string ff_input_token = "";
    std::string ff_input_out_dir = "";

    // Adaptation tracking
    bool has_adaptations = false;
    std::shared_ptr<GeoMapf> BASELINE_FUEL = nullptr;

    // Model simulation return outputs
    std::shared_ptr<GeoMapf> fwf_ret_FFWI_env = nullptr;
    std::shared_ptr<GeoMapf> fwf_ret_FFDI_env = nullptr;
    std::shared_ptr<GeoMapf> fwf_ret_FFWI_met_env = nullptr;
    std::shared_ptr<GeoMapf> fwf_ret_FFDI_met_env = nullptr;
    std::shared_ptr<GeoMapf> fwf_ret_H_hyb_env = nullptr;
    std::shared_ptr<GeoMapf> fwf_ret_S_env = nullptr;
    std::shared_ptr<GeoMapf> fwf_ret_J_env = nullptr;
    std::shared_ptr<GeoMapf> fwf_ret_Regime_env = nullptr;
    std::shared_ptr<GeoMapf> fwf_ret_RH_ext = nullptr;
    std::shared_ptr<GeoMapf> fwf_ret_RH_comp = nullptr;
    std::shared_ptr<GeoMapf> fwf_ret_SM = nullptr;       // Soil moisture map
    std::shared_ptr<GeoMapf> fwf_ret_DF = nullptr;       // Realized McArthur Drought Factor DF map
    std::shared_ptr<GeoMapf> fwf_ret_SM_Damp = nullptr;  // Soil moisture spread damping factor map
    std::shared_ptr<GeoMapf> fwf_ret_Delta_J = nullptr; // J_baseline - J_adapted
    std::shared_ptr<GeoMapf> fwf_ret_Curing = nullptr;       // Degree of grass curing [%]
    std::shared_ptr<GeoMapf> fwf_ret_GFDI_met_env = nullptr; // Pure meteorological Grassland FDI envelope
    std::shared_ptr<GeoMapf> fwf_ret_Ember_env = nullptr;    // Downwind ember exposure [0, 1]
    std::shared_ptr<GeoMapf> fwf_ret_Radiant_env = nullptr;  // Radiant heat exposure [0, 1]
    std::shared_ptr<GeoMapf> fwf_ret_Exposure_env = nullptr; // Combined exposure incl. buildings [0, 1]
    std::shared_ptr<GeoMapf> fwf_ret_Arrival = nullptr, fwf_ret_ROS = nullptr, fwf_ret_Intensity = nullptr, fwf_ret_Flame = nullptr, fwf_ret_Crown = nullptr, fwf_ret_Share = nullptr, fwf_ret_FuelModels = nullptr; // -spread

    std::vector<FastWildfireModel::SectorResults> fwf_sectors;

    FWFInputs()
    {
        WIND_EXT.resize(FastWildfireModel::NUM_SECTORS, nullptr);
        WIND_COMP.resize(FastWildfireModel::NUM_SECTORS, nullptr);
        FASTWIND.resize(FastWildfireModel::NUM_SECTORS, nullptr);
    }

    FWFInputs(const FWFInputs& other)
    {
        this->operator=(other);
    }

    FWFInputs& operator=(const FWFInputs& other)
    {
        if (this == &other) return *this;

        DEM = other.DEM ? std::make_shared<GeoMapf>(*other.DEM) : nullptr;
        FUEL = other.FUEL ? std::make_shared<GeoMapf>(*other.FUEL) : nullptr;
        LU = other.LU ? std::make_shared<GeoMapf>(*other.LU) : nullptr;
        TEMP_EXT = other.TEMP_EXT ? std::make_shared<GeoMapf>(*other.TEMP_EXT) : nullptr;
        TEMP_COMP = other.TEMP_COMP ? std::make_shared<GeoMapf>(*other.TEMP_COMP) : nullptr;
        DEWPOINT = other.DEWPOINT ? std::make_shared<GeoMapf>(*other.DEWPOINT) : nullptr;
        RH_EXT = other.RH_EXT ? std::make_shared<GeoMapf>(*other.RH_EXT) : nullptr;
        RH_COMP = other.RH_COMP ? std::make_shared<GeoMapf>(*other.RH_COMP) : nullptr;
        IGNITION = other.IGNITION ? std::make_shared<GeoMapf>(*other.IGNITION) : nullptr;
        BASELINE_FUEL = other.BASELINE_FUEL ? std::make_shared<GeoMapf>(*other.BASELINE_FUEL) : nullptr;
        SOIL_MOISTURE = other.SOIL_MOISTURE ? std::make_shared<GeoMapf>(*other.SOIL_MOISTURE) : nullptr;
        SM_MIN = other.SM_MIN ? std::make_shared<GeoMapf>(*other.SM_MIN) : nullptr;
        SM_MAX = other.SM_MAX ? std::make_shared<GeoMapf>(*other.SM_MAX) : nullptr;
        SM_MEAN = other.SM_MEAN ? std::make_shared<GeoMapf>(*other.SM_MEAN) : nullptr;
        SM_VAR = other.SM_VAR ? std::make_shared<GeoMapf>(*other.SM_VAR) : nullptr;
        fwf_ret_SM = other.fwf_ret_SM ? std::make_shared<GeoMapf>(*other.fwf_ret_SM) : nullptr;
        fwf_ret_DF = other.fwf_ret_DF ? std::make_shared<GeoMapf>(*other.fwf_ret_DF) : nullptr;
        fwf_ret_SM_Damp = other.fwf_ret_SM_Damp ? std::make_shared<GeoMapf>(*other.fwf_ret_SM_Damp) : nullptr;

        WIND_EXT.resize(FastWildfireModel::NUM_SECTORS, nullptr);
        for (size_t i = 0; i < other.WIND_EXT.size() && i < WIND_EXT.size(); ++i)
        {
            WIND_EXT[i] = other.WIND_EXT[i] ? std::make_shared<GeoMapf>(*other.WIND_EXT[i]) : nullptr;
        }

        WIND_COMP.resize(FastWildfireModel::NUM_SECTORS, nullptr);
        for (size_t i = 0; i < other.WIND_COMP.size() && i < WIND_COMP.size(); ++i)
        {
            WIND_COMP[i] = other.WIND_COMP[i] ? std::make_shared<GeoMapf>(*other.WIND_COMP[i]) : nullptr;
        }

        FASTWIND.resize(FastWildfireModel::NUM_SECTORS, nullptr);
        for (size_t i = 0; i < other.FASTWIND.size() && i < FASTWIND.size(); ++i)
        {
            FASTWIND[i] = other.FASTWIND[i] ? std::make_shared<GeoMapf>(*other.FASTWIND[i]) : nullptr;
        }

        return_period_ext = other.return_period_ext;
        return_period_comp = other.return_period_comp;
        drought_factor = other.drought_factor;
        omega = other.omega;
        tau_0 = other.tau_0;
        delta_T_cc = other.delta_T_cc;
        gamma_U = other.gamma_U;
        delta_Td_cc = other.delta_Td_cc;
        single_sector = other.single_sector;
        output_all_sectors = other.output_all_sectors;
        legacy = other.legacy;
        joint_rp_mode = other.joint_rp_mode;
        sm_companion_quantile = other.sm_companion_quantile;
        joint_sector_events = other.joint_sector_events;
        return_period_ext_design = other.return_period_ext_design;
        sm_quantile_design = other.sm_quantile_design;
        fetch_length_m = other.fetch_length_m;
        fetch_weight = other.fetch_weight;
        ember_length_m = other.ember_length_m;
        radiant_distance_m = other.radiant_distance_m;
        use_grass_fdi = other.use_grass_fdi;
        has_adaptations = other.has_adaptations;

        ff_input_token = other.ff_input_token;
        ff_input_out_dir = other.ff_input_out_dir;

        fwf_ret_FFWI_env = other.fwf_ret_FFWI_env ? std::make_shared<GeoMapf>(*other.fwf_ret_FFWI_env) : nullptr;
        fwf_ret_FFDI_env = other.fwf_ret_FFDI_env ? std::make_shared<GeoMapf>(*other.fwf_ret_FFDI_env) : nullptr;
        fwf_ret_FFWI_met_env = other.fwf_ret_FFWI_met_env ? std::make_shared<GeoMapf>(*other.fwf_ret_FFWI_met_env) : nullptr;
        fwf_ret_FFDI_met_env = other.fwf_ret_FFDI_met_env ? std::make_shared<GeoMapf>(*other.fwf_ret_FFDI_met_env) : nullptr;
        fwf_ret_H_hyb_env = other.fwf_ret_H_hyb_env ? std::make_shared<GeoMapf>(*other.fwf_ret_H_hyb_env) : nullptr;
        fwf_ret_S_env = other.fwf_ret_S_env ? std::make_shared<GeoMapf>(*other.fwf_ret_S_env) : nullptr;
        fwf_ret_J_env = other.fwf_ret_J_env ? std::make_shared<GeoMapf>(*other.fwf_ret_J_env) : nullptr;
        fwf_ret_Regime_env = other.fwf_ret_Regime_env ? std::make_shared<GeoMapf>(*other.fwf_ret_Regime_env) : nullptr;
        fwf_ret_RH_ext = other.fwf_ret_RH_ext ? std::make_shared<GeoMapf>(*other.fwf_ret_RH_ext) : nullptr;
        fwf_ret_RH_comp = other.fwf_ret_RH_comp ? std::make_shared<GeoMapf>(*other.fwf_ret_RH_comp) : nullptr;
        fwf_ret_Delta_J = other.fwf_ret_Delta_J ? std::make_shared<GeoMapf>(*other.fwf_ret_Delta_J) : nullptr;
        fwf_ret_Curing = other.fwf_ret_Curing ? std::make_shared<GeoMapf>(*other.fwf_ret_Curing) : nullptr;
        fwf_ret_GFDI_met_env = other.fwf_ret_GFDI_met_env ? std::make_shared<GeoMapf>(*other.fwf_ret_GFDI_met_env) : nullptr;
        fwf_ret_Ember_env = other.fwf_ret_Ember_env ? std::make_shared<GeoMapf>(*other.fwf_ret_Ember_env) : nullptr;
        fwf_ret_Radiant_env = other.fwf_ret_Radiant_env ? std::make_shared<GeoMapf>(*other.fwf_ret_Radiant_env) : nullptr;
        fwf_ret_Exposure_env = other.fwf_ret_Exposure_env ? std::make_shared<GeoMapf>(*other.fwf_ret_Exposure_env) : nullptr;

        fwf_sectors = other.fwf_sectors;

        return *this;
    }
};

#endif // FWFMODELINPUT_H
