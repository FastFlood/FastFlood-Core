//
// Created for FastHail CLI
//

#ifndef FHAINPUTPREPARE_H
#define FHAINPUTPREPARE_H

#include <iostream>
#include <memory>
#include <string>
#include <vector>
#include <algorithm>
#include <future>
#include <cmath>
#include <cctype>

#include "../climodelinputs.h"
#include "../common/defines.h"
#include "../common/fferror.h"
#include "../common/globalffdataconstants.h"
#include "../geospatial/map/algorithms.h"
#include "../geospatial/shape/shapefile.h"
#include "../model/fasthail/fasthail.h"
#include "../model/fastmodeldata/modeldatafetcher.h"
#include "../util/cl/clargparser.h"
#include "../algorithms/rasteralgorithms/rasterize.h"
#include "../algorithms/filter/dtmfilter.h"
#include "../ffinputprepare.h"
#include "fhamodelinput.h"
#include "../web/cogtif/cogtif.h"
#include "../../model/fastmodeldata/fastmodelhail.h"
#include "../../util/textnumber.h"



inline int FHAInputPrepare(ArgParser &parser, FHAInputs &input)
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

    input.use_direct_rp = parser.IsArgSet("direct");
    if (parser.IsArgSet("rp"))
    {
        input.return_period = parser.GetValueD("rp", 0);
    }
    if (parser.IsArgSet("wind_rp"))
    {
        input.wind_return_period = parser.GetValueD("wind_rp", 0);
    }
    if (parser.IsArgSet("thresh"))
    {
        input.threshold_cm = parser.GetValueD("thresh", 0);
    }
    if (parser.IsArgSet("canopyprot"))
    {
        input.canopy_interception = static_cast<float>(std::clamp(parser.GetValueD("canopyprot", 0), 0.0, 1.0));
    }

    // -------------------------------------------------------------------------
    // 1. Parse autohazard, autoscenario, and climate options
    // -------------------------------------------------------------------------
    bool has_clim_scenario = false;
    std::string auto_climate_scenario = "";
    std::string auto_climate_period = "2080";
    std::string auto_climate_quantile = "50";

    if (parser.IsArgSet("autohazard"))
    {
        if (!parser.IsArgSet("dem") && !parser.IsArgSet("autodem"))
        {
            parser.Parse("-autodem", {
                parser.GetValue("autohazard", 0),
                parser.GetValue("autohazard", 1),
                parser.GetValue("autohazard", 2),
                parser.GetValue("autohazard", 3),
                parser.GetValue("autohazard", 6)
            });
        }

        std::string proc = parser.GetValue("autohazard", 4);
        if (ParseHailClimateOptionString(proc, auto_climate_scenario, auto_climate_period, auto_climate_quantile))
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

        parser.Parse("-burncoast", {});
        parser.Parse("-d_lu", {});
        parser.Parse("-d_bh", {});
    }

    if (parser.IsArgSet("autoscenario"))
    {
        if (!parser.IsArgSet("dem") && !parser.IsArgSet("autodem"))
        {
            parser.Parse("-autodem", {
                parser.GetValue("autoscenario", 0),
                parser.GetValue("autoscenario", 1),
                parser.GetValue("autoscenario", 2),
                parser.GetValue("autoscenario", 3),
                parser.GetValue("autoscenario", 6)
            });
        }

        std::string scen_arg = parser.GetValue("autoscenario", 5);
        if (ParseHailClimateOptionString(scen_arg, auto_climate_scenario, auto_climate_period, auto_climate_quantile))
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

        parser.Parse("-burncoast", {});
        parser.Parse("-d_lu", {});
        parser.Parse("-d_bh", {});
    }

    if (parser.IsArgSet("climate"))
    {
        std::string clim_arg = parser.GetValue("climate", 0);
        if (ParseHailClimateOptionString(clim_arg, auto_climate_scenario, auto_climate_period, auto_climate_quantile))
        {
            has_clim_scenario = true;
        }
        else if (!clim_arg.empty() && clim_arg != "none" && clim_arg != "current")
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
        if (parser.GetValueCount("climate") > 3 && !parser.GetValue("climate", 3).empty())
        {
            TryParseNumber(parser.GetValue("climate", 3), input.return_period);
        }
    }

    input.has_clim_scenario = has_clim_scenario;
    input.auto_climate_scenario = auto_climate_scenario;
    input.auto_climate_period = auto_climate_period;
    input.auto_climate_quantile = auto_climate_quantile;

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

        std::string resolution = "2.5m";
        float resolution_size = 2.5f;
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
        if (resChoice == "veryhigh")
        {
            if (kmeters_size > 128.0 * 4.0) { resolution = "300m"; resolution_size = 300.0f; }
            else if (kmeters_size > 64.0 * 4.0) { resolution = "150m"; resolution_size = 150.0f; }
            else if (kmeters_size > 32.0 * 4.0) { resolution = "80m"; resolution_size = 80.0f; }
            else if (kmeters_size > 16.0 * 4.0) { resolution = "40m"; resolution_size = 40.0f; }
            else if (kmeters_size > 8.0 * 4.0) { resolution = "20m"; resolution_size = 20.0f; }
            else if (kmeters_size > 4.0 * 4.0) { resolution = "10m"; resolution_size = 10.0f; }
            else if (kmeters_size > 2.0 * 4.0) { resolution = "5m"; resolution_size = 5.0f; }
        }
        else if (resChoice == "high")
        {
            if (kmeters_size > 128.0 * 1.5) { resolution = "300m"; resolution_size = 300.0f; }
            else if (kmeters_size > 64.0 * 1.5) { resolution = "150m"; resolution_size = 150.0f; }
            else if (kmeters_size > 32.0 * 1.5) { resolution = "80m"; resolution_size = 80.0f; }
            else if (kmeters_size > 16.0 * 1.5) { resolution = "40m"; resolution_size = 40.0f; }
            else if (kmeters_size > 8.0 * 1.5) { resolution = "20m"; resolution_size = 20.0f; }
            else if (kmeters_size > 4.0 * 1.5) { resolution = "10m"; resolution_size = 10.0f; }
            else if (kmeters_size > 2.0 * 1.5) { resolution = "5m"; resolution_size = 5.0f; }
        }
        else if (resChoice == "medium")
        {
            if (kmeters_size > 128.0 * 0.6) { resolution = "300m"; resolution_size = 300.0f; }
            else if (kmeters_size > 64.0 * 0.6) { resolution = "150m"; resolution_size = 150.0f; }
            else if (kmeters_size > 32.0 * 0.6) { resolution = "80m"; resolution_size = 80.0f; }
            else if (kmeters_size > 16.0 * 0.6) { resolution = "40m"; resolution_size = 40.0f; }
            else if (kmeters_size > 8.0 * 0.6) { resolution = "20m"; resolution_size = 20.0f; }
            else if (kmeters_size > 4.0 * 0.6) { resolution = "10m"; resolution_size = 10.0f; }
            else if (kmeters_size > 2.0 * 0.6) { resolution = "5m"; resolution_size = 5.0f; }
        }
        else if (resChoice == "low")
        {
            if (kmeters_size > 128.0 * 0.3) { resolution = "300m"; resolution_size = 300.0f; }
            else if (kmeters_size > 64.0 * 0.3) { resolution = "150m"; resolution_size = 150.0f; }
            else if (kmeters_size > 32.0 * 0.3) { resolution = "80m"; resolution_size = 80.0f; }
            else if (kmeters_size > 16.0 * 0.3) { resolution = "40m"; resolution_size = 40.0f; }
            else if (kmeters_size > 8.0 * 0.3) { resolution = "20m"; resolution_size = 20.0f; }
            else if (kmeters_size > 4.0 * 0.3) { resolution = "10m"; resolution_size = 10.0f; }
            else if (kmeters_size > 2.0 * 0.3) { resolution = "5m"; resolution_size = 5.0f; }
        }
        else
        {
            resolution = resChoice;
        }

        if (!(resolution == "20m" || resolution == "40m"))
        {
            dem_source = "cop30";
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
            std::stod(parser.GetValue("d_dem", 2)),
            std::stod(parser.GetValue("d_dem", 3)),
            std::stod(parser.GetValue("d_dem", 4)),
            std::stod(parser.GetValue("d_dem", 5)),
            input.ff_input_token,
            customurl);

        if (!demh)
        {
            FF::coutE << "Error while downloading dem raster: " << parser.GetValue("d_dem", 0) << std::endl;
            return -1;
        }
        DEM = demh;
    }
    else if (parser.IsArgSet("dem"))
    {
        DEM = LoadFFInputMap(parser.GetValue("dem", 0));
        if (!DEM)
        {
            FF::coutE << "Error while reading dem raster: " << parser.GetValue("dem", 0) << std::endl;
            return -1;
        }
    }
    else
    {
        FF::coutE << "No DEM provided. Use -dem, -d_dem or -autohazard." << std::endl;
        return -1;
    }

    if (DEM)
    {
        if (parser.IsArgSet("d_demfillnational"))
        {
            std::vector<int> countries = GetPossibleCountryIDS(DEM);
            for (int i = 0; i < countries.size(); ++i)
            {
                NDEM demtry;
                bool found = false;
                for (int j = 0; j < g_dem_list.size(); ++j)
                {
                    if (countries[i] == g_dem_list[j].country_id)
                    {
                        found = true;
                        demtry = g_dem_list[j];
                        break;
                    }
                }
                if (!found) continue;

                std::vector<GeoMapf*> dem_national = GetAndWarpRTMap(DEM.get(), demtry.name, demtry.available_levels, input.ff_input_token, "bicubic", false, 1e-30, customurl, false);
                if (!dem_national.empty())
                {
                    if (dem_national[0] != nullptr)
                    {
                        BlendNationalDEMIntoGlobalDEM(DEM.get(), dem_national[0]);
                    }
                    Safe_Delete_MapVector(dem_national);
                }
            }
        }

        if (parser.IsArgSet("demfill"))
        {
            std::string demfill_path = parser.GetValue("demfill", 0);
            FF_INFO("Merging user DEM (-demfill) into elevation model: " + demfill_path);

            std::shared_ptr<GeoMapf> demfill_raw = LoadFFInputMap(demfill_path);
            if (!demfill_raw)
            {
                FF::coutE << "Error while reading demfill raster: " << demfill_path << std::endl;
                return -1;
            }

            std::shared_ptr<GeoMapf> demfill_warped = DEM->GetCopySP0();
            demfill_warped->setAllMV();

            {
                std::lock_guard<std::mutex> lock(vsimem_mutex);
                WarpMapToTarget({demfill_warped.get()}, {demfill_raw.get()}, "bicubic");
            }

            bool has_valid_data = false;
            for (int r = 0; r < demfill_warped->nrRows(); ++r)
            {
                for (int c = 0; c < demfill_warped->nrCols(); ++c)
                {
                    float v = demfill_warped->data[r][c];
                    if (!pcr::isMV(v) && std::isnormal(v) && v < 1e10f && v > -1e10f)
                    {
                        has_valid_data = true;
                        break;
                    }
                }
                if (has_valid_data) break;
            }

            if (has_valid_data)
            {
                FF::coutI << "Merge user DEM seamlessly into elevation model..." << std::endl;
                BlendNationalDEMIntoGlobalDEM(DEM.get(), demfill_warped.get());
            }

            for (int r = 0; r < DEM->nrRows(); ++r)
            {
                for (int c = 0; c < DEM->nrCols(); ++c)
                {
                    if (!std::isnormal(DEM->data[r][c]))
                    {
                        pcr::setMV(DEM->data[r][c]);
                    }
                }
            }
        }

        if (parser.IsArgSet("dfhydrocut"))
        {
            GeoMapf* res = DEMFilterHydroCut(DEM.get());
            DEM = std::shared_ptr<GeoMapf>(res);
        }

        if (parser.IsArgSet("fillgaps"))
        {
            MapDataFill(DEM.get(), parser.GetValueI("fillgaps", 0), 200, true);
        }

        input.DEM = DEM;
    }
    else
    {
        FF::coutE << "Could not load or download a DEM." << std::endl;
        return -1;
    }

    for (int r = 0; r < input.DEM->nrRows(); ++r)
    {
        for (int c = 0; c < input.DEM->nrCols(); ++c)
        {
            if (!std::isnormal(input.DEM->data[r][c]))
            {
                input.DEM->data[r][c] = 0.0f;
            }
        }
    }
    MapDataFill(input.DEM.get(), std::max(input.DEM->nrRows(), input.DEM->nrCols()), 10, false);

    if (parser.IsArgSet("burncoast"))
    {
        if (input.DEM)
        {
            FF_INFO("Downloading land polygons to adjust DEM (force ocean to 0)...");
            ShapeFile* data_land = DownloadAndParseGlobalPMTiles(
                input.DEM.get(),
                "https://pmtiles.fastflood.workers.dev/land_polygons.pmtiles/{z}/{x}/{y}.mvt",
                {6, 7, 8, 9, 10, 11, 12},
                input.ff_input_token, 1.0, 1.0);

            if (data_land)
            {
                if (data_land->GetFeatureCount() > 0)
                {
                    GeoMapf* mask_land = input.DEM->GetCopy0();
                    Rasterize(mask_land, data_land, "", true, 1.0f, false, false, false);

                    for (int r = 0; r < input.DEM->nrRows(); r++)
                    {
                        for (int c = 0; c < input.DEM->nrCols(); c++)
                        {
                            if (mask_land->data[r][c] < 0.5f)
                            {
                                input.DEM->data[r][c] = 0.0f;
                            }
                        }
                    }
                    delete mask_land;
                }
                delete data_land;
            }
        }
    }

    // -------------------------------------------------------------------------
    // 3. Domain Center Coordinates
    // -------------------------------------------------------------------------
    LSMVector2 center = input.DEM->GetPixelLngLat(input.DEM->nrRows() / 2, input.DEM->nrCols() / 2);
    input.longitude = center.x;
    input.latitude = center.y;
    FF::coutI << "Estimated domain center: lat = " << input.latitude << ", lon = " << input.longitude << std::endl;

    // -------------------------------------------------------------------------
    // 4. Building Heights (BH)
    // -------------------------------------------------------------------------
    bool force_bh_vec = parser.IsArgSet("forcebhvec");
    bool force_bh_grid = parser.IsArgSet("forcebhgrid");
    if (force_bh_vec && force_bh_grid)
    {
        force_bh_vec = false;
        force_bh_grid = false;
    }
    bool use_grid_bh = (input.DEM->cellSizeX() > 30.0 && !force_bh_vec) || force_bh_grid;

    if (parser.IsArgSet("bh"))
    {
        input.BH = LoadFFInputMap(parser.GetValue("bh", 0));
        if (!input.BH)
        {
            FF::coutE << "Error while reading building height raster: " << parser.GetValue("bh", 0) << std::endl;
            return -1;
        }
    }
    else if (parser.IsArgSet("d_bh"))
    {
        if (use_grid_bh)
        {
            FF::coutI << "Downloading gridded building height data..." << std::endl;
            std::vector<GeoMapf*> bands_nbh = GetAndWarpRTMap(input.DEM.get(), "lu_bh", {10, 9}, input.ff_input_token, "bicubic", false, 1e-30, customurl, false);
            if (bands_nbh.size() != 1 || !bands_nbh[0])
            {
                Safe_Delete_MapVector(bands_nbh);
                FF::coutE << "Error during building height download." << std::endl;
                return -1;
            }
            input.BH = std::shared_ptr<GeoMapf>(bands_nbh[0]);
        }
        else
        {
            FF::coutI << "Downloading vector building data and rasterizing..." << std::endl;
            ShapeFile* data_build = DownloadAndParseGlobalPMTiles(
                input.DEM.get(),
                "https://pmtiles.fastflood.workers.dev/goog_msft_osm.pmtiles/{z}/{x}/{y}.mvt",
                {15},
                input.ff_input_token, 1.0, 1.0);

            std::vector<GeoMapf*> bands_nbh = GetAndWarpRTMap(input.DEM.get(), "lu_bh", {10, 9}, input.ff_input_token, "bicubic", false, 1e-30, customurl, false);
            if (bands_nbh.size() != 1 || !bands_nbh[0])
            {
                Safe_Delete_MapVector(bands_nbh);
                if (data_build) delete data_build;
                FF::coutE << "Error during building height raster download." << std::endl;
                return -1;
            }

            auto bh_map = input.DEM->GetCopySP(0.0f);
            if (data_build)
            {
                Rasterize(bh_map.get(), data_build, "", true, 1.0, false, false, false);
                delete data_build;
            }

            for (int r = 0; r < bh_map->nrRows(); ++r)
            {
                for (int c = 0; c < bh_map->nrCols(); ++c)
                {
                    bh_map->data[r][c] = bh_map->data[r][c] * std::max(2.0f, bands_nbh[0]->data[r][c]);
                }
            }

            Safe_Delete_MapVector(bands_nbh);
            input.BH = bh_map;
        }
    }

    if (!input.BH)
    {
        input.BH = input.DEM->GetCopySP0();
    }

    // -------------------------------------------------------------------------
    // 5. Land Use (LU) & Canopy Height (CH)
    // -------------------------------------------------------------------------
    if (parser.IsArgSet("ch"))
    {
        input.CH = LoadFFInputMap(parser.GetValue("ch", 0));
        if (!input.CH)
        {
            FF::coutE << "Error while reading canopy height raster: " << parser.GetValue("ch", 0) << std::endl;
            return -1;
        }
    }

    if (parser.IsArgSet("d_lu") || parser.IsArgSet("autohazard") || parser.IsArgSet("autoscenario"))
    {
        FF::coutI << "Downloading Land Use and Canopy Height datasets..." << std::endl;
        std::vector<GeoMapf*> bands_lu = GetAndWarpRTMap(input.DEM.get(), "lu", {12, 11, 10, 9, 8, 7, 6}, input.ff_input_token, "nearest", false, 1e-30, customurl, true);
        std::vector<GeoMapf*> bands_ch = GetAndWarpRTMap(input.DEM.get(), "lu_ch", {9, 10, 12, 13}, input.ff_input_token, "bicubic", false, 1e-30, customurl, false);

        if (!bands_lu.empty() && bands_lu[0])
        {
            input.LU = std::shared_ptr<GeoMapf>(bands_lu[0]);
            bands_lu[0] = nullptr;
        }
        Safe_Delete_MapVector(bands_lu);

        if (!bands_ch.empty() && bands_ch[0])
        {
            input.CH = std::shared_ptr<GeoMapf>(bands_ch[0]);
            bands_ch[0] = nullptr;
        }
        Safe_Delete_MapVector(bands_ch);

        if (input.CH)
        {
            GeoMapf* lu_raw = input.LU ? input.LU.get() : nullptr;
            for (int r = 0; r < input.CH->nrRows(); ++r)
            {
                for (int c = 0; c < input.CH->nrCols(); ++c)
                {
                    if (pcr::isMV(input.CH->data[r][c]))
                    {
                        float vegH = 0.0f;
                        if (lu_raw && !pcr::isMV(lu_raw->data[r][c]))
                        {
                            int luClass = static_cast<int>(lu_raw->data[r][c]);
                            if (luClass == 10 || luClass == 95) vegH = 12.0f;
                            else if (luClass == 20) vegH = 2.5f;
                        }
                        input.CH->data[r][c] = vegH;
                    }
                    else if (input.CH->data[r][c] < 0.0f)
                    {
                        input.CH->data[r][c] = 0.0f;
                    }
                }
            }
        }
    }

    if (!input.CH)
    {
        input.CH = input.DEM->GetCopySP0();
    }
    if (!input.LU)
    {
        input.LU = input.DEM->GetCopySP(50.0f);
    }

    // -------------------------------------------------------------------------
    // 5b. Adaptations & Barriers support (-adaptations <geojson/shapefile>, -barriers)
    // Supports roof coverings, hail nets, UL 2218 Class 1-4 impact-resistant roofs,
    // numeric protection factors, impact thresholds [J], canopy/building/elevation edits.
    // -------------------------------------------------------------------------
    input.ADAPT_PROT = input.DEM->GetCopySP0();
    input.ADAPT_THRESH_J = input.DEM->GetCopySP0();

    if (parser.IsArgSet("adaptations"))
    {
        std::string data_or_url = parser.GetValue("adaptations", 0);
        FF::coutI << "[FastHail] Adaptation input: " << data_or_url << std::endl;

        ShapeFile * s = GetShapeFileFromFileURLorData(data_or_url);
        if (s == nullptr)
        {
            return -1;
        }
        FF::coutI << "[FastHail] Adaptation input loaded with " << s->GetShapeCount() << " shapes." << std::endl;

        bool matched_any_specific_attribute = false;

        // 1. Elevation modifications (elev, elevation, elev_add, elevation_add)
        if (input.DEM)
        {
            auto items_elev = GetValidFeaturesWithAttribute(s, "elev");
            if (items_elev->GetFeatureCount() == 0) items_elev = GetValidFeaturesWithAttribute(s, "elevation");
            if (items_elev->GetFeatureCount() > 0)
            {
                matched_any_specific_attribute = true;
                std::string att = items_elev->GetLayer(0)->GetAttributeIndex("elev") >= 0 ? "elev" : "elevation";
                Rasterize(input.DEM.get(), items_elev.get(), att, false, 0.0, false, false, false);
            }

            auto items_elev_add = GetValidFeaturesWithAttribute(s, "elev_add", true);
            if (items_elev_add->GetFeatureCount() == 0) items_elev_add = GetValidFeaturesWithAttribute(s, "elevation_add", true);
            if (items_elev_add->GetFeatureCount() > 0)
            {
                matched_any_specific_attribute = true;
                std::string att = items_elev_add->GetLayer(0)->GetAttributeIndex("elev_add") >= 0 ? "elev_add" : "elevation_add";
                Rasterize(input.DEM.get(), items_elev_add.get(), att, false, 0.0, false, false, true);
            }
        }

        // 2. Building height modifications (bh, buildingheight, bh_add, buildingheight_add)
        if (input.BH)
        {
            auto items_bh = GetValidFeaturesWithAttribute(s, "bh");
            if (items_bh->GetFeatureCount() == 0) items_bh = GetValidFeaturesWithAttribute(s, "buildingheight");
            if (items_bh->GetFeatureCount() > 0)
            {
                matched_any_specific_attribute = true;
                std::string att = items_bh->GetLayer(0)->GetAttributeIndex("bh") >= 0 ? "bh" : "buildingheight";
                Rasterize(input.BH.get(), items_bh.get(), att, false, 0.0, false, false, false);
            }

            auto items_bh_add = GetValidFeaturesWithAttribute(s, "bh_add", true);
            if (items_bh_add->GetFeatureCount() == 0) items_bh_add = GetValidFeaturesWithAttribute(s, "buildingheight_add", true);
            if (items_bh_add->GetFeatureCount() > 0)
            {
                matched_any_specific_attribute = true;
                std::string att = items_bh_add->GetLayer(0)->GetAttributeIndex("bh_add") >= 0 ? "bh_add" : "buildingheight_add";
                Rasterize(input.BH.get(), items_bh_add.get(), att, false, 0.0, false, false, true);
            }
        }

        // 3. Canopy height modifications (ch, canopyheight, ch_add, canopyheight_add)
        if (input.CH)
        {
            auto items_ch = GetValidFeaturesWithAttribute(s, "ch");
            if (items_ch->GetFeatureCount() == 0) items_ch = GetValidFeaturesWithAttribute(s, "canopyheight");
            if (items_ch->GetFeatureCount() > 0)
            {
                matched_any_specific_attribute = true;
                std::string att = items_ch->GetLayer(0)->GetAttributeIndex("ch") >= 0 ? "ch" : "canopyheight";
                Rasterize(input.CH.get(), items_ch.get(), att, false, 0.0, false, false, false);
            }

            auto items_ch_add = GetValidFeaturesWithAttribute(s, "ch_add", true);
            if (items_ch_add->GetFeatureCount() == 0) items_ch_add = GetValidFeaturesWithAttribute(s, "canopyheight_add", true);
            if (items_ch_add->GetFeatureCount() > 0)
            {
                matched_any_specific_attribute = true;
                std::string att = items_ch_add->GetLayer(0)->GetAttributeIndex("ch_add") >= 0 ? "ch_add" : "canopyheight_add";
                Rasterize(input.CH.get(), items_ch_add.get(), att, false, 0.0, false, false, true);
            }
        }

        // 4. Numeric hail protection attributes (protection, prot, roof_protection, impact_reduction, reduction, shielding)
        const std::vector<std::string> prot_attr_names = {
            "protection", "prot", "roof_protection", "impact_reduction", "reduction", "shielding", "hail_protection"
        };
        for (const auto& attr_name : prot_attr_names)
        {
            auto items_prot = GetValidFeaturesWithAttribute(s, attr_name);
            if (items_prot->GetFeatureCount() > 0)
            {
                matched_any_specific_attribute = true;
                FF::coutI << "[FastHail] Applying " << items_prot->GetFeatureCount()
                          << " hail protection features from attribute '" << attr_name << "'." << std::endl;
                Rasterize(input.ADAPT_PROT.get(), items_prot.get(), attr_name, false, 0.0f, false, false, false);
            }
        }
        // Normalize percentage values (e.g. 65 -> 0.65) in ADAPT_PROT
        for (int r = 0; r < input.ADAPT_PROT->nrRows(); ++r)
        {
            for (int c = 0; c < input.ADAPT_PROT->nrCols(); ++c)
            {
                float v = input.ADAPT_PROT->data[r][c];
                if (!pcr::isMV(v) && std::isfinite(v))
                {
                    if (v > 1.0f && v <= 100.0f) v *= 0.01f;
                    input.ADAPT_PROT->data[r][c] = std::clamp(v, 0.0f, 0.98f);
                }
            }
        }

        // 5. Numeric impact energy threshold [J] (threshold_j, impact_threshold)
        const std::vector<std::string> thresh_attr_names = {"threshold_j", "impact_threshold"};
        for (const auto& attr_name : thresh_attr_names)
        {
            auto items_thr = GetValidFeaturesWithAttribute(s, attr_name);
            if (items_thr->GetFeatureCount() > 0)
            {
                matched_any_specific_attribute = true;
                FF::coutI << "[FastHail] Applying " << items_thr->GetFeatureCount()
                          << " impact energy threshold features from attribute '" << attr_name << "'." << std::endl;
                Rasterize(input.ADAPT_THRESH_J.get(), items_thr.get(), attr_name, false, 0.0f, false, false, false);
            }
        }

        // 6. Numeric UL 2218 / FM 4473 impact resistance class (1..4)
        const std::vector<std::string> class_attr_names = {"hail_class", "ul2218", "impact_class", "roof_class"};
        for (const auto& attr_name : class_attr_names)
        {
            auto items_cls = GetValidFeaturesWithAttribute(s, attr_name);
            if (items_cls->GetFeatureCount() > 0)
            {
                matched_any_specific_attribute = true;
                GeoMapf* cls_map = input.DEM->GetCopy0();
                Rasterize(cls_map, items_cls.get(), attr_name, false, 0.0f, false, false, false);
                for (int r = 0; r < cls_map->nrRows(); ++r)
                {
                    for (int c = 0; c < cls_map->nrCols(); ++c)
                    {
                        int u_cls = static_cast<int>(std::round(cls_map->data[r][c]));
                        if (u_cls == 1)
                        {
                            input.ADAPT_PROT->data[r][c] = std::max(input.ADAPT_PROT->data[r][c], 0.30f);
                            input.ADAPT_THRESH_J->data[r][c] = std::max(input.ADAPT_THRESH_J->data[r][c], 4.8f);
                        }
                        else if (u_cls == 2)
                        {
                            input.ADAPT_PROT->data[r][c] = std::max(input.ADAPT_PROT->data[r][c], 0.50f);
                            input.ADAPT_THRESH_J->data[r][c] = std::max(input.ADAPT_THRESH_J->data[r][c], 10.6f);
                        }
                        else if (u_cls == 3)
                        {
                            input.ADAPT_PROT->data[r][c] = std::max(input.ADAPT_PROT->data[r][c], 0.65f);
                            input.ADAPT_THRESH_J->data[r][c] = std::max(input.ADAPT_THRESH_J->data[r][c], 19.3f);
                        }
                        else if (u_cls >= 4)
                        {
                            input.ADAPT_PROT->data[r][c] = std::max(input.ADAPT_PROT->data[r][c], 0.80f);
                            input.ADAPT_THRESH_J->data[r][c] = std::max(input.ADAPT_THRESH_J->data[r][c], 32.1f);
                        }
                    }
                }
                delete cls_map;
            }
        }

        // 7. String roof covering / adaptation type rules (roof_cover, roof, covering, adaptation, measure, surface, type)
        struct HailCoverRule
        {
            std::vector<std::string> keywords;
            float protFactor;
            float threshJ;
            float defaultCH;
            std::string label;
        };

        const std::vector<HailCoverRule> cover_rules = {
            {{"hail_net", "hailnet", "netting", "mesh", "carport", "canopy_cover", "shelter"}, 0.85f, 35.0f, 0.0f, "hail_net / shelter"},
            {{"class4", "class_4", "class 4", "ul2218_4", "concrete", "heavy_metal"}, 0.80f, 32.1f, 0.0f, "UL2218 Class 4 / heavy roof"},
            {{"green_roof", "greenroof", "green", "gravel", "ballast"}, 0.70f, 25.0f, 0.0f, "green / ballasted roof"},
            {{"class3", "class_3", "class 3", "metal_roof", "metal", "slate"}, 0.65f, 19.3f, 0.0f, "UL2218 Class 3 / metal roof"},
            {{"class2", "class_2", "class 2", "shutter", "membrane", "roof_cover", "cover", "reinforced"}, 0.50f, 10.6f, 0.0f, "UL2218 Class 2 / protective cover"},
            {{"class1", "class_1", "class 1"}, 0.30f, 4.8f, 0.0f, "UL2218 Class 1"},
            {{"tree", "trees", "forest", "wood", "woodland", "canopy", "afforestation"}, 0.60f, 0.0f, 12.0f, "tree canopy"}
        };

        const std::vector<std::string> type_attr_names = {
            "roof_cover", "roof", "covering", "adaptation", "measure", "surface", "type"
        };

        for (const auto& rule : cover_rules)
        {
            ShapeFile * s_sub = new ShapeFile();
            s_sub->SetProjection(s->GetProjection());
            ShapeLayer * l_sub = new ShapeLayer();
            s_sub->AddLayer(l_sub);

            for (int i = 0; i < s->GetLayerCount(); ++i)
            {
                ShapeLayer * lay = s->GetLayer(i);
                for (const auto& t_attr : type_attr_names)
                {
                    int ati = lay->GetAttributeIndex(t_attr);
                    if (ati >= 0)
                    {
                        for (int j = 0; j < lay->GetFeatureCount(); ++j)
                        {
                            std::string val = lay->GetAttributeValue(ati, j);
                            std::transform(val.begin(), val.end(), val.begin(), [](unsigned char c) { return std::tolower(c); });
                            for (const auto& kw : rule.keywords)
                            {
                                if (val.find(kw) != std::string::npos)
                                {
                                    l_sub->AddFeature(lay->GetFeature(j)->Copy());
                                    break;
                                }
                            }
                        }
                    }
                }
            }

            if (l_sub->GetFeatureCount() > 0)
            {
                matched_any_specific_attribute = true;
                FF::coutI << "[FastHail] Burning " << l_sub->GetFeatureCount()
                          << " roof/surface adaptation features (" << rule.label
                          << " -> protection=" << rule.protFactor << ", threshold=" << rule.threshJ << " J)." << std::endl;
                Rasterize(input.ADAPT_PROT.get(), s_sub, "", true, rule.protFactor, false, false, false);
                if (rule.threshJ > 0.0f)
                {
                    Rasterize(input.ADAPT_THRESH_J.get(), s_sub, "", true, rule.threshJ, false, false, false);
                }
                if (rule.defaultCH > 0.0f && input.CH)
                {
                    Rasterize(input.CH.get(), s_sub, "", true, rule.defaultCH, false, false, false);
                }
            }

            delete s_sub;
        }

        // 8. If adaptation polygons were provided without specific attributes, apply a default 0.65 roof covering protection
        if (!matched_any_specific_attribute && s->GetShapeCount() > 0)
        {
            FF::coutI << "[FastHail] Applying default roof covering protection (0.65 reduction, UL 2218 Class 3 threshold) to "
                      << s->GetShapeCount() << " adaptation polygons." << std::endl;
            Rasterize(input.ADAPT_PROT.get(), s, "", true, 0.65f, false, false, false);
            Rasterize(input.ADAPT_THRESH_J.get(), s, "", true, 19.3f, false, false, false);
        }

        delete s;
    }

    if (parser.IsArgSet("barriers"))
    {
        std::string data_or_url = parser.GetValue("barriers", 0);
        ShapeFile * s = GetShapeFileFromFileURLorData(data_or_url);
        if (s != nullptr)
        {
            bool has_height = false;
            for (int l = 0; l < s->GetLayerCount(); ++l)
            {
                if (s->GetLayer(l)->GetAttributeIndex("height") >= 0)
                {
                    has_height = true;
                    break;
                }
            }

            if (has_height)
            {
                Rasterize(input.DEM.get(), s, "height", false, 0.0, false, false, true);
                if (input.BH) Rasterize(input.BH.get(), s, "height", false, 0.0, false, false, true);
            }
            else
            {
                Rasterize(input.DEM.get(), s, "", true, 3.0f, false, false, true);
                if (input.BH) Rasterize(input.BH.get(), s, "", true, 3.0f, false, false, true);
            }
            delete s;
        }
    }

    // -------------------------------------------------------------------------
    // 6. Extreme Hailstone Diameter (HAIL_SIZE) [cm]
    // -------------------------------------------------------------------------
    std::string hail_flag = parser.IsArgSet("hail") ? "hail" : (parser.IsArgSet("size") ? "size" : "");
    if (!hail_flag.empty())
    {
        std::string hailStr = parser.GetValue(hail_flag, 0);
        try
        {
            size_t idx = 0;
            double hailVal = std::stod(hailStr, &idx);
            if (idx == hailStr.length())
            {
                input.HAIL_SIZE = input.DEM->GetCopySP(static_cast<float>(std::max(0.0, hailVal)));
                FF::coutI << "[FastHail] Using specified hailstone diameter: " << hailVal << " cm" << std::endl;
            }
            else
            {
                throw std::invalid_argument("Not a scalar");
            }
        }
        catch (...)
        {
            std::shared_ptr<GeoMapf> raw_hail = LoadFFInputMap(hailStr);
            if (!raw_hail)
            {
                FF::coutE << "Error loading hail size raster: " << hailStr << std::endl;
                return -1;
            }
            input.HAIL_SIZE = std::shared_ptr<GeoMapf>(RasterWarpGetCopy(input.DEM.get(), raw_hail.get(), "bilinear"));
            FF::coutI << "[FastHail] Loaded and warped hail size raster from " << hailStr << std::endl;
        }
    }
    else
    {
        input.HAIL_SIZE = FetchERA5LGEVHailSize(
            input.DEM, input.return_period, input.use_direct_rp, input.ff_input_token, customurl);

        if (!input.HAIL_SIZE)
        {
            double placeholderD = FastHailModel::placeholderGEVHailDiameterCm(input.latitude, input.return_period);
            FF::coutI << "[FastHail] Using baseline placeholder GEV hail diameter for " << input.return_period
                      << "-year return period: " << placeholderD << " cm (can be overridden with -hail)" << std::endl;
            input.HAIL_SIZE = input.DEM->GetCopySP(static_cast<float>(placeholderD));
        }
    }

    LogDomainHailStats(input.HAIL_SIZE, input.return_period);

    // -------------------------------------------------------------------------
    // 7. Apply Climate Change Relative Change if indicated
    // -------------------------------------------------------------------------
    bool want_clim_size_out = parser.IsArgSet("climout") || parser.IsArgSet("relchangeout");
    bool want_clim_occ_out  = parser.IsArgSet("climoccout");

    if (has_clim_scenario || want_clim_size_out)
    {
        std::string scen = auto_climate_scenario.empty() ? "ssp245" : auto_climate_scenario;
        std::shared_ptr<GeoMapf> rel_size_map = FetchHailClimateRelChangeMap(
            input.DEM,
            FastHailModel::kHailClimateRelChangeSizeCog,
            scen,
            auto_climate_period,
            auto_climate_quantile,
            input.ff_input_token,
            customurl);

        if (rel_size_map)
        {
            input.CLIM_RELCHANGE_SIZE = rel_size_map;
            if (has_clim_scenario && input.HAIL_SIZE)
            {
                for (int r = 0; r < input.HAIL_SIZE->nrRows(); ++r)
                {
                    for (int c = 0; c < input.HAIL_SIZE->nrCols(); ++c)
                    {
                        if (!pcr::isMV(input.HAIL_SIZE->data[r][c]) && !pcr::isMV(rel_size_map->data[r][c]))
                        {
                            float rel = rel_size_map->data[r][c];
                            input.HAIL_SIZE->data[r][c] = std::max(0.0f, input.HAIL_SIZE->data[r][c] * (1.0f + rel));
                        }
                    }
                }
                FF::coutI << "[FastHail] Applied CMIP6 relative size change to GEV hail diameter:" << std::endl;
                LogDomainHailStats(input.HAIL_SIZE, input.return_period);
            }
        }
    }

    if (want_clim_occ_out || (has_clim_scenario && (parser.IsArgSet("aepout") || parser.IsArgSet("rateout"))))
    {
        std::string scen = auto_climate_scenario.empty() ? "ssp245" : auto_climate_scenario;
        input.CLIM_RELCHANGE_OCC = FetchHailClimateRelChangeMap(
            input.DEM,
            FastHailModel::kHailClimateRelChangeOccCog,
            scen,
            auto_climate_period,
            auto_climate_quantile,
            input.ff_input_token,
            customurl);
    }

    // Optional AEP & Mean Annual Event Rate outputs
    if (parser.IsArgSet("aepout"))
    {
        input.AEP = FetchHailOccurrenceProduct(
            input.DEM, FastHailModel::kHailAnnualExceedanceProbCog, input.threshold_cm, input.ff_input_token, customurl);
        if (input.AEP && has_clim_scenario && input.CLIM_RELCHANGE_OCC)
        {
            for (int r = 0; r < input.AEP->nrRows(); ++r)
            {
                for (int c = 0; c < input.AEP->nrCols(); ++c)
                {
                    if (!pcr::isMV(input.AEP->data[r][c]) && !pcr::isMV(input.CLIM_RELCHANGE_OCC->data[r][c]))
                    {
                        input.AEP->data[r][c] = std::clamp(input.AEP->data[r][c] * (1.0f + input.CLIM_RELCHANGE_OCC->data[r][c]), 0.0f, 1.0f);
                    }
                }
            }
        }
    }

    if (parser.IsArgSet("rateout"))
    {
        input.EVENT_RATE = FetchHailOccurrenceProduct(
            input.DEM, FastHailModel::kHailMeanAnnualEventRateCog, input.threshold_cm, input.ff_input_token, customurl);
        if (input.EVENT_RATE && has_clim_scenario && input.CLIM_RELCHANGE_OCC)
        {
            for (int r = 0; r < input.EVENT_RATE->nrRows(); ++r)
            {
                for (int c = 0; c < input.EVENT_RATE->nrCols(); ++c)
                {
                    if (!pcr::isMV(input.EVENT_RATE->data[r][c]) && !pcr::isMV(input.CLIM_RELCHANGE_OCC->data[r][c]))
                    {
                        input.EVENT_RATE->data[r][c] = std::max(0.0f, input.EVENT_RATE->data[r][c] * (1.0f + input.CLIM_RELCHANGE_OCC->data[r][c]));
                    }
                }
            }
        }
    }

    // -------------------------------------------------------------------------
    // 8. Co-occurring Storm Wind Speed (WIND) [m/s] (default 2-year RP)
    // -------------------------------------------------------------------------
    if (parser.IsArgSet("wind"))
    {
        std::string windStr = parser.GetValue("wind", 0);
        try
        {
            size_t idx = 0;
            double windVal = std::stod(windStr, &idx);
            if (idx == windStr.length())
            {
                input.wind_speed_v10 = std::max(0.0, windVal);
                input.WIND = input.DEM->GetCopySP(static_cast<float>(input.wind_speed_v10));
                FF::coutI << "[FastHail] Using specified storm wind speed v10: " << input.wind_speed_v10 << " m/s" << std::endl;
            }
            else
            {
                throw std::invalid_argument("Not a scalar");
            }
        }
        catch (...)
        {
            std::shared_ptr<GeoMapf> raw_wind = LoadFFInputMap(windStr);
            if (!raw_wind)
            {
                FF::coutE << "Error loading storm wind raster: " << windStr << std::endl;
                return -1;
            }
            input.WIND = std::shared_ptr<GeoMapf>(RasterWarpGetCopy(input.DEM.get(), raw_wind.get(), "bilinear"));
            FF::coutI << "[FastHail] Loaded and warped storm wind raster from " << windStr << std::endl;
        }
    }
    else
    {
        input.WIND = FetchERA5LStormWindSpeed(input.DEM, input.wind_return_period, input.ff_input_token, customurl);
        if (!input.WIND)
        {
            input.wind_speed_v10 = FastHailModel::placeholderStormWindSpeedMS(input.latitude, input.wind_return_period);
            FF::coutI << "[FastHail] Using climatological " << input.wind_return_period
                      << "-year storm wind speed v10: " << input.wind_speed_v10 << " m/s" << std::endl;
            input.WIND = input.DEM->GetCopySP(static_cast<float>(input.wind_speed_v10));
        }
    }

    return 0;
}

#endif // FHAINPUTPREPARE_H
