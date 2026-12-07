// FastHail: the hail sizes (ERA5-Land GEV), their change with the climate and the storm winds (declared in fastmodelhail.h)
#include "fastmodelhail.h"

std::shared_ptr<GeoMapf> FHA_FetchCogBandRegion(
    const std::string& rel_path,
    const std::string& token,
    const std::string& customurl,
    double req_ulx_deg, double req_uly_deg, double req_brx_deg, double req_bry_deg,
    int band_1based)
{
    std::string url = FHA_BuildCogUrl(rel_path, token, customurl);
    COG::COGTiff cog(url, token);
    if (!cog.Initialize())
    {
        return nullptr;
    }

    double dx = std::abs(cog.GetDx());
    double dy = std::abs(cog.GetDy());
    if (dx <= 0.0) dx = 0.1;
    if (dy <= 0.0) dy = 0.1;

    bool is_web_mercator = (dx > 100.0);

    double q_ulx = req_ulx_deg;
    double q_uly = req_uly_deg;
    double q_brx = req_brx_deg;
    double q_bry = req_bry_deg;

    if (is_web_mercator)
    {
        FHA_LonLatToWebMercator(req_ulx_deg, req_uly_deg, q_ulx, q_uly);
        FHA_LonLatToWebMercator(req_brx_deg, req_bry_deg, q_brx, q_bry);
        q_ulx -= 2.0 * dx;
        q_brx += 2.0 * dx;
        q_uly += 2.0 * dy;
        q_bry -= 2.0 * dy;
    }

    int out_w = std::max(2, static_cast<int>(std::ceil(std::abs(q_brx - q_ulx) / dx)));
    int out_h = std::max(2, static_cast<int>(std::ceil(std::abs(q_uly - q_bry) / dy)));

    auto region = cog.GetRegion(q_ulx, q_uly, q_brx, q_bry, out_w, out_h, 0, band_1based);
    if (!region || region->nrCols() <= 0 || region->nrRows() <= 0)
    {
        return nullptr;
    }

    if (region->projectionstring().empty())
    {
        region->SetProjection(GeoProjection::GetFromEPSG(is_web_mercator ? 3857 : 4326));
    }

    return region;
}

void LogDomainHailStats(const std::shared_ptr<GeoMapf>& hail_map, double return_period)
{
    if (!hail_map) return;

    float min_d = 1e30f;
    float max_d = -1e30f;
    double sum_d = 0.0;
    int count_d = 0;

    for (int r = 0; r < hail_map->nrRows(); ++r)
    {
        for (int c = 0; c < hail_map->nrCols(); ++c)
        {
            float val = hail_map->data[r][c];
            if (!pcr::isMV(val) && std::isfinite(val))
            {
                min_d = std::min(min_d, val);
                max_d = std::max(max_d, val);
                sum_d += val;
                count_d++;
            }
        }
    }

    if (count_d > 0)
    {
        double mean_d = sum_d / count_d;
        FF::coutI << "=================================================================" << std::endl;
        FF::coutI << "[FastHail] Domain ERA5-Land AI-Bias-Corrected GEV Hail Size (" << return_period << "-year return period):" << std::endl;
        FF::coutI << "           Mean: " << mean_d << " cm  (" << (mean_d * 10.0) << " mm)" << std::endl;
        FF::coutI << "           Min:  " << min_d  << " cm  (" << (min_d  * 10.0) << " mm)" << std::endl;
        FF::coutI << "           Max:  " << max_d  << " cm  (" << (max_d  * 10.0) << " mm)" << std::endl;
        FF::coutI << "           Valid cells: " << count_d << " (" << hail_map->nrRows() << "x" << hail_map->nrCols() << ")" << std::endl;
        FF::coutI << "=================================================================" << std::endl;
    }
}

