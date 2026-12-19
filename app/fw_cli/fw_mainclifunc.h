//
// Created by basti on 09/07/2026.
//

#ifndef FW_MAINCLIFUNC_H
#define FW_MAINCLIFUNC_H

#include "../../common/ffrunasync.h"
#include "../util/platform/fhprojpaths.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <thread>
#include <chrono>
#include <mutex>
#include <optional>
#include <vector>

#include "../util/platform/executablepath.h"

#include "../common/defines.h"
#include "../common/fferror.h"

#include <Eigen/Core>
#include "../io/csv.h"
#include "../io/ffio.h"

#include "auth.h"
#if FF_HAS_OMP
#include "omp.h"
#endif

#include "../climodelinputs.h"
#include "json/json.hpp"
#include "map/map.h"
#include "../geospatial/map/algorithms.h"

#include "../util/cl/clargparser.h"

#include "../ffinputprepare.h"
#include "fwmodelinput.h"
#include "fwinputprepare.h"
#include "fwoutput.h"
#include "fwoptions.h"
#include "fwcallmodel.h"
#include "fwdynamic.h"

int fwmainclifunc(int argc, const char ** argv)
{

    FF::coutI << "FastWind command line tool, version " << FASTHAZARD_VERSION_STRING << " , "<< __DATE__ << std::endl;
    FF::coutI << "This software is a commercial property of FastHazard, the Netherlands" <<std::endl;
    FF::coutI << "Do not share this software without explicit permission of its original owner" << std::endl;
    FF::coutI << " " << std::endl;

    //set the current exe path for the proj.db lib search
    std::string cwd = std::filesystem::current_path().string();
    std::string exepath = getExecutableDirectory();
    {
        //proj.db: a folder whose proj.db this PROJ can read (util/platform/fhprojpaths.h), for PROJ and GDAL; without
        //one every coordinate system fails (areas of zero size, cells of size zero), so the program stops here
        FHProjSetupResult proj = FHProjSetup();
        if(!proj.folder.empty()) FF::coutI << "proj.db: " << proj.folder << std::endl;
        if(!proj.ok)
        {
            FF::coutE << proj.message << std::endl;
            return -1;
        }
        if(!proj.message.empty()) FF::coutI << proj.message << std::endl;
    }



    auto t1 = std::chrono::high_resolution_clock::now();


    ArgParser g_parser;

    AddCLWindOptions(g_parser);

    //parse arguments
    if(parse_args(g_parser, argc, argv) < 0)
    {
        FF::coutE << "Error encountered while parsing input: " << FFLastError() << std::endl;
        FF::coutE << "use -help for an explenation on usage" <<std::endl;
        return -1;
    }


    if(g_parser.IsArgSet("verbose"))
    {
        FFSetDebug(true);
    }else
    {
        FFSetDebug(false);
    }



#if FF_HAS_OMP

    omp_set_num_threads(std::thread::hardware_concurrency());
    if(g_parser.IsArgSet("cores"))
    {
        omp_set_dynamic(0);
        omp_set_num_threads(g_parser.GetValueI("cores",0));
        FF::cout << "try setting threads to"<< g_parser.GetValueI("cores",0)<<std::endl;
    }
    // (the threads a parallel loop of this thread gets)
    FF::coutI << "Number of threads: " << omp_get_max_threads() << " " << std::thread::hardware_concurrency() << std::endl;
#endif

    int pool_threads = std::thread::hardware_concurrency();
    if(g_parser.IsArgSet("cores"))
    {
        pool_threads = g_parser.GetValueI("cores",0);
    }
    if (pool_threads > 0)
    {
        GetTPool().set_active_threads(pool_threads);
    }

    CLIHelpPrinting(g_parser);

    if(g_parser.IsArgSet("help") || g_parser.IsArgSet("helpfull"))
    {
        return 0;
    }

    std::string ff_input_token ="";
    if(g_parser.IsArgSet("token"))
    {
        ff_input_token = g_parser.GetValue("token",0);
    }

#if FF_HAS_AUTH

    ff_input_token = CLICheckAuth(g_parser,ff_input_token);
#else
    if(g_parser.IsArgSet("key"))
    {
        ff_input_token = FHDataToken(g_parser.GetValue("key",0));
    }
#endif

    FF::coutI << "Init GDAL" << std::endl;

    CLIInitGDAL();

    FWInputs input;
    input.ff_input_token = ff_input_token;

    if( FWInputPrepare(g_parser,input) < 0)
    {

        FF::coutE << "Error while preparing model input" << std::endl;
        return -1;

    }

    if(g_parser.IsArgSet("angle"))
    {
        std::string ang_str = g_parser.GetValue("angle", 0);
        if (!IsMaxAngleString(ang_str)) {
            input.angle = g_parser.GetValueD("angle", 0);
        }
    }

    if(g_parser.IsArgSet("autohazard") && g_parser.IsArgSet("dynamic"))
    {
        FF::coutI << "[FastWind] -dynamic is for one wind (-autoscenario, -forecast or a boundary condition); -autohazard runs its 12 directions with the fast solver" << std::endl;
    }
    if(g_parser.IsArgSet("autohazard"))
    {
        int num_cores = std::thread::hardware_concurrency();
        if (g_parser.IsArgSet("cores")) {
            num_cores = g_parser.GetValueI("cores", 0);
        }
        num_cores = std::max(1, num_cores);

        FF::coutI << "[FastWind] Setting up autohazard for 12 directions (30 degree sectors) with return period "
                  << input.return_period << " years..." << std::endl;

        std::string customurl = input.customurl;

        // Fetch directional wind boundary conditions in parallel for all 12 directions
        std::vector<std::future<std::shared_ptr<GeoMapf>>> futures;
        for (int i = 0; i < 12; ++i) {
            futures.push_back(FFRunAsync([&input, i, customurl]() {
                return FetchERA5LGEVWindSpeed(input.DEM, input.return_period, i, input.ff_input_token, customurl);
            }));
        }

        // 1. Pre-allocate a vector for all 12 simulation inputs.
        std::vector<FWInputs> all_inputs;
        for (int i = 0; i < 12; ++i) {
            // This performs a deep copy due to assignment operator.
            all_inputs.push_back(input);
            all_inputs[i].angle = i * 30.0f;

            std::shared_ptr<GeoMapf> dir_wind = futures[i].get();
            if (!dir_wind) {
                float placeholderWind = 20.0f;
                FF::coutI << "[FastWind] Warning: Could not fetch wind for sector " << i
                          << " (" << GetWindSectorName(i) << "). Using baseline " << placeholderWind << " m/s." << std::endl;
                dir_wind = input.DEM->GetCopySP(placeholderWind);
            }

            LogDomainWindStats(dir_wind, input.return_period, "direction " + std::to_string(static_cast<int>(all_inputs[i].angle)) + " deg (" + GetWindSectorName(i) + ")");

            all_inputs[i].VX = input.DEM->GetCopySP(0.0f);
            all_inputs[i].VY = dir_wind->GetCopySP();

            if (input.has_clim_scenario) {
                if (input.climate_factor_map) {
                    for (int r = 0; r < all_inputs[i].VY->nrRows(); ++r) {
                        for (int c = 0; c < all_inputs[i].VY->nrCols(); ++c) {
                            if (!pcr::isMV(all_inputs[i].VY->data[r][c])) {
                                float f = input.climate_factor_map->data[r][c];
                                if (!pcr::isMV(f) && std::isfinite(f) && f > 0.0f) {
                                    all_inputs[i].VY->data[r][c] *= f;
                                }
                            }
                        }
                    }
                } else {
                    for (int r = 0; r < all_inputs[i].VY->nrRows(); ++r) {
                        for (int c = 0; c < all_inputs[i].VY->nrCols(); ++c) {
                            if (!pcr::isMV(all_inputs[i].VY->data[r][c])) {
                                all_inputs[i].VY->data[r][c] *= 1.10f;
                            }
                        }
                    }
                }
            }
        }

        // FastWind parallelizes internally across all threads in GetTPool().
        // For machines with >= 8 cores (e.g. 16-core laptops/workstations), we run 2 directional simulations
        // concurrently to saturate all cores. For machines with <= 4 cores (e.g. cloud VMs), we run sequentially (1 at a time).
        int max_concurrent_sims = 1;
        if (g_parser.IsArgSet("sim_threads")) {
            max_concurrent_sims = std::max(1, g_parser.GetValueI("sim_threads", 0));
        } else if (num_cores >= 8) {
            max_concurrent_sims = 2;
        } else {
            max_concurrent_sims = 1;
        }

        if (max_concurrent_sims == 1) {
            // Process the inputs sequentially: each direction utilizes the full thread pool exclusively
            for (auto& local_input : all_inputs) {
                FF::coutI << "Running autohazard scenario for angle: " << local_input.angle << std::endl;
                if (FWCallModel(local_input, false) < 0) {
                    FF::coutE << "Error while running model for angle " << local_input.angle << std::endl;
                }
            }
        } else {
            // Process the inputs in batches of size max_concurrent_sims
            for (size_t i = 0; i < all_inputs.size(); i += max_concurrent_sims) {
                std::vector<std::thread> threads;
                for (size_t j = 0; j < max_concurrent_sims && (i + j) < all_inputs.size(); ++j) {
                    threads.emplace_back([&all_inputs, current_index = i + j]() {
                        FWInputs& local_input = all_inputs[current_index];
                        FF::coutI << "Running autohazard scenario for angle: " << local_input.angle << std::endl;
                        if (FWCallModel(local_input, false) < 0) {
                            FF::coutE << "Error while running model for angle " << local_input.angle << std::endl;
                        }
                    });
                }

                for (auto& t : threads) {
                    if (t.joinable()) {
                        t.join();
                    }
                }
            }
        }

        auto update_max = [](std::shared_ptr<GeoMapf>& max_map, const std::shared_ptr<GeoMapf>& current_map) {
            if (!current_map) return;
            if (!max_map) {
                max_map = current_map->GetCopySP();
                return;
            }
            for (int r = 0; r < max_map->nrRows(); ++r) {
                for (int c = 0; c < max_map->nrCols(); ++c) {
                    if (!pcr::isMV(current_map->data[r][c]) && (pcr::isMV(max_map->data[r][c]) || current_map->data[r][c] > max_map->data[r][c])) {
                        max_map->data[r][c] = current_map->data[r][c];
                    }
                }
            }
        };

        auto calculate_vtot = [](const std::shared_ptr<GeoMapf>& vx, const std::shared_ptr<GeoMapf>& vy, const std::shared_ptr<GeoMapf>& vz) -> std::shared_ptr<GeoMapf> {
            if (!vx || !vy || !vz) return nullptr;
            std::shared_ptr<GeoMapf> vtot = vx->GetCopySP0();
            
            ParallelOrSerialFor(0, vtot->nrRows(), [&](int r) {
                for (int c = 0; c < vtot->nrCols(); ++c) {
                    float val_x = vx->data[r][c];
                    float val_y = vy->data[r][c];
                    float val_z = vz->data[r][c];
                    if (!pcr::isMV(val_x) && !pcr::isMV(val_y) && !pcr::isMV(val_z)) {
                        vtot->data[r][c] = std::sqrt(val_x * val_x + val_y * val_y + val_z * val_z);
                    } else {
                      pcr::setMV(vtot->data[r][c]);
                    }
                }
            });
            return vtot;
        };


        // 3. All simulations are done, now collect the results.
        for (const auto& result_input : all_inputs) {
            if(!result_input.DEM) continue; // Skip if there was an error

            size_t n_layers = result_input.layers_z.size();
            if (input.layers_z.empty()) {
                input.layers_z = result_input.layers_z;
                input.layers_scale = result_input.layers_scale;
            }
            if (input.fw_ret_GUST.size() < n_layers) input.fw_ret_GUST.resize(n_layers);
            if (input.fw_ret_P.size() < n_layers) input.fw_ret_P.resize(n_layers);
            if (input.fw_ret_V_max.size() < n_layers) input.fw_ret_V_max.resize(n_layers);
            if (input.fw_ret_VX.size() < n_layers) input.fw_ret_VX.resize(n_layers);
            if (input.fw_ret_VY.size() < n_layers) input.fw_ret_VY.resize(n_layers);
            if (input.fw_ret_VZ.size() < n_layers) input.fw_ret_VZ.resize(n_layers);

            for (size_t l = 0; l < n_layers; ++l) {
                if (l < result_input.fw_ret_GUST.size()) {
                    update_max(input.fw_ret_GUST[l], result_input.fw_ret_GUST[l]);
                }
                if (l < result_input.fw_ret_P.size()) {
                    update_max(input.fw_ret_P[l], result_input.fw_ret_P[l]);
                }
                if (l < result_input.fw_ret_VX.size() && l < result_input.fw_ret_VY.size() && l < result_input.fw_ret_VZ.size()) {
                    update_max(input.fw_ret_V_max[l], calculate_vtot(result_input.fw_ret_VX[l], result_input.fw_ret_VY[l], result_input.fw_ret_VZ[l]));
                    update_max(input.fw_ret_VX[l], result_input.fw_ret_VX[l]);
                    update_max(input.fw_ret_VY[l], result_input.fw_ret_VY[l]);
                    update_max(input.fw_ret_VZ[l], result_input.fw_ret_VZ[l]);
                }
            }

            // Also keep legacy individual layer fields updated
            update_max(input.fw_ret_GUST_2m, result_input.fw_ret_GUST_2m);
            update_max(input.fw_ret_GUST_8m, result_input.fw_ret_GUST_8m);
            update_max(input.fw_ret_GUST_20m, result_input.fw_ret_GUST_20m);
            update_max(input.fw_ret_GUST_100m, result_input.fw_ret_GUST_100m);

            update_max(input.fw_ret_P_2m, result_input.fw_ret_P_2m);
            update_max(input.fw_ret_P_8m, result_input.fw_ret_P_8m);
            update_max(input.fw_ret_P_20m, result_input.fw_ret_P_20m);
            update_max(input.fw_ret_P_100m, result_input.fw_ret_P_100m);

            update_max(input.fw_ret_V_2m_max, calculate_vtot(result_input.fw_ret_VX_2m, result_input.fw_ret_VY_2m, result_input.fw_ret_VZ_2m));
            update_max(input.fw_ret_V_8m_max, calculate_vtot(result_input.fw_ret_VX_8m, result_input.fw_ret_VY_8m, result_input.fw_ret_VZ_8m));
            update_max(input.fw_ret_V_20m_max, calculate_vtot(result_input.fw_ret_VX_20m, result_input.fw_ret_VY_20m, result_input.fw_ret_VZ_20m));
            update_max(input.fw_ret_V_100m_max, calculate_vtot(result_input.fw_ret_VX_100m, result_input.fw_ret_VY_100m, result_input.fw_ret_VZ_100m));

            update_max(input.fw_ret_VX_2m, result_input.fw_ret_VX_2m);
            update_max(input.fw_ret_VY_2m, result_input.fw_ret_VY_2m);
            update_max(input.fw_ret_VZ_2m, result_input.fw_ret_VZ_2m);
            update_max(input.fw_ret_VX_8m, result_input.fw_ret_VX_8m);
            update_max(input.fw_ret_VY_8m, result_input.fw_ret_VY_8m);
            update_max(input.fw_ret_VZ_8m, result_input.fw_ret_VZ_8m);
            update_max(input.fw_ret_VX_20m, result_input.fw_ret_VX_20m);
            update_max(input.fw_ret_VY_20m, result_input.fw_ret_VY_20m);
            update_max(input.fw_ret_VZ_20m, result_input.fw_ret_VZ_20m);
            update_max(input.fw_ret_VX_100m, result_input.fw_ret_VX_100m);
            update_max(input.fw_ret_VY_100m, result_input.fw_ret_VY_100m);
            update_max(input.fw_ret_VZ_100m, result_input.fw_ret_VZ_100m);
        }

    } else if(g_parser.IsArgSet("dynamic")) {
        //the dynamic mode: the RANS solver for this wind
        if(FWCallDynamic(g_parser,input) < 0)
        {
            FF::coutE << "Error while running the dynamic model" << std::endl;
            return -1;
        }
    } else {
        //based on this DEM, start the modelling
        // (a run inside FastHazard that was asked to stop: common/ffrun.h)
        if(FFRunStopped()) return -1;
        if(FWCallModel(input,false) < 0)
        {
            FF::coutE << "Error while running model" << std::endl;
            return -1;
        }
    }

    //write output to disk
    if(FFRunStopped()) return -1;
    if(FWOutputResults(g_parser, input) < 0)
    {
        FF::coutE << "Error while writing model output" << std::endl;
        return -1;

    }


    {
        auto t2 = std::chrono::high_resolution_clock::now();

        /* Getting number of milliseconds as a double. */
        std::chrono::duration<double, std::milli> ms_double = t2 - t1;
        FF::coutI << "duration: " <<  ms_double.count()/ 1000.0<< " s\n";
    }


    return 0;
}


#endif //FW_MAINCLIFUNC_H
