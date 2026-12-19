#ifndef FFPREPCHANNELS_H
#define FFPREPCHANNELS_H

#include "ffprepcontext.h"

/*
 * Flood model input preparation: routing, base flow, channels and drainage area.
 */

//routing maps (flow fractions, monotonic elevation model, drainage area) for channels, culverts and boundary conditions
inline int FFPrepRouting(FFPrepContext &ctx)
{
    ArgParser &g_parser = ctx.g_parser;
    FFInputs &g_input = ctx.g_input;
    double &dx = ctx.dx;

    //get routing maps

    //now use those for some channel dimensions/drainage area/shapes if needed
    //we recycle them when we get to the actual model itself

    if(g_parser.IsArgSet( "sim") || g_parser.IsArgSet( "channelout") || g_parser.IsArgSet("d_culverts") ||  (g_parser.IsArgSet("channel") && (!g_input.nowater || g_parser.IsArgSet("chwout") || g_parser.IsArgSet("chhout")))){

        GeoMapf* DEMCHAN = g_input.CHDEM.get();
        GeoMapf* DEM = g_input.DEM.get();
        GeoMapf* GradX1 = g_input.DEM->GetCopy0();
        GeoMapf* GradY1 = g_input.DEM->GetCopy0();
        GeoMapf* GradX2 = g_input.DEM->GetCopy0();
        GeoMapf* GradY2 = g_input.DEM->GetCopy0();


        //writeRaster(*DEM,"dem_in.tif");

        if (DEMCHAN) {
            DEM = DEMCHAN;
        }

        GeoMapf* DEM2;
        if (g_parser.IsArgSet("chandeprextr")) {

            DEM2 = SpreadMonotonicReconstructIncr(DEM,g_input.delta,70 + 10 * g_input.accuracy_setting);//SpreadDirectionalAbsMaxMD(Seeds,DEM,GradX1,GradX2,GradY1,GradY2);

            //writeRaster(*DEM2,"dem_monotonic_increase.tif");
        }else {
            DEM2 = SpreadMonotonicReconstructFlatRes(DEM,g_input.delta,70 + 10 * g_input.accuracy_setting,g_input.ff_options->flatres);//SpreadDirectionalAbsMaxMD(Seeds,DEM,GradX1,GradX2,GradY1,GradY2);

        }

        //writeRaster(*DEM2,"DEM_MON.tif");

        //get new normalized flux network
        //#pragma omp parallel for collapse(2)
        {
            for (int r = 0; r < DEM->Rows(); r++) {
                for (int c = 0; c < DEM->Cols(); c++) {
                    if (!pcr::isMV(DEM->data[r][c])) {

                        float gx1 =std::min(0.0,-UF2D_Derivative_scaled_filldelta(DEM2,r,c,UF_DIRECTION_X,1.0,UF_DERIVATIVE_L));
                        float gx2 =std::max(0.0,-UF2D_Derivative_scaled_filldelta(DEM2,r,c,UF_DIRECTION_X,1.0,UF_DERIVATIVE_R));
                        float gy1 =std::min(0.0,-UF2D_Derivative_scaled_filldelta(DEM2,r,c,UF_DIRECTION_Y,1.0,UF_DERIVATIVE_L));
                        float gy2 =std::max(0.0,-UF2D_Derivative_scaled_filldelta(DEM2,r,c,UF_DIRECTION_Y,1.0,UF_DERIVATIVE_R));

                        float gtot = std::max(1e-12f,std::fabs(gx1) + std::fabs(gx2) + std::fabs(gy1) + std::fabs(gy2));

                        GradX1->data[r][c] = gx1/gtot;
                        GradX2->data[r][c] = gx2/gtot;
                        GradY1->data[r][c] = gy1/gtot;
                        GradY2->data[r][c] = gy2/gtot;

                    } else
                    {
                        pcr::setMV(GradX1->data[r][c]);
                        pcr::setMV(GradX2->data[r][c]);
                        pcr::setMV(GradY1->data[r][c]);
                        pcr::setMV(GradY2->data[r][c]);
                    }
                }
            }
        }
        GeoMapf * Rain = DEM->GetCopy1();

        for(int i = 0; i < g_input.vals_da_cond.size(); i++)
        {
            //FF::cout << "in da:  "  << i << "  "  << val_sources[i] << "  " << row_sources[i] << "  " << col_sources[i]<<std::endl;
            int r = (int)(g_input.r_da_cond[i]);
            int c = (int)(g_input.c_da_cond[i]);
            float val = std::max(0.0f,g_input.vals_da_cond[i]) /((g_input.dx * g_input.dx)/1000000.0); //convert km2 to pixels

            if(r >-1 && c> -1 && r < DEM->Rows() && c < DEM->Cols())
            {
                //FF::cout << "add " << val << std::endl;
                Rain->data[r][c] += val;
            }
        }

        ApplyConditionalLDD4Correction(g_input.DEM.get(),GradX1,GradX2,GradY1,GradY2,70 + 10 * g_input.accuracy_setting,dx,0.0,Rain);

        //river splits (side channels, distributaries) inside the permanent water of the bathymetry estimate: found
        //once here and applied to this routing and to the one of the model (-riversplit 0: off), see demchannel.h
        FFRiverSplits & splits = g_input.ff_options->riversplit;
        splits.Reset();
        splits.mask = g_input.BATHDEPTH? g_input.BATHDEPTH.get() : nullptr;
        DoRiverSplitSearchAndPatch(g_input.DEM.get(),g_input.DEM.get(),DEM2,GradX1,GradX2,GradY1,GradY2,
                                   g_input.vals_da_cond.size(),
                                   g_input.vals_da_cond.size() ==0?0:g_input.vals_da_cond.data(),
                                   g_input.vals_da_cond.size() ==0?0:g_input.r_da_cond.data(),
                                   g_input.vals_da_cond.size() ==0?0:g_input.c_da_cond.data(),
                                   dx,70 + 10 * g_input.accuracy_setting,splits);
        //-splitout: the splits as lines (from the main river cell along the forced path), with their fraction
        if(g_parser.IsArgSet("splitout"))
        {
            ShapeFile * s = new ShapeFile();
            s->SetProjection(GeoProjection::FromString(g_input.DEM->projectionstring()));
            ShapeLayer * l = new ShapeLayer();
            l->SetType(FH_SHAPE_LINE);
            l->SetName("riversplits");
            int a_type = l->AddAttribute("type",ATTRIBUTE_TYPE_FLOAT64);
            int a_frac = l->AddAttribute("fraction",ATTRIBUTE_TYPE_FLOAT64);
            int a_wm = l->AddAttribute("width_main",ATTRIBUTE_TYPE_FLOAT64);
            int a_wb = l->AddAttribute("width_branch",ATTRIBUTE_TYPE_FLOAT64);
            int a_area = l->AddAttribute("area_km2",ATTRIBUTE_TYPE_FLOAT64);
            int a_app = l->AddAttribute("applied",ATTRIBUTE_TYPE_FLOAT64);
            int a_ex = l->AddAttribute("exit_x",ATTRIBUTE_TYPE_FLOAT64);
            int a_ey = l->AddAttribute("exit_y",ATTRIBUTE_TYPE_FLOAT64);
            const double w0 = g_input.DEM->west(), n0 = g_input.DEM->north();
            const double cx = g_input.DEM->cellSizeX(), cy = g_input.DEM->cellSizeY();
            const int ncol = g_input.DEM->nrCols();
            if(splits.cols == ncol)
            {
                for(const FFRiverSplit & sp : splits.splits)
                {
                    Feature * f = new Feature();
                    LSMLine * ln = new LSMLine();
                    ln->AddVertex(w0 + cx * ((double)sp.cs + 0.5),n0 + cy * ((double)sp.rs + 0.5));
                    for(int q : sp.path)
                    {
                        ln->AddVertex(w0 + cx * ((double)(q % ncol) + 0.5),n0 + cy * ((double)(q / ncol) + 0.5));
                    }
                    f->AddShape(ln);
                    int id = l->AddFeature(f);
                    l->SetFeatureAttribute(id,a_type,(double)sp.type);
                    l->SetFeatureAttribute(id,a_frac,(double)sp.frac);
                    l->SetFeatureAttribute(id,a_wm,(double)sp.w_main);
                    l->SetFeatureAttribute(id,a_wb,(double)sp.w_branch);
                    l->SetFeatureAttribute(id,a_area,(double)sp.area_km2);
                    l->SetFeatureAttribute(id,a_app,sp.applied? 1.0 : 0.0);
                    l->SetFeatureAttribute(id,a_ex,w0 + cx * ((double)sp.cx + 0.5));
                    l->SetFeatureAttribute(id,a_ey,n0 + cy * ((double)sp.rx + 0.5));
                }
            }
            s->AddLayer(l);
            SaveVector(s,g_input.ff_input_out_dir + g_parser.GetValue("splitout",0));
            s->Destroy();
            delete s;
        }

        g_input.GradX1= std::shared_ptr<GeoMapf>(GradX1);
        g_input.GradX2= std::shared_ptr<GeoMapf>(GradX2);
        g_input.GradY1= std::shared_ptr<GeoMapf>(GradY1);
        g_input.GradY2= std::shared_ptr<GeoMapf>(GradY2);
        g_input.DEMMON= std::shared_ptr<GeoMapf>(DEM2);


        GeoMapf * q;

        q = SpreadFlowMD2(Rain,GradX1,GradX2,GradY1,GradY2,70 + 10 * g_input.accuracy_setting);

        g_input.DA_SOURCE_PIX = std::shared_ptr<GeoMapf>(Rain);
        g_input.Q1 = std::shared_ptr<GeoMapf>(q);

        //writeRaster(*(g_input.DEM.get()),"dem1.tif");
        //writeRaster(*(g_input.Q1.get()),"q1.tif");


    }
    return FF_PREP_CONTINUE;
}

