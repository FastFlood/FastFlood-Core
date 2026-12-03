

#include "emscripten.h"

#include "../common/defines.h"
#include "../model/fastflood/fastflood.h"
#include "../model/fullflood/fullflood.h"
#include "../algorithms/filter/dtmfilter.h"
int main() {
  printf("Loaded wasm module for fastflood algorithm\n");
  return 0;
}

extern "C"
{
void do_algo_fastflood(
    float*ret,
    float*data_dem,float*data_man, float*data_rain, float * data_chanw, float *data_chanh,
    int w, int h,
    float in_dx,
    float duration,
    int do_depr, int correct_hq, int pressure_iters, float quality_p, int in_fluxiters, float delta,
    float diffusivity_coefficient, float man_chan,
    float * discharge_out, float * discharge_out2,
    int do_ocean, float level,
    int do_q_neg,int shapes, float * points, float * slengths, float * stypes, float * respasscap, float * cap,
    int do_qdetail_out, float * ret_b, float * ret_l, float * ret_avg_vel, float * ret_ss_comp,
    float conc_vel_mult,
    int do_qbase, float qbase_max, float * ret_qbase,
    int do_chancor, float min_drainchancor, float * dem_channelized,
    int n_culverts, float * culvert_q, float * culvert_fraction,float * culverts_source_row, float * culverts_source_col,
    float * culverts_target_row, float * culverts_target_col,
    int do_new_crosssections, int do_new_manning, float * stormdraindata,
    int do_output_vel, float * vel_x, float * vel_y, int export_chanwh,
        int n_sources, float * val_sources, float * row_sources, float * col_sources    )
{

    ff_do_algo_fastflood( ret,
                          data_dem,
                          data_man,
                          data_rain,
                          data_chanw,
                          data_chanh,
                          w,
                          h,
                          in_dx,
                          duration,
                          do_depr,
                          correct_hq,
                          pressure_iters,
                          quality_p,
                          in_fluxiters,
                          delta,
                          diffusivity_coefficient,
                          man_chan,
                          discharge_out,
                          discharge_out2,
                          do_ocean,
                          level,
                          do_q_neg,
                          shapes,
                          points,
                          slengths,
                          stypes,
                          respasscap,
                          cap,
                          do_qdetail_out,
                          ret_b,
                          ret_l,
                          ret_avg_vel,
                          ret_ss_comp,
                          conc_vel_mult,
                          do_qbase,
                          qbase_max,
                          ret_qbase,
                          do_chancor,
                          min_drainchancor,
                          dem_channelized,
                          n_culverts,
                          culvert_q,
                          culvert_fraction,
                          culverts_source_row,
                          culverts_source_col,
                         culverts_target_row,
                          culverts_target_col,
                          do_new_crosssections,
                          do_new_manning,
                          stormdraindata,
                          do_output_vel,
                          vel_x,
                          vel_y,
                          export_chanwh >= 1,
                          n_sources, val_sources, row_sources, col_sources    );

}





}
