#ifndef CALLMODEL_CPP
#define CALLMODEL_CPP


#include "../common/defines.h"
#include "cl/clargparser.h"
#include "map/map.h"
#include "../util/stringutil.h"
#include <memory>
#include "../algorithms/rasteralgorithms/rasterstatistics.h"
#include "rasteralgorithms/cascaderefine.h"
#include "../math/optimization/optimization.h"
#include "applyhydrology.h"

//run the models for the cli tool
//input data is in climodelinputs.h





//the pre-calibrated Manning multiplier of the rivers (-precalib) as one value for the 1D channels of the dynamic model,
//whose channel roughness is one value: the geometric mean over the channel cells (1 without pre-calibration)
inline float FFPrecalibChannelManningMean(FFInputs & g_input)
{
    if(!g_input.ff_precalib_MAN || !g_input.ff_ret_CHW)
    {
        return 1.0f;
    }
    GeoMapf * PM = g_input.ff_precalib_MAN.get();
    double sl = 0.0;
    long long n = 0;
    for(int r = 0; r < PM->nrRows() && r < g_input.ff_ret_CHW->nrRows(); r++)
    {
        for(int c = 0; c < PM->nrCols() && c < g_input.ff_ret_CHW->nrCols(); c++)
        {
            float pm = PM->data[r][c], w = g_input.ff_ret_CHW->data[r][c];
            if(!pcr::isMV(pm) && std::isfinite(pm) && pm > 0.0f && !pcr::isMV(w) && w > 0.0f)
            {
                sl += std::log(std::min(10.0f,std::max(0.1f,pm)));
                n++;
            }
        }
    }
    float m = n > 0 ? (float)std::exp(sl / (double)n) : 1.0f;
    FF::coutI << "Pre-calibration: channel Manning multiplier of the dynamic model " << m << " (mean over " << n << " channel cells)" << std::endl;
    return m;
}

