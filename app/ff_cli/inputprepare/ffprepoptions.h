#ifndef FFPREPOPTIONS_H
#define FFPREPOPTIONS_H
#include "../../../common/defines.h"

#include "ffprepcontext.h"

/*
 * Flood model input preparation: model settings from the options.
 */

//model settings from the options
inline int FFPrepModelOptions(FFPrepContext &ctx)
{
    ArgParser &g_parser = ctx.g_parser;
    FFInputs &g_input = ctx.g_input;
    float &min_da_bcon = ctx.min_da_bcon;

    //if we calibrate, we simulate

    if(g_parser.IsArgSet("cal"))
    {
        g_parser.Parse("-sim",{});
    }

    if(g_parser.IsArgSet("man_chan"))
    {
        g_input.man_chan = g_parser.GetValueD("man_chan",0);
    }
    if(g_parser.IsArgSet("man_cscprof"))
    {
        g_ff_manning_mult_cscprof = (float)(std::max(0.05,std::min(20.0,g_parser.GetValueD("man_cscprof",0))));
        FF::coutI << "Manning multiplier for the cross-section conveyance: " << g_ff_manning_mult_cscprof << std::endl;
    }


    min_da_bcon = 0.25;
    if (g_parser.IsArgSet("relmindabcond")) {
        min_da_bcon = g_parser.GetValueD("relmindabcond",0);
    }

    g_input.do_calrepout = g_parser.IsArgSet("calrepout");
    g_input.filename_calrepout = g_parser.GetValue("calrepout",0);


    g_input.do_depr_compensate = g_parser.IsArgSet("ddepr");

    g_input.do_whout = g_parser.IsArgSet("whout");
#ifdef FF_HAS_SLOPE_USED
    g_ff_keep_slope_used = g_parser.IsArgSet("slopeout");
    if(g_parser.IsArgSet("reachslope"))
    {
        int mode = (int)std::lround(g_parser.GetValueD("reachslope",0));
        g_ff_reach_qnew = (mode <= 0)? 1e30f : (mode == 1? 1.0f : 50.0f);
    }
    if(g_parser.IsArgSet("backwater"))
    {
        g_ff_backwater = (int)std::lround(std::max(0.0,std::min(2.0,g_parser.GetValueD("backwater",0))));
    }
    if(g_parser.IsArgSet("predist_da"))
    {
        g_ff_predist_da = (float)std::max(0.0,g_parser.GetValueD("predist_da",0));
    }
    if(g_parser.IsArgSet("slopemin_da"))
    {
        g_ff_slopemin_da = (float)std::max(0.0,g_parser.GetValueD("slopemin_da",0));
    }
    if(g_parser.IsArgSet("sscomp_rref"))
    {
        g_ff_sscomp_rref = (float)std::max(0.0,g_parser.GetValueD("sscomp_rref",0));
    }
    if(g_parser.IsArgSet("sscomp_vexp"))
    {
        g_ff_sscomp_vexp = (float)std::max(0.0,std::min(1.0,g_parser.GetValueD("sscomp_vexp",0)));
    }
    if(g_parser.IsArgSet("predist"))
    {
        g_ff_predist = (int)std::clamp(std::lround(g_parser.GetValueD("predist",0)),1L,3L);
    }
    if(g_parser.IsArgSet("predist_qmin"))
    {
        g_ff_predist_qmin = (float)std::max(0.01,g_parser.GetValueD("predist_qmin",0));
    }
    if(g_parser.IsArgSet("flowlen"))
    {
        g_ff_flowlen = g_parser.GetValueD("flowlen",0) > 0.5? 1 : 0;
    }
    if(g_parser.IsArgSet("flatres"))
    {
        g_ff_flatres = g_parser.GetValueD("flatres",0) > 0.5? 1 : 0;
    }
    if(g_parser.IsArgSet("riversplit"))
    {
        g_ff_riversplit = g_parser.GetValueD("riversplit",0) > 0.5? 1 : 0;
    }
    if(g_parser.IsArgSet("backwater_drawdown"))
    {
        g_ff_bw_drawdown = g_parser.GetValueD("backwater_drawdown",0) > 0.5;
    }
    if(g_parser.IsArgSet("backwater_maxraise"))
    {
        g_ff_bw_maxraise = (float)std::max(0.0,g_parser.GetValueD("backwater_maxraise",0));
    }
    if(g_parser.IsArgSet("backwater_lateral"))
    {
        g_ff_bw_lateral_m = (float)std::max(0.0,g_parser.GetValueD("backwater_lateral",0));
    }
    if(g_parser.IsArgSet("backwater_qmin"))
    {
        g_ff_bw_qmin = (float)std::max(0.0,g_parser.GetValueD("backwater_qmin",0));
    }
    if(g_parser.IsArgSet("reachslope_q"))
    {
        g_ff_reach_qnew = (float)std::max(0.0,g_parser.GetValueD("reachslope_q",0));
    }
#endif
    g_input.name_whout = g_parser.GetValue("whout",0);
    g_input.do_vout = g_parser.IsArgSet("vout");
    g_input.name_vout = g_parser.GetValue("vout",0);
    g_input.do_qout = g_parser.IsArgSet("qout");
    g_input.name_qout = g_parser.GetValue("qout",0);

    g_input.do_inf = g_parser.IsArgSet("inf") || g_parser.IsArgSet("d_inf");
    g_input.do_dinf = g_parser.IsArgSet("d_inf");
    g_input.do_sm = g_parser.IsArgSet("sm") || g_parser.IsArgSet("d_sm");
    g_input.do_dsm = g_parser.IsArgSet("d_sm");
    g_input.has_inf_map = (!g_parser.IsNumber("inf",0)) || g_parser.IsArgSet("d_inf");
    g_input.has_sm_map = !g_parser.IsNumber("sm",0) && g_parser.IsArgSet("d_sm");
    g_input.sm_sv = g_parser.GetValueD("sm",0);
    g_input.inf_sv = g_parser.GetValueD("inf",0);

    g_input.swd_eff = 0.45;
    if(g_parser.IsArgSet("swd_eff"))
    {
        g_input.swd_eff = g_parser.GetValueD("swd_eff",0);
    }
    if(g_parser.IsArgSet("swd_set"))
    {
        g_input.swd_set =true;
        g_input.swd_setval = g_parser.GetValueD("swd_set",0);
    }


    g_input.do_calibrate = g_parser.IsArgSet("cal");
    if(g_parser.IsArgSet("cal_method"))
    {
        g_input.calibrate_method = g_parser.GetValueD("cal_method",0);
    }
    if(g_parser.IsArgSet("cal_man"))
    {
        g_input.cal_man = true;
        g_input.cal_man_variations = g_parser.GetValueI("cal_man",0);
        g_input.cal_man_min = g_parser.GetValueD("cal_man",1);
        g_input.cal_man_max = g_parser.GetValueD("cal_man",2);
    }
    if(g_parser.IsArgSet("cal_inf"))
    {
        g_input.cal_inf = true;
        g_input.cal_inf_variations = g_parser.GetValueI("cal_inf",0);
        g_input.cal_inf_min = g_parser.GetValueD("cal_inf",1);
        g_input.cal_inf_max = g_parser.GetValueD("cal_inf",2);
    }
    if(g_parser.IsArgSet("cal_chd"))
    {
        g_input.cal_chan = true;
        g_input.cal_chan_variations = g_parser.GetValueI("cal_chd",0);
        g_input.cal_chan_min = g_parser.GetValueD("cal_chd",1);
        g_input.cal_chan_max = g_parser.GetValueD("cal_chd",2);
    }
    if(g_parser.IsArgSet("cal_conc"))
    {
        g_input.cal_conc = true;
        g_input.cal_conc_variations = g_parser.GetValueI("cal_conc",0);
        g_input.cal_conc_min = g_parser.GetValueD("cal_conc",1);
        g_input.cal_conc_max = g_parser.GetValueD("cal_conc",2);
    }


    g_input.pressureiters = g_parser.IsArgSet("flatcor")? 8:0;

    g_input.mult_runoff = 1.0;
    if (g_parser.IsArgSet("mult_runoff")) {
        g_input.mult_runoff = g_parser.GetValueD("mult_runoff",0);
    }

    if (g_parser.IsArgSet("bath"))
    {
        g_input.do_bath = true;
        if (g_parser.GetValue("bath", 0) != "")
        {
            g_input.bath_gradient = g_parser.GetValueD("bath", 0);
        }
        if (g_parser.GetValue("bath", 1) != "")
        {
            g_input.bath_distance = g_parser.GetValueD("bath", 1);
        }
    }

    g_input.do_refine = g_parser.IsArgSet("refine") || (g_parser.IsArgSet("sim") && !g_parser.IsArgSet("noautorefine"));
    g_input.sim = g_parser.IsArgSet("sim");
    g_input.dynamic = g_parser.IsArgSet("dynamic");
#if FF_CLI_GPU
    g_input.use_gpu = (g_parser.IsArgSet("gpu") || g_parser.IsArgSet("gpudevice"))? 1 : 0;
    g_input.gpu_device = g_parser.IsArgSet("gpudevice")? (int)(g_parser.GetValueD("gpudevice",0)) : -1;
    g_input.gpu_exact = g_parser.IsArgSet("gpuexact")? 1 : 0;
    g_input.gpu_lts = g_parser.IsArgSet("gpults")? 1 : 0;
    g_input.gpu_subgrid = g_parser.IsArgSet("gpusubgrid")? g_parser.GetValueI("gpusubgrid",0) : 0;
    g_input.gpu_uniform = g_parser.IsArgSet("gpuuniform")? 1 : 0;
#endif
    g_input.whinitial = g_parser.GetValueD("whinitial",0);
    g_input.whinitial_set = g_parser.IsArgSet("whinitial");
    g_input.timeslice = -1;
    if(g_parser.IsArgSet("timeslice"))
    {
        g_input.timeslice = g_parser.GetValueD("timeslice",0);
    }
    g_input.do_cache = 1;
    g_input.do_sdt = 1;
    g_input.time_total = g_parser.GetValueD("dynamic",0) * 3600.0; //convert to hours
    g_input.count_report = g_parser.GetValueD("dynamic",1);
    g_input.scale_sg_req= g_parser.GetValueD("dynamic",2);
    if(g_parser.IsArgSet("dyn_nocache"))
    {
        g_input.do_cache = false;
    }
    if(g_parser.IsArgSet("dyn_nosdt"))
    {
        g_input.do_sdt = false;
    }
    g_input.do_cache_limited_momentum = g_parser.IsArgSet("dynlimitedmomentum")? 1 : 0;
    g_input.cache_sens = 1.0;
    if(g_parser.IsArgSet("dyncachingsens"))
    {
        g_input.cache_sens = std::min(100.0,std::max(0.01,(double)(g_parser.GetValueD("dyncachingsens",0))));
    }
    g_input.kinematic_frac = 0.0;
    if(g_parser.IsArgSet("dynkinematicrunoff"))
    {
        g_input.kinematic_frac = std::min(1.0,std::max(0.0,(double)(g_parser.GetValueD("dynkinematicrunoff",0))));
    }
    g_input.do_depth_refine = g_parser.IsArgSet("dyndepthrefine")? 1 : 0;

    g_input.dt_set = false;
    if(g_parser.IsArgSet("dt"))
    {
        g_input.dt_set = true;
        g_input.dt = std::max(1e-6,g_parser.GetValueD("dt" ,0));
    }
    g_input.dtmin_set = false;
    if(g_parser.IsArgSet("dtmin"))
    {
        g_input.dtmin_set = true;
        g_input.dtmin= std::max(1e-6,g_parser.GetValueD("dtmin" ,0));
    }
    return FF_PREP_CONTINUE;
}

