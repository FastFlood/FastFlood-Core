#ifndef FSINPUTPREPARE_H
#define FSINPUTPREPARE_H

#include "fsmodelinput.h"
#include "../model/fastmodeldata/modeldatafetcher.h"
#include "../algorithms/rasteralgorithms/rasterize.h"
#include "../geospatial/shape/shapefile.h"
#include "ffinputprepare.h"

//Water heights of a flood (-flood) on the grid of the elevation model: the same grid is copied,
//any other grid or projection is sampled bilinearly at the centres of the elevation model cells.
//Missing, negative or non-finite heights become 0 (dry).
inline std::shared_ptr<GeoMapf> FSAlignFloodToDEM(std::shared_ptr<GeoMapf> src, std::shared_ptr<GeoMapf> ref)
{
    if(!src || !ref) return nullptr;
    std::shared_ptr<GeoMapf> ret = ref->GetCopySP0();
    const bool same = src->nrRows() == ref->nrRows() && src->nrCols() == ref->nrCols()
            && std::fabs(src->west() - ref->west()) < 0.5 * std::fabs(ref->cellSizeX())
            && std::fabs(src->north() - ref->north()) < 0.5 * std::fabs(ref->cellSizeY());
    GeoCoordTransformer * tr = nullptr;
    if(!same) {
        GeoProjection pr = GeoProjection::GetFromWKT(ref->projectionstring());
        GeoProjection ps = GeoProjection::GetFromWKT(src->projectionstring());
        if(pr.IsValid() && ps.IsValid()) {
            tr = GeoCoordTransformer::GetCoordTransformer(pr, ps);
        } else {
            FF::cout << "Warning: flood map or elevation model has no valid projection, assuming the same coordinates" << std::endl;
        }
    }
    for(int r = 0; r < ref->nrRows(); r++) {
        for(int c = 0; c < ref->nrCols(); c++) {
            float v;
            if(same) {
                v = src->data[r][c];
            } else {
                double x = ref->west() + (((double)c) + 0.5) * ref->cellSizeX();
                double y = ref->north() + (((double)r) + 0.5) * ref->cellSizeY();
                if(tr) {
                    LSMVector2 p = tr->Transform(LSMVector2(x, y));
                    x = p.x;
                    y = p.y;
                }
                v = src->SampleLinear(x, y);
            }
            if(pcr::isMV(v) || !std::isfinite(v) || v < 0.0f) v = 0.0f;
            ret->data[r][c] = v;
        }
    }
    if(tr) delete tr;
    return ret;
}