inline bool CLIRunModelFastFlood(FFInputs & g_input)
{
    if(g_input.dx < 0.5f && g_input.DEM != nullptr && std::fabs(g_input.DEM->North()) <= 90.0)
    {
        double est_dx = g_input.DEM->CellSizeXApproximateMeters();
        if(est_dx < 0.5)
        {
            float ymin = g_input.DEM->North();
            float ymax = g_input.DEM->North() + (((float)g_input.DEM->Rows()) * g_input.DEM->cellSizeY());
            est_dx = std::fabs(g_input.DEM->cellSizeX()) * 111321.0 * std::cos(0.5 * (ymin + ymax) * 3.141592653589793 / 180.0);
        }
        g_input.dx = est_dx;
        g_input.dxorg = est_dx;
    }

    InputPrepareApplyHydrology(g_input);
    // the pre-calibrated Manning multiplier of the rivers, for the 1D channel roughness of the steady model
    FastFloodOptions & o = *g_input.ff_options;
    o.precalib_man = g_input.ff_precalib_MAN && g_input.DEM && g_input.ff_precalib_MAN->nrRows() == g_input.DEM->nrRows()
            && g_input.ff_precalib_MAN->nrCols() == g_input.DEM->nrCols() ? g_input.ff_precalib_MAN.get() : nullptr;
    //the reach slope of the cross sections follows the water surface: the carved bed depth is added back
    o.reach_height_add = g_input.BATHDEPTH? g_input.BATHDEPTH.get() : nullptr;
    // the permanent water for the river splits, in case the model routing is the first on this grid
    o.riversplit.mask = g_input.BATHDEPTH? g_input.BATHDEPTH.get() : nullptr;
    // the mapped waterways keep a water level in the pre-distribution also below its drainage area threshold
    o.predist_waterway = g_input.WATERWAY? g_input.WATERWAY.get() : nullptr;
    // the depressions drawn by the user are stored with water, never filled
    o.user_depr = g_input.USERDEPR? g_input.USERDEPR.get() : nullptr;

    g_input.culvert_qtot.assign(g_input.culvert_qmax.size(), 0.0f);
    g_input.culvert_qmaxmodel.assign(g_input.culvert_qmax.size(), 0.0f);
    g_input.reservoir_qtot.assign(g_input.reservoir_capacity.size(), 0.0f);
    g_input.reservoir_volume_out.assign(g_input.reservoir_capacity.size(), 0.0f);

    //run model
    ff_do_algo_fastflood(

        g_input.ff_ret_WH->data[0],   //ret wh
        g_input.DEM->data[0],  //input dem
        g_input.MANNING->data[0],  //input manning
        g_input.RAIN->data[0],  //input rainfall

        g_input.has_channels? g_input.ff_ret_CHW->data[0] : 0,  //input channel width
        g_input.has_channels? g_input.ff_ret_CHH->data[0] : 0, //input channel depth

        g_input.ff_ret_WH->nrCols(),
        g_input.ff_ret_WH->nrRows(),

        g_input.dx,

        g_input.duration,

        g_input.do_depr_compensate,
        false,

        1 + g_input.pressureiters,
        g_input.quality_p,
        70 + 10 * g_input.accuracy_setting,

        g_input.delta,
        g_input.diffusivity_coefficient,
        g_input.man_chan * (float)(g_input.mult_man),   // the channel roughness follows -mult_man too

        g_input.ff_ret_Q->data[0],
        0,

        g_input.do_ocean_boundary,
        g_input.ocean_boundary_value,

        //reservoirs etc..
        g_input.reservoir_qmax.size() == 0?0:1,
        g_input.reservoir_qmax.size(),
        g_input.reservoir_qmax.size() == 0?0:g_input.reservoir_points.data(),
        g_input.reservoir_qmax.size() == 0?0:g_input.reservoir_slengths.data(),
        g_input.reservoir_qmax.size() == 0?0:g_input.reservoir_ptype.data(),
        g_input.reservoir_qmax.size() == 0?0:g_input.reservoir_incap.data(),
        g_input.reservoir_qmax.size() == 0?0:g_input.reservoir_capacity.data(),

        //qdetailed out
        1,
        g_input.ff_ret_B->data[0],
        g_input.ff_ret_L->data[0],
        g_input.ff_ret_VAVG->data[0],
        g_input.ff_ret_SS->data[0],

        g_input.conc_mult,

        //base discharge
        g_input.do_qbase,
        g_input.qbase_val,
        g_input.do_qbase? g_input.ff_ret_QB->data[0]:0,

        1,
        0.0, //km of drainage area before doing ldd4

        g_input.CHDEM != nullptr? g_input.CHDEM->data[0]:0,  //channelized DEM

        //culverts
        g_input.culvert_qmax.size(),
        g_input.culvert_qmax.size() == 0? 0:g_input.culvert_qmax.data(), //std::vector<float> q_culvert -> g_input.q_culvert.size() == 0? 0:g_input.q_culvert.data()
        g_input.culvert_qmax.size() == 0? 0:g_input.culvert_eff.data(),
        g_input.culvert_qmax.size() == 0? 0:g_input.culvert_r1.data(),
        g_input.culvert_qmax.size() == 0? 0:g_input.culvert_c1.data(),
        g_input.culvert_qmax.size() == 0? 0:g_input.culvert_r2.data(),
        g_input.culvert_qmax.size() == 0? 0:g_input.culvert_c2.data(),

        //new cross sections and new manning?
        1,
        1,

        //stormdrain raster
        0,

        1,
        g_input.ff_ret_VX->data[0],
        g_input.ff_ret_VY->data[0],
        g_input.do_chan_wh,
        g_input.vals_da_cond.size(), //n_sources
        g_input.vals_da_cond.size() == 0? 0:g_input.vals_da_cond.data(), //val_sources (drainage area in km2)
        g_input.vals_da_cond.size() == 0? 0:g_input.r_da_cond.data(), //row_sources
        g_input.vals_da_cond.size() == 0? 0:g_input.c_da_cond.data(), //col_sources
        g_input.timeslice,
        g_input.DEMMON->data[0],
        g_input.DA_SOURCE_PIX->data[0],
        g_input.noqfregion_rmin,
        g_input.noqfregion_rmax,
        g_input.noqfregion_cmin,
        g_input.noqfregion_cmax,
        g_input.DEMNOSHAPES == nullptr? 0:g_input.DEMNOSHAPES->data[0],
        g_input.do_wave,
        g_input.wave_h,
        g_input.wave_freq,
        g_input.culvert_qmax.size() == 0? 0:g_input.culvert_qtot.data(),
        g_input.culvert_qmax.size() == 0? 0:g_input.culvert_qmaxmodel.data(),
        g_input.reservoir_capacity.size() == 0? 0:g_input.reservoir_qtot.data(),
        g_input.reservoir_capacity.size() == 0? 0:g_input.reservoir_volume_out.data(),
        g_input.DEM->north(),
        g_input.DEM->west(),
        g_input.DEM->cellSizeX(),
        g_input.DEM->cellSizeY(),
        g_input.ff_ret_AT? g_input.ff_ret_AT->data[0] : nullptr, //arrival time (hours)
        (float)(g_input.wh_threshold), //water height for the arrival time (m)
        &o //the settings of the run
    );
    // the pre-calibration map belongs to this run
    o.precalib_man = nullptr;

    if(g_input.do_vout)
    {
        for(int r = 0; r < g_input.DEM->nrRows();r++)
        {
            for(int c = 0; c < g_input.DEM->nrCols();c++)
            {
                if(!pcr::isMV(g_input.DEM->data[r][c]))
                {
                    g_input.ff_ret_VMAX->data[r][c] = std::sqrt(g_input.ff_ret_VX->data[r][c] *g_input.ff_ret_VX->data[r][c] + g_input.ff_ret_VY->data[r][c]*g_input.ff_ret_VY->data[r][c] );
                }
            }
        }
    }

    return true;

}

