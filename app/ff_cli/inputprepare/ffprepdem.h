#ifndef FFPREPDEM_H
#define FFPREPDEM_H

#include "ffprepcontext.h"
#include "../../../model/inputprepare/elevationbuild.h"
#include "../../../model/inputprepare/bathymetry.h"

/*
 * Flood model input preparation: the elevation models and the model domain.
 *
 * Download and filters of the elevation model, user adaptations, refinement, river and channel elevation models, barriers,
 * domain checks, result maps and cell size.
 */

//-d_dem: download the elevation model
inline int FFPrepDownloadDEM(FFPrepContext &ctx)
{
    ArgParser &g_parser = ctx.g_parser;
    FFInputs &g_input = ctx.g_input;
    std::string &customurl = ctx.customurl;

    //check if we got correct input
    //is there a DEM? or otherwise a usable runfile?
    if(g_parser.IsArgSet("d_dem"))
    {
        FF::coutI << "Download dem from server "<< std::endl;
        FF::coutI << "Fetch elevation data for: " << "Copernicus30 with FastFlood Filter " << " , resolution: " << "20m" << " meter " << std::endl;

        //if succesfull, sets in_maps[0] to the GeoMapf from combined download tiles
        //the numeric input has been checked before while parsing the command line arguments using is_number()
        std::shared_ptr<GeoMapf> demh = FFFetchDEM(g_parser.GetValue("d_dem",0),g_parser.GetValue("d_dem",1),
                            std::stod(g_parser.GetValue("d_dem",2)),
                            std::stod(g_parser.GetValue("d_dem",3)),
                            std::stod(g_parser.GetValue("d_dem",4)),
                            std::stod(g_parser.GetValue("d_dem",5)),g_input.ff_input_token, customurl);  

        if(demh == nullptr)
        {
            return -1;
        }else
        {
            if(g_parser.GetValue("d_dem",0)== "ensdem")
            {
                for(int r = 0; r< demh->nrRows(); r++)
                {
                    for(int c = 0; c< demh->nrCols(); c++)
                    {
                        demh->data[r][c] = demh->data[r][c] * 0.1;
                    }
                }
            }
            g_input.DEM = demh;
        }
    }
    return FF_PREP_CONTINUE;
}

//zoom level of the global river data, finer when smaller rivers are needed (-relmindabcond)
inline int FFPrepRiverSettings(FFPrepContext &ctx)
{
    ArgParser &g_parser = ctx.g_parser;
    float &ff_zl_ratio_globalrivers = ctx.ff_zl_ratio_globalrivers;

    ff_zl_ratio_globalrivers = 2.0;

    if (g_parser.IsArgSet("relmindabcond")) {

        ff_zl_ratio_globalrivers = 2.0 + 10.0 * std::max(0.0,std::min(1.75,1.0 - g_parser.GetValueD("relmindabcond",0)));
    }
    return FF_PREP_CONTINUE;
}

//-adaptations: user changes to elevation, buildings, canopy, roughness, infiltration and rainfall (applied later)
inline int FFPrepAdaptations(FFPrepContext &ctx)
{
    ArgParser &g_parser = ctx.g_parser;
    std::shared_ptr<ShapeFile> &items_elev = ctx.items_elev;
    std::shared_ptr<ShapeFile> &items_elev_add = ctx.items_elev_add;
    std::shared_ptr<ShapeFile> &items_bh = ctx.items_bh;
    std::shared_ptr<ShapeFile> &items_bh_add = ctx.items_bh_add;
    std::shared_ptr<ShapeFile> &items_ch = ctx.items_ch;
    std::shared_ptr<ShapeFile> &items_ch_add = ctx.items_ch_add;
    std::shared_ptr<ShapeFile> &items_man = ctx.items_man;
    std::shared_ptr<ShapeFile> &items_man_add = ctx.items_man_add;
    std::shared_ptr<ShapeFile> &items_ksat = ctx.items_ksat;
    std::shared_ptr<ShapeFile> &items_ksat_add = ctx.items_ksat_add;
    std::shared_ptr<ShapeFile> &items_rain = ctx.items_rain;
    std::shared_ptr<ShapeFile> &items_rain_add = ctx.items_rain_add;

    if(g_parser.IsArgSet("adaptations"))
    {
        //get the data
        std::string data_or_url = g_parser.GetValue("adaptations",0);
        FF::coutI << "Adaptation input: "<<std::endl;
        try
        {
            FF::coutI << ReadFileToString(data_or_url) <<std::endl;
        }catch(...)
        {
            FF::coutI << "could not open file "<<std::endl;
        }

        ShapeFile * s = GetShapeFileFromFileURLorData(data_or_url);
        if(s == nullptr)
        {
            clear_maps();
            return -1;
        }
        FF::coutI << "Adaptation input with " << s->GetShapeCount() << " shapes." << std::endl;

        if(s->GetShapeCount() == 0)
        {
            FF::coutE << "No features found in GeoJSON file for adaptation, perhaps invalid formatting (continuing simulation)" << std::endl;
        }


        //now rasterize it
        items_elev = FFGetFeaturesWithAttributeAlias(s,"elev","elevation");
        items_elev_add = FFGetFeaturesWithAttributeAlias(s,"elev_add","elevation_add",true);
        items_bh = FFGetFeaturesWithAttributeAlias(s,"bh","buildingheight");
        items_bh_add = FFGetFeaturesWithAttributeAlias(s,"bh_add","buildingheight_add",true);
        items_ch = FFGetFeaturesWithAttributeAlias(s,"ch","canopyheight");
        items_ch_add = FFGetFeaturesWithAttributeAlias(s,"ch_add","canopyheight_add",true);
        items_man = FFGetFeaturesWithAttributeAlias(s,"man","manning");
        items_man_add = FFGetFeaturesWithAttributeAlias(s,"man_add","manning_add",true);
        items_ksat = FFGetFeaturesWithAttributeAlias(s,"ksat","inf");
        items_ksat_add = FFGetFeaturesWithAttributeAlias(s,"ksat_add","inf_add",true);
        items_rain = FFGetFeaturesWithAttributeAlias(s,"rain","precipitation",true);
        items_rain_add = FFGetFeaturesWithAttributeAlias(s,"rain_add","precipitation_add",true);
        delete s;
    }
    return FF_PREP_CONTINUE;
}