//-raf: rainfall analysis fraction
//relief of the domain (95th - 2nd percentile of the elevation, on a sample of the cells), measured before the rainfall
//thread starts (later steps change the elevation model while that thread runs)
inline int FFPrepDomainRelief(FFPrepContext &ctx)
{
    FFInputs &g_input = ctx.g_input;
    if(!g_input.DEM)
    {
        return FF_PREP_CONTINUE;
    }
    GeoMapf * dem = g_input.DEM.get();
    long long n = (long long)dem->nrRows() * (long long)dem->nrCols();
    int step = (int)std::max(1LL,(long long)std::sqrt((double)n / 250000.0));
    std::vector<float> z;
    z.reserve(300000);
    for(int r = 0; r < dem->nrRows(); r += step)
    {
        for(int c = 0; c < dem->nrCols(); c += step)
        {
            float v = dem->data[r][c];
            if(!pcr::isMV(v) && std::isfinite(v))
            {
                z.push_back(v);
            }
        }
    }
    if(z.size() >= 10)
    {
        size_t i02 = (size_t)(0.02 * (double)(z.size() - 1)), i95 = (size_t)(0.95 * (double)(z.size() - 1));
        std::nth_element(z.begin(),z.begin() + i02,z.end());
        float lo = z[i02];
        std::nth_element(z.begin(),z.begin() + i95,z.end());
        ctx.dem_relief_m = std::max(0.0,(double)(z[i95] - lo));
    }
    return FF_PREP_CONTINUE;
}