inline bool CLIRunModelFullFlood(FFInputs & g_input)
{
    if(g_input.dx < 0.5f && g_input.DEM != nullptr && std::fabs(g_input.DEM->North()) <= 90.0)
    {
        double est_dx = g_input.DEM->CellSizeXApproximateMeters();
        if(est_dx < 0.5)
        {
            float ymin = g_input.DEM->North();
            float ymax = g_input.DEM->North() + (((float)g_input.DEM->Rows()) * g_input.DEM->cellSizeY());
            est_dx = std::fabs(g_input.DEM->cellSizeX()) * 111321.0 * std::cos(0.5 * (ymin + ymax) * 3.141592653589793 / 180.0);
        }
        g_input.dx = est_dx;
        g_input.dxorg = est_dx;
    }

    //the dynamic model takes the storm water drainage as an explicit sink, not as extra infiltration
    g_input.swd_explicit = true;
    InputPrepareApplyHydrology(g_input);

    float whinitial = 0.0;
    if(g_input.whinitial_set)
    {
        whinitial = g_input.whinitial;
    }
    FF::coutI << "Do dynamic simulation " << std::endl;

    //dem of the dynamic model: the dem of the steady model (with all user edits: elevation and building polygons,
    //barriers, burned water), plus the river profile filter (dfriver), which removes bridges and other obstacles from
    //the river beds. The other conditioning of the steady model (burned waterways, hydrocut, channel shapes) only steers
    //its flow directions; in 2D it would add conveyance next to the 1D channels, and culverts are modeled explicitly.
    //Depressions are not filled: the 2D model stores water in them, as the depression compensation of the steady model.
    std::shared_ptr<GeoMapf> dem_dyn = g_input.DEM->GetCopySP();
    if(g_input.DEMRIVERDELTA && g_input.DEMRIVERDELTA->nrRows() == dem_dyn->nrRows() && g_input.DEMRIVERDELTA->nrCols() == dem_dyn->nrCols())
    {
        for(int r = 0; r < dem_dyn->nrRows(); r++)
        {
            for(int c = 0; c < dem_dyn->nrCols(); c++)
            {
                if(!pcr::isMV(dem_dyn->data[r][c]) && !pcr::isMV(g_input.DEMRIVERDELTA->data[r][c]))
                {
                    dem_dyn->data[r][c] += std::min(0.0f,g_input.DEMRIVERDELTA->data[r][c]);
                }
            }
        }
    }

    //culverts and reservoirs, the same as for the steady model
    g_input.culvert_qtot.assign(g_input.culvert_qmax.size(), 0.0f);
    g_input.culvert_qmaxmodel.assign(g_input.culvert_qmax.size(), 0.0f);
    g_input.reservoir_qtot.assign(g_input.reservoir_capacity.size(), 0.0f);
    g_input.reservoir_volume_out.assign(g_input.reservoir_capacity.size(), 0.0f);

    //outputs of the steady model that the dynamic model does not produce
    FF::coutI << "Dynamic model: channel width, length, mean velocity and sediment outputs (cbout, clout, vupout, ssout) are not computed by the dynamic model" << std::endl;

    float time_total = g_input.time_total;
    int count_report = g_input.count_report;
    double scale_sg_req= g_input.scale_sg_req;
    int do_cache = g_input.do_cache;
    int do_sdt = g_input.do_sdt;

    //the state of the dynamic model of this run: its maps are freed when the run ends (also when it stops early)
    std::unique_ptr<FF_FULLFLOODT> state = std::make_unique<FF_FULLFLOODT>();
    FF_FULLFLOODT & FULLFLOOD = *state;
    struct FreeState { FF_FULLFLOODT & s; ~FreeState() { FullFloodCleanState(s); } } free_state{FULLFLOOD};

    FullFloodInitState(FULLFLOOD,
                g_input.ff_ret_WH->data[0],   //ret wh
                g_input.ff_ret_VXD->data[0],   //ret vy
                g_input.ff_ret_VYD->data[0],   //ret vx
                g_input.ff_ret_QD->data[0],   //ret Q
                dem_dyn->data[0],  //input dem
                g_input.MANNING->data[0],  //input manning
                g_input.RAIN->data[0],  //input rainfall

                g_input.has_channels? g_input.ff_ret_CHW->data[0] : 0,  //input channel width
                g_input.has_channels? g_input.ff_ret_CHH->data[0] : 0, //input channel depth

                g_input.ff_ret_WH->nrCols(),
                g_input.ff_ret_WH->nrRows(),

                g_input.dx,

                g_input.duration,

                g_input.do_depr_compensate ,
                false,

                1,
                g_input.quality_p,
                70 + 10 * g_input.accuracy_setting,

                g_input.delta,
                g_input.diffusivity_coefficient,
                g_input.man_chan * (float)(g_input.mult_man) * FFPrecalibChannelManningMean(g_input),   // the channel roughness follows -mult_man too, and the pre-calibration: one value for the 1D channels of the dynamic model

                g_input.ff_ret_Q->data[0],
                0,

                g_input.do_ocean_boundary,
                g_input.ocean_boundary_value,

                //reservoirs etc..
                g_input.reservoir_qmax.size() == 0?0:1,
                g_input.reservoir_qmax.size(),
                g_input.reservoir_qmax.size() == 0?0:g_input.reservoir_points.data(),
                g_input.reservoir_qmax.size() == 0?0:g_input.reservoir_slengths.data(),
                g_input.reservoir_qmax.size() == 0?0:g_input.reservoir_ptype.data(),
                g_input.reservoir_qmax.size() == 0?0:g_input.reservoir_incap.data(),
                g_input.reservoir_qmax.size() == 0?0:g_input.reservoir_capacity.data(),

                //qdetailed out
                1,
                g_input.ff_ret_B->data[0],
                g_input.ff_ret_L->data[0],
                g_input.ff_ret_VAVG->data[0],
                g_input.ff_ret_SS->data[0],

                g_input.conc_mult,

                //base discharge
                g_input.do_qbase,
                g_input.qbase_val,
                g_input.do_qbase? g_input.ff_ret_QB->data[0]:0,

                1,
                0.0,

                g_input.CHDEM != nullptr? g_input.CHDEM->data[0]:0,  //channelized DEM

                //culverts
                g_input.culvert_qmax.size(),
                g_input.culvert_qmax.size() == 0? 0:g_input.culvert_qmax.data(),
                g_input.culvert_qmax.size() == 0? 0:g_input.culvert_eff.data(),
                g_input.culvert_qmax.size() == 0? 0:g_input.culvert_r1.data(),
                g_input.culvert_qmax.size() == 0? 0:g_input.culvert_c1.data(),
                g_input.culvert_qmax.size() == 0? 0:g_input.culvert_r2.data(),
                g_input.culvert_qmax.size() == 0? 0:g_input.culvert_c2.data(),

                //new cross sections and new manning?
                1,
                1,

                //stormdrain raster (drainage capacity, mm/h)
                g_input.SWDRATE? g_input.SWDRATE->data[0] : 0,

                1,
                g_input.ff_ret_VX->data[0],
                g_input.ff_ret_VY->data[0],

                0.0,0.0,0.0,0.0, //chnanel a,b,c,d,
                g_input.ff_ret_WHMAX->data[0],
                g_input.ff_ret_VMAX->data[0],
                g_input.ff_ret_AT->data[0],
                whinitial,
                do_cache,
                do_sdt,
                8,
                g_input.GradX1->data[0],
                g_input.GradX2->data[0],
                g_input.GradY1->data[0],
                g_input.GradY2->data[0]
            );

            //momentum of cached supercells with the local inertial approximation (off by default)
            FULLFLOOD.cache_limited_momentum = g_input.do_cache_limited_momentum >= 1;
            //caching sensitivity, kinematic thin flow and refinement of smooth deep water
            FULLFLOOD.cache_sens = g_input.cache_sens;
            FULLFLOOD.kinematic_frac = (float)(g_input.kinematic_frac);
            FULLFLOOD.refine_smooth_coarse = !(g_input.do_depth_refine >= 1);
            //arrival time: the same flood threshold as used elsewhere (option -obs_flood_wh)
            FULLFLOOD.at_threshold = (float)(std::max(0.001,g_input.wh_threshold));

            // the cell size in meters: on a geographic grid CellSize() is in degrees, which gave a time step of ~0.001 s
            float dx = (g_input.dx > 0.0)? (float)std::fabs(g_input.dx) : g_input.ff_ret_WH->CellSize();
            float dt = 30.0 * dx/10.0;//in seconds
            if(g_input.dt_set)
            {
                dt = std::max(1e-6,g_input.dt);
            }
            float dt_min = 0.05 * dt/2.5;
            if(g_input.dt_set)
            {
                dt_min= std::max(1e-6,g_input.dtmin);
            }
            int dynamic_steps = std::max(1,(int)(time_total/dt));
            double steps_per_history = std::max(1.0,((double)(dynamic_steps)/((double)(count_report))));

            FF::coutI << "run "<< dynamic_steps << " steps, total time: "<< time_total << " timestep: "<< dt << std::endl;
#if FF_HAS_FULLFLOOD_GPU
            //the GPU solver (option -gpu), the state stays on the GPU, results are read at the output moments
            std::unique_ptr<FFGpuFlood> gpu;
            if(g_input.use_gpu)
            {
                std::string note = FFGpuSelectDevice(g_input.gpu_device);
                if(!note.empty())
                {
                    FF::coutI << note << std::endl;
                }
                FFGpuOptions gopt;
                gopt.exact = g_input.gpu_exact >= 1;
                gopt.local_timestep = g_input.gpu_lts >= 1;
                gopt.subgrid = g_input.gpu_subgrid;
                gopt.adaptive = g_input.gpu_uniform == 0;
                gpu = std::make_unique<FFGpuFlood>();
                std::string gerr;
                if(gpu->Init(FULLFLOOD,gopt,gerr))
                {
                    FF::coutI << gpu->Log() << std::endl;
                    FF::coutI << "The dynamic model runs on the GPU" << std::endl;
                }else
                {
                    FF::coutI << "The GPU solver is not used: " << gerr << ", the dynamic model runs on the CPU" << std::endl;
                    gpu.reset();
                }
            }
#endif
            auto t_dyn0 = std::chrono::steady_clock::now();
            int i_rep = 0;
            int i_out = 0;
            for(int i = 0; i < dynamic_steps; i++)
            {
                if(FFRunStopped())
                {
                    return false;
                }
#if FF_HAS_FULLFLOOD_GPU
                if(gpu)
                {
                    std::string gerr;
                    if(!gpu->Step(FULLFLOOD,dt,0.1,dt_min,gerr))
                    {
                        FF::coutE << "GPU solver: " << gerr << std::endl;
                        return false;
                    }
                    FF::cout << gpu->Log() << std::endl;
                }else
#endif
                {
                    do_algo_fullflood_step_onstate(FULLFLOOD,dt,0.1,dt_min,0.1,steps_per_history,scale_sg_req, g_input.use_openmp, g_input.do_flow);
                    //the water balance of the step, for the chart of the run (common/ffrun.h)
                    FF_INFO(FFSeriesLine("Water balance",FFWaterBalanceRow(FULLFLOOD.balance)));
                }
                //should we write output?

                {
                    g_input.TimeSeries_t.push_back(((double)(i)) * dt/3600.0);
                    g_input.TimeSeries_q.push_back(FULLFLOOD.qout);
                }

                if( ((i_out) < (((double)(i))/steps_per_history)) && FULLFLOOD.step > 0)
                {

                    i_out ++;
#if FF_HAS_FULLFLOOD_GPU
                    if(gpu)
                    {
                        gpu->Download(FULLFLOOD,true,true);
                    }
#endif

                   if(g_input.do_whout)
                   {
                       SaveMapTimeStep(i_rep,g_input.ff_ret_WH.get(),g_input.ff_input_out_dir,g_input.name_whout);

                   }
                   if(g_input.do_vout)
                   {
                       SaveMapTimeStep(i_rep,g_input.ff_ret_VXD.get(),g_input.ff_input_out_dir,g_input.name_vout,"vx");
                       SaveMapTimeStep(i_rep,g_input.ff_ret_VYD.get(),g_input.ff_input_out_dir,g_input.name_vout,"vy");
                   }

                   if(g_input.do_qout)
                   {
                       SaveMapTimeStep(i_rep,g_input.ff_ret_QD.get(),g_input.ff_input_out_dir,g_input.name_qout);
                   }

                   i_rep = i_rep + 1;
                   FF::coutI << "progress: " << 100.0 * ((float)i_rep)/((float) count_report) << "%" << std::endl;
                }
            }
#if FF_HAS_FULLFLOOD_GPU
            if(gpu)
            {
                gpu->Download(FULLFLOOD,true,true);
                gpu->DownloadStructures(FULLFLOOD);
                FF::coutI << "GPU solver: " << gpu->Seconds() << " s for the steps" << std::endl;
                gpu.reset();
            }
#endif
            FF::coutI << "Dynamic model: " << std::chrono::duration<double>(std::chrono::steady_clock::now() - t_dyn0).count() << " s" << std::endl;
            //results of the culverts and reservoirs, as returned by the steady model
            FULLFLOOD.GetStructureResults(g_input.culvert_qtot.size() == 0? nullptr : g_input.culvert_qtot.data(),
                                             g_input.culvert_qmaxmodel.size() == 0? nullptr : g_input.culvert_qmaxmodel.data(),
                                             g_input.reservoir_qtot.size() == 0? nullptr : g_input.reservoir_qtot.data(),
                                             g_input.reservoir_volume_out.size() == 0? nullptr : g_input.reservoir_volume_out.data());



    return true;

}

