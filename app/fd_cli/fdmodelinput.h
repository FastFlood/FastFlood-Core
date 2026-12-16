//
// Created for FastDrought CLI
//

#ifndef FDMODELINPUT_H
#define FDMODELINPUT_H

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "../common/defines.h"
#include "cl/clargparser.h"
#include "map/map.h"
#include "../model/fastdrought/fastdrought.h"

struct FDInputs
{
    // Domain & Terrain
    std::shared_ptr<GeoMapf> DEM = nullptr;              // Digital Elevation Model (defines computational grid)
    double latitude = 0.0;                              // Center domain latitude [deg]
    double longitude = 0.0;                             // Center domain longitude [deg]
    double return_period = 50.0;                        // Target hazard return period [years]
    bool legacy = false;                                // Reproduce the original return-period and scenario scaling
    double spei_neff = 6.0;                             // Effective independent months per year (annual RP -> monthly SPEI)
    double record_years = 75.0;                         // Length of the record the top-20 events were ranked from [years]
    std::string resolution = "100m";                    // Grid resolution (default 100m, lower than flood model)

    // Distribution Parameters (3-Parameter Log-Logistic)
    std::shared_ptr<GeoMapf> DIST_ALPHA = nullptr;       // Scale parameter alpha [mm]
    std::shared_ptr<GeoMapf> DIST_BETA = nullptr;        // Shape parameter beta [-]
    std::shared_ptr<GeoMapf> DIST_GAMMA = nullptr;       // Origin / minimum bound gamma [mm]

    // Top 20 Drought Events Data Structures
    int num_events_to_process = 20;
    struct EventRasterData {
        int rank = 1;
        int active_months = 0;
        std::vector<std::shared_ptr<GeoMapf>> P;          // Precipitation [mm/month] (12 bands)
        std::vector<std::shared_ptr<GeoMapf>> PET;        // Potential Evapotranspiration [mm/month] (12 bands)
        std::vector<std::shared_ptr<GeoMapf>> D;          // Climatic Deficit [mm/month] (12 bands)
        std::vector<std::shared_ptr<GeoMapf>> SPEI;       // Baseline SPEI z-score [-] (12 bands)
        std::vector<std::shared_ptr<GeoMapf>> SM;         // Volumetric soil moisture [m3/m3] (12 bands)
    };
    std::vector<EventRasterData> events;

    // Soil Moisture Data (from global SOILM monthly dataset or local inputs)
    std::shared_ptr<GeoMapf> SOIL_MOISTURE = nullptr;     // Baseline volumetric soil moisture [m3/m3] (annual mean)
    std::shared_ptr<GeoMapf> SM_MIN = nullptr;            // Annual minimum volumetric soil moisture [m3/m3]
    std::shared_ptr<GeoMapf> SM_MAX = nullptr;            // Annual maximum volumetric soil moisture [m3/m3]
    std::shared_ptr<GeoMapf> SM_VAR = nullptr;            // Seasonal variation (max - min) [m3/m3]
    std::vector<std::shared_ptr<GeoMapf>> SM_MONTHLY;     // 12 monthly soil moisture maps [m3/m3]

    // Climate Scenario Settings
    bool has_clim_scenario = false;
    std::string auto_climate_scenario = "";             // e.g. "ssp245", "ssp585"
    std::string auto_climate_period = "2080";           // e.g. "2050", "2080"
    std::string auto_climate_quantile = "50";           // e.g. "50", "15", "85"
    float clim_rain_multiplier = 1.0f;                  // Uniform rainfall multiplier (default 1.0)
    float clim_delta_temp_c = 0.0f;                     // Uniform temperature warming in deg C
    float clim_wind_multiplier = 1.0f;                  // Uniform wind scaling multiplier
    float clim_pet_multiplier = 1.0f;                   // Derived PET multiplier
    std::shared_ptr<GeoMapf> clim_delta_T_map = nullptr; // Spatially distributed temperature delta-T [deg C]
    std::shared_ptr<GeoMapf> clim_rain_map = nullptr;    // Spatially distributed rainfall multiplier
    std::shared_ptr<GeoMapf> clim_wind_map = nullptr;    // Spatially distributed wind scaling factor

    // Season (cropping window): only these calendar months count in the drought metrics.
    // The water balance (soil storage) still runs over all 12 months of an event.
    bool season_active = false;
    int season_start = 1;                                // 1..12
    int season_end = 12;                                 // 1..12, may be before season_start (wraps over the year end)
    bool InSeason(int month0) const                      // month0: 0..11
    {
        if (!season_active) return true;
        const int s = season_start - 1, e = season_end - 1;
        return (s <= e) ? (month0 >= s && month0 <= e) : (month0 >= s || month0 <= e);
    }

    // Physical Adaptation Options
    bool has_adaptations = false;
    float adapt_irrigation_supply = 0.0f;               // Uniform agricultural irrigation supply [mm/month]
    float adapt_et_reduction = 0.0f;                    // Uniform evaporation reduction fraction [0.0 - 0.50]
    float adapt_retention_buffer = 0.0f;                // Uniform soil water retention buffer [mm/month]
    std::shared_ptr<GeoMapf> adapt_irrigation_map = nullptr;   // Spatially distributed irrigation [mm/month]
    std::shared_ptr<GeoMapf> adapt_et_reduction_map = nullptr; // Spatially distributed ET reduction [0 - 0.5]
    std::shared_ptr<GeoMapf> adapt_retention_map = nullptr;    // Spatially distributed retention [mm/month]

