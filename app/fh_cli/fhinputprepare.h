//
// Created for FastHeat CLI
//

#ifndef FHINPUTPREPARE_H
#define FHINPUTPREPARE_H

#include <iostream>
#include <memory>
#include <string>
#include <vector>
#include <algorithm>
#include <future>

#include "../climodelinputs.h"
#include "../common/defines.h"
#include "../common/fferror.h"
#include "../common/globalffdataconstants.h"
#include "../geospatial/map/algorithms.h"
#include "../geospatial/shape/shapefile.h"
#include "../model/fastheat/fastheat.h"
#include "../model/fastmodeldata/modeldatafetcher.h"
#include "../util/cl/clargparser.h"
#include "../algorithms/rasteralgorithms/rasterize.h"
#include "../algorithms/filter/dtmfilter.h"
#include "ffinputprepare.h"
#include "fhmodelinput.h"
#include "../web/cogtif/cogtif.h"
#include "../../model/fastmodeldata/fastmodelheat.h"
#include "../../model/fastmodeldata/fastmodelforecast.h"
#include <ctime>
#include <cmath>



/*
 * ECMWF forecast weather (-forecast RUN HOUR): the 2 m temperature on the grid of the DEM (bilinear, then
 * downscaled over the DEM like reanalysis temperature), the mean 10 m wind speed of the domain, and the date and
 * hour of the forecast time for the position of the sun. Values between the 6-hourly steps are linear in time.
 * wind_v10 is -1 when the wind could not be read (the default wind is used then).
 */
inline int FHPrepForecast(ArgParser &parser, FHInputs &input, const std::string &customurl, double &wind_v10)
{
    wind_v10 = -1.0;
    FFForecast::RegionReader reader = parser.IsArgSet("forecastdir") ? FFForecast::FolderReader(parser.GetValue("forecastdir", 0))
                                                                     : FFForecast::CogReader(input.ff_input_token, customurl);
    FFForecast::Run run;
    std::string err;
    if (!FFForecast::ResolveRun(parser.GetValue("forecast", 0), reader, run, err, input.longitude, input.latitude))
    {
        FF::coutE << "[FastHeat] " << err << std::endl;
        return -1;
    }
    double hour = parser.GetValueD("forecast", 1);
    if (!(hour >= 0.0 && hour <= 72.0))
    {
        FF::coutE << "[FastHeat] The forecast hour should be between 0 and 72 (the weather forecast covers 3 days)" << std::endl;
        return -1;
    }
    std::shared_ptr<GeoMapf> t2m = FFForecast::Field(input.DEM.get(), run, "t2m", hour, reader, err);
    if (!t2m)
    {
        FF::coutE << "[FastHeat] " << err << std::endl;
        return -1;
    }
    input.TEMP = t2m;
    input.temp_from_reanalysis = true; // coarse (0.25 degree) temperature: downscaled over the DEM

    std::shared_ptr<GeoMapf> u = FFForecast::Field(input.DEM.get(), run, "u10", hour, reader, err);
    std::shared_ptr<GeoMapf> v = u ? FFForecast::Field(input.DEM.get(), run, "v10", hour, reader, err) : nullptr;
    if (u && v)
    {
        double sum = 0.0;
        long n = 0;
        for (int r = 0; r < u->nrRows(); ++r)
        {
            for (int c = 0; c < u->nrCols(); ++c)
            {
                float a = u->data[r][c], b = v->data[r][c];
                if (pcr::isMV(a) || pcr::isMV(b) || !std::isfinite(a) || !std::isfinite(b)) continue;
                sum += std::hypot((double)a, (double)b);
                ++n;
            }
        }
        if (n > 0) wind_v10 = sum / (double)n;
    }
    else
    {
        FF::coutI << "[FastHeat] Warning: no forecast wind (" << err << "), the default wind speed is used." << std::endl;
    }

    // the date and hour of the forecast time, for the sun
    std::time_t t = run.BaseUtc() + (std::time_t)std::llround(hour * 3600.0);
    std::tm g = *std::gmtime(&t);
    input.year = g.tm_year + 1900;
    input.month = g.tm_mon + 1;
    input.day = g.tm_mday;
    input.hour_utc = g.tm_hour + g.tm_min / 60.0;
    double local = input.hour_utc + input.longitude / 15.0;
    while (local < 0.0) local += 24.0;
    while (local >= 24.0) local -= 24.0;
    input.hour_local = local;

    FF::coutI << "[FastHeat] Conditions: the ECMWF forecast of run " << run.Label() << " +" << hour << " h ("
              << input.year << "-" << input.month << "-" << input.day << " " << input.hour_utc << " UTC)" << std::endl;
    {
        double tmin = 1e9, tmax = -1e9, tsum = 0.0;
        long tn = 0;
        for (int r = 0; r < input.TEMP->nrRows(); ++r)
        {
            for (int c = 0; c < input.TEMP->nrCols(); ++c)
            {
                float x = input.TEMP->data[r][c];
                if (pcr::isMV(x) || !std::isfinite(x)) continue;
                tmin = std::min(tmin, (double)x);
                tmax = std::max(tmax, (double)x);
                tsum += x;
                ++tn;
            }
        }
        if (tn > 0) FF::coutI << "[FastHeat] Forecast 2 m temperature: min " << tmin << ", mean " << tsum / tn << ", max " << tmax << " C" << std::endl;
    }
    if (wind_v10 >= 0.0) FF::coutI << "[FastHeat] Forecast 10 m wind speed (domain mean): " << wind_v10 << " m/s" << std::endl;
    return 0;
}

