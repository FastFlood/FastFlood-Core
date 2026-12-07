// FastHeat: the extreme temperatures (ERA5-Land GEV) and their change with the climate (CMIP6) (declared in fastmodelheat.h)
#include "fastmodelheat.h"

void LogDomainTemperatureStats(const std::shared_ptr<GeoMapf>& temp_map, double return_period)
{
    if (!temp_map) return;

    float min_t = 1e30f;
    float max_t = -1e30f;
    double sum_t = 0.0;
    int count_t = 0;

    for (int r = 0; r < temp_map->nrRows(); ++r)
    {
        for (int c = 0; c < temp_map->nrCols(); ++c)
        {
            float val = temp_map->data[r][c];
            if (!pcr::isMV(val) && std::isfinite(val))
            {
                min_t = std::min(min_t, val);
                max_t = std::max(max_t, val);
                sum_t += val;
                count_t++;
            }
        }
    }

    if (count_t > 0)
    {
        double mean_t = sum_t / count_t;
        FF::coutI << "=================================================================" << std::endl;
        FF::coutI << "[FastHeat] Domain ERA5-Land GEV 2m Temperature (" << return_period << "-year return period):" << std::endl;
        FF::coutI << "           Mean: " << mean_t << " C  (" << (mean_t + 273.15) << " K)" << std::endl;
        FF::coutI << "           Min:  " << min_t  << " C  (" << (min_t  + 273.15) << " K)" << std::endl;
        FF::coutI << "           Max:  " << max_t  << " C  (" << (max_t  + 273.15) << " K)" << std::endl;
        FF::coutI << "           Valid cells: " << count_t << " (" << temp_map->nrRows() << "x" << temp_map->nrCols() << ")" << std::endl;
        FF::coutI << "=================================================================" << std::endl;
    }
}