inline bool CLIRunModelRefine(FFInputs & g_input)
{
    //get high-res elevation model
    GeoMapf * dem_hr = g_input.DEMREFINE.get();

    //get low-res water height
    GeoMapf * wh_lr = nullptr;
    if(g_input.WHREFINE == nullptr)//wh_lrs != "<whout>")
    {
        if(g_input.dynamic)
        {
            FF::coutI << "use whmax from dynamic for refine"<<std::endl;
            wh_lr = g_input.ff_ret_WHMAX->GetCopy();
        }else
        {
            FF::coutI << "use whmax from fastflood for refine"<<std::endl;
            wh_lr = g_input.ff_ret_WH->GetCopy();
        }
    }else{
        FF::coutI << "use whmax from custom input for refine"<<std::endl;
        wh_lr = g_input.WHREFINE.get();
    }

    //writeRaster(*wh_lr,"wh_lrinit.tif");

    //add the bcond (optional) to the wh

    if(g_input.BCONDWHMAP)
    {
        for(int r = 0; r < wh_lr->nrRows(); r++)
        {
            for(int c = 0; c < wh_lr->nrCols(); c++)
            {
                wh_lr->data[r][c] += g_input.BCONDWHMAP->data[r][c];
            }
        }

    }
    bool has_ocean = g_input.do_ocean_boundary || g_input.do_wave;
    float oceanlevel = g_input.ocean_boundary_value ;

    GeoMapf * manning_hr = g_input.MANNINGREFINE ? g_input.MANNINGREFINE.get() : g_input.MANNING.get();

    //writeRaster(*dem_hr,"dem_hr.tif");
    //writeRaster(*wh_lr,"wh_lr.tif");


    if (g_input.culvert_qmax.size() == 0) {
        g_input.ff_ret_WHREF = std::shared_ptr<GeoMapf>(CascadeRefine(wh_lr,dem_hr,g_input.accuracy_setting,has_ocean,
            oceanlevel, g_input.do_wave, (float)g_input.wave_h, (float)g_input.wave_freq, manning_hr));
    }else
    {
        g_input.ff_ret_WHREF = std::shared_ptr<GeoMapf>(CascadeRefineCulverts(wh_lr,dem_hr,g_input.accuracy_setting,has_ocean,
                oceanlevel,g_input.culvert_qmax.size(),
                g_input.culvert_qmax.size() == 0? 0:g_input.culvert_qmax.data(),
                g_input.culvert_qmax.size() == 0? 0:g_input.culvert_eff.data(),
                g_input.culvert_r1.size() == 0? 0:g_input.culvert_r1.data(),
                g_input.culvert_c1.size() == 0? 0:g_input.culvert_c1.data(),
                g_input.culvert_r2.size() == 0? 0:g_input.culvert_r2.data(),
                g_input.culvert_c2.size() == 0? 0:g_input.culvert_c2.data(),
                g_input.do_wave, (float)g_input.wave_h, (float)g_input.wave_freq, manning_hr));
    }

    FF::coutI << "final result size " << g_input.ff_ret_WHREF->Cols() << " " << g_input.ff_ret_WHREF->Rows()<<std::endl;


    /*GeoMapf *wh_hr = dem_hr->GetCopy0();
    GeoMapf *wh_hr2 = dem_hr->GetCopy0();

    FF::coutI << "flood_lr : " << MapAverageRedRP(wh_lr ) << std::endl;
    //warp the water heights using nearest
    WarpMapToTarget({wh_hr2},{wh_lr},"nearest");

    FF::coutI << "flood_hrpre : " << MapAverageRedRP(wh_hr2) << std::endl;

    bool has_ocean = g_input.do_ocean_boundary;
    float oceanlevel = g_input.ocean_boundary_value ;

    FF::coutI << "Apply refinement methodology "<< std::endl;
    //then apply the refinement model
    do_algo_upscale(wh_hr->data[0],
                    wh_hr->nrCols(),
                    wh_hr->nrRows(),
                    dem_hr->data[0],
                    0.0,
                    0.0,
                    wh_hr->cellSizeX(),
                    wh_hr->cellSizeY(),
                    wh_hr2->data[0],
                    wh_hr2->nrCols(),
                    wh_hr2->nrRows(),
                    0.0,
                    0.0,
                    wh_hr2->cellSizeX(),
                    wh_hr2->cellSizeY(),
                    10 + g_input.accuracy_setting * 60,
                    0.15,
                    has_ocean,
                    oceanlevel);

    FF::coutI << "flood_hrpost : " << MapAverageRedRP(wh_hr) << std::endl;
    //set results
    delete wh_hr2;
    delete dem_hr;
    delete wh_lr;
    g_input.ff_ret_WHREF = std::shared_ptr<GeoMapf>(new GeoMapf(std::move(*wh_hr)));*/


    return true;

}



