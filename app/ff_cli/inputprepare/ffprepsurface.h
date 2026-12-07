#ifndef FFPREPSURFACE_H
#define FFPREPSURFACE_H

#include "ffprepcontext.h"

/*
 * Flood model input preparation: land use, roughness, soil, soil moisture and surface water.
 */

//-d_lu, -d_inf: start the land use and soil downloads (collected by FFPrepCollectFetchers)
inline int FFPrepStartLandUseSoil(FFPrepContext &ctx)
{
    ArgParser &g_parser = ctx.g_parser;
    BS::thread_pool &pool = ctx.pool;
    std::shared_ptr<ModelDataFetcher<FastModelLandUseData>> &lu_fetcher = ctx.lu_fetcher;
    std::shared_ptr<ModelDataFetcher<FastModelSoilData>> &soil_fetcher = ctx.soil_fetcher;

    if(g_parser.IsArgSet("d_lu"))
    {
        lu_fetcher = std::make_shared<ModelDataFetcher<FastModelLandUseData>>(pool, [&ctx]() {
            return FetchFastModelLandUseData(ctx.g_input.ff_ret_WH, ctx.g_input.ff_input_token, ctx.customurl);
        });
    }

    if(g_parser.IsArgSet("d_inf"))
    {
        soil_fetcher = std::make_shared<ModelDataFetcher<FastModelSoilData>>(pool, [&ctx]() {
            return FetchFastModelSoilData(ctx.g_input.ff_ret_WH, ctx.g_input.ff_input_token, ctx.customurl);
        });
    }
    return FF_PREP_CONTINUE;
}

//-man: default roughness map
inline int FFPrepDefaultManning(FFPrepContext &ctx)
{
    ArgParser &g_parser = ctx.g_parser;
    FFInputs &g_input = ctx.g_input;
    float &value_manning = ctx.value_manning;

    value_manning = 0.07;
    if(g_parser.IsArgSet("man") && g_parser.IsNumber("man",0))
    {
        value_manning = g_parser.GetValueD("man",0);
    }


    if(g_input.MANNING == nullptr)
    {
        g_input.MANNING = g_input.ff_ret_WH->GetCopySP0();
        double mult= 1.0;
        for(int r = 0; r < g_input.MANNING->nrRows();r++)
        {
            for(int c = 0; c < g_input.MANNING->nrCols();c++)
            {
                g_input.MANNING->data[r][c] = value_manning;
            }
        }
    }
    return FF_PREP_CONTINUE;
}

//-d_sm: start the soil moisture download (collected by FFPrepCollectFetchers)
inline int FFPrepStartSoilMoisture(FFPrepContext &ctx)
{
    ArgParser &g_parser = ctx.g_parser;
    BS::thread_pool &pool = ctx.pool;
    std::shared_ptr<ModelDataFetcher<GeoMapf>> &sm_fetcher = ctx.sm_fetcher;

    if(g_parser.IsArgSet("d_sm") && ! g_parser.IsArgSet("sm"))
    {
        double q_sm = g_parser.GetValueD("d_sm", 0);
        sm_fetcher = std::make_shared<ModelDataFetcher<GeoMapf>>(pool, [&ctx, q_sm]() {
            return FetchFastModelSoilMoistureData(ctx.g_input.ff_ret_WH, ctx.g_input.DEM, q_sm, ctx.g_input.ff_input_token, ctx.customurl);
        });
    }
    return FF_PREP_CONTINUE;
}