    // Baseline Hazard Output Rasters
    std::shared_ptr<GeoMapf> fd_ret_SPEI_BASE_PEAK = nullptr;     // Worst (minimum) baseline SPEI
    std::shared_ptr<GeoMapf> fd_ret_SPEI_BASE_MEAN = nullptr;     // Mean baseline SPEI across events
    std::shared_ptr<GeoMapf> fd_ret_DEFICIT_BASE_TOTAL = nullptr; // Cumulative water deficit [mm]
    std::shared_ptr<GeoMapf> fd_ret_SEVERITY_BASE_TOTAL = nullptr;// Total baseline drought severity
    std::shared_ptr<GeoMapf> fd_ret_DURATION_BASE_MEAN = nullptr; // Mean drought duration [months]

    // Scenario (Climate + Adaptation) Hazard Output Rasters
    std::shared_ptr<GeoMapf> fd_ret_SPEI_SCEN_PEAK = nullptr;     // Worst scenario SPEI
    std::shared_ptr<GeoMapf> fd_ret_SPEI_SCEN_MEAN = nullptr;     // Mean scenario SPEI
    std::shared_ptr<GeoMapf> fd_ret_DEFICIT_SCEN_TOTAL = nullptr; // Cumulative scenario water deficit [mm]
    std::shared_ptr<GeoMapf> fd_ret_SEVERITY_SCEN_TOTAL = nullptr;// Total scenario drought severity
    std::shared_ptr<GeoMapf> fd_ret_DURATION_SCEN_MEAN = nullptr; // Mean scenario drought duration [months]

    // Agricultural Drought Output Rasters (incorporating root-zone soil moisture buffering)
    std::shared_ptr<GeoMapf> fd_ret_SOIL_MOISTURE = nullptr;        // Soil moisture map [m3/m3]
    std::shared_ptr<GeoMapf> fd_ret_AGRI_SPEI_BASE_PEAK = nullptr; // Worst baseline agricultural SPEI
    std::shared_ptr<GeoMapf> fd_ret_AGRI_SPEI_SCEN_PEAK = nullptr; // Worst scenario agricultural SPEI
    std::shared_ptr<GeoMapf> fd_ret_AGRI_DEFICIT_TOTAL = nullptr;  // Cumulative agricultural water deficit [mm]
    std::shared_ptr<GeoMapf> fd_ret_AGRI_SEVERITY_TOTAL = nullptr; // Total baseline agricultural drought severity
    std::shared_ptr<GeoMapf> fd_ret_AGRI_DURATION_MEAN = nullptr;  // Mean agricultural drought duration [months]
    std::shared_ptr<GeoMapf> fd_ret_AGRI_DELTA_SPEI = nullptr;     // Delta Agricultural SPEI (Scen - Base)

    // Relative Change & Adaptation Benefit Output Rasters
    std::shared_ptr<GeoMapf> fd_ret_DELTA_SPEI = nullptr;         // Delta SPEI = SPEI_scen - SPEI_base
    std::shared_ptr<GeoMapf> fd_ret_DELTA_DEFICIT = nullptr;      // Delta Deficit = Def_scen - Def_base [mm]
    std::shared_ptr<GeoMapf> fd_ret_DELTA_SEVERITY = nullptr;     // Delta Severity = Sev_scen - Sev_base
    std::shared_ptr<GeoMapf> fd_ret_REL_SEVERITY_PCT = nullptr;   // Relative % change in severity [%]
    std::shared_ptr<GeoMapf> fd_ret_ADAPT_BENEFIT = nullptr;      // Adaptation benefit in SPEI units (SPEI_adapted - SPEI_unadapted)
    std::shared_ptr<GeoMapf> fd_ret_BENEFIT_DEFICIT_MM = nullptr; // Adaptation moisture deficit preserved / avoided [mm]

    // Return Period Extreme Hazard Quantiles
    std::shared_ptr<GeoMapf> fd_ret_RP_SPEI = nullptr;            // Drought SPEI at target Return Period Tr (e.g. 50yr)
    std::shared_ptr<GeoMapf> fd_ret_RP_DEFICIT = nullptr;         // Water deficit [mm] at target Return Period Tr

    // Event 1 (Worst Historical Event) Rasters
    std::shared_ptr<GeoMapf> fd_ret_EVENT1_SPEI_BASE = nullptr;   // Event 1 peak SPEI baseline
    std::shared_ptr<GeoMapf> fd_ret_EVENT1_SPEI_SCEN = nullptr;   // Event 1 peak SPEI scenario
    std::shared_ptr<GeoMapf> fd_ret_EVENT1_DEFICIT = nullptr;     // Event 1 total deficit [mm]

    // Domain Aggregated 20 Events Summary (matches DroughtClimateModal table)
    struct DomainEventSummary {
        int rank = 1;
        float baseline_duration = 0.0f;
        float scenario_duration = 0.0f;
        float baseline_peak_spei = 0.0f;
        float scenario_peak_spei = 0.0f;
        float delta_peak_spei = 0.0f;
        float baseline_severity = 0.0f;
        float scenario_severity = 0.0f;
        float severity_change_pct = 0.0f;
        float baseline_deficit_mm = 0.0f;
        float scenario_deficit_mm = 0.0f;
        float net_benefit_deficit_mm = 0.0f;
        float baseline_agri_peak_spei = 0.0f;
        float scenario_agri_peak_spei = 0.0f;
        float baseline_agri_deficit_mm = 0.0f;
        float scenario_agri_deficit_mm = 0.0f;
    };
    std::vector<DomainEventSummary> domain_events_summary;
    bool has_adaptation_change = false;
    bool has_scenario_change = false;

    std::string ff_input_token = "";
    std::string ff_input_out_dir = "";

    FDInputs() = default;
    FDInputs(const FDInputs& other)
    {
        this->operator=(other);
    }
    FDInputs& operator=(const FDInputs& other) = default;
};

#endif // FDMODELINPUT_H