inline int CLIRunModelCalibrate(FFInputs & g_input)
{

    //Do an error minimization
    //with our own error function

    std::vector<std::shared_ptr<GeoMapf>> results_floodmaps = {};
    std::vector<std::shared_ptr<GeoMapf>> results_dischargemaps = {};

    double frac_calib_floodextent = 1.0;
    size_t n_calib_floodextent = 0;
    size_t n_calib_floodextentd = 0;

    if(g_input.ff_cal_FE)
    {
        for(int r = 0; r < g_input.ff_cal_FE->nrRows(); r++)
        {
            for(int c = 0; c < g_input.ff_cal_FE->nrCols(); c++)
            {
                n_calib_floodextent++;
                if(!pcr::isMV(g_input.ff_cal_FE->data[r][c]))
                {
                    n_calib_floodextentd ++;
                }
            }
        }
        frac_calib_floodextent = ((double)(n_calib_floodextent))/((double)(std::max((size_t)1,n_calib_floodextentd)));
    }

    //NOTE: THIS FUNCTION IS MEANT TO BE CALLED IN PARALLEL!!!
    auto f = [&g_input,  &results_floodmaps, &results_dischargemaps](std::vector<double> params){
        //now, we want to keep track of all tried simulations, so store them in a database

        //make our local deep copy of g_input
        //g_parser is read only, so thats fine
        FFInputs input_temp = g_input;

        //adjust input according to parameters
        if(input_temp.MANNING)
        {
            for(int r = 0; r < input_temp.MANNING->nrRows(); r++)
            {
                for(int c = 0; c < input_temp.MANNING->nrCols(); c++)
                {
                    input_temp.MANNING->data[r][c] *= params[0];
                }
            }
        }
        if(input_temp.INFILTRATION)
        {
            for(int r = 0; r < input_temp.INFILTRATION->nrRows(); r++)
            {
                for(int c = 0; c < input_temp.INFILTRATION->nrCols(); c++)
                {
                    input_temp.INFILTRATION->data[r][c] *= params[1];
                }
            }
        }
        if(input_temp.ff_ret_CHW && input_temp.ff_ret_CHH)
        {
            for(int r = 0; r < input_temp.ff_ret_CHW->nrRows(); r++)
            {
                for(int c = 0; c < input_temp.ff_ret_CHW->nrCols(); c++)
                {
                    input_temp.ff_ret_CHW->data[r][c] *= params[2];
                    input_temp.ff_ret_CHH->data[r][c] *= params[2];
                }
            }
        }
        input_temp.conc_mult *= params[3];

        //Okey, ready to run things!
        if(g_input.sim && !g_input.nowater)
        {
            if(g_input.dynamic)
            {
               CLIRunModelFullFlood(input_temp);
            }else
            {
                CLIRunModelFastFlood(input_temp);
            }
        }

        if(g_input.do_refine)
        {
            CLIRunModelRefine(input_temp);

        }

        //we also want to store all resulting floodmaps and discharge maps for later analysis

        results_floodmaps.push_back(input_temp.ff_ret_WH->GetCopySP0());
        results_dischargemaps.push_back(input_temp.ff_ret_Q->GetCopySP0());

        //now compare with the relevant observational data, and calculate the error!
        double error = 1.0;
        double error_q = 1.0;
        double error_wh = 1.0;
        if(input_temp.ff_cal_FE)
        {

            double acc_fe = 1.0 - RasterAccuracy(input_temp.ff_cal_FE.get(),input_temp.ff_ret_WH.get(),0.25);
            double kappa_fe = 1.0 - RasterCohensKappa(input_temp.ff_cal_FE.get(),input_temp.ff_ret_WH.get(),0.25);
            error = 0.5 * acc_fe + 0.5 * kappa_fe;

            FF::coutI << "Ran model, with error compared to observational data: " << error << " percentage: " << 1.0-acc_fe << " kappa: " << 1.0-kappa_fe << std::endl;
        }
        if(input_temp.ff_cal_Q)
        {

            //writeRaster(*input_temp.ff_cal_Q, "test1.tif");
            //writeRaster(*input_temp.ff_ret_Q, "test.tif");
            error_q = GetAverageFractionalDeviation(input_temp.ff_cal_Q.get(),input_temp.ff_ret_Q.get());
            FF::coutI << "Ran model, discharge error compared to observational data: " << error_q << std::endl;

        }

        if(input_temp.ff_cal_WH)
        {

            //writeRaster(*input_temp.ff_cal_Q, "test1.tif");
            //writeRaster(*input_temp.ff_ret_Q, "test.tif");
            error_wh = GetAverageFractionalDeviation(input_temp.ff_cal_WH.get(),input_temp.ff_ret_WH.get());
            FF::coutI << "Ran model, wh error compared to observational data: " << error_wh << std::endl;

        }

        return 0.5*((0.5*error_q + 0.5 * error_wh)+error);


    };

    //Run our nested cascading brute-force approach
    std::vector<double> params_best = {1.0,1.0,1.0,1.0};
    std::vector<double> errors = {};
    std::vector<std::vector<double>> params = {};

    if(MinimizeFunctionBruteForce({1.0,1.0,1.0,1.0},f,{0.5,0.5,0.5,0.5},{1.5,1.5,1.5,1.5},{g_input.cal_man_variations,g_input.cal_inf_variations,g_input.cal_chan_variations,g_input.cal_conc_variations},true,params_best,errors,params) < 0)
    {
        FF::coutI << "An error occured during the calibration procedure, closing" <<std::endl;
        return -1;
    }

    FF::coutI << "Simulation Item, Error metric, Manning Multiplier, Infiltration Multiplier, Channel dimension Multiplier, Channel velocity Multiplier"<<std::endl;

    //print optimal parameter values
    for(int i = 0; i < errors.size(); i++)
    {
        FF::coutI << "simulation " << i << "," << errors[i];
        for(int j = 0; j < params[i].size(); j++)
        {
            FF::coutI << ","<< params[i][j];
        }
        FF::coutI << std::endl;
    }

    if(g_input.do_calrepout)
    {
        std::ofstream outFile(g_input.filename_calrepout);

        if (outFile.is_open())
        {
            outFile << "Simulation Item, Error metric, Manning Multiplier, Infiltration Multiplier, Channel dimension Multiplier, Channel velocity Multiplier" << std::endl;

            for(int i = 0; i < errors.size(); i++)
            {
                outFile << "simulation " << i << "," << errors[i];
                for(int j = 0; j < params[i].size(); j++)
                {
                    outFile << "," << params[i][j];
                }
                outFile << std::endl;
            }

            outFile.close();
        }
        else
        {
            // Optional: Handle the error if the file cannot be opened
            FF::coutI << "Error: Unable to open file " << g_input.filename_calrepout << " for writing." << std::endl;
        }
    }

    return 0;


}

inline int CLIRunModel(FFInputs & g_input)
{




    if(g_input.do_calibrate)
    {
        if(CLIRunModelCalibrate(g_input)< 0)
        {
            return -1;
        }
    }else
    {
        //Okey, ready to run things!
        if(g_input.sim && !g_input.nowater)
        {
            if(g_input.dynamic)
            {
               CLIRunModelFullFlood(g_input);
            }else
            {
                CLIRunModelFastFlood(g_input);
            }
        }

        if(g_input.do_refine)
        {
            CLIRunModelRefine(g_input);

        }
    }


    return 0;


}


#endif // CALLMODEL_CPP
