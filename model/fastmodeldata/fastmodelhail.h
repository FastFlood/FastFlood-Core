#ifndef FASTMODELHAIL_H
#define FASTMODELHAIL_H

// FastHail: the hail sizes (ERA5-Land GEV), their change with the climate and the storm winds.
// The data of the model, shared by its command lines, the tools of the application and scripts
// (fhmodeldatatools.h) and Python; moved here from the command line (app/fha_cli/fhainputprepare.h).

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
#include "../fasthail/fasthail.h"

// Convert EPSG:4326 lon/lat [deg] to EPSG:3857 Web Mercator [m]
inline void FHA_LonLatToWebMercator(double lon_deg, double lat_deg, double &x_m, double &y_m)
{
    const double origin_shift = 20037508.342789244;
    const double clamped_lat = std::clamp(lat_deg, -85.05112878, 85.05112878);
    x_m = lon_deg * origin_shift / 180.0;
    double y_rad = std::log(std::tan((90.0 + clamped_lat) * 3.14159265358979323846 / 360.0));
    y_m = y_rad * origin_shift / 3.14159265358979323846;
}

// Determine bounding box of a reference DEM in EPSG:4326 (lon/lat degrees) with buffer
inline void FHA_GetDemBoundsDeg(
    const std::shared_ptr<GeoMapf>& ref_dem,
    double buffer_deg,
    double &req_ulx, double &req_uly, double &req_brx, double &req_bry)
{
    FFLngLatBox box = MapLngLatBox(*ref_dem, 0.1);
    double min_lng = box.min_lng, max_lng = box.max_lng, min_lat = box.min_lat, max_lat = box.max_lat;

    req_ulx = std::max(-180.0, min_lng - buffer_deg);
    req_brx = std::min(180.0, max_lng + buffer_deg);
    req_uly = std::min(90.0, max_lat + buffer_deg);
    req_bry = std::max(-90.0, min_lat - buffer_deg);
}

// Build authenticated cogdata URL
inline std::string FHA_BuildCogUrl(
    const std::string& rel_path,
    const std::string& token,
    const std::string& customurl = "")
{
    return FFCogUrl(FastHailModel::kHailCogBaseUrl, customurl, rel_path, token);
}

// Fetch a single 1-based band from a remote COG on cogdata.fastflood.workers.dev.
// Automatically detects whether the COG is in EPSG:3857 (era5l_hail/*, |dx| > 100m)
// or EPSG:4326 (era5l_wind/*, |dx| <= 10 deg) and queries GetRegion in the native CRS.
std::shared_ptr<GeoMapf> FHA_FetchCogBandRegion(
    const std::string& rel_path,
    const std::string& token,
    const std::string& customurl,
    double req_ulx_deg, double req_uly_deg, double req_brx_deg, double req_bry_deg,
    int band_1based = 1);

void LogDomainHailStats(const std::shared_ptr<GeoMapf>& hail_map, double return_period);

// Map return period to closest pre-computed era5l_hail/hail_size_return_level_XXXXyr.tif COG
inline std::string FHA_GetClosestReturnLevelCogPath(double return_period, double* out_matched_rp = nullptr)
{
    struct RPFile { double rp; const char* path; };
    static const RPFile kStandardRPs[] = {
        {2.0,    "era5l_hail/pointstats/hail_size_return_level_0002yr.tif"},
        {5.0,    "era5l_hail/pointstats/hail_size_return_level_0005yr.tif"},
        {10.0,   "era5l_hail/pointstats/hail_size_return_level_0010yr.tif"},
        {20.0,   "era5l_hail/pointstats/hail_size_return_level_0020yr.tif"},
        {50.0,   "era5l_hail/pointstats/hail_size_return_level_0050yr.tif"},
        {100.0,  "era5l_hail/pointstats/hail_size_return_level_0100yr.tif"},
        {200.0,  "era5l_hail/pointstats/hail_size_return_level_0200yr.tif"},
        {500.0,  "era5l_hail/pointstats/hail_size_return_level_0500yr.tif"},
        {1000.0, "era5l_hail/pointstats/hail_size_return_level_1000yr.tif"}
    };

    int best_idx = 0;
    double min_diff = std::abs(return_period - kStandardRPs[0].rp);
    for (int i = 1; i < 9; ++i)
    {
        double diff = std::abs(return_period - kStandardRPs[i].rp);
        if (diff < min_diff)
        {
            min_diff = diff;
            best_idx = i;
        }
    }
    if (out_matched_rp) *out_matched_rp = kStandardRPs[best_idx].rp;
    return kStandardRPs[best_idx].path;
}

