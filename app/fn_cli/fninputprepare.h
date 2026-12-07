//
// Created for FastNoise CLI
// Input data preparation (DEM, Building Heights, Vegetation/Canopy, OSM Roads, Transit, Commercial, Barriers)
//

#ifndef FNINPUTPREPARE_H
#define FNINPUTPREPARE_H

#include <chrono>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <memory>
#include <string>
#include <vector>
#include <thread>
#include <mutex>
#include <algorithm>
#include <sstream>
#include <cctype>

#include "../util/cl/clargparser.h"
#include "../common/defines.h"
#include "../common/fferror.h"
#include "map/map.h"
#include "../geospatial/map/algorithms.h"
#include "../algorithms/rasteralgorithms/rasterize.h"
#include "../geospatial/shape/shapefile.h"
#include "../web/gendownload.h"
#include "../io/ffio.h"
#include "../io/iogdalshape.h"
#include "ffinputprepare.h"

#include "fnmodelinput.h"
#include "../../util/textnumber.h"

inline int FNInputPrepare(ArgParser &parser, FNInputs &input)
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
    // 1. Acoustic Model & Simulation Parameters
    // -------------------------------------------------------------------------
    if (parser.IsArgSet("traffic"))
    {
        std::string trafficStr = parser.GetValue("traffic", 0);
        try
        {
            input.traffic_flow = std::stod(trafficStr);
        }
        catch (...)
        {
            input.ROADS = LoadFFInputMap(trafficStr);
        }
    }

    if (parser.IsArgSet("speed"))
    {
        input.traffic_speed = parser.GetValueD("speed", 0);
    }

    if (parser.IsArgSet("surface"))
    {
        input.road_surface = parser.GetValue("surface", 0);
        std::transform(input.road_surface.begin(), input.road_surface.end(), input.road_surface.begin(), ::tolower);
    }

    if (parser.IsArgSet("temp"))
    {
        input.temp_c = parser.GetValueD("temp", 0);
    }

    if (parser.IsArgSet("rh"))
    {
        input.rh_pct = parser.GetValueD("rh", 0);
    }

    if (parser.IsArgSet("wind_speed"))
    {
        input.wind_speed = parser.GetValueD("wind_speed", 0);
    }

    if (parser.IsArgSet("wind_dir"))
    {
        input.wind_dir = parser.GetValueD("wind_dir", 0);
    }

    if (parser.IsArgSet("receiver_height"))
    {
        input.receiver_height = parser.GetValueD("receiver_height", 0);
    }

    if (parser.IsArgSet("background"))
    {
        input.background_noise = parser.GetValueD("background", 0);
    }

    if (parser.IsArgSet("max_dist"))
    {
        input.max_distance = parser.GetValueD("max_dist", 0);
    }

    if (parser.IsArgSet("nokruispunt"))
    {
        input.kruispunt_detection = false;
    }

    if (parser.IsArgSet("heavy_pct"))
    {
        input.heavy_vehicle_pct = parser.GetValueD("heavy_pct", 0);
    }

    if (parser.IsArgSet("bounces"))
    {
        input.bounces = std::clamp(parser.GetValueI("bounces", 0), 1, 3);
    }

    // -------------------------------------------------------------------------
    // 2. Setup DEM via autohazard, autoscenario, autodem, d_dem, or dem file
    // -------------------------------------------------------------------------
    if (parser.IsArgSet("autohazard"))
    {
        int ah_count = parser.GetCount("autohazard");
        std::string resArg = (ah_count > 0) ? parser.GetValue("autohazard", ah_count - 1) : "high";
        if (resArg.empty()) resArg = "high";
        if (!parser.IsArgSet("dem") && !parser.IsArgSet("autodem"))
        {
            parser.Parse("-autodem", {
                parser.GetValue("autohazard", 0),
                parser.GetValue("autohazard", 1),
                parser.GetValue("autohazard", 2),
                parser.GetValue("autohazard", 3),
                resArg
            });
        }
        parser.Parse("-d_traffic", {});
        parser.Parse("-d_rail", {});
        parser.Parse("-d_airports", {});
        parser.Parse("-d_industry", {});
        parser.Parse("-d_lu", {});
        parser.Parse("-d_bh", {});
    }

    if (parser.IsArgSet("autoscenario"))
    {
        int as_count = parser.GetCount("autoscenario");
        std::string resArg = (as_count > 0) ? parser.GetValue("autoscenario", as_count - 1) : "high";
        if (resArg.empty()) resArg = "high";
        if (!parser.IsArgSet("dem") && !parser.IsArgSet("autodem"))
        {
            parser.Parse("-autodem", {
                parser.GetValue("autoscenario", 0),
                parser.GetValue("autoscenario", 1),
                parser.GetValue("autoscenario", 2),
                parser.GetValue("autoscenario", 3),
                resArg
            });
        }
        parser.Parse("-d_traffic", {});
        parser.Parse("-d_rail", {});
        parser.Parse("-d_airports", {});
        parser.Parse("-d_industry", {});
        parser.Parse("-d_lu", {});
        parser.Parse("-d_bh", {});
    }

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
            else { resolution = "2.5m"; resolution_size = 2.5f; }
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
            else { resolution = "2.5m"; resolution_size = 2.5f; }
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
            else { resolution = "2.5m"; resolution_size = 2.5f; }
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
            else { resolution = "2.5m"; resolution_size = 2.5f; }
        }
        else
        {
            resolution = resChoice;
            if (resolution.find("m") == std::string::npos && resolution.find("k") == std::string::npos)
            {
                resolution += "m";
            }
        }

        FF::coutI << "=================================================================" << std::endl;
        FF::coutI << "[FastNoise] DEM Resolution Selection:" << std::endl;
        FF::coutI << "            CLI Argument:           '" << resChoice << "'" << std::endl;
        FF::coutI << "            Domain Extent:          [" << auto_ulx << ", " << auto_uly << "] to [" << auto_brx << ", " << auto_bry << "]" << std::endl;
        FF::coutI << "            Domain Diagonal/Width:  " << kmeters_size << " km" << std::endl;
        FF::coutI << "            Resolved DEM Tile Res:  " << resolution << " (pixel size: " << resolution_size << " m)" << std::endl;
        FF::coutI << "            Source Dataset:         " << dem_source << std::endl;
        FF::coutI << "=================================================================" << std::endl;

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
        std::string dem_source = parser.GetValue("d_dem", 0);
        std::string resolution = parser.GetValue("d_dem", 1);
        double ulx = std::stod(parser.GetValue("d_dem", 2));
        double uly = std::stod(parser.GetValue("d_dem", 3));
        double brx = std::stod(parser.GetValue("d_dem", 4));
        double bry = std::stod(parser.GetValue("d_dem", 5));

        FF::coutI << "Downloading DEM (" << dem_source << ", resolution=" << resolution 
                  << ") for extent: [" << ulx << ", " << uly << "] to [" << brx << ", " << bry << "]..." << std::endl;

        std::shared_ptr<GeoMapf> demh = DownloadAndParseDEM(
            dem_source,
            resolution,
            ulx, uly, brx, bry,
            input.ff_input_token,
            customurl);

        if (!demh)
        {
            FF::coutE << "Error while downloading DEM raster: " << dem_source << " at resolution " << resolution << std::endl;
            return -1;
        }
        input.DEM = demh;
    }
    else if (parser.IsArgSet("dem"))
    {
        input.DEM = LoadFFInputMap(parser.GetValue("dem", 0));
        if (!input.DEM)
        {
            FF::coutE << "Error while reading DEM raster: " << parser.GetValue("dem", 0) << std::endl;
            return -1;
        }
    }
    else
    {
        FF::coutE << "No DEM provided. Use -dem, -d_dem or -autohazard." << std::endl;
        return -1;
    }

    if (input.DEM)
    {
        if (parser.IsArgSet("d_demfillnational"))
        {
            std::vector<int> countries = GetPossibleCountryIDS(input.DEM);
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

                std::vector<GeoMapf*> dem_national = GetAndWarpRTMap(input.DEM.get(), demtry.name, demtry.available_levels, input.ff_input_token, "bicubic", false, 1e-30, customurl, false);
                if (!dem_national.empty())
                {
                    if (dem_national[0] != nullptr)
                    {
                        BlendNationalDEMIntoGlobalDEM(input.DEM.get(), dem_national[0]);
                    }
                    Safe_Delete_MapVector(dem_national);
                }
            }
        }

        if (parser.IsArgSet("dfhydrocut"))
        {
            GeoMapf* res = DEMFilterHydroCut(input.DEM.get());
            input.DEM = std::shared_ptr<GeoMapf>(res);
        }

        if (parser.IsArgSet("fillgaps"))
        {
            int rad = parser.GetValueI("fillgaps", 0);
            MapDataFill(input.DEM.get(), std::max(input.DEM->nrRows(), input.DEM->nrCols()), rad, false);
        }
    }

    // -------------------------------------------------------------------------
    // 3. Building Height (BH) - Estimating building height applied on top of lidar
    // -------------------------------------------------------------------------
    if (parser.IsArgSet("bh"))
    {
        std::string bh_path = parser.GetValue("bh", 0);
        FF::coutI << "Loading Building Height raster from: " << bh_path << std::endl;
        input.BH = LoadFFInputMap(bh_path);
    }
    else if (parser.IsArgSet("d_bh") || parser.IsArgSet("autohazard") || parser.IsArgSet("autoscenario") || !input.BH)
    {
        FF::coutI << "Downloading vector building data and estimating building heights..." << std::endl;
        ShapeFile* data_build = DownloadAndParseGlobalPMTiles(
            input.DEM.get(),
            "https://pmtiles.fastflood.workers.dev/goog_msft_osm.pmtiles/{z}/{x}/{y}.mvt",
            {15},
            input.ff_input_token, 1.0, 1.0);

        std::vector<GeoMapf*> bands_nbh = GetAndWarpRTMap(input.DEM.get(), "lu_bh", {10, 9}, input.ff_input_token, "bicubic", false, 1e-30, customurl, false);

        auto bh_map = input.DEM->GetCopySP(0.0f);
        if (data_build)
        {
            Rasterize(bh_map.get(), data_build, "", true, 1.0f, false, false, false);
            delete data_build;
        }

        float defaultBldgHeight = 6.0f; // 2 stories default
        for (int r = 0; r < bh_map->nrRows(); ++r)
        {
            for (int c = 0; c < bh_map->nrCols(); ++c)
            {
                if (bh_map->data[r][c] > 0.5f)
                {
                    float h = defaultBldgHeight;
                    if (!bands_nbh.empty() && bands_nbh[0] && !pcr::isMV(bands_nbh[0]->data[r][c]))
                    {
                        h = std::clamp(bands_nbh[0]->data[r][c], 3.0f, 60.0f);
                    }
                    bh_map->data[r][c] = h;
                }
                else
                {
                    bh_map->data[r][c] = 0.0f;
                }
            }
        }

        Safe_Delete_MapVector(bands_nbh);
        input.BH = bh_map;
    }

    if (!input.BH)
    {
        input.BH = input.DEM->GetCopySP0();
    }

    // -------------------------------------------------------------------------
    // 4. Canopy Height (CH) & Land Use (LU)
    // -------------------------------------------------------------------------
    if (parser.IsArgSet("ch"))
    {
        input.CH = LoadFFInputMap(parser.GetValue("ch", 0));
    }

    if (parser.IsArgSet("lu"))
    {
        input.LU = LoadFFInputMap(parser.GetValue("lu", 0));
    }

    if (parser.IsArgSet("d_lu") || parser.IsArgSet("autohazard") || (!input.CH && !input.LU))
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
                    else
                    {
                        float chVal = input.CH->data[r][c];
                        if (chVal < 0.0f)
                        {
                            input.CH->data[r][c] = 0.0f;
                            continue;
                        }

                        // Differentiate grass/crops from trees (same as fastheat)
                        if (lu_raw && !pcr::isMV(lu_raw->data[r][c]))
                        {
                            int luClass = static_cast<int>(lu_raw->data[r][c]);
                            if (luClass == 30 || luClass == 40 || luClass == 90)
                            {
                                if (chVal < 3.0f) input.CH->data[r][c] = 0.0f;
                            }
                            else if (luClass == 80 || luClass == 60)
                            {
                                if (chVal < 2.0f) input.CH->data[r][c] = 0.0f;
                            }
                        }
                        else
                        {
                            if (chVal < 1.5f) input.CH->data[r][c] = 0.0f;
                        }
                    }
                }
            }
        }
    }

    if (!input.CH)
    {
        input.CH = input.DEM->GetCopySP0();
    }

    if (!input.GROUND_ABS && input.DEM)
    {
        FF::coutI << "Deriving acoustic ground absorption (0.0 to 1.0) from land use and canopy height..." << std::endl;
        auto ga_map = input.DEM->GetCopySP0();
        GeoMapf* lu_raw = input.LU ? input.LU.get() : nullptr;
        GeoMapf* ch_raw = input.CH ? input.CH.get() : nullptr;

        for (int r = 0; r < ga_map->nrRows(); ++r)
        {
            for (int c = 0; c < ga_map->nrCols(); ++c)
            {
                if (pcr::isMV(input.DEM->data[r][c]))
                {
                    pcr::setMV(ga_map->data[r][c]);
                    continue;
                }

                float chVal = (ch_raw && !pcr::isMV(ch_raw->data[r][c])) ? ch_raw->data[r][c] : 0.0f;
                // Soft forest floor / porous humus beneath tree canopy (CH > 2.0m) -> G = 1.0
                if (chVal > 2.0f)
                {
                    ga_map->data[r][c] = 1.0f;
                    continue;
                }

                if (lu_raw && !pcr::isMV(lu_raw->data[r][c]))
                {
                    int lu = static_cast<int>(lu_raw->data[r][c]);
                    if (lu == 10 || lu == 95) // Tree cover / mangroves
                        ga_map->data[r][c] = 1.0f;
                    else if (lu == 20 || lu == 30 || lu == 40 || lu == 90) // Shrubland, grassland, cropland, wetland
                        ga_map->data[r][c] = 1.0f; // Soft porous ground per ISO 9613-2 / RMG 2012
                    else if (lu == 50) // Built-up / urban paved
                        ga_map->data[r][c] = 0.0f; // Hard acoustically reflective ground
                    else if (lu == 80 || lu == 70) // Water, ice
                        ga_map->data[r][c] = 0.0f;
                    else
                        ga_map->data[r][c] = 0.5f; // Mixed / garden / unpaved
                }
                else
                {
                    ga_map->data[r][c] = 0.5f;
                }
            }
        }
        input.GROUND_ABS = ga_map;
    }

    // -------------------------------------------------------------------------
    // 5. Noise Sources (OSM Roads, Transit, Commercial, Industry, Airports)
    // -------------------------------------------------------------------------
    if (parser.IsArgSet("sources"))
    {
        std::string src_path = parser.GetValue("sources", 0);
        FF::coutI << "Loading noise sources from vector file: " << src_path << std::endl;
        ShapeFile* sf = LoadVector(src_path);
        if (sf && sf->GetLayerCount() > 0)
        {
            input.ROADS = input.DEM->GetCopySP0();
            Rasterize(input.ROADS.get(), sf, "", true, 1.0f, false, true, false);
            if (parser.IsArgSet("streetout") && !input.fn_ret_STREETS)
            {
                input.fn_ret_STREETS = std::shared_ptr<ShapeFile>(sf->GetCopy());
            }
            delete sf;
        }
    }

    if (parser.IsArgSet("airports"))
    {
        std::string air_path = parser.GetValue("airports", 0);
        FF::coutI << "Loading airport noise sources from: " << air_path << std::endl;
        if (air_path.ends_with(".tif") || air_path.ends_with(".tiff"))
        {
            input.AIRPORTS = LoadFFInputMap(air_path);
        }
        else
        {
            ShapeFile* sf = LoadVector(air_path);
            if (sf && sf->GetLayerCount() > 0)
            {
                input.AIRPORTS = input.DEM->GetCopySP0();
                Rasterize(input.AIRPORTS.get(), sf, "", true, 95.0f, false, true, false);
                delete sf;
            }
        }
    }

    if (parser.IsArgSet("industry"))
    {
        std::string ind_path = parser.GetValue("industry", 0);
        FF::coutI << "Loading industrial noise sources from: " << ind_path << std::endl;
        if (ind_path.ends_with(".tif") || ind_path.ends_with(".tiff"))
        {
            input.INDUSTRY = LoadFFInputMap(ind_path);
        }
        else
        {
            ShapeFile* sf = LoadVector(ind_path);
            if (sf && sf->GetLayerCount() > 0)
            {
                input.INDUSTRY = input.DEM->GetCopySP0();
                Rasterize(input.INDUSTRY.get(), sf, "", true, 2.0f, false, false, false);
                delete sf;
            }
        }
    }

    if (parser.IsArgSet("rail"))
    {
        std::string rail_path = parser.GetValue("rail", 0);
        FF::coutI << "Loading railway noise sources from: " << rail_path << std::endl;
        if (rail_path.ends_with(".tif") || rail_path.ends_with(".tiff"))
        {
            input.TRANSIT = LoadFFInputMap(rail_path);
        }
        else
        {
            ShapeFile* sf = LoadVector(rail_path);
            if (sf && sf->GetLayerCount() > 0)
            {
                input.TRANSIT = input.DEM->GetCopySP0();
                Rasterize(input.TRANSIT.get(), sf, "", true, 1.0f, false, true, false);
                delete sf;
            }
        }
    }

    if (parser.IsArgSet("d_traffic") || parser.IsArgSet("d_rail") || parser.IsArgSet("d_airports") || parser.IsArgSet("d_industry") || parser.IsArgSet("autohazard") || parser.IsArgSet("autoscenario") || parser.IsArgSet("streetout") || (!input.ROADS && !input.TRANSIT))
    {
        FF::coutI << "Downloading OpenStreetMap infrastructure (roads, transit, airports, industry, commercial)..." << std::endl;
        ShapeFile* data_globalosm = DownloadAndParseGlobalPMTiles(
            input.DEM.get(),
            "https://pmtiles.fastflood.workers.dev/osm_20240318.pmtiles/{z}/{x}/{y}.mvt",
            {15},
            input.ff_input_token, 1.0, 1.0);

        if (data_globalosm)
        {
            std::string avail_layers = "";
            for (int i = 0; i < data_globalosm->GetLayerCount(); ++i)
            {
                if (i > 0) avail_layers += ", ";
                avail_layers += data_globalosm->GetLayer(i)->GetName();
            }
            FF::coutI << "[FastNoise] Downloaded OSM layers: [" << avail_layers << "]" << std::endl;

            // 1. Roads layer
            ShapeFile* roads_layer = GetVectorLayerByName(data_globalosm, "roads");
            if (!roads_layer)
            {
                roads_layer = GetVectorLayerByName(data_globalosm, "transportation");
            }
            if (!roads_layer)
            {
                for (int i = 0; i < data_globalosm->GetLayerCount(); ++i)
                {
                    std::string ln = data_globalosm->GetLayer(i)->GetName();
                    std::string ln_lower = ln;
                    std::transform(ln_lower.begin(), ln_lower.end(), ln_lower.begin(), ::tolower);
                    if (ln_lower == "roads" || ln_lower == "transportation" || ln_lower.find("road") != std::string::npos || ln_lower.find("street") != std::string::npos)
                    {
                        roads_layer = new ShapeFile();
                        roads_layer->AddLayer(data_globalosm->GetLayer(i)->Copy());
                        roads_layer->SetProjection(data_globalosm->GetProjection());
                        break;
                    }
                }
            }

            // 2. Transit / Railway layer
            ShapeFile* transit_layer = GetVectorLayerByName(data_globalosm, "transit");
            if (!transit_layer) transit_layer = GetVectorLayerByName(data_globalosm, "railway");
            if (!transit_layer) transit_layer = GetVectorLayerByName(data_globalosm, "railways");
            if (!transit_layer) transit_layer = GetVectorLayerByName(data_globalosm, "rail");
            if (!transit_layer)
            {
                for (int i = 0; i < data_globalosm->GetLayerCount(); ++i)
                {
                    std::string ln = data_globalosm->GetLayer(i)->GetName();
                    std::string ln_lower = ln;
                    std::transform(ln_lower.begin(), ln_lower.end(), ln_lower.begin(), ::tolower);
                    if (ln_lower == "transit" || ln_lower == "rail" || ln_lower == "railway" || ln_lower == "railways")
                    {
                        transit_layer = new ShapeFile();
                        transit_layer->AddLayer(data_globalosm->GetLayer(i)->Copy());
                        transit_layer->SetProjection(data_globalosm->GetProjection());
                        break;
                    }
                }
            }

            if (!roads_layer && transit_layer)
            {
                roads_layer = transit_layer;
                transit_layer = nullptr;
            }

            if (roads_layer && roads_layer->GetLayerCount() > 0)
            {
                ShapeLayer* rl = roads_layer->GetLayer(0);
                int initial_road_features = rl->GetFeatureCount();
                FF::coutI << "Classifying and rasterizing OSM road network (" << initial_road_features << " road segments)..." << std::endl;

                // Log available attributes in the road layer
                std::string attr_list_str = "";
                for (int a = 0; a < rl->GetNumberOfAttributes(); ++a)
                {
                    if (a > 0) attr_list_str += ", ";
                    attr_list_str += rl->GetAttributeList(a)->m_Name;
                }
                FF::coutI << "[FastNoise] OSM Road attributes: [" << attr_list_str << "]" << std::endl;

                auto roads_map = input.DEM->GetCopySP0();
                auto speed_map = input.DEM->GetCopySP0();

                // Add classified attributes to rl for -streetout GPKG export if not already present
                if (rl->GetAttributeIndex("road_type") < 0) rl->AddAttribute("road_type", ATTRIBUTE_TYPE_STRING);
                if (rl->GetAttributeIndex("speed") < 0) rl->AddAttribute("speed", ATTRIBUTE_TYPE_FLOAT64);
                if (rl->GetAttributeIndex("volume") < 0) rl->AddAttribute("volume", ATTRIBUTE_TYPE_FLOAT64);
                if (rl->GetAttributeIndex("separated") < 0) rl->AddAttribute("separated", ATTRIBUTE_TYPE_INT32);

                int motorway_count = 0;
                int trunk_count = 0;
                int primary_count = 0;
                int secondary_count = 0;
                int tertiary_count = 0;
                int residential_count = 0;
                int path_count = 0;
                int rail_count = 0;
                int other_count = 0;

                // Shapefile for accumulating rail / transit features
                ShapeFile* rail_sf = new ShapeFile();
                ShapeLayer* rail_l = new ShapeLayer();
                rail_l->SetName("rail_emission");
                rail_sf->AddLayer(rail_l);
                rail_sf->SetProjection(roads_layer->GetProjection());
                rail_l->AddAttribute("burn_val", ATTRIBUTE_TYPE_FLOAT64);

                // Helper to extract attribute value matching candidates (case-insensitive and stripping 'pmap:' prefix)
                auto get_attr_value = [](ShapeLayer* lyr, int fi, const std::vector<std::string>& candidates) -> std::string {
                    if (!lyr || fi < 0) return "";
                    for (const auto& cand : candidates) {
                        std::string cand_lower = cand;
                        std::transform(cand_lower.begin(), cand_lower.end(), cand_lower.begin(), ::tolower);
                        std::string cand_stripped = cand_lower;
                        if (cand_stripped.starts_with("pmap:")) cand_stripped = cand_stripped.substr(5);

                        for (int a = 0; a < lyr->GetNumberOfAttributes(); ++a) {
                            std::string aname = lyr->GetAttributeList(a)->m_Name;
                            std::string a_lower = aname;
                            std::transform(a_lower.begin(), a_lower.end(), a_lower.begin(), ::tolower);
                            std::string a_stripped = a_lower;
                            if (a_stripped.starts_with("pmap:")) a_stripped = a_stripped.substr(5);

                            if (a_lower == cand_lower || a_stripped == cand_stripped || a_stripped == cand_lower || a_lower == cand_stripped) {
                                std::string val = lyr->GetAttributeValue(a, fi);
                                if (!val.empty() && val != "NULL" && val != "null") {
                                    return val;
                                }
                            }
                        }
                    }
                    return "";
                };

                auto is_motorway_ref = [](const std::string& r) -> bool {
                    if (r.empty()) return false;
                    std::stringstream ss(r);
                    std::string tok;
                    while (std::getline(ss, tok, ';')) {
                        size_t f = tok.find_first_not_of(" \t");
                        if (f == std::string::npos) continue;
                        tok = tok.substr(f);
                        size_t l = tok.find_last_not_of(" \t");
                        tok = tok.substr(0, l + 1);
                        std::string tok_l = tok;
                        std::transform(tok_l.begin(), tok_l.end(), tok_l.begin(), ::tolower);
                        std::string clean = "";
                        for (char c : tok_l) {
                            if (c != ' ' && c != '-' && c != '.') clean += c;
                        }
                        if (clean.size() >= 2 && clean[0] == 'a' && std::isdigit(clean[1])) return true;
                        if (clean.size() >= 2 && clean[0] == 'e' && std::isdigit(clean[1])) return true;
                        if (clean.size() >= 2 && clean[0] == 'm' && std::isdigit(clean[1])) return true;
                        if (clean.size() >= 2 && clean[0] == 'i' && std::isdigit(clean[1])) return true;
                    }
                    return false;
                };

                auto is_trunk_ref = [](const std::string& r) -> bool {
                    if (r.empty()) return false;
                    std::stringstream ss(r);
                    std::string tok;
                    while (std::getline(ss, tok, ';')) {
                        size_t f = tok.find_first_not_of(" \t");
                        if (f == std::string::npos) continue;
                        tok = tok.substr(f);
                        size_t l = tok.find_last_not_of(" \t");
                        tok = tok.substr(0, l + 1);
                        std::string tok_l = tok;
                        std::transform(tok_l.begin(), tok_l.end(), tok_l.begin(), ::tolower);
                        std::string clean = "";
                        for (char c : tok_l) {
                            if (c != ' ' && c != '-' && c != '.') clean += c;
                        }
                        if (clean.size() >= 2 && clean[0] == 'n' && std::isdigit(clean[1])) return true;
                        if (clean.size() >= 2 && clean[0] == 'b' && std::isdigit(clean[1])) return true;
                    }
                    return false;
                };

                auto is_motorway_name = [](const std::string& n) -> bool {
                    if (n.empty()) return false;
                    return (n.find("autosnelweg") != std::string::npos ||
                            n.find("snelweg") != std::string::npos ||
                            n.find("rijksweg a") != std::string::npos ||
                            n.find("motorway") != std::string::npos ||
                            n.find("freeway") != std::string::npos ||
                            n.find("autobahn") != std::string::npos ||
                            n.find("autoroute") != std::string::npos ||
                            n.find("autostrada") != std::string::npos ||
                            n.find("autovía") != std::string::npos ||
                            n.find("autovia") != std::string::npos);
                };

                auto is_trunk_name = [](const std::string& n) -> bool {
                    if (n.empty()) return false;
                    return (n.find("autoweg") != std::string::npos ||
                            n.find("provinciale weg") != std::string::npos ||
                            n.find("expressway") != std::string::npos ||
                            n.find("voie express") != std::string::npos ||
                            n.find("schnellstrasse") != std::string::npos);
                };

                std::map<std::pair<int, int>, ShapeFile*> grouped_roads;

                for (int fi = 0; fi < initial_road_features; ++fi)
                {
                    std::string detail_val = get_attr_value(rl, fi, {"pmap:kind_detail", "kind_detail", "pmap:subclass", "subclass", "detail", "fclass", "highway", "subtype"});
                    std::string kind_val = get_attr_value(rl, fi, {"pmap:kind", "kind", "pmap:class", "class", "road_type", "type", "category"});
                    std::string minz_val = get_attr_value(rl, fi, {"pmap:min_zoom", "min_zoom", "minzoom"});
                    std::string ref_val = get_attr_value(rl, fi, {"pmap:ref", "ref", "reference", "road_ref", "route"});
                    std::string name_val = get_attr_value(rl, fi, {"pmap:name", "name", "street_name", "road_name"});
                    std::string one_val = get_attr_value(rl, fi, {"pmap:oneway", "oneway", "one_way", "is_oneway", "pmap:one_way"});
                    std::string spd_val = get_attr_value(rl, fi, {"pmap:maxspeed", "maxspeed", "speed_limit", "speed", "pmap:speed"});
                    std::string exp_val = get_attr_value(rl, fi, {"pmap:expressway", "expressway", "express_way"});
                    std::string ramp_val = get_attr_value(rl, fi, {"pmap:ramp", "ramp", "link"});
                    std::string rail_val = get_attr_value(rl, fi, {"pmap:railway", "railway", "rail"});

                    std::string detail = detail_val; std::transform(detail.begin(), detail.end(), detail.begin(), ::tolower);
                    std::string kind = kind_val; std::transform(kind.begin(), kind.end(), kind.begin(), ::tolower);
                    std::string ref = ref_val; std::transform(ref.begin(), ref.end(), ref.begin(), ::tolower);
                    std::string name = name_val; std::transform(name.begin(), name.end(), name.begin(), ::tolower);
                    std::string one = one_val; std::transform(one.begin(), one.end(), one.begin(), ::tolower);
                    std::string exp = exp_val; std::transform(exp.begin(), exp.end(), exp.begin(), ::tolower);
                    std::string ramp = ramp_val; std::transform(ramp.begin(), ramp.end(), ramp.begin(), ::tolower);

                    int min_zoom = 99;
                    if (!minz_val.empty()) {
                        TryParseNumber(minz_val, min_zoom);
                    }

                    bool is_separated = (one == "1" || one == "yes" || one == "true" || one == "-1");

                    double explicit_speed = -1.0;
                    if (!spd_val.empty())
                    {
                        std::string s_clean = "";
                        for (char ch : spd_val) {
                            if ((ch >= '0' && ch <= '9') || ch == '.') s_clean += ch;
                            else if (!s_clean.empty()) break;
                        }
                        double s = 0.0;
                        if (TryParseNumber(s_clean, s) && s > 0.0 && s <= 200.0) {
                            explicit_speed = s;
                        }
                    }

                    bool is_link = (detail.find("link") != std::string::npos || ramp == "1" || ramp == "yes" || ramp == "true");

                    bool is_rail = (kind == "railway" || kind == "transit" ||
                                    detail == "rail" || detail == "light_rail" || detail == "subway" || detail == "tram" ||
                                    detail == "monorail" || detail == "narrow_gauge" || detail == "funicular" || !rail_val.empty());

                    bool is_pedestrian_path = false;
                    if (!is_rail)
                    {
                        if (kind == "path" ||
                            detail == "cycleway" || detail == "footway" || detail == "path" || detail == "pedestrian" ||
                            detail == "steps" || detail == "bridleway" || detail == "corridor" || detail == "sidewalk")
                        {
                            is_pedestrian_path = true;
                        }
                    }

                    bool is_motorway = false;
                    if (!is_rail && !is_pedestrian_path)
                    {
                        if (detail.find("motorway") != std::string::npos ||
                            (kind == "highway" && min_zoom <= 6) ||
                            is_motorway_ref(ref) || is_motorway_name(name) ||
                            explicit_speed >= 100.0)
                        {
                            is_motorway = true;
                        }
                    }

                    bool is_trunk = false;
                    if (!is_rail && !is_pedestrian_path && !is_motorway)
                    {
                        if (detail.find("trunk") != std::string::npos ||
                            exp == "1" || exp == "yes" || exp == "true" ||
                            is_trunk_ref(ref) || is_trunk_name(name) ||
                            (kind == "major_road" && min_zoom <= 7) ||
                            explicit_speed >= 90.0)
                        {
                            is_trunk = true;
                        }
                    }

                    std::string road_type_str = "unclassified";
                    float volume = 1500.0f;
                    float speed = 50.0f;

                    if (is_rail)
                    {
                        road_type_str = !detail.empty() ? detail : (!kind.empty() ? kind : "railway");
                        speed = (detail == "tram") ? 40.0f : ((detail == "subway") ? 70.0f : ((min_zoom <= 4 || detail.find("highspeed") != std::string::npos) ? 140.0f : 100.0f));
                        volume = 100.0f;
                        is_separated = true;
                        rail_count++;

                        float burn_val = (detail == "tram") ? 0.5f : ((detail.find("highspeed") != std::string::npos || min_zoom <= 4) ? 2.0f : 1.0f);
                        int rfi = rail_l->AddFeature(rl->GetFeature(fi)->Copy());
                        rail_l->SetFeatureAttribute(rfi, "burn_val", static_cast<double>(burn_val));

                        // Road vehicle noise volume = 0 for rail tracks
                        volume = 0.0f;
                    }
                    else if (is_pedestrian_path)
                    {
                        road_type_str = !detail.empty() ? detail : "path";
                        volume = 0.0f;
                        speed = 0.0f;
                        is_separated = false;
                        path_count++;
                    }
                    else if (is_motorway)
                    {
                        is_separated = true; // Motorway is divided dual carriageway
                        road_type_str = is_link ? "motorway_link" : "motorway";
                        volume = is_link ? 15000.0f : 40000.0f;
                        speed = is_link ? 70.0f : 100.0f;
                        motorway_count++;
                    }
                    else if (is_trunk)
                    {
                        road_type_str = is_link ? "trunk_link" : "trunk";
                        if (is_link) {
                            volume = 10000.0f;
                            speed = 70.0f;
                        } else if (is_separated) {
                            volume = 22000.0f;
                            speed = 100.0f;
                        } else {
                            volume = 18000.0f;
                            speed = 80.0f;
                        }
                        trunk_count++;
                    }
                    else if (detail.find("primary") != std::string::npos || (kind == "major_road" && min_zoom <= 8))
                    {
                        road_type_str = is_link ? "primary_link" : "primary";
                        volume = is_link ? 8000.0f : (is_separated ? 15000.0f : 14000.0f);
                        speed = is_link ? 60.0f : (is_separated ? 90.0f : 80.0f);
                        primary_count++;
                    }
                    else if (detail.find("secondary") != std::string::npos || (kind == "medium_road" && min_zoom <= 9))
                    {
                        road_type_str = is_link ? "secondary_link" : "secondary";
                        volume = is_link ? 4000.0f : 7000.0f;
                        speed = is_link ? 50.0f : (is_separated ? 70.0f : 60.0f);
                        secondary_count++;
                    }
                    else if (detail.find("tertiary") != std::string::npos || (kind == "medium_road" && min_zoom <= 11))
                    {
                        road_type_str = is_link ? "tertiary_link" : "tertiary";
                        volume = is_link ? 2000.0f : 3500.0f;
                        speed = is_link ? 40.0f : 50.0f;
                        tertiary_count++;
                    }
                    else if (detail.find("living_street") != std::string::npos)
                    {
                        road_type_str = "living_street";
                        volume = 300.0f;
                        speed = 15.0f;
                        other_count++;
                    }
                    else if (detail.find("service") != std::string::npos || (kind == "minor_road" && min_zoom >= 14))
                    {
                        road_type_str = "service";
                        volume = 150.0f;
                        speed = 20.0f;
                        other_count++;
                    }
                    else if (detail.find("track") != std::string::npos)
                    {
                        road_type_str = "track";
                        volume = 100.0f;
                        speed = 20.0f;
                        other_count++;
                    }
                    else if (detail.find("residential") != std::string::npos || kind == "minor_road")
                    {
                        road_type_str = "residential";
                        volume = 1000.0f;
                        speed = 30.0f;
                        residential_count++;
                    }
                    else if (detail == "minor" || detail.find("unclassified") != std::string::npos)
                    {
                        road_type_str = "unclassified";
                        volume = 1200.0f;
                        speed = 50.0f;
                        other_count++;
                    }
                    else
                    {
                        if (explicit_speed >= 80.0)
                        {
                            road_type_str = "primary";
                            volume = 12000.0f;
                            speed = static_cast<float>(explicit_speed);
                            primary_count++;
                        }
                        else if (explicit_speed >= 60.0)
                        {
                            road_type_str = "secondary";
                            volume = 7000.0f;
                            speed = static_cast<float>(explicit_speed);
                            secondary_count++;
                        }
                        else
                        {
                            road_type_str = !detail.empty() ? detail : (!kind.empty() ? kind : "unclassified");
                            volume = 1500.0f;
                            speed = 50.0f;
                            other_count++;
                        }
                    }

                    if (explicit_speed > 0.0 && !is_pedestrian_path && !is_rail)
                    {
                        speed = static_cast<float>(explicit_speed);
                    }

                    // Save detected attributes to layer feature
                    rl->SetFeatureAttribute(fi, "road_type", road_type_str);
                    rl->SetFeatureAttribute(fi, "speed", static_cast<double>(speed));
                    rl->SetFeatureAttribute(fi, "volume", static_cast<double>(volume));
                    rl->SetFeatureAttribute(fi, "separated", static_cast<int64_t>(is_separated ? 1 : 0));

                    // Only rasterize vehicular roads with noise emissions
                    if (volume > 0.0f)
                    {
                        std::pair<int, int> key = {static_cast<int>(volume), static_cast<int>(speed)};
                        ShapeFile*& group_sf = grouped_roads[key];
                        if (!group_sf)
                        {
                            group_sf = new ShapeFile();
                            ShapeLayer* gl = new ShapeLayer();
                            gl->SetName("grp_" + std::to_string(key.first) + "_" + std::to_string(key.second));
                            group_sf->AddLayer(gl);
                            group_sf->SetProjection(roads_layer->GetProjection());
                        }
                        group_sf->GetLayer(0)->AddFeature(rl->GetFeature(fi)->Copy());
                    }
                }

                // 2b. Merge Transit / Railway infrastructure into roads_layer and rail_sf
                if (transit_layer && transit_layer->GetLayerCount() > 0)
                {
                    ShapeLayer* tl = transit_layer->GetLayer(0);
                    int transitCount = tl->GetFeatureCount();
                    FF::coutI << "[FastNoise] Classifying and merging OSM transit & railway infrastructure (" << transitCount << " features)..." << std::endl;

                    // Ensure all attributes present in tl exist in rl
                    for (int a = 0; a < tl->GetNumberOfAttributes(); ++a)
                    {
                        std::string aname = tl->GetAttributeList(a)->m_Name;
                        if (rl->GetAttributeIndex(aname) < 0)
                        {
                            rl->AddAttribute(aname, tl->GetAttributeType(a));
                        }
                    }

                    for (int ti = 0; ti < transitCount; ++ti)
                    {
                        std::string detail_val = get_attr_value(tl, ti, {"pmap:kind_detail", "kind_detail", "pmap:subclass", "subclass", "detail", "fclass", "railway", "subtype"});
                        std::string kind_val = get_attr_value(tl, ti, {"pmap:kind", "kind", "pmap:class", "class", "type"});
                        std::string minz_val = get_attr_value(tl, ti, {"pmap:min_zoom", "min_zoom", "minzoom"});
                        std::string spd_val = get_attr_value(tl, ti, {"pmap:maxspeed", "maxspeed", "speed_limit", "speed"});

                        std::string detail = detail_val; std::transform(detail.begin(), detail.end(), detail.begin(), ::tolower);
                        std::string kind = kind_val; std::transform(kind.begin(), kind.end(), kind.begin(), ::tolower);

                        int min_zoom = 99;
                        if (!minz_val.empty()) {
                            TryParseNumber(minz_val, min_zoom);
                        }

                        double explicit_speed = -1.0;
                        if (!spd_val.empty())
                        {
                            std::string s_clean = "";
                            for (char ch : spd_val) {
                                if ((ch >= '0' && ch <= '9') || ch == '.') s_clean += ch;
                                else if (!s_clean.empty()) break;
                            }
                            double s = 0.0;
                            if (TryParseNumber(s_clean, s) && s > 0.0 && s <= 350.0) explicit_speed = s;
                        }

                        std::string road_type_str = "railway";
                        float speed = 100.0f;
                        float volume = 100.0f;
                        float burn_val = 1.0f;

                        if (detail == "tram")
                        {
                            road_type_str = "tram";
                            speed = 40.0f;
                            volume = 200.0f;
                            burn_val = 0.5f;
                        }
                        else if (detail == "subway")
                        {
                            road_type_str = "subway";
                            speed = 70.0f;
                            volume = 300.0f;
                            burn_val = 1.0f;
                        }
                        else if (detail == "light_rail")
                        {
                            road_type_str = "light_rail";
                            speed = 60.0f;
                            volume = 200.0f;
                            burn_val = 0.8f;
                        }
                        else if (detail.find("highspeed") != std::string::npos || min_zoom <= 4)
                        {
                            road_type_str = "railway_highspeed";
                            speed = 140.0f;
                            volume = 120.0f;
                            burn_val = 2.0f;
                        }
                        else
                        {
                            road_type_str = !detail.empty() ? detail : (!kind.empty() ? kind : "railway");
                            speed = 100.0f;
                            volume = 100.0f;
                            burn_val = 1.0f;
                        }

                        if (explicit_speed > 0.0)
                        {
                            speed = static_cast<float>(explicit_speed);
                        }

                        // Add feature to rl for GPKG export
                        Feature* f_copy = tl->GetFeature(ti)->Copy();
                        int new_fi = rl->AddFeature(f_copy);

                        // Copy original attributes from tl to rl
                        for (int a = 0; a < tl->GetNumberOfAttributes(); ++a)
                        {
                            std::string aname = tl->GetAttributeList(a)->m_Name;
                            rl->SetFeatureAttribute(new_fi, aname, tl->GetAttributeValue(a, ti));
                        }

                        // Set classified attributes
                        rl->SetFeatureAttribute(new_fi, "road_type", road_type_str);
                        rl->SetFeatureAttribute(new_fi, "speed", static_cast<double>(speed));
                        rl->SetFeatureAttribute(new_fi, "volume", static_cast<double>(volume));
                        rl->SetFeatureAttribute(new_fi, "separated", static_cast<int64_t>(1));

                        // Add to acoustic rail emission
                        int rfi = rail_l->AddFeature(tl->GetFeature(ti)->Copy());
                        rail_l->SetFeatureAttribute(rfi, "burn_val", static_cast<double>(burn_val));
                        rail_count++;
                    }

                    delete transit_layer;
                    transit_layer = nullptr;
                }

                // Rasterize accumulated rail infrastructure into input.TRANSIT
                if (rail_l->GetFeatureCount() > 0)
                {
                    FF::coutI << "[FastNoise] Rasterizing OSM transit & rail infrastructure (" << rail_l->GetFeatureCount() << " track segments)..." << std::endl;
                    if (!input.TRANSIT) input.TRANSIT = input.DEM->GetCopySP0();
                    Rasterize(input.TRANSIT.get(), rail_sf, "burn_val", false, 1.0f, false, true, false);
                }
                delete rail_sf;

                int nrRows = roads_map->nrRows();
                int nrCols = roads_map->nrCols();

                // Rasterize each traffic class in ascending order of volume/speed so higher-priority roads overwrite
                for (auto& [key, group_sf] : grouped_roads)
                {
                    float volVal = static_cast<float>(key.first);
                    float spdVal = static_cast<float>(key.second);

                    auto temp_roads = input.DEM->GetCopySP0();
                    auto temp_speed = input.DEM->GetCopySP0();

                    Rasterize(temp_roads.get(), group_sf, "", true, volVal, false, true, false);
                    Rasterize(temp_speed.get(), group_sf, "", true, spdVal, false, true, false);

                    for (int r = 0; r < nrRows; ++r)
                    {
                        for (int c = 0; c < nrCols; ++c)
                        {
                            if (!pcr::isMV(temp_roads->data[r][c]) && temp_roads->data[r][c] > 0.0f)
                            {
                                if (pcr::isMV(roads_map->data[r][c]) || roads_map->data[r][c] <= 0.0f)
                                {
                                    roads_map->data[r][c] = temp_roads->data[r][c];
                                    speed_map->data[r][c] = temp_speed->data[r][c];
                                }
                                else
                                {
                                    roads_map->data[r][c] = std::max(roads_map->data[r][c], temp_roads->data[r][c]);
                                    speed_map->data[r][c] = std::max(speed_map->data[r][c], temp_speed->data[r][c]);
                                }
                            }
                        }
                    }

                    delete group_sf;
                }
                grouped_roads.clear();

                input.ROADS = roads_map;
                input.ROAD_SPEED = speed_map;
                input.fn_ret_STREETS = std::shared_ptr<ShapeFile>(roads_layer);

                FF::coutI << "[FastNoise] Road & Transit classification breakdown (" << rl->GetFeatureCount() << " total):" << std::endl;
                FF::coutI << "            - Motorway segments:  " << motorway_count << std::endl;
                FF::coutI << "            - Trunk segments:     " << trunk_count << std::endl;
                FF::coutI << "            - Primary segments:   " << primary_count << std::endl;
                FF::coutI << "            - Secondary segments: " << secondary_count << std::endl;
                FF::coutI << "            - Tertiary segments:  " << tertiary_count << std::endl;
                FF::coutI << "            - Residential:        " << residential_count << std::endl;
                FF::coutI << "            - Transit / Rail:     " << rail_count << std::endl;
                FF::coutI << "            - Paths (non-noise):  " << path_count << std::endl;
                FF::coutI << "            - Service / Other:    " << other_count << std::endl;
            }

            // 3. Airports / Aeroways layer
            ShapeFile* aeroway_layer = nullptr;
            for (int i = 0; i < data_globalosm->GetLayerCount(); ++i)
            {
                std::string lname = data_globalosm->GetLayer(i)->GetName();
                std::string lname_lower = lname;
                std::transform(lname_lower.begin(), lname_lower.end(), lname_lower.begin(), ::tolower);
                if (lname_lower.find("aero") != std::string::npos ||
                    lname_lower.find("air") != std::string::npos ||
                    lname_lower.find("runway") != std::string::npos)
                {
                    aeroway_layer = new ShapeFile();
                    aeroway_layer->AddLayer(data_globalosm->GetLayer(i)->Copy());
                    aeroway_layer->SetProjection(data_globalosm->GetProjection());
                    break;
                }
            }

            if (aeroway_layer && aeroway_layer->GetLayerCount() > 0 && aeroway_layer->GetLayer(0)->GetFeatureCount() > 0)
            {
                FF::coutI << "Rasterizing OSM aeroways & airport infrastructure (" << aeroway_layer->GetLayer(0)->GetFeatureCount() << " features)..." << std::endl;
                auto air_map = input.DEM->GetCopySP0();
                ShapeLayer* al = aeroway_layer->GetLayer(0);
                int aero_idx = al->GetAttributeIndex("aeroway");
                if (aero_idx < 0) aero_idx = al->GetAttributeIndex("class");
                if (aero_idx < 0) aero_idx = al->GetAttributeIndex("type");

                if (aero_idx >= 0)
                {
                    for (int fi = 0; fi < al->GetFeatureCount(); ++fi)
                    {
                        std::string val = al->GetAttributeValue(aero_idx, fi);
                        std::transform(val.begin(), val.end(), val.begin(), ::tolower);
                        float burnVal = 70.0f;
                        if (val.find("runway") != std::string::npos) burnVal = 95.0f;
                        else if (val.find("taxi") != std::string::npos) burnVal = 80.0f;
                        else if (val.find("heli") != std::string::npos) burnVal = 85.0f;
                        else if (val.find("apron") != std::string::npos) burnVal = 75.0f;

                        ShapeFile* single_sf = new ShapeFile();
                        ShapeLayer* single_l = new ShapeLayer();
                        single_l->SetName("aero_single");
                        single_l->AddFeature(al->GetFeature(fi)->Copy());
                        single_sf->AddLayer(single_l);
                        single_sf->SetProjection(aeroway_layer->GetProjection());
                        Rasterize(air_map.get(), single_sf, "", true, burnVal, false, true, false);
                        delete single_sf;
                    }
                }
                else
                {
                    Rasterize(air_map.get(), aeroway_layer, "", true, 80.0f, false, true, false);
                }
                input.AIRPORTS = air_map;
                delete aeroway_layer;
            }

            // 4. Landuse layer (Commercial, Industrial/Ports, Aerodromes)
            ShapeFile* landuse_layer = GetVectorLayerByName(data_globalosm, "landuse");
            if (landuse_layer && landuse_layer->GetLayerCount() > 0)
            {
                FF::coutI << "Processing OSM landuse activities (industrial, commercial, aerodromes)..." << std::endl;
                ShapeLayer* l = landuse_layer->GetLayer(0);
                int class_idx = l->GetAttributeIndex("class");
                if (class_idx < 0) class_idx = l->GetAttributeIndex("type");
                if (class_idx < 0) class_idx = l->GetAttributeIndex("landuse");

                if (class_idx >= 0)
                {
                    ShapeFile* filtered_comm = new ShapeFile();
                    ShapeLayer* comm_l = new ShapeLayer();
                    comm_l->SetName("commercial");
                    filtered_comm->AddLayer(comm_l);
                    filtered_comm->SetProjection(landuse_layer->GetProjection());

                    ShapeFile* filtered_ind = new ShapeFile();
                    ShapeLayer* ind_l = new ShapeLayer();
                    ind_l->SetName("industry");
                    filtered_ind->AddLayer(ind_l);
                    filtered_ind->SetProjection(landuse_layer->GetProjection());

                    ShapeFile* filtered_air = new ShapeFile();
                    ShapeLayer* air_l = new ShapeLayer();
                    air_l->SetName("aerodrome");
                    filtered_air->AddLayer(air_l);
                    filtered_air->SetProjection(landuse_layer->GetProjection());

                    for (int i = 0; i < l->GetFeatureCount(); ++i)
                    {
                        std::string val = l->GetAttributeValue(class_idx, i);
                        std::transform(val.begin(), val.end(), val.begin(), ::tolower);
                        if (val.find("commercial") != std::string::npos ||
                            val.find("retail") != std::string::npos)
                        {
                            comm_l->AddFeature(l->GetFeature(i)->Copy());
                        }
                        else if (val.find("industrial") != std::string::npos ||
                                 val.find("port") != std::string::npos ||
                                 val.find("harbour") != std::string::npos ||
                                 val.find("dock") != std::string::npos ||
                                 val.find("quarry") != std::string::npos ||
                                 val.find("depot") != std::string::npos)
                        {
                            ind_l->AddFeature(l->GetFeature(i)->Copy());
                        }
                        else if (val.find("aerodrome") != std::string::npos ||
                                 val.find("airport") != std::string::npos ||
                                 val.find("airfield") != std::string::npos)
                        {
                            air_l->AddFeature(l->GetFeature(i)->Copy());
                        }
                    }

                    if (comm_l->GetFeatureCount() > 0)
                    {
                        if (!input.COMMERCIAL) input.COMMERCIAL = input.DEM->GetCopySP0();
                        Rasterize(input.COMMERCIAL.get(), filtered_comm, "", true, 1.0f, false, false, false);
                    }

                    if (ind_l->GetFeatureCount() > 0)
                    {
                        if (!input.INDUSTRY) input.INDUSTRY = input.DEM->GetCopySP0();
                        Rasterize(input.INDUSTRY.get(), filtered_ind, "", true, 2.0f, false, false, false);
                    }

                    if (air_l->GetFeatureCount() > 0)
                    {
                        if (!input.AIRPORTS) input.AIRPORTS = input.DEM->GetCopySP0();
                        Rasterize(input.AIRPORTS.get(), filtered_air, "", true, 70.0f, false, false, false);
                    }

                    delete filtered_comm;
                    delete filtered_ind;
                    delete filtered_air;
                }
                delete landuse_layer;
            }

            // 5. Barrier / Screen layer if present in OSM
            for (int i = 0; i < data_globalosm->GetLayerCount(); ++i)
            {
                std::string lname = data_globalosm->GetLayer(i)->GetName();
                std::string lname_lower = lname;
                std::transform(lname_lower.begin(), lname_lower.end(), lname_lower.begin(), ::tolower);
                if (lname_lower.find("barrier") != std::string::npos || lname_lower.find("wall") != std::string::npos)
                {
                    ShapeFile* bar_l = new ShapeFile();
                    bar_l->AddLayer(data_globalosm->GetLayer(i)->Copy());
                    bar_l->SetProjection(data_globalosm->GetProjection());
                    if (!input.BARRIERS) input.BARRIERS = input.DEM->GetCopySP0();
                    Rasterize(input.BARRIERS.get(), bar_l, "", true, 3.0f, false, true, false);
                    delete bar_l;
                    break;
                }
            }

            delete data_globalosm;
        }
    }

    if (!input.ROADS)
    {
        input.ROADS = input.DEM->GetCopySP0();
    }
    if (!input.TRANSIT)
    {
        input.TRANSIT = input.DEM->GetCopySP0();
    }
    if (!input.COMMERCIAL)
    {
        input.COMMERCIAL = input.DEM->GetCopySP0();
    }
    if (!input.INDUSTRY)
    {
        input.INDUSTRY = input.DEM->GetCopySP0();
    }
    if (!input.AIRPORTS)
    {
        input.AIRPORTS = input.DEM->GetCopySP0();
    }

    // -------------------------------------------------------------------------
    // 6. Acoustic Barriers / Screens
    // -------------------------------------------------------------------------
    if (parser.IsArgSet("barriers"))
    {
        std::string bar_path = parser.GetValue("barriers", 0);
        FF::coutI << "Loading acoustic barriers from: " << bar_path << std::endl;
        try
        {
            FF::coutI << ReadFileToString(bar_path) << std::endl;
        }
        catch (...)
        {
            FF::coutI << "could not open file " << std::endl;
        }

        ShapeFile* sf = GetShapeFileFromFileURLorData(bar_path);
        if (sf && sf->GetLayerCount() > 0)
        {
            FF::coutI << "Barriers input with " << sf->GetShapeCount() << " shapes." << std::endl;
            if (sf->GetShapeCount() == 0)
            {
                FF::coutE << "No features found in GeoJSON file for barriers, perhaps invalid formatting (continuing simulation)" << std::endl;
            }
            if (!input.BARRIERS) input.BARRIERS = input.DEM->GetCopySP0();

            bool has_height = false;
            for (int l = 0; l < sf->GetLayerCount(); ++l) {
                if (sf->GetLayer(l)->GetAttributeIndex("height") >= 0) {
                    has_height = true;
                    break;
                }
            }

            if (has_height) {
                Rasterize(input.BARRIERS.get(), sf, "height", false, 0.0f, false, true, false);
            } else {
                Rasterize(input.BARRIERS.get(), sf, "", true, 3.0f, false, true, false);
            }
            delete sf;
        }
        else if (sf)
        {
            delete sf;
        }
    }

    if (!input.BARRIERS)
    {
        input.BARRIERS = input.DEM->GetCopySP0();
    }

    // -------------------------------------------------------------------------
    // 7. Ground Acoustic Absorption (GROUND_ABS)
    // -------------------------------------------------------------------------
    if (parser.IsArgSet("ground_abs"))
    {
        std::string gStr = parser.GetValue("ground_abs", 0);
        try
        {
            double gVal = std::stod(gStr);
            input.GROUND_ABS = input.DEM->GetCopySP(static_cast<float>(std::clamp(gVal, 0.0, 1.0)));
        }
        catch (...)
        {
            input.GROUND_ABS = LoadFFInputMap(gStr);
        }
    }
    else if (input.LU)
    {
        // Derive acoustic ground factor B from Land Use:
        // 0.0 = acoustically hard (water: 80, built-up: 50, bare: 60)
        // 1.0 = acoustically soft (vegetation: 10, 20, 30, 40, 90)
        auto g_map = input.DEM->GetCopySP(0.5f);
        for (int r = 0; r < input.LU->nrRows(); ++r)
        {
            for (int c = 0; c < input.LU->nrCols(); ++c)
            {
                if (!pcr::isMV(input.LU->data[r][c]))
                {
                    int lu = static_cast<int>(input.LU->data[r][c]);
                    if (lu == 50 || lu == 80 || lu == 60) g_map->data[r][c] = 0.0f; // hard
                    else g_map->data[r][c] = 1.0f; // soft
                }
            }
        }
        input.GROUND_ABS = g_map;
    }
    else
    {
        input.GROUND_ABS = input.DEM->GetCopySP(0.5f);
    }

    // -------------------------------------------------------------------------
    // 8. Adaptations Support (-adaptations <geojson/shapefile/url>)
    // Supports canopy height (ch, canopyheight, vegetation, ch_add), building height (bh, bh_add),
    // elevation (elev, elev_add), barriers (barriers, height), noise sources (sources, noise, sound_level, db, emission, traffic),
    // and acoustic ground absorption (ground_abs)
    // -------------------------------------------------------------------------
    if (parser.IsArgSet("adaptations"))
    {
        std::string data_or_url = parser.GetValue("adaptations", 0);
        FF::coutI << "Adaptation input: " << std::endl;
        try
        {
            FF::coutI << ReadFileToString(data_or_url) << std::endl;
        }
        catch (...)
        {
            FF::coutI << "could not open file " << std::endl;
        }

        ShapeFile* s = GetShapeFileFromFileURLorData(data_or_url);
        if (s == nullptr)
        {
            return -1;
        }
        FF::coutI << "Adaptation input with " << s->GetShapeCount() << " shapes." << std::endl;

        if (s->GetShapeCount() == 0)
        {
            FF::coutE << "No features found in GeoJSON file for adaptation, perhaps invalid formatting (continuing simulation)" << std::endl;
        }

        // 1. Elevation modifications (elev, elevation, elev_add, elevation_add)
        if (input.DEM)
        {
            auto items_elev = GetValidFeaturesWithAttribute(s, "elev");
            if (items_elev->GetFeatureCount() == 0) items_elev = GetValidFeaturesWithAttribute(s, "elevation");
            if (items_elev->GetFeatureCount() > 0)
            {
                FF::coutI << "[FastNoise] Applying " << items_elev->GetFeatureCount() << " elevation adaptation features." << std::endl;
                std::string att = items_elev->GetLayer(0)->GetAttributeIndex("elev") >= 0 ? "elev" : "elevation";
                Rasterize(input.DEM.get(), items_elev.get(), att, false, 0.0f, false, false, false);
            }

            auto items_elev_add = GetValidFeaturesWithAttribute(s, "elev_add", true);
            if (items_elev_add->GetFeatureCount() == 0) items_elev_add = GetValidFeaturesWithAttribute(s, "elevation_add", true);
            if (items_elev_add->GetFeatureCount() > 0)
            {
                FF::coutI << "[FastNoise] Applying " << items_elev_add->GetFeatureCount() << " additive elevation adaptation features." << std::endl;
                std::string att = items_elev_add->GetLayer(0)->GetAttributeIndex("elev_add") >= 0 ? "elev_add" : "elevation_add";
                Rasterize(input.DEM.get(), items_elev_add.get(), att, false, 0.0f, false, false, true);
            }
        }

        // 2. Building height modifications (bh, buildingheight, bh_add, buildingheight_add)
        if (input.BH)
        {
            auto items_bh = GetValidFeaturesWithAttribute(s, "bh");
            if (items_bh->GetFeatureCount() == 0) items_bh = GetValidFeaturesWithAttribute(s, "buildingheight");
            if (items_bh->GetFeatureCount() > 0)
            {
                FF::coutI << "[FastNoise] Applying " << items_bh->GetFeatureCount() << " building height adaptation features." << std::endl;
                std::string att = items_bh->GetLayer(0)->GetAttributeIndex("bh") >= 0 ? "bh" : "buildingheight";
                Rasterize(input.BH.get(), items_bh.get(), att, false, 0.0f, false, false, false);
            }

            auto items_bh_add = GetValidFeaturesWithAttribute(s, "bh_add", true);
            if (items_bh_add->GetFeatureCount() == 0) items_bh_add = GetValidFeaturesWithAttribute(s, "buildingheight_add", true);
            if (items_bh_add->GetFeatureCount() > 0)
            {
                FF::coutI << "[FastNoise] Applying " << items_bh_add->GetFeatureCount() << " additive building height adaptation features." << std::endl;
                std::string att = items_bh_add->GetLayer(0)->GetAttributeIndex("bh_add") >= 0 ? "bh_add" : "buildingheight_add";
                Rasterize(input.BH.get(), items_bh_add.get(), att, false, 0.0f, false, false, true);
            }
        }

        // 3. Canopy / Vegetation height modifications (ch, canopyheight, vegetation, ch_add, canopyheight_add)
        if (input.CH)
        {
            auto items_ch = GetValidFeaturesWithAttribute(s, "ch");
            if (items_ch->GetFeatureCount() == 0) items_ch = GetValidFeaturesWithAttribute(s, "canopyheight");
            if (items_ch->GetFeatureCount() == 0) items_ch = GetValidFeaturesWithAttribute(s, "vegetation");
            if (items_ch->GetFeatureCount() > 0)
            {
                FF::coutI << "[FastNoise] Applying " << items_ch->GetFeatureCount() << " vegetation canopy height adaptation features." << std::endl;
                std::string att = items_ch->GetLayer(0)->GetAttributeIndex("ch") >= 0 ? "ch" :
                                 (items_ch->GetLayer(0)->GetAttributeIndex("canopyheight") >= 0 ? "canopyheight" : "vegetation");
                Rasterize(input.CH.get(), items_ch.get(), att, false, 0.0f, false, false, false);
                if (input.GROUND_ABS)
                {
                    Rasterize(input.GROUND_ABS.get(), items_ch.get(), "", true, 1.0f, false, false, false);
                }
            }

            auto items_ch_add = GetValidFeaturesWithAttribute(s, "ch_add", true);
            if (items_ch_add->GetFeatureCount() == 0) items_ch_add = GetValidFeaturesWithAttribute(s, "canopyheight_add", true);
            if (items_ch_add->GetFeatureCount() == 0) items_ch_add = GetValidFeaturesWithAttribute(s, "vegetation_add", true);
            if (items_ch_add->GetFeatureCount() > 0)
            {
                FF::coutI << "[FastNoise] Applying " << items_ch_add->GetFeatureCount() << " additive vegetation canopy height features." << std::endl;
                std::string att = items_ch_add->GetLayer(0)->GetAttributeIndex("ch_add") >= 0 ? "ch_add" :
                                 (items_ch_add->GetLayer(0)->GetAttributeIndex("canopyheight_add") >= 0 ? "canopyheight_add" : "vegetation_add");
                Rasterize(input.CH.get(), items_ch_add.get(), att, false, 0.0f, false, false, true);
                if (input.GROUND_ABS)
                {
                    Rasterize(input.GROUND_ABS.get(), items_ch_add.get(), "", true, 1.0f, false, false, false);
                }
            }
        }

        // 4. Acoustic Barriers / Screens inside adaptations (barriers, barrier_height, height)
        auto items_bar = GetValidFeaturesWithAttribute(s, "barriers");
        if (items_bar->GetFeatureCount() == 0) items_bar = GetValidFeaturesWithAttribute(s, "barrier_height");
        if (items_bar->GetFeatureCount() == 0) items_bar = GetValidFeaturesWithAttribute(s, "height");
        if (items_bar->GetFeatureCount() > 0)
        {
            FF::coutI << "[FastNoise] Applying " << items_bar->GetFeatureCount() << " barrier features from adaptations." << std::endl;
            if (!input.BARRIERS) input.BARRIERS = input.DEM->GetCopySP0();
            std::string att = items_bar->GetLayer(0)->GetAttributeIndex("barriers") >= 0 ? "barriers" :
                             (items_bar->GetLayer(0)->GetAttributeIndex("barrier_height") >= 0 ? "barrier_height" : "height");
            Rasterize(input.BARRIERS.get(), items_bar.get(), att, false, 0.0f, false, true, false);
        }

        // 5. Noise Sources (sources, noise, sound_level, db, emission, traffic)
        auto items_src = GetValidFeaturesWithAttribute(s, "sources");
        if (items_src->GetFeatureCount() == 0) items_src = GetValidFeaturesWithAttribute(s, "noise");
        if (items_src->GetFeatureCount() == 0) items_src = GetValidFeaturesWithAttribute(s, "sound_level");
        if (items_src->GetFeatureCount() == 0) items_src = GetValidFeaturesWithAttribute(s, "db");
        if (items_src->GetFeatureCount() == 0) items_src = GetValidFeaturesWithAttribute(s, "emission");
        if (items_src->GetFeatureCount() == 0) items_src = GetValidFeaturesWithAttribute(s, "traffic");
        if (items_src->GetFeatureCount() > 0)
        {
            FF::coutI << "[FastNoise] Applying " << items_src->GetFeatureCount() << " noise source adaptation features." << std::endl;
            if (!input.ROADS) input.ROADS = input.DEM->GetCopySP0();
            std::string att = "";
            for (const char* a : {"sources", "noise", "sound_level", "db", "emission", "traffic"})
            {
                if (items_src->GetLayer(0)->GetAttributeIndex(a) >= 0)
                {
                    att = a;
                    break;
                }
            }
            if (!att.empty())
            {
                Rasterize(input.ROADS.get(), items_src.get(), att, false, 0.0f, false, true, false);
            }
        }

        // 6. Ground acoustic absorption (ground_abs)
        auto items_ga = GetValidFeaturesWithAttribute(s, "ground_abs");
        if (items_ga->GetFeatureCount() > 0 && input.GROUND_ABS)
        {
            FF::coutI << "[FastNoise] Applying " << items_ga->GetFeatureCount() << " ground absorption adaptation features." << std::endl;
            Rasterize(input.GROUND_ABS.get(), items_ga.get(), "ground_abs", false, 0.0f, false, false, false);
        }

        delete s;
    }

    return 0;
}

#endif // FNINPUTPREPARE_H