//-d_baseflow: base flow from the 2 year discharge of the largest river
inline int FFPrepBaseflow(FFPrepContext &ctx)
{
    ArgParser &g_parser = ctx.g_parser;
    FFInputs &g_input = ctx.g_input;
    std::string &customurl = ctx.customurl;
    double &dx = ctx.dx;

    FF_INFO("Cellsize dx is equal to " + to_string<float>(dx));

    if(g_parser.IsArgSet("d_baseflow") && !g_parser.IsArgSet("baseflow") && g_input.Q1) {

        //download baseflow value average for high flow month
        //assume 0.8 * q_rp2yr

        //for now we want to model this based on the largest drainage area in the area,
        //then search the global river data for the corrected discharge value for 2 year return period

        std::vector<GeoMapf*> data_qda;


        int bias_fc = 0;
        GeoMapf * data_da;

        data_qda = FFFetchGlobalTiledAlt("calib_q",20,g_input.ff_ret_WH.get(),g_input.ff_input_token,2.0,customurl,{},{},50);
        data_da = data_qda.size() > 4 ? data_qda[2] : nullptr;

        if (data_da) {

            float value = 0.0;

           //search this data for a 4x4 window to find the best drainage area fit
            //and use that return period discharge as input to the model
            double da_max = 0.0;

            for (int r = 0; r < g_input.Q1->nrRows();r++) {
                for (int c = 0; c < g_input.Q1->nrCols();c++) {
                    da_max = std::max(da_max,(double)g_input.Q1->data[r][c]);
                }
            }
             da_max=da_max*dx*dx/1000000.0;
            //get the forecast moment
            //within that, get the maximum for a period of 2 days
            int r_globd_best = 0;
            int c_globd_best =0;
            double ratio_best = 1.0;
            bool found = false;
            double da_real = std::max(1e-6,da_max);
            double q_val = 0.0;
            double da_best = 0.0;

            for(int c2_globd = 0; c2_globd < data_da->nrCols(); c2_globd++)
            {
                for(int r2_globd = 0; r2_globd < data_da->nrRows(); r2_globd++)
                {
                    if(r2_globd > -1 && r2_globd < data_da->nrRows() && c2_globd > -1 && c2_globd < data_da->nrCols())
                    {
                        if(!pcr::isMV(data_da->data[r2_globd][c2_globd]))
                        {
                            double da_gf_h = data_da->data[r2_globd][c2_globd]/1000000.0;
                            if(!found)
                            {
                                ratio_best = std::max(da_gf_h/da_real,da_real/std::max(1e-12,da_gf_h));
                                da_best = da_gf_h;
                                q_val = data_qda[4]->data[r2_globd][c2_globd]; //2 year return period layer at index 4
                                r_globd_best = r2_globd;
                                c_globd_best = c2_globd;
                            }else if(std::max(da_gf_h/da_real,da_real/std::max(1e-12,da_gf_h)) <  ratio_best)
                            {
                                ratio_best = std::max(da_gf_h/da_real,da_real/std::max(1e-12,da_gf_h));
                                da_best = da_gf_h;
                                q_val = data_qda[4]->data[r2_globd][c2_globd]; //2 year return period layer at index 4
                                r_globd_best = r2_globd;
                                c_globd_best = c2_globd;
                            }

                            found =true;
                        }
                    }
                }
            }

            value = q_val * std::min(10.0,std::max(0.1,da_max/std::max(1e-5,da_best)));

            //estimate baseflow from this
            g_input.do_qbase = true;

            FF::coutI << "Baseflow ref value: " << value * 2 << " for drainage area: " << da_max << " at grid da : " << da_best << std::endl;
            g_input.qbase_val = value * 2;

        }else {
            FF::coutI << "Could not download river data for baseflow "<< std::endl;
        }
        Safe_Delete_MapVector(data_qda);



    }
    return FF_PREP_CONTINUE;
}

