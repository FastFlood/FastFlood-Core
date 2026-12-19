#ifndef FFPREPPIPELINE_H
#define FFPREPPIPELINE_H

#include "ffprepcontext.h"
#include "ffprepauto.h"
#include "ffprepoptions.h"
#include "ffprepdem.h"
#include "ffpreprain.h"
#include "ffprepbcond.h"
#include "ffprepobs.h"
#include "ffprepsurface.h"
#include "ffprepstructures.h"
#include "ffprepchannels.h"
#include "ffprepfinalize.h"
#include "ffprepwave.h"

/*
 * @brief
 * Prepare all flood model input from the options: download and process the data, and set g_input.
 * Returns 0 when the model can run, otherwise an error code (-1, or 1 for invalid climate options).
 *
 * The steps run in the order below. Worker threads run next to the main thread between the points where they are joined.
 * Downloads of the same data are shared within the preparation (FFDataSessionScope), and some downloads that a later
 * step needs are started in advance (FFPrefetch...), so they run while other steps are done.
 */
//a step of the preparation: run, timed (FFPrepStepTimer), stop when it does not continue
#define FF_PREP_STEP(step) { FFPrepStepTimer timer_(#step); if((res = step(ctx)) != FF_PREP_CONTINUE) return res; }

inline int LoadInputPrepareOutput(ArgParser &g_parser,FFInputs &g_input)
{
    FFPrepStepTimer total_timer("in total");
    FFDataSessionScope data_session;
    FFPrepContext ctx(g_parser,g_input);

    //first check for automated setup
    ctx.do_autosetup = g_parser.IsArgSet("autosetup");
    if(g_parser.IsArgSet("customurl"))
    {
        ctx.customurl = g_parser.GetValue("customurl",0);
    }
    std::string &customurl = ctx.customurl;

    int res = FF_PREP_CONTINUE;

    //automatic setups, they set the options for the steps below
    FF_PREP_STEP(FFPrepAutoHazard);
    FF_PREP_STEP(FFPrepAutoForecast);
    FF_PREP_STEP(FFPrepAutoDem);

    FF_PREP_STEP(FFPrepModelOptions);

    //elevation model
    FF_PREP_STEP(FFPrepDownloadDEM);
    if(g_input.DEM)
    {
        //downloads for later elevation model steps, on the same area
        if(g_parser.IsArgSet("dfdtm"))
        {
            FFPrefetchRTMap(g_input.DEM,"lu_bh",{10,9},g_input.ff_input_token,"bicubic",false, 1e-30, customurl,false);
            FFPrefetchRTMap(g_input.DEM,"lu_ch",{10},g_input.ff_input_token,"bicubic",false, 1e-30, customurl,false);
        }
        if (g_parser.IsArgSet("burncoast"))
        {
            FFPrefetchPMTiles(g_input.DEM,FF_URL_LAND,FFLandLevels(g_input.DEM.get()),g_input.ff_input_token, 1.0, 1.0);
        }
    }
    FF_PREP_STEP(FFPrepRiverSettings);
    FF_PREP_STEP(FFPrepAdaptations);
    FF_PREP_STEP(FFPrepDEMFilters);
    FF_PREP_STEP(FFPrepNationalDEM);
    FF_PREP_STEP(FFPrepDEMFill);
    FF_PREP_STEP(FFPrepFillGapsAndCoast);
    FF_PREP_STEP(FFPrepAutoRefine);
    FF_PREP_STEP(FFPrepDetailPolicy);
    if(g_input.ff_ret_WH && g_parser.IsArgSet("dfriver"))
    {
        //river data for the river filter, downloaded while the adaptations are applied
        FFPrefetchPMTiles(g_input.ff_ret_WH,FF_URL_RIVERS,FFRiverLevels(g_input.ff_ret_WH.get()),g_input.ff_input_token,1.25,ctx.ff_zl_ratio_globalrivers);
        if (g_parser.IsArgSet("osmchanshape") && g_input.ff_ret_WH->CellSizeXApproximateMeters() <= 85.0)
        {
            FFPrefetchPMTiles(g_input.ff_ret_WH,FF_URL_WATERWAYS,FFWaterwayLevels(g_input.ff_ret_WH.get()),g_input.ff_input_token,1.0,2.0);
        }
    }
    FF_PREP_STEP(FFPrepDEMShapes);
    FF_PREP_STEP(FFPrepRiverFilter);
    FF_PREP_STEP(FFPrepBathymetry);
    FF_PREP_STEP(FFPrepWaterwayMask);
    FF_PREP_STEP(FFPrepHydroCut);
    FF_PREP_STEP(FFPrepDomainCheck);

    //OpenStreetMap data, for water areas, culverts, storm drains or export
    // roads and buildings need zoom 15; only the water areas: the zoom of the grid, see FFPrepOSMWaterLevels
    if(FFPrepNeedsFullOSM(g_parser))
    {
        FFPrefetchPMTiles(g_input.DEM,FF_URL_OSM,{15},g_input.ff_input_token,1.0,1.0);
    }else if(g_parser.IsArgSet("osmwaterburn") || g_parser.IsArgSet("osmbathfilter"))
    {
        FFPrefetchPMTiles(g_input.DEM,FF_URL_OSM,FFPrepOSMWaterLevels(ctx),g_input.ff_input_token,1.0,1.0);
    }

    FF_PREP_STEP(FFPrepProtectionLevels);
    FF_PREP_STEP(FFPrepStartLandUseSoil);
    FF_PREP_STEP(FFPrepDomainRelief);
    FF_PREP_STEP(FFPrepRainOptions);

    //design rainfall statistics for the storm drain capacity (FFPrepDesignIntensityReference)
    if(FFPrepNeedsDesignIntensityReference(ctx))
    {
        FFPrefetchGlobalTiled("RPGEVNEW",40,g_input.ff_ret_WH,g_input.ff_input_token,1.0,customurl);
    }

    //first group of worker threads: climate exports, rainfall, ocean boundary (and below: boundary conditions, calibration, OpenStreetMap water)
    ctx.workers.Run([&ctx]() { FFPrepWorkerClimateOut(ctx); });
    ctx.workers.Run([&ctx]() { FFPrepWorkerRain(ctx); });
    ctx.workers.Run([&ctx]() { FFPrepWorkerOcean(ctx); });
    if(std::shared_ptr<FFWaveJob> wave_job = FFPrepWaveJob(ctx))
    {
        ctx.workers.Run([&ctx,wave_job]() { FFPrepWorkerWave(ctx,wave_job); });
    }

    FF_PREP_STEP(FFPrepAllocateResults);
    FF_PREP_STEP(FFPrepObservations);
    FF_PREP_STEP(FFPrepCellSize);
    FF_PREP_STEP(FFPrepNumerics);
    FF_PREP_STEP(FFPrepBarriers);
    FF_PREP_STEP(FFPrepChannelShapes);

    ctx.workers.Run([&ctx]() { FFPrepWorkerBoundary(ctx); });

    FF_PREP_STEP(FFPrepDefaultManning);

    ctx.workers.Run([&ctx]() { FFPrepWorkerCalibration(ctx); });

    FF_PREP_STEP(FFPrepStartSoilMoisture);
    FF_PREP_STEP(FFPrepWaterChecks);

    //tile map downloads of later steps (channels, calibration data), on the model grid
    if(g_parser.IsArgSet("channelout") || (g_parser.IsArgSet("channel") && (!g_input.nowater || g_parser.IsArgSet("chwout") || g_parser.IsArgSet("chhout"))))
    {
        FFPrefetchRTMap(g_input.ff_ret_WH,"climrainmonthavg",{6,7},g_input.ff_input_token,"nearest",true,1e-30,customurl);
    }
    if(g_parser.IsArgSet("precalib"))
    {
        FFPrefetchRTMap(g_input.ff_ret_WH,"calib_pre_1_20_inf",{6,7},g_input.ff_input_token,"bilinear",true,1e-30,customurl);
        FFPrefetchRTMap(g_input.ff_ret_WH,"calib_pre_1_20_man",{6,7},g_input.ff_input_token,"bilinear",true,1e-30,customurl);
    }
    if(g_parser.IsArgSet("d_obs_flood"))
    {
        FFPrefetchRTMap(g_input.ff_ret_WH,"calib_gswe",{10,11},g_input.ff_input_token,"nearest",true,1e-30,customurl);
    }

    bool do_osmwater = g_parser.IsArgSet("osmwaterburn") || g_parser.IsArgSet("osmbathfilter");
    if(do_osmwater)
    {
        ctx.workers.Run([&ctx]() { FFPrepWorkerOSMWaterDownload(ctx); });
    }

    { FFPrepStepTimer timer_("waiting for the worker threads"); ctx.workers.Join(); }
    if(ctx.rain_worker_error)
    {
        clear_maps();
        return -1;
    }

    //the waves of the wind enter at the coast, and raise the sea (after the sea level of the ocean thread)
    FF_PREP_STEP(FFPrepWaveBoundary);

    //the water areas change the elevation models, which the boundary condition thread reads, so they are applied after it
    if(do_osmwater)
    {
        FF_PREP_STEP(FFPrepOSMWater);
    }

    FF_PREP_STEP(FFPrepCollectFetchers);
    FF_PREP_STEP(FFPrepDesignIntensityReference);

    //second group of worker threads: multipliers, structures, catchments
    ctx.workers.Run([&ctx]() { FFPrepWorkerMultipliers(ctx); });

    FF_PREP_STEP(FFPrepRouting);
    FF_PREP_STEP(FFPrepBaseflow);

    if(g_parser.IsArgSet("d_culverts") ) {
        ctx.workers.Run([&ctx]() { FFPrepWorkerAutoCulverts(ctx); });
    }
    if(g_parser.IsArgSet("d_reservoir") ) {
        ctx.workers.Run([&ctx]() { FFPrepWorkerDownloadReservoirs(ctx); });
    }
    if(g_parser.IsArgSet("culverts") ) {
        ctx.workers.Run([&ctx]() { FFPrepWorkerCulverts(ctx); });
    }
    if(g_parser.IsArgSet("swd") || g_parser.IsArgSet("d_swd")  ) {
        ctx.workers.Run([&ctx]() { FFPrepWorkerStormDrains(ctx); });
    }
    if(g_parser.IsArgSet("reservoirs") ) {
        ctx.workers.Run([&ctx]() { FFPrepWorkerReservoirs(ctx); });
    }
    if(g_parser.IsArgSet("catchout") ) {
        ctx.workers.Run([&ctx]() { FFPrepWorkerCatchments(ctx); });
    }
    //later: -d_watermanagement (pumps, sluice gates, diversions, hydropower routes) and -watermanagement

    { FFPrepStepTimer timer_("waiting for the worker threads"); ctx.workers.Join(); }
    FFPrepMergeCulverts(ctx);
    FFPrepMergeReservoirs(ctx);

    FF_PREP_STEP(FFPrepChannels);
    FF_PREP_STEP(FFPrepDrainageArea);

    //third group of worker threads: calibration data
    if(g_parser.IsArgSet("precalib")) {
        ctx.workers.Run([&ctx]() { FFPrepWorkerPrecalibration(ctx); });
    }
    if(g_parser.IsArgSet("d_obs_flood"))
    {
        ctx.workers.Run([&ctx]() { FFPrepWorkerFloodObservations(ctx); });
    }
    if(g_parser.IsArgSet("d_obs_q") )
    {
        ctx.workers.Run([&ctx]() { FFPrepWorkerDischargeObservations(ctx); });
    }

    { FFPrepStepTimer timer_("waiting for the worker threads"); ctx.workers.Join(); }

    FF_PREP_STEP(FFPrepFinalize);

    return 0;
}

#endif // FFPREPPIPELINE_H