std::shared_ptr<GeoMapf> FetchERA5LGEVHailSize(
    const std::shared_ptr<GeoMapf>& ref_dem,
    double return_period,
    bool use_direct_rp,
    const std::string& token,
    const std::string& customurl)
{
    if (!ref_dem) return nullptr;

    double req_ulx = 0.0, req_uly = 0.0, req_brx = 0.0, req_bry = 0.0;
    FHA_GetDemBoundsDeg(ref_dem, 0.35, req_ulx, req_uly, req_brx, req_bry);

    double matched_rp = 50.0;
    std::string rp_cog_path = FHA_GetClosestReturnLevelCogPath(return_period, &matched_rp);

    // 1. If user requested Direct Poisson-Mixture (-direct) and return_period matches a standard RP, try Band 2 first
    if (use_direct_rp && std::abs(return_period - matched_rp) < 1e-2)
    {
        FF::coutI << "[FastHail] Fetching Direct Poisson-Mixture hail size return level (" << matched_rp
                  << "-year, Band 2) from " << rp_cog_path << "..." << std::endl;
        auto region_dir = FHA_FetchCogBandRegion(rp_cog_path, token, customurl, req_ulx, req_uly, req_brx, req_bry, 2);
        if (region_dir)
        {
            int valid_cnt = 0;
            for (int r = 0; r < region_dir->nrRows(); ++r)
            {
                for (int c = 0; c < region_dir->nrCols(); ++c)
                {
                    float v = region_dir->data[r][c];
                    if (pcr::isMV(v) || !std::isfinite(v) || v <= -9000.0f || v < 0.0f)
                    {
                        pcr::setMV(region_dir->data[r][c]);
                    }
                    else
                    {
                        valid_cnt++;
                    }
                }
            }
            if (valid_cnt > 0)
            {
                MapDataFill(region_dir.get(), std::max(region_dir->nrRows(), region_dir->nrCols()), 10, false);
                std::shared_ptr<GeoMapf> warped = std::shared_ptr<GeoMapf>(RasterWarpGetCopy(ref_dem.get(), region_dir.get(), "bilinear"));
                if (warped)
                {
                    MapDataFill(warped.get(), std::max(warped->nrRows(), warped->nrCols()), 10, false);
                    return warped;
                }
            }
        }
    }

    // 2. Primary Path: Fetch 3-band GEV parameters from era5l_hail/hail_size_gev_parameters.tif
    // Band 1: gev_shape_xi, Band 2: gev_location_cm, Band 3: gev_scale_cm
    std::string url_gev = FHA_BuildCogUrl(FastHailModel::kHailGevParamsCog, token, customurl);
    FF::coutI << "[FastHail] Fetching ERA5-Land AI-Bias-Corrected GEV hail parameters via COG TIFF for "
              << return_period << "-year return period..." << std::endl;
    FF::coutI << "           GEV Parameters COG (3 bands: xi, mu_cm, sigma_cm): " << url_gev << std::endl;

    auto fut_xi = std::async(std::launch::async, [&]() {
        return FHA_FetchCogBandRegion(FastHailModel::kHailGevParamsCog, token, customurl, req_ulx, req_uly, req_brx, req_bry, 1);
    });
    auto fut_mu = std::async(std::launch::async, [&]() {
        return FHA_FetchCogBandRegion(FastHailModel::kHailGevParamsCog, token, customurl, req_ulx, req_uly, req_brx, req_bry, 2);
    });
    auto fut_sigma = std::async(std::launch::async, [&]() {
        return FHA_FetchCogBandRegion(FastHailModel::kHailGevParamsCog, token, customurl, req_ulx, req_uly, req_brx, req_bry, 3);
    });

    auto region_xi = fut_xi.get();
    auto region_mu = fut_mu.get();
    auto region_sigma = fut_sigma.get();

    if (region_xi && region_mu && region_sigma &&
        region_xi->nrRows() == region_mu->nrRows() && region_xi->nrCols() == region_mu->nrCols() &&
        region_xi->nrRows() == region_sigma->nrRows() && region_xi->nrCols() == region_sigma->nrCols())
    {
        int out_h = region_mu->nrRows();
        int out_w = region_mu->nrCols();
        std::unique_ptr<GeoMapf> region_hail_cm(region_mu->GetCopy());
        int valid_cells = 0;

        for (int r = 0; r < out_h; ++r)
        {
            for (int c = 0; c < out_w; ++c)
            {
                float xi = region_xi->data[r][c];
                float mu = region_mu->data[r][c];
                float sigma = region_sigma->data[r][c];

                if (pcr::isMV(xi) || pcr::isMV(mu) || pcr::isMV(sigma) ||
                    xi <= -9000.0f || mu <= -9000.0f || sigma <= -9000.0f ||
                    !std::isfinite(xi) || !std::isfinite(mu) || !std::isfinite(sigma) ||
                    sigma <= 0.0f)
                {
                    pcr::setMV(region_hail_cm->data[r][c]);
                }
                else
                {
                    double d_cm = FastHailModel::evaluateGEVHailDiameterCm(
                        static_cast<double>(xi),
                        static_cast<double>(mu),
                        static_cast<double>(sigma),
                        return_period);
                    region_hail_cm->data[r][c] = static_cast<float>(d_cm);
                    valid_cells++;
                }
            }
        }

        if (valid_cells > 0)
        {
            FF::coutI << "[FastHail] Evaluated GEV hail diameter directly from parameters for " << valid_cells
                      << " regional cells (" << out_h << "x" << out_w << ")." << std::endl;
            MapDataFill(region_hail_cm.get(), std::max(out_h, out_w), 10, false);
            std::shared_ptr<GeoMapf> warped_hail = std::shared_ptr<GeoMapf>(RasterWarpGetCopy(ref_dem.get(), region_hail_cm.get(), "bilinear"));
            if (warped_hail)
            {
                MapDataFill(warped_hail.get(), std::max(warped_hail->nrRows(), warped_hail->nrCols()), 10, false);
                FF::coutI << "[FastHail] Warped ERA5-Land GEV hail size to DEM resolution ("
                          << warped_hail->nrRows() << "x" << warped_hail->nrCols() << ")." << std::endl;
                return warped_hail;
            }
        }
        else
        {
            FF::coutI << "[FastHail] Warning: Fetched GEV hail parameter region contains no valid cells." << std::endl;
        }
    }
    else
    {
        FF::coutI << "[FastHail] Could not initialize GEV parameter COG bands." << std::endl;
    }

    // 3. Fallback: Try pre-computed return level COG (Band 1 = GEV, Band 2 = Direct Poisson-Mixture)
    int fb_band = use_direct_rp ? 2 : 1;
    FF::coutI << "[FastHail] Attempting pre-computed return period raster fallback: " << rp_cog_path
              << " (Band " << fb_band << ")..." << std::endl;
    auto region_rp = FHA_FetchCogBandRegion(rp_cog_path, token, customurl, req_ulx, req_uly, req_brx, req_bry, fb_band);
    if (region_rp)
    {
        int valid_count = 0;
        for (int r = 0; r < region_rp->nrRows(); ++r)
        {
            for (int c = 0; c < region_rp->nrCols(); ++c)
            {
                float val = region_rp->data[r][c];
                if (pcr::isMV(val) || val <= -9000.0f || !std::isfinite(val) || val < 0.0f)
                {
                    pcr::setMV(region_rp->data[r][c]);
                }
                else
                {
                    valid_count++;
                }
            }
        }

        if (valid_count > 0)
        {
            MapDataFill(region_rp.get(), std::max(region_rp->nrRows(), region_rp->nrCols()), 10, false);
            std::shared_ptr<GeoMapf> warped_hail = std::shared_ptr<GeoMapf>(RasterWarpGetCopy(ref_dem.get(), region_rp.get(), "bilinear"));
            if (warped_hail)
            {
                MapDataFill(warped_hail.get(), std::max(warped_hail->nrRows(), warped_hail->nrCols()), 10, false);
                FF::coutI << "[FastHail] Warped pre-computed return period hail size to DEM resolution." << std::endl;
                return warped_hail;
            }
        }
    }

    return nullptr;
}

