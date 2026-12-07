// FastWind: the extreme wind speeds (ERA5-Land GEV, per direction) and their change with the climate (CMIP6) (declared in fastmodelwind.h)
#include "fastmodelwind.h"

void LogDomainWindStats(const std::shared_ptr<GeoMapf>& wind_map, double return_period, const std::string& desc)
{
    if (!wind_map) return;

    float min_s = 1e30f;
    float max_s = -1e30f;
    double sum_s = 0.0;
    int count_s = 0;

    for (int r = 0; r < wind_map->nrRows(); ++r)
    {
        for (int c = 0; c < wind_map->nrCols(); ++c)
        {
            float val = wind_map->data[r][c];
            if (!pcr::isMV(val) && std::isfinite(val))
            {
                min_s = std::min(min_s, val);
                max_s = std::max(max_s, val);
                sum_s += val;
                count_s++;
            }
        }
    }

    if (count_s > 0)
    {
        double mean_s = sum_s / count_s;
        FF::coutI << "=================================================================" << std::endl;
        FF::coutI << "[FastWind] Domain ERA5-Land GEV Wind Speed (" << return_period << "-year return period"
                  << (desc.empty() ? "" : (", " + desc)) << "):" << std::endl;
        FF::coutI << "           Mean: " << mean_s << " m/s (" << (mean_s * 3.6) << " km/h)" << std::endl;
        FF::coutI << "           Min:  " << min_s  << " m/s (" << (min_s * 3.6)  << " km/h)" << std::endl;
        FF::coutI << "           Max:  " << max_s  << " m/s (" << (max_s * 3.6)  << " km/h)" << std::endl;
        FF::coutI << "           Valid cells: " << count_s << " (" << wind_map->nrRows() << "x" << wind_map->nrCols() << ")" << std::endl;
        FF::coutI << "=================================================================" << std::endl;
    }
}

