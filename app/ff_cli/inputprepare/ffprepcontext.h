#ifndef FFPREPCONTEXT_H
#define FFPREPCONTEXT_H

#include <mutex>
#include <memory>
#include <string>
#include <vector>
#include <thread>
#include <algorithm>
#include <chrono>
#include <cstdio>
#include "../../../model/inputprepare/datasource.h"
#include "../../../model/inputprepare/preptasks.h"
#include "../../../model/inputprepare/inputhelpers.h"
#include "../../../model/inputprepare/demprepare.h"
#include "../../../model/inputprepare/reservoirprepare.h"
#include "../../../model/fastmodeldata/modeldatafetcher.h"
#include "../../../model/fastmodeldata/fastmodeldata.h"

/*
 * Flood model input preparation (LoadInputPrepareOutput)
 *
 * The preparation is a fixed sequence of steps (see ffpreppipeline.h), each a function that takes the context below. Steps
 * on the main thread return FF_PREP_CONTINUE, or the result of the whole preparation when it has to stop (for example -1
 * after an error). Some steps run in worker threads next to the main thread, they are started and joined at fixed points.
 * The context holds everything the steps share: the options, the model input, and the data that is passed between steps.
 */

//result of a step when the preparation continues
static const int FF_PREP_CONTINUE = 1073741824;

//culverts found by one worker thread
struct FFPrepCulverts
{
    std::vector<float> culvert_r1;
    std::vector<float> culvert_c1;
    std::vector<float> culvert_r2;
    std::vector<float> culvert_c2;
    std::vector<float> culvert_eff;
    std::vector<float> culvert_qmax;
};

struct FFPrepContext
{
    ArgParser &g_parser;
    FFInputs &g_input;

    std::mutex osm_mutex;                     //download of the OpenStreetMap data (data_globalosm)
    std::mutex dem_mutex;                     //g_input.DEM, while worker threads read it (FFPrepGetDEM)
    bool do_autosetup = false;
    std::string customurl;                    //-customurl, alternative data server

    float min_da_bcon = 0.25;                 //minimum drainage area of rivers for boundary conditions, relative to the domain area
    float ff_zl_ratio_globalrivers = 2.0;     //zoom level ratio for the global river data

    //user adaptations (-adaptations)
    std::shared_ptr<ShapeFile> items_elev;
    std::shared_ptr<ShapeFile> items_elev_add;
    std::shared_ptr<ShapeFile> items_bh;
    std::shared_ptr<ShapeFile> items_bh_add;
    std::shared_ptr<ShapeFile> items_ch;
    std::shared_ptr<ShapeFile> items_ch_add;
    std::shared_ptr<ShapeFile> items_man;
    std::shared_ptr<ShapeFile> items_man_add;
    std::shared_ptr<ShapeFile> items_ksat;
    std::shared_ptr<ShapeFile> items_ksat_add;
    std::shared_ptr<ShapeFile> items_rain;
    std::shared_ptr<ShapeFile> items_rain_add;

    //vector data used by more than one step (deleted in FFPrepFinalize)
    ShapeFile* data_globalriver = nullptr;
    ShapeFile* data_globalriver_osm = nullptr;
    ShapeFile* data_globalosm = nullptr;
    ShapeFile* osm_water_layer = nullptr;     //from FFPrepWorkerOSMWaterDownload to FFPrepOSMWater

    //land use, soil and soil moisture downloads (FFPrepCollectFetchers)
    std::shared_ptr<ModelDataFetcher<FastModelLandUseData>> lu_fetcher;
    std::shared_ptr<ModelDataFetcher<FastModelSoilData>> soil_fetcher;
    std::shared_ptr<ModelDataFetcher<GeoMapf>> sm_fetcher;

    bool rain_worker_error = false;           //set by the rainfall thread when the rainfall input failed
    bool ds_5_set = false;                    //g_input.ds_5 comes from the design storm (-designstorm)
    double dem_relief_m = -1.0;               //relief of the domain (95th - 2nd percentile of the elevation), for the
                                              //time of concentration of the critical storm duration (FFPrepDomainRelief)

    double dx = 0.0;                          //cell size (m) of the model grid, set by FFPrepCellSize
    double dx_hr = 0.0;                       //cell size (m) of the refined grid
    float value_manning = 0.07;

    FFPrepCulverts culverts_auto;             //-d_culverts (FFPrepMergeCulverts)
    FFPrepCulverts culverts_user;             //-culverts
    FFReservoirList reservoirs_auto;          //-d_reservoir (FFPrepMergeReservoirs)
    FFReservoirList reservoirs_user;          //-reservoirs