std::shared_ptr<GeoMapf> FetchHailClimateRelChangeMap(
    const std::shared_ptr<GeoMapf>& ref_dem,
    const std::string& rel_cog_path,
    const std::string& scenario_str,
    const std::string& period_str,
    const std::string& quantile_str,
    const std::string& token,
    const std::string& customurl)
{
    if (!ref_dem) return nullptr;

    std::string clean_name = "";
    std::string clean_label = "";
    int sIdx = ParseHailScenarioIndex(scenario_str, &clean_name, &clean_label);

    std::string clean_quant = "";
    int qIdx = ParseHailQuantileIndex(quantile_str, &clean_quant);

    double target_year = ParseHailTargetYear(period_str);

    double req_ulx = 0.0, req_uly = 0.0, req_brx = 0.0, req_bry = 0.0;
    FHA_GetDemBoundsDeg(ref_dem, 0.50, req_ulx, req_uly, req_brx, req_bry);

    // 48-band indexing: Band (1-based) = hIdx * 12 + sIdx * 3 + qIdx + 1, where hIdx = 0..3 (2040, 2060, 2080, 2100)
    int b2040 = FastHailModel::getClimateBand1Based(0, sIdx, qIdx);
    int b2060 = FastHailModel::getClimateBand1Based(1, sIdx, qIdx);
    int b2080 = FastHailModel::getClimateBand1Based(2, sIdx, qIdx);
    int b2100 = FastHailModel::getClimateBand1Based(3, sIdx, qIdx);

    FF::coutI << "=================================================================" << std::endl;
    FF::coutI << "[FastHail] Fetching CMIP6 48-Band Hail Climate Relative Change (" << rel_cog_path << ")..." << std::endl;
    FF::coutI << "           Scenario:     " << clean_label << " [" << clean_name << "]" << std::endl;
    FF::coutI << "           Target Year:  " << static_cast<int>(std::round(target_year)) << " (Quantile: " << clean_quant << ")" << std::endl;
    FF::coutI << "           Bands (2040/2060/2080/2100): " << b2040 << ", " << b2060 << ", " << b2080 << ", " << b2100 << std::endl;

    auto fut_2040 = std::async(std::launch::async, [&]() {
        return FHA_FetchCogBandRegion(rel_cog_path, token, customurl, req_ulx, req_uly, req_brx, req_bry, b2040);
    });
    auto fut_2060 = std::async(std::launch::async, [&]() {
        return FHA_FetchCogBandRegion(rel_cog_path, token, customurl, req_ulx, req_uly, req_brx, req_bry, b2060);
    });
    auto fut_2080 = std::async(std::launch::async, [&]() {
        return FHA_FetchCogBandRegion(rel_cog_path, token, customurl, req_ulx, req_uly, req_brx, req_bry, b2080);
    });
    auto fut_2100 = std::async(std::launch::async, [&]() {
        return FHA_FetchCogBandRegion(rel_cog_path, token, customurl, req_ulx, req_uly, req_brx, req_bry, b2100);
    });

    auto r2040 = fut_2040.get();
    auto r2060 = fut_2060.get();
    auto r2080 = fut_2080.get();
    auto r2100 = fut_2100.get();

    if (!r2040 || !r2060 || !r2080 || !r2100)
    {
        FF::coutI << "[FastHail] Warning: Could not fetch 48-band climate relative change COG from network." << std::endl;
        FF::coutI << "=================================================================" << std::endl;
        return nullptr;
    }

    int out_h = r2040->nrRows();
    int out_w = r2040->nrCols();
    std::unique_ptr<GeoMapf> region_rel(r2040->GetCopy());
    int valid_cnt = 0;

    for (int r = 0; r < out_h; ++r)
    {
        for (int c = 0; c < out_w; ++c)
        {
            float v40 = r2040->data[r][c];
            float v60 = r2060->data[r][c];
            float v80 = r2080->data[r][c];
            float v00 = r2100->data[r][c];

            auto is_missing = [](float val) {
                return pcr::isMV(val) || !std::isfinite(val) || val <= -9000.0f;
            };

            if (is_missing(v40) && is_missing(v60) && is_missing(v80) && is_missing(v00))
            {
                pcr::setMV(region_rel->data[r][c]);
            }
            else
            {
                double d40 = is_missing(v40) ? 0.0 : static_cast<double>(v40);
                double d60 = is_missing(v60) ? d40 : static_cast<double>(v60);
                double d80 = is_missing(v80) ? d60 : static_cast<double>(v80);
                double d00 = is_missing(v00) ? d80 : static_cast<double>(v00);

                double rel = FastHailModel::interpolateHailClimateRelChange(target_year, d40, d60, d80, d00);
                region_rel->data[r][c] = static_cast<float>( std::clamp(rel, -0.95, 5.0) );
                valid_cnt++;
            }
        }
    }

    if (valid_cnt == 0)
    {
        return nullptr;
    }

    MapDataFill(region_rel.get(), std::max(out_h, out_w), 10, false);
    std::shared_ptr<GeoMapf> warped_rel = std::shared_ptr<GeoMapf>(RasterWarpGetCopy(ref_dem.get(), region_rel.get(), "bilinear"));
    if (warped_rel)
    {
        MapDataFill(warped_rel.get(), std::max(warped_rel->nrRows(), warped_rel->nrCols()), 10, false);
        double sum_rel = 0.0;
        int cnt = 0;
        for (int r = 0; r < warped_rel->nrRows(); ++r)
        {
            for (int c = 0; c < warped_rel->nrCols(); ++c)
            {
                float v = warped_rel->data[r][c];
                if (!pcr::isMV(v) && std::isfinite(v))
                {
                    sum_rel += v;
                    cnt++;
                }
            }
        }
        if (cnt > 0)
        {
            FF::coutI << "[FastHail] Domain Mean Climate Relative Change (" << static_cast<int>(std::round(target_year))
                      << "): " << (sum_rel / cnt) * 100.0 << " %" << std::endl;
        }
        FF::coutI << "=================================================================" << std::endl;
        return warped_rel;
    }

    return nullptr;
}

