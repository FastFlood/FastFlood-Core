//
// Created for FastWildFire (FastFire) CLI
//

#ifndef FWFINPUTPREPARE_H
#define FWFINPUTPREPARE_H

#include <iostream>
#include <memory>
#include <string>
#include <vector>
#include <algorithm>
#include <future>
#include <cmath>

#include "../climodelinputs.h"
#include "../common/defines.h"
#include "../common/fferror.h"
#include "../common/globalffdataconstants.h"
#include "../geospatial/map/algorithms.h"
#include "../geospatial/shape/shapefile.h"
#include "../../model/fastwildfire/fastwildfire.h"
#include "../../model/fastmodeldata/modeldatafetcher.h"
#include "../util/cl/clargparser.h"
#include "../algorithms/rasteralgorithms/rasterize.h"
#include "../algorithms/filter/dtmfilter.h"
#include "ffinputprepare.h"
#include "fwfmodelinput.h"
#include "fwfforecast.h"
#include "../web/cogtif/cogtif.h"
#include "../../model/fastmodeldata/fastmodelwildfire.h"
#include "../../util/textnumber.h"



inline int FWFInputPrepare(ArgParser &parser, FWFInputs &input)
{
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
    // 1. Process autohazard, autoscenario, and climate arguments
    // -------------------------------------------------------------------------
    bool has_clim_scenario = false;
    std::string auto_climate_scenario = "";

    if (parser.IsArgSet("autohazard"))
    {
        std::string arg4 = parser.GetValue("autohazard", 4);
        std::string arg5 = parser.GetValue("autohazard", 5);
        std::string arg6 = parser.GetValue("autohazard", 6);

        std::string res_str = "medium";
        std::string proc = "wildfire";

        // Check if arg4 is numeric (i.e. <ulx> <uly> <brx> <bry> <return_period> <resolution> <angle/sector>)
        double arg4_v = 0.0;
        bool arg4_is_num = TryParseWholeNumber(arg4, arg4_v) && arg4_v > 0.0;

        if (arg4_is_num)
        {
            input.return_period_ext = std::stod(arg4);
            res_str = arg5; // e.g. "medium", "low", "high"
            // For autohazard, always evaluate all 12 directional sectors to determine the true omnidirectional envelope
            input.single_sector = -1;
        }
        else
        {
            proc = arg4;
            try { input.return_period_ext = std::stod(arg5); } catch (...) { input.return_period_ext = 50.0; }
            res_str = arg6;
        }

        if (!parser.IsArgSet("dem") && !parser.IsArgSet("autodem"))
        {
            parser.Parse("-autodem", {
                parser.GetValue("autohazard", 0),
                parser.GetValue("autohazard", 1),
                parser.GetValue("autohazard", 2),
                parser.GetValue("autohazard", 3),
                res_str
            });
        }

        for (const auto& sc : g_options_climate_scenario)
        {
            if (proc.find(sc) != std::string::npos)
            {
                has_clim_scenario = true;
                auto_climate_scenario = sc;
                break;
            }
        }

        parser.Parse("-burncoast", {});
        parser.Parse("-d_lu", {});
    }

    if (parser.IsArgSet("autoscenario"))
    {
        std::string arg4 = parser.GetValue("autoscenario", 4);
        std::string arg5 = parser.GetValue("autoscenario", 5);
        std::string arg6 = parser.GetValue("autoscenario", 6);

        std::string res_str = "medium";
        double arg4_v = 0.0;
        bool arg4_is_num = TryParseWholeNumber(arg4, arg4_v) && arg4_v > 0.0;

        if (arg4_is_num)
        {
            input.return_period_ext = std::stod(arg4);
            res_str = arg5;
            double ang = 0.0;
            if (TryParseNumber(arg6, ang)) {
                if (ang >= 1.0 && ang <= 12.0 && ang == std::floor(ang))
                {
                    input.single_sector = static_cast<int>(ang) - 1; // 0-based
                }
                else
                {
                    int sec = static_cast<int>(std::round(ang / 30.0)) % 12;
                    input.single_sector = sec; // 0-based
                }
            }
        }
        else
        {
            try { input.return_period_ext = std::stod(arg5); } catch (...) { input.return_period_ext = 50.0; }
            res_str = arg6;
        }

        if (!parser.IsArgSet("dem") && !parser.IsArgSet("autodem"))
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
        parser.Parse("-d_lu", {});
    }

    if (parser.IsArgSet("rext"))
    {
        input.return_period_ext = parser.GetValueD("rext", 0);
    }
    if (parser.IsArgSet("rcomp"))
    {
        input.return_period_comp = parser.GetValueD("rcomp", 0);
    }
    if (parser.IsArgSet("legacy"))
    {
        input.legacy = true;
        FF::coutI << "[FastWildfire] Legacy mode: reproducing the original model behaviour." << std::endl;
    }
    if (parser.IsArgSet("jointrp"))
    {
        input.joint_rp_mode = parser.GetValueI("jointrp", 0);
    }
    if (parser.IsArgSet("smq"))
    {
        input.sm_companion_quantile = std::clamp(parser.GetValueD("smq", 0), 0.02, 0.5);
    }
    if (parser.IsArgSet("jointsectors"))
    {
        input.joint_sector_events = std::clamp(parser.GetValueI("jointsectors", 0), 1, 12);
    }
    if (parser.IsArgSet("fetchlen"))
    {
        input.fetch_length_m = std::max(10.0, parser.GetValueD("fetchlen", 0));
    }
    if (parser.IsArgSet("fetchw"))
    {
        input.fetch_weight = std::clamp(parser.GetValueD("fetchw", 0), 0.0, 1.0);
    }
    if (parser.IsArgSet("emberlen"))
    {
        input.ember_length_m = std::max(10.0, parser.GetValueD("emberlen", 0));
    }
    if (parser.IsArgSet("radiantdist"))
    {
        input.radiant_distance_m = std::max(1.0, parser.GetValueD("radiantdist", 0));
    }
    if (parser.IsArgSet("nograssfdi"))
    {
        input.use_grass_fdi = false;
    }
    if (parser.IsArgSet("df"))
    {
        input.drought_factor = parser.GetValueD("df", 0);
    }
    else if (parser.IsArgSet("droughtfactor"))
    {
        input.drought_factor = parser.GetValueD("droughtfactor", 0);
    }
    if (parser.IsArgSet("omega"))
    {
        input.omega = parser.GetValueD("omega", 0);
    }
    if (parser.IsArgSet("tau"))
    {
        input.tau_0 = parser.GetValueD("tau", 0);
    }
    if (parser.IsArgSet("sector"))
    {
        int sec = parser.GetValueI("sector", 0);
        if (sec >= 1 && sec <= 12)
        {
            input.single_sector = sec - 1; // Convert 1-based to 0-based
        }
        else
        {
            input.single_sector = -1;
        }
    }
    if (parser.IsArgSet("dirout") || parser.IsArgSet("allsectors"))
    {
        input.output_all_sectors = true;
    }

    // Climate change deltas
    if (parser.IsArgSet("deltatt"))
    {
        input.delta_T_cc = parser.GetValueD("deltatt", 0);
    }
    if (parser.IsArgSet("gammawind"))
    {
        input.gamma_U = parser.GetValueD("gammawind", 0);
    }
    if (parser.IsArgSet("climate") || has_clim_scenario)
    {
        // Climate change warming offset default: +2.5 deg C warming and +5% wind speed
        if (!parser.IsArgSet("deltatt"))
        {
            input.delta_T_cc = 2.5;
        }
        if (!parser.IsArgSet("gammawind"))
        {
            input.gamma_U = 1.05;
        }
        FF::coutI << "[FastWildfire] Applied climate change adjustments: delta T = +"
                  << input.delta_T_cc << " C, wind scaling gamma = " << input.gamma_U << std::endl;
    }

    // -------------------------------------------------------------------------
    // 1b. Design-event (joint) return period
    // -------------------------------------------------------------------------
    // The hazard map is the envelope (maximum) of two compound design events -- heat-dominant
    // (T at the primary return period + companion wind) and wind-dominant (wind at the primary
    // return period + companion temperature) -- both under a soil moisture state.
    // Legacy: the soil moisture quantile was also set to 1/RP, i.e. a 50-year heat event was combined
    // with a 1-in-50 dry soil, which makes the joint event far rarer than the label; meanwhile taking
    // the max over regimes makes it more frequent.
    // Mode 1 treats soil moisture as a companion (dry-season typical quantile) and raises the primary
    // return period so that the union of the N competing design events has annual probability 1/RP:
    //     p_each = 1 - (1 - 1/RP)^(1/N),  N = 1 (heat regime) + joint_sector_events (wind regime)
    {
        double R = std::max(1.0001, input.return_period_ext);
        if (input.legacy || input.joint_rp_mode == 0)
        {
            input.return_period_ext_design = input.return_period_ext;
            double q_sm_legacy = 0.10; // 10th percentile (dry season condition)
            if (input.return_period_ext >= 2.0)
            {
                q_sm_legacy = std::max(0.02, std::min(0.35, 1.0 / input.return_period_ext));
            }
            input.sm_quantile_design = q_sm_legacy;
        }
        else
        {
            int nEvents = 1 + std::max(1, input.joint_sector_events);
            double pTarget = 1.0 / R;
            double pEach = 1.0 - std::pow(1.0 - pTarget, 1.0 / static_cast<double>(nEvents));
            input.return_period_ext_design = (pEach > 1e-12) ? (1.0 / pEach) : R;
            input.return_period_ext_design = std::max(input.return_period_ext_design, input.return_period_comp);
            input.sm_quantile_design = input.sm_companion_quantile;
        }
        FF::coutI << "[FastWildfire] Design event for " << input.return_period_ext << "-year return period: primary T/wind at "
                  << input.return_period_ext_design << " yr, companions at " << input.return_period_comp
                  << " yr, soil moisture quantile " << input.sm_quantile_design << std::endl;
    }

    // -------------------------------------------------------------------------
    // 2. Setup DEM via autodem, d_dem, or dem file
    // -------------------------------------------------------------------------
    std::shared_ptr<GeoMapf> DEM;

    if (parser.IsArgSet("autodem"))
    {
        double auto_ulx = parser.GetValueD("autodem", 0);
        double auto_uly = parser.GetValueD("autodem", 1);
        double auto_brx = parser.GetValueD("autodem", 2);
        double auto_bry = parser.GetValueD("autodem", 3);

        std::string resolution = "20m";
        float resolution_size = 20.0f;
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
        if (resChoice == "high" || resChoice == "veryhigh")
        {
            if (kmeters_size > 128.0) { resolution = "80m"; resolution_size = 80.0f; }
            else if (kmeters_size > 64.0) { resolution = "40m"; resolution_size = 40.0f; }
            else if (kmeters_size > 32.0) { resolution = "20m"; resolution_size = 20.0f; }
            else { resolution = "10m"; resolution_size = 10.0f; }
        }
        else if (resChoice == "medium")
        {
            if (kmeters_size > 64.0) { resolution = "80m"; resolution_size = 80.0f; }
            else if (kmeters_size > 32.0) { resolution = "40m"; resolution_size = 40.0f; }
            else { resolution = "20m"; resolution_size = 20.0f; }
        }
        else if (resChoice == "low")
        {
            if (kmeters_size > 64.0) { resolution = "150m"; resolution_size = 150.0f; }
            else { resolution = "40m"; resolution_size = 40.0f; }
        }
        else
        {
            resolution = resChoice;
        }

        if (!parser.IsArgSet("dem"))
        {
            parser.Parse("-d_dem", {dem_source, resolution, parser.GetValue("autodem", 0), parser.GetValue("autodem", 1), parser.GetValue("autodem", 2), parser.GetValue("autodem", 3)});
        }
        if (resolution_size < 35.0f)
        {
            parser.Parse("-d_demfillnational", {});
        }
        parser.Parse("-fillgaps", {"200"});
        parser.Parse("-dfhydrocut", {});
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
        FF::coutI << "Loading DEM from: " << dem_path << std::endl;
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
        FF_ERROR("No valid DEM found. Please specify -dem, -autodem, or -d_dem.");
        return -1;
    }

    if (parser.IsArgSet("fillgaps"))
    {
        int gap_size = parser.GetValueI("fillgaps", 0);
        FF::coutI << "Filling gaps in DEM up to " << gap_size << " pixels..." << std::endl;
        MapDataFill(DEM.get(), gap_size, 200, true);
    }

    if (parser.IsArgSet("burncoast"))
    {
        FF_INFO("Downloading land polygons to adjust DEM (force ocean to 0)...");
        ShapeFile* data_land = DownloadAndParseGlobalPMTiles(
            DEM.get(),
            "https://pmtiles.fastflood.workers.dev/land_polygons.pmtiles/{z}/{x}/{y}.mvt",
            {6, 7, 8, 9, 10, 11, 12},
            input.ff_input_token, 1.0, 1.0);

        if (data_land)
        {
            if (data_land->GetFeatureCount() > 0)
            {
                GeoMapf* mask_land = DEM->GetCopy0();
                Rasterize(mask_land, data_land, "", true, 1.0f, false, false, false);

                for (int r = 0; r < DEM->nrRows(); r++)
                {
                    for (int c = 0; c < DEM->nrCols(); c++)
                    {
                        if (mask_land->data[r][c] < 0.5f)
                        {
                            DEM->data[r][c] = 0.0f;
                        }
                    }
                }
                delete mask_land;
            }
            delete data_land;
        }
    }

    input.DEM = DEM;

    // -------------------------------------------------------------------------
    // 3. Land Use and Fuel Flammability Layer F(x)
    // -------------------------------------------------------------------------
    if (parser.IsArgSet("d_lu") || parser.IsArgSet("autohazard"))
    {
        FF::coutI << "[FastWildfire] Downloading Land Use (ESA WorldCover) dataset..." << std::endl;
        std::vector<GeoMapf*> bands_lu = GetAndWarpRTMap(input.DEM.get(), "lu", {12, 11, 10, 9, 8, 7, 6}, input.ff_input_token, "nearest", false, 1e-30, customurl, true);
        if (!bands_lu.empty() && bands_lu[0])
        {
            input.LU = std::shared_ptr<GeoMapf>(bands_lu[0]);
            bands_lu[0] = nullptr;
        }
        Safe_Delete_MapVector(bands_lu);
    }

    if (parser.IsArgSet("lu"))
    {
        std::string lu_path = parser.GetValue("lu", 0);
        FF::coutI << "[FastWildfire] Loading land cover (ESA WorldCover codes): " << lu_path << std::endl;
        GeoMapf* raw_lu = readRaster(lu_path);
        if (raw_lu)
        {
            input.LU = std::shared_ptr<GeoMapf>(RasterWarpGetCopy(input.DEM.get(), raw_lu, "nearest"));
            delete raw_lu;
        }
        else
        {
            FF::coutE << "[FastWildfire] Could not read the land cover " << lu_path << std::endl;
            return -1;
        }
    }

    if (parser.IsArgSet("fuel") || parser.IsArgSet("flammability"))
    {
        std::string flag = parser.IsArgSet("fuel") ? "fuel" : "flammability";
        std::string fuel_path = parser.GetValue(flag, 0);
        FF::coutI << "[FastWildfire] Loading custom fuel flammability raster: " << fuel_path << std::endl;
        GeoMapf* raw_fuel = readRaster(fuel_path);
        if (raw_fuel)
        {
            input.FUEL = std::shared_ptr<GeoMapf>(RasterWarpGetCopy(input.DEM.get(), raw_fuel, "bilinear"));
            delete raw_fuel;
        }
    }

    if (!input.FUEL)
    {
        // Derive fuel flammability from Land Use or default baseline
        input.FUEL = input.DEM->GetCopySP0();
        for (int r = 0; r < input.DEM->nrRows(); ++r)
        {
            for (int c = 0; c < input.DEM->nrCols(); ++c)
            {
                if (pcr::isMV(input.DEM->data[r][c]))
                {
                    pcr::setMV(input.FUEL->data[r][c]);
                }
                else if (input.DEM->data[r][c] <= 0.0f)
                {
                    input.FUEL->data[r][c] = 0.0f; // Ocean / water has NO fuel
                }
                else if (input.LU && !pcr::isMV(input.LU->data[r][c]))
                {
                    int luClass = static_cast<int>(std::round(input.LU->data[r][c]));
                    if (luClass == 80)
                    {
                        input.FUEL->data[r][c] = 0.0f; // Permanent water bodies
                    }
                    else
                    {
                        input.FUEL->data[r][c] = FastWildfireModel::defaultFuelFromLandUse(luClass, input.legacy);
                    }
                }
                else
                {
                    input.FUEL->data[r][c] = 0.30f; // Default wildland fuel load
                }
            }
        }
    }

    // Ensure custom-loaded fuel rasters also zero out ocean
    if (input.FUEL && input.DEM)
    {
        for (int r = 0; r < input.DEM->nrRows(); ++r)
        {
            for (int c = 0; c < input.DEM->nrCols(); ++c)
            {
                if (!pcr::isMV(input.DEM->data[r][c]) && input.DEM->data[r][c] <= 0.0f)
                {
                    input.FUEL->data[r][c] = 0.0f;
                }
            }
        }
    }

    // Standard fuel models (-fuelmethod sb40, -fuelmodelout, -spread)
    FWFApplyFuelMethod(parser,input,customurl);

    // Save baseline fuel before adaptations
    input.BASELINE_FUEL = std::make_shared<GeoMapf>(*input.FUEL);

    // -------------------------------------------------------------------------
    // 4. Adaptations Support (-adaptations <geojson/url/file>)
    // Supports fuel breaks, fuel thinning, clearing, and canopy treatments
    // -------------------------------------------------------------------------
    if (parser.IsArgSet("adaptations"))
    {
        std::string data_or_url = parser.GetValue("adaptations", 0);
        FF::coutI << "[FastWildfire] Applying wildfire adaptations from: " << data_or_url << std::endl;

        ShapeFile* s = GetShapeFileFromFileURLorData(data_or_url);
        if (s != nullptr)
        {
            FF::coutI << "[FastWildfire] Adaptations loaded with " << s->GetShapeCount() << " shapes." << std::endl;
            input.has_adaptations = true;

            // 1. Direct fuel break / firebreak / barrier features -> set fuel flammability to 0.01 (non-spread barrier)
            auto items_break = GetValidFeaturesWithAttribute(s, "fuelbreak");
            if (items_break->GetFeatureCount() == 0) items_break = GetValidFeaturesWithAttribute(s, "firebreak");
            if (items_break->GetFeatureCount() == 0) items_break = GetValidFeaturesWithAttribute(s, "barrier");

            if (items_break->GetFeatureCount() > 0)
            {
                FF::coutI << "[FastWildfire] Applying " << items_break->GetFeatureCount() << " fuelbreak / firebreak barrier features (F=0.01)." << std::endl;
                Rasterize(input.FUEL.get(), items_break.get(), "", true, 0.01f, false, false, false);
            }

            // 2. Specific target fuel flammability values ("fuel", "flammability")
            auto items_fuel = GetValidFeaturesWithAttribute(s, "fuel");
            if (items_fuel->GetFeatureCount() == 0) items_fuel = GetValidFeaturesWithAttribute(s, "flammability");
            if (items_fuel->GetFeatureCount() > 0)
            {
                std::string att = items_fuel->GetLayer(0)->GetAttributeIndex("fuel") >= 0 ? "fuel" : "flammability";
                FF::coutI << "[FastWildfire] Applying " << items_fuel->GetFeatureCount() << " target fuel features (attr: " << att << ")." << std::endl;
                Rasterize(input.FUEL.get(), items_fuel.get(), att, false, 0.0, false, false, false);
            }

            // 3. Multiplicative fuel thinning ("thinning", "fuel_mult")
            auto items_thin = GetValidFeaturesWithAttribute(s, "thinning");
            if (items_thin->GetFeatureCount() == 0) items_thin = GetValidFeaturesWithAttribute(s, "fuel_mult");
            if (items_thin->GetFeatureCount() > 0)
            {
                std::string att = items_thin->GetLayer(0)->GetAttributeIndex("thinning") >= 0 ? "thinning" : "fuel_mult";
                FF::coutI << "[FastWildfire] Applying " << items_thin->GetFeatureCount() << " fuel thinning multiplier features (attr: " << att << ")." << std::endl;
                Rasterize(input.FUEL.get(), items_thin.get(), att, false, 0.0, false, false, false);
            }

            // 4. Terrain modifications ("elev", "elevation")
            auto items_elev = GetValidFeaturesWithAttribute(s, "elev");
            if (items_elev->GetFeatureCount() == 0) items_elev = GetValidFeaturesWithAttribute(s, "elevation");
            if (items_elev->GetFeatureCount() > 0)
            {
                std::string att = items_elev->GetLayer(0)->GetAttributeIndex("elev") >= 0 ? "elev" : "elevation";
                Rasterize(input.DEM.get(), items_elev.get(), att, false, 0.0, false, false, false);
            }

            delete s;
        }
        else
        {
            FF::coutE << "[FastWildfire] Failed to load or parse adaptations from: " << data_or_url << std::endl;
        }
    }

    // -------------------------------------------------------------------------
    // 5. Soil Moisture Inputs & Annual Statistics (-sm, -d_sm, or -autohazard)
    // -------------------------------------------------------------------------
    if (parser.IsArgSet("sm"))
    {
        std::string smStr = parser.GetValue("sm", 0);
        try
        {
            double smVal = std::stod(smStr);
            input.SOIL_MOISTURE = input.DEM->GetCopySP(static_cast<float>(smVal));
            input.SM_MIN = input.DEM->GetCopySP(static_cast<float>(smVal));
            input.SM_MAX = input.DEM->GetCopySP(static_cast<float>(smVal));
            input.SM_MEAN = input.DEM->GetCopySP(static_cast<float>(smVal));
            input.SM_VAR = input.DEM->GetCopySP(0.0f);
        }
        catch (...)
        {
            GeoMapf* raw_sm = readRaster(smStr);
            if (raw_sm)
            {
                input.SOIL_MOISTURE = std::shared_ptr<GeoMapf>(RasterWarpGetCopy(input.DEM.get(), raw_sm, "bilinear"));
                input.SM_MIN = input.SOIL_MOISTURE;
                input.SM_MAX = input.SOIL_MOISTURE;
                input.SM_MEAN = input.SOIL_MOISTURE;
                input.SM_VAR = input.DEM->GetCopySP0();
                delete raw_sm;
            }
        }
    }

    if (!input.SOIL_MOISTURE && (parser.IsArgSet("d_sm") || parser.IsArgSet("autohazard") || parser.IsArgSet("autoscenario")))
    {
        FF::coutI << "[FastWildfire] Fetching global soil moisture dataset (SOILM) and monthly stats..." << std::endl;
        double q_sm = input.sm_quantile_design; // see section 1b (legacy: 1/RP, design mode: companion quantile)

        auto sm_stats = FetchFastModelSoilMoistureMonthlyStats(input.DEM, input.DEM, q_sm, input.ff_input_token, customurl);
        if (sm_stats)
        {
            input.SOIL_MOISTURE = sm_stats->sm_quantile ? sm_stats->sm_quantile : sm_stats->sm_min;
            input.SM_MIN = sm_stats->sm_min;
            input.SM_MAX = sm_stats->sm_max;
            input.SM_MEAN = sm_stats->sm_mean;
            input.SM_VAR = sm_stats->sm_var;
            FF::coutI << "    [+] Soil moisture data loaded. Regional stats will modulate fire danger and fuel curing." << std::endl;
        }
    }

    // -------------------------------------------------------------------------
    // 6. Ambient Temperature Inputs
    // -------------------------------------------------------------------------
    if (parser.IsArgSet("temp"))
    {
        std::string tempStr = parser.GetValue("temp", 0);
        try
        {
            double tVal = std::stod(tempStr);
            input.TEMP_EXT = input.DEM->GetCopySP(static_cast<float>(tVal));
        }
        catch (...)
        {
            GeoMapf* raw_t = readRaster(tempStr);
            if (raw_t)
            {
                input.TEMP_EXT = std::shared_ptr<GeoMapf>(RasterWarpGetCopy(input.DEM.get(), raw_t, "bilinear"));
                delete raw_t;
            }
        }
    }

    if (parser.IsArgSet("temp_comp"))
    {
        std::string tempCompStr = parser.GetValue("temp_comp", 0);
        try
        {
            double tCompVal = std::stod(tempCompStr);
            input.TEMP_COMP = input.DEM->GetCopySP(static_cast<float>(tCompVal));
        }
        catch (...)
        {
            GeoMapf* raw_t = readRaster(tempCompStr);
            if (raw_t)
            {
                input.TEMP_COMP = std::shared_ptr<GeoMapf>(RasterWarpGetCopy(input.DEM.get(), raw_t, "bilinear"));
                delete raw_t;
            }
        }
    }

    if (!input.TEMP_EXT)
    {
        // Try fetching ERA5-Land GEV temperatures
        bool fetched = FWFPrep::FetchERA5LTemperatureQuantiles(
            input.DEM,
            input.return_period_ext_design,
            input.return_period_comp,
            input.ff_input_token,
            customurl,
            input.TEMP_EXT,
            input.TEMP_COMP
        );

        if (!fetched || !input.TEMP_EXT)
        {
            // Placeholder fallback based on latitude
            LSMVector2 center = input.DEM->GetPixelLngLat(input.DEM->nrRows() / 2, input.DEM->nrCols() / 2);
            double absLat = std::abs(center.y);
            double baseT = 38.0 - 0.22 * absLat;
            double tExt = baseT + 1.8 * std::log(std::max(1.5, input.return_period_ext_design / 2.0));
            double tComp = baseT + 1.8 * std::log(std::max(1.5, input.return_period_comp / 2.0));

            FF::coutI << "[FastWildfire] Using latitude-based temperature quantiles: T_ext = "
                      << tExt << " C, T_comp = " << tComp << " C" << std::endl;

            input.TEMP_EXT = input.DEM->GetCopySP(static_cast<float>(tExt));
            input.TEMP_COMP = input.DEM->GetCopySP(static_cast<float>(tComp));
        }
    }

    if (!input.TEMP_COMP && input.TEMP_EXT)
    {
        input.TEMP_COMP = std::make_shared<GeoMapf>(*input.TEMP_EXT);
        for (int r = 0; r < input.TEMP_COMP->nrRows(); ++r)
        {
            for (int c = 0; c < input.TEMP_COMP->nrCols(); ++c)
            {
                if (!pcr::isMV(input.TEMP_COMP->data[r][c]))
                {
                    input.TEMP_COMP->data[r][c] -= 6.0f; // 6 deg cooler baseline
                }
            }
        }
    }

    // -------------------------------------------------------------------------
    // 6. Dew Point and Relative Humidity Inputs
    // -------------------------------------------------------------------------
    if (parser.IsArgSet("dewpoint") || parser.IsArgSet("td"))
    {
        std::string flag = parser.IsArgSet("dewpoint") ? "dewpoint" : "td";
        std::string tdStr = parser.GetValue(flag, 0);
        try
        {
            double tdVal = std::stod(tdStr);
            input.DEWPOINT = input.DEM->GetCopySP(static_cast<float>(tdVal));
        }
        catch (...)
        {
            GeoMapf* raw_td = readRaster(tdStr);
            if (raw_td)
            {
                input.DEWPOINT = std::shared_ptr<GeoMapf>(RasterWarpGetCopy(input.DEM.get(), raw_td, "bilinear"));
                delete raw_td;
            }
        }
    }

    if (!input.DEWPOINT && parser.IsArgSet("rh"))
    {
        // Invert Magnus formula from explicit RH and T_ext
        double rhVal = parser.GetValueD("rh", 0);
        input.DEWPOINT = input.DEM->GetCopySP0();
        for (int r = 0; r < input.DEM->nrRows(); ++r)
        {
            for (int c = 0; c < input.DEM->nrCols(); ++c)
            {
                if (!pcr::isMV(input.TEMP_EXT->data[r][c]))
                {
                    double t = input.TEMP_EXT->data[r][c];
                    double alpha = ((17.625 * t) / (243.04 + t)) + std::log(std::clamp(rhVal, 1.0, 100.0) / 100.0);
                    double td = (243.04 * alpha) / (17.625 - alpha);
                    input.DEWPOINT->data[r][c] = static_cast<float>(td);
                }
                else
                {
                    pcr::setMV(input.DEWPOINT->data[r][c]);
                }
            }
        }
    }

    // -------------------------------------------------------------------------
    // 7. Directional Wind Speeds (12 sectors)
    // -------------------------------------------------------------------------
    if (parser.IsArgSet("fastwind") || parser.IsArgSet("fw"))
    {
        std::string flag = parser.IsArgSet("fastwind") ? "fastwind" : "fw";
        std::string fwPath = parser.GetValue(flag, 0);
        FF::coutI << "[FastWildfire] Loading FastWind terrain-resolved wind field from: " << fwPath << std::endl;

        GeoMapf* raw_fw = readRaster(fwPath);
        if (raw_fw)
        {
            auto warped_fw = std::shared_ptr<GeoMapf>(RasterWarpGetCopy(input.DEM.get(), raw_fw, "bilinear"));
            delete raw_fw;
            for (int k = 0; k < FastWildfireModel::NUM_SECTORS; ++k)
            {
                input.FASTWIND[k] = warped_fw;
            }
        }
    }

    // Scalar or GeoTIFF uniform wind override
    std::shared_ptr<GeoMapf> uniform_w_ext = nullptr;
    std::shared_ptr<GeoMapf> uniform_w_comp = nullptr;

    if (parser.IsArgSet("wind"))
    {
        std::string wStr = parser.GetValue("wind", 0);
        try
        {
            double wVal = std::stod(wStr);
            uniform_w_ext = input.DEM->GetCopySP(static_cast<float>(wVal));
        }
        catch (...)
        {
            GeoMapf* raw_w = readRaster(wStr);
            if (raw_w)
            {
                uniform_w_ext = std::shared_ptr<GeoMapf>(RasterWarpGetCopy(input.DEM.get(), raw_w, "bilinear"));
                delete raw_w;
            }
        }
    }

    if (parser.IsArgSet("wind_comp"))
    {
        std::string wCompStr = parser.GetValue("wind_comp", 0);
        try
        {
            double wCompVal = std::stod(wCompStr);
            uniform_w_comp = input.DEM->GetCopySP(static_cast<float>(wCompVal));
        }
        catch (...)
        {
            GeoMapf* raw_w = readRaster(wCompStr);
            if (raw_w)
            {
                uniform_w_comp = std::shared_ptr<GeoMapf>(RasterWarpGetCopy(input.DEM.get(), raw_w, "bilinear"));
                delete raw_w;
            }
        }
    }

    // Populate directional sectors 0..11
    bool fetch_wind_gev = parser.IsArgSet("d_wind") || parser.IsArgSet("autohazard") || (!uniform_w_ext && input.FASTWIND[0] == nullptr);

    if (fetch_wind_gev)
    {
        FF::coutI << "[FastWildfire] Fetching ERA5-Land Directional Wind GEV quantiles (12 sectors)..." << std::endl;
        for (int k = 0; k < FastWildfireModel::NUM_SECTORS; ++k)
        {
            std::shared_ptr<GeoMapf> wExt, wComp;
            bool ok = FWFPrep::FetchERA5LWindQuantilesForSector(
                input.DEM,
                k,
                input.return_period_ext_design,
                input.return_period_comp,
                input.ff_input_token,
                customurl,
                wExt,
                wComp
            );

            if (ok && wExt && wComp)
            {
                input.WIND_EXT[k] = wExt;
                input.WIND_COMP[k] = wComp;
            }
            else
            {
                // Fallback directional wind modulation
                double baseExt = 40.0 + 8.0 * std::cos((k * 30.0 - 240.0) * M_PI / 180.0); // Prevailing westerly
                double baseComp = baseExt * 0.50;
                input.WIND_EXT[k] = input.DEM->GetCopySP(static_cast<float>(baseExt));
                input.WIND_COMP[k] = input.DEM->GetCopySP(static_cast<float>(baseComp));
            }
        }
    }
    else if (uniform_w_ext)
    {
        for (int k = 0; k < FastWildfireModel::NUM_SECTORS; ++k)
        {
            input.WIND_EXT[k] = uniform_w_ext;
            if (uniform_w_comp)
            {
                input.WIND_COMP[k] = uniform_w_comp;
            }
            else
            {
                input.WIND_COMP[k] = std::make_shared<GeoMapf>(*uniform_w_ext);
                for (int r = 0; r < input.WIND_COMP[k]->nrRows(); ++r)
                {
                    for (int c = 0; c < input.WIND_COMP[k]->nrCols(); ++c)
                    {
                        if (!pcr::isMV(input.WIND_COMP[k]->data[r][c]))
                        {
                            input.WIND_COMP[k]->data[r][c] *= 0.55f;
                        }
                    }
                }
            }
        }
    }

    // -------------------------------------------------------------------------
    // 8. Ignition Sources (-ignition)
    // -------------------------------------------------------------------------
    if (parser.IsArgSet("ignition"))
    {
        std::string ignPath = parser.GetValue("ignition", 0);
        FF::coutI << "[FastWildfire] Loading ignition sources from: " << ignPath << std::endl;
        GeoMapf* raw_ign = readRaster(ignPath);
        if (raw_ign)
        {
            input.IGNITION = std::shared_ptr<GeoMapf>(RasterWarpGetCopy(input.DEM.get(), raw_ign, "nearest"));
            delete raw_ign;
        }
    }

    // ECMWF forecast weather (-forecast RUN HOUR)
    if (FWFApplyForecast(parser,input,customurl) < 0) return -1;

    FF::coutI << "[FastWildfire] Model input preparation complete." << std::endl;
    return 0;
}

#endif // FWFINPUTPREPARE_H
