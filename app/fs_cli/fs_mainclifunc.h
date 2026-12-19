//
// the fastslide command line program: the function of fastslide.exe (fastslide_cmd.cpp; it sets FF_HAS_AUTH before it
// includes this), and of the tests
//
#ifndef FS_MAINCLIFUNC_H
#define FS_MAINCLIFUNC_H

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

#include "climodelinputs.h"

#if FF_HAS_OMP
#include "omp.h"
#endif

#include "json/json.hpp"
#include "map/map.h"
#include "../util/stringutil.h"
#include "../util/listhelpers.h"

#include "../io/iogdal.h"
#include "../geospatial/map/algorithms.h"
#include "filter/dtmfilter.h"

#include "shape/shapefile.h"
#include "../io/iogdalshape.h"
#include "../algorithms/rasteralgorithms/rasterize.h"
#include "../algorithms/rasteralgorithms/rasterreduce.h"

#include "../web/demdownload.h"
#include "../web/glbdownload.h"
#include "../web/gendownload.h"

#include "../algorithms/rasteralgorithms/precipitationalg.h"
#include "../web/download.h"

#if FF_HAS_MODEL
#include "fastflood/fastflood.h"
#include "fullflood/fullflood.h"
#endif

#include "auth.h"

#include "climodelinputs.h"
#include "ffoptions.h"
#include "../io/iorunfile.h"

#include "../math/spline.h"

#include "ffinputprepare.h"
#include "clicallmodel.h"
#include "ffoutput.h"
#include <string>
#include "filesystem"
#include "proj.h"


#include "fscallmodel.h"
#include "fsoutput.h"
#include "fsmodelinput.h"
#include "fsinputprepare.h"
#include "mainclifunc.h"
#include "fsoptions.h"


inline int fsmainclifunc(int argc, const char ** argv)
{
    FF::coutI << "FastSlide command line tool, version " << FASTHAZARD_VERSION_STRING << " , "<< __DATE__ << std::endl;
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

    AddCLSlideOptions(g_parser);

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

    FSInputs input;
    input.ff_input_token = ff_input_token;

    if( FSInputPrepare(g_parser,input) < 0)
    {

        FF::coutE << "Error while preparing model input" << std::endl;
        return -1;

    }

    //based on this DEM, start the modelling
    // (a run inside FastHazard that was asked to stop: common/ffrun.h)
    if(FFRunStopped()) return -1;
    if(FSCallModel(input) < 0)
    {
        FF::coutE << "Error while running model" << std::endl;
        return -1;

    }

    //write output to disk
    if(FFRunStopped()) return -1;
    if(FSOutputResults(g_parser, input) < 0)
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

#endif // FS_MAINCLIFUNC_H
