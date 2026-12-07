#ifndef FASTMODELWIND_H
#define FASTMODELWIND_H

// FastWind: the extreme wind speeds (ERA5-Land GEV, per direction) and their change with the climate (CMIP6).
// The data of the model, shared by its command lines, the tools of the application and scripts
// (fhmodeldatatools.h) and Python; moved here from the command line (app/fw_cli/fwinputprepare.h).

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
#include "../../math/spline.h"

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

inline int GetWindSectorIndexFromAngle(double angle)
{
    double norm_angle = std::fmod(angle, 360.0);
    if (norm_angle < 0.0) norm_angle += 360.0;
    int idx = static_cast<int>(std::floor(norm_angle / 30.0)) % 12;
    return idx;
}

inline bool IsMaxAngleString(const std::string& str)
{
    if (str.empty()) return false;
    std::string s = str;
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return std::tolower(c); });
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) s.erase(s.begin());
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.pop_back();
    return (s == "max" || s == "maximum" || s == "dominant" || s == "dom");
}

void LogDomainWindStats(const std::shared_ptr<GeoMapf>& wind_map, double return_period, const std::string& desc = "");

std::shared_ptr<GeoMapf> FetchERA5LGEVWindSpeed(
    const std::shared_ptr<GeoMapf>& ref_dem,
    double return_period,
    int sector_idx,
    const std::string& token,
    const std::string& customurl = "",
    bool fallback_to_omni = true,
    bool verbose = true);

std::shared_ptr<GeoMapf> FetchDominantERA5LGEVWindSpeed(
    const std::shared_ptr<GeoMapf>& ref_dem,
    double return_period,
    int& out_dominant_sector,
    float& out_dominant_angle,
    const std::string& token,
    const std::string& customurl = "");

inline int ParseWindScenarioIndex(const std::string& scenario_raw, std::string* clean_name = nullptr, std::string* clean_label = nullptr)
{
    std::string s = scenario_raw;
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return std::tolower(c); });
    std::string norm;
    for (char c : s) {
        if (c != '_' && c != '-' && c != '.') norm.push_back(c);
    }

    int idx = 1; // default to SSP2-4.5
    if (norm.find("126") != std::string::npos || norm.find("124") != std::string::npos || norm.find("ssp1") != std::string::npos) {
        idx = 0;
    } else if (norm.find("245") != std::string::npos || norm.find("ssp2") != std::string::npos) {
        idx = 1;
    } else if (norm.find("370") != std::string::npos || norm.find("460") != std::string::npos || norm.find("ssp3") != std::string::npos) {
        idx = 2;
    } else if (norm.find("585") != std::string::npos || norm.find("ssp5") != std::string::npos) {
        idx = 3;
    }

    if (clean_name) {
        switch (idx) {
            case 0: *clean_name = "SSP126"; break;
            case 1: *clean_name = "SSP245"; break;
            case 2: *clean_name = "SSP370"; break;
            case 3: *clean_name = "SSP585"; break;
        }
    }
    if (clean_label) {
        switch (idx) {
            case 0: *clean_label = "SSP1-2.6 (Low Emissions / Paris)"; break;
            case 1: *clean_label = "SSP2-4.5 (Middle of Road)"; break;
            case 2: *clean_label = "SSP3-7.0 (Regional Rivalry)"; break;
            case 3: *clean_label = "SSP5-8.5 (High Emissions)"; break;
        }
    }
    return idx;
}

inline double ParseWindTargetYear(const std::string& period_raw)
{
    return ParseClimateTargetYear(period_raw, g_wind_climate_year_min, g_wind_climate_year_max);
}

inline bool ParseWindClimateOptionString(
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

    // 1. Check scenarios against g_options_wind_climate_scenario and variants
    const std::vector<std::string> scens_to_check = {
        "ssp124", "ssp245", "ssp460", "ssp585",
        "ssp126", "ssp370",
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

    if (!found_scen && s.find("climate") != std::string::npos)
    {
        found_scen = true;
        matched_scen = "ssp245";
    }

    if (!found_scen) return false;

    out_scenario = matched_scen;

    // 2. Check for quantile (q15, q50, q85)
    std::string matched_quant = "q50"; // default median
    if (s.find("q15") != std::string::npos)
    {
        matched_quant = "q15";
    }
    else if (s.find("q85") != std::string::npos)
    {
        matched_quant = "q85";
    }
    else if (s.find("q50") != std::string::npos)
    {
        matched_quant = "q50";
    }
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

    // 3. Check for 4-digit year between 2020 and 2100 (e.g., 2095 in windssp1242095q15)
    std::string matched_year = "2080";
    bool found_year = false;

    // Check immediately following the scenario name first for contiguous strings like windssp1242095q15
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
            if (yr >= g_wind_climate_year_min && yr <= g_wind_climate_year_max)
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
                if (yr >= g_wind_climate_year_min && yr <= g_wind_climate_year_max)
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

std::shared_ptr<GeoMapf> FetchCMIP6WindClimateFactorMap(
    const std::shared_ptr<GeoMapf>& ref_dem,
    const std::string& scenario_str,
    const std::string& period_str,
    const std::string& quantile_str,
    const std::string& token,
    const std::string& customurl = "");

#endif // FASTMODELWIND_H