inline int FSInputPrepare(ArgParser &parser, FSInputs &input)
{

    //deal with autohazard option
    if(parser.IsArgSet("autohazard")) {
        input.do_soildepth = true;
        input.do_stability = true;
        input.do_runout = true;
        input.do_erosion = true;
        input.do_cal_fos = true;
        input.do_cal_runout = false;
        input.do_seismic = false;
        
        if(!parser.IsArgSet("dem") && !parser.IsArgSet("autodem")) {
            parser.Parse("-autodem", {
                parser.GetValue("autohazard", 0),
                parser.GetValue("autohazard", 1),
                parser.GetValue("autohazard", 2),
                parser.GetValue("autohazard", 3),
                parser.GetValue("autohazard", 6)
            });
        }

        if(parser.GetValue("autohazard",4).find("seismic") != std::string::npos) {
            input.do_seismic = true;
        }

        parser.Parse("-susrp",{parser.GetValue("autohazard",5)});

        bool has_clim_scenario =false;
        std::string auto_climate_scenario;
        for(int i = 0; i < g_options_climate_scenario.size();i++)
        {
            if(parser.GetValue("autohazard",4).find(g_options_climate_scenario[i]) != std::string::npos)
            {
                has_clim_scenario = true;
                auto_climate_scenario = g_options_climate_scenario[i];
                break;
            }
        }
        if(has_clim_scenario) {
            parser.Parse("-climate", {auto_climate_scenario, "2050", "50", parser.GetValue("autohazard",5), "1"});
        }

        parser.Parse("-arc_runout", {});
        parser.Parse("-arc_soildepth", {});
        parser.Parse("-arc_stability", {});
        parser.Parse("-darc_runout", {});
        parser.Parse("-darc_soildepth", {});
        parser.Parse("-sim_runout", {});
        parser.Parse("-sim_soildepth", {});
        parser.Parse("-sim_stability", {});
        parser.Parse("-d_pga", {});
        if(!input.do_seismic) {
            parser.Parse("-d_sus", {parser.GetValue("autohazard", 5)});
        }else {
            parser.Parse("-d_suseq", {parser.GetValue("autohazard", 5)});
        }

        parser.Parse("-d_sd", {});
        parser.Parse("-d_lu", {});
        parser.Parse("-d_sm", {});


    }




    //now do the elevation model


    if(!parser.IsArgSet("autodem"))
    {
        FF::coutI << "Could not detect autodem input option, see -help for more" << std::endl;
    }

    //load settings

    if(parser.IsArgSet("outdir")) {
        input.ff_input_out_dir = parser.GetValue("outdir", 0);
        if(input.ff_input_out_dir.size() > 0) {
            if(input.ff_input_out_dir.back() != '/' && input.ff_input_out_dir.back() != '\\') {
                input.ff_input_out_dir += '/';
            }
        }
    }

    std::string customurl = "";
    if(parser.IsArgSet("customurl"))
    {
        customurl = parser.GetValue("customurl",0);
    }
    std::shared_ptr<GeoMapf> DEM;
    //load dem

    if(parser.IsArgSet("autodem"))
    {

        double auto_ulx = parser.GetValueD("autodem",0);
        double auto_uly = parser.GetValueD("autodem",1);
        double auto_brx = parser.GetValueD("autodem",2);
        double auto_bry = parser.GetValueD("autodem",3);

        FF::cout << "Autodem input " << auto_ulx << " " << auto_uly << " " << auto_brx << " " << auto_bry << "  res: "  <<parser.GetValueD("autodem",4) << std::endl;
        //download ensdem
        std::string resolution  = "2.5m";
        float resolution_size = 2.5;
        std::string dem_source = "cop30";
        double kmeters_size;
        {
            float kmeters_size = 100;
            try
            {
                kmeters_size = std::sqrt(GetDomainSizeKMetersSquare(auto_ulx, auto_uly, auto_brx, auto_bry));

                //get max resolution based on national DEM's
                //std::vector<int> countries = GetPossibleCountryIDS(auto_ulx, auto_uly, auto_brx, auto_bry);
                //float pixelsize_min_ndems = GetDomainHighestNDEMDetail(countries);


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

        parser.Parse("-fillgaps",{"10"});

        parser.Parse("-dfhydrocut",{});

    }

    //check if we got correct input
    //is there a DEM? or otherwise a usable runfile?
    if(parser.IsArgSet("d_dem"))
    {
        FF::coutI << "Download dem from server "<< std::endl;

        //if succesfull, sets in_maps[0] to the GeoMapf from combined download tiles
        //the numeric input has been checked before while parsing the command line arguments using is_number()
        std::shared_ptr<GeoMapf> demh = DownloadAndParseDEM(parser.GetValue("d_dem",0),parser.GetValue("d_dem",1),
                            std::stod(parser.GetValue("d_dem",2)),
                            std::stod(parser.GetValue("d_dem",3)),
                            std::stod(parser.GetValue("d_dem",4)),
                            std::stod(parser.GetValue("d_dem",5)),input.ff_input_token, customurl);

        if(demh == nullptr)
        {
            return -1;
        }else
        {
            if(parser.GetValue("d_dem",0)== "ensdem")
            {
                for(int r = 0; r< demh->nrRows(); r++)
                {
                    for(int c = 0; c< demh->nrCols(); c++)
                    {
                        demh->data[r][c] = demh->data[r][c] * 0.1;
                    }
                }
            }
            DEM = demh;
        }
    }
    //an elevation model of the user (-dem): it was not read at all, so only downloads worked
    else if(parser.IsArgSet("dem"))
    {
        DEM = LoadFFInputMap(parser.GetValue("dem",0));
        if(!DEM)
        {
            FF::coutE << "Error while reading the elevation model " << parser.GetValue("dem",0) << std::endl;
            return -1;
        }
    }

    if (parser.IsArgSet(("susrp"))) {

        input.sus_mult = 0.025;
        spline srf({ 2,5,10,20,50,100,200,500,1000},{0.01,0.015,0.02,0.025,0.03,0.035,0.04,0.047,0.06});

        input.sus_mult = srf(std::max(2.0,std::min(1000.0,parser.GetValueD("susrp",0))));
    }


    if(parser.IsArgSet("d_demfillnational"))
    {
        //get max resolution based on national DEM's
        //float pixelsize_min_ndems = GetDomainHighestNDEMDetail(countries);

        //get all possible national dems of interest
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

            if(!found)
            {
                continue;
            }

            //for each, download
            //download the DEM,
            //warp to final target

            std::vector<GeoMapf *> dem_national = GetAndWarpRTMap(DEM.get(),demtry.name,demtry.available_levels,input.ff_input_token,"bicubic",false, 1e-30, customurl,false);
            //get distance to border

            if(dem_national.size() > 0)
            {
                //writeRaster(*input.DEM.get(), "dem_prefill.tif");
                //writeRaster(*(dem_national[0]), "dem_toadd.tif");

                if(dem_national.size() > 0)
                {

                    if(dem_national[0] != nullptr)
                    {
                        BlendNationalDEMIntoGlobalDEM(DEM.get(),dem_national[0]);
                    }
                    Safe_Delete_MapVector(dem_national);
                }
                //writeRaster(*input.DEM.get(), "dem_postfill.tif");

            }

        }

        for(int r = 0; r < DEM->nrRows();r++)
        {
            for(int c = 0; c < DEM->nrCols();c++)
            {
                if(!std::isnormal(DEM->data[r][c]))
                {
                    pcr::setMV(DEM->data[r][c]);
                }
            }
        }
    }


    //elevation model filters to potentially apply
    if(parser.IsArgSet("dfdtm"))
    {
        double sens = parser.GetValueD("dfdtm",0);
        double iters = parser.GetValueD("dfdtm",1);

        //we download canopy height and building height data to feed to the data fusion dtm filter

        std::vector<GeoMapf *> bands_nbh = GetAndWarpRTMap(DEM.get(),"lu_bh",{10,9},input.ff_input_token,"bicubic",false, 1e-30, customurl,false);

        if(bands_nbh.size() != 1)
        {
            for(int i = 0; i < bands_nbh.size(); i++)
            {
                delete bands_nbh[i];
            }
            FF::coutE << "Error during land use download, no bands found " << std::endl;
            return {};
        }
        std::vector<GeoMapf *> bands_ch = GetAndWarpRTMap(DEM.get(),"lu_ch",{10},input.ff_input_token,"bicubic",false, 1e-30, customurl,false);

        if(bands_ch.size() != 1)
        {
            for(int i = 0; i < bands_ch.size(); i++)
            {
                delete bands_ch[i];
            }
            for(int i = 0; i < bands_nbh.size(); i++)
            {
                delete bands_nbh[i];
            }
            FF::coutE << "Error during land use download, no bands found " << std::endl;
            return {};
        }


        GeoMapf * mapn = DEM->GetCopy();
        do_algo_dtmfilter(DEM->data[0],mapn->data[0],bands_ch[0]->data[0],bands_nbh[0]->data[0],mapn->nrCols(),mapn->nrRows(),mapn->cellSizeX(),sens, iters);
        DEM = std::shared_ptr<GeoMapf>(mapn);

    }

#if FF_HAS_OPENCV
    if(parser.IsArgSet("dfnoise"))
    {
        //TODO: BILATERAL NOISE FILTER

        int size = parser.GetValueI("dfnoise",0);
        double space_range = parser.GetValueD("dfnoise",1);
        double val_range = parser.GetValueD("dfnoise",2);

        GeoMapf * demf =  BilateralFilter(DEM.get(),size,space_range,val_range);

        if(demf == nullptr)
        {
            FF::coutE << "Could not apply bilateral filter, fatal crash " << std::endl;
            return -1;
        }
        DEM = std::shared_ptr<GeoMapf>(demf);
    }
#endif

    if(parser.IsArgSet("dfhydrocut"))
    {
        GeoMapf * res = DEMFilterHydroCut(DEM.get());

        //input.DEM = std::shared_ptr<GeoMapf>(res);

        DEM = std::shared_ptr<GeoMapf>(res);
    }
    // without an elevation model nothing can be prepared: stop here instead of using a missing map
    if(DEM == nullptr)
    {
        FF::coutI << "Error: no elevation model; give one with -autodem, -d_dem or -dem (see -help)" << std::endl;
        return -1;
    }

    if(parser.IsArgSet("fillgaps"))
    {
        MapDataFill(DEM.get(), parser.GetValueI("fillgaps",0),10,true);
    }


    input.DEM = DEM;

    // Get automatic data via fetchers
    BS::thread_pool pool(std::max<unsigned int>(1, std::thread::hardware_concurrency() - 1));


    std::shared_ptr<ModelDataFetcher<FastModelLandUseData>> lu_fetcher;
    if(parser.IsArgSet("d_lu"))
    {
        lu_fetcher = std::make_shared<ModelDataFetcher<FastModelLandUseData>>(pool, [&]() {
            return FetchFastModelLandUseData(input.DEM, input.ff_input_token, customurl);
        });
    }

    std::shared_ptr<ModelDataFetcher<GeoMapf>> sm_fetcher;
    if(parser.IsArgSet("d_sm") && ! parser.IsArgSet("sm"))
    {
        double q_sm = parser.GetValueD("d_sm", 0);
        sm_fetcher = std::make_shared<ModelDataFetcher<GeoMapf>>(pool, [&, q_sm]() {
            return FetchFastModelSoilMoistureData(input.DEM, input.DEM, q_sm, input.ff_input_token, customurl);
        });
    }


    std::shared_ptr<ModelDataFetcher<FastModelSoilData>> soil_fetcher;
    if(parser.IsArgSet("d_inf"))
    {
        soil_fetcher = std::make_shared<ModelDataFetcher<FastModelSoilData>>(pool, [&]() {
            return FetchFastModelSoilData(input.DEM, input.ff_input_token, customurl);
        });
    }
    if(parser.IsArgSet("bn"))
    {
        BlockNorth(DEM,1e4);
    }
    if(parser.IsArgSet("be"))
    {
        BlockEast(DEM,1e4);
    }
    if(parser.IsArgSet("bw"))
    {
        BlockWest(DEM,1e4);
    }
    if(parser.IsArgSet("bs"))
    {
        BlockSouth(DEM,1e4);
    }



    //elevation model is already done

    // Get regular parameters and geotechnical estimates
    if(parser.IsArgSet("coh")) {
        if(parser.IsNumber("coh", 0)) input.val_coh = parser.GetValueD("coh", 0);
        else input.COH = std::shared_ptr<GeoMapf>(load_map(parser.GetValue("coh", 0)));
    }
    if(parser.IsArgSet("ifa")) {
        if(parser.IsNumber("ifa", 0)) input.val_ifa = parser.GetValueD("ifa", 0);
        else input.IFA = std::shared_ptr<GeoMapf>(load_map(parser.GetValue("ifa", 0)));
    }
    //without a basal friction angle (or with bfa auto) the runout uses the apparent friction of the landslides
    input.bfa_auto = true;
    if(parser.IsArgSet("bfa") && parser.GetValue("bfa", 0) != "auto") {
        input.bfa_auto = false;
        if(parser.IsNumber("bfa", 0)) input.val_bfa = parser.GetValueD("bfa", 0);
        else input.BFA = std::shared_ptr<GeoMapf>(load_map(parser.GetValue("bfa", 0)));
    }
    if(parser.IsArgSet("sd_ref_scale")) {
        input.ref_sd_scale = std::max(0.01,parser.GetValueD("sd_ref_scale", 0));
    }
    if(parser.IsArgSet("runout_pulses")) {
        input.runout_pulses = std::max(1,(int)(parser.GetValueD("runout_pulses", 0)));
    }
    if(parser.IsArgSet("man")) {
        if(parser.IsNumber("man", 0)) input.val_man = parser.GetValueD("man", 0);
        else input.MANNING = std::shared_ptr<GeoMapf>(load_map(parser.GetValue("man", 0)));
    }
    if(parser.IsArgSet("dens")) {
        if(parser.IsNumber("dens", 0)) input.val_dens = parser.GetValueD("dens", 0);
        else input.DENS = std::shared_ptr<GeoMapf>(load_map(parser.GetValue("dens", 0)));
    }
    if(parser.IsArgSet("theta")) {
        if(parser.IsNumber("theta", 0)) input.val_theta = parser.GetValueD("theta", 0);
        else input.THETA = std::shared_ptr<GeoMapf>(load_map(parser.GetValue("theta", 0)));
    }
    if(parser.IsArgSet("pga")) {
        if(parser.IsNumber("pga", 0)) input.val_pga = parser.GetValueD("pga", 0);
        else input.PGA = std::shared_ptr<GeoMapf>(load_map(parser.GetValue("pga", 0)));
    }
    if(parser.IsArgSet("sd")) {
        if(parser.IsNumber("sd", 0)) input.val_sd = parser.GetValueD("sd", 0);
        else input.SD = std::shared_ptr<GeoMapf>(load_map(parser.GetValue("sd", 0)));
    }
    if(parser.IsArgSet("flood")) {
        std::shared_ptr<GeoMapf> flood_src;
        try { flood_src = std::shared_ptr<GeoMapf>(load_map(parser.GetValue("flood", 0))); }
        catch (...) { flood_src = nullptr; }
        if(flood_src && input.DEM) {
            input.FLOOD_WH = FSAlignFloodToDEM(flood_src, input.DEM);
            FF::cout << "Using flood water heights from " << parser.GetValue("flood", 0) << std::endl;
        } else {
            FF::cout << "Warning: could not read the flood map " << parser.GetValue("flood", 0) << ", continuing without it" << std::endl;
        }
    }
    if(parser.IsArgSet("forced_sd")) {
        input.FORCED_SD = std::shared_ptr<GeoMapf>(load_map(parser.GetValue("forced_sd", 0)));
    }

    if(parser.IsArgSet("arc_soildepth")) {
        if(parser.IsNumber("sd", 0)) input.val_arcsd = parser.GetValueD("sd", 0);
        else input.ARCSD = std::shared_ptr<GeoMapf>(load_map(parser.GetValue("sd", 0)));
        input.do_arcsoildepth = true;
    }

    if(parser.IsArgSet("arc_stability")) {
        if(parser.IsNumber("sd", 0)) input.val_arcst = parser.GetValueD("sd", 0);
        else input.ARCST = std::shared_ptr<GeoMapf>(load_map(parser.GetValue("sd", 0)));
        input.do_arcstability = true;
    }
    if(parser.IsArgSet("arc_runout")) {
        if(parser.IsNumber("sd", 0)) input.val_arcru = parser.GetValueD("sd", 0);
        else input.ARCRU = std::shared_ptr<GeoMapf>(load_map(parser.GetValue("sd", 0)));
        input.do_arcrunout = true;
    }

    if (parser.IsArgSet("mult_sus")) {
        input.mult_sus = parser.GetValueD("mult_sus", 0);
    }
    if (parser.IsArgSet("mult_coh")) {
        input.mult_coh = parser.GetValueD("mult_coh", 0);
    }
    if (parser.IsArgSet("mult_ifa")) {
        input.mult_ifa = parser.GetValueD("mult_ifa", 0);
    }
    if (parser.IsArgSet("runout_packing")) {
        input.runout_packing = std::max(0.0, std::min(1.0, parser.GetValueD("runout_packing", 0)));
    }
    if (parser.IsArgSet("mult_bfa")) {
        input.mult_bfa = parser.GetValueD("mult_bfa", 0);
    }
    if (parser.IsArgSet("initstab")) {
        input.do_initial_stability = true;
    }

    std::shared_ptr<ModelDataFetcher<GeoMapf>> sd_fetcher;
    if(parser.IsArgSet("darc_soildepth")) {
        input.do_arcsoildepth = true;

        sd_fetcher = std::make_shared<ModelDataFetcher<GeoMapf>>(pool, [&]() {
                    return FetchFastModelSoilDepthData(input.DEM, input.ff_input_token, customurl);
                });

    }

    if(parser.IsArgSet("darc_stability")) {
        parser.Parse("-d_sus", {});
        input.do_arcstability = true;
    }
    if(parser.IsArgSet("darc_runout")) {
        input.do_arcrunout = true;
    }


    if (lu_fetcher) {
        lu_fetcher->wait();
        auto data = lu_fetcher->get();
        if (data) {
            input.LU = data->lu;
            // (the roughness of -man, a value or a map, stays)
            if(!parser.IsArgSet("man")) input.MANNING = data->manning;
        } else {
            return -1;
        }
    }

    if (soil_fetcher) {
        soil_fetcher->wait();
        auto data = soil_fetcher->get();
        if (data) {
            input.INFILTRATION = data->infiltration;
            input.THETAS = data->thetas;
            input.SOILCLAY = data->soilclay;
            input.SOILSILT = data->soilsilt;
            input.SOILSAND = data->soilsand;
            input.SOILORGANIC = data->soilorganic;
            input.SOILGRAVEL = data->soilgravel;
            FF::coutI<< "Infiltration information set" << std::endl;
        } else {
            return -1;
        }
    }

    if (sm_fetcher) {
        sm_fetcher->wait();
        auto data = sm_fetcher->get();
        if (data) {
            input.SM = data;
        }
        if (parser.IsArgSet("smout")) {
            writeRaster(*(input.SM.get()),parser.GetValue("smout",0));
        }

    }

    if(parser.IsArgSet("d_sd") &&!sd_fetcher) {
        sd_fetcher = std::make_shared<ModelDataFetcher<GeoMapf>>(pool, [&]() {
            std::vector<GeoMapf *> maps = DownloadAndParseGlobalTiled("SOILD", 20, DEM.get(), input.ff_input_token, 1.0, customurl);
            if(maps.size() > 0 && maps[0]) {
                auto res = GetGlobalWGSTiledMapWarped(maps[0], DEM, 0);
                Safe_Delete_MapVector(maps);
                return res;
            }
            return std::shared_ptr<GeoMapf>(nullptr);
        });
    }

    std::shared_ptr<ModelDataFetcher<GeoMapf>> pga_fetcher;
    /*if(parser.IsArgSet("d_pga")) {
        pga_fetcher = std::make_shared<ModelDataFetcher<GeoMapf>>(pool, [&]() {
            std::vector<GeoMapf *> maps = DownloadAndParseGlobalTiled("PGA", 20, DEM.get(), input.ff_input_token, 1.0, customurl);
            if(maps.size() > 0 && maps[0]) {
                auto res = GetGlobalWGSTiledMapWarped(maps[0], DEM, 0);
                Safe_Delete_MapVector(maps);
                return res;
            }
            return std::shared_ptr<GeoMapf>(nullptr);
        });
    }*/

    std::shared_ptr<ModelDataFetcher<GeoMapf>> sus_fetcher;
    if(parser.IsArgSet("d_sus")) {
        sus_fetcher = std::make_shared<ModelDataFetcher<GeoMapf>>(pool, [&]() {
            std::vector<GeoMapf *> maps = GetAndWarpRTMap(DEM.get(),"lssus_rain",{6,7},input.ff_input_token,"bicubic",false, 1e-30, customurl,false);

            if(maps.size() > 0 && maps[0]) {
                auto res = maps[0]->GetCopySP();

                //adapt according to return period

                float rp = parser.GetValueD("d_sus",0);
                spline srf({2,5,10,20,50,100,200,500,1000},{0.05,0.1,0.15,0.25,0.5,1.0,1.5,2.0,2.5});
                float fac_rp = srf((double)rp);

                if (!(rp >= 1.99 && rp <-1000.01)) {
                    fac_rp = 1.0;
                }
                if(res) {
                    for(int r = 0; r < res->Rows(); r++) {
                        for(int c = 0; c < res->Cols(); c++) {
                            if(!pcr::isMV(res->data[r][c]) ) {
                                res->data[r][c] = fac_rp * input.sus_mult *  input.mult_sus * std::pow(std::min(0.65,std::max(0.0,(res->data[r][c]-1.0/4.0)*0.1)),2.0);

                            }
                        }
                    }
                }



                if(FFDebug()) writeRaster(*res,FFRunPath("susceptibility.tif"));
                FF::coutI << "Average susceptibility class: " << MapAverageRed(res) << std::endl;
                Safe_Delete_MapVector(maps);
                return res;
            }
            return std::shared_ptr<GeoMapf>(nullptr);
        });
    }

    if(parser.IsArgSet("d_suseq")) {
        sus_fetcher = std::make_shared<ModelDataFetcher<GeoMapf>>(pool, [&]() {
            std::vector<GeoMapf *> maps = GetAndWarpRTMap(DEM.get(),"lssus_seismic",{6,7},input.ff_input_token,"bicubic",false, 1e-30, customurl,false);

            if(maps.size() > 0 && maps[0]) {
                auto res = maps[0]->GetCopySP();


                //adapt according to return period
                float rp = parser.GetValueD("d_sus",0);
                spline srf({2,5,10,20,50,100,200,500,1000},{0.05,0.1,0.15,0.25,0.5,1.0,1.5,2.0,2.5});
                float fac_rp = srf((double)rp);

                if (!(rp >= 1.99 && rp <-1000.01)) {
                    fac_rp = 1.0;
                }
                if(res) {
                    for(int r = 0; r < res->Rows(); r++) {
                        for(int c = 0; c < res->Cols(); c++) {
                            if(!pcr::isMV(res->data[r][c]) ) {
                                res->data[r][c] = fac_rp * input.sus_mult *  input.mult_sus * std::pow(std::min(0.65,std::max(0.0,(res->data[r][c]-1.0/4.0)*0.1)),2.0);

                            }
                        }
                    }
                }



                if(FFDebug()) writeRaster(*res,FFRunPath("susceptibility.tif"));

                FF::coutI << "Average susceptibility class: " << MapAverageRed(res) << std::endl;
                Safe_Delete_MapVector(maps);
                return res;
            }
            return std::shared_ptr<GeoMapf>(nullptr);
        });
    }

    if(sd_fetcher) { sd_fetcher->wait(); if(sd_fetcher->get()) input.ARCSD = sd_fetcher->get(); }
    if(pga_fetcher) { pga_fetcher->wait(); if(pga_fetcher->get()) input.PGA = pga_fetcher->get(); }
    if(sus_fetcher) { sus_fetcher->wait(); if(sus_fetcher->get()) input.LSSUS = sus_fetcher->get(); }

    //if (input.ARCSD) {
    //    writeRaster(*input.ARCSD,"sd_arc.tif");
    //}

    // Resolve maps; if none found fill uniformly with defined scalar values
    auto fillMap = [&](std::shared_ptr<GeoMapf>& map, double val) {
        if (!map) {
            map = DEM->GetCopySP0();
            for(int r = 0; r < DEM->nrRows(); r++)
                for(int c = 0; c < DEM->nrCols(); c++)
                    map->data[r][c] = val;
        }
    };

    fillMap(input.COH, input.val_coh);
    fillMap(input.IFA, input.val_ifa);
    fillMap(input.BFA, input.val_bfa);
    fillMap(input.DENS, input.val_dens);
    // (the runout needs a roughness: -man, else the land use, else this value)
    fillMap(input.MANNING, input.val_man);
    fillMap(input.THETA, input.val_theta);
    fillMap(input.PGA, input.val_pga);
    if(!input.do_soildepth)
    {
        fillMap(input.SD, input.val_sd);
    }


    // Read simulation control
    input.do_soildepth = parser.IsArgSet("sim_soildepth");
    input.do_stability = parser.IsArgSet("sim_stability");
    input.do_runout = parser.IsArgSet("sim_runout");
    input.do_erosion = parser.IsArgSet("erosion_active");

    // Check calibration flags
    input.do_cal_runout = parser.IsArgSet("cal_runout");
    input.do_cal_fos = parser.IsArgSet("cal_fos");

    // Prepare output buffers so they exist and are correctly sized
    input.fs_ret_FOS = DEM->GetCopySP0();
    input.fs_ret_FAILURE = DEM->GetCopySP0();
    input.fs_ret_HMAX = DEM->GetCopySP0();
    input.fs_ret_VMAX = DEM->GetCopySP0();
    input.fs_ret_DEP = DEM->GetCopySP0();
    input.fs_ret_EROSION = DEM->GetCopySP0();

    // Assign DEM reference back
    input.DEM = DEM;

    if(parser.IsArgSet("sources") && DEM) {
        std::string data_or_url = parser.GetValue("sources", 0);
        ShapeFile * s = GetShapeFileFromFileURLorData(data_or_url);
        if(s != nullptr) {
            input.SOURCES_SH = DEM->GetCopySP0();
            input.SOURCES_FH = DEM->GetCopySP0();
            Rasterize(input.SOURCES_SH.get(), s, "depth", false, 0.0, false, false, false);
            for(int r = 0; r < DEM->nrRows(); r++) {
                for(int c = 0; c < DEM->nrCols(); c++) {
                    float val = input.SOURCES_SH->data[r][c];
                    if(!pcr::isMV(val) && val > 0.0f) {
                        input.SOURCES_SH->data[r][c] = val * 0.5f;
                        input.SOURCES_FH->data[r][c] = val * 0.5f;
                    } else {
                        input.SOURCES_SH->data[r][c] = 0.0f;
                        input.SOURCES_FH->data[r][c] = 0.0f;
                    }
                }
            }
            delete s;
        }
    }

    std::shared_ptr<ShapeFile> items_elev;
    std::shared_ptr<ShapeFile> items_elev_add;
    std::shared_ptr<ShapeFile> items_man;
    std::shared_ptr<ShapeFile> items_man_add;
    std::shared_ptr<ShapeFile> items_ksat;
    std::shared_ptr<ShapeFile> items_ksat_add;
    std::shared_ptr<ShapeFile> items_rain;
    std::shared_ptr<ShapeFile> items_rain_add;
    std::shared_ptr<ShapeFile> items_coh;
    std::shared_ptr<ShapeFile> items_coh_add;
    std::shared_ptr<ShapeFile> items_sus;
    std::shared_ptr<ShapeFile> items_sus_add;
    std::shared_ptr<ShapeFile> items_ifa;
    std::shared_ptr<ShapeFile> items_ifa_add;

    if(parser.IsArgSet("adaptations"))
    {
        std::string data_or_url = parser.GetValue("adaptations",0);
        ShapeFile * s = GetShapeFileFromFileURLorData(data_or_url);
        if(s != nullptr) {
            items_elev = std::shared_ptr<ShapeFile>(GetValidFeaturesWithAttribute(s,"elev"));
            items_elev_add = std::shared_ptr<ShapeFile>(GetValidFeaturesWithAttribute(s,"elev_add",true));
            items_man = std::shared_ptr<ShapeFile>(GetValidFeaturesWithAttribute(s,"man"));
            items_man_add = std::shared_ptr<ShapeFile>(GetValidFeaturesWithAttribute(s,"man_add",true));
            items_ksat = std::shared_ptr<ShapeFile>(GetValidFeaturesWithAttribute(s,"ksat"));
            items_ksat_add = std::shared_ptr<ShapeFile>(GetValidFeaturesWithAttribute(s,"ksat_add",true));
            items_rain = std::shared_ptr<ShapeFile>(GetValidFeaturesWithAttribute(s,"rain",true));
            items_rain_add = std::shared_ptr<ShapeFile>(GetValidFeaturesWithAttribute(s,"rain_add",true));
            items_coh = std::shared_ptr<ShapeFile>(GetValidFeaturesWithAttribute(s,"coh"));
            items_coh_add = std::shared_ptr<ShapeFile>(GetValidFeaturesWithAttribute(s,"coh_add",true));
            items_sus = std::shared_ptr<ShapeFile>(GetValidFeaturesWithAttribute(s,"sus"));
            items_sus_add = std::shared_ptr<ShapeFile>(GetValidFeaturesWithAttribute(s,"sus_add",true));
            input.SD_ADAPT = std::shared_ptr<ShapeFile>(GetValidFeaturesWithAttribute(s,"sd"));
            input.SD_ADAPT_ADD = std::shared_ptr<ShapeFile>(GetValidFeaturesWithAttribute(s,"sd_add",true));
            items_ifa = std::shared_ptr<ShapeFile>(GetValidFeaturesWithAttribute(s,"ifa"));
            items_ifa_add = std::shared_ptr<ShapeFile>(GetValidFeaturesWithAttribute(s,"ifa_add",true));
            delete s;
        }
    }

    if(input.DEM)
    {
        bool has_any_demshape = false;
        if(items_elev_add) { if(items_elev_add->GetFeatureCount() > 0) has_any_demshape = true; }
        if(items_elev) { if(items_elev->GetFeatureCount() > 0) has_any_demshape = true; }
        if(parser.IsArgSet("barriers")) { has_any_demshape = true; }

        if(has_any_demshape) {
            input.DEMNOSHAPES = input.DEM->GetCopySP();
        }
        if(items_elev) { Rasterize(input.DEM.get(), items_elev.get(), "elev", false, 0.0, false, false, false); }
        if(items_elev_add) { Rasterize(input.DEM.get(), items_elev_add.get(), "elev_add", false, 0.0, false,false,true); }
    }

    if(parser.IsArgSet("barriers"))
    {
        std::string data_or_url = parser.GetValue("barriers",0);
        ShapeFile * s = GetShapeFileFromFileURLorData(data_or_url);
        if(s != nullptr) {
            Rasterize(input.DEM.get(),s, "height",false,0.0,false,false,true);
            delete s;
        }
    }

    if(input.RAIN)
    {
        if(items_rain) { Rasterize(input.RAIN.get(), items_rain.get(), "rain", false, 0.0, false, false, false); }
        if(items_rain_add) { Rasterize(input.RAIN.get(), items_rain_add.get(), "rain_add", false, 0.0, false, false, true); }
    }
    if(input.MANNING)
    {
        if(items_man) { Rasterize(input.MANNING.get(), items_man.get(), "man", false, 0.0, false, false, false); }
        if(items_man_add) { Rasterize(input.MANNING.get(), items_man_add.get(), "man_add", false, 0.0, false, false, true); }
    }
    if(input.INFILTRATION)
    {
        input.KSATORG = nullptr;
        if(items_ksat)
        {
            input.KSATORG = input.INFILTRATION->GetCopySP();
            Rasterize(input.INFILTRATION.get(), items_ksat.get(), "ksat", false, 0.0, false, false, false);
        }
        if(items_ksat_add)
        {
            if (!input.KSATORG) {
                input.KSATORG = input.INFILTRATION->GetCopySP();
            }
            Rasterize(input.INFILTRATION.get(), items_ksat_add.get(), "ksat_add", false, 0.0, false, false, true);
        }
    }
    if(input.COH)
    {
        if(items_coh) { Rasterize(input.COH.get(), items_coh.get(), "coh", false, 0.0, false, false, false); }
        if(items_coh_add) { Rasterize(input.COH.get(), items_coh_add.get(), "coh_add", false, 0.0, false, false, true); }
    }
    if(input.LSSUS)
    {
        if(items_sus) { Rasterize(input.LSSUS.get(), items_sus.get(), "sus", false, 0.0, false, false, false); }
        if(items_sus_add) { Rasterize(input.LSSUS.get(), items_sus_add.get(), "sus_add", false, 0.0, false, false, true); }
    }
    if(input.SD && !input.do_soildepth)
    {
        if(input.SD_ADAPT) { Rasterize(input.SD.get(), input.SD_ADAPT.get(), "sd", false, 0.0, false, false, false); }
        if(input.SD_ADAPT_ADD) { Rasterize(input.SD.get(), input.SD_ADAPT_ADD.get(), "sd_add", false, 0.0, false, false, true); }
    }
    if(input.IFA)
    {
        if(items_ifa) { Rasterize(input.IFA.get(), items_ifa.get(), "ifa", false, 0.0, false, false, false); }
        if(items_ifa_add) { Rasterize(input.IFA.get(), items_ifa_add.get(), "ifa_add", false, 0.0, false, false, true); }
    }

    input.usehydro = parser.IsArgSet("usehydro");
    if(input.usehydro) {
        if(parser.IsArgSet("designstorm")) {
            std::string rp = parser.GetValue("designstorm",0);
            int rpint = parser.GetValueI("designstorm",0);
            int durint = parser.GetValueI("designstorm",1);
            std::string dur = parser.GetValue("designstorm",1);
            int index_rp = BestIndexOfInt(rpint,g_options_designstorm_rp);
            int index_dur = BestIndexOfInt(durint,g_options_designstorm_dur);

            if(index_rp > -1 && index_dur > -1) {
                std::vector<GeoMapf *> idf = DownloadAndParseGlobalTiled("RPGEVNEW",40,input.DEM.get(),input.ff_input_token,1.0,customurl);
                if(idf.size() > 0) {
                    GeoMapf * target = idf[index_rp * g_options_designstorm_dur.size() + index_dur];
                    input.RAIN = GetGlobalWGSTiledMapWarped(target, input.DEM, 0);
                    for(int r = 0; r < input.RAIN->nrRows(); r++) {
                        for(int c = 0; c < input.RAIN->nrCols(); c++) {
                            if(!pcr::isMV(input.RAIN->data[r][c])) {
                                input.RAIN->data[r][c] /= std::stod(dur);
                            }
                        }
                    }
                    input.duration = std::stod(dur);
                }
                SafeDeleteList(idf);
            }
        }

        if(parser.IsArgSet("climate"))
        {
            //validate input
            if(!parser.ValidateS("climate",0,g_options_climate_scenario))
            {
                FF::coutE << "invalid options for climate change, see -help for valid options" << std::endl;
                return 1;
            }
            if(!parser.ValidateIR("climate",1,2020,2100))
            {
                FF::coutE << "invalid options for climate change, see -help for valid options" << std::endl;
                return 1;
            }
            if(!parser.ValidateS("climate",2,g_options_climate_quantile))
            {
                FF::coutE << "invalid options for climate change, see -help for valid options" << std::endl;
                return 1;
            }
            if(!parser.ValidateS("climate",4,g_options_climate_duration))
            {
                FF::coutE << "invalid options for climate change, see -help for valid options" << std::endl;
                return 1;
            }

            std::string scenario = parser.GetValue("climate",0);
            int year = parser.GetValueI("climate",1);
            std::string quantile = parser.GetValue("climate",2);
            std::string rp = parser.GetValue("climate",3);
            std::string duration = parser.GetValue("climate",4);

            int index_of_scenario = IndexOf(scenario,g_options_climate_scenario);
            int index_of_duration = IndexOf(duration,g_options_climate_duration);
            int index_of_rp = BestIndexOfInt(std::stoi(rp),g_options_climate_rp);

            if(index_of_scenario < 0 || index_of_duration < 0 || index_of_rp < 0)
            {
                FF::coutE << "invalid options for climate change, see -help for valid options, fatal error" << std::endl;
                return 1;
            }

            std::vector<GeoMapf *> climdata;

            if(quantile == "15")
            {
                climdata = DownloadAndParseGlobalTiled("CMIP_q15",20,input.DEM.get(),input.ff_input_token,1.0,customurl);
            }else if (quantile == "50")
            {
                climdata = DownloadAndParseGlobalTiled("CMIP_median",20,input.DEM.get(),input.ff_input_token,1.0,customurl);
            }else if(quantile == "85")
            {
                climdata = DownloadAndParseGlobalTiled("CMIP_q85",20,input.DEM.get(),input.ff_input_token,1.0,customurl);
            }

            int index_2030 = index_of_scenario * 3*4*3 + index_of_duration * 4 * 3 + index_of_rp * 3 + 0;
            int index_2050 = index_of_scenario * 3*4*3 + index_of_duration * 4 * 3 + index_of_rp * 3 + 1;
            int index_2080 = index_of_scenario * 3*4*3 + index_of_duration * 4 * 3 + index_of_rp * 3 + 2;

            if(climdata.size() == 0)
            {
                FF_ERROR("Could not import climate scenario data, closing");
                throw 1;
            }
            std::vector<double> x = {2030.0,2050.0,2080.0};
            std::vector<double> y = {GetGlobalWGSTiledMapAverage(climdata[index_2030],input.DEM),
                                    GetGlobalWGSTiledMapAverage(climdata[index_2050],input.DEM),
                                    GetGlobalWGSTiledMapAverage(climdata[index_2080],input.DEM)};
            spline s(x,y);

            float clim_rain_mult = s((double)year);

            for(int r = 0; r < input.RAIN->nrRows();r++)
            {
                for(int c = 0; c < input.RAIN->nrCols();c++)
                {
                    input.RAIN->data[r][c] *= clim_rain_mult;
                }
            }

            FF::coutI << "climate change factor: " << clim_rain_mult << std::endl;

            //now we adjust the susceptibility if used
            if (input.LSSUS) {
                for (int r = 0; r < input.LSSUS->nrRows();r++) {
                    for (int c = 0; c < input.LSSUS->nrCols();c++) {
                        input.LSSUS->data[r][c] *= clim_rain_mult;
                    }
                }

            }



            SafeDeleteList(climdata);
        }

        if(input.INFILTRATION && input.SM && input.THETAS && input.RAIN && input.SD) {
            for(int r = 0; r < input.DEM->nrRows(); r++) {
                for(int c = 0; c < input.DEM->nrCols(); c++) {
                    if(!pcr::isMV(input.DEM->data[r][c])) {
                        float ksat = input.INFILTRATION->data[r][c];
                        float sm = input.SM->data[r][c];
                        float thetas = input.THETAS->data[r][c];
                        float rainfall_intensity = input.RAIN->data[r][c];
                        if(pcr::isMV(rainfall_intensity)) rainfall_intensity = 0.0f;

                        float infiltration_capacity = ksat * (1.0f - sm / thetas);
                        float infiltration = std::min(rainfall_intensity, infiltration_capacity);

                        if(input.SD->data[r][c] > 0) {
                            input.SM->data[r][c] += infiltration * input.duration * 3600 / (input.SD->data[r][c] * 1000.0);
                            if(input.SM->data[r][c] > thetas) {
                                input.SM->data[r][c] = thetas;
                            }
                        }
                    }
                }
            }
        }
    }


    return 0;

}

#endif // FSINPUTPREPARE_H