std::shared_ptr<GeoMapf> FetchERA5LGEVWindSpeed(
    const std::shared_ptr<GeoMapf>& ref_dem,
    double return_period,
    int sector_idx,
    const std::string& token,
    const std::string& customurl,
    bool fallback_to_omni,
    bool verbose)
{
    if (!ref_dem) return nullptr;

    // 1. Determine bounding box of reference DEM in EPSG:4326
    FFLngLatBox box = MapLngLatBox(*ref_dem, 0.1);
    double min_lng = box.min_lng, max_lng = box.max_lng, min_lat = box.min_lat, max_lat = box.max_lat;

    // Add buffer of ~0.25 degrees (~2.5 ERA5-L pixels) to ensure clean boundary interpolation
    double buffer = 0.25;
    double req_ulx = std::max(-180.0, min_lng - buffer);
    double req_brx = std::min(180.0, max_lng + buffer);
    double req_uly = std::min(90.0, max_lat + buffer);
    double req_bry = std::max(-90.0, min_lat - buffer);

    auto build_cog_url = [&](const std::string& rel_path) -> std::string { return FFCogUrl(g_cog_base_url, customurl, rel_path, token); };

    std::string prefix = GetWindSectorPrefix(sector_idx);
    std::string sector_desc = GetWindSectorName(sector_idx);

    // 2. Fetch GEV parameter rasters (location_xi, scale_alpha, shape_k)
    std::string url_xi = build_cog_url("era5l_wind/" + prefix + "gev_xi.tif");
    std::string url_alpha = build_cog_url("era5l_wind/" + prefix + "gev_alpha.tif");
    std::string url_k = build_cog_url("era5l_wind/" + prefix + "gev_k.tif");

    if (verbose)
    {
        FF::coutI << "[FastWind] Fetching ERA5-Land GEV parameter rasters via COG TIFF for "
                  << return_period << "-year return period (" << sector_desc << ")..." << std::endl;
        FF::coutI << "           Location (xi):   " << url_xi << std::endl;
        FF::coutI << "           Scale (alpha):   " << url_alpha << std::endl;
        FF::coutI << "           Shape (k):       " << url_k << std::endl;
    }

    auto fetch_cog_region = [&](const std::string& url) -> std::shared_ptr<GeoMapf> {
        COG::COGTiff cog(url, token);
        if (!cog.Initialize()) return nullptr;
        double dx = std::abs(cog.GetDx());
        double dy = std::abs(cog.GetDy());
        if (dx <= 0.0) dx = 0.1;
        if (dy <= 0.0) dy = 0.1;
        int out_w = std::max(2, static_cast<int>(std::ceil(std::abs(req_brx - req_ulx) / dx)));
        int out_h = std::max(2, static_cast<int>(std::ceil(std::abs(req_uly - req_bry) / dy)));
        return cog.GetRegion(req_ulx, req_uly, req_brx, req_bry, out_w, out_h, 0, 1);
    };

    auto fut_xi = std::async(std::launch::async, fetch_cog_region, url_xi);
    auto fut_alpha = std::async(std::launch::async, fetch_cog_region, url_alpha);
    auto fut_k = std::async(std::launch::async, fetch_cog_region, url_k);

    auto region_xi = fut_xi.get();
    auto region_alpha = fut_alpha.get();
    auto region_k = fut_k.get();

    if (region_xi && region_alpha && region_k)
    {
        int out_w = region_xi->nrCols();
        int out_h = region_xi->nrRows();
        if (region_xi->projectionstring().empty()) region_xi->SetProjection(GeoProjection::GetFromEPSG(4326));

        std::unique_ptr<GeoMapf> region_wind_s(region_xi->GetCopy());
        int valid_cells = 0;

        double Tr = std::max(1.0001, return_period);
        double p = 1.0 - (1.0 / Tr);
        double y = -std::log(p);

        for (int r = 0; r < out_h; ++r)
        {
            for (int c = 0; c < out_w; ++c)
            {
                float xi = region_xi->data[r][c];
                float alpha = region_alpha->data[r][c];
                float k = region_k->data[r][c];

                if (pcr::isMV(xi) || pcr::isMV(alpha) || pcr::isMV(k) ||
                    xi <= -9000.0f || alpha <= -9000.0f || k <= -9000.0f ||
                    !std::isfinite(xi) || !std::isfinite(alpha) || !std::isfinite(k) ||
                    alpha <= 0.0f)
                {
                    pcr::setMV(region_wind_s->data[r][c]);
                }
                else
                {
                    double speed = 0.0;
                    if (std::abs(k) > 1e-5f)
                    {
                        // Hosking / L-moments EVT quantile: x = xi + (alpha/k)*(1 - y^k)
                        speed = static_cast<double>(xi) + (static_cast<double>(alpha) / static_cast<double>(k)) * (1.0 - std::pow(y, static_cast<double>(k)));
                    }
                    else
                    {
                        // Gumbel limit: x = xi - alpha * ln(y)
                        speed = static_cast<double>(xi) - static_cast<double>(alpha) * std::log(y);
                    }

                    if (speed < 0.0)
                    {
                        speed = 0.0;
                    }

                    region_wind_s->data[r][c] = static_cast<float>(speed);
                    valid_cells++;
                }
            }
        }

        if (valid_cells > 0)
        {
            if (verbose) {
                FF::coutI << "[FastWind] Evaluated GEV wind speed directly from parameters for " << valid_cells
                          << " regional cells (" << out_h << "x" << out_w << ")." << std::endl;
            }
            MapDataFill(region_wind_s.get(), std::max(out_h, out_w), 10, false);
            std::shared_ptr<GeoMapf> warped_wind = std::shared_ptr<GeoMapf>(RasterWarpGetCopy(ref_dem.get(), region_wind_s.get(), "bilinear"));
            if (warped_wind)
            {
                MapDataFill(warped_wind.get(), std::max(warped_wind->nrRows(), warped_wind->nrCols()), 10, false);
                if (verbose) {
                    FF::coutI << "[FastWind] Warped ERA5-Land GEV wind speed to DEM resolution ("
                              << warped_wind->nrRows() << "x" << warped_wind->nrCols() << ")." << std::endl;
                }
                return warped_wind;
            }
        }
        else
        {
            if (verbose) {
                FF::coutI << "[FastWind] Warning: Fetched GEV parameter region contains no valid wind cells." << std::endl;
            }
        }
    }
    else
    {
        if (verbose) {
            FF::coutI << "[FastWind] Could not initialize one or more GEV parameter COG TIFFs for " << sector_desc << "." << std::endl;
        }
    }

    // 3. Fallback: Try pre-computed return period rasters if parameters could not be fetched
    const std::vector<double> available_rps = {10.0, 20.0, 50.0, 100.0};
    double closest_rp = available_rps[0];
    double min_diff = std::abs(return_period - closest_rp);
    for (double rp : available_rps)
    {
        if (std::abs(return_period - rp) < min_diff)
        {
            min_diff = std::abs(return_period - rp);
            closest_rp = rp;
        }
    }

    int rp_int = static_cast<int>(std::round(closest_rp));
    std::string rp_file = "era5l_wind/" + prefix + "rp" + std::to_string(rp_int) + ".tif";
    std::string url_rp = build_cog_url(rp_file);

    FF::coutI << "[FastWind] Attempting pre-computed return period raster fallback: " << url_rp << "..." << std::endl;
    COG::COGTiff cog_rp(url_rp, token);
    if (cog_rp.Initialize())
    {
        double dx = std::abs(cog_rp.GetDx());
        double dy = std::abs(cog_rp.GetDy());
        if (dx <= 0.0) dx = 0.1;
        if (dy <= 0.0) dy = 0.1;

        int out_w = std::max(2, static_cast<int>(std::ceil(std::abs(req_brx - req_ulx) / dx)));
        int out_h = std::max(2, static_cast<int>(std::ceil(std::abs(req_uly - req_bry) / dy)));

        auto region_rp = cog_rp.GetRegion(req_ulx, req_uly, req_brx, req_bry, out_w, out_h, 0, 1);
        if (region_rp)
        {
            if (region_rp->projectionstring().empty()) region_rp->SetProjection(GeoProjection::GetFromEPSG(4326));

            int valid_count = 0;
            for (int r = 0; r < out_h; ++r)
            {
                for (int c = 0; c < out_w; ++c)
                {
                    float val = region_rp->data[r][c];
                    if (pcr::isMV(val) || val <= -9000.0f || !std::isfinite(val))
                    {
                        pcr::setMV(region_rp->data[r][c]);
                    }
                    else
                    {
                        if (val < 0.0f) val = 0.0f;
                        region_rp->data[r][c] = val;
                        valid_count++;
                    }
                }
            }

            if (valid_count > 0)
            {
                MapDataFill(region_rp.get(), std::max(out_h, out_w), 10, false);
                std::shared_ptr<GeoMapf> warped_wind = std::shared_ptr<GeoMapf>(RasterWarpGetCopy(ref_dem.get(), region_rp.get(), "bilinear"));
                if (warped_wind)
                {
                    MapDataFill(warped_wind.get(), std::max(warped_wind->nrRows(), warped_wind->nrCols()), 10, false);
                    FF::coutI << "[FastWind] Warped pre-computed return period wind speed to DEM resolution." << std::endl;
                    return warped_wind;
                }
            }
        }
    }

    // 4. Fallback: Try observed maximum raster
    std::string max_file = "era5l_wind/" + prefix + "max_obs.tif";
    std::string url_max = build_cog_url(max_file);
    FF::coutI << "[FastWind] Attempting observed maximum raster fallback: " << url_max << "..." << std::endl;
    COG::COGTiff cog_max(url_max, token);
    if (cog_max.Initialize())
    {
        double dx = std::abs(cog_max.GetDx());
        double dy = std::abs(cog_max.GetDy());
        if (dx <= 0.0) dx = 0.1;
        if (dy <= 0.0) dy = 0.1;

        int out_w = std::max(2, static_cast<int>(std::ceil(std::abs(req_brx - req_ulx) / dx)));
        int out_h = std::max(2, static_cast<int>(std::ceil(std::abs(req_uly - req_bry) / dy)));

        auto region_max = cog_max.GetRegion(req_ulx, req_uly, req_brx, req_bry, out_w, out_h, 0, 1);
        if (region_max)
        {
            if (region_max->projectionstring().empty()) region_max->SetProjection(GeoProjection::GetFromEPSG(4326));

            int valid_count = 0;
            for (int r = 0; r < out_h; ++r)
            {
                for (int c = 0; c < out_w; ++c)
                {
                    float val = region_max->data[r][c];
                    if (pcr::isMV(val) || val <= -9000.0f || !std::isfinite(val))
                    {
                        pcr::setMV(region_max->data[r][c]);
                    }
                    else
                    {
                        if (val < 0.0f) val = 0.0f;
                        region_max->data[r][c] = val;
                        valid_count++;
                    }
                }
            }

            if (valid_count > 0)
            {
                MapDataFill(region_max.get(), std::max(out_h, out_w), 10, false);
                std::shared_ptr<GeoMapf> warped_wind = std::shared_ptr<GeoMapf>(RasterWarpGetCopy(ref_dem.get(), region_max.get(), "bilinear"));
                if (warped_wind)
                {
                    MapDataFill(warped_wind.get(), std::max(warped_wind->nrRows(), warped_wind->nrCols()), 10, false);
                    FF::coutI << "[FastWind] Warped observed maximum wind speed to DEM resolution." << std::endl;
                    return warped_wind;
                }
            }
        }
    }

    // 5. Fallback: If a specific directional sector failed, try omnidirectional rasters
    if (sector_idx >= 0 && fallback_to_omni)
    {
        if (verbose) {
            FF::coutI << "[FastWind] Directional sector " << sector_desc << " fetch failed. Falling back to omnidirectional rasters..." << std::endl;
        }
        return FetchERA5LGEVWindSpeed(ref_dem, return_period, -1, token, customurl, true, verbose);
    }

    return nullptr;
}