//-dfdtm, -dfnoise: filters on the elevation model
inline int FFPrepDEMFilters(FFPrepContext &ctx)
{
    ArgParser &g_parser = ctx.g_parser;
    FFInputs &g_input = ctx.g_input;
    std::string &customurl = ctx.customurl;

    //elevation model filters to potentially apply
    if(g_parser.IsArgSet("dfdtm"))
    {
        // model/inputprepare/elevationbuild.h, shared with fastdem and the interface
        double sens = g_parser.GetValueD("dfdtm",0);
        double iters = g_parser.GetValueD("dfdtm",1);
        if(!FFElevationDTMFilter(g_input.DEM,sens,(int)(iters),g_input.ff_input_token,customurl))
        {
            FF::coutE << "Error during land use download, no bands found " << std::endl;
            return -1;
        }
    }

#if FF_HAS_OPENCV
    if(g_parser.IsArgSet("dfnoise"))
    {
        //TODO: BILATERAL NOISE FILTER

        int size = g_parser.GetValueI("dfnoise",0);
        double space_range = g_parser.GetValueD("dfnoise",1);
        double val_range = g_parser.GetValueD("dfnoise",2);

        GeoMapf * demf =  BilateralFilter(g_input.DEM.get(),size,space_range,val_range);

        if(demf == nullptr)
        {
            FF::coutE << "Could not apply bilateral filter, fatal crash " << std::endl;
            return -1;
        }
        g_input.DEM = std::shared_ptr<GeoMapf>(demf);
    }
#endif
    return FF_PREP_CONTINUE;
}

//-d_demfillnational: blend detailed national elevation models into the elevation model
inline int FFPrepNationalDEM(FFPrepContext &ctx)
{
    ArgParser &g_parser = ctx.g_parser;
    FFInputs &g_input = ctx.g_input;
    std::string &customurl = ctx.customurl;

    if(g_parser.IsArgSet("d_demfillnational"))
    {
        // model/inputprepare/elevationbuild.h, shared with fastdem and the interface
        FFElevationBlendNational(g_input.DEM,g_input.ff_input_token,customurl,nullptr,!g_parser.IsArgSet("nogem15"));
    }
    return FF_PREP_CONTINUE;
}

//-demfill: blend a user elevation model into the elevation model
inline int FFPrepDEMFill(FFPrepContext &ctx)
{
    ArgParser &g_parser = ctx.g_parser;
    FFInputs &g_input = ctx.g_input;

    if(g_parser.IsArgSet("demfill"))
    {
        std::string demfill_path = g_parser.GetValue("demfill",0);
        FF_INFO("Merging user DEM (-demfill) into elevation model: " + demfill_path);

        if(!g_input.DEM)
        {
            FF::coutE << "Error: Base elevation model is not initialized when applying -demfill." << std::endl;
            return -1;
        }

        std::shared_ptr<GeoMapf> demfill_raw = LoadFFInputMap(demfill_path);
        if(!demfill_raw)
        {
            FF::coutE << "Error while reading demfill raster: " << demfill_path << std::endl;
            return -1;
        }

        // Warp demfill to match the model domain (DEM)
        std::shared_ptr<GeoMapf> demfill_warped = g_input.DEM->GetCopySP0();
        demfill_warped->setAllMV();

        {
            std::lock_guard<std::mutex> lock(vsimem_mutex);
            WarpMapToTarget({demfill_warped.get()},{demfill_raw.get()},"bicubic");
        }

        // Check if warped DEM has any valid data overlapping the domain
        bool has_valid_data = false;
        for(int r = 0; r < demfill_warped->nrRows(); ++r)
        {
            for(int c = 0; c < demfill_warped->nrCols(); ++c)
            {
                float v = demfill_warped->data[r][c];
                if(!pcr::isMV(v) && std::isnormal(v) && v < 1e10f && v > -1e10f)
                {
                    has_valid_data = true;
                    break;
                }
            }
            if(has_valid_data) break;
        }

        if(has_valid_data)
        {
            FF::coutI << "Merge user DEM seamlessly into elevation model..." << std::endl;
            BlendNationalDEMIntoGlobalDEM(g_input.DEM.get(), demfill_warped.get());
        }else
        {
            FF::coutE << "Warning: demfill raster does not overlap with the model domain or contains only missing values." << std::endl;
        }

        FFSetNonNormalToMV(g_input.DEM.get());
    }
    return FF_PREP_CONTINUE;
}

