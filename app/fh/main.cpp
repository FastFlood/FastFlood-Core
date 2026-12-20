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
#include "../util/platform/fhprojpaths.h"
#include "ogr_srs_api.h"

#include "../util/platform/executablepath.h"
#include "../util/platform/crashhandler.h"
#include "../util/platform/fhconsole.h"
#include "../util/platform/fhdpi.h"
#include <curl/curl.h>

//include all definitions that impact all the header files, as well as some general defs
#include "../common/defines.h"
#include "../common/fferror.h"

#include <Eigen/Core>
#include "../io/csv.h"
#include "../io/ffio.h"

#include "climodelinputs.h"

#if FF_HAS_VISUAL
#include "../fh/initializeapp.h"
#include "../../common/registry/scenariolink.h"
#include "../../util/platform/fhlinkhandler.h"
#include "../../util/platform/fhlinkforward.h"
#include "../../visualization/ui/fhsplash.h"
#include "../../common/fhcache.h"
#if FH_HAS_INAPP_MODELS
#include "../models/hazardmodelentries.h"
#endif
#endif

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


#include "climodelinputs.h"
#include "ffoptions.h"
#include "../io/iorunfile.h"

#include "../math/spline.h"

#include "../util/auth.h"
#include "fhoptions.h"

#include "ffinputprepare.h"
#include "clicallmodel.h"
#include "ffoutput.h"
#include <string>
#include "filesystem"
#include "proj.h"
#include "../../common/threading/background.h"

#if FF_HAS_FULLFLOOD_GPU && defined(_WIN32)
//ask the drivers of laptops with two GPUs for the high performance GPU (for the GPU solver of the dynamic model)
extern "C"
{
    __declspec(dllexport) unsigned long NvOptimusEnablement = 1;
    __declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}
#endif