std::shared_ptr<GeoMapf> FetchDominantERA5LGEVWindSpeed(
    const std::shared_ptr<GeoMapf>& ref_dem,
    double return_period,
    int& out_dominant_sector,
    float& out_dominant_angle,
    const std::string& token,
    const std::string& customurl)
{
    if (!ref_dem) return nullptr;

    FF::coutI << "=================================================================" << std::endl;
    FF::coutI << "[FastWind] Angle specified as 'max': determining most dominant wind direction" << std::endl;
    FF::coutI << "           across 12 directional sectors for " << return_period << "-year return period..." << std::endl;
    FF::coutI << "=================================================================" << std::endl;

    std::vector<std::future<std::shared_ptr<GeoMapf>>> futures;
    futures.reserve(12);
    for (int i = 0; i < 12; ++i) {
        futures.push_back(std::async(std::launch::async, [ref_dem, return_period, i, token, customurl]() {
            return FetchERA5LGEVWindSpeed(ref_dem, return_period, i, token, customurl, false, false);
        }));
    }

    std::vector<std::shared_ptr<GeoMapf>> dir_winds(12);
    std::vector<double> mean_speeds(12, 0.0);
    std::vector<float> max_speeds(12, 0.0f);
    std::vector<int> valid_counts(12, 0);

    int best_sector = -1;
    double best_mean = -1.0;
    float best_max = -1.0f;

    for (int i = 0; i < 12; ++i) {
        dir_winds[i] = futures[i].get();
        if (dir_winds[i]) {
            double sum = 0.0;
            int count = 0;
            float mx = -1e30f;
            for (int r = 0; r < dir_winds[i]->nrRows(); ++r) {
                for (int c = 0; c < dir_winds[i]->nrCols(); ++c) {
                    float v = dir_winds[i]->data[r][c];
                    if (!pcr::isMV(v) && std::isfinite(v) && v > 0.0f) {
                        sum += v;
                        count++;
                        if (v > mx) mx = v;
                    }
                }
            }
            valid_counts[i] = count;
            if (count > 0) {
                mean_speeds[i] = sum / count;
                max_speeds[i] = mx;
                if (mean_speeds[i] > best_mean || (std::abs(mean_speeds[i] - best_mean) < 1e-4 && mx > best_max)) {
                    best_mean = mean_speeds[i];
                    best_max = mx;
                    best_sector = i;
                }
            }
        }
    }

    if (best_sector < 0) {
        FF::coutI << "[FastWind] Warning: No valid directional wind data found across 12 sectors." << std::endl;
        FF::coutI << "           Falling back to omnidirectional ERA5-Land rasters..." << std::endl;
        out_dominant_sector = 0;
        out_dominant_angle = 0.0f;
        return FetchERA5LGEVWindSpeed(ref_dem, return_period, -1, token, customurl, true, true);
    }

    out_dominant_sector = best_sector;
    out_dominant_angle = static_cast<float>(best_sector * 30.0);

    FF::coutI << "-----------------------------------------------------------------" << std::endl;
    FF::coutI << "[FastWind] 12 Directional Sectors Extreme Wind Analysis (" << return_period << "-year RP):" << std::endl;
    for (int i = 0; i < 12; ++i) {
        int d0 = i * 30;
        int d1 = (i + 1) * 30;
        char buf[128];
        if (valid_counts[i] > 0) {
            snprintf(buf, sizeof(buf), "           - Sector %2d (%03d-%03d deg, bin %3d deg): mean = %5.2f m/s (%5.1f km/h), max = %5.2f m/s%s",
                     i, d0, d1, d0, mean_speeds[i], mean_speeds[i] * 3.6, max_speeds[i],
                     (i == best_sector ? "  <-- MOST DOMINANT" : ""));
        } else {
            snprintf(buf, sizeof(buf), "           - Sector %2d (%03d-%03d deg, bin %3d deg): no data",
                     i, d0, d1, d0);
        }
        FF::coutI << buf << std::endl;
    }
    FF::coutI << "-----------------------------------------------------------------" << std::endl;
    FF::coutI << "[FastWind] Selected Most Dominant Wind Direction:" << std::endl;
    FF::coutI << "           Sector " << best_sector << " (" << GetWindSectorName(best_sector) << ", "
              << (best_sector * 30) << "-" << ((best_sector + 1) * 30) << " deg)" << std::endl;
    FF::coutI << "           Bin angle:      " << out_dominant_angle << " deg" << std::endl;
    FF::coutI << "           Domain mean:    " << best_mean << " m/s (" << (best_mean * 3.6) << " km/h)" << std::endl;
    FF::coutI << "           Domain max:     " << best_max << " m/s (" << (best_max * 3.6) << " km/h)" << std::endl;
    FF::coutI << "=================================================================" << std::endl;

    return dir_winds[best_sector];
}