//-fillgaps, -burncoast: fill gaps, and mask the ocean with land polygons
inline int FFPrepFillGapsAndCoast(FFPrepContext &ctx)
{
    ArgParser &g_parser = ctx.g_parser;
    FFInputs &g_input = ctx.g_input;

    if(g_parser.IsArgSet("fillgaps") && !g_parser.IsArgSet("nofillgaps"))
    {
        if(g_input.DEM)
        {
            MapDataFill(g_input.DEM.get(), g_parser.GetValueI("fillgaps",0),10,!g_parser.IsArgSet("burncoast"));
        }

    }

    if (g_parser.IsArgSet("burncoast"))
    {
        if (g_input.DEM)
        {
            FF_INFO("Downloading land polygons to adjust DEM (mask ocean)...");
            ShapeFile* data_land = FFFetchPMTiles(
                g_input.DEM.get(),
                FF_URL_LAND,
                FFLandLevels(g_input.DEM.get()),
                g_input.ff_input_token, 1.0, 1.0);

            if (data_land)
            {
                if (data_land->GetFeatureCount() > 0)
                {
                    FFMaskDEMOutsideLand(g_input.DEM.get(), data_land);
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
    return FF_PREP_CONTINUE;
}

//automatic refinement: lower resolution model grid with the original elevation model for refinement
inline int FFPrepAutoRefine(FFPrepContext &ctx)
{
    ArgParser &g_parser = ctx.g_parser;
    FFInputs &g_input = ctx.g_input;

    //now we might want to apply our river obstacle filter



    //we do autorefine if simulating, or doing channel calculations
    //and we do not have the option noautorefine enabled
    if( ( g_parser.IsArgSet( "sim"))
            ||
            (g_parser.IsArgSet("channel") && (!g_input.nowater || g_parser.IsArgSet("chwout") || g_parser.IsArgSet("chhout"))))

    {
        if(!g_parser.IsArgSet("noautorefine"))
        {
            if(g_input.DEM)
            {
                int size_target = 1200;
                if(g_parser.IsArgSet("maxlrres"))
                {
                    size_target = g_parser.GetValueI("maxlrres",0);
                }
                GeoMapf * DEM_lr = GetFastFloodPrimaryModelOptimizedDEM(g_input.DEM.get(),size_target);
                g_input.DEMREFINE = g_input.DEM;
                g_input.DEM = std::shared_ptr<GeoMapf>(DEM_lr);
                FF::coutI << "DEM res: " << g_input.DEMREFINE->Cols() << " " << g_input.DEMREFINE->Rows() << std::endl;
                FF::coutI << "DEM lr res: "<< g_input.DEM->Cols() << "  " << g_input.DEM->Rows() << std::endl;
            }

            g_input.MANNINGREFINE = g_input.MANNING;

            //try to warp the other maps
            g_input.MANNING = ResampleOptionalMapWithSameRatio(g_input.MANNING,g_input.DEMREFINE,g_input.DEM);
            if(g_input.RAIN && g_input.DEMREFINE && DoesRainfallMapMatchDomain(g_input.DEMREFINE.get(), g_input.RAIN.get()))
            {
                g_input.RAIN = ResampleOptionalMapWithSameRatio(g_input.RAIN,g_input.DEMREFINE,g_input.DEM);
            }
            g_input.INFILTRATION = ResampleOptionalMapWithSameRatio(g_input.INFILTRATION,g_input.DEMREFINE,g_input.DEM);
            g_input.SM = ResampleOptionalMapWithSameRatio(g_input.SM,g_input.DEMREFINE,g_input.DEM);
            g_input.CHDMULT = ResampleOptionalMapWithSameRatio(g_input.CHDMULT,g_input.DEMREFINE,g_input.DEM);

            //get an empty map to write wh into,
            //this map should have same CRS/position/coordinates as the input dem, or the runfile area1 elevation model if there was no input dem specified
            g_input.ff_ret_WH = GetMainReturnMap(g_input);

        }else
        {
            //get an empty map to write wh into,
            //this map should have same CRS/position/coordinates as the input dem, or the runfile area1 elevation model if there was no input dem specified
            g_input.ff_ret_WH = GetMainReturnMap(g_input);
        }

    }else
    {
        //get an empty map to write wh into,
        //this map should have same CRS/position/coordinates as the input dem, or the runfile area1 elevation model if there was no input dem specified
        g_input.ff_ret_WH = GetMainReturnMap(g_input);
    }
    return FF_PREP_CONTINUE;
}

//adaptations of elevation and building heights in the elevation models
inline int FFPrepDEMShapes(FFPrepContext &ctx)
{
    ArgParser &g_parser = ctx.g_parser;
    FFInputs &g_input = ctx.g_input;
    std::shared_ptr<ShapeFile> &items_elev = ctx.items_elev;
    std::shared_ptr<ShapeFile> &items_elev_add = ctx.items_elev_add;
    std::shared_ptr<ShapeFile> &items_bh = ctx.items_bh;
    std::shared_ptr<ShapeFile> &items_bh_add = ctx.items_bh_add;

    if(g_input.DEM)
    {
        bool has_any_demshape = FFHasFeatures(items_elev_add) || FFHasFeatures(items_elev) || FFHasFeatures(items_bh) || FFHasFeatures(items_bh_add) || g_parser.IsArgSet("barriers");

        //keep elevation model without shapes for later use
        if(has_any_demshape)
        {
            FF::cout << "make dem noshapes" << std::endl;
            g_input.DEMNOSHAPES = g_input.DEM->GetCopySP();
        }
        if(FFHasFeatures(items_elev)) FFRasterizeAttributeAlias(g_input.DEM.get(), items_elev.get(), "elev", "elevation", false);
        if(FFHasFeatures(items_elev_add)) FFRasterizeAttributeAlias(g_input.DEM.get(), items_elev_add.get(), "elev_add", "elevation_add", true);
        if(FFHasFeatures(items_bh)) FFRasterizeAttributeAlias(g_input.DEM.get(), items_bh.get(), "bh", "buildingheight", true);
        if(FFHasFeatures(items_bh_add)) FFRasterizeAttributeAlias(g_input.DEM.get(), items_bh_add.get(), "bh_add", "buildingheight_add", true);

        //the depressions drawn by the user (cells the elevation shapes lowered): the steady model never fills them for
        //the routing without storing water in them first, see FastFloodOptions::user_depr
        if(g_input.DEMNOSHAPES)
        {
            std::shared_ptr<GeoMapf> lowered = g_input.DEM->GetCopySP0();
            size_t n_lowered = 0;
            for(int r = 0; r < g_input.DEM->nrRows(); r++)
            {
                for(int c = 0; c < g_input.DEM->nrCols(); c++)
                {
                    const float a = g_input.DEM->data[r][c], b = g_input.DEMNOSHAPES->data[r][c];
                    const bool low = !pcr::isMV(a) && !pcr::isMV(b) && b - a > 1e-3f;
                    lowered->data[r][c] = low? 1.0f : 0.0f;
                    n_lowered += low? 1 : 0;
                }
            }
            if(n_lowered > 0)
            {
                g_input.USERDEPR = lowered;
                FF::coutI << "User depressions: " << n_lowered << " cells lowered by the elevation shapes, stored with water in the model (not filled)" << std::endl;
            }
        }
    }       // Modify DEM

    if(g_input.DEMREFINE)
    {
        if(FFHasFeatures(items_elev)) FFRasterizeAttributeAlias(g_input.DEMREFINE.get(), items_elev.get(), "elev", "elevation", false);
        if(FFHasFeatures(items_elev_add)) FFRasterizeAttributeAlias(g_input.DEMREFINE.get(), items_elev_add.get(), "elev_add", "elevation_add", true);
        if(FFHasFeatures(items_bh)) FFRasterizeAttributeAlias(g_input.DEMREFINE.get(), items_bh.get(), "bh", "buildingheight", true);
        if(FFHasFeatures(items_bh_add)) FFRasterizeAttributeAlias(g_input.DEMREFINE.get(), items_bh_add.get(), "bh_add", "buildingheight_add", true);

    }
    return FF_PREP_CONTINUE;
}

//OpenStreetMap waterways as a strong guide for the routing (-osmchanshape): the lines are burned into the channel
//elevation model (routing only; not into the elevation of the water depths or of the dynamic model): along each line the
//cells are lowered to the running minimum along the line minus a depth by type (river, canal 1 m; stream 0.5 m; drain,
//ditch 0.25 m; others 0.5 m; dams, weirs, locks, docks none), at most 3 m below their elevation, with a 4-connected path
//(diagonal steps also lower the lower of the two cells beside them). Lines run downstream in OpenStreetMap; a line whose
//start is clearly lower than its end is taken in reverse. Cells changed by the user (elevation shapes, barriers: the
//elevation differs from the one without shapes) are never lowered, and the running minimum restarts after them, so a
//barrier of the user still blocks.
inline int FFBurnWaterwayLines(GeoMapf * chdem, GeoMapf * dem, GeoMapf * dem_noshapes, ShapeFile * lines)
{
    if(chdem == nullptr || lines == nullptr) return 0;
    const int R = chdem->nrRows(), C = chdem->nrCols();
    const bool have_ref = dem != nullptr && dem_noshapes != nullptr && dem->nrRows() == R && dem->nrCols() == C &&
                          dem_noshapes->nrRows() == R && dem_noshapes->nrCols() == C;
    auto user_cell = [&](int r, int c) -> bool
    {
        if(!have_ref) return false;
        float a = dem->data[r][c], b = dem_noshapes->data[r][c];
        if(pcr::isMV(a) || pcr::isMV(b)) return false;
        return std::fabs(a - b) > 1e-3f;
    };
    auto depth_of = [&](ShapeLayer * l, Feature * f) -> float
    {
        int ia = l->GetAttributeIndex("waterway");
        if(ia < 0) ia = l->GetAttributeIndex("kind");
        if(ia < 0) ia = l->GetAttributeIndex("class");
        if(ia < 0) return 0.5f;
        std::string v = l->GetAttributeValue(ia,f);
        if(v == "river" || v == "canal") return 1.0f;
        if(v == "stream" || v == "tidal_channel") return 0.5f;
        if(v == "drain" || v == "ditch") return 0.25f;
        if(v == "dam" || v == "weir" || v == "lock_gate" || v == "dock" || v == "waterfall" || v == "boatyard" || v == "fuel") return 0.0f;
        return 0.5f;
    };
    //1. the direction of each line: the elevation at its first and last cell
    std::map<LSMShape *, std::pair<float,float>> ends;
    WalkPolyLinesOnRaster(chdem,lines,[&](int r, int c, ShapeLayer * l, Feature * f, LSMShape * s)
    {
        float z = chdem->data[r][c];
        if(pcr::isMV(z)) return;
        auto it = ends.find(s);
        if(it == ends.end()) ends[s] = std::make_pair(z,z);
        else it->second.second = z;
    },false,false,false);
    //2. the burn: the lines in their own direction, then the reversed ones
    std::vector<float> orig((size_t)R * C);
    for(int r = 0; r < R; r++) for(int c = 0; c < C; c++) orig[(size_t)r * C + c] = chdem->data[r][c];
    size_t nburn = 0;
    for(int pass = 0; pass < 2; pass++)
    {
        LSMShape * cur = nullptr;
        float runmin = 1e30f, d = 0.5f;
        bool skip = true;
        int pr = -1, pc = -1;
        auto lower = [&](int r, int c, float target)
        {
            if(r < 0 || c < 0 || r >= R || c >= C) return;
            float z = chdem->data[r][c];
            if(pcr::isMV(z) || user_cell(r,c)) return;
            float o = orig[(size_t)r * C + c];
            float t = std::max(o - 3.0f,target);
            if(t < z) { chdem->data[r][c] = t; nburn++; }
        };
        WalkPolyLinesOnRaster(chdem,lines,[&](int r, int c, ShapeLayer * l, Feature * f, LSMShape * s)
        {
            if(s != cur)
            {
                cur = s;
                runmin = 1e30f;
                d = depth_of(l,f);
                pr = -1; pc = -1;
                auto it = ends.find(s);
                bool rev = it != ends.end() && it->second.first < it->second.second - 0.5f;
                skip = (rev != (pass == 1)) || !(d > 0.0f);
            }
            if(skip) return;
            float z = chdem->data[r][c];
            if(pcr::isMV(z)) { pr = -1; pc = -1; return; }
            if(user_cell(r,c)) { runmin = 1e30f; pr = -1; pc = -1; return; }
            float o = orig[(size_t)r * C + c];
            runmin = std::min(runmin,o);
            float target = runmin - d;
            lower(r,c,target);
            if(pr >= 0 && std::abs(pr - r) == 1 && std::abs(pc - c) == 1)
            {
                // diagonal step: also the lower of the two cells beside it, for the four-direction routing
                float a = chdem->data[pr][c];
                float b = chdem->data[r][pc];
                if(pcr::isMV(a)) a = 1e30f;
                if(pcr::isMV(b)) b = 1e30f;
                if(a <= b) lower(pr,c,target); else lower(r,pc,target);
            }
            pr = r; pc = c;
        },false,false,pass == 1);
    }
    return (int)nburn;
}

//the mapped waterways for the pre-distribution (g_input.WATERWAY, see FastFloodOptions::predist_da): the OpenStreetMap rivers and
//canals (the lines also burned into the routing; streams, drains and ditches are left to the drainage area threshold)
//and the permanent water of the bathymetry estimate. A city canal or a mapped river then keeps its water level even
//where it drains less than the threshold, while the flow over the streets around it keeps the cascade.
inline int FFPrepWaterwayMask(FFPrepContext &ctx)
{
    FFInputs &g_input = ctx.g_input;
    if(!g_input.DEM) return FF_PREP_CONTINUE;
    GeoMapf * dem = g_input.DEM.get();
    const int R = dem->nrRows(), C = dem->nrCols();
    GeoMapf * mask = dem->GetCopy0();
    size_t nline = 0, nwater = 0;
    if(ctx.data_globalriver_osm != nullptr)
    {
        WalkPolyLinesOnRaster(dem,ctx.data_globalriver_osm,[&](int r, int c, ShapeLayer * l, Feature * f, LSMShape *)
        {
            int ia = l->GetAttributeIndex("waterway");
            if(ia < 0) ia = l->GetAttributeIndex("kind");
            if(ia < 0) ia = l->GetAttributeIndex("class");
            const std::string type = ia < 0? std::string() : l->GetAttributeValue(ia,f);
            if(type != "river" && type != "canal") return;
            if(mask->data[r][c] < 0.5f) { mask->data[r][c] = 1.0f; nline++; }
        },false,false,false);
    }
    GeoMapf * bath = g_input.BATHDEPTH? g_input.BATHDEPTH.get() : nullptr;
    if(bath != nullptr && bath->nrRows() == R && bath->nrCols() == C)
    {
        for(int r = 0; r < R; r++)
        {
            for(int c = 0; c < C; c++)
            {
                const float d = bath->data[r][c];
                if(!pcr::isMV(d) && d > 0.01f && mask->data[r][c] < 0.5f) { mask->data[r][c] = 1.0f; nwater++; }
            }
        }
    }
    if(nline + nwater == 0)
    {
        delete mask;
        return FF_PREP_CONTINUE;
    }
    g_input.WATERWAY = std::shared_ptr<GeoMapf>(mask);
    FF_INFO("Mapped waterways for the water levels of the pre-distribution: " + std::to_string(nline) +
            " cells of OpenStreetMap rivers and canals, " + std::to_string(nwater) + " more of permanent water");
    return FF_PREP_CONTINUE;
}

//-dfriver: burn rivers into the channel elevation model and remove obstacles from river beds
inline int FFPrepRiverFilter(FFPrepContext &ctx)
{
    ArgParser &g_parser = ctx.g_parser;
    FFInputs &g_input = ctx.g_input;
    float &ff_zl_ratio_globalrivers = ctx.ff_zl_ratio_globalrivers;
    ShapeFile* &data_globalriver = ctx.data_globalriver;
    ShapeFile* &data_globalriver_osm = ctx.data_globalriver_osm;

    if(g_parser.IsArgSet("dfriver")) {
        if (!data_globalriver) {
            data_globalriver =
                FFFetchPMTiles(
                    g_input.ff_ret_WH.get(),
                    FF_URL_RIVERS,
                    FFRiverLevels(g_input.ff_ret_WH.get()),
                    g_input.ff_input_token,1.25,ff_zl_ratio_globalrivers);
        }

        if (!data_globalriver_osm) {
            if (g_parser.IsArgSet("osmchanshape")) {
                double target_res = 0.0;
                if (g_input.ff_ret_WH) {
                    target_res = g_input.ff_ret_WH->CellSizeXApproximateMeters();
                } else if (g_input.DEM) {
                    target_res = g_input.DEM->CellSizeXApproximateMeters();
                }

                if (target_res > 85.0) {
                    FF_INFO("Resolution is coarser than 80m (" + std::to_string(target_res) + "m), skipping osm waterways download");
                } else {
                    FF_INFO("Try download osm waterways");
                    data_globalriver_osm =
                        FFFetchPMTiles(
                            g_input.ff_ret_WH.get(),
                            FF_URL_WATERWAYS,
                            FFWaterwayLevels(g_input.ff_ret_WH.get()),
                            g_input.ff_input_token,1.0,2.0);
                    if (!data_globalriver_osm) {
                        FF_INFO("Could not download osm global river data ");
                    }
                }
            }
        }
        if (data_globalriver_osm)
        {
            //SaveVector(data_globalriver_osm,"globalwater.shp");
        }


        std::shared_ptr<GeoMapf> demptr = g_input.DEM;
        if (!g_input.CHDEM) {
            g_input.CHDEM = g_input.DEM->GetCopySP();
        }
        demptr = g_input.CHDEM;
        //writeRaster(*g_input.CHDEM,"DEM_prechanb.tif");
        // the water bodies are no longer burned in with a fixed depth: see FFPrepBathymetry

        //writeRaster(*g_input.CHDEM,"DEM_prechanbr.tif");

        //writeRaster(* demptr, "demdfriverpre.tif");

        //the river profile filter below removes bridges and other obstacles from the river beds; that change is also
        //applied to the dem of the dynamic model, so keep the dem before it
        std::shared_ptr<GeoMapf> dem_preriver = demptr->GetCopySP();
        if (data_globalriver) {
            FF::coutI << "Enforcing monotonic river profiles for detailed rivers..." << std::endl;
            FFEnforceMonotonicRiverProfiles(demptr.get(), g_input.DEM.get(), data_globalriver, 3);
        }

        //writeRaster(* demptr, "demdfriver.tif");

        //only lowering counts (obstacles removed), see DEMRIVERDELTA
        g_input.DEMRIVERDELTA = demptr->GetCopySP0();
        for(int r = 0; r < demptr->nrRows(); r++)
        {
            for(int c = 0; c < demptr->nrCols(); c++)
            {
                float z1 = demptr->data[r][c];
                float z0 = dem_preriver->data[r][c];
                // a cell the user changed keeps the user's elevation: no obstacle removal there
                const bool user_cell = g_input.DEMNOSHAPES && g_input.DEMNOSHAPES->nrRows() == demptr->nrRows() && g_input.DEMNOSHAPES->nrCols() == demptr->nrCols() &&
                                       !pcr::isMV(g_input.DEM->data[r][c]) && !pcr::isMV(g_input.DEMNOSHAPES->data[r][c]) &&
                                       std::fabs(g_input.DEM->data[r][c] - g_input.DEMNOSHAPES->data[r][c]) > 1e-3f;
                if(pcr::isMV(z1) || pcr::isMV(z0) || user_cell)
                {
                    g_input.DEMRIVERDELTA->data[r][c] = 0.0f;
                }else
                {
                    g_input.DEMRIVERDELTA->data[r][c] = std::min(0.0f,z1 - z0);
                }
            }
        }

        //OpenStreetMap waterways: a strong guide for the routing, burned into the channel elevation model only (after
        //DEMRIVERDELTA, so not into the dynamic model)
        if(data_globalriver_osm != nullptr)
        {
            int nb = FFBurnWaterwayLines(demptr.get(),g_input.DEM.get(),g_input.DEMNOSHAPES? g_input.DEMNOSHAPES.get() : nullptr,data_globalriver_osm);
            FF_INFO("OpenStreetMap waterways burned into the routing elevation: " + std::to_string(nb) + " cells lowered (cells changed by the user are kept)");
        }
    }
    return FF_PREP_CONTINUE;
}

//the detail that fits the resolution and the size of the area: culverts and storm drains along roads only where the
//cells are fine enough to have them between buildings and the area small enough for the detailed OpenStreetMap data
//(one zoom level, many tiles for large areas); else storm drains as a capacity of urban land use (with the protection
//levels) and no culverts. Given files (-culverts, -swd) always stay; -keepdetail keeps everything.
inline int FFPrepDetailPolicy(FFPrepContext &ctx)
{
    ArgParser &g_parser = ctx.g_parser;
    FFInputs &g_input = ctx.g_input;
    if(!g_input.DEM || g_parser.IsArgSet("keepdetail"))
    {
        return FF_PREP_CONTINUE;
    }
    double cell = g_input.DEM->CellSizeXApproximateMeters();
    if(!(cell > 0.0))
    {
        return FF_PREP_CONTINUE;
    }
    double area = (double)(g_input.DEM->nrRows()) * g_input.DEM->nrCols() * cell * cell/1.0e6;
    // fine: culverts and storm drains in the streets; medium: urban stream routes and water areas; coarse: neither
    bool fine = cell <= 12.0 && area <= 400.0;
    bool medium = cell <= 35.0 && area <= 2500.0;
    std::vector<std::string> left;
    auto drop = [&](const char * opt, const char * what)
    {
        if(g_parser.IsArgSet(opt))
        {
            g_parser.RemoveArg(opt);
            left.push_back(what);
        }
    };
    if(!fine)
    {
        drop("d_culverts","automatic culverts");
        drop("d_swd","storm drains along roads (storm drains as a capacity of urban land use instead)");
    }
    if(!medium)
    {
        drop("osmchanshape","OpenStreetMap stream routes");
        drop("osmwaterburn","OpenStreetMap water areas");
        drop("osmbathfilter","OpenStreetMap water surfaces");
    }
    if(!left.empty())
    {
        std::string s;
        for(const std::string & l : left) s += (s.empty()? "" : ", ") + l;
        FF_INFO("Cells of " + std::to_string((int)(std::lround(cell))) + " m, " + std::to_string((long long)(std::lround(area))) + " km2: left out (too detailed for this resolution or area, -keepdetail keeps them): " + s);
    }
    return FF_PREP_CONTINUE;
}

//bathymetry estimate (on by default, -nobathest: off, -mult_bath: depth multiplier, -bathout: the depth), see
//model/inputprepare/bathymetry.h; the estimated bed is cut into the elevation models (also the one of the dynamic
//model); the 1D channels there carry only what the river needs beyond the estimated cross section (FFPrepChannelShapes),
//so at a coarse resolution, where few rivers are wider than a few cells, the 1D channels keep most of the flow
inline int FFPrepBathymetry(FFPrepContext &ctx)
{
    ArgParser &g_parser = ctx.g_parser;
    FFInputs &g_input = ctx.g_input;
    if(g_parser.IsArgSet("nobathest") || !g_input.DEM)
    {
        return FF_PREP_CONTINUE;
    }
    double res = g_input.DEM->CellSizeXApproximateMeters();
    if(!(res > 0.0) || res > 250.0)
    {
        FF_INFO("Resolution coarser than 250 m, no bathymetry estimate");
        return FF_PREP_CONTINUE;
    }
    FFBathyOptions o;
    o.token = g_input.ff_input_token;
    if(g_parser.IsArgSet("mult_bath"))
    {
        o.mult = std::max(0.0,g_parser.GetValueD("mult_bath",0));
    }
    if(g_parser.IsArgSet("bath_full"))
    {
        o.full_resolution = true;
    }
    if(g_parser.IsArgSet("bath_surf"))
    {
        o.below_surface_frac = std::clamp(g_parser.GetValueD("bath_surf",0),0.05,1.0);
    }
    o.log = [](const std::string & s){ FF_INFO(s); };
    // the centre lines of the rivers: the OpenStreetMap waterways burned into the routing, the global rivers for the
    //drainage area that matches the SWOT attributes to them
    o.guide_osm = ctx.data_globalriver_osm;
    o.guide_rivers = ctx.data_globalriver;
    // the minimum slope of the large rivers for -reachout; the flood model only, see FFLargeRiverSlope
    o.slope_min_da = g_input.ff_options->slopemin_da; o.slope_min_c = g_input.ff_options->slopemin_c; o.slope_min_e = g_input.ff_options->slopemin_e;
    if(g_parser.IsArgSet("reachout")) o.reach_out = g_input.ff_input_out_dir + g_parser.GetValue("reachout",0);
    if(o.mult <= 0.0)
    {
        return FF_PREP_CONTINUE;
    }
    std::vector<GeoMapf *> also;
    if(g_input.CHDEM && g_input.CHDEM.get() != g_input.DEM.get())
    {
        also.push_back(g_input.CHDEM.get());
    }
    // the cells the user changed: elevation shapes and building heights differ from the elevation without them; the
    //estimated bed is never cut into them
    std::unique_ptr<GeoMapf> user_edits;
    if(g_input.DEMNOSHAPES && g_input.DEMNOSHAPES->nrRows() == g_input.DEM->nrRows() && g_input.DEMNOSHAPES->nrCols() == g_input.DEM->nrCols())
    {
        user_edits.reset(g_input.DEM->GetCopy0());
        size_t n_user = 0;
        for(int r = 0; r < g_input.DEM->nrRows(); r++)
        {
            for(int c = 0; c < g_input.DEM->nrCols(); c++)
            {
                const float a = g_input.DEM->data[r][c], b = g_input.DEMNOSHAPES->data[r][c];
                const bool edited = !pcr::isMV(a) && !pcr::isMV(b) && std::fabs(a - b) > 1e-3f;
                user_edits->data[r][c] = edited? 1.0f : 0.0f;
                n_user += edited? 1 : 0;
            }
        }
        if(n_user > 0) o.user_edits = user_edits.get();
    }
    try
    {
        GeoMapf * area = nullptr;
        GeoMapf * depth = FFEstimateBathymetry(g_input.DEM.get(),o,also,nullptr,&area);
        if(depth != nullptr)
        {
            g_input.BATHDEPTH = std::shared_ptr<GeoMapf>(depth);
            g_input.BATHAREA = std::shared_ptr<GeoMapf>(area);
            if(g_parser.IsArgSet("bathout"))
            {
                writeRaster(*depth,g_input.ff_input_out_dir + g_parser.GetValue("bathout",0));
            }
        }
        //the fine elevation of the refinement (and of the dynamic model) on its own grid
        if(g_input.DEMREFINE && g_input.DEMREFINE.get() != g_input.DEM.get())
        {
            GeoMapf * depth_hr = FFEstimateBathymetry(g_input.DEMREFINE.get(),o);
            if(depth_hr != nullptr) delete depth_hr;
        }
    }catch(std::exception & e)
    {
        FF_INFO(std::string("Bathymetry estimate failed (") + e.what() + "), elevation unchanged");
    }catch(...)
    {
        FF_INFO("Bathymetry estimate failed, elevation unchanged");
    }
    return FF_PREP_CONTINUE;
}

//-dfhydrocut: hydrological cut filter on the channel elevation model
inline int FFPrepHydroCut(FFPrepContext &ctx)
{
    ArgParser &g_parser = ctx.g_parser;
    FFInputs &g_input = ctx.g_input;

    if(g_parser.IsArgSet("dfhydrocut"))
    {
        if (!g_input.CHDEM) {
            GeoMapf * res = DEMFilterHydroCut(g_input.DEM.get());

            //g_input.DEM = std::shared_ptr<GeoMapf>(res);

            g_input.CHDEM = std::shared_ptr<GeoMapf>(res);
        }else {

            //writeRaster(*g_input.CHDEM,"DEM_prehydrocut.tif");
            GeoMapf * res = DEMFilterHydroCut(g_input.CHDEM.get());

            //g_input.DEM = std::shared_ptr<GeoMapf>(res);

            g_input.CHDEM = std::shared_ptr<GeoMapf>(res);
            //writeRaster(*g_input.CHDEM,"DEM_posthydrocut.tif");

        }

    }
    return FF_PREP_CONTINUE;
}

//domain checks: a valid domain, blocked edges, rainfall map warped to the domain, all maps the same size, default rainfall
inline int FFPrepDomainCheck(FFPrepContext &ctx)
{
    ArgParser &g_parser = ctx.g_parser;
    FFInputs &g_input = ctx.g_input;

    if(g_input.ff_ret_WH == nullptr)
    {
        FF::coutE << "Error, no valid domain. Please provide an elevation model using -dem, or a runfile with an included downloaded elevation model using -d_dem, or use auto<hazard|forecast>." <<std::endl;
        FF::coutE << "use -help for an explenation on usage" <<std::endl;
        clear_maps();
        return -1;
    }


    if(g_parser.IsArgSet("bn"))
    {
        BlockNorth(g_input.DEM,1e4);
    }
    if(g_parser.IsArgSet("be"))
    {
        BlockEast(g_input.DEM,1e4);
    }
    if(g_parser.IsArgSet("bw"))
    {
        BlockWest(g_input.DEM,1e4);
    }
    if(g_parser.IsArgSet("bs"))
    {
        BlockSouth(g_input.DEM,1e4);
    }

    //are all maps of equal size and dimensions?
    int rows_ref = g_input.ff_ret_WH->Rows();
    int cols_ref = g_input.ff_ret_WH->Cols();

    if(g_input.RAIN != nullptr)
    {
        std::string rain_name = g_parser.IsArgSet("rain") ? g_parser.GetValue("rain", 0) : "RAIN";
        RainfallWarpResult warp_res = WarpRainfallMapToDomain(
            g_input.ff_ret_WH.get(),
            g_input.RAIN.get(),
            rain_name,
            &vsimem_mutex,
            g_input.DEM.get());
        if(!warp_res.success || warp_res.map == nullptr)
        {
            clear_maps();
            return -1;
        }
        g_input.RAIN = std::shared_ptr<GeoMapf>(warp_res.map);
    }

    {
        std::vector<std::shared_ptr<GeoMapf>> templist = {g_input.DEM,g_input.RAIN,g_input.MANNING,g_input.INFILTRATION,g_input.LU,g_input.CHDEM,g_input.SM,g_input.CHDMULT};
        for(int i = 0; i < templist.size(); i++)
        {
            if(templist[i] != nullptr)
            {
                if(rows_ref != templist[i]->Rows() || cols_ref != templist[i]->Cols())
                {
                    FF::coutE << "Error, number of rows and columns for all input maps do not match." <<std::endl;
                    FF::coutE << "use -help for an explanation on usage. Note that input maps must match domain and resolution of reference domain provided by elevation model" <<std::endl;

                    clear_maps();
                    return -1;
                }
            }
        }
    }

    //create a default rainfall map if none has been loaded yet

    if(g_parser.IsArgSet("rain") && g_parser.IsNumber("rain",0))
    {
        g_input.value_rainfall = g_parser.GetValueD("rain",0);
    }

    if(g_input.RAIN == nullptr)
    {
        g_input.rain_was_not_map = true;
        g_input.RAIN = g_input.ff_ret_WH->GetCopySP0();
        for(int r = 0; r < g_input.RAIN->nrRows();r++)
        {
            for(int c = 0; c < g_input.RAIN->nrCols();c++)
            {
                g_input.RAIN->data[r][c] = g_input.value_rainfall;
            }
        }
    }
    return FF_PREP_CONTINUE;
}

//result maps, and the cell size in meters
inline int FFPrepAllocateResults(FFPrepContext &ctx)
{
    FFInputs &g_input = ctx.g_input;

    FF::coutI << "Model domain: width: " << g_input.ff_ret_WH->nrCols() << " height: " << g_input.ff_ret_WH->nrRows() <<std::endl;


    //We allocate already all of the maps we need for the results
    g_input.ff_ret_RUNOFF = g_input.ff_ret_WH->GetCopySP0();
    g_input.ff_ret_VXD = g_input.ff_ret_WH->GetCopySP0();
    g_input.ff_ret_VYD = g_input.ff_ret_WH->GetCopySP0();
    g_input.ff_ret_QD = g_input.ff_ret_WH->GetCopySP0();

    g_input.ff_ret_QB = g_input.ff_ret_WH->GetCopySP0();
    g_input.ff_ret_Q = g_input.ff_ret_WH->GetCopySP0();
    g_input.ff_ret_Q2 = g_input.ff_ret_WH->GetCopySP0();
    g_input.ff_ret_VX = g_input.ff_ret_WH->GetCopySP0();
    g_input.ff_ret_VY = g_input.ff_ret_WH->GetCopySP0();
    g_input.ff_ret_VAVG = g_input.ff_ret_WH->GetCopySP0();
    g_input.ff_ret_L = g_input.ff_ret_WH->GetCopySP0();
    g_input.ff_ret_B = g_input.ff_ret_WH->GetCopySP0();
    g_input.ff_ret_SS = g_input.ff_ret_WH->GetCopySP0();
    g_input.ff_ret_CHW = g_input.ff_ret_WH->GetCopySP0();
    g_input.ff_ret_CHH = g_input.ff_ret_WH->GetCopySP0();
    g_input.ff_ret_CHDA = g_input.ff_ret_WH->GetCopySP0();

    g_input.ff_ret_WHMAX = g_input.ff_ret_WH->GetCopySP0();
    g_input.ff_ret_VMAX = g_input.ff_ret_WH->GetCopySP0();
    g_input.ff_ret_AT = g_input.ff_ret_WH->GetCopySP0();

    g_input.ff_cal_Q = g_input.ff_ret_WH->GetCopySP0();
    g_input.ff_cal_WH = g_input.ff_ret_WH->GetCopySP0();

    //FROM THIS POINT, dx is set!
    g_input.dx = g_input.ff_ret_WH->CellSizeXApproximateMeters();
    if(g_input.dx < 0.5 && std::fabs(g_input.ff_ret_WH->North()) <= 90.0)
    {
        float ymin = g_input.ff_ret_WH->North();
        float ymax = g_input.ff_ret_WH->North() + (((float)g_input.ff_ret_WH->Rows()) * g_input.ff_ret_WH->cellSizeY());
        g_input.dx = std::fabs(g_input.ff_ret_WH->cellSizeX()) * 111321.0 * std::cos(0.5 * (ymin + ymax) * 3.141592653589793 / 180.0);
    }
    return FF_PREP_CONTINUE;
}

//cell size: geographic and pseudo-mercator grids, refinement
inline int FFPrepCellSize(FFPrepContext &ctx)
{
    FFInputs &g_input = ctx.g_input;
    double &dx = ctx.dx;
    double &dx_hr = ctx.dx_hr;

    //see if domain raster is projected, if not, adjust the cellsize by making an estimate based on average latitude

    GeoProjection p = GeoProjection::GetFromWKT(g_input.ff_ret_WH->projectionstring());

    bool is_geographic = false;
    if(p.IsValid() && !p.IsProjected())
    {
        is_geographic = true;
    }else if(std::fabs(g_input.dx) < 0.5 && std::fabs(g_input.ff_ret_WH->North()) <= 90.0)
    {
        is_geographic = true;
    }

    if(is_geographic && g_input.dx < 0.5)
    {
        float ymin = g_input.ff_ret_WH->North();
        float ymax = g_input.ff_ret_WH->North() + (((float)g_input.ff_ret_WH->Rows()) * g_input.ff_ret_WH->cellSizeY());
        g_input.dx = std::fabs(g_input.ff_ret_WH->cellSizeX()) * 111321.0 * std::cos(0.5 * (ymin + ymax) * 3.141592653589793 / 180.0);
    }

    dx = g_input.dx;

    dx_hr = g_input.dx;
    if (g_input.DEMREFINE) {
        dx_hr = g_input.DEMREFINE->CellSizeXApproximateMeters();
    }

    FF_INFO("Cell size coarse: " + to_string<double>(dx) +"  fine: " +to_string<double>(dx_hr) );


    g_input.dxorg = dx;
    FF_INFO("EPSG: " + to_string<int>(p.GetEPSG()));
    if(p.IsValid() && p.GetEPSG() == 3857)
    {
        FF::coutI << "correction for pseudo-mercator grid cell size" << std::endl;


        GeoCoordTransformer *tr = nullptr;

        //conver to local coordinates and then pixel row/col
        tr = GeoCoordTransformer::GetCoordTransformer(p,GeoProjection::GetFromEPSG(4326));
        float ymin = g_input.ff_ret_WH->North();
        float ymax = g_input.ff_ret_WH->North() + (((float)g_input.ff_ret_WH->Rows()) * g_input.ff_ret_WH->cellSizeY());

        LSMVector2 ul = tr->Transform(LSMVector2(0, ymin ));
        LSMVector2 br = tr->Transform(LSMVector2(0, ymax ));

        double lat  = 0.5*(ul.y +br.y);
        double corr = 1.0/std::max(0.00001,std::cos(3.14159 * lat/180.0));

        delete tr;

        FF::coutI << "Cellsize compensation due to pseudo mercator: " << dx << " -> " << dx / corr << std::endl;
        g_input.csc = 1.0/corr;
        dx = dx/corr;
        g_input.dx /= corr;
    }

    g_input.conc_mult = 0.15 * std::sqrt(dx/10.0);
    return FF_PREP_CONTINUE;
}

//-barriers: walls in the elevation models
inline int FFPrepBarriers(FFPrepContext &ctx)
{
    ArgParser &g_parser = ctx.g_parser;
    FFInputs &g_input = ctx.g_input;

    if(g_parser.IsArgSet("barriers"))
    {

        //get the data
        std::string data_or_url = g_parser.GetValue("barriers",0);
        ShapeFile * s = GetShapeFileFromFileURLorData(data_or_url);

        FF::coutI << "Barriers input: "<<std::endl;
        try
        {
            FF::coutI << ReadFileToString(data_or_url) <<std::endl;
        }catch(...)
        {
            FF::coutI << "could not open file "<<std::endl;
        }
        if(s == nullptr)
        {
            clear_maps();
            return -1;
        }

        FF::coutI << "barriers input with " << s->GetShapeCount() << " shapes " << std::endl;

        if(s->GetShapeCount() == 0)
        {
            FF::coutE << "No features found in GeoJSON file for bariers, perhaps invalid formatting (continuing simulation)" << std::endl;
        }
        //now rasterize it
        bool has_height = false;
        for (int l = 0; l < s->GetLayerCount(); ++l) {
            if (s->GetLayer(l)->GetAttributeIndex("height") >= 0) {
                has_height = true;
                break;
            }
        }

        // the elevation before the barriers, to find the barrier cells below
        std::unique_ptr<GeoMapf> before(g_input.DEM->GetCopy());
        if (has_height) {
            Rasterize(g_input.DEM.get(), s, "height", false, 0.0, false, false, true);
            if(g_input.DEMREFINE)
            {
                Rasterize(g_input.DEMREFINE.get(), s, "height", false, 0.0, false, false, true);
            }
            if(g_input.CHDEM) {
                Rasterize(g_input.CHDEM.get(), s, "height", false, 0.0, false, false, true);
            }
        } else {
            Rasterize(g_input.DEM.get(), s, "", true, 10.0f, false, false, true);
            if(g_input.DEMREFINE)
            {
                Rasterize(g_input.DEMREFINE.get(), s, "", true, 10.0f, false, false, true);
            }
            if(g_input.CHDEM) {
                Rasterize(g_input.CHDEM.get(), s, "", true, 10.0f, false, false, true);
            }
        }
        // a barrier is no water: the permanent water maps (bathymetry, waterways) lose the barrier cells, so no river
        //split, inflow or river level is placed across a barrier of the user; and the river profile filter, applied to
        //the dynamic elevation when the model starts, does not lower the barrier again
        size_t n_barrier = 0;
        for(int r = 0; r < g_input.DEM->nrRows(); r++)
        {
            for(int c = 0; c < g_input.DEM->nrCols(); c++)
            {
                const float a = g_input.DEM->data[r][c], b = before->data[r][c];
                if(pcr::isMV(a) || pcr::isMV(b) || !(std::fabs(a - b) > 1e-3f)) continue;
                n_barrier++;
                for(GeoMapf * m : {g_input.BATHDEPTH.get(),g_input.BATHAREA.get(),g_input.WATERWAY.get(),g_input.DEMRIVERDELTA.get()})
                {
                    if(m != nullptr && m->nrRows() == g_input.DEM->nrRows() && m->nrCols() == g_input.DEM->nrCols()) m->data[r][c] = 0.0f;
                }
            }
        }
        FF::coutI << "Barriers: " << n_barrier << " cells raised, taken out of the permanent water" << std::endl;

        delete s;
    }
    /*if(g_parser.IsArgSet("swd"))
    {
        //get the data
        std::string data_or_url = g_parser.GetValue("swd",0);
        ShapeFile * s = GetShapeFileFromFileURLorData(data_or_url);

        if(s == nullptr)
        {
            clear_maps();
            return -1;
        }

        FF::coutI << "stormwaterdrain input with " << s->GetShapeCount() << " shapes " << std::endl;

        if(s->GetShapeCount() == 0)
        {
            FF::coutE << "No features found in GeoJSON file for bariers, perhaps invalid formatting (continuing simulation)" << std::endl;
        }

        //now rasterize it, first just a mask to aply to the DEM for routing

        //create the mask
        std::shared_ptr<GeoMapf> INCAP = g_input.INFILTRATION->GetCopySP0();

        Rasterize(INCAP.get(),s, "incap",true,1.0,false,false,true);
        for(int r = 0; r < INCAP->nrRows();r++)
        {
            for(int c = 0; c < INCAP->nrCols();c++)
            {
                g_input.INFILTRATION->data[r][c] += 3600.0 * INCAP->data[r][c] * dx /(dx*dx);
            }
        }

        delete s;
    }*/
    return FF_PREP_CONTINUE;
}

//-channelshapes: channels from user shapes in the channel elevation model
inline int FFPrepChannelShapes(FFPrepContext &ctx)
{
    ArgParser &g_parser = ctx.g_parser;
    FFInputs &g_input = ctx.g_input;

    if(g_parser.IsArgSet("channelshapes"))
    {
        //get the data
        std::string data_or_url = g_parser.GetValue("channelshapes",0);
        ShapeFile * s = GetShapeFileFromFileURLorData(data_or_url);
        if(s == nullptr)
        {
            clear_maps();
            return -1;
        }

        if(s->GetShapeCount() == 0)
        {
            FF::coutE << "No features found in GeoJSON file for channel shapes, perhaps invalid formatting (continuing simulation)" << std::endl;
        }
        //now rasterize it
        //Rasterize(in_maps[0],s, "height",true,1.0,false,false,true);

        //make a special channel DEM
        if(g_input.CHDEM)
        {
            GeoMapf * CHDEM2 = ChannelizeMinDEM(g_input.CHDEM.get(),s);
            g_input.CHDEM = std::shared_ptr<GeoMapf>(CHDEM2);
        }else
        {
            GeoMapf * CHDEM2 = ChannelizeMinDEM(g_input.DEM.get(),s);
            g_input.CHDEM = std::shared_ptr<GeoMapf>(CHDEM2);
        }

        delete s;
    }
    return FF_PREP_CONTINUE;
}

#endif // FFPREPDEM_H