//-osmwaterburn, -osmbathfilter: download the OpenStreetMap water areas (worker thread, applied by FFPrepOSMWater)
inline void FFPrepWorkerOSMWaterDownload(FFPrepContext &ctx)
{
    FFInputs &g_input = ctx.g_input;
    std::mutex &osm_mutex = ctx.osm_mutex;
    ShapeFile* &data_globalosm = ctx.data_globalosm;
    ShapeFile* &water_layer = ctx.osm_water_layer;

    //only the water areas are needed (no roads or buildings): they come from the zoom level of the grid, a few
    //levels below 15 (far fewer tiles); with culverts, storm drains or -osmout the data of zoom 15 is downloaded anyway
    //and its water areas are taken
    if(!FFPrepNeedsFullOSM(ctx.g_parser))
    {
        ShapeFile * osm_water = FFFetchPMTiles(g_input.DEM.get(),FF_URL_OSM,FFPrepOSMWaterLevels(ctx),g_input.ff_input_token,1.0,1.0);
        if(osm_water)
        {
            water_layer = GetVectorLayerByName(osm_water,"water");
            if(water_layer)
            {
                water_layer->SetProjection(GeoProjection::GetFromEPSG(3857));
            }
            osm_water->Destroy();
            delete osm_water;
        }
        return;
    }
    {
            std::lock_guard<std::mutex> lock(osm_mutex);
            if (!data_globalosm) {
                data_globalosm = FFFetchPMTiles(
                             g_input.DEM.get(),
                             FF_URL_OSM,
                             {15},
                             g_input.ff_input_token,1.0,1.0);
            }
            if(data_globalosm)
            {
                 water_layer = GetVectorLayerByName(data_globalosm,"water");
                if(water_layer)
                {
                    water_layer->SetProjection(GeoProjection::GetFromEPSG(3857));
                }
            }
        }
}

//-osmwaterburn, -osmbathfilter: burn the water areas into the elevation models, and level the water surfaces
inline int FFPrepOSMWater(FFPrepContext &ctx)
{
    ArgParser &g_parser = ctx.g_parser;
    FFInputs &g_input = ctx.g_input;
    double &dx = ctx.dx;
    ShapeFile* &water_layer = ctx.osm_water_layer;

    if(g_parser.IsArgSet("osmwaterburn"))
    {

        double depth = g_parser.GetValueD("osmwaterburn",0);

    {

        if(water_layer)
        {
            if(g_input.DEM)
            {
                std::cout << "rasterize depth of osm water "<< -std::abs(depth) << std::endl;
                Rasterize(g_input.DEM.get(), water_layer, "", true, -std::abs(depth), false, false, true);
                //writeRaster(*g_input.DEM.get() ,"dem_waterburn.tif");
                //SaveVector(water_layer,"osm_water.gpkg");
                if (g_input.CHDEM) {
                    Rasterize(g_input.CHDEM.get(), water_layer, "", true, -std::abs(depth), false, false, true);
                }
            }
            if(g_input.DEMREFINE)
            {
                Rasterize(g_input.DEMREFINE.get(), water_layer, "", true, -std::abs(depth), false, false, true);
            }
        }
    }
    }


    if(g_parser.IsArgSet("osmbathfilter") && water_layer) {

        double size = g_parser.GetValueD("osmbathfilter",0);
        std::vector<GeoMapf*> maps = {g_input.DEM.get(), g_input.DEMREFINE.get()};
        for (int i = 0; i < maps.size(); i++) {

            GeoMapf* m = maps[i];
            if (!m) {
                continue;
            }

            {
                GeoMapf * mask_water = m->GetCopy0();
                Rasterize(mask_water, water_layer, "", true, 1, false, false, false);

                //fill the original values
                for (int r = 0; r < mask_water->Rows(); r++) {
                    for (int c = 0; c < mask_water->Cols(); c++) {
                        if (mask_water->data[r][c] > 0.5f) {
                            mask_water->data[r][c] = m->data[r][c];
                        }else {
                            pcr::setMV(mask_water->data[r][c]);
                        }

                }
                }

                //clump it
                GeoMapf* zones = Clump(mask_water,1e11f,true);   //(1e11: any value, no threshold)

                //apply zonal window average
                GeoMapf* water_bath = ZonalWindowAverage(mask_water,zones,std::max(dx,size),dx);
                //put back into the elevation data
                for (int r = 0; r < mask_water->Rows(); r++) {
                    for (int c = 0; c < mask_water->Cols(); c++) {
                        if (!pcr::isMV(mask_water->data[r][c])) {
                            m->data[r][c] = water_bath->data[r][c];
                        }
                }
                }
                //delete temporary map
                delete water_bath;
                delete zones;
                delete mask_water;
            }
        }
    }

    if (water_layer) {

       delete water_layer;
       water_layer = nullptr;
    }
    return FF_PREP_CONTINUE;
}