inline int FFPrepRainOptions(FFPrepContext &ctx)
{
    ArgParser &g_parser = ctx.g_parser;
    FFInputs &g_input = ctx.g_input;

    //do we have a temporal rainfall input?
    //Could be multi-band tif file, or adress of a csv file containing values or maps

    //rainfall analysis fraction
    if(g_parser.IsArgSet("raf"))
    {
        g_input.raf = g_parser.GetValueD("raf",0);
    }
    return FF_PREP_CONTINUE;
}

//numerical settings, -dfhydro, output directory
inline int FFPrepNumerics(FFPrepContext &ctx)
{
    ArgParser &g_parser = ctx.g_parser;
    FFInputs &g_input = ctx.g_input;

    g_input.delta = 0.001;
    if(g_parser.IsArgSet("delta"))
    {
        g_input.delta = g_parser.GetValueD("delta",0);
    }

    if(g_parser.IsArgSet("dfhydro"))
    {

        GeoMapf * mapn = g_input.DEM->GetCopy();
        do_algo_demhydro(mapn->data[0],g_input.DEM->nrCols(), g_input.DEM->nrRows(),g_input.DEM->data[0],0.01,100);
        FFPrepSetDEM(ctx,std::shared_ptr<GeoMapf>(mapn));
    }

    if(g_parser.IsArgSet("quality"))
    {
        g_input.accuracy_setting = g_parser.GetValueD("quality",0);
    }
    if(g_parser.IsArgSet("difc"))
    {
        g_input.diffusivity_coefficient = g_parser.GetValueD("difc",0);
    }

    if(g_parser.IsArgSet("outdir"))
    {
        g_input.ff_input_out_dir = g_parser.GetValue("outdir",0);
    }
    if(g_input.ff_input_out_dir.size() > 0)
    {
        if(!(g_input.ff_input_out_dir[g_input.ff_input_out_dir.size()-1] == '/' || g_input.ff_input_out_dir[g_input.ff_input_out_dir.size()-1] == '\\'))
        {
            g_input.ff_input_out_dir += '/';
        }
    }
    return FF_PREP_CONTINUE;
}

