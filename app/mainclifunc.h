#ifndef MAINCLIFUNC_H
#define MAINCLIFUNC_H

#include "ffwaterbalance.h"
#include "../util/platform/fhprojpaths.h"
#include "floodprocessgridfeed.h"

inline int MainCLIFunc(int argc, const char ** argv)
{

    FF_INFO("==========================================================================");
    FF_INFO("==   FastFlood,      Fast Hazard B.V., The Netherlands");
    FF::coutI << "==  FastFlood command line tool, version " << FASTHAZARD_VERSION_STRING  << " , " << __DATE__ << std::endl;
    FF::coutI << "==  This software is a commercial property of FastHazard B.V. , the Netherlands" <<std::endl;
    FF::coutI << "==  Do not share this software without explicit permission of its original owner" << std::endl;
    FF::coutI << "==  Contact info@fasthazard.com or use -help for more information " << std::endl;
    FF_INFO("==========================================================================");
    FF::coutI << " " << std::endl;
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


    ArgParser g_parser;

    AddCLOptions(g_parser);

    FFInputs g_input;

    FF::cout << " " << std::endl;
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
#if FF_CLI_GPU
    if(g_parser.IsArgSet("gpulist"))
    {
        FF::coutI << FFGpuDescribe() << std::endl;
        return 0;
    }
#endif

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

    g_input.ff_input_token = ff_input_token;

    if(g_parser.IsArgSet("dyn_noopenmp"))
    {
         g_input.use_openmp = false;
    }
    if(g_parser.IsArgSet("dyn_noflow"))
    {
        g_input.do_flow=false;
    }

    auto t1 = std::chrono::high_resolution_clock::now();

    CLIInitGDAL();


    bool do_sim = true;
    bool failed = false;          // a fatal error: the program ends with exit code 1

    //read input runfile? NOT IMPLEMENTED YET, EMPTY FUNCTION
    if(do_sim)
    {
        if(load_runfile() < 0)
        {
            FF::coutE << "Error encountered while reading input runfile: " << FFLastError() << std::endl;
            FF::coutE << "use -help for an explenation on usage" <<std::endl;
            clear_maps();
            do_sim =false;
            failed = true;

        }
    }

    FF::cout << "Finished loading runfile" <<std::endl;


    if(load_maps(g_parser, g_input) < 0)
    {

        FF::coutE << "Error encountered while reading input files: " << FFLastError() << std::endl;
        FF::coutE << "use -help for an explenation on usage" <<std::endl;
        clear_maps();
        do_sim =false;
        failed = true;

    }
    FF::coutI << "Finished loading maps" <<std::endl;


    std::vector<FFInputs> g_inputs_feed;

    if(do_sim)
    {
        //copy original values for temporary usage
        ArgParser g_parser_org = g_parser;


        FF_INFO("==========================================================================");
        FF_INFO("==Prepare input data and structures for primary model ");
        FF_INFO("==========================================================================");
        if(LoadInputPrepareOutput(g_parser,g_input) < 0)
        {
            FF::coutE << "A fatal error occured during input data reading and output preparation"<<std::endl;
            do_sim = false;
            failed = true;
        }else
        {
            if(g_parser.IsArgSet("autoprocessgridfeed") && (g_parser.IsArgSet("autohazard")|| g_parser.IsArgSet("autoforecast")))
            {
                //inline const std::vector<std::string> g_floodprocesses_ordered = {"flashflood","fluvialflood","coastalflood","dambreak"};

                std::vector<GeoMapf*> data_lr_globals;
                bool data_lr_globals_set = false;

                std::string active_processes = "";
                if(g_parser.IsArgSet("autohazard"))
                {
                    active_processes =g_parser.GetValue("autohazard",4);
                }else if(g_parser.IsArgSet("autoforecast"))
                {
                    active_processes =g_parser.GetValue("autoforecast",4);
                }
                int count = 0;
                std::string keep = "flashflood";
                //get the new domains we have to do first
                for(int i = 0; i < g_floodprocesses_ordered.size(); i++)
                {
                    if(active_processes.find(g_floodprocesses_ordered[i]) != std::string::npos)
                    {
                        if(count != 0)
                        {
                            ArgParser g_parser_org_i = g_parser_org;
                            FFInputs g_input_i;
                            g_input_i.ff_input_token = g_input.ff_input_token;
                            g_input_i.use_openmp = g_input.use_openmp;

                            g_inputs_feed.push_back(g_input_i);

                            if(!data_lr_globals_set){

                                std::string customurl = "";
                                if(g_parser.IsArgSet("customurl"))
                                {
                                    customurl = g_parser.GetValue("customurl",0);
                                }
                                data_lr_globals = DownloadAndParseGlobalTiledAlt("globals",80,g_input.ff_ret_WH.get(),g_input.ff_input_token,1.0,customurl);

                                data_lr_globals_set = true;
                                if(data_lr_globals.size() == 0 || AnyNullPtr(data_lr_globals))
                                {
                                    FF_ERROR("Error downloading global landscape parameters for setting up process grid feed ");
                                    do_sim = false;
                                    break;
                                }
                            }

                            FF_INFO("==========================================================================");
                            FF_INFO("==Prepare input data and structures for process feed model " + to_string<int>(i));
                            FF_INFO("==========================================================================");

                            if(GenerateProcessFeedingInput(g_parser_org_i,g_inputs_feed[g_inputs_feed.size()-1],g_floodprocesses_ordered[i], g_input,data_lr_globals) < 0)
                            {
                                FF_ERROR("Error setting up process grid feed ");
                                do_sim = false;
                                break;
                            }
                        }else if(count == 0)
                        {
                            keep =g_floodprocesses_ordered[i];
                        }
                        count ++;
                    }
                }
            }
        }
    }

    if(do_sim)
    {
        if(OutputInput(g_parser,g_input) < 0)
        {
            FF::coutE << "A fatal error occured during the writing of output data related to the input layers, continuing simulation"<<std::endl;
        }
    }

    if(do_sim)
    {
        if(g_inputs_feed.size() > 0)
        {
            for(int i = 0;i <g_inputs_feed.size(); i++ )
            {
                FF_INFO("==========================================================================");
                FF_INFO("==Run process feed model " + to_string<int>(i));
                FF_INFO("==========================================================================");

                if(CLIRunModel(g_inputs_feed[i]) < 0 )
                {
                    FF::coutE << "A fatal error occured during the simulation"<<std::endl;
                    do_sim = false;
                    break;
                }
            }

            //warp output whmax to final model domain
            if(g_input.BCONDWHMAP && do_sim)
            {
                for(int i = 0; i < g_inputs_feed.size(); i++)
                {
                    if(g_inputs_feed[i].ff_ret_WH)
                    {
                        RasterWarp(g_input.BCONDWHMAP.get(),{g_inputs_feed[i].ff_ret_WH.get()},"bilinear");
                        writeRaster(*g_inputs_feed[i].ff_ret_WH,"wh_feed_"+to_string<int>(i)+".tif");
                        writeRaster(*g_inputs_feed[i].DEM,"dem_feed_"+to_string<int>(i)+".tif");
                    }
                }
            }
        }
        if(do_sim)
        {
            FF_INFO("==========================================================================");
            FF_INFO("==Run Primary Model domain and processes");
            FF_INFO("==========================================================================");

            // (a run inside FastHazard that was asked to stop: common/ffrun.h)
            if(FFRunStopped()) return -1;
            if(CLIRunModel(g_input) < 0)
            {
                FF::coutE << "A fatal error occured during the simulation"<<std::endl;
                return -1;
            }
        }

    }






    if(do_sim)
    {

        FF_INFO("==========================================================================");
        FF_INFO("==Writing Output");
        FF_INFO("==========================================================================");

        if(FFRunStopped()) return -1;
        FFReportWaterBalance(g_input);
        FFReportSea(g_input);
        if(CLIFFOutputWrite(g_parser,g_input) < 0)
        {
            FF::coutE << "Some error occured during the writing of output files based on model results"<<std::endl;
        }
    }


    //clear all allocated memory, should be empty due to usage of shared_ptr and unique_ptr
    clear_maps();


    auto t2 = std::chrono::high_resolution_clock::now();

    /* Getting number of milliseconds as a double. */
    std::chrono::duration<double, std::milli> ms_double = t2 - t1;
    FF::coutI << "duration: " <<  ms_double.count()/ 1000.0<< " s\n";

    if(FFLastError().size() > 0)
    {
        FF::coutI << FFLastError() << std::endl;
        FF::coutI << "fatal error, closing" << std::endl;
        failed = true;
    }else
    {
        FF::coutI << "done, closing" << std::endl;
    }
    return failed? 1 : 0;


}


#endif // MAINCLIFUNC_H
