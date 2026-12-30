#ifndef FWINPUTPREPARE_H
#define FWINPUTPREPARE_H

#include "fwmodelinput.h"
#include "../../model/fastmodeldata/fastmodelforecast.h"
#include "../model/fastmodeldata/modeldatafetcher.h"
#include "../algorithms/rasteralgorithms/rasterize.h"
#include "../geospatial/shape/shapefile.h"
#include "ffinputprepare.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <future>
#include <vector>
#include <string>
#include <iostream>
#include <memory>
#include <iomanip>
#include "../common/globalffdataconstants.h"
#include "../climodelinputs.h"
#include "../web/cogtif/cogtif.h"
#include "../geospatial/map/algorithms.h"
#include "spline.h"
#include "../../model/fastmodeldata/fastmodelwind.h"
#include "../../model/fastwind/fastwind.h"
#include "../../util/textnumber.h"



int FWInputPrepare(ArgParser &parser, FWInputs &input)
{
    std::string customurl = "";
    if(parser.IsArgSet("customurl"))
    {
        customurl = parser.GetValue("customurl",0);
    }
    input.customurl = customurl;

    if(parser.IsArgSet("autohazard"))
    {
        // -autohazard <ulx> <uly> <brx> <bry> <processes> <return_period> <resolution>
        if(!parser.IsArgSet("dem") && !parser.IsArgSet("autodem")) {
            parser.Parse("-autodem", {
                parser.GetValue("autohazard", 0),
                parser.GetValue("autohazard", 1),
                parser.GetValue("autohazard", 2),
                parser.GetValue("autohazard", 3),
                parser.GetValue("autohazard", 6)
            });
        }

        try
        {
            input.return_period = std::stod(parser.GetValue("autohazard", 5));
        }
        catch (...)
        {
            input.return_period = 50.0;
        }

        std::string proc = parser.GetValue("autohazard", 4);
        if (ParseWindClimateOptionString(proc, input.auto_climate_scenario, input.auto_climate_period, input.auto_climate_quantile))
        {
            input.has_clim_scenario = true;
        }

        parser.Parse("-d_lu", {});
        parser.Parse("-d_bh", {});
    }

    if(parser.IsArgSet("autoscenario"))
    {
        if(!parser.IsArgSet("dem") && !parser.IsArgSet("autodem")) {
            parser.Parse("-autodem", {
                parser.GetValue("autoscenario", 0),
                parser.GetValue("autoscenario", 1),
                parser.GetValue("autoscenario", 2),
                parser.GetValue("autoscenario", 3),
                parser.GetValue("autoscenario", 5)
            });
        }

        try
        {
            input.return_period = std::stod(parser.GetValue("autoscenario", 4));
        }
        catch (...)
        {
            input.return_period = 50.0;
        }

        if (parser.IsArgSet("angle")) {
            std::string ang_str = parser.GetValue("angle", 0);
            if (IsMaxAngleString(ang_str)) {
                input.angle_is_max = true;
                input.angle = 0.0;
            } else {
                input.angle_is_max = false;
                try {
                    input.angle = std::stod(ang_str);
                } catch (...) {
                    input.angle = 0.0;
                }
            }
        } else {
            std::string ang_str = parser.GetValue("autoscenario", 6);
            if (IsMaxAngleString(ang_str)) {
                input.angle_is_max = true;
                input.angle = 0.0;
            } else {
                input.angle_is_max = false;
                try {
                    input.angle = std::stod(ang_str);
                } catch (...) {
                    input.angle = 0.0;
                }
            }
        }

        std::string scen_arg = parser.GetValue("autoscenario", 5);
        if (ParseWindClimateOptionString(scen_arg, input.auto_climate_scenario, input.auto_climate_period, input.auto_climate_quantile))
        {
            input.has_clim_scenario = true;
        }

        parser.Parse("-d_lu", {});
        parser.Parse("-d_bh", {});
    }

    if (parser.IsArgSet("angle"))
    {
        std::string ang_str = parser.GetValue("angle", 0);
        if (IsMaxAngleString(ang_str)) {
            input.angle_is_max = true;
            input.angle = 0.0;
        } else {
            try {
                input.angle = std::stod(ang_str);
            } catch (...) {
                input.angle = 0.0;
            }
        }
    }

    if (parser.IsArgSet("climate"))
    {
        std::string clim_arg = parser.GetValue("climate", 0);
        if (ParseWindClimateOptionString(clim_arg, input.auto_climate_scenario, input.auto_climate_period, input.auto_climate_quantile))
        {
            input.has_clim_scenario = true;
        }
    }


    std::shared_ptr<GeoMapf> DEM;

    if(parser.IsArgSet("autodem"))
    {
        double auto_ulx = parser.GetValueD("autodem",0);
        double auto_uly = parser.GetValueD("autodem",1);
        double auto_brx = parser.GetValueD("autodem",2);
        double auto_bry = parser.GetValueD("autodem",3);

        std::string resolution  = "2.5m";
        float resolution_size = 2.5;
        std::string dem_source = "cop30";
        double kmeters_size;
        {
            float kmeters_size = 100;
            try
            {
                kmeters_size = std::sqrt(GetDomainSizeKMetersSquare(auto_ulx, auto_uly, auto_brx, auto_bry));

            }catch(...)
            {
                kmeters_size = 100;
            }

            FF::coutI << "kmeters_size " << kmeters_size <<std::endl;
            if(parser.GetValue("autodem",4) == "veryhigh")
            {
                if(kmeters_size > 128.0 * 4.0)
                {
                    resolution = "300m";
                    resolution_size = 300;
                }else if(kmeters_size > 64.0 * 4.0)
                {
                    resolution = "150m";
                    resolution_size = 150;
                }else if(kmeters_size > 32.0 * 4.0)
                {
                    resolution = "80m";
                    resolution_size = 80;
                } else if(kmeters_size > 16.0 * 4.0)
                {
                    resolution = "40m";
                    resolution_size = 40;
                }else if(kmeters_size > 8.0 * 4.0)
                {
                    resolution = "20m";
                    resolution_size = 20;
                }else if(kmeters_size > 4.0 * 4.0)
                {
                    resolution = "10m";
                    resolution_size = 10;
                }else if(kmeters_size > 2.0 * 4.0)
                {
                    resolution = "5m";
                    resolution_size = 5;
                }
            }else if(parser.GetValue("autodem",4) == "high")
            {
                if(kmeters_size > 128.0 * 1.5)
                {
                    resolution = "300m";
                    resolution_size = 300;
                }else if(kmeters_size > 64.0 * 1.5)
                {
                    resolution = "150m";
                    resolution_size = 150;
                }else if(kmeters_size > 32.0 * 1.5)
                {
                    resolution = "80m";
                    resolution_size = 80;
                } else if(kmeters_size > 16.0 * 1.5)
                {
                    resolution = "40m";
                    resolution_size = 40;
                }else if(kmeters_size > 8.0 * 1.5)
                {
                    resolution = "20m";
                    resolution_size = 20;
                }else if(kmeters_size > 4.0 * 1.5)
                {
                    resolution = "10m";
                    resolution_size = 10;
                }else if(kmeters_size > 2.0 * 1.5)
                {
                    resolution = "5m";
                    resolution_size = 5;
                }
            }else if(parser.GetValue("autodem",4) == "medium")
            {
                if(kmeters_size > 128.0 * 0.6)
                {
                    resolution = "300m";
                    resolution_size = 300;
                }else if(kmeters_size > 64.0 * 0.6)
                {
                    resolution = "150m";
                    resolution_size = 150;
                }else if(kmeters_size > 32.0 * 0.6)
                {
                    resolution = "80m";
                    resolution_size = 80;
                } else if(kmeters_size > 16.0 * 0.6)
                {
                    resolution = "40m";
                    resolution_size = 40;
                }else if(kmeters_size > 8.0 * 0.6)
                {
                    resolution = "20m";
                    resolution_size = 20;
                }else if(kmeters_size > 4.0 * 0.6)
                {
                    resolution = "10m";
                    resolution_size = 10;
                }else if(kmeters_size > 2.0 * 0.6)
                {
                    resolution = "5m";
                    resolution_size = 5;
                }
            }else if(parser.GetValue("autodem",4) == "low")
            {
                if(kmeters_size > 128.0 * 0.3)
                {
                    resolution = "300m";
                    resolution_size = 300;
                }else if(kmeters_size > 64.0 * 0.3)
                {
                    resolution = "150m";
                    resolution_size = 150;
                }else if(kmeters_size > 32.0 * 0.3)
                {
                    resolution = "80m";
                    resolution_size = 80;
                } else if(kmeters_size > 16.0 * 0.3)
                {
                    resolution = "40m";
                    resolution_size = 40;
                }else if(kmeters_size > 8.0 * 0.3)
                {
                    resolution = "20m";
                    resolution_size = 20;
                }else if(kmeters_size > 4.0 * 0.3)
                {
                    resolution = "10m";
                    resolution_size = 10;
                }else if(kmeters_size > 2.0 * 0.3)
                {
                    resolution = "5m";
                    resolution_size = 5;
                }
            }else
            {
                resolution = parser.GetValue("autodem",4);
            }

            if(!(resolution == "20m" || resolution == "40m"))
            {
                dem_source = "cop30";
            }
        }

        if(!parser.IsArgSet("dem"))
        {
            parser.Parse("-d_dem",{dem_source,resolution,parser.GetValue("autodem",0),parser.GetValue("autodem",1),parser.GetValue("autodem",2),parser.GetValue("autodem",3)});
        }
        if(resolution_size < 35.0)
        {
            parser.Parse("-d_demfillnational",{});
        }

        parser.Parse("-fillgaps",{"200"});
        parser.Parse("-dfhydrocut",{});
    }


    if(parser.IsArgSet("d_dem"))
    {
        std::shared_ptr<GeoMapf> demh = DownloadAndParseDEM(parser.GetValue("d_dem",0),parser.GetValue("d_dem",1),
                            std::stod(parser.GetValue("d_dem",2)),
                            std::stod(parser.GetValue("d_dem",3)),
                            std::stod(parser.GetValue("d_dem",4)),
                            std::stod(parser.GetValue("d_dem",5)),input.ff_input_token, customurl);

        if(demh == nullptr) {
            FF::coutE << "Error while downloading dem raster: " <<parser.GetValue("d_dem",0) <<  std::endl;

            return -1;
        }
        DEM = demh;
    } else if (parser.IsArgSet("dem")) {
        DEM = LoadFFInputMap(parser.GetValue("dem",0));
        if(!DEM) {
             FF::coutE << "Error while reading dem raster: " + parser.GetValue("dem",0) << std::endl;
            return -1;
        }
    } else if (!parser.IsArgSet("autodem")) {
        FF::coutE << "No DEM provided. Use -dem, -d_dem or -autohazard." << std::endl;
        return -1;
    }

    if(DEM) {
        if(parser.IsArgSet("d_demfillnational"))
        {
            std::vector<int> countries = GetPossibleCountryIDS(DEM);
            for(int i = 0; i < countries.size(); i ++)
            {
                NDEM demtry;
                bool found =false;
                for(int j = 0; j < g_dem_list.size(); j++)
                {
                    if(countries[i] == g_dem_list[j].country_id)
                    {
                        found = true;
                        demtry = g_dem_list[j];
                        break;
                    }
                }
                if(!found) { continue; }

                std::vector<GeoMapf *> dem_national = GetAndWarpRTMap(DEM.get(),demtry.name,demtry.available_levels,input.ff_input_token,"bicubic",false, 1e-30, customurl,false);
                if(dem_national.size() > 0)
                {
                    if(dem_national[0] != nullptr)
                    {
                        BlendNationalDEMIntoGlobalDEM(DEM.get(),dem_national[0]);
                    }
                    Safe_Delete_MapVector(dem_national);
                }
            }
        }

        if(parser.IsArgSet("dfhydrocut"))
        {
            GeoMapf * res = DEMFilterHydroCut(DEM.get());
            DEM = std::shared_ptr<GeoMapf>(res);
        }

        if(parser.IsArgSet("fillgaps"))
        {
            MapDataFill(DEM.get(), parser.GetValueI("fillgaps",0),200,true);
        }

        input.DEM = DEM;
    } else {
         FF::coutE << "Could not load or download a DEM." << std::endl;
        return -1;
    }


    for(int r = 0; r < input.DEM->nrRows();r++)
    {
        for(int c = 0; c < input.DEM->nrCols();c++)
        {
            if(!std::isnormal(input.DEM->data[r][c]))
            {
                input.DEM->data[r][c] = 0.0;
            }
        }
    }


    MapDataFill(input.DEM.get(), std::max(input.DEM->nrRows(), input.DEM->nrCols()),10,false);

    BS::thread_pool pool(std::max<unsigned int>(1, std::thread::hardware_concurrency() - 1));

    std::shared_ptr<ModelDataFetcher<FastModelLandUseData>> lu_fetcher;
    if(parser.IsArgSet("d_lu"))
    {
        lu_fetcher = std::make_shared<ModelDataFetcher<FastModelLandUseData>>(pool, [&]() {
            return FetchFastModelLandUseData(input.DEM, input.ff_input_token, customurl);
        });
    }

    bool force_bh_vec = parser.IsArgSet("forcebhvec");
    bool force_bh_grid = parser.IsArgSet("forcebhgrid");

    if (force_bh_vec && force_bh_grid) {
        FF::coutE << "Both -forcebhvec and -forcebhgrid are set. Defaulting to automatic selection." << std::endl;
        force_bh_vec = false;
        force_bh_grid = false;
    }

    bool use_grid_bh = (input.DEM->cellSizeX() > 30.0 && !force_bh_vec) || force_bh_grid;

    std::shared_ptr<ModelDataFetcher<GeoMapf>> bh_fetcher;
    if(parser.IsArgSet("d_bh"))
    {
        if (use_grid_bh) {
            FF::coutI << "Using gridded building height data." << std::endl;
            bh_fetcher = std::make_shared<ModelDataFetcher<GeoMapf>>(pool, [&]() {
                // nearest: where the data has buildings, at their height; a smooth resampling spreads the heights of
                // a village into a round patch around it
                std::vector<GeoMapf *> bands_nbh = GetAndWarpRTMap(DEM.get(),"lu_bh",{10,9},input.ff_input_token,"nearest",false, 1e-30, customurl,false);
                if(bands_nbh.size() != 1)
                {
                    for(int i = 0; i < bands_nbh.size(); i++)
                    {
                        delete bands_nbh[i];
                    }
                    FF::coutE << "Error during land use download, no bands found " << std::endl;
                    return std::shared_ptr<GeoMapf>(nullptr);
                }
                return std::shared_ptr<GeoMapf>(bands_nbh[0]);
            });
        } else {
            FF::coutI << "Using vector building height data." << std::endl;
            bh_fetcher = std::make_shared<ModelDataFetcher<GeoMapf>>(pool, [&]() {
                ShapeFile* data_build = DownloadAndParseGlobalPMTiles(
                        input.DEM.get(),
                        "https://pmtiles.fastflood.workers.dev/goog_msft_osm.pmtiles/{z}/{x}/{y}.mvt",
                        {15},
                        input.ff_input_token,1.0,1.0);

                if (!data_build) {
                    FF::coutE << "Could not download building data." << std::endl;
                    return std::shared_ptr<GeoMapf>(nullptr);
                }

                std::vector<GeoMapf *> bands_nbh = GetAndWarpRTMap(DEM.get(),"lu_bh",{10,9},input.ff_input_token,"bicubic",false, 1e-30, customurl,false);
                if(bands_nbh.size() != 1)
                {
                    for(int i = 0; i < bands_nbh.size(); i++)
                    {
                        delete bands_nbh[i];
                    }
                    FF::coutE << "Error during land use download, no bands found " << std::endl;
                    return std::shared_ptr<GeoMapf>(nullptr);
                }

                auto bh_map = input.DEM->GetCopySP(0.0f);
                Rasterize(bh_map.get(), data_build, "", true, 1.0, false, false, false);

                for (int r = 0; r <bh_map->nrRows();r++) {
                    for (int c = 0; c <bh_map->nrCols();c++) {
                        //minimum 2 meter height assumed, some buildings in the vector data might be missing from the data for
                        //the rasterized building height
                        bh_map->data[r][c] = bh_map->data[r][c] * std::max(2.0f,bands_nbh[0]->data[r][c]);
                    }
                }

                Safe_Delete_MapVector(bands_nbh);
                delete data_build;
                return bh_map;
            });
        }
    }


    if (lu_fetcher) {
        lu_fetcher->wait();
        auto data = lu_fetcher->get();
        if (data) {
            input.LU = data->lu;
            input.MANNING = data->manning;
        } else {
            return -1;
        }
    }

    if (bh_fetcher) {
        bh_fetcher->wait();
        auto data = bh_fetcher->get();
        if (data) {
            input.BH = data;
        } else {
            return -1;
        }
    }


    if(parser.IsArgSet("bh")) {
        input.BH  = LoadFFInputMap(parser.GetValue("bh",0));
        if(!input.BH) {
            FF::coutE << "Error while reading bh raster: " + parser.GetValue("bh",0) << std::endl;
            return -1;
        }

    }

    if(parser.IsArgSet("man") && parser.IsNumber("man",0) && input.DEM) {
        //-man as a value (the option takes a value or a raster)
        input.MANNING = input.DEM->GetCopySP0();
        input.MANNING->setAllValue((float)(parser.GetValueD("man",0)));
    } else if(parser.IsArgSet("man")) {
        input.MANNING  = LoadFFInputMap(parser.GetValue("man",0));
        if(!input.MANNING) {
            FF::coutE << "Error while reading manning raster: " + parser.GetValue("man",0) << std::endl;
            return -1;
        }

    }

    if (!input.BH) {

        input.BH = input.DEM->GetCopySP0();
    }
    // Manning's n given with -man, or from the land use
    bool manning_given = input.MANNING != nullptr;
    bool manning_user = parser.IsArgSet("man");
    if (!input.MANNING) {

        input.MANNING = input.DEM->GetCopySP0();
        input.MANNING->setAllValue(0.25);
    }

    // the buildings as they are in the data (cells that adaptations, barriers or windmills change stay obstacles at any
    // resolution, fwbuildings.h), and whether they are a grid of heights without single buildings
    input.BH_DATA = input.BH->GetCopySP();
    input.bh_gridded = parser.IsArgSet("d_bh") && use_grid_bh;
    input.bc_downloaded = parser.IsArgSet("autohazard") || parser.IsArgSet("autoscenario") || parser.IsArgSet("d_vxbcond") ||
                          parser.IsArgSet("d_vybcond") || parser.IsArgSet("forecast");

    // the roughness length of every cell: -rl (a value or a raster), the land use (ESA WorldCover classes), Manning's n,
    // or open land (the roughness of the boundary condition: no change of the wind)
    if (parser.IsArgSet("rl")) {
        if (parser.IsNumber("rl", 0)) {
            input.Z0 = input.DEM->GetCopySP0();
            input.Z0->setAllValue((float)(parser.GetValueD("rl", 0)));
        } else {
            input.Z0 = LoadFFInputMap(parser.GetValue("rl", 0));
            if (!input.Z0) {
                FF::coutE << "Error while reading the roughness length raster: " + parser.GetValue("rl", 0) << std::endl;
                return -1;
            }
        }
        FF::coutI << "[FastWind] Roughness length from -rl" << std::endl;
    } else if (input.LU && !manning_user) {
        input.Z0 = input.DEM->GetCopySP0();
        const GeoMapf * lu = input.LU.get();
        const GeoMapf * bh = input.BH.get();
        int nr = input.Z0->nrRows(), nc = input.Z0->nrCols();
        for (int r = 0; r < nr; r++) {
            for (int c = 0; c < nc; c++) {
                float cls = (r < lu->nrRows() && c < lu->nrCols()) ? lu->data[r][c] : 0.0f;
                // built-up land with buildings in the data near: their roughness comes from the urban morphology
                bool near_bh = false;
                for (int dr = -1; dr <= 1 && !near_bh; dr++) for (int dc = -1; dc <= 1 && !near_bh; dc++) {
                    int rr = r + dr, cc = c + dc;
                    if (rr >= 0 && cc >= 0 && rr < bh->nrRows() && cc < bh->nrCols() && std::isfinite(bh->data[rr][cc]) && !pcr::isMV(bh->data[rr][cc]) && bh->data[rr][cc] > 2.0f) near_bh = true;
                }
                input.Z0->data[r][c] = FWRoughnessFromLandUse((pcr::isMV(cls) || !std::isfinite(cls)) ? 0 : (int)(std::lround(cls)), near_bh);
            }
        }
        FF::coutI << "[FastWind] Roughness length from the land use" << std::endl;
    } else if (manning_given) {
        input.Z0 = input.MANNING->GetCopySP();
        for (int r = 0; r < input.Z0->nrRows(); r++) for (int c = 0; c < input.Z0->nrCols(); c++) {
            input.Z0->data[r][c] = FWRoughnessFromManning(input.MANNING->data[r][c]);
        }
        FF::coutI << "[FastWind] Roughness length from Manning's n" << std::endl;
    } else {
        input.Z0 = input.DEM->GetCopySP0();
        input.Z0->setAllValue(0.05f);
        FF::coutI << "[FastWind] No land use or roughness: open land (0.05 m) everywhere" << std::endl;
    }

    // -------------------------------------------------------------------------
    // Adaptations support (-adaptations <geojson/shapefile>)
    // Supports buildings, windmills/turbines (obstacle height & roughness length),
    // roughness changes (manning, roughness, z0), building height changes (bh, bh_add),
    // and elevation changes (elev, elev_add).
    // -------------------------------------------------------------------------
    if (parser.IsArgSet("adaptations"))
    {
        std::string data_or_url = parser.GetValue("adaptations", 0);
        FF::coutI << "[FastWind] Loading adaptation features from: " << data_or_url << std::endl;
        ShapeFile * s = GetShapeFileFromFileURLorData(data_or_url);
        if (s != nullptr)
        {
            FF::coutI << "[FastWind] Adaptation input loaded with " << s->GetShapeCount() << " shapes." << std::endl;

            // 1. Elevation modifications (elev, elevation, elev_add)
            if (input.DEM)
            {
                auto items_elev = GetValidFeaturesWithAttribute(s, "elev");
                if (items_elev->GetFeatureCount() == 0) items_elev = GetValidFeaturesWithAttribute(s, "elevation");
                if (items_elev->GetFeatureCount() > 0)
                {
                    if (!input.DEMNOSHAPES) input.DEMNOSHAPES = input.DEM->GetCopySP();
                    FF::coutI << "[FastWind] Applying " << items_elev->GetFeatureCount() << " elevation adaptation features." << std::endl;
                    std::string att = items_elev->GetLayer(0)->GetAttributeIndex("elev") >= 0 ? "elev" : "elevation";
                    Rasterize(input.DEM.get(), items_elev.get(), att, false, 0.0, false, false, false);
                }

                auto items_elev_add = GetValidFeaturesWithAttribute(s, "elev_add", true);
                if (items_elev_add->GetFeatureCount() == 0) items_elev_add = GetValidFeaturesWithAttribute(s, "elevation_add", true);
                if (items_elev_add->GetFeatureCount() > 0)
                {
                    if (!input.DEMNOSHAPES) input.DEMNOSHAPES = input.DEM->GetCopySP();
                    FF::coutI << "[FastWind] Applying " << items_elev_add->GetFeatureCount() << " additive elevation adaptation features." << std::endl;
                    std::string att = items_elev_add->GetLayer(0)->GetAttributeIndex("elev_add") >= 0 ? "elev_add" : "elevation_add";
                    Rasterize(input.DEM.get(), items_elev_add.get(), att, false, 0.0, false, false, true);
                }
            }

            // 2. Building / obstacle height modifications (bh, buildingheight, bh_add)
            if (input.BH)
            {
                auto items_bh = GetValidFeaturesWithAttribute(s, "bh");
                if (items_bh->GetFeatureCount() == 0) items_bh = GetValidFeaturesWithAttribute(s, "buildingheight");
                if (items_bh->GetFeatureCount() > 0)
                {
                    FF::coutI << "[FastWind] Applying " << items_bh->GetFeatureCount() << " building height adaptation features." << std::endl;
                    std::string att = items_bh->GetLayer(0)->GetAttributeIndex("bh") >= 0 ? "bh" : "buildingheight";
                    Rasterize(input.BH.get(), items_bh.get(), att, false, 0.0, false, false, false);
                }

                auto items_bh_add = GetValidFeaturesWithAttribute(s, "bh_add", true);
                if (items_bh_add->GetFeatureCount() == 0) items_bh_add = GetValidFeaturesWithAttribute(s, "buildingheight_add", true);
                if (items_bh_add->GetFeatureCount() > 0)
                {
                    FF::coutI << "[FastWind] Applying " << items_bh_add->GetFeatureCount() << " additive building height adaptation features." << std::endl;
                    std::string att = items_bh_add->GetLayer(0)->GetAttributeIndex("bh_add") >= 0 ? "bh_add" : "buildingheight_add";
                    Rasterize(input.BH.get(), items_bh_add.get(), att, false, 0.0, false, false, true);
                }
            }

            // 3. Roughness length / Manning modifications (man, manning, roughness, z0, rl)
            if (input.MANNING)
            {
                auto items_man = GetValidFeaturesWithAttribute(s, "man");
                std::string man_att = "man";
                if (items_man->GetFeatureCount() == 0) { items_man = GetValidFeaturesWithAttribute(s, "manning"); man_att = "manning"; }
                if (items_man->GetFeatureCount() == 0) { items_man = GetValidFeaturesWithAttribute(s, "roughness"); man_att = "roughness"; }
                if (items_man->GetFeatureCount() == 0) { items_man = GetValidFeaturesWithAttribute(s, "z0"); man_att = "z0"; }
                if (items_man->GetFeatureCount() == 0) { items_man = GetValidFeaturesWithAttribute(s, "rl"); man_att = "rl"; }

                // a roughness length goes into the roughness map as it is; a Manning's n into Manning and, converted, the
                // roughness map
                bool att_is_z0 = man_att == "roughness" || man_att == "z0" || man_att == "rl";
                auto man_to_z0 = [&](const std::shared_ptr<GeoMapf> & before)
                {
                    if (!input.Z0) return;
                    for (int r = 0; r < input.MANNING->nrRows(); r++) for (int c = 0; c < input.MANNING->nrCols(); c++) {
                        if (input.MANNING->data[r][c] != before->data[r][c]) input.Z0->data[r][c] = FWRoughnessFromManning(input.MANNING->data[r][c]);
                    }
                };
                if (items_man->GetFeatureCount() > 0)
                {
                    FF::coutI << "[FastWind] Applying " << items_man->GetFeatureCount() << " roughness adaptation features." << std::endl;
                    std::shared_ptr<GeoMapf> before = input.MANNING->GetCopySP();
                    Rasterize(input.MANNING.get(), items_man.get(), man_att, false, 0.0, false, false, false);
                    if (att_is_z0 && input.Z0) Rasterize(input.Z0.get(), items_man.get(), man_att, false, 0.0, false, false, false);
                    else man_to_z0(before);
                }

                auto items_man_add = GetValidFeaturesWithAttribute(s, "man_add", true);
                std::string man_add_att = "man_add";
                if (items_man_add->GetFeatureCount() == 0) { items_man_add = GetValidFeaturesWithAttribute(s, "manning_add", true); man_add_att = "manning_add"; }
                if (items_man_add->GetFeatureCount() == 0) { items_man_add = GetValidFeaturesWithAttribute(s, "roughness_add", true); man_add_att = "roughness_add"; }
                if (items_man_add->GetFeatureCount() == 0) { items_man_add = GetValidFeaturesWithAttribute(s, "z0_add", true); man_add_att = "z0_add"; }

                if (items_man_add->GetFeatureCount() > 0)
                {
                    FF::coutI << "[FastWind] Applying " << items_man_add->GetFeatureCount() << " additive roughness adaptation features." << std::endl;
                    std::shared_ptr<GeoMapf> before = input.MANNING->GetCopySP();
                    Rasterize(input.MANNING.get(), items_man_add.get(), man_add_att, false, 0.0, false, false, true);
                    bool add_is_z0 = man_add_att == "roughness_add" || man_add_att == "z0_add";
                    if (add_is_z0 && input.Z0) Rasterize(input.Z0.get(), items_man_add.get(), man_add_att, false, 0.0, false, false, true);
                    else man_to_z0(before);
                }
            }

            // 4. Windmill / Turbine adaptations (obstacle height and aerodynamic roughness length)
            ShapeFile * s_windmills = new ShapeFile();
            s_windmills->SetProjection(s->GetProjection());
            ShapeLayer * l_windmills = new ShapeLayer();
            s_windmills->AddLayer(l_windmills);

            for (int i = 0; i < s->GetLayerCount(); ++i)
            {
                ShapeLayer * lay = s->GetLayer(i);
                int ati_type = lay->GetAttributeIndex("type");
                int ati_wm = lay->GetAttributeIndex("windmill");
                int ati_turb = lay->GetAttributeIndex("turbine");
                int ati_hub = lay->GetAttributeIndex("hub_height");

                for (int j = 0; j < lay->GetFeatureCount(); ++j)
                {
                    bool is_wm = false;

                    if (ati_type >= 0)
                    {
                        std::string tval = lay->GetAttributeValue(ati_type, j);
                        std::transform(tval.begin(), tval.end(), tval.begin(), [](unsigned char c) { return std::tolower(c); });
                        if (tval.find("windmill") != std::string::npos || tval.find("turbine") != std::string::npos)
                        {
                            is_wm = true;
                        }
                    }
                    if (ati_wm >= 0)
                    {
                        std::string wmval = lay->GetAttributeValue(ati_wm, j);
                        if (!wmval.empty() && wmval != "0" && wmval != "false")
                        {
                            is_wm = true;
                        }
                    }
                    if (ati_turb >= 0)
                    {
                        std::string tval = lay->GetAttributeValue(ati_turb, j);
                        if (!tval.empty() && tval != "0" && tval != "false")
                        {
                            is_wm = true;
                        }
                    }
                    if (ati_hub >= 0)
                    {
                        std::string hval = lay->GetAttributeValue(ati_hub, j);
                        if (!hval.empty())
                        {
                            is_wm = true;
                        }
                    }

                    if (is_wm)
                    {
                        l_windmills->AddFeature(lay->GetFeature(j)->Copy());
                    }
                }
            }

            if (l_windmills->GetFeatureCount() > 0)
            {
                FF::coutI << "[FastWind] Applying " << l_windmills->GetFeatureCount()
                          << " windmill / turbine features (obstacle height & roughness length)." << std::endl;

                bool has_h = (s->GetLayerCount() > 0 && s->GetLayer(0)->GetAttributeIndex("height") >= 0);
                bool has_hub = (s->GetLayerCount() > 0 && s->GetLayer(0)->GetAttributeIndex("hub_height") >= 0);
                std::string h_att = has_hub ? "hub_height" : (has_h ? "height" : "");

                if (!h_att.empty())
                {
                    Rasterize(input.BH.get(), s_windmills, h_att, false, 0.0, false, true, false);
                }
                else
                {
                    // Default turbine hub height = 100 meters
                    Rasterize(input.BH.get(), s_windmills, "", true, 100.0f, false, true, false);
                }

                bool has_rough = (s->GetLayerCount() > 0 && s->GetLayer(0)->GetAttributeIndex("roughness") >= 0);
                bool has_man = (s->GetLayerCount() > 0 && s->GetLayer(0)->GetAttributeIndex("manning") >= 0);
                std::string r_att = has_rough ? "roughness" : (has_man ? "manning" : "");

                if (!r_att.empty())
                {
                    Rasterize(input.MANNING.get(), s_windmills, r_att, false, 0.0, false, true, false);
                    if (input.Z0) {
                        if (r_att == "roughness") Rasterize(input.Z0.get(), s_windmills, r_att, false, 0.0, false, true, false);
                        else {
                            std::shared_ptr<GeoMapf> m = input.Z0->GetCopySP();
                            m->setAllMV();
                            Rasterize(m.get(), s_windmills, r_att, false, 0.0, false, true, false);
                            for (int r = 0; r < m->nrRows(); r++) for (int c = 0; c < m->nrCols(); c++) if (!pcr::isMV(m->data[r][c])) input.Z0->data[r][c] = FWRoughnessFromManning(m->data[r][c]);
                        }
                    }
                }
                else
                {
                    // Default aerodynamic roughness length for wind turbine array = 0.15 m
                    Rasterize(input.MANNING.get(), s_windmills, "", true, 0.15f, false, true, false);
                    if (input.Z0) Rasterize(input.Z0.get(), s_windmills, "", true, 0.15f, false, true, false);
                }
            }

            delete s_windmills;
            delete s;
        }
        else
        {
            FF::coutE << "[FastWind] Failed to parse adaptations file or URL: " << data_or_url << std::endl;
        }
    }

    if (parser.IsArgSet("barriers"))
    {
        std::string data_or_url = parser.GetValue("barriers", 0);
        ShapeFile * s = GetShapeFileFromFileURLorData(data_or_url);
        if (s != nullptr)
        {
            Rasterize(input.DEM.get(), s, "height", false, 0.0, false, false, true);
            if (input.BH)
            {
                Rasterize(input.BH.get(), s, "height", false, 0.0, false, false, true);
            }
            delete s;
        }
    }

    // ECMWF forecast boundary condition (-forecast RUN HOUR): the 10 m wind of the forecast, east and north
    if (parser.IsArgSet("forecast")) {
        FFForecast::RegionReader reader = parser.IsArgSet("forecastdir") ? FFForecast::FolderReader(parser.GetValue("forecastdir", 0)) : FFForecast::CogReader(input.ff_input_token, customurl);
        LSMVector2 mid = input.DEM->GetPixelLngLat(input.DEM->nrRows() / 2, input.DEM->nrCols() / 2);
        FFForecast::Run run;
        std::string err;
        if (!FFForecast::ResolveRun(parser.GetValue("forecast", 0), reader, run, err, mid.x, mid.y)) {
            FF::coutE << "[FastWind] " << err << std::endl;
            return -1;
        }
        double hour = parser.GetValueD("forecast", 1);
        input.VX = FFForecast::Field(input.DEM.get(), run, "u10", hour, reader, err);
        input.VY = input.VX ? FFForecast::Field(input.DEM.get(), run, "v10", hour, reader, err) : nullptr;
        if (!input.VX || !input.VY) {
            FF::coutE << "[FastWind] " << err << std::endl;
            return -1;
        }
        input.angle = 0.0f;
        input.angle_is_max = false;
        if (!parser.IsArgSet("ref_wind_height")) input.ref_wind_height = 10.0f;
        FF::coutI << "[FastWind] Boundary condition: the 10 m wind of the ECMWF run " << run.Label() << " +" << hour << " h." << std::endl;
    }

    if (!input.VX || !input.VY) {
        if (parser.IsArgSet("autoscenario")) {
            std::shared_ptr<GeoMapf> wind_speed = nullptr;
            int sector_idx = 0;

            if (input.angle_is_max) {
                int dom_sec = 0;
                float dom_ang = 0.0f;
                wind_speed = FetchDominantERA5LGEVWindSpeed(input.DEM, input.return_period, dom_sec, dom_ang, input.ff_input_token, customurl);
                sector_idx = dom_sec;
                input.angle = dom_ang;
                input.angle_is_max = false;
            } else {
                sector_idx = GetWindSectorIndexFromAngle(input.angle);
                wind_speed = FetchERA5LGEVWindSpeed(input.DEM, input.return_period, sector_idx, input.ff_input_token, customurl);
                if (!wind_speed) {
                    wind_speed = FetchERA5LGEVWindSpeed(input.DEM, input.return_period, -1, input.ff_input_token, customurl);
                }
            }

            if (!wind_speed) {
                float placeholderWind = 20.0f;
                FF::coutI << "[FastWind] Warning: Could not fetch wind rasters for autoscenario. Using baseline placeholder wind speed for "
                          << input.return_period << "-year return period: " << placeholderWind << " m/s" << std::endl;
                wind_speed = input.DEM->GetCopySP(placeholderWind);
            }

            LogDomainWindStats(wind_speed, input.return_period, "angle " + std::to_string(input.angle) + " deg, sector " + GetWindSectorName(sector_idx));

            input.VX = input.DEM->GetCopySP(0.0f);
            input.VY = wind_speed;
        }
        else if (parser.IsArgSet("autohazard")) {
            // For autohazard, individual directional wind boundary conditions will be fetched
            // per direction for each of the 12 directions in fw_mainclifunc.
            input.VX = input.DEM->GetCopySP(0.0f);
            input.VY = input.DEM->GetCopySP(20.0f);
        }
        else if (parser.IsArgSet("d_vxbcond") || parser.IsArgSet("d_vybcond")) {
            double rp = 50.0;
            double ang = input.angle;
            bool is_max = input.angle_is_max;
            if (parser.IsArgSet("d_vxbcond")) {
                rp = parser.GetValueD("d_vxbcond", 0);
                std::string ang_str = parser.GetValue("d_vxbcond", 1);
                if (IsMaxAngleString(ang_str)) {
                    is_max = true;
                } else {
                    TryParseNumber(ang_str, ang);
                }
            } else if (parser.IsArgSet("d_vybcond")) {
                rp = parser.GetValueD("d_vybcond", 0);
                std::string ang_str = parser.GetValue("d_vybcond", 1);
                if (IsMaxAngleString(ang_str)) {
                    is_max = true;
                } else {
                    TryParseNumber(ang_str, ang);
                }
            }
            input.return_period = rp;

            std::shared_ptr<GeoMapf> wind_speed = nullptr;
            int sector_idx = 0;

            if (is_max) {
                int dom_sec = 0;
                float dom_ang = 0.0f;
                wind_speed = FetchDominantERA5LGEVWindSpeed(input.DEM, rp, dom_sec, dom_ang, input.ff_input_token, customurl);
                sector_idx = dom_sec;
                input.angle = dom_ang;
                input.angle_is_max = false;
            } else {
                input.angle = ang;
                sector_idx = GetWindSectorIndexFromAngle(ang);
                wind_speed = FetchERA5LGEVWindSpeed(input.DEM, rp, sector_idx, input.ff_input_token, customurl);
                if (!wind_speed) {
                    wind_speed = FetchERA5LGEVWindSpeed(input.DEM, rp, -1, input.ff_input_token, customurl);
                }
            }
            if (!wind_speed) {
                wind_speed = input.DEM->GetCopySP(20.0f);
            }
            LogDomainWindStats(wind_speed, rp, "angle " + std::to_string(input.angle) + " deg, sector " + GetWindSectorName(sector_idx));
            input.VX = input.DEM->GetCopySP(0.0f);
            input.VY = wind_speed;
        }
        else {
            if (parser.IsArgSet("vxbcond")){
                input.VX = input.DEM->GetCopySP(parser.GetValueD("vxbcond", 0));
            }else {
                input.VX = input.DEM->GetCopySP(0.0);
            }
            if (parser.IsArgSet("vybcond")) {
                input.VY = input.DEM->GetCopySP(parser.GetValueD("vybcond", 0));
            }else {
                input.VY = input.DEM->GetCopySP(0.0);
            }
        }
    }

    // -------------------------------------------------------------------------
    // Climate Scenario Adjustment via CMIP6 36-band Multi-Model COG TIFF
    // -------------------------------------------------------------------------
    if (input.has_clim_scenario)
    {
        FF::coutI << "[FastWind] Climate change scenario detected: " << input.auto_climate_scenario
                  << " (target year: " << input.auto_climate_period << ", quantile: " << input.auto_climate_quantile << ")." << std::endl;

        std::shared_ptr<GeoMapf> factor_map = FetchCMIP6WindClimateFactorMap(
            input.DEM,
            input.auto_climate_scenario,
            input.auto_climate_period,
            input.auto_climate_quantile,
            input.ff_input_token,
            customurl);

        input.climate_factor_map = factor_map;

        // Apply adjustment to input.VX and input.VY for single-scenario runs (autoscenario or manual BCs)
        // Note: For -autohazard, directional boundary conditions are adjusted per sector in fw_mainclifunc.
        if (!parser.IsArgSet("autohazard"))
        {
            if (factor_map)
            {
                FF::coutI << "[FastWind] Applying spatially distributed CMIP6 climate adjustment to wind velocities." << std::endl;
                if (input.VX)
                {
                    for (int r = 0; r < input.VX->nrRows(); ++r)
                    {
                        for (int c = 0; c < input.VX->nrCols(); ++c)
                        {
                            if (!pcr::isMV(input.VX->data[r][c]))
                            {
                                float f = factor_map->data[r][c];
                                if (!pcr::isMV(f) && std::isfinite(f) && f > 0.0f)
                                {
                                    input.VX->data[r][c] *= f;
                                }
                            }
                        }
                    }
                }
                if (input.VY)
                {
                    for (int r = 0; r < input.VY->nrRows(); ++r)
                    {
                        for (int c = 0; c < input.VY->nrCols(); ++c)
                        {
                            if (!pcr::isMV(input.VY->data[r][c]))
                            {
                                float f = factor_map->data[r][c];
                                if (!pcr::isMV(f) && std::isfinite(f) && f > 0.0f)
                                {
                                    input.VY->data[r][c] *= f;
                                }
                            }
                        }
                    }
                }
            }
            else
            {
                FF::coutI << "[FastWind] Applying fallback default climate adjustment (+10%) to wind velocities." << std::endl;
                if (input.VX)
                {
                    for (int r = 0; r < input.VX->nrRows(); ++r)
                    {
                        for (int c = 0; c < input.VX->nrCols(); ++c)
                        {
                            if (!pcr::isMV(input.VX->data[r][c]))
                            {
                                input.VX->data[r][c] *= 1.10f;
                            }
                        }
                    }
                }
                if (input.VY)
                {
                    for (int r = 0; r < input.VY->nrRows(); ++r)
                    {
                        for (int c = 0; c < input.VY->nrCols(); ++c)
                        {
                            if (!pcr::isMV(input.VY->data[r][c]))
                            {
                                input.VY->data[r][c] *= 1.10f;
                            }
                        }
                    }
                }
            }

            if (input.VY)
            {
                LogDomainWindStats(input.VY, input.return_period, "after climate adjustment (" + input.auto_climate_scenario + ", " + input.auto_climate_period + ")");
            }
        }
    }

    if (parser.IsArgSet("n_iters_sweepshadow")) {
        input.n_iters_sweepshadow = parser.GetValueI("n_iters_sweepshadow", 0);
    }
    if (parser.IsArgSet("ref_wind_height")) {
        input.ref_wind_height = parser.GetValueD("ref_wind_height", 0);
    }
    if (parser.IsArgSet("n_iters_flow")) {
        input.n_iters_flow = parser.GetValueI("n_iters_flow", 0);
    }
    if (parser.IsArgSet("n_iters_turb")) {
        input.n_iters_turb = parser.GetValueI("n_iters_turb", 0);
    }
    if (parser.IsArgSet("velocity_deficit_coefficient")) {
        input.velocity_deficit_coefficient = parser.GetValueD("velocity_deficit_coefficient", 0);
    }
    if (parser.IsArgSet("velocity_deficit_angle_strength")) {
        input.velocity_deficit_angle_strength = parser.GetValueD("velocity_deficit_angle_strength", 0);
    }
    if (parser.IsArgSet("wake_diffusion_rate")) {
        input.wake_diffusion_rate = parser.GetValueD("wake_diffusion_rate", 0);
    }
    if (parser.IsArgSet("alpha_sq")) {
        input.alpha_sq = parser.GetValueD("alpha_sq", 0);
    }

    // ---------------- new model options ----------------
    if (parser.IsArgSet("mult_man")) {
        input.mult_man = parser.GetValueD("mult_man", 0);
        FF::coutI << "[FastWind] Roughness (manning) multiplier: " << input.mult_man << std::endl;
    }
    if (parser.IsArgSet("n_iters_momentum")) input.n_iters_momentum = parser.GetValueI("n_iters_momentum", 0);
    else if (parser.IsArgSet("momentum")) input.n_iters_momentum = FW_MOMENTUM_ITERATIONS;
    if (parser.IsArgSet("rotor_strength")) input.rotor_strength = parser.GetValueD("rotor_strength", 0);
    if (parser.IsArgSet("urban_displacement")) input.urban_displacement = parser.GetValueD("urban_displacement", 0);
    if (parser.IsArgSet("urban_canopy")) input.urban_canopy = parser.GetValueD("urban_canopy", 0);
    if (parser.IsArgSet("urban_radius")) input.urban_radius = parser.GetValueD("urban_radius", 0);
    if (parser.IsArgSet("mg_levels")) input.mg_levels = parser.GetValueI("mg_levels", 0);
    if (parser.IsArgSet("mg_fine_iters")) input.mg_fine_iters = parser.GetValueI("mg_fine_iters", 0);
    // the roughness and the boundary condition, buildings at a coarse resolution
    if (parser.IsArgSet("bc_ref_roughness")) input.bc_ref_roughness = (float)(parser.GetValueD("bc_ref_roughness", 0));
    if (parser.IsArgSet("legacy_roughness")) input.bc_profile_mode = 0;
    if (parser.IsArgSet("no_roof_output")) input.roof_output = false;
    if (parser.IsArgSet("urban_resolve_dx")) input.urban_resolve_dx = (float)(parser.GetValueD("urban_resolve_dx", 0));
    if (parser.IsArgSet("urban_max_building_area")) input.urban_max_building_area = (float)(parser.GetValueD("urban_max_building_area", 0));
    if (parser.IsArgSet("urban_porosity")) input.urban_porosity = std::max(0.0f, (float)(parser.GetValueD("urban_porosity", 0)));
    if (parser.IsArgSet("urban_porosity_cells")) input.urban_porosity_cells = std::max(3.0f, (float)(parser.GetValueD("urban_porosity_cells", 0)));
    if (parser.IsArgSet("urban_wake")) input.urban_wake = std::max(0.0f, std::min(1.0f, (float)(parser.GetValueD("urban_wake", 0))));
    if (parser.IsArgSet("urban_wake_floor")) input.urban_wake_floor = std::max(0.0f, std::min(1.0f, (float)(parser.GetValueD("urban_wake_floor", 0))));
    if (parser.IsArgSet("urban_plan_fraction")) input.urban_plan_fraction = std::max(0.01f, std::min(1.0f, (float)(parser.GetValueD("urban_plan_fraction", 0))));

    // Vertical layers: -layers_z 1,2,3,5,10,20,50,100,500   -layers_sc 1,1,1,1,1,3,3,3,3 (relative 1 or 3)
    if (parser.IsArgSet("layers_z")) {
        auto split = [](const std::string& str) {
            std::vector<std::string> out; std::string cur;
            for (char ch : str) { if (ch == ',' || ch == ';' || ch == ' ') { if (!cur.empty()) out.push_back(cur); cur.clear(); } else cur += ch; }
            if (!cur.empty()) out.push_back(cur);
            return out;
        };
        std::vector<float> zs;
        try { for (auto& t : split(parser.GetValue("layers_z", 0))) zs.push_back(std::stof(t)); }
        catch (...) { FF::coutE << "[FastWind] Could not parse -layers_z" << std::endl; return -1; }
        for (size_t i = 0; i < zs.size(); i++) {
            if (zs[i] <= 0.0f || (i > 0 && zs[i] <= zs[i - 1])) { FF::coutE << "[FastWind] -layers_z must be positive and strictly increasing" << std::endl; return -1; }
        }
        if (zs.size() < 2) { FF::coutE << "[FastWind] -layers_z needs at least 2 layers" << std::endl; return -1; }
        std::vector<int> rel;
        if (parser.IsArgSet("layers_sc")) {
            try { for (auto& t : split(parser.GetValue("layers_sc", 0))) rel.push_back(std::stoi(t)); }
            catch (...) { FF::coutE << "[FastWind] Could not parse -layers_sc" << std::endl; return -1; }
            if (rel.size() != zs.size()) { FF::coutE << "[FastWind] -layers_sc must have the same count as -layers_z" << std::endl; return -1; }
            for (int v : rel) if (v != 1 && v != 3) { FF::coutE << "[FastWind] -layers_sc values can only be 1 or 3" << std::endl; return -1; }
            if (rel[0] != 1) { FF::coutI << "[FastWind] Warning: first -layers_sc value must be 1; using 1" << std::endl; rel[0] = 1; }
        } else {
            for (size_t i = 0; i < zs.size(); i++) rel.push_back((i == 0 || zs[i] <= 10.0f) ? 1 : 3);
        }
        std::vector<int> cum; int c = 1;
        for (size_t i = 0; i < rel.size(); i++) { c *= rel[i]; cum.push_back(c); }
        input.layers_z = zs; input.layers_scale = cum;
        FF::coutI << "[FastWind] Using " << zs.size() << " custom layers" << std::endl;
    } else if (parser.IsArgSet("layers_sc")) {
        FF::coutI << "[FastWind] Warning: -layers_sc ignored without -layers_z" << std::endl;
    }

    // Wind turbines: -windmills <points>
    if (parser.IsArgSet("windmills")) {
        std::string data_or_url = parser.GetValue("windmills", 0);
        ShapeFile * s = GetShapeFileFromFileURLorData(data_or_url);
        if (s == nullptr) { FF::coutE << "[FastWind] Failed to load windmills from: " << data_or_url << std::endl; return -1; }
        int n_in = 0;
        for (int li = 0; li < s->GetLayerCount(); ++li) {
            ShapeLayer * lay = s->GetLayer(li);
            auto att = [&](std::initializer_list<const char*> names) { for (auto n : names) { int k = lay->GetAttributeIndex(n); if (k >= 0) return k; } return -1; };
            int a_hub = att({"hub_height", "hubheight", "height", "hub"});
            int a_rad = att({"rotor_radius", "radius"});
            int a_dia = att({"rotor_diameter", "diameter"});
            int a_ct = att({"ct", "thrust_coefficient"});
            int a_pw = att({"rated_power", "rated_power_kw", "power_kw", "power"});
            int a_ci = att({"cut_in", "cutin"});
            int a_co = att({"cut_out", "cutout"});
            int a_nm = att({"name", "id"});
            auto getf = [&](int a, int j, float def) {
                if (a < 0) return def;
                std::string v = lay->GetAttributeValue(a, j);
                try { return v.empty() ? def : std::stof(v); } catch (...) { return def; }
            };
            for (int j = 0; j < lay->GetFeatureCount(); ++j) {
                Feature * f = lay->GetFeature(j);
                if (f == nullptr) continue;
                LSMVector2 p = f->GetCentroid();
                FWTurbine t;
                t.x = p.x; t.y = p.y;
                t.hub_height = getf(a_hub, j, 100.0f);
                float rad = getf(a_rad, j, -1.0f);
                if (rad <= 0.0f) { float dia = getf(a_dia, j, -1.0f); rad = dia > 0.0f ? 0.5f * dia : 0.5f * t.hub_height; }
                t.rotor_radius = rad;
                t.ct = getf(a_ct, j, 0.8f);
                t.rated_power_kw = getf(a_pw, j, 0.0f);
                t.cut_in = getf(a_ci, j, 3.0f);
                t.cut_out = getf(a_co, j, 25.0f);
                if (a_nm >= 0) t.name = lay->GetAttributeValue(a_nm, j);
                if (t.name.empty()) t.name = "T" + std::to_string(input.turbines.size() + 1);
                if (input.DEM) {
                    double xmin = std::min(input.DEM->west(), input.DEM->west() + input.DEM->nrCols() * input.DEM->cellSizeX());
                    double xmax = std::max(input.DEM->west(), input.DEM->west() + input.DEM->nrCols() * input.DEM->cellSizeX());
                    double ymin = std::min(input.DEM->north(), input.DEM->north() + input.DEM->nrRows() * input.DEM->cellSizeY());
                    double ymax = std::max(input.DEM->north(), input.DEM->north() + input.DEM->nrRows() * input.DEM->cellSizeY());
                    if (t.x >= xmin && t.x <= xmax && t.y >= ymin && t.y <= ymax) n_in++;
                }
                input.turbines.push_back(t);
            }
        }
        FF::coutI << "[FastWind] Loaded " << input.turbines.size() << " windmills (" << n_in << " inside the DEM extent)" << std::endl;
        if (!input.turbines.empty() && n_in == 0 && input.DEM) {
            FF::coutI << "[FastWind] Warning: No windmill lies inside the DEM; the point layer must use the same coordinate system as the DEM" << std::endl;
        }
    }


    return 0;
}

#endif // FWINPUTPREPARE_H