std::shared_ptr<GeoMapf> FetchERA5LGEVHailSize(
    const std::shared_ptr<GeoMapf>& ref_dem,
    double return_period,
    bool use_direct_rp,
    const std::string& token,
    const std::string& customurl = "");

inline int ParseHailScenarioIndex(const std::string& scenario_raw, std::string* clean_name = nullptr, std::string* clean_label = nullptr)
{
    return ParseClimateScenarioIndex(scenario_raw, clean_name, clean_label);
}

inline int ParseHailQuantileIndex(const std::string& quantile_raw, std::string* clean_name = nullptr)
{
    return ParseClimateQuantileIndex(quantile_raw, clean_name);
}

inline double ParseHailTargetYear(const std::string& period_raw)
{
    if (period_raw == "2021-2040" || period_raw == "2030-2050") return 2040.0;
    if (period_raw == "2041-2060") return 2060.0;
    if (period_raw == "2061-2080") return 2080.0;
    if (period_raw == "2081-2100") return 2100.0;
    double yr = 0.0;
    if (TryParseNumber(period_raw, yr) && yr >= 2020.0 && yr <= 2100.0) return yr;
    for (size_t i = 0; i + 3 < period_raw.size(); ++i) {
        if (period_raw[i] == '2' && (period_raw[i+1] == '0' || period_raw[i+1] == '1') &&
            std::isdigit(static_cast<unsigned char>(period_raw[i+2])) &&
            std::isdigit(static_cast<unsigned char>(period_raw[i+3]))) {
            int yr = std::stoi(period_raw.substr(i, 4));
            if (yr >= 2020 && yr <= 2100) return static_cast<double>(yr);
        }
    }
    return 2080.0;
}

inline bool ParseHailClimateOptionString(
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

    if (!found_scen && s.find("climate") != std::string::npos)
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
    else if (s.size() >= 2)
    {
        std::string end2 = s.substr(s.size() - 2);
        if (end2 == "15") matched_quant = "q15";
        else if (end2 == "85") matched_quant = "q85";
        else if (end2 == "50") matched_quant = "q50";
    }
    out_quantile = matched_quant;

    std::string matched_year = "2080";
    for (size_t i = 0; i + 3 < s.size(); ++i)
    {
        if (s[i] == '2' && (s[i+1] == '0' || s[i+1] == '1') &&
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

// Fetch and interpolate 48-band CMIP6 relative change COG (for hail size or >=5cm occurrence)
std::shared_ptr<GeoMapf> FetchHailClimateRelChangeMap(
    const std::shared_ptr<GeoMapf>& ref_dem,
    const std::string& rel_cog_path,
    const std::string& scenario_str,
    const std::string& period_str,
    const std::string& quantile_str,
    const std::string& token,
    const std::string& customurl = "");

// Fetch 8-band hail occurrence / AEP / return period product for a threshold diameter [cm]
std::shared_ptr<GeoMapf> FetchHailOccurrenceProduct(
    const std::shared_ptr<GeoMapf>& ref_dem,
    const std::string& cog_rel_path,
    double threshold_cm,
    const std::string& token,
    const std::string& customurl = "");

// Fetch co-occurring storm wind speed (default 2-year return period) from era5l_wind GEV COGs
std::shared_ptr<GeoMapf> FetchERA5LStormWindSpeed(
    const std::shared_ptr<GeoMapf>& ref_dem,
    double wind_return_period,
    const std::string& token,
    const std::string& customurl = "");

#endif // FASTMODELHAIL_H
