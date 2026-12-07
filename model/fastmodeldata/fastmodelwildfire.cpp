// FastWildfire: the quantiles of temperature and wind (ERA5-Land) of the weather of fires (declared in fastmodelwildfire.h)
#include "fastmodelwildfire.h"

namespace FWFPrep
{

bool FetchERA5LTemperatureQuantiles(
    const std::shared_ptr<GeoMapf>& ref_dem,
    double r_ext,
    double r_comp,
    const std::string& token,
    const std::string& customurl,
    std::shared_ptr<GeoMapf>& out_t_ext,
    std::shared_ptr<GeoMapf>& out_t_comp)
{
    if (!ref_dem) return false;

    FFLngLatBox box = MapLngLatBox(*ref_dem, 0.1);
    double min_lng = box.min_lng, max_lng = box.max_lng, min_lat = box.min_lat, max_lat = box.max_lat;

    double buffer = 0.25;
    double req_ulx = std::max(-180.0, min_lng - buffer);
    double req_brx = std::min(180.0, max_lng + buffer);
    double req_uly = std::min(90.0, max_lat + buffer);
    double req_bry = std::max(-90.0, min_lat - buffer);

    auto build_cog_url = [&](const std::string& rel_path) -> std::string { return FFCogUrl(g_cog_base_url, customurl, rel_path, token); };

    std::string url_mu = build_cog_url("era5l_temp/gev_param_location_mu.tif");
    std::string url_sigma = build_cog_url("era5l_temp/gev_param_scale_sigma.tif");
    std::string url_xi = build_cog_url("era5l_temp/gev_param_shape_xi.tif");

    FF::coutI << "[FastWildfire] Fetching ERA5-Land Temperature GEV parameters (R_ext="
              << r_ext << " yr, R_comp=" << r_comp << " yr)..." << std::endl;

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

        std::unique_ptr<GeoMapf> reg_text(region_mu->GetCopy());
        std::unique_ptr<GeoMapf> reg_tcomp(region_mu->GetCopy());

        int valid_cells = 0;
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
                    pcr::setMV(reg_text->data[r][c]);
                    pcr::setMV(reg_tcomp->data[r][c]);
                }
                else
                {
                    double qExt = FastWildfireModel::calculateGEVQuantile(r_ext, mu, sigma, xi);
                    double qComp = FastWildfireModel::calculateGEVQuantile(r_comp, mu, sigma, xi);

                    // Kelvin conversion guard
                    if (qExt > 100.0) qExt -= 273.15;
                    if (qComp > 100.0) qComp -= 273.15;

                    reg_text->data[r][c] = static_cast<float>(qExt);
                    reg_tcomp->data[r][c] = static_cast<float>(qComp);
                    valid_cells++;
                }
            }
        }

        if (valid_cells > 0)
        {
            MapDataFill(reg_text.get(), std::max(out_h, out_w), 10, false);
            MapDataFill(reg_tcomp.get(), std::max(out_h, out_w), 10, false);

            out_t_ext = std::shared_ptr<GeoMapf>(RasterWarpGetCopy(ref_dem.get(), reg_text.get(), "bilinear"));
            out_t_comp = std::shared_ptr<GeoMapf>(RasterWarpGetCopy(ref_dem.get(), reg_tcomp.get(), "bilinear"));

            if (out_t_ext && out_t_comp)
            {
                MapDataFill(out_t_ext.get(), std::max(out_t_ext->nrRows(), out_t_ext->nrCols()), 10, false);
                MapDataFill(out_t_comp.get(), std::max(out_t_comp->nrRows(), out_t_comp->nrCols()), 10, false);
                FF::coutI << "[FastWildfire] Successfully warped ERA5-Land Temperature Quantiles to domain resolution." << std::endl;
                return true;
            }
        }
    }
    return false;
}

