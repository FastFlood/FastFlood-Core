#ifndef FSCALLMODEL_H
 #define FSCALLMODEL_H
 #include "fsmodelinput.h"
 #include "../geospatial/map/algorithms.h"
 #include "../algorithms/soil/soildepth.h"
 #include "../model/fastslide/stability.h"
 #include "../model/fastslide/runout2.h"
 #include "../model/fastslide/fastslidesteps.h"
 #include "../math/quantile.h"
#include "../math/listhelpers.h"
#include "filter/dtmfilter.h"
#include <vector>
#include <string>


inline int FSCallModel(FSInputs &input)
 {
     if(!input.DEM) return -1;

    //writeRaster(*input.DEM,"DEM.tif");
     float dx = input.DEM->cellSize();

     // 1. Calculate D-infinity routing fractions (GradX1, X2, Y1, Y2)
     std::vector<GeoMapf*> dinf = FSDinfGradients(input.DEM.get());

     // 2. Soil Depth Model




     if(input.do_soildepth) {

             FF_INFO("Run soil depth model");

             FSSoilDepthOptions so;
             so.mult = input.mult_sd;
             so.reference_scale = input.ref_sd_scale;
             if (input.do_arcsoildepth) {
                 so.reference = input.ARCSD.get();
             }
             input.SD = std::shared_ptr<GeoMapf>(FSSoilDepth(input.DEM.get(), dinf, so));
     }

    if(input.FORCED_SD) {
        for(int r = 0; r < input.DEM->Rows(); r++) {
            for(int c = 0; c < input.DEM->Cols(); c++) {
                if(!pcr::isMV(input.FORCED_SD->data[r][c])) {
                    input.SD->data[r][c] = input.FORCED_SD->data[r][c];
                }
            }
        }
    }

    if(input.SD_ADAPT)
    {
        Rasterize(input.SD.get(), input.SD_ADAPT.get(), "sd", false, 0.0, false, false, false);
    }
    if(input.SD_ADAPT_ADD)
    {
        Rasterize(input.SD.get(), input.SD_ADAPT_ADD.get(), "sd_add", false, 0.0, false, false, true);
    }

     // 3. Slope Stability
     if(input.do_stability && input.SD && input.COH && input.IFA && input.DENS && input.THETA) {


         FF_INFO("Run Slope Stability Model");


         GeoMapf* WH = input.SD->GetCopy();
         #pragma omp parallel for collapse(2)
         for(int r = 0; r < WH->Rows(); r++) {
             for(int c = 0; c < WH->Cols(); c++) {
                 if(!pcr::isMV(WH->data[r][c]) && !pcr::isMV(input.THETA->data[r][c])) {
                     WH->data[r][c] *= input.THETA->data[r][c];
                 } else {
                     WH->data[r][c] = 0.0;
                 }
             }
         }

        // Encapsulate execution to avoid code duplication for the second run
        // (the cohesion of the inputs is in kPa, the water is the moisture of the soil times its depth)
        auto run_stability = [&]() {
            const float coh_mult = 1000.0f * input.mult_coh;
            if(input.PGA) {
                return AS_SlopeStabilityISS(input.DEM.get(), input.SD.get(), input.COH.get(), input.IFA.get(), input.DENS.get(), WH, SoilWater::Content, input.PGA.get(), 1.0f, true, coh_mult, input.mult_ifa);
            } else {
                return AS_SlopeStabilityIFM(input.DEM.get(), input.SD.get(), input.COH.get(), input.IFA.get(), input.DENS.get(), WH, SoilWater::Content, 1.0f, 10, true, coh_mult, input.mult_ifa);
            }
        };

        // First run
        std::vector<GeoMapf*> stab_res = run_stability();

        input.fs_ret_FOS = std::shared_ptr<GeoMapf>(stab_res[0]);
        input.fs_ret_FAILURE = std::shared_ptr<GeoMapf>(stab_res[1]);



        // the susceptibility of the region (a window of 800 m), when there is a susceptibility map (downloaded)
        std::unique_ptr<GeoMapf> lssus_regional(input.LSSUS? WindowAverageCasc(input.LSSUS.get(),800,dx) : nullptr);
        GeoMapf * LSSUS_REGIONAL = lssus_regional.get();
        if(FFDebug())
        {
            writeRaster(*input.fs_ret_FOS,FFRunPath("fos_initial.tif"));
            if(LSSUS_REGIONAL) writeRaster(*LSSUS_REGIONAL,FFRunPath("lssus.tif"));
        }
        // Apply automatic calibration and run again
        if(input.do_cal_fos || input.do_arcstability) {
             std::vector<float> fos_values;
             for(int r = 0; r < input.fs_ret_FOS->Rows(); r++) {
                 for(int c = 0; c < input.fs_ret_FOS->Cols(); c++) {
                     if(!pcr::isMV(input.fs_ret_FOS->data[r][c]) && input.fs_ret_FOS->data[r][c] > 1e-6) {
                         fos_values.push_back(input.fs_ret_FOS->data[r][c]);
                     }
                 }
             }

             if(fos_values.size() > 10) {
                if (input.do_arcstability) {
                    GeoMapf* qmap = input.DEM->GetCopy0();
                    if (LSSUS_REGIONAL) {

                        FF::coutI << "Stability quantile map, map value" << std::endl;
                        int region_size = 50;
                        int h = input.DEM->Rows();
                        int w = input.DEM->Cols();
                        
                        int h2 = std::max(1, h / region_size + 1);
                        int w2 = std::max(1, w / region_size + 1);

                        #pragma omp parallel for collapse(2)
                        for (int j = 0; j < h2; j++) {
                            for (int i = 0; i < w2; i++) {
                                int r2_min = std::max(0, j * region_size - region_size / 2);
                                int r2_max = std::min(h, j * region_size + (region_size * 3) / 2);
                                int c2_min = std::max(0, i * region_size - region_size / 2);
                                int c2_max = std::min(w, i * region_size + (region_size * 3) / 2);
                                
                                double total = 0.0;
                                double count = 0.0;
                                
                                for (int r2 = r2_min; r2 < r2_max; r2++) {
                                    for (int c2 = c2_min; c2 < c2_max; c2++) {
                                        if (!pcr::isMV(LSSUS_REGIONAL->data[r2][c2]) && LSSUS_REGIONAL->data[r2][c2] > 1e-6) {
                                            total += LSSUS_REGIONAL->data[r2][c2];
                                            count += 1.0;
                                        }
                                    }
                                }
                                
                                float avgq = (count > 0.5) ? (total / count) : total;
                                
                                std::vector<float> arr_temp;
                                for (int r2 = r2_min; r2 < r2_max; r2++) {
                                    for (int c2 = c2_min; c2 < c2_max; c2++) {
                                        if (!pcr::isMV(input.fs_ret_FOS->data[r2][c2]) && input.fs_ret_FOS->data[r2][c2] > 1e-6) {
                                            arr_temp.push_back(input.fs_ret_FOS->data[r2][c2]);
                                        }
                                    }
                                }
                                
                                float q_val = (arr_temp.size() > 1) ? ListHelpers::quantile(arr_temp, avgq) : (arr_temp.empty() ? 1.0f : arr_temp[0]);
                                
                                int r_start = std::max(0, j * region_size);
                                int r_end = std::min(h, (j + 1) * region_size);
                                int c_start = std::max(0, i * region_size);
                                int c_end = std::min(w, (i + 1) * region_size);
                                
                                for (int r2 = r_start; r2 < r_end; r2++) {
                                    for (int c2 = c_start; c2 < c_end; c2++) {
                                        qmap->data[r2][c2] = q_val;
                                    }
                                }
                            }
                        }
                    } else {
                        FF::coutI << "Stability quantile map, single value" << std::endl;
                        float q = input.val_arcst;
                        float qval = ListHelpers::quantile(fos_values, q);
                        #pragma omp parallel for collapse(2)
                        for (int r = 0; r < input.DEM->Rows(); r++) {
                            for (int c = 0; c < input.DEM->Cols(); c++) {
                                if (!pcr::isMV(input.DEM->data[r][c])) {
                                    qmap->data[r][c] = qval;
                                } else {
                                    pcr::setMV(qmap->data[r][c]);
                                }
                            }
                        }
                    }

                    GeoMapf * qmap2 = WindowAverage(qmap,20.0,1.0);
                    if(FFDebug()) writeRaster(*qmap2,FFRunPath("QMAP.tif"));
                    delete qmap;
                    qmap = qmap2;
                    qmap2= nullptr;
                    float fos_delta = 0.01f;
                    bool do_initial_stability = input.do_initial_stability;
                    
                    #pragma omp parallel for collapse(2)
                    for(int r = 0; r < input.DEM->Rows(); r++) {
                        for(int c = 0; c < input.DEM->Cols(); c++) {
                            if(!pcr::isMV(input.fs_ret_FOS->data[r][c]) && !pcr::isMV(qmap->data[r][c])) {
                                float corr = (1.0f + fos_delta) / std::max(1e-5f, qmap->data[r][c]);

                                float fos = input.fs_ret_FOS->data[r][c];
                                float fosn = fos * corr;
                                float corr2 = corr;

                                if(do_initial_stability && fosn < (1.0f + fos_delta)) {
                                    float xt = fosn / (1.0f + fos_delta);
                                    fosn = 1.0f + fos_delta * xt * xt * xt * xt;
                                    corr2 = fosn / std::max(1e-5f, fos);
                                }

                                if(input.IFA && !pcr::isMV(input.IFA->data[r][c])) {
                                    float ifa_old = input.IFA->data[r][c] * input.mult_ifa;
                                    float ifa_new = std::atan(std::tan(ifa_old) * corr2);
                                    input.IFA->data[r][c] = ifa_new / input.mult_ifa; 
                                }

                                if(input.COH && !pcr::isMV(input.COH->data[r][c])) {
                                    float coh_old = input.COH->data[r][c] * input.mult_coh;
                                    float coh_new = coh_old * corr2;
                                    input.COH->data[r][c] = coh_new / input.mult_coh;
                                 }
                            }
                        }
                    }
                    delete qmap;

                } else {
                    float fos_q10 = ListHelpers::quantile(fos_values, 0.1);
                    float corr = 1.0f / std::max(0.1f, fos_q10);

                    input.mult_coh *= corr;
                    input.mult_ifa *= corr;
                }

                // Run stability again leveraging calibrated maps/scalars without code duplication
                 FF::coutI << "Run stability for second time "<< std::endl;
                std::vector<GeoMapf*> stab_res2 = run_stability();

                input.fs_ret_FOS = std::shared_ptr<GeoMapf>(stab_res2[0]);
                input.fs_ret_FAILURE = std::shared_ptr<GeoMapf>(stab_res2[1]);
            }
        }

         delete WH;
     }

     // 4. Runout
     if(input.do_runout) {
         FF_INFO("Run Runout Model");

         GeoMapf* source_solid = input.DEM->GetCopy0();
         GeoMapf* source_fluid = input.DEM->GetCopy0();

         if(input.fs_ret_FAILURE) {
             #pragma omp parallel for collapse(2)
             for(int r=0; r<input.DEM->Rows(); r++) {
                 for(int c=0; c<input.DEM->Cols(); c++) {
                     if(!pcr::isMV(input.fs_ret_FAILURE->data[r][c])) {
                         float val = input.fs_ret_FAILURE->data[r][c];
                         if (val > 0.0) {
                             source_solid->data[r][c] += val * 0.5f;
                             source_fluid->data[r][c] += val * 0.5f;
                         }
                     }
                 }
             }
         }

         if(input.SOURCES_SH && input.SOURCES_FH) {
             #pragma omp parallel for collapse(2)
             for(int r=0; r<input.DEM->Rows(); r++) {
                 for(int c=0; c<input.DEM->Cols(); c++) {
                     if(!pcr::isMV(input.SOURCES_SH->data[r][c])) {
                         source_solid->data[r][c] += input.SOURCES_SH->data[r][c];
                         source_fluid->data[r][c] += input.SOURCES_FH->data[r][c];
                     }
                 }
             }
         }

         FSRunoutInputs ri;
         ri.manning = input.MANNING.get();
         ri.density = input.DENS.get();
         ri.bfa = input.BFA ? input.BFA.get() : input.IFA.get();
         ri.flood_wh = input.FLOOD_WH.get();
         ri.coh = input.COH.get();
         ri.ifa = input.IFA.get();
         ri.sd = input.SD.get();
         ri.source_solid = source_solid;
         ri.source_fluid = source_fluid;
         ri.pulses = input.runout_pulses;
         ri.bfa_auto = input.bfa_auto;
         ri.xi = input.runout_xi;
         ri.mult_bfa = input.mult_bfa;
         ri.depressions = input.do_depressions;
         ri.pit_depth = input.runout_pit_depth;
         ri.spread_iters = input.runout_spread_iters;
         ri.packing = input.runout_packing;
         ri.erosion = input.do_erosion;
         FSRunoutResult rr = FSRunout(input.DEM.get(), ri);
         GeoMapf * HMAXACC = rr.hmax;
         GeoMapf * VMAXACC = rr.vmax;
         GeoMapf * DEPACC = rr.dep;
         GeoMapf * EROSIONACC = rr.erosion;

         input.fs_ret_HMAX = std::shared_ptr<GeoMapf>(HMAXACC);
         input.fs_ret_VMAX = std::shared_ptr<GeoMapf>(VMAXACC);
         //deposit thickness (m)
         input.fs_ret_DEP  = std::shared_ptr<GeoMapf>(DEPACC);
         if(input.do_erosion && input.fs_ret_EROSION)
         {
             for(int r=0; r<input.DEM->Rows(); r++) {
                 for(int c=0; c<input.DEM->Cols(); c++) {
                     input.fs_ret_EROSION->data[r][c] = EROSIONACC->data[r][c];
                 }
             }
         }

         delete EROSIONACC;
         delete source_solid; delete source_fluid;
     }

     for(GeoMapf * g : dinf) delete g;

     return 0;
 }

#endif