std::shared_ptr<GeoMapf> FetchERA5LGEVTemperature(
    const std::shared_ptr<GeoMapf>& ref_dem,
    double return_period,
    const std::string& token,
    const std::string& customurl)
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

    // 2. Fetch GEV parameter rasters (location_mu, scale_sigma, shape_xi)
    std::string url_mu = build_cog_url("era5l_temp/gev_param_location_mu.tif");
    std::string url_sigma = build_cog_url("era5l_temp/gev_param_scale_sigma.tif");
    std::string url_xi = build_cog_url("era5l_temp/gev_param_shape_xi.tif");

    FF::coutI << "[FastHeat] Fetching ERA5-Land GEV parameter rasters via COG TIFF for "
              << return_period << "-year return period..." << std::endl;
    FF::coutI << "           Location (mu):  " << url_mu << std::endl;
    FF::coutI << "           Scale (sigma):  " << url_sigma << std::endl;
    FF::coutI << "           Shape (xi):     " << url_xi << std::endl;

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

    auto fut_mu = std::async(std::launch::async, fetch_cog_region, url_mu);
    auto fut_sigma = std::async(std::launch::async, fetch_cog_region, url_sigma);
    auto fut_xi = std::async(std::launch::async, fetch_cog_region, url_xi);

    auto region_mu = fut_mu.get();
    auto region_sigma = fut_sigma.get();
    auto region_xi = fut_xi.get();

    if (region_mu && region_sigma && region_xi)
    {
        int out_w = region_mu->nrCols();
        int out_h = region_mu->nrRows();
            if (region_mu->projectionstring().empty()) region_mu->SetProjection(GeoProjection::GetFromEPSG(4326));

            std::unique_ptr<GeoMapf> region_temp_c(region_mu->GetCopy());
            int valid_cells = 0;

            double Tr = std::max(1.0001, return_period);
            double p = 1.0 - (1.0 / Tr);
            double y = -std::log(p);

            for (int r = 0; r < out_h; ++r)
            {
                for (int c = 0; c < out_w; ++c)
                {
                    float mu = region_mu->data[r][c];
                    float sigma = region_sigma->data[r][c];
                    float xi = region_xi->data[r][c];

                    if (pcr::isMV(mu) || pcr::isMV(sigma) || pcr::isMV(xi) ||
                        mu <= -9000.0f || sigma <= -9000.0f || xi <= -9000.0f ||
                        !std::isfinite(mu) || !std::isfinite(sigma) || !std::isfinite(xi) ||
                        sigma <= 0.0f)
                    {
                        pcr::setMV(region_temp_c->data[r][c]);
                    }
                    else
                    {
                        double t_celsius = 0.0;
                        if (std::abs(xi) > 1e-5f)
                        {
                            // Coles (2001) standard EVT quantile: x = mu + (sigma/xi)*((-ln(1 - 1/Tr))^(-xi) - 1)
                            t_celsius = static_cast<double>(mu) + (static_cast<double>(sigma) / static_cast<double>(xi)) * (std::pow(y, -static_cast<double>(xi)) - 1.0);
                        }
                        else
                        {
                            // Gumbel limit
                            t_celsius = static_cast<double>(mu) - static_cast<double>(sigma) * std::log(y);
                        }

                        // ERA5-Land COG TIFF data is in Celsius (guard against legacy Kelvin rasters > 100 K)
                        if (t_celsius > 100.0)
                        {
                            t_celsius -= 273.15;
                        }

                        region_temp_c->data[r][c] = static_cast<float>(t_celsius);
                        valid_cells++;
                    }
                }
            }

            if (valid_cells > 0)
            {
                FF::coutI << "[FastHeat] Evaluated GEV temperature directly from parameters for " << valid_cells
                          << " regional cells (" << out_h << "x" << out_w << ")." << std::endl;
                MapDataFill(region_temp_c.get(), std::max(out_h, out_w), 10, false);
                std::shared_ptr<GeoMapf> warped_temp = std::shared_ptr<GeoMapf>(RasterWarpGetCopy(ref_dem.get(), region_temp_c.get(), "bilinear"));
                if (warped_temp)
                {
                    MapDataFill(warped_temp.get(), std::max(warped_temp->nrRows(), warped_temp->nrCols()), 10, false);
                    FF::coutI << "[FastHeat] Warped ERA5-Land GEV temperature to DEM resolution ("
                              << warped_temp->nrRows() << "x" << warped_temp->nrCols() << ")." << std::endl;
                    return warped_temp;
                }
            }
            else
            {
                FF::coutI << "[FastHeat] Warning: Fetched GEV parameter region contains no valid land cells." << std::endl;
            }
    }
    else
    {
        FF::coutI << "[FastHeat] Could not initialize one or more GEV parameter COG TIFFs." << std::endl;
    }

    // 3. Fallback: Try pre-computed return period rasters if parameters could not be fetched
    const std::vector<double> available_rps = {2.0, 5.0, 10.0, 20.0, 50.0, 100.0, 200.0, 500.0, 1000.0, 10000.0};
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
    std::string rp_file = "era5l_temp/gev_return_" + std::to_string(rp_int) + "yr.tif";
    std::string url_rp = build_cog_url(rp_file);

    FF::coutI << "[FastHeat] Attempting pre-computed return period raster fallback: " << url_rp << "..." << std::endl;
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
                        // ERA5-Land COG TIFF data is in Celsius (guard against legacy Kelvin rasters > 100 K)
                        if (val > 100.0f)
                        {
                            val -= 273.15f;
                        }
                        region_rp->data[r][c] = val;
                        valid_count++;
                    }
                }
            }

            if (valid_count > 0)
            {
                MapDataFill(region_rp.get(), std::max(out_h, out_w), 10, false);
                std::shared_ptr<GeoMapf> warped_temp = std::shared_ptr<GeoMapf>(RasterWarpGetCopy(ref_dem.get(), region_rp.get(), "bilinear"));
                if (warped_temp)
                {
                    MapDataFill(warped_temp.get(), std::max(warped_temp->nrRows(), warped_temp->nrCols()), 10, false);
                    FF::coutI << "[FastHeat] Warped pre-computed return period temperature to DEM resolution." << std::endl;
                    return warped_temp;
                }
            }
        }
    }

    return nullptr;
}

