//
// Created for FastDrought CLI
//

#ifndef FD_MAINCLIFUNC_H
#define FD_MAINCLIFUNC_H

#include "../util/platform/fhprojpaths.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <thread>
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
#include "fdmodelinput.h"
#include "fdoptions.h"
#include "fdinputprepare.h"
#include "fdcallmodel.h"
#include "fdoutput.h"

inline int fdmainclifunc(int argc, const char ** argv)
{
    FF::coutI << "FastDrought command line tool, version " << FASTHAZARD_VERSION_STRING << " , " << __DATE__ << std::endl;
    FF::coutI << "This software is a commercial property of FastHazard, the Netherlands" << std::endl;
    FF::coutI << "Do not share this software without explicit permission of its original owner" << std::endl;
    FF::coutI << " " << std::endl;

    // Set search paths for proj.db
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
    AddCLDroughtOptions(g_parser);

    // Parse command line arguments
    if (parse_args(g_parser, argc, argv) < 0)
    {
        FF::coutE << "Error encountered while parsing input: " << ff_error << std::endl;
        FF::coutE << "Use -help for an explanation on usage." << std::endl;
        return -1;
    }

    if (g_parser.IsArgSet("verbose"))
    {
        g_doprint_debug = true;
    }
    else
    {
        g_doprint_debug = false;
    }

#if FF_HAS_OMP
    omp_set_num_threads(std::thread::hardware_concurrency());
    if (g_parser.IsArgSet("cores"))
    {
        omp_set_dynamic(0);
        omp_set_num_threads(g_parser.GetValueI("cores", 0));
        FF::coutI << "Setting thread count to: " << g_parser.GetValueI("cores", 0) << std::endl;
    }
    #pragma omp parallel
    {
        #pragma omp single
        {
            FF::coutI << "Number of worker threads: " << omp_get_num_threads()
                      << " (Hardware concurrency: " << std::thread::hardware_concurrency() << ")" << std::endl;
        }
    }
#endif

    CLIHelpPrinting(g_parser);

    if (g_parser.IsArgSet("help") || g_parser.IsArgSet("helpfull"))
    {
        return 0;
    }

    std::string ff_input_token = "";
    if (g_parser.IsArgSet("token"))
    {
        ff_input_token = g_parser.GetValue("token", 0);
    }

#if FF_HAS_AUTH
    ff_input_token = CLICheckAuth(g_parser, ff_input_token);
    if (ff_input_token == "")
    {
        return -1;
    }
#else
    if (g_parser.IsArgSet("key"))
    {
        ff_input_token = FHDataToken(g_parser.GetValue("key", 0));
    }
#endif

    CLIInitGDAL();

    FDInputs input;
    input.ff_input_token = ff_input_token;

    // 1. Prepare Inputs
    int prep_res = FDInputPrepare(g_parser, input);
    if (prep_res != 0)
    {
        FF::coutE << "[!] Failed to prepare FastDrought inputs." << std::endl;
        return prep_res;
    }

    // 2. Call Simulation Model
    int sim_res = FDCallModel(input);
    if (sim_res != 0)
    {
        FF::coutE << "[!] FastDrought model simulation failed." << std::endl;
        return sim_res;
    }

    // 3. Write Output Rasters
    int out_res = FDOutputResults(g_parser, input);
    if (out_res != 0)
    {
        FF::coutE << "[!] Failed to write some FastDrought output files." << std::endl;
        return out_res;
    }

    auto t2 = std::chrono::high_resolution_clock::now();
    std::chrono::duration<double, std::milli> ms_double = t2 - t1;
    FF::coutI << "=================================================================" << std::endl;
    FF::coutI << "[-] FastDrought execution complete in: " << (ms_double.count() / 1000.0) << " seconds." << std::endl;
    FF::coutI << "=================================================================" << std::endl;

    return 0;
}

#endif // FD_MAINCLIFUNC_H