inline int FHInputPrepare(ArgParser &parser, FHInputs &input)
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
    // 1. Parse autohazard, autoscenario, and climate options
    // -------------------------------------------------------------------------
    bool has_clim_scenario = false;
    std::string auto_climate_scenario = "";
    std::string auto_climate_period = "2080";
    std::string auto_climate_quantile = "50";

    if (parser.IsArgSet("autohazard"))
    {
        // -autohazard <ulx> <uly> <brx> <bry> <processes> <return_period> <resolution>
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
        if (ParseHeatClimateOptionString(proc, auto_climate_scenario, auto_climate_period, auto_climate_quantile))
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
        if (ParseHeatClimateOptionString(scen_arg, auto_climate_scenario, auto_climate_period, auto_climate_quantile))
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
        if (ParseHeatClimateOptionString(clim_arg, auto_climate_scenario, auto_climate_period, auto_climate_quantile))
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

            // Warp demfill to match the model domain (DEM)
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
            else
            {
                FF::coutI << "Warning: demfill raster does not overlap with the model domain or contains only missing values." << std::endl;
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

    // Fill any non-normal cells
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
                else
                {
                    FF_INFO("Land polygons dataset contained no features in domain.");
                }
                delete data_land;
            }
            else
            {
                FF_INFO("Could not download land polygons data.");
            }
        }
    }

    // -------------------------------------------------------------------------
    // 3. Domain Center Coordinates & Peak Summer Date
    // -------------------------------------------------------------------------
    LSMVector2 center = input.DEM->GetPixelLngLat(input.DEM->nrRows() / 2, input.DEM->nrCols() / 2);
    input.longitude = center.x;
    input.latitude = center.y;

    FF::coutI << "Estimated domain center: lat = " << input.latitude << ", lon = " << input.longitude << std::endl;

    // Peak summer day:
    // Northern Hemisphere: July 15 (month 7)
    // Southern Hemisphere: January 15 (month 1)
    input.year = 2026;
    input.month = (input.latitude >= 0.0) ? 7 : 1;
    input.day = 15;
    input.hour_local = 15.0; // 15:00 Local Daylight Time

    // Convert local solar / daylight time to UTC hour:
    // Local Time ~ UTC + (longitude / 15.0) + (is_daylight ? 1.0 : 0.0)
    double utcHr = input.hour_local - (input.longitude / 15.0) - 1.0;
    while (utcHr < 0.0) utcHr += 24.0;
    while (utcHr >= 24.0) utcHr -= 24.0;
    input.hour_utc = utcHr;

    // Calculate astronomical daylight hours
    double daylight = Solar::daylightHours(input.latitude, input.year, input.month, input.day);
    FF::coutI << "Astronomical daylight hours for peak summer day (" << input.year << "-" << input.month << "-" << input.day
              << "): " << daylight << " hours" << std::endl;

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

    if (parser.IsArgSet("d_lu") || parser.IsArgSet("autohazard"))
    {
        FF::coutI << "Downloading Land Use and Canopy Height datasets..." << std::endl;
        std::vector<GeoMapf*> bands_lu = GetAndWarpRTMap(input.DEM.get(), "lu", {12, 11, 10, 9, 8, 7, 6}, input.ff_input_token, "nearest", false, 1e-30, customurl, true);
        std::vector<GeoMapf*> bands_ch = GetAndWarpRTMap(input.DEM.get(), "lu_ch", {9,10,12,13}, input.ff_input_token, "bicubic", false, 1e-30, customurl, false);

        if (!bands_lu.empty() && bands_lu[0])
        {
            input.LU = std::shared_ptr<GeoMapf>(bands_lu[0]);
            bands_lu[0] = nullptr;
        }
        Safe_Delete_MapVector(bands_lu);

        if (!bands_ch.empty() && bands_ch[0])
        {
            if(FFDebug()) writeRaster(*bands_ch[0],FFRunPath("ch_test.tif"));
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

                        // Differentiate grass/crops from shrubs and trees:
                        // Global canopy height models (ETH/GEDI) contain sub-canopy noise (0.5m - 2.5m)
                        // over open meadows, lawns, golf courses, pastures, crops, or water bodies.
                        if (lu_raw && !pcr::isMV(lu_raw->data[r][c]))
                        {
                            int luClass = static_cast<int>(lu_raw->data[r][c]);
                            // Grassland (30), cropland (40, 90):
                            // require height >= 3.0m to qualify as an isolated tree; otherwise treat as grass
                            if (luClass == 30 || luClass == 40 || luClass == 90)
                            {
                                if (chVal < 3.0f)
                                {
                                    input.CH->data[r][c] = 0.0f; // Grass plot, not trees!
                                }
                            }
                            else if (luClass == 80 || luClass == 60) // Water, bare ground
                            {
                                if (chVal < 2.0f)
                                {
                                    input.CH->data[r][c] = 0.0f;
                                }
                            }
                            else if (luClass == 20) // Shrubland
                            {
                                if (chVal < 1.0f)
                                {
                                    input.CH->data[r][c] = 2.0f;
                                }
                            }
                        }
                        else
                        {
                            // If no land use map, suppress any low sub-canopy noise < 1.5m
                            if (chVal < 1.5f)
                            {
                                input.CH->data[r][c] = 0.0f;
                            }
                        }
                    }
                }
            }
        }
        else
        {
            FF::coutI << "Estimate canopy height from land use data" << std::endl;
            auto ch_combined = input.DEM->GetCopySP0();
            GeoMapf* lu_raw = input.LU ? input.LU.get() : nullptr;

            for (int r = 0; r < ch_combined->nrRows(); ++r)
            {
                for (int c = 0; c < ch_combined->nrCols(); ++c)
                {
                    float vegH = 0.0f;
                    // If CH was not downloaded, estimate from land use classification
                    if (lu_raw && !pcr::isMV(lu_raw->data[r][c]))
                    {
                        int luClass = static_cast<int>(lu_raw->data[r][c]);
                        if (luClass == 10 || luClass == 95) // Tree cover or mangroves
                        {
                            vegH = 12.0f;
                        }
                        else if (luClass == 20) // Shrubland
                        {
                            vegH = 2.0f;
                        }
                    }

                    ch_combined->data[r][c] = vegH;
                }
            }

            input.CH = ch_combined;
        }
    }

    if (!input.CH)
    {
        input.CH = input.DEM->GetCopySP0();
    }
    // Note: Spatial buffering via WindowAverage is applied to input.CH in Section 5c
    // (after adaptations) to ensure all vegetation (base and adapted) receives spatial buffering.

    if (!input.LU)
    {
        input.LU = input.DEM->GetCopySP(50.0f); // Default urban/built-up
    }

    // -------------------------------------------------------------------------
    // 5b. Surface Albedo (-albedo <geotiff/value>)
    // -------------------------------------------------------------------------
    if (parser.IsArgSet("albedo"))
    {
        std::string aStr = parser.GetValue("albedo", 0);
        try
        {
            double aVal = std::stod(aStr);
            input.ALBEDO = input.DEM->GetCopySP(static_cast<float>(std::clamp(aVal, 0.0, 1.0)));
        }
        catch (...)
        {
            input.ALBEDO = LoadFFInputMap(aStr);
        }
    }

    // -------------------------------------------------------------------------
    // 5c. Adaptations support (-adaptations <geojson/shapefile>)
    // Supports canopy height (ch, canopyheight, ch_add), building height (bh, bh_add),
    // elevation (elev, elev_add), albedo (albedo), land use (lu, landuse), and altered surface modeling
    // (surface: "grass", "concrete", "water", "asphalt", "trees", etc.)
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

        ShapeFile * s = GetShapeFileFromFileURLorData(data_or_url);
        if (s == nullptr)
        {
            return -1;
        }
        FF::coutI << "Adaptation input with " << s->GetShapeCount() << " shapes." << std::endl;

        if (s->GetShapeCount() == 0)
        {
            FF::coutE << "No features found in GeoJSON file for adaptation, perhaps invalid formatting (continuing simulation)" << std::endl;
        }
        {
            // 1. Elevation modifications (elev, elevation, elev_add)
            if (input.DEM)
            {
                auto items_elev = GetValidFeaturesWithAttribute(s, "elev");
                if (items_elev->GetFeatureCount() == 0) items_elev = GetValidFeaturesWithAttribute(s, "elevation");
                if (items_elev->GetFeatureCount() > 0)
                {
                    FF::coutI << "[FastHeat] Applying " << items_elev->GetFeatureCount() << " elevation adaptation features." << std::endl;
                    std::string att = items_elev->GetLayer(0)->GetAttributeIndex("elev") >= 0 ? "elev" : "elevation";
                    Rasterize(input.DEM.get(), items_elev.get(), att, false, 0.0, false, false, false);
                }

                auto items_elev_add = GetValidFeaturesWithAttribute(s, "elev_add", true);
                if (items_elev_add->GetFeatureCount() == 0) items_elev_add = GetValidFeaturesWithAttribute(s, "elevation_add", true);
                if (items_elev_add->GetFeatureCount() > 0)
                {
                    FF::coutI << "[FastHeat] Applying " << items_elev_add->GetFeatureCount() << " additive elevation adaptation features." << std::endl;
                    std::string att = items_elev_add->GetLayer(0)->GetAttributeIndex("elev_add") >= 0 ? "elev_add" : "elevation_add";
                    Rasterize(input.DEM.get(), items_elev_add.get(), att, false, 0.0, false, false, true);
                }
            }

            // 2. Building height modifications (bh, buildingheight, bh_add)
            if (input.BH)
            {
                auto items_bh = GetValidFeaturesWithAttribute(s, "bh");
                if (items_bh->GetFeatureCount() == 0) items_bh = GetValidFeaturesWithAttribute(s, "buildingheight");
                if (items_bh->GetFeatureCount() > 0)
                {
                    FF::coutI << "[FastHeat] Applying " << items_bh->GetFeatureCount() << " building height adaptation features." << std::endl;
                    std::string att = items_bh->GetLayer(0)->GetAttributeIndex("bh") >= 0 ? "bh" : "buildingheight";
                    Rasterize(input.BH.get(), items_bh.get(), att, false, 0.0, false, false, false);
                }

                auto items_bh_add = GetValidFeaturesWithAttribute(s, "bh_add", true);
                if (items_bh_add->GetFeatureCount() == 0) items_bh_add = GetValidFeaturesWithAttribute(s, "buildingheight_add", true);
                if (items_bh_add->GetFeatureCount() > 0)
                {
                    FF::coutI << "[FastHeat] Applying " << items_bh_add->GetFeatureCount() << " additive building height adaptation features." << std::endl;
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
                    FF::coutI << "[FastHeat] Applying " << items_ch->GetFeatureCount() << " canopy height adaptation features." << std::endl;
                    std::string att = items_ch->GetLayer(0)->GetAttributeIndex("ch") >= 0 ? "ch" : "canopyheight";
                    Rasterize(input.CH.get(), items_ch.get(), att, false, 0.0, false, false, false);
                }

                auto items_ch_add = GetValidFeaturesWithAttribute(s, "ch_add", true);
                if (items_ch_add->GetFeatureCount() == 0) items_ch_add = GetValidFeaturesWithAttribute(s, "canopyheight_add", true);
                if (items_ch_add->GetFeatureCount() > 0)
                {
                    FF::coutI << "[FastHeat] Applying " << items_ch_add->GetFeatureCount() << " additive canopy height adaptation features." << std::endl;
                    std::string att = items_ch_add->GetLayer(0)->GetAttributeIndex("ch_add") >= 0 ? "ch_add" : "canopyheight_add";
                    Rasterize(input.CH.get(), items_ch_add.get(), att, false, 0.0, false, false, true);
                }
            }

            // 4. Surface Albedo modifications (albedo)
            auto items_albedo = GetValidFeaturesWithAttribute(s, "albedo");
            if (items_albedo->GetFeatureCount() > 0)
            {
                FF::coutI << "[FastHeat] Applying " << items_albedo->GetFeatureCount() << " albedo adaptation features." << std::endl;
                if (!input.ALBEDO) input.ALBEDO = input.DEM->GetCopySP0();
                Rasterize(input.ALBEDO.get(), items_albedo.get(), "albedo", false, 0.0f, false, false, false);
            }

            // 5. Numeric Land Use modifications (lu, landuse)
            if (input.LU)
            {
                auto items_lu = GetValidFeaturesWithAttribute(s, "lu");
                if (items_lu->GetFeatureCount() == 0) items_lu = GetValidFeaturesWithAttribute(s, "landuse");
                if (items_lu->GetFeatureCount() > 0)
                {
                    FF::coutI << "[FastHeat] Applying " << items_lu->GetFeatureCount() << " land use class adaptation features." << std::endl;
                    std::string att = items_lu->GetLayer(0)->GetAttributeIndex("lu") >= 0 ? "lu" : "landuse";
                    Rasterize(input.LU.get(), items_lu.get(), att, false, 0.0, false, false, false);
                }
            }

            // 6. Altered surface modeling (string attribute "surface")
            bool has_surface_attr = false;
            for (int l = 0; l < s->GetLayerCount(); ++l)
            {
                if (s->GetLayer(l)->GetAttributeIndex("surface") >= 0)
                {
                    has_surface_attr = true;
                    break;
                }
            }

            if (has_surface_attr && input.LU)
            {
                struct SurfaceRule
                {
                    std::vector<std::string> keywords;
                    float luClass;
                    float defaultCH;
                    std::string label;
                };

                const std::vector<SurfaceRule> rules = {
                    {{"water", "lake", "river", "pond", "pool", "wetland"}, 80.0f, 0.0f, "water"},
                    {{"grass", "lawn", "meadow", "park", "green", "crop", "agriculture"}, 30.0f, 0.0f, "grass"},
                    {{"shrub", "shrubs", "bush", "brush"}, 20.0f, 2.0f, "shrubs"},
                    {{"tree", "trees", "forest", "wood", "woodland", "canopy", "afforestation"}, 10.0f, 12.0f, "trees"},
                    {{"concrete", "light_pavement", "cool_pavement", "white_roof", "sidewalk", "patio", "building"}, 50.0f, 0.0f, "concrete"},
                    {{"asphalt", "dark_pavement", "road", "street", "tarmac", "blacktop", "parking"}, 60.0f, 0.0f, "asphalt"}
                };

                for (const auto& rule : rules)
                {
                    ShapeFile * s_sub = new ShapeFile();
                    s_sub->SetProjection(s->GetProjection());
                    ShapeLayer * l_sub = new ShapeLayer();
                    s_sub->AddLayer(l_sub);

                    for (int i = 0; i < s->GetLayerCount(); ++i)
                    {
                        ShapeLayer * lay = s->GetLayer(i);
                        int ati = lay->GetAttributeIndex("surface");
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

                    if (l_sub->GetFeatureCount() > 0)
                    {
                        FF::coutI << "[FastHeat] Burning " << l_sub->GetFeatureCount()
                                  << " altered surface features (" << rule.label << " -> LU " << rule.luClass << ")." << std::endl;
                        Rasterize(input.LU.get(), s_sub, "", true, rule.luClass, false, false, false);
                        if (input.CH)
                        {
                            if (rule.defaultCH > 0.0f)
                            {
                                Rasterize(input.CH.get(), s_sub, "", true, rule.defaultCH, false, false, false);
                            }
                            else if (rule.defaultCH == 0.0f && (rule.luClass == 80.0f || rule.luClass == 50.0f || rule.luClass == 60.0f))
                            {
                                Rasterize(input.CH.get(), s_sub, "", true, 0.0f, false, false, false);
                            }
                        }
                    }

                    delete s_sub;
                }
            }

            delete s;
        }
    }

    if (parser.IsArgSet("barriers"))
    {
        std::string data_or_url = parser.GetValue("barriers", 0);
        FF::coutI << "Barriers input: " << std::endl;
        try
        {
            FF::coutI << ReadFileToString(data_or_url) << std::endl;
        }
        catch (...)
        {
            FF::coutI << "could not open file " << std::endl;
        }
        ShapeFile * s = GetShapeFileFromFileURLorData(data_or_url);
        if (s != nullptr)
        {
            FF::coutI << "Barriers input with " << s->GetShapeCount() << " shapes." << std::endl;
            if (s->GetShapeCount() == 0)
            {
                FF::coutE << "No features found in GeoJSON file for barriers, perhaps invalid formatting (continuing simulation)" << std::endl;
            }

            bool has_height = false;
            for (int l = 0; l < s->GetLayerCount(); ++l) {
                if (s->GetLayer(l)->GetAttributeIndex("height") >= 0) {
                    has_height = true;
                    break;
                }
            }

            if (has_height) {
                Rasterize(input.DEM.get(), s, "height", false, 0.0, false, false, true);
                if (input.BH)
                {
                    Rasterize(input.BH.get(), s, "height", false, 0.0, false, false, true);
                }
            } else {
                Rasterize(input.DEM.get(), s, "", true, 3.0f, false, false, true);
                if (input.BH)
                {
                    Rasterize(input.BH.get(), s, "", true, 3.0f, false, false, true);
                }
            }
            delete s;
        }
        else
        {
            FF::coutE << "[FastHeat] Failed to parse barriers file or URL: " << data_or_url << std::endl;
        }
    }

    // -------------------------------------------------------------------------
    // 5c. Canopy Height Spatial Buffering (Dual-Window Smoothing)
    // Smooths out blocky pixel staircase artifacts by taking the maximum of a
    // small-window local blur (which removes jagged raster cell steps while
    // preserving peaks) and a wider-window spatial buffer (crown spread).
    // Differentiates between shrubs (compact buffer) and mature trees (broad crown).
    // -------------------------------------------------------------------------
    if (input.CH)
    {
        bool hasVegetation = false;
        for (int r = 0; r < input.CH->nrRows(); ++r)
        {
            for (int c = 0; c < input.CH->nrCols(); ++c)
            {
                if (!pcr::isMV(input.CH->data[r][c]) && input.CH->data[r][c] >= 1.5f)
                {
                    hasVegetation = true;
                    break;
                }
            }
            if (hasVegetation) break;
        }

        if (hasVegetation)
        {
            float dx = static_cast<float>(std::abs(input.CH->cellSizeX()));
            if (dx <= 0.0f)
            {
                dx = 1.0f;
            }

            // Small window (~2-3 cells or 8m): rounds off square pixel steps into organic crown tops
            float smallWindow = std::max(2.5f * dx, 8.0f);
            // Wide window (~7 cells or 35m): provides lateral spatial crown spread for mature trees
            float wideWindow = std::max(7.0f * dx, 35.0f);

            FF::coutI << "[FastHeat] Applying dual-window spatial smoothing to canopy height (small = "
                      << smallWindow << " m, wide = " << wideWindow << " m, dx = " << dx << " m)..." << std::endl;

            // Separate tree canopy (>= 4.0m) from low shrubs (1.5m <= H < 4.0m) so shrubs do not
            // balloon out over a 35m radius into open lawns or streets.
            auto ch_trees = input.CH->GetCopySP0();
            auto ch_shrubs = input.CH->GetCopySP0();

            for (int r = 0; r < input.CH->nrRows(); ++r)
            {
                for (int c = 0; c < input.CH->nrCols(); ++c)
                {
                    float v = input.CH->data[r][c];
                    if (!pcr::isMV(v))
                    {
                        if (v >= 4.0f)
                        {
                            ch_trees->data[r][c] = v;
                        }
                        else if (v >= 1.5f)
                        {
                            ch_shrubs->data[r][c] = v;
                        }
                    }
                }
            }

            GeoMapf* trees_small = WindowAverage(ch_trees.get(), smallWindow, dx);
            GeoMapf* trees_wide = WindowAverage(ch_trees.get(), wideWindow, dx);
            GeoMapf* shrubs_small = WindowAverage(ch_shrubs.get(), smallWindow, dx);

            for (int r = 0; r < input.CH->nrRows(); ++r)
            {
                for (int c = 0; c < input.CH->nrCols(); ++c)
                {
                    if (pcr::isMV(input.CH->data[r][c]))
                    {
                        continue;
                    }

                    float t_small = (trees_small && !pcr::isMV(trees_small->data[r][c])) ? trees_small->data[r][c] : 0.0f;
                    float t_wide  = (trees_wide && !pcr::isMV(trees_wide->data[r][c]))   ? trees_wide->data[r][c]  : 0.0f;
                    float s_small = (shrubs_small && !pcr::isMV(shrubs_small->data[r][c])) ? shrubs_small->data[r][c] : 0.0f;

                    // Combine smooth small blur and wide blur for trees:
                    // This eliminates the blocky raw pixel steps while retaining peak canopy heights!
                    float treeSmooth = std::max(t_small, t_wide);
                    // Shrubs only receive compact small-window smoothing to prevent artificial 35m spreading
                    float shrubSmooth = s_small;

                    float combinedSmooth = std::max(treeSmooth, shrubSmooth);

                    // Cut off very low blur tail (< 0.75m) to avoid creating false fuzzy vegetation halos over open grass/pavement
                    if (combinedSmooth < 0.75f)
                    {
                        combinedSmooth = 0.0f;
                    }

                    input.CH->data[r][c] = combinedSmooth;
                }
            }

            if (trees_small) delete trees_small;
            if (trees_wide) delete trees_wide;
            if (shrubs_small) delete shrubs_small;
        }
    }

    // -------------------------------------------------------------------------
    // 6. Ambient Temperature (TEMP)
    // -------------------------------------------------------------------------
    double forecast_wind_v10 = -1.0;
    if (!parser.IsArgSet("temp") && parser.IsArgSet("forecast"))
    {
        if (FHPrepForecast(parser, input, customurl, forecast_wind_v10) != 0) return -1;
    }
    else if (parser.IsArgSet("temp"))
    {
        std::string tempStr = parser.GetValue("temp", 0);
        try
        {
            double tempVal = std::stod(tempStr);
            input.TEMP = input.DEM->GetCopySP(static_cast<float>(tempVal));
            FF::coutI << "Using specified ambient temperature: " << tempVal << " C" << std::endl;
        }
        catch (...)
        {
            input.TEMP = LoadFFInputMap(tempStr);
            if (!input.TEMP)
            {
                FF::coutE << "Error loading temperature raster: " << tempStr << std::endl;
                return -1;
            }
            FF::coutI << "Loaded temperature raster from " << tempStr << std::endl;
        }
    }
    else if (parser.IsArgSet("gev_mu") && parser.IsArgSet("gev_sigma") && parser.IsArgSet("gev_xi"))
    {
        std::string mu_path = parser.GetValue("gev_mu", 0);
        std::string sigma_path = parser.GetValue("gev_sigma", 0);
        std::string xi_path = parser.GetValue("gev_xi", 0);

        std::shared_ptr<GeoMapf> m_mu = LoadFFInputMap(mu_path);
        std::shared_ptr<GeoMapf> m_sigma = LoadFFInputMap(sigma_path);
        std::shared_ptr<GeoMapf> m_xi = LoadFFInputMap(xi_path);

        if (m_mu && m_sigma && m_xi)
        {
            FF::coutI << "[FastHeat] Computing return period temperature from local GEV parameter rasters..." << std::endl;
            std::unique_ptr<GeoMapf> m_temp_c(m_mu->GetCopy());
            double Tr = std::max(1.0001, input.return_period);
            double p = 1.0 - (1.0 / Tr);
            double y = -std::log(p);

            for (int r = 0; r < m_temp_c->nrRows(); ++r)
            {
                for (int c = 0; c < m_temp_c->nrCols(); ++c)
                {
                    float mu = m_mu->data[r][c];
                    float sigma = m_sigma->data[r][c];
                    float xi = m_xi->data[r][c];

                    if (pcr::isMV(mu) || pcr::isMV(sigma) || pcr::isMV(xi) ||
                        mu <= -9000.0f || sigma <= -9000.0f || xi <= -9000.0f ||
                        !std::isfinite(mu) || !std::isfinite(sigma) || !std::isfinite(xi) ||
                        sigma <= 0.0f)
                    {
                        pcr::setMV(m_temp_c->data[r][c]);
                    }
                    else
                    {
                        double t_celsius = 0.0;
                        if (std::abs(xi) > 1e-5f)
                        {
                            t_celsius = static_cast<double>(mu) + (static_cast<double>(sigma) / static_cast<double>(xi)) * (std::pow(y, -static_cast<double>(xi)) - 1.0);
                        }
                        else
                        {
                            t_celsius = static_cast<double>(mu) - static_cast<double>(sigma) * std::log(y);
                        }

                        // ERA5-Land COG TIFF data is in Celsius (guard against legacy Kelvin rasters > 100 K)
                        if (t_celsius > 100.0)
                        {
                            t_celsius -= 273.15;
                        }

                        m_temp_c->data[r][c] = static_cast<float>(t_celsius);
                    }
                }
            }
            MapDataFill(m_temp_c.get(), std::max(m_temp_c->nrRows(), m_temp_c->nrCols()), 10, false);
            input.TEMP = std::shared_ptr<GeoMapf>(RasterWarpGetCopy(input.DEM.get(), m_temp_c.get(), "bilinear"));
            input.temp_from_reanalysis = true;
            if (input.TEMP)
            {
                MapDataFill(input.TEMP.get(), std::max(input.TEMP->nrRows(), input.TEMP->nrCols()), 10, false);
            }
        }
    }
    else
    {
        // Fetch ERA5-Land GEV extreme temperatures using COG TIFF code
        input.TEMP = FetchERA5LGEVTemperature(input.DEM, input.return_period, input.ff_input_token, customurl);
        input.temp_from_reanalysis = true;

        if (!input.TEMP)
        {
            // Placeholder GEV temperature estimation for return period as fallback
            double placeholderT = FastHeatModel::placeholderGEVTemperature(input.latitude, input.return_period);
            FF::coutI << "[FastHeat] Using baseline placeholder temperature for " << input.return_period
                      << "-year return period: " << placeholderT << " C (can be overridden with -temp)" << std::endl;
            input.TEMP = input.DEM->GetCopySP(static_cast<float>(placeholderT));
        }
    }

    // Log the extreme temperatures within the model domain for the requested return period
    LogDomainTemperatureStats(input.TEMP, input.return_period);

    // Apply climate scenario adjustment if detected
    if (has_clim_scenario)
    {
        FF::coutI << "=================================================================" << std::endl;
        FF::coutI << "[FastHeat] Climate change scenario indicated: " << auto_climate_scenario
                  << " (period/target year: " << auto_climate_period << ", quantile: " << auto_climate_quantile << ")" << std::endl;

        std::shared_ptr<GeoMapf> dt_map = FetchTemperatureClimateDeltaMap(
            input.DEM,
            auto_climate_scenario,
            auto_climate_period,
            auto_climate_quantile,
            input.ff_input_token,
            customurl
        );

        if (dt_map)
        {
            input.delta_T_map = dt_map;
            for (int r = 0; r < input.TEMP->nrRows(); ++r)
            {
                for (int c = 0; c < input.TEMP->nrCols(); ++c)
                {
                    if (!pcr::isMV(input.TEMP->data[r][c]) && !pcr::isMV(dt_map->data[r][c]))
                    {
                        input.TEMP->data[r][c] += dt_map->data[r][c];
                    }
                }
            }
            FF::coutI << "[FastHeat] Successfully applied additive climate delta-T to ambient temperature." << std::endl;
        }
        else
        {
            FF::coutI << "[FastHeat] Warning: Could not retrieve climate delta-T map. Ambient temperature left unadjusted." << std::endl;
        }

        FF::coutI << "[FastHeat] Domain temperatures after climate adjustment:" << std::endl;
        LogDomainTemperatureStats(input.TEMP, input.return_period);
    }

    // -------------------------------------------------------------------------
    // 7. Relative Humidity (RH)
    // -------------------------------------------------------------------------
    if (parser.IsArgSet("rh"))
    {
        std::string rhStr = parser.GetValue("rh", 0);
        try
        {
            double rhVal = std::stod(rhStr);
            input.RH = input.DEM->GetCopySP(static_cast<float>(rhVal));
            FF::coutI << "Using specified relative humidity: " << rhVal << " %" << std::endl;
        }
        catch (...)
        {
            input.RH = LoadFFInputMap(rhStr);
            if (!input.RH)
            {
                FF::coutE << "Error loading relative humidity raster: " << rhStr << std::endl;
                return -1;
            }
            FF::coutI << "Loaded relative humidity raster from " << rhStr << std::endl;
        }
    }
    else
    {
        double condRH = FastHeatModel::conditionedSummerRH(input.latitude, input.longitude);
        FF::coutI << "Using conditioned summer afternoon relative humidity: " << condRH
                  << " % (can be overridden with -rh)" << std::endl;
        input.RH = input.DEM->GetCopySP(static_cast<float>(condRH));
    }

    // -------------------------------------------------------------------------
    // 8. Wind speed and Canopy Transmissivity
    // -------------------------------------------------------------------------
    if (parser.IsArgSet("wind"))
    {
        input.wind_speed_v10 = parser.GetValueD("wind", 0);
    }
    else if (forecast_wind_v10 >= 0.0)
    {
        input.wind_speed_v10 = forecast_wind_v10;
    }
    else
    {
        input.wind_speed_v10 = 1.8; // default v10 = 1.8 m/s
    }
    FF::coutI << "Reference 10m wind velocity: " << input.wind_speed_v10 << " m/s" << std::endl;

    if (parser.IsArgSet("canopytrans"))
    {
        input.canopy_transmissivity = static_cast<float>(parser.GetValueD("canopytrans", 0));
    }
    else
    {
        input.canopy_transmissivity = 0.1f; // default 10% transmissivity
    }
    FF::coutI << "Forest canopy direct beam transmissivity: " << input.canopy_transmissivity << std::endl;

    // -------------------------------------------------------------------------
    // 9. Extended physics options
    // -------------------------------------------------------------------------
    if (parser.IsArgSet("legacy"))
    {
        input.legacy = true;
        FF::coutI << "[FastHeat] Legacy mode: reproducing the original model behaviour." << std::endl;
    }
    if (parser.IsArgSet("wbgtthreshold"))
    {
        input.wbgt_threshold = parser.GetValueD("wbgtthreshold", 0);
    }
    if (parser.IsArgSet("lapserate"))
    {
        input.lapse_rate_k_per_km = std::max(0.0, parser.GetValueD("lapserate", 0));
    }
    else
    {
        // Coarse (~9 km) reanalysis temperature is downscaled over the DEM; explicit -temp input is used as given
        input.lapse_rate_k_per_km = input.temp_from_reanalysis ? 6.5 : 0.0;
    }
    if (!input.legacy && input.lapse_rate_k_per_km > 0.0)
    {
        FF::coutI << "[FastHeat] Temperature elevation downscaling: " << input.lapse_rate_k_per_km
                  << " K/km relative to the domain mean elevation." << std::endl;
    }

    return 0;
}

#endif // FHINPUTPREPARE_H