std::shared_ptr<GeoMapf> FetchCMIP6WindClimateFactorMap(
    const std::shared_ptr<GeoMapf>& ref_dem,
    const std::string& scenario_str,
    const std::string& period_str,
    const std::string& quantile_str,
    const std::string& token,
    const std::string& customurl)
{
    if (!ref_dem) return nullptr;

    std::string clean_name = "";
    std::string clean_label = "";
    int sIdx = ParseWindScenarioIndex(scenario_str, &clean_name, &clean_label);
    double target_year = ParseWindTargetYear(period_str);

    int target_q = 50;
    if (quantile_str.find("15") != std::string::npos) target_q = 15;
    else if (quantile_str.find("85") != std::string::npos) target_q = 85;
    else target_q = 50;

    // 1. Determine bounding box of reference DEM in EPSG:4326
    FFLngLatBox box = MapLngLatBox(*ref_dem, 0.25);
    double min_lng = box.min_lng, max_lng = box.max_lng, min_lat = box.min_lat, max_lat = box.max_lat;

    double buffer = 0.50; // Buffer to guarantee CMIP6 cell coverage (~0.25 - 1.0 degree grid)
    double req_ulx = std::max(-180.0, min_lng - buffer);
    double req_brx = std::min(180.0, max_lng + buffer);
    double req_uly = std::min(90.0, max_lat + buffer);
    double req_bry = std::max(-90.0, min_lat - buffer);

    auto build_cog_url = [&](const std::string& rel_path) -> std::string { return FFCogUrl(g_wind_climate_cog_base_url, customurl, rel_path, token); };

    std::string rel_cog_path = g_wind_climate_cog_file;
    std::string url_cog = build_cog_url(rel_cog_path);

    // 3 periods (2050, 2070, 2090) x 4 scenarios x 3 quantiles (q15, q50, q85) = 36 bands
    // baseIdx = pIdx * 12 + sIdx * 3 (0-based) -> 1-based band = baseIdx + 1, +2, +3
    int b2050_q15 = 0 * 12 + sIdx * 3 + 1;
    int b2050_q50 = 0 * 12 + sIdx * 3 + 2;
    int b2050_q85 = 0 * 12 + sIdx * 3 + 3;

    int b2070_q15 = 1 * 12 + sIdx * 3 + 1;
    int b2070_q50 = 1 * 12 + sIdx * 3 + 2;
    int b2070_q85 = 1 * 12 + sIdx * 3 + 3;

    int b2090_q15 = 2 * 12 + sIdx * 3 + 1;
    int b2090_q50 = 2 * 12 + sIdx * 3 + 2;
    int b2090_q85 = 2 * 12 + sIdx * 3 + 3;

    FF::coutI << "=================================================================" << std::endl;
    FF::coutI << "[FastWind] Fetching CMIP6 Multi-Model Wind Extreme Projections (COG TIFF)..." << std::endl;
    FF::coutI << "           Scenario:     " << clean_label << " [" << clean_name << "]" << std::endl;
    FF::coutI << "           Target Year:  " << static_cast<int>(std::round(target_year)) << " (Period argument: " << period_str << ")" << std::endl;
    FF::coutI << "           Quantile:     q" << target_q << " (" << (target_q == 50 ? "Median" : (target_q == 15 ? "15th Percentile" : "85th Percentile")) << ")" << std::endl;
    FF::coutI << "           COG Source:   " << url_cog << std::endl;
    FF::coutI << "           Bands (2050): q15=" << b2050_q15 << ", q50=" << b2050_q50 << ", q85=" << b2050_q85 << std::endl;
    FF::coutI << "           Bands (2070): q15=" << b2070_q15 << ", q50=" << b2070_q50 << ", q85=" << b2070_q85 << std::endl;
    FF::coutI << "           Bands (2090): q15=" << b2090_q15 << ", q50=" << b2090_q50 << ", q85=" << b2090_q85 << std::endl;

    auto fetch_cog_band = [&](int band_1based) -> std::shared_ptr<GeoMapf> {
        COG::COGTiff cog(url_cog, token);
        if (!cog.Initialize()) return nullptr;
        double dx = std::abs(cog.GetDx());
        double dy = std::abs(cog.GetDy());
        if (dx <= 0.0) dx = 0.25;
        if (dy <= 0.0) dy = 0.25;
        int out_w = std::max(2, static_cast<int>(std::ceil(std::abs(req_brx - req_ulx) / dx)));
        int out_h = std::max(2, static_cast<int>(std::ceil(std::abs(req_uly - req_bry) / dy)));
        return cog.GetRegion(req_ulx, req_uly, req_brx, req_bry, out_w, out_h, 0, band_1based);
    };

    auto fut_2050_q50 = std::async(std::launch::async, fetch_cog_band, b2050_q50);
    auto fut_2070_q50 = std::async(std::launch::async, fetch_cog_band, b2070_q50);
    auto fut_2090_q50 = std::async(std::launch::async, fetch_cog_band, b2090_q50);

    auto fut_2050_q15 = std::async(std::launch::async, fetch_cog_band, b2050_q15);
    auto fut_2070_q15 = std::async(std::launch::async, fetch_cog_band, b2070_q15);
    auto fut_2090_q15 = std::async(std::launch::async, fetch_cog_band, b2090_q15);

    auto fut_2050_q85 = std::async(std::launch::async, fetch_cog_band, b2050_q85);
    auto fut_2070_q85 = std::async(std::launch::async, fetch_cog_band, b2070_q85);
    auto fut_2090_q85 = std::async(std::launch::async, fetch_cog_band, b2090_q85);

    auto r2050_q50 = fut_2050_q50.get();
    auto r2070_q50 = fut_2070_q50.get();
    auto r2090_q50 = fut_2090_q50.get();
    auto r2050_q15 = fut_2050_q15.get();
    auto r2070_q15 = fut_2070_q15.get();
    auto r2090_q15 = fut_2090_q15.get();
    auto r2050_q85 = fut_2050_q85.get();
    auto r2070_q85 = fut_2070_q85.get();
    auto r2090_q85 = fut_2090_q85.get();

    if (!r2050_q50 || !r2070_q50 || !r2090_q50)
    {
        FF::coutI << "[FastWind] Warning: Failed to fetch CMIP6 wind projection COG bands." << std::endl;
        FF::coutI << "           Falling back to conservative default adjustment (+10%)." << std::endl;
        FF::coutI << "=================================================================" << std::endl;
        return nullptr;
    }

    auto get_mean_val = [](const std::shared_ptr<GeoMapf>& m) -> double {
        if (!m) return 1.0;
        double sum = 0.0;
        int count = 0;
        for (int r = 0; r < m->nrRows(); ++r) {
            for (int c = 0; c < m->nrCols(); ++c) {
                float v = m->data[r][c];
                if (!pcr::isMV(v) && std::isfinite(v) && v > 0.0f && v <= 10.0f && v > -9000.0f) {
                    sum += v;
                    count++;
                }
            }
        }
        return count > 0 ? (sum / count) : 1.0;
    };

    double m50_50 = get_mean_val(r2050_q50);
    double m70_50 = get_mean_val(r2070_q50);
    double m90_50 = get_mean_val(r2090_q50);

    double m50_15 = r2050_q15 ? get_mean_val(r2050_q15) : m50_50 * 0.98;
    double m70_15 = r2070_q15 ? get_mean_val(r2070_q15) : m70_50 * 0.98;
    double m90_15 = r2090_q15 ? get_mean_val(r2090_q15) : m90_50 * 0.98;

    double m50_85 = r2050_q85 ? get_mean_val(r2050_q85) : m50_50 * 1.02;
    double m70_85 = r2070_q85 ? get_mean_val(r2070_q85) : m70_50 * 1.02;
    double m90_85 = r2090_q85 ? get_mean_val(r2090_q85) : m90_50 * 1.02;

    std::vector<double> x_anchors = {2020.0, 2050.0, 2070.0, 2090.0};
    spline s_domain_q15(x_anchors, {1.0, m50_15, m70_15, m90_15});
    spline s_domain_q50(x_anchors, {1.0, m50_50, m70_50, m90_50});
    spline s_domain_q85(x_anchors, {1.0, m50_85, m70_85, m90_85});

    double dom_q15 = s_domain_q15(target_year);
    double dom_q50 = s_domain_q50(target_year);
    double dom_q85 = s_domain_q85(target_year);

    double selected_dom_ratio = (target_q == 15 ? dom_q15 : (target_q == 85 ? dom_q85 : dom_q50));
    double selected_chg = (selected_dom_ratio - 1.0) * 100.0;
    double chg_15 = (dom_q15 - 1.0) * 100.0;
    double chg_50 = (dom_q50 - 1.0) * 100.0;
    double chg_85 = (dom_q85 - 1.0) * 100.0;

    double pressure_ratio = selected_dom_ratio * selected_dom_ratio;
    double pressure_chg = (pressure_ratio - 1.0) * 100.0;
    double damage_ratio = selected_dom_ratio * selected_dom_ratio * selected_dom_ratio;
    double damage_chg = (damage_ratio - 1.0) * 100.0;

    char buf[128];
    auto fmt_pct = [&](double pct) -> std::string {
        snprintf(buf, sizeof(buf), "%+.2f%%", pct);
        return std::string(buf);
    };

    FF::coutI << "-----------------------------------------------------------------" << std::endl;
    FF::coutI << "[FastWind] Multi-Model Ensemble Extreme Wind Projections Summary:" << std::endl;
    FF::coutI << "           - 2020 (Historical Baseline): ratio = 1.0000 (+0.00%)" << std::endl;
    FF::coutI << "           - 2050 (Mid-Century ~2050):   q15=" << m50_15 << " (" << fmt_pct((m50_15-1.0)*100.0) << "), "
              << "q50=" << m50_50 << " (" << fmt_pct((m50_50-1.0)*100.0) << "), "
              << "q85=" << m50_85 << " (" << fmt_pct((m50_85-1.0)*100.0) << ")" << std::endl;
    FF::coutI << "           - 2070 (Late-Century ~2070):  q15=" << m70_15 << " (" << fmt_pct((m70_15-1.0)*100.0) << "), "
              << "q50=" << m70_50 << " (" << fmt_pct((m70_50-1.0)*100.0) << "), "
              << "q85=" << m70_85 << " (" << fmt_pct((m70_85-1.0)*100.0) << ")" << std::endl;
    FF::coutI << "           - 2090 (End-Century ~2090):   q15=" << m90_15 << " (" << fmt_pct((m90_15-1.0)*100.0) << "), "
              << "q50=" << m90_50 << " (" << fmt_pct((m90_50-1.0)*100.0) << "), "
              << "q85=" << m90_85 << " (" << fmt_pct((m90_85-1.0)*100.0) << ")" << std::endl;
    FF::coutI << "-----------------------------------------------------------------" << std::endl;
    FF::coutI << "[FastWind] Spline-Interpolated Climate Adjustment for Year " << static_cast<int>(std::round(target_year)) << ":" << std::endl;
    FF::coutI << "           Selected Wind Scaling Factor (q" << target_q << "): " << selected_dom_ratio << " (" << fmt_pct(selected_chg) << ")" << std::endl;
    FF::coutI << "           Complete Quantile Distribution at Year " << static_cast<int>(std::round(target_year)) << ":" << std::endl;
    FF::coutI << "             - q15 (15th percentile): " << dom_q15 << " (" << fmt_pct(chg_15) << ")" << std::endl;
    FF::coutI << "             - q50 (median):          " << dom_q50 << " (" << fmt_pct(chg_50) << ")" << std::endl;
    FF::coutI << "             - q85 (85th percentile): " << dom_q85 << " (" << fmt_pct(chg_85) << ")" << std::endl;
    FF::coutI << "           Dynamic Wind Pressure Ratio (~v^2):  " << pressure_ratio << " (" << fmt_pct(pressure_chg) << ")" << std::endl;
    FF::coutI << "           Structural Wind Damage Ratio (~v^3): " << damage_ratio << " (" << fmt_pct(damage_chg) << ")" << std::endl;

    // 2. Perform per-cell cubic spline interpolation across the regional map
    int out_w = r2050_q50->nrCols();
    int out_h = r2050_q50->nrRows();
    if (r2050_q50->projectionstring().empty()) r2050_q50->SetProjection(GeoProjection::GetFromEPSG(4326));

    std::unique_ptr<GeoMapf> region_factor(r2050_q50->GetCopy());
    int valid_cells = 0;

    for (int r = 0; r < out_h; ++r)
    {
        for (int c = 0; c < out_w; ++c)
        {
            float v50 = (target_q == 15 ? (r2050_q15 ? r2050_q15->data[r][c] : r2050_q50->data[r][c]) :
                        (target_q == 85 ? (r2050_q85 ? r2050_q85->data[r][c] : r2050_q50->data[r][c]) :
                                          r2050_q50->data[r][c]));
            float v70 = (target_q == 15 ? (r2070_q15 ? r2070_q15->data[r][c] : r2070_q50->data[r][c]) :
                        (target_q == 85 ? (r2070_q85 ? r2070_q85->data[r][c] : r2070_q50->data[r][c]) :
                                          r2070_q50->data[r][c]));
            float v90 = (target_q == 15 ? (r2090_q15 ? r2090_q15->data[r][c] : r2090_q50->data[r][c]) :
                        (target_q == 85 ? (r2090_q85 ? r2090_q85->data[r][c] : r2090_q50->data[r][c]) :
                                          r2090_q50->data[r][c]));

            if (pcr::isMV(v50) || pcr::isMV(v70) || pcr::isMV(v90) ||
                !std::isfinite(v50) || !std::isfinite(v70) || !std::isfinite(v90) ||
                v50 <= 0.0f || v70 <= 0.0f || v90 <= 0.0f ||
                v50 > 10.0f || v70 > 10.0f || v90 > 10.0f ||
                v50 <= -9000.0f || v70 <= -9000.0f || v90 <= -9000.0f)
            {
                pcr::setMV(region_factor->data[r][c]);
            }
            else
            {
                std::vector<double> y_cell = {1.0, static_cast<double>(v50), static_cast<double>(v70), static_cast<double>(v90)};
                spline s_cell(x_anchors, y_cell);
                double cell_factor = s_cell(target_year);
                cell_factor = std::max(0.5, std::min(2.5, cell_factor));
                region_factor->data[r][c] = static_cast<float>(cell_factor);
                valid_cells++;
            }
        }
    }

    if (valid_cells > 0)
    {
        MapDataFill(region_factor.get(), std::max(out_h, out_w), 10, false);
        std::shared_ptr<GeoMapf> warped_factor = std::shared_ptr<GeoMapf>(RasterWarpGetCopy(ref_dem.get(), region_factor.get(), "bilinear"));
        if (warped_factor)
        {
            MapDataFill(warped_factor.get(), std::max(warped_factor->nrRows(), warped_factor->nrCols()), 10, false);

            float min_f = 1e30f, max_f = -1e30f;
            double sum_f = 0.0;
            int count_f = 0;
            for (int r = 0; r < warped_factor->nrRows(); ++r) {
                for (int c = 0; c < warped_factor->nrCols(); ++c) {
                    float val = warped_factor->data[r][c];
                    if (!pcr::isMV(val) && std::isfinite(val)) {
                        min_f = std::min(min_f, val);
                        max_f = std::max(max_f, val);
                        sum_f += val;
                        count_f++;
                    }
                }
            }

            FF::coutI << "-----------------------------------------------------------------" << std::endl;
            FF::coutI << "[FastWind] Warped Climate Factor Raster to DEM Resolution ("
                      << warped_factor->nrRows() << "x" << warped_factor->nrCols() << "):" << std::endl;
            if (count_f > 0) {
                double mean_f = sum_f / count_f;
                FF::coutI << "           Domain Mean Factor: " << mean_f << " (" << fmt_pct((mean_f - 1.0) * 100.0) << ")" << std::endl;
                FF::coutI << "           Domain Min Factor:  " << min_f  << " (" << fmt_pct((min_f - 1.0) * 100.0) << ")" << std::endl;
                FF::coutI << "           Domain Max Factor:  " << max_f  << " (" << fmt_pct((max_f - 1.0) * 100.0) << ")" << std::endl;
            }
            FF::coutI << "=================================================================" << std::endl;
            return warped_factor;
        }
    }

    FF::coutI << "[FastWind] Regional cells had no valid terrestrial data; applying domain scalar factor: "
              << selected_dom_ratio << std::endl;
    FF::coutI << "=================================================================" << std::endl;
    return ref_dem->GetCopySP(static_cast<float>(selected_dom_ratio));
}
