//
// Created for FastWildFire (FastFire) CLI
//

#ifndef FWF_MAINCLIFUNC_H
#define FWF_MAINCLIFUNC_H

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
#include "fwfoptions.h"
#include "fwfmodelinput.h"
#include "fwfinputprepare.h"
#include "fwfcallmodel.h"
#include "fwfoutput.h"

inline int fwfmainclifunc(int argc, const char ** argv)
{
    FF::coutI << "FastWildfire (FastFire) command line tool, version " << FASTHAZARD_VERSION_STRING << " , " << __DATE__ << std::endl;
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
    AddCLWildfireOptions(g_parser);

    if (parse_args(g_parser, argc, argv) < 0)
    {
        FF::coutE << "Error encountered while parsing input: " << FFLastError() << std::endl;
        FF::coutE << "Use -help for an explanation on usage" << std::endl;
        return -1;
    }

    if (g_parser.IsArgSet("verbose"))
    {
        FFSetDebug(true);
    }
    else
    {
        FFSetDebug(false);
    }

#if FF_HAS_OMP
    omp_set_num_threads(std::thread::hardware_concurrency());
    if (g_parser.IsArgSet("cores"))
    {
        omp_set_dynamic(0);
        omp_set_num_threads(g_parser.GetValueI("cores", 0));
        FF::cout << "Setting threads to " << g_parser.GetValueI("cores", 0) << std::endl;
    }
    // (the threads a parallel loop of this thread gets)
    FF::coutI << "Number of threads: " << omp_get_max_threads() << " (hardware concurrency: " << std::thread::hardware_concurrency() << ")" << std::endl;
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
#else
    if (g_parser.IsArgSet("key"))
    {
        ff_input_token = FHDataToken(g_parser.GetValue("key", 0));
    }
#endif

    FF::coutI << "Initializing GDAL..." << std::endl;
    CLIInitGDAL();

    FWFInputs input;
    input.ff_input_token = ff_input_token;

    if (FWFInputPrepare(g_parser, input) < 0)
    {
        FF::coutE << "Error while preparing FastWildfire model inputs." << std::endl;
        return -1;
    }

    bool dosim = g_parser.IsArgSet("sim")
                 || g_parser.IsArgSet("autohazard")
                 || g_parser.IsArgSet("autoscenario")
                 || g_parser.IsArgSet("ffwiout")
                 || g_parser.IsArgSet("ffdiout")
                 || g_parser.IsArgSet("ffwimetout")
                 || g_parser.IsArgSet("ffdimetout")
                 || g_parser.IsArgSet("hybout")
                 || g_parser.IsArgSet("jout")
                 || g_parser.IsArgSet("riskout")
                 || g_parser.IsArgSet("spreadout")
                 || g_parser.IsArgSet("exposureout")
                 || g_parser.IsArgSet("emberout")
                 || g_parser.IsArgSet("radiantout")
                 || g_parser.IsArgSet("curingout")
                 || g_parser.IsArgSet("gfdiout")
                 || g_parser.IsArgSet("regimeout")
                 || g_parser.IsArgSet("rhout")
                 || g_parser.IsArgSet("deltaout")
                 || g_parser.IsArgSet("benefitout")
                 || g_parser.IsArgSet("fuelout")
                 || g_parser.IsArgSet("dirout")
                 || g_parser.IsArgSet("allsectors");

    if (dosim)
    {
        // (a run inside FastHazard that was asked to stop: common/ffrun.h)
        if(FFRunStopped()) return -1;
        if (FWFCallModel(input, false) < 0)
        {
            FF::coutE << "Error while executing FastWildfire model." << std::endl;
            return -1;
        }
    }
    else
    {
        FF::coutI << "No simulation flag set (-sim, -autohazard, or output flags). Skipping model run." << std::endl;
    }

    if (FWFRunSpread(g_parser, input) < 0)
    {
        FF::coutE << "Error while simulating the fire spread." << std::endl;
        return -1;
    }

    if(FFRunStopped()) return -1;
    if (FWFOutputResults(g_parser, input) < 0)
    {
        FF::coutE << "Error while writing FastWildfire model outputs." << std::endl;
        return -1;
    }

    {
        auto t2 = std::chrono::high_resolution_clock::now();
        std::chrono::duration<double, std::milli> ms_double = t2 - t1;
        FF::coutI << "FastWildfire duration: " << ms_double.count() / 1000.0 << " s\n";
    }

    return 0;
}

#endif // FWF_MAINCLIFUNC_H