//base flow, channel water height, check for water input, observed flood threshold
inline int FFPrepWaterChecks(FFPrepContext &ctx)
{
    ArgParser &g_parser = ctx.g_parser;
    FFInputs &g_input = ctx.g_input;

    if(g_parser.IsArgSet("baseflow"))
    {
        g_input.do_qbase = true;
        g_input.qbase_val = g_parser.GetValueD("baseflow",0);
    }

    if(g_parser.IsArgSet("nochanwh"))
    {
        g_input.do_chan_wh = false;
    }

    //should we cache some maps?
    //DEM, MAN, INFIL, RAIN
    //if they are downloaded, put in public cache,
    //if they are uploaded by user, put in private cache


    if(g_parser.IsArgSet("nowcheck"))
    {
        FF::coutI << "check simulation skip due to no water input " << std::endl;
        bool has_win = false;

        for(int r = 0; r < g_input.RAIN->nrRows();r++)
        {
            for(int c = 0; c < g_input.RAIN->nrCols();c++)
            {
                if(g_input.RAIN->data[r][c] > 1e-3)
                {
                    has_win = true;
                    break;
                }
            }
            if(has_win)
            {
                break;
            }
        }
        if(has_win)
        {
            g_input.nowater =false;
        }else{
            g_input.nowater=true;
        }
    }
    //check for other water sources, qin is already added to rainfall map anyway, same with bcond
    if( g_parser.IsArgSet("refine") || g_parser.IsArgSet("ocean")) // || g_parser.IsArgSet("qin") ||g_parser.IsArgSet("bcond")
    {
        g_input.nowater = false;
    }
    if(g_input.nowater)
    {
        FF::coutI << "No water check active, and no water sources found, skipping simulation" <<std::endl;
    }




    if(g_parser.IsArgSet("obs_flood_wh"))
    {
        g_input.wh_threshold = g_parser.GetValueD("obs_flood_wh",0);
    }
    return FF_PREP_CONTINUE;
}

#endif // FFPREPOPTIONS_H
