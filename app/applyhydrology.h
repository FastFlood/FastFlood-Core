#ifndef APPLYHYDROLOGY_H
#define APPLYHYDROLOGY_H

#include "climodelinputs.h"
#include "fferror.h"
#include "../math/quantile.h"
#include "map/map.h"
#include <iostream>

inline int InputPrepareApplyHydrology(FFInputs &g_input)
{

    float xijangparam = 0.18;

    FF::coutI << "Do infiltration? : "  << g_input.do_inf << " shape: "  << g_input.shape <<  " mult ksat: " << g_input.mult_inf << " " <<std::endl;
    FF::coutI << "SM? : "  << g_input.do_sm << " has map: "  << g_input.has_sm_map <<  " singleval: " << g_input.sm_sv << " sm xj factor: " << std::pow(1.0-g_input.sm_sv,xijangparam) << std::endl;
    if ( g_input.has_sm_map) {
        float av = std::max(0.0f,std::min(1.0f, ((float)g_input.mult_sm)* MapAverageRed(g_input.SM) + (float)g_input.sm_offset));
        FF::coutI << "SM map value? : "  << av << " sm xj factor: " << std::min(1.0,1.35*std::pow(1.0-av,xijangparam)) <<  std::endl;
    }

    GeoMapf * ksat_top = nullptr;

    //explicit storm water drainage (dynamic model): the drainage capacity goes into SWDRATE instead of the infiltration,
    //including the rasterized storm water drainage input (SWDCAP, options swd and d_swd)
    if(g_input.swd_explicit)
    {
        g_input.SWDRATE = g_input.RAIN->GetCopySP0();
        if(g_input.SWDCAP && g_input.SWDCAP->nrRows() == g_input.RAIN->nrRows() && g_input.SWDCAP->nrCols() == g_input.RAIN->nrCols())
        {
            for(int r = 0; r < g_input.RAIN->nrRows(); r++)
            {
                for(int c = 0; c < g_input.RAIN->nrCols(); c++)
                {
                    float cap = g_input.SWDCAP->data[r][c];
                    if(!pcr::isMV(cap) && cap > 0.0f)
                    {
                        g_input.SWDRATE->data[r][c] = cap;
                    }
                }
            }
        }
    }

    if (g_input.do_ksattopout && g_input.INFILTRATION)
    {
        ksat_top = g_input.INFILTRATION->GetCopy();
    }

    if(g_input.do_inf)
    {
        double rain_total =0.0;
        double sm_total = 0.0;
        double runoff_total =0.0;
        double infil_total = 0.0;
        double n_hy = 0.0;
        double n_hy_swd = 0.0;
        double swd_total = 0.0;
        double rain_total_noq =0.0;
        double runoff_total_noq =0.0;
        double infil_total_noq = 0.0;
        double n_hy_noq = 0.0;

        //the multiplier of the pre-calibration on the runoff (for the log: a multiplier above 1 takes infiltration away,
        //at runoff = rain all of it)
        double pc_sum = 0.0, pc_min = 1e30, pc_max = -1e30;
        long pc_n = 0, pc_capped = 0;
        double sa_sum = 0.0; long sa_n = 0;      //saturated area before the storm (for the log)

        //// ===== NEW RECHARGE CODE =====
        double recharge_total = 0.0;
        double recharge_total_noq = 0.0;
        //// =================================

        bool has_sm = g_input.do_sm;
        bool has_infil = g_input.do_inf;
        bool has_sm_map = g_input.has_sm_map;
        bool has_infil_map = g_input.has_inf_map;

        float sm_sv = has_sm && !has_sm_map ? g_input.sm_sv : 0.0f;
        float inf_sv = has_infil && !has_infil_map ? g_input.inf_sv : 0.0f;

        float onepshape = 1.0+g_input.shape;

        //saturation excess runoff (Xinanjiang storage capacity curve) and channel transmission losses: domain values
        const float xaj_b = 0.3f;        //shape of the storage capacity distribution
        const float root_depth = 0.5f;   //m, tension water storage = root depth x half the porosity
        double sm_mean = 0.7;
        if(has_sm)
        {
            sm_mean = has_sm_map ? (double)MapAverageRed(g_input.SM) : (double)sm_sv;
            sm_mean = std::max(0.2,std::min(0.98,(double)g_input.mult_sm * sm_mean + g_input.sm_offset));
        }
        double ksat_mean = (has_infil && has_infil_map && g_input.INFILTRATION) ? (double)MapAverageRed(g_input.INFILTRATION) : (double)inf_sv;
        if(!std::isfinite(ksat_mean)) ksat_mean = 0.0;
        //transmission losses in the channel beds of dry climates (ephemeral rivers lose water to the bed): loss over half
        //the flow length that the storm duration covers (2.5 x duration x 1 m/s), 1% per km for a bed ksat of 10 mm/h
        double dryness = std::max(0.0,std::min(1.0,(0.5 - sm_mean)/0.3));
        double path_km = 0.5 * 2.5 * std::max(0.0f,g_input.duration) * 3.6;
        double bed_ksat = std::max(0.0,0.5 * ksat_mean * g_input.mult_inf);
        float transloss = (float)std::max(0.2,std::exp(-0.01 * (bed_ksat/10.0) * path_km * dryness));
        FF::coutI << "Saturation excess (Xinanjiang b " << xaj_b << "), mean relative soil moisture " << sm_mean << " (offset " << g_input.sm_offset << ")"
                  << ", dryness " << dryness << ", channel transmission loss factor " << transloss << std::endl;

        for(int r = 0; r < g_input.RAIN->nrRows();r++)
        {
            for(int c = 0; c < g_input.RAIN->nrCols();c++)
            {

                // the pre-calibration multiplies the infiltrated amount below, no longer the conductivity and soil moisture
                float mult =  1.0;

                float sm_mult = g_input.mult_sm *1.0/mult;
                float infil_mult = g_input.mult_inf * mult;

                float rain = g_input.RAIN->data[r][c];

                float sm = 0.0;
                float sm_fac = 1.0;

                if(has_sm)
                {
                    sm = has_sm_map ? g_input.SM->data[r][c] : sm_sv;
                    sm = std::max(0.2f,std::min(0.98f,sm_mult* sm + (float)g_input.sm_offset));
                    sm_fac = std::min(1.0,1.35*std::pow(1.0-sm,xijangparam));
                    if(has_sm_map) sm_total += sm;
                }

                float infil = 0.0;
                float infil_frac = 0.0;
                bool is_swd = false;          //urban storm water drainage replaces the soil
                bool is_drain = false;        //the infiltration is a drainage capacity (no suction, no pre-calibration)
                double porosity_cell = 0.45;

                double infil_total_local = 0.0; // local variable (avoid shadowing)

                float wfd_final = 0.0;

                if(has_infil)
                {
                    infil = has_infil_map ? g_input.INFILTRATION->data[r][c] : inf_sv;

                    float layer2_depth = 0.0;
                    float layer2_ksat = 0.0;

                    float mult_psi = 250;
                    if (g_input.LU)
                    {
                        bool dont_overwr = false;
                        if (g_input.KSATORG) {
                            if (!(g_input.KSATORG->data[r][c] == g_input.INFILTRATION->data[r][c])) {

                                dont_overwr = true;
                            }

                        }

                        if (!dont_overwr) {
                            if(g_input.LU->data[r][c] > 9.5 && g_input.LU->data[r][c] < 10.5) {
                                layer2_depth = 0.035;
                                layer2_ksat = std::max(1.0f,(((infil)+std::max(infil,65.0f))/2.0f));
                                mult_psi = 450.0;
                                if (ksat_top) {
                                    ksat_top->data[r][c] = layer2_ksat;
                                }

                            }
                            if(g_input.LU->data[r][c] > 29.5 && g_input.LU->data[r][c] < 30.5) {
                                layer2_depth = 0.015;
                                layer2_ksat = std::max(1.0f,(((infil)+std::max(infil,25.0f))/2.0f));
                                mult_psi = 300.0;
                                if (ksat_top) {
                                    ksat_top->data[r][c] = layer2_ksat;
                                }
                            }

                            if(g_input.FPL && g_input.isLUDef) {
                                if(!pcr::isMV(g_input.FPL->data[r][c])) {
                                    //are we in default lu data, and in urban class
                                    if(g_input.LU->data[r][c] > 49.5 && g_input.LU->data[r][c] < 50.5) {
                                        //consider the 5 year return period rain as reference, extrapolate from there
                                        float ds_5 = 0.80 * g_input.ds_5;
                                        ////increase to simulate subsurface stormwater drainage
                                        float fac = g_input.swd_eff *std::max(1.0f,std::log10(0.25f*std::max(10.0f,g_input.FPL->data[r][c]-15.0f)));

                                        // the override used swd_set, the flag, instead of its value swd_setval
                                        float swd_rate = g_input.swd_set? (float)(g_input.swd_eff * g_input.swd_setval) : ds_5 * fac;
                                        if(g_input.swd_explicit && g_input.SWDRATE)
                                        {
                                            //dynamic model: the drainage is an explicit sink (see FlowStructures), the soil keeps
                                            //its own infiltration
                                            g_input.SWDRATE->data[r][c] = std::max(g_input.SWDRATE->data[r][c],swd_rate);
                                        }else
                                        {
                                            infil = /*infil +*/ swd_rate;
                                            is_swd = true;
                                            is_drain = true;
                                            if (ksat_top) {
                                                ksat_top->data[r][c] = infil;
                                            }
                                        }

                                    }
                                }
                            }
                        }



                    }

                    //rasterized storm water drainage input (options swd and d_swd, capacity in mm/h): extra infiltration
                    //for the steady model, where it exceeds the infiltration (or the urban drainage rate above). The dynamic
                    //model takes it as an explicit sink instead (see SWDRATE)
                    if(!g_input.swd_explicit && g_input.SWDCAP && r < g_input.SWDCAP->nrRows() && c < g_input.SWDCAP->nrCols())
                    {
                        float cap = g_input.SWDCAP->data[r][c];
                        if(!pcr::isMV(cap) && cap > infil)
                        {
                            infil = cap;
                            is_drain = true;
                            if (ksat_top) {
                                ksat_top->data[r][c] = infil;
                            }
                        }
                    }

                    // ---- Green-Ampt (UNCHANGED PHYSICS) ----

                    double ksat = infil; //in mm/hour
                    double porosity = 0.15 + 0.5 * std::pow((std::max(0.5,ksat)/7640.0),(0.2));
                    //porosity from the soil data where available (fraction or percentage)
                    if(g_input.THETAS && r < g_input.THETAS->nrRows() && c < g_input.THETAS->nrCols())
                    {
                        float ts = g_input.THETAS->data[r][c];
                        if(!pcr::isMV(ts) && std::isnormal(ts))
                        {
                            if(ts > 1.5f) ts = ts / 100.0f;
                            if(ts > 0.1f && ts < 0.9f) porosity = std::max(0.25,std::min(0.65,(double)ts));
                        }
                    }
                    porosity_cell = porosity;
                    double psi = mult_psi * std::pow(60.0*std::max(0.5,ksat),-0.5)/100.0;
                    //a storm water drainage capacity takes at most its capacity: no suction of a dry soil
                    if(is_drain) psi = 0.0;

                    ksat = infil/3600000.0; //in m/s

                    double t = 0;
                    double timestep = 0.05 * 3600.0;

                    float wh_i = 0.0;
                    float wfh_i = 0.025;
                    int i_step = 0;

                    while(t < std::min(240.0 * 3600.0,g_input.duration*3600.0))
                    {
                        timestep = std::max(1.0,std::min(timestep,(std::min(240.0 * 3600.0, g_input.duration * 3600.0) - t)));

                        float rainh =
                        (
                            (g_input.shape <= 1.0) ?
                            ( rain * (1.0 - g_input.shape) +
                              rain * g_input.shape * 2.0 *
                              (1.0 - std::abs(t - (g_input.duration * 1800.0)) /
                              (g_input.duration * 1800.0)) )
                            :
                            std::max(0.0,
                                (rain * std::max(2.0f,g_input.shape)) *
                                (1.0 - std::abs(t - (g_input.duration * 1800.0)) /
                                ((g_input.duration * 3600.0 * rain) /
                                (rain * std::max(2.0f,g_input.shape))))
                            )
                        );

                        wh_i = (rainh /(3600000.0)) * timestep;

                        float ksath = ksat;
                        if (infil_total_local < layer2_depth && layer2_depth > 0.0)
                            ksath = layer2_ksat/3600000.0;

                        std::pair<float,float> newstate =
                            GreenAndAmpt(wfh_i,wh_i,1.5,
                            ksath*infil_mult,
                            porosity,
                            sm*porosity,
                            psi,
                            timestep);

                        wh_i = std::get<1>(newstate);
                        float new_wf = std::get<0>(newstate);

                        infil_total_local += (porosity - sm * porosity) * (new_wf - wfh_i);
                        wfh_i = new_wf;
                        wfd_final = new_wf;

                        i_step++;
                        t += timestep;

                        if(i_step >= 10) timestep += 0.05 * 3600.0;
                    }

                    infil_frac = std::max(0.0,
                        std::min(1.0,
                        (infil_total_local * 1000.0)/(rain*g_input.duration)));
                }

                //saturation excess (Xinanjiang storage capacity curve): the part of the cell that is already saturated
                //before the storm (from the antecedent moisture only, not the rain) takes nothing; the rest takes
                //Green-Ampt, together at most the free space of the soil store. Wetter in valleys: the relative soil
                //moisture rises with the topographic wetness index ln(a / tan b). (Previously the Xinanjiang runoff ratio
                //r/p was used as the saturated area and multiplied with Green-Ampt: the storage limit counted twice, and
                //the infiltration fell with more rain)
                float sat_area = 0.0f;
                if(has_sm && !is_swd && rain > 0.0f && rain < 10000.0f && g_input.duration > 0.0f)
                {
                    float w_twi = 0.0f;
                    if(g_input.DEM && g_input.Q1 && r > 0 && c > 0 && r < g_input.RAIN->nrRows() - 1 && c < g_input.RAIN->nrCols() - 1
                        && g_input.DEM->nrRows() == g_input.RAIN->nrRows() && g_input.Q1->nrRows() == g_input.RAIN->nrRows())
                    {
                        float zl = g_input.DEM->data[r][c-1], zr = g_input.DEM->data[r][c+1];
                        float zu = g_input.DEM->data[r-1][c], zd = g_input.DEM->data[r+1][c];
                        float qa = g_input.Q1->data[r][c];
                        if(!pcr::isMV(zl) && !pcr::isMV(zr) && !pcr::isMV(zu) && !pcr::isMV(zd) && !pcr::isMV(qa))
                        {
                            double ddx = std::max(0.01,(double)std::fabs(g_input.dx));
                            double gx = (zr - zl)/(2.0 * ddx);
                            double gy = (zd - zu)/(2.0 * ddx);
                            double tanb = std::max(0.005,std::sqrt(gx * gx + gy * gy));
                            double a = std::max(ddx,(double)qa * ddx);
                            double twi = std::log(a/tanb);
                            w_twi = (float)std::max(0.0,std::min(0.6,(twi - 8.0)/8.0));
                        }
                    }
                    double s_loc = std::min(0.995,(double)sm + (1.0 - (double)sm) * w_twi);
                    double wm = 1000.0 * root_depth * porosity_cell * 0.5;       //mm
                    double w = s_loc * wm;
                    double p_ = (double)rain * (double)g_input.duration;          //mm
                    double a_sat = 1.0 - std::pow(std::max(0.0,1.0 - w/wm),(double)xaj_b/(1.0 + xaj_b));
                    double free_mm = std::max(0.0,wm - w);
                    double inf_mm = std::min((1.0 - a_sat) * (double)infil_frac * p_,free_mm);
                    sat_area = (float)a_sat;
                    sa_sum += a_sat; sa_n++;
                    infil_frac = (float)(p_ > 0.0 ? inf_mm/p_ : 0.0);
                }
                infil_frac = std::max(0.0f,std::min(1.0f,infil_frac));

                double rain_old = g_input.RAIN->data[r][c];

                g_input.RAIN->data[r][c] =
                    std::max(0.0f,g_input.RAIN->data[r][c]*
                    (1.0f - infil_frac));

                //pre-calibration (-precalib, calib_pre_1_17_inf): a multiplier on the infiltration (as originally: ksat x m,
                //soil moisture / m; machine learning on the peak discharge of ~1000 catchments against reference return
                //levels). Above 1 more infiltrates (at most all the rain), below 1 less. Applied to the infiltrated amount, so
                //it scales with the storm: at 1000 mm/h with 30 mm/h infiltrating, m = 3.8 gives ~114 mm/h, not all of it.
                //The recharge, totals and outputs below stay consistent. Not on the cells of the river inflows (rain_old >= 10000)
                // not on storm water drainage: its capacity is set by design, not by the soil
                if(g_input.ff_precalib_INF && !is_drain && rain_old < 10000.0 && r < g_input.ff_precalib_INF->nrRows() && c < g_input.ff_precalib_INF->nrCols())
                {
                    float pm = g_input.ff_precalib_INF->data[r][c];
                    if(!pcr::isMV(pm) && std::isfinite(pm) && pm > 0.0f)
                    {
                        //milder: the square root of the map value (the maps of 1_20 were trained on the infiltration
                        //before the saturated area change, which took in too little)
                        pm = std::sqrt(std::min(10.0f,std::max(0.1f,pm)));
                        pc_sum += pm; pc_min = std::min(pc_min,(double)pm); pc_max = std::max(pc_max,(double)pm); pc_n++;
                        double inf_now = std::max(0.0,rain_old - (double)g_input.RAIN->data[r][c]);
                        double inf_new = std::min(rain_old,inf_now * (double)pm);
                        if(inf_new >= rain_old && rain_old > 0.0) pc_capped++;
                        g_input.RAIN->data[r][c] = (float)std::max(0.0,rain_old - inf_new);
                    }
                }

                //// ===== NEW RECHARGE CODE =====
                double recharge_mm = 0.0;
                double interflow_mm = 0.0;

                double duration_hours = g_input.duration;
                double tau = 12.0;

                double time_factor = 1.0 - std::exp(-duration_hours/tau);

                double infilh = rain_old-g_input.RAIN->data[r][c];

                if(has_infil && infil_total_local > 0.0)
                {
                    double ksat_local = infil/3600000.0; // to mm/h

                    double Se = std::max(0.0f,std::min(1.0f,sm)); //effective soil moisture

                    double beta = 8.0 - 1.5 * std::log10(std::max(ksat_local*3600000.0,1e-12));
                    beta = std::max(3.0,std::min(15.0,beta));

                    double drainage_factor = std::max((double)std::exp(-wfd_final),Se - 0.7);

                    double drainage_frac = std::pow(drainage_factor,beta);
                    double wetting_factor =
                            1.0 - std::exp(-std::max(0.0,(double)wfd_final/0.5));

                    recharge_mm = wetting_factor *
                        infilh *
                        drainage_frac * duration_hours/120.0;



                    recharge_mm = std::max(0.0,recharge_mm);
                    recharge_mm = std::min((1.0 - 0.6 * time_factor)*infilh,recharge_mm);
                    // interflow returns locally; previously it returned at cells with more than 1 km2 upstream,
                    //multiplied by 200 / cell size, which made the result depend on the resolution


                }


                if(g_input.FPL && g_input.isLUDef){
                    if(!pcr::isMV(g_input.FPL->data[r][c]))
                    {
                        //are we in default lu data, and in urban class
                        if(g_input.LU->data[r][c] > 49.5 && g_input.LU->data[r][c] < 50.5)
                        {
                            recharge_mm = 0.0;
                            swd_total += rain_old-g_input.RAIN->data[r][c];
                        }else
                        {
                            infil_total += rain_old-g_input.RAIN->data[r][c];
                        }
                    }else{
                        infil_total += rain_old-g_input.RAIN->data[r][c];
                    }
                }else
                {
                    infil_total += rain_old-g_input.RAIN->data[r][c];
                }

                // add recharge back to rainfall
                g_input.RAIN->data[r][c] += recharge_mm;
                //channel transmission losses (dry climates), not on the river inflows
                if(rain_old < 10000.0)
                {
                    g_input.RAIN->data[r][c] *= transloss;
                }

                recharge_total += recharge_mm;
                //// =================================

                g_input.ff_ret_RUNOFF->data[r][c] =
                    g_input.RAIN->data[r][c];

                rain_total += rain_old;
                runoff_total += g_input.RAIN->data[r][c];

                n_hy += 1.0;


                if(rain_old < 10000.0)
                {
                    rain_total_noq += rain_old;
                    runoff_total_noq += g_input.RAIN->data[r][c];
                    infil_total_noq += rain_old-g_input.RAIN->data[r][c];

                    //// ===== NEW RECHARGE CODE =====
                    recharge_total_noq += recharge_mm;
                    //// =================================

                    n_hy_noq += 1.0;
                    if(g_input.FPL && g_input.isLUDef){
                        if(!pcr::isMV(g_input.FPL->data[r][c]))
                        {
                            //are we in default lu data, and in urban class
                            if(g_input.LU->data[r][c] > 49.5 && g_input.LU->data[r][c] < 50.5)
                            {
                                n_hy_swd += 1.0;
                            }
                        }
                    }

                    g_input.RAIN->data[r][c] =
                        g_input.RAIN->data[r][c]*g_input.mult_runoff;
                }
            }
        }


        if (ksat_top) {
            writeRaster(*ksat_top,g_input.filename_ksattop);
            delete ksat_top;
            ksat_top = nullptr;
        }


        //(for the water balance of the run, ffwaterbalance.h: the cells without discharge boundary conditions)
        {
            FFInputs::Hydrology & hy = g_input.hydrology;
            const double n = std::max(1.0,n_hy_noq), dur = (double)g_input.duration;
            hy.set = n_hy_noq > 0.0;
            hy.rain_mm = rain_total_noq/n * dur;
            hy.infiltration_mm = infil_total_noq/n * dur;
            hy.runoff_mm = runoff_total_noq/n * dur;
            hy.recharge_mm = recharge_total_noq/n * dur;
            hy.drainage_mm = swd_total/std::max(1.0,n_hy) * dur;
            hy.area_km2 = n_hy_noq * g_input.dx * g_input.dx/1.0e6;
            hy.saturated_pct = sa_n > 0? 100.0 * sa_sum/sa_n : -1.0;
        }
        if(sa_n > 0)
            FF::coutI << "Saturation excess: mean saturated area before the storm " << 100.0 * sa_sum / sa_n << "% (takes no infiltration)" << std::endl;
        if(pc_n > 0)
        {
            FF::coutI << "Pre-calibration: infiltration multiplier mean " << pc_sum / pc_n << " (" << pc_min << " to " << pc_max << "); "
                      << (100.0 * pc_capped / pc_n) << "% of the cells infiltrating all the rain (no runoff)" << std::endl;
        }
        FF::coutI << "Simulation hydrological results " << std::endl;
        FF::coutI << "rain total (including discharge boundary conditions) (avg mm/h): " << rain_total/n_hy << std::endl;
        FF::coutI << "runoff total (including discharge boundary conditions) (avg mm/h): " << runoff_total/n_hy << std::endl;
        FF::coutI << "infil total (including discharge boundary conditions) (avg mm/h): " << infil_total/n_hy << std::endl;

        //// ===== NEW RECHARGE CODE =====
        FF::coutI << "recharge total (including discharge boundary conditions) (avg mm/h): " << recharge_total/n_hy << std::endl;
        //// =================================

        FF::coutI << "rain total (avg mm/h): " << rain_total_noq/n_hy_noq << std::endl;
        FF::coutI << "runoff total (avg mm/h): " << runoff_total_noq/n_hy_noq << std::endl;
        FF::coutI << "infil total (avg mm/h): " << infil_total_noq/n_hy_noq << std::endl;

        //// ===== NEW RECHARGE CODE =====
        FF::coutI << "recharge total (avg mm/h): " << recharge_total_noq/n_hy_noq << std::endl;
        //// =================================

        FF::coutI << "stormwater drainage total (avg mm/h): " << swd_total/n_hy << std::endl;
        FF::coutI << "total area (m2): " << n_hy_noq * g_input.dx *g_input.dx <<std::endl;
        FF::coutI << "total area storm water drainage (m2): " << n_hy_swd * g_input.dx *g_input.dx <<std::endl;

        if(g_input.SM)
            FF::coutI << "Average Soil Moisture (fraction): " <<  sm_total/n_hy << std::endl;
        else
            FF::coutI << "Average Soil Moisture (fraction): " <<  g_input.sm_sv << std::endl;

        FF::coutI << "Duration (hours) " << g_input.duration << std::endl;
    }

    //writeRaster(*g_input.RAIN,"raintestpre.tif");

    return 1;
}

#endif // APPLYHYDROLOGY_H
