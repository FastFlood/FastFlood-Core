#ifndef FULLFLOOD_INIT_H
#define FULLFLOOD_INIT_H

#include "../algorithms/rasteralgorithms/rasterize.h"
#include "../algorithms/rasteralgorithms/demchannel.h"
#include "../algorithms/rasteralgorithms/dinfinite.h"
#include "../algorithms/rasteralgorithms/monotonicreconstruct.h"
#include "../algorithms/rasteralgorithms/spreadflow.h"
#include "../algorithms/rasteralgorithms/slope.h"
#include "../algorithms/rasteralgorithms/spread.h"
#include "../algorithms/rasteralgorithms/derivatives.h"
#include "../algorithms/rasteralgorithms/demproc.h"
#include "../common/defines.h"

//the dynamic model of a run on its state S, from the arrays of the input (the same layout as the maps: w columns, h rows)
inline void FullFloodInitState(FF_FULLFLOODT & S,
    float*ret,float*retvx,float*retvy,float*retq,
    float*data_dem,float*data_man, float*data_rain,
    float * data_chanw, float *data_chanh,
    int w, int h,
    float in_dx,
    float duration,
    int do_depr, int correct_hq, int pressure_iters, float quality_p, int in_fluxiters, float delta,
    float diffusivity_coefficient, float man_chan,
    float * discharge_out, float * discharge_out2,
    int do_ocean, float oclevel,
    int do_q_neg,int shapes, float * points, float * slengths, float * stypes, float * respasscap, float * cap,
    int do_qdetail_out, float * ret_b, float * ret_l, float * ret_avg_vel, float * ret_ss_comp,
    float conc_vel_mult,
    int do_qbase, float qbase_max, float * ret_qbase,
    int do_chancor, float min_drainchancor, float * dem_channelized,
    int n_culverts, float * culvert_q, float * culvert_fraction,float * culverts_source_row, float * culverts_source_col,
    float * culverts_target_row, float * culverts_target_col,
    int do_new_crosssections, int do_new_manning, float * stormdraindata,
    int do_output_vel, float * vel_x, float * vel_y, float chan_a, float chan_b, float chan_c, float chan_d,

    float * ret_whmax, float * ret_vmax, float * ret_at,
        float wh_initial = 0.0, int do_cache_act = 1, int do_sdt_act = 1,
        int ff_input_cores = 8,
        float * gradx1 = 0, float * gradx2 = 0, float * grady1=0, float * grady2=0
)
{

#ifdef FASTFLOOD_WASM
    //omp_set_dynamic(0);
    GetTPool().set_active_threads(ff_input_cores);
    FF::cout << "set threads " << ff_input_cores <<std::endl;
    //omp_set_num_threads(std::stoi(ff_input_cores));
#endif
    FF::cout << " init fullflood, do sdt: " << do_sdt_act << " do_caching: " << do_cache_act << " do channel: " << (data_chanw != 0 && data_chanh != 0) << " dims: " << w << " " <<h<< std::endl;

    S.SetIterations(in_fluxiters);

    //channel manning, used by the kinematic wave in the channels
    if(man_chan > 0.0)
    {
        S.chan_manning = man_chan;
    }

    S.SetCoreOptions(do_sdt_act >= 1,
                                do_cache_act >= 1,
                                data_chanw != 0 && data_chanh != 0);
   S.SetCoreMapsAndAllocate(
              new GeoMapf(data_dem,w,h,0.0,0.0, in_dx,- in_dx)
            , new GeoMapf(data_man,w,h,0.0,0.0, in_dx,- in_dx)
            , new GeoMapf(0,w,h,0.0,0.0, in_dx,- in_dx)
            , new GeoMapf(data_rain,w,h,0.0,0.0, in_dx,- in_dx)
               ,duration
               , data_chanw? new GeoMapf(data_chanw,w,h,0.0,0.0, in_dx,- in_dx): nullptr
                , data_chanh?new GeoMapf(data_chanh,w,h,0.0,0.0, in_dx,- in_dx) : nullptr,
               dem_channelized? new GeoMapf(dem_channelized,w,h,0.0,0.0, in_dx,- in_dx) : nullptr,
               delta,in_dx,
               gradx1? new GeoMapf(gradx1,w,h,0.0,0.0, in_dx,- in_dx) : nullptr,
               gradx2? new GeoMapf(gradx2,w,h,0.0,0.0, in_dx,- in_dx) : nullptr,
               grady1? new GeoMapf(grady1,w,h,0.0,0.0, in_dx,- in_dx) : nullptr,
               grady2? new GeoMapf(grady2,w,h,0.0,0.0, in_dx,- in_dx) : nullptr
               );
    S.SetStormDrains(stormdraindata != nullptr? new GeoMapf(stormdraindata,w,h,0.0,0.0, in_dx,- in_dx) : nullptr);
    S.SetWHInitial(wh_initial);
    if(n_culverts > 0)
    {
        S.SetCulverts(n_culverts,culvert_q, culvert_fraction,
                                 culverts_source_row, culverts_source_col,
                                     culverts_target_row, culverts_target_col);
    }
    if(do_q_neg)
    {
        S.SetReservoirs(shapes, points,slengths,stypes,respasscap,cap);
    }
    if(do_ocean > 0.5)
    {

        S.SetOceanBoundary(oclevel);
    }
    S.SetCustomReturnPointers(ret,retvx,retvy,retq,ret_whmax,ret_vmax,ret_at);
    //peak discharge and the velocity at the peak velocity, as the final discharge and velocity output of the steady model
    S.SetPeakReturnPointers(discharge_out,vel_x,vel_y);

}

#endif