//channel dimensions from drainage area, climate, protection levels and multipliers
inline int FFPrepChannels(FFPrepContext &ctx)
{
    ArgParser &g_parser = ctx.g_parser;
    FFInputs &g_input = ctx.g_input;
    std::string &customurl = ctx.customurl;
    double &dx = ctx.dx;
    double &dx_hr = ctx.dx_hr;

    //workers.push_back(FFRunThread([&]()
    //{
        if(g_parser.IsArgSet("channelout") || (g_parser.IsArgSet("channel") && (!g_input.nowater || g_parser.IsArgSet("chwout") || g_parser.IsArgSet("chhout"))))
        {
            g_input.has_channels = true;
            //get the four numbers from the command line
            double channel_a = 1.6;//2.25;//g_parser.GetValueD("channel",0);
            double channel_b = 0.35;//g_parser.GetValueD("channel",1);
            double channel_c = 0.65;//1.25;//g_parser.GetValueD("channel",2);
            double channel_d = 0.21;//g_parser.GetValueD("channel",3);

            double channel_e = 0.1;//g_parser.GetValueD("channel",4);

            if (g_parser.IsArgSet("channel") ) {
                channel_a = g_parser.GetValueD("channel",0);
                channel_b = g_parser.GetValueD("channel",1);
                channel_c = g_parser.GetValueD("channel",2);
                channel_d = g_parser.GetValueD("channel",3);

                channel_e = g_parser.GetValueD("channel",4);
            }
            FF::coutI << "Do channel estimation " << channel_a << " " << channel_b << " " << channel_c << " " << channel_d <<  " min cross: "  << channel_e << std::endl;

            std::vector<GeoMapf *> band_rainclim = FFFetchRTMap(g_input.ff_ret_WH.get(),"climrainmonthavg",{6,7},g_input.ff_input_token,"nearest",true,1e-30,customurl);
            if(band_rainclim.size() == 0)
            {
                for(int i = 0; i < band_rainclim.size(); i++)
                {
                    delete band_rainclim[i];
                }
                FF::coutE << "Error during flood observation download, no bands found " << std::endl;
                return -1;
            }

            //run the channel algorithms
            double min_drainchancor = 0.0 * dx * dx;
            GeoMapf*q = g_input.Q1.get();

            //writeRaster(*band_rainclim[0],"climrainmonthavg.tif");
            for(int r = 0; r < g_input.DEM->Rows(); r++) {
                for(int c = 0; c < g_input.DEM->Cols(); c++)
                {
                    int index = r* g_input.DEM->Cols() + c;
                    if(!pcr::isMV(g_input.DEM->data[r][c]))
                    {
                        float fac_visible =  std::min(1.0,std::max(0.0,band_rainclim[0]->data[r][c]/120.0))*std::min(1.0,std::max(0.0,0.2+band_rainclim[0]->data[r][c]/100.0));
                        if (!std::isnormal(band_rainclim[0]->data[r][c])) {
                            fac_visible = 1.0;
                        }

                        float da = q->data[r][c]*dx*dx/1000000.0;
                        g_input.ff_ret_CHW->data[r][c] = fac_visible *(0.45 + std::min(1.0f,da/10000)*channel_a) *std::pow(da,channel_b);
                        g_input.ff_ret_CHH->data[r][c] = fac_visible *(0.35 + std::min(1.0f,da/10000)*channel_c) *std::pow(da,channel_d);

                        if(g_input.ff_ret_CHW->data[r][c]*g_input.ff_ret_CHH->data[r][c] < channel_e)
                        {
                            g_input.ff_ret_CHW->data[r][c] = 0.0;
                            g_input.ff_ret_CHH->data[r][c] = 0.0;
                        }
                    }else{
                        g_input.ff_ret_CHW->data[r][c] = 0.0;
                        g_input.ff_ret_CHH->data[r][c] = 0.0;
                    }
                }
            }


            for(int i = 0; i < band_rainclim.size(); i++)
            {
                delete band_rainclim[i];
            }



            //writeRaster(*g_input.ff_ret_CHW,"chanw_prefpl.tif");
            //strength of the flood protection level in the channel size (-fpl_chan, 0 - 1, default 0.3; 1 is the former
            //behaviour: at protection level 100 that made the channel 1.9 x wider and 2.9 x deeper, about 11 x the
            //conveyance, so the river hardly left the channel even well above the protection level; 0.3 gives about 2 x)
            //default 0.6 (was 0.3 with the old slope floor): at protection level 100 about 4 x the natural conveyance (the
            //ratio of the design to the bankfull discharge), at protection level 10 about 2 x
            double fpl_strength = 0.6;
            if(g_parser.IsArgSet("fpl_chan"))
            {
                fpl_strength = std::clamp(g_parser.GetValueD("fpl_chan",0),0.0,1.0);
            }
            if (g_input.FPL && fpl_strength > 0.0)
            {
                //autotweak channel dimensions based on flood protection level
                for(int r = 0; r < g_input.ff_ret_CHW->nrRows();r++)
                {
                    for(int c = 0; c < g_input.ff_ret_CHW->nrCols();c++)
                    {
                        if(!pcr::isMV(g_input.FPL->data[r][c]))
                        {
                            float fpl = std::max(5.0f,2.0f*g_input.FPL->data[r][c]);
                            float fac = std::pow(std::log10(fpl),0.75*fpl_strength);
                            float facd = std::pow(fpl,0.20*fpl_strength);
                            g_input.ff_ret_CHW->data[r][c] *= fac;
                            g_input.ff_ret_CHH->data[r][c] *= facd;
                        }
                    }
                }

            }

            //where the bathymetry estimate cut the river bed into the elevation, the 2D flow has that cross section: the
            //1D channel carries only the rest of the empirical channel (no double counting), with its width and a lower
            //depth, and nothing when the estimated bed is as large or larger; this replaces the correction for the cell
            //size below there (which assumes the elevation holds the rest of a wide channel). At a coarse resolution few
            //rivers are wide enough for an estimated bed, and the 1D channels keep the flow.
            bool has_bath = g_input.BATHAREA && g_input.BATHAREA->nrRows() == g_input.ff_ret_CHW->nrRows() && g_input.BATHAREA->nrCols() == g_input.ff_ret_CHW->nrCols();
            auto bath_area = [&](int r, int c) -> float
            {
                if(!has_bath) return 0.0f;
                float a = g_input.BATHAREA->data[r][c];
                return (!pcr::isMV(a) && std::isfinite(a) && a > 0.0f)? a : 0.0f;
            };
            if(has_bath)
            {
                size_t n_less = 0, n_none = 0;
                for(int r = 0; r < g_input.ff_ret_CHW->nrRows();r++)
                {
                    for(int c = 0; c < g_input.ff_ret_CHW->nrCols();c++)
                    {
                        float a2d = bath_area(r,c);
                        float a1d = g_input.ff_ret_CHW->data[r][c]*g_input.ff_ret_CHH->data[r][c];
                        if(a2d > 0.0f && std::isfinite(a1d) && a1d > 0.0f)
                        {
                            float rest = std::max(0.0f,a1d - a2d);
                            g_input.ff_ret_CHH->data[r][c] *= rest/a1d;
                            if(rest <= 0.0f)
                            {
                                g_input.ff_ret_CHW->data[r][c] = 0.0f;
                                n_none++;
                            }else
                            {
                                n_less++;
                            }
                        }
                    }
                }
                FF_INFO("1D channels in the estimated river beds: " + std::to_string(n_less) + " cells carry the rest of the channel, " + std::to_string(n_none) + " cells none");
            }

            //writeRaster(*g_input.ff_ret_CHW,"chanw_predx.tif");
            if(!g_parser.IsArgSet("nochandxcor"))
            {
                // not in the estimated river beds: there the rest is set above
                float chanmult = g_parser.GetValueD("mult_chan",0);
                for(int r = 0; r < g_input.ff_ret_CHW->nrRows();r++)
                {
                    for(int c = 0; c < g_input.ff_ret_CHW->nrCols();c++)
                    {
                        if(bath_area(r,c) <= 0.0f)
                        {
                            float chandxcor = std::max(0.0,std::min(1.0,(dx_hr - 1.0)/2.5))*std::min(1.0,std::max(0.0,1.0- (g_input.ff_ret_CHW->data[r][c]/(3.0*dx_hr))));
                            g_input.ff_ret_CHW->data[r][c] *= chandxcor;
                            g_input.ff_ret_CHH->data[r][c] *= chandxcor;
                        }
                    }
                }
            }
            //writeRaster(*g_input.ff_ret_CHW,"chanw_premult.tif");

            if(g_parser.IsArgSet("mult_chan"))
            {
                if(g_parser.IsNumber("mult_chan",0))
                {
                    float chanmult = g_parser.GetValueD("mult_chan",0);
                    for(int r = 0; r < g_input.ff_ret_CHW->nrRows();r++)
                    {
                        for(int c = 0; c < g_input.ff_ret_CHW->nrCols();c++)
                        {
                            g_input.ff_ret_CHW->data[r][c] *= chanmult;
                            g_input.ff_ret_CHH->data[r][c] *= chanmult;
                        }
                    }
                }else if(g_input.CHDMULT != nullptr)
                {
                    for(int r = 0; r < g_input.ff_ret_CHW->nrRows();r++)
                    {
                        for(int c = 0; c < g_input.ff_ret_CHW->nrCols();c++)
                        {
                            g_input.ff_ret_CHW->data[r][c] *= g_input.CHDMULT->data[r][c];
                            g_input.ff_ret_CHH->data[r][c] *= g_input.CHDMULT->data[r][c];
                        }
                    }
                }
            }

        }
    return FF_PREP_CONTINUE;
}