std::shared_ptr<GeoMapf> FetchHailOccurrenceProduct(
    const std::shared_ptr<GeoMapf>& ref_dem,
    const std::string& cog_rel_path,
    double threshold_cm,
    const std::string& token,
    const std::string& customurl)
{
    if (!ref_dem) return nullptr;

    double req_ulx = 0.0, req_uly = 0.0, req_brx = 0.0, req_bry = 0.0;
    FHA_GetDemBoundsDeg(ref_dem, 0.35, req_ulx, req_uly, req_brx, req_bry);

    double matched_thresh = 5.0;
    int band_1based = FastHailModel::getThresholdBand1Based(threshold_cm, &matched_thresh);

    FF::coutI << "[FastHail] Fetching hail occurrence product (" << cog_rel_path
              << ", threshold >= " << matched_thresh << " cm, Band " << band_1based << ")..." << std::endl;

    auto reg = FHA_FetchCogBandRegion(cog_rel_path, token, customurl, req_ulx, req_uly, req_brx, req_bry, band_1based);
    if (!reg) return nullptr;

    int valid_cnt = 0;
    for (int r = 0; r < reg->nrRows(); ++r)
    {
        for (int c = 0; c < reg->nrCols(); ++c)
        {
            float v = reg->data[r][c];
            if (pcr::isMV(v) || !std::isfinite(v) || v <= -9000.0f || v < 0.0f)
            {
                pcr::setMV(reg->data[r][c]);
            }
            else
            {
                valid_cnt++;
            }
        }
    }
    if (valid_cnt == 0) return nullptr;

    MapDataFill(reg.get(), std::max(reg->nrRows(), reg->nrCols()), 10, false);
    std::shared_ptr<GeoMapf> warped = std::shared_ptr<GeoMapf>(RasterWarpGetCopy(ref_dem.get(), reg.get(), "bilinear"));
    if (warped)
    {
        MapDataFill(warped.get(), std::max(warped->nrRows(), warped->nrCols()), 10, false);
    }
    return warped;
}

