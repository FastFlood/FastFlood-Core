#ifndef FASTMODELHEAT_H
#define FASTMODELHEAT_H

// FastHeat: the extreme temperatures (ERA5-Land GEV) and their change with the climate (CMIP6).
// The data of the model, shared by its command lines, the tools of the application and scripts
// (fhmodeldatatools.h) and Python; moved here from the command line (app/fh_cli/fhinputprepare.h).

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
#include "../fastheat/fastheat.h"

void LogDomainTemperatureStats(const std::shared_ptr<GeoMapf>& temp_map, double return_period);

std::shared_ptr<GeoMapf> FetchERA5LGEVTemperature(
    const std::shared_ptr<GeoMapf>& ref_dem,
    double return_period,
    const std::string& token,
    const std::string& customurl = "");

inline int ParseHeatScenarioIndex(const std::string& scenario_raw, std::string* clean_name = nullptr, std::string* clean_label = nullptr)
{
    return ParseClimateScenarioIndex(scenario_raw, clean_name, clean_label);
}

inline int ParseHeatQuantileIndex(const std::string& quantile_raw, std::string* clean_name = nullptr)
{
    return ParseClimateQuantileIndex(quantile_raw, clean_name);
}

inline double ParseHeatTargetYear(const std::string& period_raw)
{
    return ParseClimateTargetYear(period_raw, g_temp_climate_year_min, g_temp_climate_year_max);
}

inline bool ParseHeatClimateOptionString(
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

    if (!found_scen && (s.find("climate") != std::string::npos || s.find("heat") != std::string::npos))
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
    else
    {
        if (s.size() >= 2)
        {
            std::string end2 = s.substr(s.size() - 2);
            if (end2 == "15") matched_quant = "q15";
            else if (end2 == "85") matched_quant = "q85";
            else if (end2 == "50") matched_quant = "q50";
        }
    }
    out_quantile = matched_quant;

    std::string matched_year = "2080";
    bool found_year = false;

    size_t sc_pos = s.find(matched_scen);
    if (sc_pos != std::string::npos && sc_pos + matched_scen.size() + 3 < s.size())
    {
        size_t start_idx = sc_pos + matched_scen.size();
        if (std::isdigit(static_cast<unsigned char>(s[start_idx])) &&
            std::isdigit(static_cast<unsigned char>(s[start_idx + 1])) &&
            std::isdigit(static_cast<unsigned char>(s[start_idx + 2])) &&
            std::isdigit(static_cast<unsigned char>(s[start_idx + 3])))
        {
            int yr = std::stoi(s.substr(start_idx, 4));
            if (yr >= g_temp_climate_year_min && yr <= g_temp_climate_year_max)
            {
                matched_year = std::to_string(yr);
                found_year = true;
            }
        }
    }

    if (!found_year)
    {
        for (size_t i = 0; i + 3 < s.size(); ++i)
        {
            if (std::isdigit(static_cast<unsigned char>(s[i])) &&
                std::isdigit(static_cast<unsigned char>(s[i+1])) &&
                std::isdigit(static_cast<unsigned char>(s[i+2])) &&
                std::isdigit(static_cast<unsigned char>(s[i+3])))
            {
                int yr = std::stoi(s.substr(i, 4));
                if (yr >= g_temp_climate_year_min && yr <= g_temp_climate_year_max)
                {
                    matched_year = std::to_string(yr);
                    found_year = true;
                    break;
                }
            }
        }
    }

    if (!found_year)
    {
        if (s.find("2041-2060") != std::string::npos) matched_year = "2050";
        else if (s.find("2061-2080") != std::string::npos) matched_year = "2070";
        else if (s.find("2081-2100") != std::string::npos) matched_year = "2090";
    }

    out_period = matched_year;
    return true;
}

inline double InterpolateTemperatureClimateDelta(double target_year, double v50, double v70, double v90)
{
    double yr = std::max(2020.0, std::min(2100.0, target_year));
    if (yr <= 2020.0) return 0.0;
    if (yr <= 2050.0)
    {
        double frac = (yr - 2020.0) / (2050.0 - 2020.0);
        return frac * v50;
    }
    else if (yr <= 2070.0)
    {
        double frac = (yr - 2050.0) / (2070.0 - 2050.0);
        return v50 + frac * (v70 - v50);
    }
    else if (yr <= 2090.0)
    {
        double frac = (yr - 2070.0) / (2090.0 - 2070.0);
        return v70 + frac * (v90 - v70);
    }
    else
    {
        // 2090 to 2100 linear trend continuation
        double frac = (yr - 2090.0) / 20.0;
        return v90 + frac * (v90 - v70);
    }
}

std::shared_ptr<GeoMapf> FetchTemperatureClimateDeltaMap(
    const std::shared_ptr<GeoMapf>& ref_dem,
    const std::string& scenario_str,
    const std::string& period_str,
    const std::string& quantile_str,
    const std::string& token,
    const std::string& customurl = "");

#endif // FASTMODELHEAT_H