//land use, soil and soil moisture downloads: wait for them and use the results
inline int FFPrepCollectFetchers(FFPrepContext &ctx)
{
    ArgParser &g_parser = ctx.g_parser;
    FFInputs &g_input = ctx.g_input;
    std::shared_ptr<ModelDataFetcher<FastModelLandUseData>> &lu_fetcher = ctx.lu_fetcher;
    std::shared_ptr<ModelDataFetcher<FastModelSoilData>> &soil_fetcher = ctx.soil_fetcher;
    std::shared_ptr<ModelDataFetcher<GeoMapf>> &sm_fetcher = ctx.sm_fetcher;

    if (lu_fetcher) {
        lu_fetcher->wait();
        auto data = lu_fetcher->get();
        if (data) {
            g_input.LU = data->lu;
            g_input.MANNING = data->manning;
            g_input.isLUDef = data->isLUDef;
        } else {
            return -1;
        }
    }

    if (soil_fetcher) {
        soil_fetcher->wait();
        auto data = soil_fetcher->get();
        if (data) {
            g_input.INFILTRATION = data->infiltration;
            g_input.THETAS = data->thetas;
            g_input.SOILCLAY = data->soilclay;
            g_input.SOILSILT = data->soilsilt;
            g_input.SOILSAND = data->soilsand;
            g_input.SOILORGANIC = data->soilorganic;
            g_input.SOILGRAVEL = data->soilgravel;
            FF::coutI<< "Infiltration information set" << std::endl;
        } else {
            return -1;
        }
    }

    if (sm_fetcher) {
        sm_fetcher->wait();
        auto data = sm_fetcher->get();
        if (data) {
            g_input.SM = data;
        }
        if (g_parser.IsArgSet("smout")) {
            writeRaster(*(g_input.SM.get()),g_parser.GetValue("smout",0));
        }

    }
    return FF_PREP_CONTINUE;
}

//-mult_inf, -mult_sm, -mult_man, -mult_rain: multipliers (worker thread)
inline void FFPrepWorkerMultipliers(FFPrepContext &ctx)
{
    ArgParser &g_parser = ctx.g_parser;
    FFInputs &g_input = ctx.g_input;

    if(g_parser.IsArgSet("mult_inf"))
    {
        //if(g_input.INFILTRATION != nullptr)
        {
            g_input.mult_inf = g_parser.GetValueD("mult_inf",0);

        }
    }
    if(g_parser.IsArgSet("mult_sm"))
    {
        //if(g_input.INFILTRATION != nullptr)
        {
            g_input.mult_sm = g_parser.GetValueD("mult_sm",0);

        }
    }
    if(g_parser.IsArgSet("sm_offset"))
    {
        g_input.sm_offset = g_parser.GetValueD("sm_offset",0);
    }
    if(g_parser.IsArgSet("mult_man"))
    {
        if(g_input.MANNING != nullptr)
        {
            g_input.mult_man = g_parser.GetValueD("mult_man",0);

        }
    }

    if(g_parser.IsArgSet("mult_man") || g_parser.IsArgSet("d_cal"))
    {
        float mult = g_input.mult_man;
        for(int r = 0; r < g_input.MANNING->nrRows();r++)
        {
            for(int c = 0; c < g_input.MANNING->nrCols();c++)
            {
                g_input.MANNING->data[r][c] = g_input.MANNING->data[r][c] * mult;
            }
        }
    }


    if(g_parser.IsArgSet("mult_rain"))
    {
        if(g_input.RAIN != nullptr)
        {
            float mult = g_parser.GetValueD("mult_rain",0);
            for(int r = 0; r < g_input.RAIN->nrRows();r++)
            {
                for(int c = 0; c < g_input.RAIN->nrCols();c++)
                {
                    g_input.RAIN->data[r][c] = g_input.RAIN->data[r][c] * mult;
                }
            }
        }
    }
}

#endif // FFPREPSURFACE_H