std::shared_ptr<GeoMapf> FetchERA5LStormWindSpeed(
    const std::shared_ptr<GeoMapf>& ref_dem,
    double wind_return_period,
    const std::string& token,
    const std::string& customurl)
{
    if (!ref_dem) return nullptr;

    double req_ulx = 0.0, req_uly = 0.0, req_brx = 0.0, req_bry = 0.0;
    FHA_GetDemBoundsDeg(ref_dem, 0.35, req_ulx, req_uly, req_brx, req_bry);

    FF::coutI << "[FastHail] Fetching co-occurring storm wind speed (" << wind_return_period
              << "-year return period) from era5l_wind GEV COGs..." << std::endl;

    auto fut_xi = std::async(std::launch::async, [&]() {
        return FHA_FetchCogBandRegion("era5l_wind/corr_omnidirectional_gev_xi.tif", token, customurl, req_ulx, req_uly, req_brx, req_bry, 1);
    });
    auto fut_alpha = std::async(std::launch::async, [&]() {
        return FHA_FetchCogBandRegion("era5l_wind/corr_omnidirectional_gev_alpha.tif", token, customurl, req_ulx, req_uly, req_brx, req_bry, 1);
    });
    auto fut_k = std::async(std::launch::async, [&]() {
        return FHA_FetchCogBandRegion("era5l_wind/corr_omnidirectional_gev_k.tif", token, customurl, req_ulx, req_uly, req_brx, req_bry, 1);
    });

    auto reg_xi = fut_xi.get();
    auto reg_alpha = fut_alpha.get();
    auto reg_k = fut_k.get();

    if (reg_xi && reg_alpha && reg_k &&
        reg_xi->nrRows() == reg_alpha->nrRows() && reg_xi->nrCols() == reg_alpha->nrCols() &&
        reg_xi->nrRows() == reg_k->nrRows() && reg_xi->nrCols() == reg_k->nrCols())
    {
        int out_h = reg_xi->nrRows();
        int out_w = reg_xi->nrCols();
        std::unique_ptr<GeoMapf> wind_grid(reg_xi->GetCopy());

        double Tr = std::max(1.001, wind_return_period);
        double y = -std::log(1.0 - 1.0 / Tr);
        int valid_cells = 0;

        for (int r = 0; r < out_h; ++r)
        {
            for (int c = 0; c < out_w; ++c)
            {
                float xi = reg_xi->data[r][c];
                float alpha = reg_alpha->data[r][c];
                float k = reg_k->data[r][c];

                if (pcr::isMV(xi) || pcr::isMV(alpha) || pcr::isMV(k) ||
                    xi <= -9000.0f || alpha <= -9000.0f || k <= -9000.0f ||
                    !std::isfinite(xi) || !std::isfinite(alpha) || !std::isfinite(k) ||
                    alpha <= 0.0f)
                {
                    pcr::setMV(wind_grid->data[r][c]);
                }
                else
                {
                    // Hosking (lmom) GEV convention used by era5l_wind
                    double val = 0.0;
                    if (std::abs(k) < 1e-6f)
                    {
                        val = static_cast<double>(xi) - static_cast<double>(alpha) * std::log(y);
                    }
                    else
                    {
                        val = static_cast<double>(xi) + (static_cast<double>(alpha) / static_cast<double>(k)) * (1.0 - std::pow(y, static_cast<double>(k)));
                    }
                    if (std::isfinite(val) && val > 0.0 && val < 120.0)
                    {
                        wind_grid->data[r][c] = static_cast<float>(val);
                        valid_cells++;
                    }
                    else
                    {
                        pcr::setMV(wind_grid->data[r][c]);
                    }
                }
            }
        }

        if (valid_cells > 0)
        {
            MapDataFill(wind_grid.get(), std::max(out_h, out_w), 10, false);
            std::shared_ptr<GeoMapf> warped_wind = std::shared_ptr<GeoMapf>(RasterWarpGetCopy(ref_dem.get(), wind_grid.get(), "bilinear"));
            if (warped_wind)
            {
                MapDataFill(warped_wind.get(), std::max(warped_wind->nrRows(), warped_wind->nrCols()), 10, false);
                FF::coutI << "[FastHail] Warped ERA5-Land " << wind_return_period << "-year storm wind speed to DEM resolution." << std::endl;
                return warped_wind;
            }
        }
    }

    return nullptr;
}