    //threads are declared last, so they are finished first when the context is destroyed
    BS::thread_pool pool;
    FFTaskGroup workers;

    inline FFPrepContext(ArgParser &parser, FFInputs &input) : g_parser(parser), g_input(input), pool(std::max<unsigned int>(1, std::thread::hardware_concurrency() - 1))
    {
    }
};

//the elevation model, for worker threads while the main thread can replace it
inline std::shared_ptr<GeoMapf> FFPrepGetDEM(FFPrepContext &ctx)
{
    std::lock_guard<std::mutex> lock(ctx.dem_mutex);
    return ctx.g_input.DEM;
}

//replace the elevation model while worker threads can read it
inline void FFPrepSetDEM(FFPrepContext &ctx, std::shared_ptr<GeoMapf> dem)
{
    std::lock_guard<std::mutex> lock(ctx.dem_mutex);
    ctx.g_input.DEM = dem;
}

// --- timing ---------------------------------------------------------------------------------------------------------
// the time of a step of the preparation in the log (only steps of half a second or more: where the time goes)
struct FFPrepStepTimer
{
    std::string name;
    std::chrono::steady_clock::time_point t0 = std::chrono::steady_clock::now();
    explicit FFPrepStepTimer(std::string n) : name(std::move(n)) {}
    ~FFPrepStepTimer()
    {
        double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        if(s >= 0.5)
        {
            char b[64];
            std::snprintf(b,sizeof(b),"%.1f s",s);
            FF_INFO("Preparation: " + name + " " + b);
        }
    }
};

// --- vector tiles of water and rivers ---------------------------------------------------------------------------------
// The zoom level of these datasets follows the grid they are used on (FFVectorZoomForCell: coordinates finer than a
// cell, one level finer for safety), not the zoom of roads and buildings. A download and its prefetch take their levels
// from the same function here, so they are the same request and the prefetched data is used.

inline const std::string FF_URL_RIVERS = "https://pmtiles.fastflood.workers.dev/rivers_v3.pmtiles/{z}/{x}/{y}.mvt";
inline const std::string FF_URL_WATERWAYS = "https://pmtiles.fastflood.workers.dev/waterways_z12_15.pmtiles/{z}/{x}/{y}.mvt";
inline const std::string FF_URL_OSM = "https://pmtiles.fastflood.workers.dev/osm_20240318.pmtiles/{z}/{x}/{y}.mvt";
inline const std::string FF_URL_LAND = "https://pmtiles.fastflood.workers.dev/land_polygons.pmtiles/{z}/{x}/{y}.mvt";

//the global rivers (rivers_v3) on a grid
inline std::vector<int> FFRiverLevels(GeoMapf * grid)
{
    return FFVectorLevelsForGrid(grid,{6,7,8,9,10,11,12});
}

//the OpenStreetMap waterways (lines) on a grid
inline std::vector<int> FFWaterwayLevels(GeoMapf * grid)
{
    return FFVectorLevelsForGrid(grid,{10,11,12,13,14,15});
}

//the land polygons (coast) on a grid
inline std::vector<int> FFLandLevels(GeoMapf * grid)
{
    return FFVectorLevelsForGrid(grid,{6,7,8,9,10,11,12});
}

//the OpenStreetMap data is needed at zoom 15 (roads, buildings, culverts, storm drains, export); otherwise only its
//water areas are used, which are complete at lower zoom levels
inline bool FFPrepNeedsFullOSM(ArgParser &g_parser)
{
    return g_parser.IsArgSet("d_culverts") || g_parser.IsArgSet("d_swd") || g_parser.IsArgSet("osmout");
}

//the zoom of the OpenStreetMap water areas: for the finest grid they are burnt into (the elevation, or its refinement)
inline std::vector<int> FFPrepOSMWaterLevels(FFPrepContext &ctx)
{
    double cell = 1e30;
    for(GeoMapf * m : {ctx.g_input.DEM.get(),ctx.g_input.DEMREFINE.get()})
    {
        if(m != nullptr)
        {
            double c = m->CellSizeXApproximateMeters();
            if(c > 0.0 && c < cell) cell = c;
        }
    }
    return {FFVectorZoomForCell(cell < 1e29? cell : 0.0,{7,8,9,10,11,12,13,14,15})};
}

#endif // FFPREPCONTEXT_H