bool FetchERA5LWindQuantilesForSector(
    const std::shared_ptr<GeoMapf>& ref_dem,
    int sector_idx,
    double r_ext,
    double r_comp,
    const std::string& token,
    const std::string& customurl,
    std::shared_ptr<GeoMapf>& out_w_ext,
    std::shared_ptr<GeoMapf>& out_w_comp)
{
    if (!ref_dem) return false;

    FFLngLatBox box = MapLngLatBox(*ref_dem, 0.1);
    double min_lng = box.min_lng, max_lng = box.max_lng, min_lat = box.min_lat, max_lat = box.max_lat;

    double buffer = 0.25;
    double req_ulx = std::max(-180.0, min_lng - buffer);
    double req_brx = std::min(180.0, max_lng + buffer);
    double req_uly = std::min(90.0, max_lat + buffer);
    double req_bry = std::max(-90.0, min_lat - buffer);

    auto build_cog_url = [&](const std::string& rel_path) -> std::string { return FFCogUrl(g_cog_base_url, customurl, rel_path, token); };

    std::string prefix = GetWindSectorPrefix(sector_idx);
    std::string url_xi = build_cog_url("era5l_wind/" + prefix + "gev_xi.tif");
    std::string url_alpha = build_cog_url("era5l_wind/" + prefix + "gev_alpha.tif");
    std::string url_k = build_cog_url("era5l_wind/" + prefix + "gev_k.tif");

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

        std::unique_ptr<GeoMapf> reg_wext(region_xi->GetCopy());
        std::unique_ptr<GeoMapf> reg_wcomp(region_xi->GetCopy());

        int valid_cells = 0;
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
                    pcr::setMV(reg_wext->data[r][c]);
                    pcr::setMV(reg_wcomp->data[r][c]);
                }
                else
                {
                    // Hosking parameterization: shape_Hosking = -shape_Coles = k
                    // Convert wind speed to km/h (1 m/s = 3.6 km/h)
                    double speed_ext = 0.0;
                    double speed_comp = 0.0;

                    double y_ext = -std::log(1.0 - (1.0 / std::max(1.0001, r_ext)));
                    double y_comp = -std::log(1.0 - (1.0 / std::max(1.0001, r_comp)));

                    if (std::abs(k) > 1e-5f)
                    {
                        speed_ext = static_cast<double>(xi) + (static_cast<double>(alpha) / static_cast<double>(k)) * (1.0 - std::pow(y_ext, static_cast<double>(k)));
                        speed_comp = static_cast<double>(xi) + (static_cast<double>(alpha) / static_cast<double>(k)) * (1.0 - std::pow(y_comp, static_cast<double>(k)));
                    }
                    else
                    {
                        speed_ext = static_cast<double>(xi) - static_cast<double>(alpha) * std::log(y_ext);
                        speed_comp = static_cast<double>(xi) - static_cast<double>(alpha) * std::log(y_comp);
                    }

                    // Convert m/s to km/h
                    reg_wext->data[r][c] = static_cast<float>(std::max(0.1, speed_ext * 3.6));
                    reg_wcomp->data[r][c] = static_cast<float>(std::max(0.1, speed_comp * 3.6));
                    valid_cells++;
                }
            }
        }

        if (valid_cells > 0)
        {
            MapDataFill(reg_wext.get(), std::max(out_h, out_w), 10, false);
            MapDataFill(reg_wcomp.get(), std::max(out_h, out_w), 10, false);

            out_w_ext = std::shared_ptr<GeoMapf>(RasterWarpGetCopy(ref_dem.get(), reg_wext.get(), "bilinear"));
            out_w_comp = std::shared_ptr<GeoMapf>(RasterWarpGetCopy(ref_dem.get(), reg_wcomp.get(), "bilinear"));

            if (out_w_ext && out_w_comp)
            {
                MapDataFill(out_w_ext.get(), std::max(out_w_ext->nrRows(), out_w_ext->nrCols()), 10, false);
                MapDataFill(out_w_comp.get(), std::max(out_w_comp->nrRows(), out_w_comp->nrCols()), 10, false);
                return true;
            }
        }
    }
    return false;
}

} // namespace FWFPrep