std::shared_ptr<GeoMapf> FetchTemperatureClimateDeltaMap(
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
    int sIdx = ParseHeatScenarioIndex(scenario_str, &clean_name, &clean_label);

    std::string clean_quant = "";
    int qIdx = ParseHeatQuantileIndex(quantile_str, &clean_quant);

    double target_year = ParseHeatTargetYear(period_str);

    // Reference values for missing data / ocean fallback
    double ref_v50 = g_temp_climate_ref_values[0][sIdx][qIdx];
    double ref_v70 = g_temp_climate_ref_values[1][sIdx][qIdx];
    double ref_v90 = g_temp_climate_ref_values[2][sIdx][qIdx];
    double ref_dt_target = InterpolateTemperatureClimateDelta(target_year, ref_v50, ref_v70, ref_v90);

    // Determine bounding box in EPSG:4326
    FFLngLatBox box = MapLngLatBox(*ref_dem, 0.25);
    double min_lng = box.min_lng, max_lng = box.max_lng, min_lat = box.min_lat, max_lat = box.max_lat;

    double buffer = 0.50; // Buffer to guarantee coverage of ERA5-Land cells (~0.05 deg)
    double req_ulx = std::max(-180.0, min_lng - buffer);
    double req_brx = std::min(180.0, max_lng + buffer);
    double req_uly = std::min(90.0, max_lat + buffer);
    double req_bry = std::max(-90.0, min_lat - buffer);

    auto build_cog_url = [&](const std::string& rel_path) -> std::string { return FFCogUrl(g_temp_climate_cog_base_url, customurl, rel_path, token); };

    std::string rel_cog_path = g_temp_climate_cog_file;
    std::string url_cog = build_cog_url(rel_cog_path);

    // Band index formula: 1-based index = pIdx * 12 + sIdx * 3 + qIdx + 1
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
    FF::coutI << "[FastHeat] Fetching ERA5-Land Multi-Model Temperature Projections (COG TIFF)..." << std::endl;
    FF::coutI << "           Scenario:     " << clean_label << " [" << clean_name << "]" << std::endl;
    FF::coutI << "           Target Year:  " << static_cast<int>(std::round(target_year)) << " (Period argument: " << period_str << ")" << std::endl;
    FF::coutI << "           Quantile:     " << clean_quant << " (" << (qIdx == 1 ? "Median" : (qIdx == 0 ? "15th Percentile" : "85th Percentile")) << ")" << std::endl;
    FF::coutI << "           COG Source:   " << url_cog << std::endl;
    FF::coutI << "           Bands (2050): q15=" << b2050_q15 << ", q50=" << b2050_q50 << ", q85=" << b2050_q85 << std::endl;
    FF::coutI << "           Bands (2070): q15=" << b2070_q15 << ", q50=" << b2070_q50 << ", q85=" << b2070_q85 << std::endl;
    FF::coutI << "           Bands (2090): q15=" << b2090_q15 << ", q50=" << b2090_q50 << ", q85=" << b2090_q85 << std::endl;
    FF::coutI << "           Reference Delta-T (" << clean_quant << "):" << std::endl;
    FF::coutI << "             - 2020 (Baseline):  +0.0000 C" << std::endl;
    FF::coutI << "             - 2050 (Mid-Cent):  +" << ref_v50 << " C" << std::endl;
    FF::coutI << "             - 2070 (Late-Cent): +" << ref_v70 << " C" << std::endl;
    FF::coutI << "             - 2090 (End-Cent):  +" << ref_v90 << " C" << std::endl;
    FF::coutI << "             - Target (" << static_cast<int>(std::round(target_year)) << "):      +" << ref_dt_target << " C" << std::endl;

    auto fetch_cog_band = [&](int band_1based) -> std::shared_ptr<GeoMapf> {
        COG::COGTiff cog(url_cog, token);
        if (!cog.Initialize()) return nullptr;
        double dx = std::abs(cog.GetDx());
        double dy = std::abs(cog.GetDy());
        if (dx <= 0.0) dx = 0.05;
        if (dy <= 0.0) dy = 0.05;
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

    auto r50 = (qIdx == 0 ? (r2050_q15 ? r2050_q15 : r2050_q50) : (qIdx == 2 ? (r2050_q85 ? r2050_q85 : r2050_q50) : r2050_q50));
    auto r70 = (qIdx == 0 ? (r2070_q15 ? r2070_q15 : r2070_q50) : (qIdx == 2 ? (r2070_q85 ? r2070_q85 : r2070_q50) : r2070_q50));
    auto r90 = (qIdx == 0 ? (r2090_q15 ? r2090_q15 : r2090_q50) : (qIdx == 2 ? (r2090_q85 ? r2090_q85 : r2090_q50) : r2090_q50));

    if (!r50 || !r70 || !r90)
    {
        FF::coutI << "[FastHeat] Warning: Could not fetch ERA5-Land climate delta-T COG bands from network." << std::endl;
        FF::coutI << "           Falling back to reference delta-T: +" << ref_dt_target << " C." << std::endl;
        FF::coutI << "=================================================================" << std::endl;
        return ref_dem->GetCopySP(static_cast<float>(ref_dt_target));
    }

    auto get_mean_val = [](const std::shared_ptr<GeoMapf>& m, double fallback_val) -> double {
        if (!m) return fallback_val;
        double sum = 0.0;
        int count = 0;
        for (int r = 0; r < m->nrRows(); ++r) {
            for (int c = 0; c < m->nrCols(); ++c) {
                float v = m->data[r][c];
                if (!pcr::isMV(v) && std::isfinite(v) && v > -9000.0f && v >= 0.0f && v <= 20.0f) {
                    sum += v;
                    count++;
                }
            }
        }
        return count > 0 ? (sum / count) : fallback_val;
    };

    double m50_15 = get_mean_val(r2050_q15, g_temp_climate_ref_values[0][sIdx][0]);
    double m50_50 = get_mean_val(r2050_q50, g_temp_climate_ref_values[0][sIdx][1]);
    double m50_85 = get_mean_val(r2050_q85, g_temp_climate_ref_values[0][sIdx][2]);

    double m70_15 = get_mean_val(r2070_q15, g_temp_climate_ref_values[1][sIdx][0]);
    double m70_50 = get_mean_val(r2070_q50, g_temp_climate_ref_values[1][sIdx][1]);
    double m70_85 = get_mean_val(r2070_q85, g_temp_climate_ref_values[1][sIdx][2]);

    double m90_15 = get_mean_val(r2090_q15, g_temp_climate_ref_values[2][sIdx][0]);
    double m90_50 = get_mean_val(r2090_q50, g_temp_climate_ref_values[2][sIdx][1]);
    double m90_85 = get_mean_val(r2090_q85, g_temp_climate_ref_values[2][sIdx][2]);

    double dom_dt_q15 = InterpolateTemperatureClimateDelta(target_year, m50_15, m70_15, m90_15);
    double dom_dt_q50 = InterpolateTemperatureClimateDelta(target_year, m50_50, m70_50, m90_50);
    double dom_dt_q85 = InterpolateTemperatureClimateDelta(target_year, m50_85, m70_85, m90_85);
    double selected_dom_dt = (qIdx == 0 ? dom_dt_q15 : (qIdx == 2 ? dom_dt_q85 : dom_dt_q50));

    FF::coutI << "-----------------------------------------------------------------" << std::endl;
    FF::coutI << "[FastHeat] Multi-Model Ensemble Temperature Projections Summary:" << std::endl;
    FF::coutI << "           - 2020 (Historical Baseline): delta-T = +0.0000 C" << std::endl;
    FF::coutI << "           - 2050 (Mid-Century ~2050):   q15=+" << m50_15 << " C, q50=+" << m50_50 << " C, q85=+" << m50_85 << " C" << std::endl;
    FF::coutI << "           - 2070 (Late-Century ~2070):  q15=+" << m70_15 << " C, q50=+" << m70_50 << " C, q85=+" << m70_85 << " C" << std::endl;
    FF::coutI << "           - 2090 (End-Century ~2090):   q15=+" << m90_15 << " C, q50=+" << m90_50 << " C, q85=+" << m90_85 << " C" << std::endl;
    FF::coutI << "-----------------------------------------------------------------" << std::endl;
    FF::coutI << "[FastHeat] Interpolated Climate Delta-T for Year " << static_cast<int>(std::round(target_year)) << ":" << std::endl;
    FF::coutI << "           Selected Temperature Delta (" << clean_quant << "): +" << selected_dom_dt << " C" << std::endl;
    FF::coutI << "           Full Quantile Distribution at Year " << static_cast<int>(std::round(target_year)) << ":" << std::endl;
    FF::coutI << "             - q15 (15th percentile): +" << dom_dt_q15 << " C" << std::endl;
    FF::coutI << "             - q50 (median):          +" << dom_dt_q50 << " C" << std::endl;
    FF::coutI << "             - q85 (85th percentile): +" << dom_dt_q85 << " C" << std::endl;

    int out_w = r50->nrCols();
    int out_h = r50->nrRows();
    if (r50->projectionstring().empty()) r50->SetProjection(GeoProjection::GetFromEPSG(4326));

    std::unique_ptr<GeoMapf> region_delta(r50->GetCopy());

    for (int r = 0; r < out_h; ++r)
    {
        for (int c = 0; c < out_w; ++c)
        {
            float v50 = r50->data[r][c];
            float v70 = r70->data[r][c];
            float v90 = r90->data[r][c];

            auto is_missing = [](float val) {
                return pcr::isMV(val) || !std::isfinite(val) || val <= -9000.0f;
            };

            if (is_missing(v50)) v50 = static_cast<float>(ref_v50);
            if (is_missing(v70)) v70 = static_cast<float>(ref_v70);
            if (is_missing(v90)) v90 = static_cast<float>(ref_v90);

            double cell_dt = InterpolateTemperatureClimateDelta(target_year, v50, v70, v90);
            cell_dt = std::max(0.0, cell_dt);
            region_delta->data[r][c] = static_cast<float>(cell_dt);
        }
    }

    MapDataFill(region_delta.get(), std::max(out_h, out_w), 10, false);
    std::shared_ptr<GeoMapf> warped_dt = std::shared_ptr<GeoMapf>(RasterWarpGetCopy(ref_dem.get(), region_delta.get(), "bilinear"));
    if (warped_dt)
    {
        MapDataFill(warped_dt.get(), std::max(warped_dt->nrRows(), warped_dt->nrCols()), 10, false);
        for (int r = 0; r < warped_dt->nrRows(); ++r)
        {
            for (int c = 0; c < warped_dt->nrCols(); ++c)
            {
                if (pcr::isMV(warped_dt->data[r][c]) || !std::isfinite(warped_dt->data[r][c]))
                {
                    warped_dt->data[r][c] = static_cast<float>(ref_dt_target);
                }
            }
        }

        float min_dt = 1e30f, max_dt = -1e30f;
        double sum_dt = 0.0;
        int count_dt = 0;
        for (int r = 0; r < warped_dt->nrRows(); ++r) {
            for (int c = 0; c < warped_dt->nrCols(); ++c) {
                float val = warped_dt->data[r][c];
                if (!pcr::isMV(val) && std::isfinite(val)) {
                    min_dt = std::min(min_dt, val);
                    max_dt = std::max(max_dt, val);
                    sum_dt += val;
                    count_dt++;
                }
            }
        }

        FF::coutI << "-----------------------------------------------------------------" << std::endl;
        FF::coutI << "[FastHeat] Warped Climate Delta-T Raster to DEM Resolution ("
                  << warped_dt->nrRows() << "x" << warped_dt->nrCols() << "):" << std::endl;
        if (count_dt > 0) {
            double mean_dt = sum_dt / count_dt;
            FF::coutI << "           Domain Mean Delta-T: +" << mean_dt << " C" << std::endl;
            FF::coutI << "           Domain Min Delta-T:  +" << min_dt  << " C" << std::endl;
            FF::coutI << "           Domain Max Delta-T:  +" << max_dt  << " C" << std::endl;
        }
        FF::coutI << "=================================================================" << std::endl;
        return warped_dt;
    }

    FF::coutI << "[FastHeat] Warping failed; applying uniform domain reference delta-T: +"
              << ref_dt_target << " C" << std::endl;
    FF::coutI << "=================================================================" << std::endl;
    return ref_dem->GetCopySP(static_cast<float>(ref_dt_target));
}
