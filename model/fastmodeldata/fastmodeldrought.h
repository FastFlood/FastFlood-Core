#ifndef FASTMODELDROUGHT_H
#define FASTMODELDROUGHT_H

// FastDrought: the scenarios and the warming of the climate (CMIP6) for droughts.
// The data of the model, shared by its command lines, the tools of the application and scripts
// (fhmodeldatatools.h) and Python; moved here from the command line (app/fd_cli/fdinputprepare.h).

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
#include "../fastdrought/fastdrought.h"

inline int ParseDroughtScenarioIndex(const std::string& scenario_raw, std::string* clean_name = nullptr, std::string* clean_label = nullptr)
{
    return ParseClimateScenarioIndex(scenario_raw, clean_name, clean_label);
}

inline int ParseDroughtQuantileIndex(const std::string& quantile_raw, std::string* clean_name = nullptr)
{
    return ParseClimateQuantileIndex(quantile_raw, clean_name);
}

inline double ParseDroughtTargetYear(const std::string& period_raw)
{
    return ParseClimateTargetYear(period_raw);
}

inline bool ParseDroughtClimateOptionString(
    const std::string& input_str,
    std::string& out_scenario,
    std::string& out_period,
    std::string& out_quantile)
{
    if (input_str.empty()) return false;

    std::string s = input_str;
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return std::tolower(c); });

    bool found_scen = false;
    std::string matched_scen = "";

    const std::vector<std::string> scens_to_check = {
        "ssp126", "ssp245", "ssp370", "ssp585",
        "ssp124", "ssp460",
        "ssp1_2_6", "ssp2_4_5", "ssp3_7_0", "ssp5_8_5",
        "ssp1-2.6", "ssp2-4.5", "ssp3-7.0", "ssp5-8.5",
        "ssp1", "ssp2", "ssp3", "ssp5"
    };

    for (const auto& sc : scens_to_check)
    {
        if (s.find(sc) != std::string::npos)
        {
            found_scen = true;
            matched_scen = sc;
            break;
        }
    }

    if (!found_scen && (s.find("climate") != std::string::npos || s.find("drought") != std::string::npos))
    {
        found_scen = true;
        matched_scen = "ssp245";
    }

    if (!found_scen) return false;

    out_scenario = matched_scen;

    std::string matched_quant = "q50";
    if (s.find("q15") != std::string::npos) matched_quant = "q15";
    else if (s.find("q85") != std::string::npos) matched_quant = "q85";
    else if (s.find("q50") != std::string::npos) matched_quant = "q50";
    out_quantile = matched_quant;

    std::string matched_year = "2080";
    for (size_t i = 0; i + 3 < s.size(); ++i)
    {
        if (std::isdigit(static_cast<unsigned char>(s[i])) &&
            std::isdigit(static_cast<unsigned char>(s[i+1])) &&
            std::isdigit(static_cast<unsigned char>(s[i+2])) &&
            std::isdigit(static_cast<unsigned char>(s[i+3])))
        {
            int yr = std::stoi(s.substr(i, 4));
            if (yr >= 2020 && yr <= 2100)
            {
                matched_year = std::to_string(yr);
                break;
            }
        }
    }
    out_period = matched_year;
    return true;
}

inline double InterpolateDroughtWarmingDelta(double target_year, int sIdx, int qIdx)
{
    // Reference warming values from ERA5-Land multi-model ensemble
    double v50 = g_temp_climate_ref_values[0][sIdx][qIdx];
    double v70 = g_temp_climate_ref_values[1][sIdx][qIdx];
    double v90 = g_temp_climate_ref_values[2][sIdx][qIdx];

    double yr = std::max(2020.0, std::min(2100.0, target_year));
    if (yr <= 2020.0) return 0.0;
    if (yr <= 2050.0) return (yr - 2020.0) / (2050.0 - 2020.0) * v50;
    if (yr <= 2070.0) return v50 + (yr - 2050.0) / (2070.0 - 2050.0) * (v70 - v50);
    if (yr <= 2090.0) return v70 + (yr - 2070.0) / (2090.0 - 2070.0) * (v90 - v70);
    return v90 + (yr - 2090.0) / 20.0 * (v90 - v70);
}

inline std::string FindLocalDroughtFile(const std::string& filename, const std::string& custom_dir = "")
{
    std::vector<std::string> search_dirs = {
        custom_dir,
        "./era5l_drought",
        "./output_drought_cogs",
        "./drought",
        "./cru_drought",
        "J:/fastdrought_data/era5l_drought",
        "J:/fastdrought_data/output_drought_cogs",
        "J:/fastdrought_data/drought",
        "."
    };

    for (const auto& d : search_dirs)
    {
        if (d.empty()) continue;
        std::error_code ec;
        std::filesystem::path p = std::filesystem::path(d) / filename;
        if (std::filesystem::exists(p, ec) && !ec)
        {
            return p.string();
        }
    }
    return "";
}

#endif // FASTMODELDROUGHT_H