//drainage area map for calibration data and exports
inline int FFPrepDrainageArea(FFPrepContext &ctx)
{
    ArgParser &g_parser = ctx.g_parser;
    FFInputs &g_input = ctx.g_input;
    double &dx = ctx.dx;

    if(g_parser.IsArgSet("d_obs_flood") || g_parser.IsArgSet("d_obs_q") || (g_parser.IsArgSet("drainageareaout") || g_parser.IsArgSet("channelmv"))) {
        //we need our drainage area map to set the right calibration data!
        double min_drainchancor = 0.0 * dx * dx;
        GeoMapf * demptr = g_input.DEM.get();
        if(g_input.CHDEM != nullptr)
        {
            demptr = g_input.CHDEM.get();
        }


        //writeRaster(* demptr,"drainindem.tif");
        if (g_input.Q1) {
            for(int r = 0; r < g_input.DEM->Rows(); r++) {
                for(int c = 0; c < g_input.DEM->Cols(); c++) {
                     g_input.ff_ret_CHDA->data[r][c] = g_input.Q1->data[r][c]*dx*dx/1000000.0;
                }
            }
        }else
        {

            if(g_input.vals_da_cond.size() > 0)
            {
                do_algo_channelda(g_input.ff_ret_CHDA->data[0],demptr->data[0],g_input.DEM->nrCols(),g_input.DEM->Rows(),dx,g_input.delta,70 + 10 * g_input.accuracy_setting,1,min_drainchancor,g_input.vals_da_cond.size(),g_input.vals_da_cond.data(),g_input.r_da_cond.data(),g_input.c_da_cond.data());
            }else
            {
                do_algo_channelda(g_input.ff_ret_CHDA->data[0],demptr->data[0],g_input.DEM->nrCols(),g_input.DEM->Rows(),dx,g_input.delta,70 + 10 * g_input.accuracy_setting,1,min_drainchancor,0,0,0,0);
            }
        }

        //now we want to find pixels, that are within
    }
    return FF_PREP_CONTINUE;
}

#endif // FFPREPCHANNELS_H