int main(int argc, const char ** argv)
{
    //Per-Monitor v2 DPI awareness, before any window (the splash screen) and before GLFW (fhdpi.h)
    FHSetPerMonitorDpiAwareV2();
    //on Windows a window program: the messages go to the console it was started from, if any
    FHAttachParentConsole();
    //a report with the stack when it crashes (crash_fh_<time>.txt next to the program)
    FHInstallCrashHandler("fh");
    //the connections are made from several threads (map tiles, terrain, account, data): set up once, before any thread
    curl_global_init(CURL_GLOBAL_DEFAULT);
    FF::coutI << "FastHazard Visual tool, version " << FASTHAZARD_VERSION_STRING << " , " << __DATE__ << std::endl;
    FF::coutI << "This software is a commercial property of FastHazard, the Netherlands" <<std::endl;
    FF::coutI << "Do not share this software without explicit permission of its original owner" << std::endl;
    FF::coutI << " " << std::endl;

    //where the database of projections (proj.db) is (util/platform/fhprojpaths.h): next to the program, in a macOS
    //bundle, PROJ_DATA, the PROJ of the build, ...; only a proj.db this PROJ can read. Without it every reprojection
    //fails, and the map opens on a few metres at 0,0
    {
        FHProjSetupResult proj = FHProjSetup();
        if(!proj.folder.empty()) FF::coutI << "proj.db: " << proj.folder << std::endl;
        if(!proj.message.empty()) FF::coutI << proj.message << std::endl;
    }


    ArgParser g_parser;

    AddFHCLOptions(g_parser);

    FF::cout << " " << std::endl;
#if FF_HAS_VISUAL
    //a link as the argument (the browser starts the program with fasthazard://open?modelid=...: see fhlinkhandler.h):
    //taken out before the options are parsed, opened when the window is there
    std::vector<const char *> args_kept;
    for(int i = 0; i < argc; i++)
    {
        if(i > 0 && argv[i] != nullptr && argv[i][0] != '-' && fhlink::IsLink(argv[i]))
        {
            GetStartupLink() = argv[i];
            continue;
        }
        args_kept.push_back(argv[i]);
    }
    argc = (int)args_kept.size();
    argv = args_kept.data();
    //a link alone (as the browser starts the program, fhlinkhandler.h: -nosplash and the link): to the FastHazard of
    //this user that is open already, which shows it; this one then ends (fhlinkforward.h)
    if(!GetStartupLink().empty())
    {
        bool only_link = true;
        for(int i = 1; i < argc; i++)
        {
            if(std::string(argv[i]) != "-nosplash") only_link = false;
        }
        if(only_link && FHForwardLink(GetStartupLink()))
        {
            std::cout << "The link was opened in the FastHazard that is open" << std::endl;
            return 0;
        }
    }
#endif
    //parse arguments
    if(parse_args(g_parser, argc, argv) < 0)
    {
        FF::coutE << "Error encountered while parsing input: " << FFLastError() << std::endl;
        FF::coutE << "use -help for an explenation on usage" <<std::endl;
        return -1;
    }

    if(g_parser.IsArgSet("verbose"))
    {
        g_doprint_debug = true;
    }else
    {
        g_doprint_debug = false;
    }

#if FF_HAS_OMP

    omp_set_num_threads(std::thread::hardware_concurrency());
    if(g_parser.IsArgSet("cores"))
    {
        omp_set_dynamic(0);
        omp_set_num_threads(g_parser.GetValueI("cores",0));
        FF::cout << "try setting threads to"<< g_parser.GetValueI("cores",0)<<std::endl;
    }
#ifdef __EMSCRIPTEN__
    // (in a page this is the thread of the page itself: the threads of OpenMP start with the first parallel loop of the
    // program, not here; the line says how many there will be, for the start log of the Android app)
    FF::coutI << "Threads: " << omp_get_max_threads() << " (" << std::thread::hardware_concurrency() << " cores)" << std::endl;
#else
    #pragma omp parallel
    {
        #pragma omp single
        {
            if(g_doprint_debug)
            {
                FF::coutI << "Number of threads: " << omp_get_num_threads() << " " << std::thread::hardware_concurrency() << std::endl;
            }

        }

    }
#endif
#endif

    CLIHelpPrinting(g_parser);

#if FF_HAS_VISUAL
    //a script to run in the application (feature tests: it closes when the script is done, unless -noquit)
    if(g_parser.IsArgSet("run"))
    {
        GetStartupScript().path = std::filesystem::absolute(g_parser.GetValue("run",0)).string();
        GetStartupScript().keep_open = g_parser.IsArgSet("noquit");
    }
    if(g_parser.IsArgSet("open"))
    {
        GetStartupLink() = g_parser.GetValue("open",0);
    }
    // the links of the website to this program: registered for this user; also from the settings of the program
    if(g_parser.IsArgSet("registerlinks"))
    {
        std::string err;
        bool ok = FHRegisterLinkHandler(err);
        std::cout << (ok? "fasthazard:// links now open this program" : "Could not register the links: " + err) << std::endl;
        return ok? 0 : 1;
    }
#endif

    if(g_parser.IsArgSet("help") || g_parser.IsArgSet("helpfull"))
    {
        return 0;
    }

    std::string ff_input_token ="";
    if(g_parser.IsArgSet("token"))
    {
        ff_input_token = g_parser.GetValue("token",0);
    }

#if FF_HAS_VISUAL
    //the application starts without a key as well (local data, or signing in to the account in the application). A key
    //is kept as it is: its data token is made when data is downloaded (FHDataToken), so a slow or missing connection
    //does not hold up the start; the hazard models started from the interface get the same key and number of cores
    if(g_parser.IsArgSet("key"))
    {
        GetCommandLineSettings().key = g_parser.GetValue("key",0);
        GetSessionManager().UseKey(g_parser.GetValue("key",0));
    }
    if(!ff_input_token.empty())
    {
        GetCommandLineSettings().token = ff_input_token;
    }
#else
    if(g_parser.IsArgSet("key"))
    {
        ff_input_token = CLICheckAuth(g_parser,ff_input_token);
    }
    (void)(ff_input_token);
#endif
#if FF_HAS_VISUAL
    if(g_parser.IsArgSet("cores"))
    {
        GetCommandLineSettings().cores = g_parser.GetValueI("cores",0);
    }
#endif
#if FH_HAS_INAPP_MODELS
    // the hazard models inside FastHazard (app/models): in its memory when chosen in the settings of the models or with
    // -models_in_app, else as programs of their own
    CLIInAppModels() = [](const std::string & program) { return FindHazardModel(program); };
    GetCommandLineSettings().in_app = g_parser.IsArgSet("models_in_app") ||
                                      GeneralSettingsManager::getInstance().getSetting<std::string>("ModelsInApp","0") == "1";
#endif

    auto t1 = std::chrono::high_resolution_clock::now();

#ifdef __EMSCRIPTEN__
    // (the steps of the start in a page, for the start log of the Android app: where it is if it stops)
    FF::coutI << "Start: GDAL" << std::endl;
#endif
    CLIInitGDAL();

#if FF_HAS_VISUAL

    //if(g_parser.IsArgSet("visual"))
    {

        //the splash screen while the interface starts (not for scripts run with -run, or with -nosplash)
        bool splash = !g_parser.IsArgSet("run") && !g_parser.IsArgSet("nosplash");
#if defined(__EMSCRIPTEN__)
        splash = false;   // (the page shows its own while the program loads; it has one window)
#endif
        if(splash)
        {
            FHSplashShow();
        }
#ifdef __EMSCRIPTEN__
        FF::coutI << "Start: the interface" << std::endl;
#endif
        int init = InitializeApp();
#ifdef __EMSCRIPTEN__
        FF::coutI << "Start: the interface is ready" << std::endl;
#endif
        if(splash)
        {
            FHSplashClose(0.8);
        }
        if(init < 0)
        {
            FF::coutE << "Could not open visual interface, closing app: " << FFLastError() << std::endl;
            FF::coutE << "use -help for an explenation on usage" <<std::endl;
            return -1;
        }else
        {
            MainAppLoop();
        }
    }
#endif


#if FF_HAS_VISUAL && defined(__EMSCRIPTEN__)
    //in the browser the frames are callbacks of the page (FFApp::MainLoop): main returns, the program keeps running
    return 0;
#endif
#if FF_HAS_VISUAL
    //if(g_parser.IsArgSet("visual"))
    {
        CloseAndJoinAppOnUserQuit();

        //the window is closed: stop what runs in the background, keep the settings, and end the program right away
        // threads of downloads, tools and scripts would otherwise keep the process alive
        GetToolRunManager().CancelAll();
        // no new background tasks; the running ones get a moment to finish what they write
        FHBackgroundStop(0.5);
        // the caches back within their limits, or cleared when the settings say so: on a thread of its own, for a moment
        //at most, so closing is not held up; what it did not reach goes at the next start
        fhcache::TrimOnExit(0.3,GeneralSettingsManager::getInstance().getSetting<std::string>("ClearCachesOnExit","0") == "1");
        GeneralSettingsManager::getInstance().Flush();
        std::cout.flush();
        std::cerr.flush();
        std::fflush(nullptr);
        std::_Exit(FFLastError().empty()? 0 : 1);
    }
#endif

    auto t2 = std::chrono::high_resolution_clock::now();

    /* Getting number of milliseconds as a double. */
    std::chrono::duration<double, std::milli> ms_double = t2 - t1;
    if(g_doprint_debug)
    {
        FF::coutI << "duration: " <<  ms_double.count()/ 1000.0<< " s\n";
    }

    if(FFLastError().size() > 0)
    {
        FF::coutI << FFLastError() << std::endl;
        FF::coutI << "fatal error, closing" << std::endl;
    }else
    {
        if(g_doprint_debug)
        {
            FF::coutI << "done, closing" << std::endl;
        }
    }
    return 1;

}
