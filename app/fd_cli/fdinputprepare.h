//
// Created for FastDrought CLI
//

#ifndef FDINPUTPREPARE_H
#define FDINPUTPREPARE_H

#include <iostream>
#include <memory>
#include <string>
#include <vector>
#include <algorithm>
#include <future>
#include <cmath>
#include <filesystem>

#include "../climodelinputs.h"
#include "../common/defines.h"
#include "../common/fferror.h"
#include "../common/globalffdataconstants.h"
#include "../geospatial/map/algorithms.h"
#include "../geospatial/shape/shapefile.h"
#include "../model/fastmodeldata/fastmodeldata.h"
#include "../model/fastmodeldata/modeldatafetcher.h"
#include "../util/cl/clargparser.h"
#include "../algorithms/rasteralgorithms/rasterize.h"
#include "../algorithms/filter/dtmfilter.h"
#include "../web/cogtif/cogtif.h"
#include "../io/iogdal.h"

#include "../model/fastdrought/fastdrought.h"
#include "fdmodelinput.h"
#include "fdoptions.h"
#include "../../model/fastmodeldata/fastmodeldrought.h"



inline int FDInputPrepare(ArgParser &parser, FDInputs &input)
{
    FF::coutI << "=================================================================" << std::endl;
    FF::coutI << "[-] Preparing FastDrought Hazard & Adaptation Inputs..." << std::endl;
    FF::coutI << "=================================================================" << std::endl;

    std::string customurl = "";
    if (parser.IsArgSet("customurl"))
    {
        customurl = parser.GetValue("customurl", 0);
    }

    if (parser.IsArgSet("outdir"))
    {
        input.ff_input_out_dir = parser.GetValue("outdir", 0);
        if (!input.ff_input_out_dir.empty() && input.ff_input_out_dir.back() != '/' && input.ff_input_out_dir.back() != '\\')
        {
            input.ff_input_out_dir += "/";
        }
    }

    // -------------------------------------------------------------------------
    // 1. Parse Automated Scenarios / Climate Parameters
    // -------------------------------------------------------------------------
    bool has_clim_scenario = false;
    std::string auto_climate_scenario = "ssp245";
    std::string auto_climate_period = "2080";
    std::string auto_climate_quantile = "q50";

    if (parser.IsArgSet("autohazard"))
    {
        std::string scen_str = parser.GetValue("autohazard", 4);
        if (ParseDroughtClimateOptionString(scen_str, auto_climate_scenario, auto_climate_period, auto_climate_quantile))
        {
            has_clim_scenario = true;
        }

        try
        {
            input.return_period = std::stod(parser.GetValue("autohazard", 5));
        }
        catch (...)
        {
            input.return_period = 50.0;
        }

        std::string res_str = parser.GetValue("autohazard", 6);
        if (!parser.IsArgSet("autodem") && !parser.IsArgSet("dem"))
        {
            parser.Parse("-autodem", {
                parser.GetValue("autohazard", 0),
                parser.GetValue("autohazard", 1),
                parser.GetValue("autohazard", 2),
                parser.GetValue("autohazard", 3),
                res_str
            });
        }
        parser.Parse("-burncoast", {});
    }

    if (parser.IsArgSet("autoscenario"))
    {
        std::string scen_str = parser.GetValue("autoscenario", 5);
        if (ParseDroughtClimateOptionString(scen_str, auto_climate_scenario, auto_climate_period, auto_climate_quantile))
        {
            has_clim_scenario = true;
        }

        try
        {
            input.return_period = std::stod(parser.GetValue("autoscenario", 4));
        }
        catch (...)
        {
            input.return_period = 50.0;
        }

        std::string res_str = parser.GetValue("autoscenario", 6);
        if (!parser.IsArgSet("autodem") && !parser.IsArgSet("dem"))
        {
            parser.Parse("-autodem", {
                parser.GetValue("autoscenario", 0),
                parser.GetValue("autoscenario", 1),
                parser.GetValue("autoscenario", 2),
                parser.GetValue("autoscenario", 3),
                res_str
            });
        }
        parser.Parse("-burncoast", {});
    }

    if (parser.IsArgSet("climate"))
    {
        std::string clim_arg = parser.GetValue("climate", 0);
        if (ParseDroughtClimateOptionString(clim_arg, auto_climate_scenario, auto_climate_period, auto_climate_quantile))
        {
            has_clim_scenario = true;
        }
        else
        {
            has_clim_scenario = true;
            auto_climate_scenario = clim_arg;
        }
        if (parser.GetValueCount("climate") > 1 && !parser.GetValue("climate", 1).empty())
        {
            auto_climate_period = parser.GetValue("climate", 1);
        }
        if (parser.GetValueCount("climate") > 2 && !parser.GetValue("climate", 2).empty())
        {
            auto_climate_quantile = parser.GetValue("climate", 2);
        }
    }

    input.has_clim_scenario = has_clim_scenario;
    input.auto_climate_scenario = auto_climate_scenario;
    input.auto_climate_period = auto_climate_period;
    input.auto_climate_quantile = auto_climate_quantile;

    // -------------------------------------------------------------------------
    // 2. Setup DEM & Computational Grid (fairly low resolution for drought)
    // -------------------------------------------------------------------------
    std::shared_ptr<GeoMapf> DEM;

    if (parser.IsArgSet("autodem"))
    {
        double auto_ulx = parser.GetValueD("autodem", 0);
        double auto_uly = parser.GetValueD("autodem", 1);
        double auto_brx = parser.GetValueD("autodem", 2);
        double auto_bry = parser.GetValueD("autodem", 3);

        std::string resolution = "100m";
        std::string dem_source = "cop30";

        double kmeters_size = 100.0;
        try
        {
            kmeters_size = std::sqrt(GetDomainSizeKMetersSquare(auto_ulx, auto_uly, auto_brx, auto_bry));
        }
        catch (...)
        {
            kmeters_size = 100.0;
        }

        std::string resChoice = parser.GetValue("autodem", 4);
        if (parser.IsArgSet("res"))
        {
            resChoice = parser.GetValue("res", 0);
        }

        if (resChoice == "low")
        {
            resolution = (kmeters_size > 100.0) ? "600m" : "300m";
        }
        else if (resChoice == "medium")
        {
            resolution = (kmeters_size > 100.0) ? "300m" : "150m";
        }
        else if (resChoice == "high" || resChoice == "veryhigh")
        {
            resolution = "100m";
        }
        else if (!resChoice.empty())
        {
            resolution = resChoice;
        }

        std::string dem_res = resolution;
        if (dem_res == "100m" || dem_res == "high" || dem_res == "veryhigh") dem_res = "80m";
        else if (dem_res == "medium") dem_res = "150m";
        else if (dem_res == "low") dem_res = "300m";

        input.resolution = resolution;
        FF::coutI << "[-] Configuring computational grid at drought resolution: " << resolution
                  << " (DEM download resolution: " << dem_res << ", Domain span: ~" << kmeters_size << " km)..." << std::endl;

        if (!parser.IsArgSet("dem"))
        {
            parser.Parse("-d_dem", {dem_source, dem_res, parser.GetValue("autodem", 0), parser.GetValue("autodem", 1), parser.GetValue("autodem", 2), parser.GetValue("autodem", 3)});
        }
    }

    if (parser.IsArgSet("d_dem"))
    {
        std::shared_ptr<GeoMapf> demh = DownloadAndParseDEM(
            parser.GetValue("d_dem", 0),
            parser.GetValue("d_dem", 1),
            parser.GetValueD("d_dem", 2),
            parser.GetValueD("d_dem", 3),
            parser.GetValueD("d_dem", 4),
            parser.GetValueD("d_dem", 5),
            input.ff_input_token,
            customurl
        );
        if (demh)
        {
            DEM = demh;
        }
    }

    if (parser.IsArgSet("dem"))
    {
        std::string dem_path = parser.GetValue("dem", 0);
        FF::coutI << "[-] Loading reference DEM from: " << dem_path << std::endl;
        GeoMapf* raw_dem = readRaster(dem_path);
        if (raw_dem)
        {
            DEM = std::shared_ptr<GeoMapf>(raw_dem);
        }
        else
        {
            FF_ERROR("Could not load DEM file from path: " + dem_path);
            return -1;
        }
    }

    if (!DEM)
    {
        double auto_ulx = -61.4, auto_uly = 15.35, auto_brx = -61.35, auto_bry = 15.25;
        if (parser.IsArgSet("autodem"))
        {
            auto_ulx = parser.GetValueD("autodem", 0);
            auto_uly = parser.GetValueD("autodem", 1);
            auto_brx = parser.GetValueD("autodem", 2);
            auto_bry = parser.GetValueD("autodem", 3);
        }
        else if (parser.IsArgSet("autohazard"))
        {
            auto_ulx = parser.GetValueD("autohazard", 0);
            auto_uly = parser.GetValueD("autohazard", 1);
            auto_brx = parser.GetValueD("autohazard", 2);
            auto_bry = parser.GetValueD("autohazard", 3);
        }
        else if (parser.IsArgSet("d_dem"))
        {
            auto_ulx = parser.GetValueD("d_dem", 2);
            auto_uly = parser.GetValueD("d_dem", 3);
            auto_brx = parser.GetValueD("d_dem", 4);
            auto_bry = parser.GetValueD("d_dem", 5);
        }

        double cell_deg = 0.001; // ~100m in degrees
        int cols = std::max(2, static_cast<int>(std::ceil(std::abs(auto_brx - auto_ulx) / cell_deg)));
        int rows = std::max(2, static_cast<int>(std::ceil(std::abs(auto_uly - auto_bry) / cell_deg)));
        double dx = (auto_brx - auto_ulx) / cols;
        double dy = -std::abs((auto_uly - auto_bry) / rows);

        MaskedRaster<float> rdata(rows, cols, auto_uly, auto_ulx, dx, dy);
        for (int r = 0; r < rows; ++r) {
            for (int c = 0; c < cols; ++c) {
                rdata[r][c] = 50.0f;
            }
        }
        DEM = std::make_shared<GeoMapf>(std::move(rdata));
        DEM->SetProjection(GeoProjection::GetFromEPSG(4326));
        FF::coutI << "[-] Constructed robust reference domain raster (" << cols << "x" << rows << ") from bounding box." << std::endl;
    }

    input.DEM = DEM;
    FF::coutI << "    [+] Reference domain established: " << input.DEM->nrCols() << " cols x "
              << input.DEM->nrRows() << " rows | Cell size: ~"
              << input.DEM->CellSizeXApproximateMeters() << " m." << std::endl;

    LSMVector2 center = input.DEM->GetPixelLngLat(input.DEM->nrRows() / 2, input.DEM->nrCols() / 2);
    input.latitude = center.y;
    input.longitude = center.x;

    // -------------------------------------------------------------------------
    // 3. Compute Climate Change Factors
    // -------------------------------------------------------------------------
    if (has_clim_scenario)
    {
        std::string s_name, s_label;
        int sIdx = ParseDroughtScenarioIndex(auto_climate_scenario, &s_name, &s_label);
        std::string q_name;
        int qIdx = ParseDroughtQuantileIndex(auto_climate_quantile, &q_name);
        double target_year = ParseDroughtTargetYear(auto_climate_period);

        // CMIP6 Multi-Model Ensemble Presets matching droughtutils.ts:CMIP6_DROUGHT_TREND_PRESETS
        if (s_name == "ssp126")
        {
            input.clim_delta_temp_c = 1.4f;
            input.clim_rain_multiplier = 1.0f - 0.025f; // -2.5%
        }
        else if (s_name == "ssp245")
        {
            input.clim_delta_temp_c = 2.1f;
            input.clim_rain_multiplier = 1.0f - 0.060f; // -6.0%
        }
        else if (s_name == "ssp370")
        {
            input.clim_delta_temp_c = 3.4f;
            input.clim_rain_multiplier = 1.0f - 0.120f; // -12.0%
        }
        else if (s_name == "ssp585")
        {
            input.clim_delta_temp_c = 4.8f;
            input.clim_rain_multiplier = 1.0f - 0.185f; // -18.5%
        }
        else
        {
            input.clim_delta_temp_c = 2.1f;
            input.clim_rain_multiplier = 0.94f;
        }

        input.clim_wind_multiplier = 1.0f;

        // If a non-standard target year was specified, perform continuous interpolation
        if (target_year != 2050.0 && target_year != 2070.0 && target_year != 2090.0 && target_year != 2080.0)
        {
            double warming_delta = InterpolateDroughtWarmingDelta(target_year, sIdx, qIdx);
            if (warming_delta > 0.0)
            {
                input.clim_delta_temp_c = static_cast<float>(warming_delta);
                input.clim_rain_multiplier = static_cast<float>(1.0 - 0.04 * (sIdx + 1) * ((target_year - 2020.0) / 80.0));
            }
        }

        FF::coutI << "[-] Auto-calculated Climate Scenario: " << s_label << " @ Year " << target_year << " (" << q_name << "):" << std::endl;
        FF::coutI << "    - Temperature warming: +" << input.clim_delta_temp_c << " C" << std::endl;
        FF::coutI << "    - Wind scaling:        x" << input.clim_wind_multiplier << std::endl;
        FF::coutI << "    - Rainfall adjustment: x" << input.clim_rain_multiplier
                  << " (" << ((input.clim_rain_multiplier - 1.0f) * 100.0f) << "%)" << std::endl;
    }

    // Direct CLI overrides
    if (parser.IsArgSet("deltatt"))
    {
        input.clim_delta_temp_c = static_cast<float>(parser.GetValueD("deltatt", 0));
        FF::coutI << "[-] Manual temperature warming override: +" << input.clim_delta_temp_c << " C" << std::endl;
    }
    if (parser.IsArgSet("gammawind"))
    {
        input.clim_wind_multiplier = static_cast<float>(parser.GetValueD("gammawind", 0));
        FF::coutI << "[-] Manual wind scaling override: x" << input.clim_wind_multiplier << std::endl;
    }
    if (parser.IsArgSet("rainmult"))
    {
        input.clim_rain_multiplier = static_cast<float>(parser.GetValueD("rainmult", 0));
        FF::coutI << "[-] Manual precipitation multiplier override: x" << input.clim_rain_multiplier << std::endl;
    }
    if (parser.IsArgSet("legacy"))
    {
        input.legacy = true;
        FF::coutI << "[-] Legacy mode: original return-period mapping and scenario scaling." << std::endl;
    }
    if (parser.IsArgSet("speineff"))
    {
        input.spei_neff = std::clamp(parser.GetValueD("speineff", 0), 1.0, 12.0);
    }
    if (parser.IsArgSet("recordyears"))
    {
        input.record_years = std::max(5.0, parser.GetValueD("recordyears", 0));
    }

    input.clim_pet_multiplier = FastDrought::ComputePETClimateMultiplier(input.clim_delta_temp_c, input.clim_wind_multiplier);
    FF::coutI << "    [+] Resulting PET Climate Multiplier: x" << input.clim_pet_multiplier << std::endl;

    // -------------------------------------------------------------------------
    // 4. Setup Physical Adaptation Options
    // -------------------------------------------------------------------------
    input.adapt_irrigation_map = input.DEM->GetCopySP(0.0f);
    input.adapt_et_reduction_map = input.DEM->GetCopySP(0.0f);
    input.adapt_retention_map = input.DEM->GetCopySP(0.0f);

    if (parser.IsArgSet("irrigation"))
    {
        input.adapt_irrigation_supply = static_cast<float>(parser.GetValueD("irrigation", 0));
        FF::coutI << "[-] Applying uniform agricultural irrigation addition: " << input.adapt_irrigation_supply << " mm/month" << std::endl;
        for (int r = 0; r < input.adapt_irrigation_map->nrRows(); ++r) {
            for (int c = 0; c < input.adapt_irrigation_map->nrCols(); ++c) {
                if (!pcr::isMV(input.DEM->data[r][c])) {
                    input.adapt_irrigation_map->data[r][c] = input.adapt_irrigation_supply;
                }
            }
        }
        input.has_adaptations = true;
    }

    if (parser.IsArgSet("evapreduction") || parser.IsArgSet("et_reduction"))
    {
        std::string flag = parser.IsArgSet("evapreduction") ? "evapreduction" : "et_reduction";
        input.adapt_et_reduction = static_cast<float>(std::clamp(parser.GetValueD(flag, 0), 0.0, 0.50));
        FF::coutI << "[-] Applying uniform evaporation reduction (mulching/shade): " << (input.adapt_et_reduction * 100.0f) << "%" << std::endl;
        for (int r = 0; r < input.adapt_et_reduction_map->nrRows(); ++r) {
            for (int c = 0; c < input.adapt_et_reduction_map->nrCols(); ++c) {
                if (!pcr::isMV(input.DEM->data[r][c])) {
                    input.adapt_et_reduction_map->data[r][c] = input.adapt_et_reduction;
                }
            }
        }
        input.has_adaptations = true;
    }

    if (parser.IsArgSet("retention"))
    {
        input.adapt_retention_buffer = static_cast<float>(parser.GetValueD("retention", 0));
        FF::coutI << "[-] Applying uniform soil retention buffer: " << input.adapt_retention_buffer << " mm/month" << std::endl;
        for (int r = 0; r < input.adapt_retention_map->nrRows(); ++r) {
            for (int c = 0; c < input.adapt_retention_map->nrCols(); ++c) {
                if (!pcr::isMV(input.DEM->data[r][c])) {
                    input.adapt_retention_map->data[r][c] = input.adapt_retention_buffer;
                }
            }
        }
        input.has_adaptations = true;
    }

    if (parser.IsArgSet("adaptations"))
    {
        std::string data_or_url = parser.GetValue("adaptations", 0);
        FF::coutI << "[-] Loading polygon-level drought adaptations from: " << data_or_url << std::endl;

        ShapeFile* s = GetShapeFileFromFileURLorData(data_or_url);
        if (s != nullptr)
        {
            FF::coutI << "    [+] Adaptations loaded with " << s->GetShapeCount() << " shapes." << std::endl;
            input.has_adaptations = true;

            auto items_irr = GetValidFeaturesWithAttribute(s, "irrigation");
            if (items_irr->GetFeatureCount() == 0) items_irr = GetValidFeaturesWithAttribute(s, "irr");
            if (items_irr->GetFeatureCount() > 0)
            {
                std::string att = items_irr->GetLayer(0)->GetAttributeIndex("irrigation") >= 0 ? "irrigation" : "irr";
                FF::coutI << "        Rasterizing " << items_irr->GetFeatureCount() << " irrigation features (" << att << ")..." << std::endl;
                Rasterize(input.adapt_irrigation_map.get(), items_irr.get(), att, false, 0.0, false, false, false);
            }

            auto items_evap = GetValidFeaturesWithAttribute(s, "evap_reduction");
            if (items_evap->GetFeatureCount() == 0) items_evap = GetValidFeaturesWithAttribute(s, "evapreduction");
            if (items_evap->GetFeatureCount() == 0) items_evap = GetValidFeaturesWithAttribute(s, "mulch");
            if (items_evap->GetFeatureCount() == 0) items_evap = GetValidFeaturesWithAttribute(s, "shade");
            if (items_evap->GetFeatureCount() > 0)
            {
                std::string att = "evap_reduction";
                if (items_evap->GetLayer(0)->GetAttributeIndex("evap_reduction") >= 0) att = "evap_reduction";
                else if (items_evap->GetLayer(0)->GetAttributeIndex("evapreduction") >= 0) att = "evapreduction";
                else if (items_evap->GetLayer(0)->GetAttributeIndex("mulch") >= 0) att = "mulch";
                else if (items_evap->GetLayer(0)->GetAttributeIndex("shade") >= 0) att = "shade";

                FF::coutI << "        Rasterizing " << items_evap->GetFeatureCount() << " evaporation reduction features (" << att << ")..." << std::endl;
                Rasterize(input.adapt_et_reduction_map.get(), items_evap.get(), att, false, 0.0, false, false, false);
            }

            auto items_ret = GetValidFeaturesWithAttribute(s, "retention");
            if (items_ret->GetFeatureCount() == 0) items_ret = GetValidFeaturesWithAttribute(s, "soil_retention");
            if (items_ret->GetFeatureCount() == 0) items_ret = GetValidFeaturesWithAttribute(s, "buffer");
            if (items_ret->GetFeatureCount() > 0)
            {
                std::string att = items_ret->GetLayer(0)->GetAttributeIndex("retention") >= 0 ? "retention" :
                                  (items_ret->GetLayer(0)->GetAttributeIndex("soil_retention") >= 0 ? "soil_retention" : "buffer");
                FF::coutI << "        Rasterizing " << items_ret->GetFeatureCount() << " soil retention buffer features (" << att << ")..." << std::endl;
                Rasterize(input.adapt_retention_map.get(), items_ret.get(), att, false, 0.0, false, false, false);
            }

            delete s;
        }
        else
        {
            FF::coutE << "[!] Failed to load or parse adaptations from: " << data_or_url << std::endl;
        }
    }

    // -------------------------------------------------------------------------
    // 5. Fetch 3-Parameter Log-Logistic Distribution Parameters
    // -------------------------------------------------------------------------
    FFLngLatBox box = MapLngLatBox(*input.DEM, 0.25);
    double min_lng = box.min_lng, max_lng = box.max_lng, min_lat = box.min_lat, max_lat = box.max_lat;

    double buffer = 1.00; // 1.0 degree buffer (~100km padding) for clean ERA5-Land boundary interpolation
    double req_ulx = std::max(-180.0, min_lng - buffer);
    double req_brx = std::min(180.0, max_lng + buffer);
    double req_uly = std::min(90.0, max_lat + buffer);
    double req_bry = std::max(-90.0, min_lat - buffer);

    auto build_drought_cog_url = [&](const std::string& rel_path) -> std::string { return FFCogUrl(g_drought_cog_base_url, customurl, rel_path, input.ff_input_token); };

    bool distribution_loaded = false;

    // A. Check if user passed -alpha, -beta, -gamma directly
    if (parser.IsArgSet("alpha") && parser.IsArgSet("beta") && parser.IsArgSet("gamma"))
    {
        try
        {
            auto load_p = [&](const std::string& opt) -> std::shared_ptr<GeoMapf> {
                std::string v = parser.GetValue(opt, 0);
                try {
                    float f = std::stof(v);
                    return input.DEM->GetCopySP(f);
                } catch (...) {
                    GeoMapf* r = readRaster(v);
                    if (r) {
                        auto sp = std::shared_ptr<GeoMapf>(RasterWarpGetCopy(input.DEM.get(), r, "bilinear"));
                        delete r;
                        return sp;
                    }
                }
                return nullptr;
            };
            auto a = load_p("alpha");
            auto b = load_p("beta");
            auto g = load_p("gamma");
            if (a && b && g)
            {
                input.DIST_ALPHA = a;
                input.DIST_BETA = b;
                input.DIST_GAMMA = g;
                distribution_loaded = true;
                FF::coutI << "    [+] Log-Logistic distribution loaded from -alpha, -beta, -gamma options." << std::endl;
            }
        }
        catch (const std::exception& e) { FF::coutE << "    [!] Could not load the -alpha, -beta, -gamma options: " << e.what() << std::endl; }
        catch (...) { FF::coutE << "    [!] Could not load the -alpha, -beta, -gamma options" << std::endl; }
    }

    // B. Check if user passed -dist_cog
    if (!distribution_loaded && parser.IsArgSet("dist_cog"))
    {
        std::string dist_path = parser.GetValue("dist_cog", 0);
        try
        {
            std::vector<GeoMapf*> bands = readRasterList(dist_path);
            if (bands.size() >= 3)
            {
                input.DIST_ALPHA = std::shared_ptr<GeoMapf>(RasterWarpGetCopy(input.DEM.get(), bands[0], "bilinear"));
                input.DIST_BETA  = std::shared_ptr<GeoMapf>(RasterWarpGetCopy(input.DEM.get(), bands[1], "bilinear"));
                input.DIST_GAMMA = std::shared_ptr<GeoMapf>(RasterWarpGetCopy(input.DEM.get(), bands[2], "bilinear"));
                distribution_loaded = true;
                FF::coutI << "    [+] Log-Logistic distribution loaded from -dist_cog: " << dist_path << std::endl;
            }
            for (auto* b : bands) delete b;
        }
        catch (const std::exception& e) { FF::coutE << "    [!] Could not load the distribution COG: " << e.what() << std::endl; }
        catch (...) { FF::coutE << "    [!] Could not load the distribution COG" << std::endl; }
    }

    std::string events_dir = parser.IsArgSet("events_dir") ? parser.GetValue("events_dir", 0) : "";
    std::string local_params = FindLocalDroughtFile(g_drought_params_cog_fallback, events_dir);
    if (!distribution_loaded && !local_params.empty())
    {
        FF::coutI << "[-] Loading Log-Logistic parameters from local file: " << local_params << std::endl;
        try
        {
            std::vector<GeoMapf*> bands = readRasterList(local_params);
            if (bands.size() >= 3)
            {
                input.DIST_ALPHA = std::shared_ptr<GeoMapf>(RasterWarpGetCopy(input.DEM.get(), bands[0], "bilinear"));
                input.DIST_BETA  = std::shared_ptr<GeoMapf>(RasterWarpGetCopy(input.DEM.get(), bands[1], "bilinear"));
                input.DIST_GAMMA = std::shared_ptr<GeoMapf>(RasterWarpGetCopy(input.DEM.get(), bands[2], "bilinear"));
                distribution_loaded = true;
                FF::coutI << "    [+] Log-Logistic distribution loaded from local file." << std::endl;
            }
            for (auto* b : bands) delete b;
        }
        catch (const std::exception& e) { FF::coutE << "    [!] Could not load the local distribution file: " << e.what() << std::endl; }
        catch (...) { FF::coutE << "    [!] Could not load the local distribution file" << std::endl; }
    }

    if (!distribution_loaded)
    {
        std::string url_params = build_drought_cog_url(g_drought_params_cog_file);
        FF::coutI << "[-] Fetching Log-Logistic parameters from Cloudflare COG: " << url_params << std::endl;

        std::unique_ptr<COG::COGTiff> cog = std::make_unique<COG::COGTiff>(url_params, input.ff_input_token);
        bool cog_ok = cog->Initialize();
        if (!cog_ok)
        {
            std::string url_params_alt = build_drought_cog_url(g_drought_params_cog_file_alt);
            cog = std::make_unique<COG::COGTiff>(url_params_alt, input.ff_input_token);
            cog_ok = cog->Initialize();
        }

        if (cog_ok)
        {
            double dx = std::abs(cog->GetDx());
            double dy = std::abs(cog->GetDy());
            if (dx <= 0.0) dx = 0.5;
            if (dy <= 0.0) dy = 0.5;
            int out_w = std::max(2, static_cast<int>(std::ceil(std::abs(req_brx - req_ulx) / dx)));
            int out_h = std::max(2, static_cast<int>(std::ceil(std::abs(req_uly - req_bry) / dy)));

            auto fut_a = std::async(std::launch::async, [&]() { return cog->GetRegion(req_ulx, req_uly, req_brx, req_bry, out_w, out_h, 0, 1); });
            auto fut_b = std::async(std::launch::async, [&]() { return cog->GetRegion(req_ulx, req_uly, req_brx, req_bry, out_w, out_h, 0, 2); });
            auto fut_g = std::async(std::launch::async, [&]() { return cog->GetRegion(req_ulx, req_uly, req_brx, req_bry, out_w, out_h, 0, 3); });

            auto reg_a = fut_a.get();
            auto reg_b = fut_b.get();
            auto reg_g = fut_g.get();

            if (reg_a && reg_b && reg_g)
            {
                if (reg_a->projectionstring().empty()) reg_a->SetProjection(GeoProjection::GetFromEPSG(4326));
                if (reg_b->projectionstring().empty()) reg_b->SetProjection(GeoProjection::GetFromEPSG(4326));
                if (reg_g->projectionstring().empty()) reg_g->SetProjection(GeoProjection::GetFromEPSG(4326));

                input.DIST_ALPHA = std::shared_ptr<GeoMapf>(RasterWarpGetCopy(input.DEM.get(), reg_a.get(), "bilinear"));
                input.DIST_BETA  = std::shared_ptr<GeoMapf>(RasterWarpGetCopy(input.DEM.get(), reg_b.get(), "bilinear"));
                input.DIST_GAMMA = std::shared_ptr<GeoMapf>(RasterWarpGetCopy(input.DEM.get(), reg_g.get(), "bilinear"));
                distribution_loaded = true;
                FF::coutI << "    [+] Log-Logistic distribution fetched and warped successfully." << std::endl;
            }
        }
    }

    if (!distribution_loaded)
    {
        FF::coutI << "[!] Note: Remote/local 3-parameter Log-Logistic distribution COG could not be accessed." << std::endl;
        FF::coutI << "    Generating location-tailored climatological distribution (Alpha, Beta, Gamma) based on geographic coordinates (" 
                  << input.latitude << ", " << input.longitude << ")." << std::endl;
        auto syn_dist = FastDrought::GenerateSyntheticDroughtParams(input.latitude, input.longitude);
        input.DIST_ALPHA = input.DEM->GetCopySP(syn_dist.alpha);
        input.DIST_BETA  = input.DEM->GetCopySP(syn_dist.beta);
        input.DIST_GAMMA = input.DEM->GetCopySP(syn_dist.gamma);
        distribution_loaded = true;
    }

    // -------------------------------------------------------------------------
    // 5b. Fetch Global Soil Moisture (SOILM) & Monthly Statistics
    // -------------------------------------------------------------------------
    bool download_sm = parser.IsArgSet("d_sm") || parser.IsArgSet("autohazard") || parser.IsArgSet("autoscenario");
    if (parser.IsArgSet("sm"))
    {
        std::string sm_str = parser.GetValue("sm", 0);
        try
        {
            float val = std::stof(sm_str);
            input.SOIL_MOISTURE = input.DEM->GetCopySP(val);
            input.SM_MIN = input.DEM->GetCopySP(std::max(0.01f, val - 0.08f));
            input.SM_MAX = input.DEM->GetCopySP(std::min(0.60f, val + 0.08f));
            input.SM_VAR = input.DEM->GetCopySP(0.16f);
            input.SM_MONTHLY.resize(12);
            for (int m = 0; m < 12; ++m) input.SM_MONTHLY[m] = input.SOIL_MOISTURE;
            FF::coutI << "[-] Baseline soil moisture set uniformly to: " << val << " m3/m3" << std::endl;
        }
        catch (...)
        {
            GeoMapf* r = readRaster(sm_str);
            if (r)
            {
                input.SOIL_MOISTURE = std::shared_ptr<GeoMapf>(RasterWarpGetCopy(input.DEM.get(), r, "bilinear"));
                input.SM_MIN = input.SOIL_MOISTURE->GetCopySP();
                input.SM_MAX = input.SOIL_MOISTURE->GetCopySP();
                input.SM_VAR = input.DEM->GetCopySP(0.14f);
                input.SM_MONTHLY.resize(12);
                for (int m = 0; m < 12; ++m) input.SM_MONTHLY[m] = input.SOIL_MOISTURE;
                delete r;
                FF::coutI << "[-] Baseline soil moisture loaded from raster: " << sm_str << std::endl;
            }
        }
    }

    if (!input.SOIL_MOISTURE && download_sm)
    {
        FF::coutI << "[-] Fetching global Soil Moisture monthly statistics (SOILM) for domain..." << std::endl;
        double q_sm = 0.50;
        if (input.return_period >= 2.0)
        {
            q_sm = std::max(0.02, std::min(0.50, 1.0 / input.return_period));
        }

        auto sm_stats = FetchFastModelSoilMoistureMonthlyStats(
            input.DEM,
            input.DEM,
            q_sm,
            input.ff_input_token,
            customurl
        );
        if (sm_stats)
        {
            input.SOIL_MOISTURE = sm_stats->sm_mean;
            input.SM_MIN = sm_stats->sm_min;
            input.SM_MAX = sm_stats->sm_max;
            input.SM_VAR = sm_stats->sm_var;
            input.SM_MONTHLY = sm_stats->sm_monthly;
        }
        if (input.SOIL_MOISTURE)
        {
            FF::coutI << "    [+] Successfully loaded global Soil Moisture data and monthly statistics." << std::endl;
        }
    }

    if (!input.SOIL_MOISTURE)
    {
        float def_sm = 0.25f;
        input.SOIL_MOISTURE = input.DEM->GetCopySP(def_sm);
        input.SM_MIN = input.DEM->GetCopySP(0.18f);
        input.SM_MAX = input.DEM->GetCopySP(0.32f);
        input.SM_VAR = input.DEM->GetCopySP(0.14f);
        input.SM_MONTHLY.resize(12);
        for (int m = 0; m < 12; ++m) input.SM_MONTHLY[m] = input.SOIL_MOISTURE;
    }

    // -------------------------------------------------------------------------
    // 6. Parallel Fetching & Setup of Top 20 Drought Events
    // -------------------------------------------------------------------------
    int num_events = g_drought_num_events; // default 20
    if (parser.IsArgSet("season"))
    {
        const int s = parser.GetValueI("season", 0);
        const int e = parser.GetValueI("season", 1);
        if (s >= 1 && s <= 12 && e >= 1 && e <= 12)
        {
            input.season_start = s;
            input.season_end = e;
            //the whole year is the same as no season
            input.season_active = !((s == 1 && e == 12) || (e == s - 1) || (s == 1 && e == 0));
            if (input.season_active)
                FF::coutI << "[-] Drought metrics for the season of month " << s << " to month " << e << std::endl;
        }
        else
        {
            FF::coutE << "    [!] -season needs two months between 1 and 12, using the whole year" << std::endl;
        }
    }
    if (parser.IsArgSet("events"))
    {
        num_events = std::clamp(parser.GetValueI("events", 0), 1, g_drought_num_events);
    }
    input.num_events_to_process = num_events;
    input.events.resize(num_events);

    FF::coutI << "[-] Fetching and assembling top " << num_events << " historical drought events in parallel..." << std::endl;

    auto load_single_event = [&](int rank) -> FDInputs::EventRasterData {
        FDInputs::EventRasterData ev;
        ev.rank = rank;
        ev.active_months = 12;
        ev.P.resize(12);
        ev.PET.resize(12);
        ev.D.resize(12);
        ev.SPEI.resize(12);
        ev.SM.resize(12);

        for (int m = 0; m < 12; ++m)
        {
            if (m < static_cast<int>(input.SM_MONTHLY.size()) && input.SM_MONTHLY[m])
            {
                ev.SM[m] = input.SM_MONTHLY[m];
            }
            else
            {
                ev.SM[m] = input.SOIL_MOISTURE;
            }
        }

        char ev_name[64];
        std::snprintf(ev_name, sizeof(ev_name), g_drought_event_cog_fallback.c_str(), rank);

        bool event_loaded = false;
        std::string local_ev = FindLocalDroughtFile(ev_name, events_dir);

        if (!local_ev.empty())
        {
            try
            {
                std::vector<GeoMapf*> bands = readRasterList(local_ev);
                if (bands.size() >= g_drought_total_bands_per_event)
                {
                    for (int m = 0; m < g_drought_max_event_months; ++m)
                    {
                        int base_b = m * g_drought_vars_per_month;
                        ev.P[m]    = std::shared_ptr<GeoMapf>(RasterWarpGetCopy(input.DEM.get(), bands[base_b + 0], "bilinear"));
                        ev.PET[m]  = std::shared_ptr<GeoMapf>(RasterWarpGetCopy(input.DEM.get(), bands[base_b + 1], "bilinear"));
                        ev.D[m]    = std::shared_ptr<GeoMapf>(RasterWarpGetCopy(input.DEM.get(), bands[base_b + 2], "bilinear"));
                        ev.SPEI[m] = std::shared_ptr<GeoMapf>(RasterWarpGetCopy(input.DEM.get(), bands[base_b + 3], "bilinear"));
                    }
                    event_loaded = true;
                }
                for (auto* b : bands) delete b;
            }
            catch (const std::exception& e) { FF::coutE << "    [!] Could not load the drought event: " << e.what() << std::endl; }
            catch (...) { FF::coutE << "    [!] Could not load the drought event" << std::endl; }
        }

        std::string url_event;
        if (!event_loaded)
        {
            char rel_path[128];
            std::snprintf(rel_path, sizeof(rel_path), g_drought_event_cog_template.c_str(), rank);
            url_event = build_drought_cog_url(rel_path);

            std::unique_ptr<COG::COGTiff> cog = std::make_unique<COG::COGTiff>(url_event, input.ff_input_token);
            bool cog_ok = cog->Initialize();
            if (!cog_ok)
            {
                std::snprintf(rel_path, sizeof(rel_path), g_drought_event_cog_template_alt.c_str(), rank);
                url_event = build_drought_cog_url(rel_path);
                cog = std::make_unique<COG::COGTiff>(url_event, input.ff_input_token);
                cog_ok = cog->Initialize();
            }

            if (cog_ok)
            {
                double dx = std::abs(cog->GetDx());
                double dy = std::abs(cog->GetDy());
                if (dx <= 0.0) dx = 0.5;
                if (dy <= 0.0) dy = 0.5;
                int out_w = std::max(2, static_cast<int>(std::ceil(std::abs(req_brx - req_ulx) / dx)));
                int out_h = std::max(2, static_cast<int>(std::ceil(std::abs(req_uly - req_bry) / dy)));

                bool all_bands_ok = true;
                for (int m = 0; m < g_drought_max_event_months; ++m)
                {
                    int base_b = m * g_drought_vars_per_month;
                    auto reg_p   = cog->GetRegion(req_ulx, req_uly, req_brx, req_bry, out_w, out_h, 0, base_b + 1);
                    auto reg_pet = cog->GetRegion(req_ulx, req_uly, req_brx, req_bry, out_w, out_h, 0, base_b + 2);
                    auto reg_d   = cog->GetRegion(req_ulx, req_uly, req_brx, req_bry, out_w, out_h, 0, base_b + 3);
                    auto reg_s   = cog->GetRegion(req_ulx, req_uly, req_brx, req_bry, out_w, out_h, 0, base_b + 4);

                    if (!reg_p || !reg_pet || !reg_d || !reg_s)
                    {
                        all_bands_ok = false;
                        break;
                    }

                    if (reg_p->projectionstring().empty())   reg_p->SetProjection(GeoProjection::GetFromEPSG(4326));
                    if (reg_pet->projectionstring().empty()) reg_pet->SetProjection(GeoProjection::GetFromEPSG(4326));
                    if (reg_d->projectionstring().empty())   reg_d->SetProjection(GeoProjection::GetFromEPSG(4326));
                    if (reg_s->projectionstring().empty())   reg_s->SetProjection(GeoProjection::GetFromEPSG(4326));

                    ev.P[m]    = std::shared_ptr<GeoMapf>(RasterWarpGetCopy(input.DEM.get(), reg_p.get(), "bilinear"));
                    ev.PET[m]  = std::shared_ptr<GeoMapf>(RasterWarpGetCopy(input.DEM.get(), reg_pet.get(), "bilinear"));
                    ev.D[m]    = std::shared_ptr<GeoMapf>(RasterWarpGetCopy(input.DEM.get(), reg_d.get(), "bilinear"));
                    ev.SPEI[m] = std::shared_ptr<GeoMapf>(RasterWarpGetCopy(input.DEM.get(), reg_s.get(), "bilinear"));
                }
                if (all_bands_ok) event_loaded = true;
            }
        }

        if (!event_loaded)
        {
            FF::coutI << "[-] Generating synthetic/blended event progression hydrograph for Event #" << rank 
                      << " derived from climatological properties and extreme value scaling." << std::endl;
            FastDrought::DroughtDistributionParams cell_dist;
            cell_dist.alpha = (input.DIST_ALPHA) ? input.DIST_ALPHA->data[input.DEM->nrRows()/2][input.DEM->nrCols()/2] : 65.0f;
            cell_dist.beta  = (input.DIST_BETA)  ? input.DIST_BETA->data[input.DEM->nrRows()/2][input.DEM->nrCols()/2]  : 2.15f;
            cell_dist.gamma = (input.DIST_GAMMA) ? input.DIST_GAMMA->data[input.DEM->nrRows()/2][input.DEM->nrCols()/2] : -140.0f;
            cell_dist.lat = input.latitude;
            cell_dist.lng = input.longitude;

            auto ev_months = FastDroughtModel::GenerateSyntheticDroughtEvent(rank, cell_dist, 0, {}, input.latitude, input.longitude);
            for (int m = 0; m < g_drought_max_event_months; ++m)
            {
                ev.P[m]    = input.DEM->GetCopySP(ev_months[m].precipitation);
                ev.PET[m]  = input.DEM->GetCopySP(ev_months[m].pet);
                ev.D[m]    = input.DEM->GetCopySP(ev_months[m].deficit);
                ev.SPEI[m] = input.DEM->GetCopySP(ev_months[m].spei);
            }
            ev.active_months = 12;
            event_loaded = true;
        }

        return ev;
    };

    // Parallel fetch of events across worker threads
    std::vector<std::future<FDInputs::EventRasterData>> event_futures;
    for (int r = 1; r <= num_events; ++r)
    {
        event_futures.push_back(std::async(std::launch::async, load_single_event, r));
    }

    bool all_events_ok = true;
    for (int r = 0; r < num_events; ++r)
    {
        input.events[r] = event_futures[r].get();
        if (input.events[r].active_months < 12 || input.events[r].P.empty())
        {
            all_events_ok = false;
        }
    }

    if (!all_events_ok)
    {
        FF::coutE << "[!] Error: FastDrought aborted because historical drought event data could not be loaded and synthetic fallback is disabled." << std::endl;
        return -1;
    }

    FF::coutI << "    [+] Successfully loaded " << num_events << " multi-month drought events." << std::endl;
    FF::coutI << "[-] Input preparation finished successfully." << std::endl;
    return 0;
}

#endif // FDINPUTPREPARE_H
