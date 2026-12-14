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

//include all definitions that impact all the header files, as well as some general defs

#include "../common/defines.h"
#include "../common/fferror.h"

#include <Eigen/Core>
#include "../io/csv.h"
#include "../io/ffio.h"

#include "../climodelinputs.h"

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

#include "../../util/auth.h"

#include "../climodelinputs.h"
#include "../ffoptions.h"
#include "../io/iorunfile.h"

#include "../math/spline.h"

#include "ffinputprepare.h"
#include "clicallmodel.h"
#include "ffoutput.h"
#include <string>
#include "filesystem"
#include "proj.h"


#include "mainclifunc.h"
#include "../model/inputprepare/elevationbuild.h"
inline void AddCLExposureOptions(ArgParser &g_parser)
{
    g_parser.AddOption("version","Prints the version and compilation date",0,{},{},false);
    g_parser.AddOption("verbose","Output extra debug info",0,{},{},false);
    g_parser.AddOption("help","Prints the command line options",0,{},{},false);
    g_parser.AddOption("helpfull","Prints the command line options, and descriptions of all other parameters",0,{},{},false);

    g_parser.AddOption("autodem","Automatic setup of an elevation model, with all best practices applied, if other options are specified, they overwrite the auto-settings",5,{"DOUBLE","DOUBLE","DOUBLE","DOUBLE", "STRING"},{"Bounding box ulx","Bounding box uly","Bounding box brx","Bounding box bry","resolution, low medium or high"},false);

    g_parser.AddOption("fillgaps","",1,{"INT"},{"Maximum pixel size of the gap to be filled, typical option is 10 "},false);

    g_parser.AddOption("dfhydro","Hydrological fill: depressions filled so every cell drains to the edge",0,{},{},false);
    g_parser.AddOption("dfhydrocut","Carry out a hydrocorrection filter on the input elevation data",1,{},{},false);
#if FF_HAS_OPENCV
    g_parser.AddOption("dfnoise","Noise correction filter (bilateral filter)",3,{"DOUBLE","DOUBLE","DOUBLE"},{"The radius of the filter in pixels (Default=10)","Spatial strength (default = 5)","General strength (default =1)"},false);
#endif
    g_parser.AddOption("dfdtm","Terrain model filter, attempts removal of vegetation and buildings",2,{"DOUBLE","DOUBLE"},{"Sensitivity multiplier (default = 1.0)","Iterations (default = 200)"},false);
    g_parser.AddOption("d_dem","Download an elevation model (set by -autodem)",6,{"STRING","STRING","DOUBLE","DOUBLE","DOUBLE","DOUBLE"},{"The source (cop30)","The resolution (for example 20m)","Bounding box ulx","Bounding box uly","Bounding box brx","Bounding box bry"},false);
    g_parser.AddOption("demsource","The global elevation for -autodem: cop30 (default) or gem15",1,{"STRING"},{"The name of the elevation source"},false);
    g_parser.AddOption("dfriver","River enforcement: the beds of the global river network made to fall monotonically (bridges and obstacles removed)",0,{},{},false);
    g_parser.AddOption("nobathest","No river bathymetry estimate (by default the bed of permanent water wider than a few cells is estimated and cut into the elevation)",0,{},{},false);
    g_parser.AddOption("mult_bath","Multiplier of the estimated river bathymetry depth",1,{"DOUBLE"},{"The value of the depth multiplier (default 1)"},false);
    g_parser.AddOption("bathout","Write the estimated river bathymetry depth (meters below the original elevation)",1,{"STRING"},{"Output file location"},false);
    g_parser.AddOption("nohydrocut","Do not apply the hydrological cut that -autodem applies by default",0,{},{},false);
    g_parser.AddOption("d_demfillnational","For the current DEM, checks which national DEM's might supplement and be blended in, and does so automatically",0,{},{},false);

    g_parser.AddOption("customurl","Custom url template to use when fetching data",1,{"STRING"},{"the url template"},false);

    g_parser.AddOption("bn","Block Northern boundary",0,{},{},false);
    g_parser.AddOption("bs","Block Southern boundary",0,{},{},false);
    g_parser.AddOption("be","Block Eastern boundary",0,{},{},false);
    g_parser.AddOption("bw","Block Western boundary",0,{},{},false);

    g_parser.AddOption("key","API access token",1,{"STRING"},{"The API Access token to be used in verification of data access or local simulation"},false);
    g_parser.AddOption("use_key_cache","Use cached API access token",0,{},{"The API Access token to be used in verification of data access or local simulation is taken from local cache"},false);
    g_parser.AddOption("token","API data access token, usually automatically the same as the key",1,{"STRING"},{"The API Access token to be used in data access, usually not required as it can be the same as your key"},false);
    g_parser.AddOption("cores","The number of CPU cores to use when running the model, note that the fastflood method scales well up to 4 cores",1,{"INT"},{"Core count"},false);
    g_parser.AddOption("dout","Provide an output filename for Elevation (meter)",1,{"STRING"},{"Output file location"},false);

}
int main(int argc, const char ** argv)
{
    std::setlocale(LC_NUMERIC, "C");

    FF::coutI << "FastExposure command line tool, version " << FASTHAZARD_VERSION_STRING << " , "<< __DATE__ << std::endl;
    FF::coutI << "This software is a commercial property of FastHazard, the Netherlands" <<std::endl;
    FF::coutI << "Do not share this software without explicit permission of its original owner" << std::endl;
    FF::coutI << " " << std::endl;

    //set the current exe path for the proj.db lib search
    std::string cwd = std::filesystem::current_path().string();
    std::string exepath = getExecutableDirectory();
    const char * cstr[2] = {exepath.c_str(),cwd.c_str()};
    proj_context_set_search_paths(PJ_DEFAULT_CTX,1,&(cstr[0]));



    auto t1 = std::chrono::high_resolution_clock::now();


    ArgParser g_parser;

    AddCLExposureOptions(g_parser);

    //parse arguments
    if(parse_args(g_parser, argc, argv) < 0)
    {
        FF::coutE << "Error encountered while parsing input: " << ff_error << std::endl;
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
    #pragma omp parallel
    {
        #pragma omp single
        {
            FF::coutI << "Number of threads: " << omp_get_num_threads() << " " << std::thread::hardware_concurrency() << std::endl;

        }

    }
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

    // no key is needed: without one only local data and open data are used
    ff_input_token = CLICheckAuth(g_parser,ff_input_token);

    FF::coutI << "Init GDAL" << std::endl;

    CLIInitGDAL();

    if(!g_parser.IsArgSet("autodem"))
    {
        std::cout << "Could not detect autodem input option, see -help for more" << std::endl;
    }

    //load settings


    std::string customurl = "";
    if(g_parser.IsArgSet("customurl"))
    {
        customurl = g_parser.GetValue("customurl",0);
    }
    std::shared_ptr<GeoMapf> DEM;
    //load dem

    if(g_parser.IsArgSet("autodem"))
    {

        double auto_ulx = g_parser.GetValueD("autodem",0);
        double auto_uly = g_parser.GetValueD("autodem",1);
        double auto_brx = g_parser.GetValueD("autodem",2);
        double auto_bry = g_parser.GetValueD("autodem",3);

        FF::cout << "Autodem input " << auto_ulx << " " << auto_uly << " " << auto_brx << " " << auto_bry << "  res: "  <<g_parser.GetValueD("autodem",4) << std::endl;
        //download ensdem
        std::string resolution  = "2.5m";
        float resolution_size = 2.5;
        std::string dem_source = g_parser.IsArgSet("demsource")? g_parser.GetValue("demsource",0) : std::string("cop30");
        double kmeters_size;
        {
            float kmeters_size = 100;
            try
            {
                kmeters_size = std::sqrt(GetDomainSizeKMetersSquare(auto_ulx, auto_uly, auto_brx, auto_bry));

                //get max resolution based on national DEM's
                //std::vector<int> countries = GetPossibleCountryIDS(auto_ulx, auto_uly, auto_brx, auto_bry);
                //float pixelsize_min_ndems = GetDomainHighestNDEMDetail(countries);


            }catch(...)
            {
                kmeters_size = 100;
            }

            std::cout << "kmeters_size " << kmeters_size <<std::endl;
            if(g_parser.GetValue("autodem",4) == "veryhigh")
            {
                if(kmeters_size > 128.0 * 4.0)
                {
                    resolution = "300m";
                    resolution_size = 300;
                }else if(kmeters_size > 64.0 * 4.0)
                {
                    resolution = "150m";
                    resolution_size = 150;
                }else if(kmeters_size > 32.0 * 4.0)
                {
                    resolution = "80m";
                    resolution_size = 80;
                } else if(kmeters_size > 16.0 * 4.0)
                {
                    resolution = "40m";
                    resolution_size = 40;
                }else if(kmeters_size > 8.0 * 4.0)
                {
                    resolution = "20m";
                    resolution_size = 20;
                }else if(kmeters_size > 4.0 * 4.0)
                {
                    resolution = "10m";
                    resolution_size = 10;
                }else if(kmeters_size > 2.0 * 4.0)
                {
                    resolution = "5m";
                    resolution_size = 5;
                }
            }else if(g_parser.GetValue("autodem",4) == "high")
            {
                if(kmeters_size > 128.0 * 1.5)
                {
                    resolution = "300m";
                    resolution_size = 300;
                }else if(kmeters_size > 64.0 * 1.5)
                {
                    resolution = "150m";
                    resolution_size = 150;
                }else if(kmeters_size > 32.0 * 1.5)
                {
                    resolution = "80m";
                    resolution_size = 80;
                } else if(kmeters_size > 16.0 * 1.5)
                {
                    resolution = "40m";
                    resolution_size = 40;
                }else if(kmeters_size > 8.0 * 1.5)
                {
                    resolution = "20m";
                    resolution_size = 20;
                }else if(kmeters_size > 4.0 * 1.5)
                {
                    resolution = "10m";
                    resolution_size = 10;
                }else if(kmeters_size > 2.0 * 1.5)
                {
                    resolution = "5m";
                    resolution_size = 5;
                }
            }else if(g_parser.GetValue("autodem",4) == "medium")
            {
                if(kmeters_size > 128.0 * 0.6)
                {
                    resolution = "300m";
                    resolution_size = 300;
                }else if(kmeters_size > 64.0 * 0.6)
                {
                    resolution = "150m";
                    resolution_size = 150;
                }else if(kmeters_size > 32.0 * 0.6)
                {
                    resolution = "80m";
                    resolution_size = 80;
                } else if(kmeters_size > 16.0 * 0.6)
                {
                    resolution = "40m";
                    resolution_size = 40;
                }else if(kmeters_size > 8.0 * 0.6)
                {
                    resolution = "20m";
                    resolution_size = 20;
                }else if(kmeters_size > 4.0 * 0.6)
                {
                    resolution = "10m";
                    resolution_size = 10;
                }else if(kmeters_size > 2.0 * 0.6)
                {
                    resolution = "5m";
                    resolution_size = 5;
                }
            }else if(g_parser.GetValue("autodem",4) == "low")
            {
                if(kmeters_size > 128.0 * 0.3)
                {
                    resolution = "300m";
                    resolution_size = 300;
                }else if(kmeters_size > 64.0 * 0.3)
                {
                    resolution = "150m";
                    resolution_size = 150;
                }else if(kmeters_size > 32.0 * 0.3)
                {
                    resolution = "80m";
                    resolution_size = 80;
                } else if(kmeters_size > 16.0 * 0.3)
                {
                    resolution = "40m";
                    resolution_size = 40;
                }else if(kmeters_size > 8.0 * 0.3)
                {
                    resolution = "20m";
                    resolution_size = 20;
                }else if(kmeters_size > 4.0 * 0.3)
                {
                    resolution = "10m";
                    resolution_size = 10;
                }else if(kmeters_size > 2.0 * 0.3)
                {
                    resolution = "5m";
                    resolution_size = 5;
                }
            }else
            {
                resolution = g_parser.GetValue("autodem",4);
            }

            if(!(resolution == "20m" || resolution == "40m") && !g_parser.IsArgSet("demsource"))
            {
                dem_source = "cop30";
            }
        }

        if(!g_parser.IsArgSet("dem"))
        {
            g_parser.Parse("-d_dem",{dem_source,resolution,g_parser.GetValue("autodem",0),g_parser.GetValue("autodem",1),g_parser.GetValue("autodem",2),g_parser.GetValue("autodem",3)});
        }
        if(resolution_size < 35.0)
        {
            g_parser.Parse("-d_demfillnational",{});
        }

        g_parser.Parse("-fillgaps",{"10"});

        if(!g_parser.IsArgSet("nohydrocut"))
        {
            g_parser.Parse("-dfhydrocut",{});
        }

    }

    //check if we got correct input
    //is there a DEM? or otherwise a usable runfile?
    if(g_parser.IsArgSet("d_dem"))
    {
        FF::coutI << "Download dem from server "<< std::endl;

        //if succesfull, sets in_maps[0] to the GeoMapf from combined download tiles
        //the numeric input has been checked before while parsing the command line arguments using is_number()
        std::shared_ptr<GeoMapf> demh = DownloadAndParseDEM(g_parser.GetValue("d_dem",0),g_parser.GetValue("d_dem",1),
                            std::stod(g_parser.GetValue("d_dem",2)),
                            std::stod(g_parser.GetValue("d_dem",3)),
                            std::stod(g_parser.GetValue("d_dem",4)),
                            std::stod(g_parser.GetValue("d_dem",5)),ff_input_token, customurl);

        if(demh == nullptr)
        {
            return -1;
        }else
        {
            if(g_parser.GetValue("d_dem",0)== "ensdem")
            {
                for(int r = 0; r< demh->nrRows(); r++)
                {
                    for(int c = 0; c< demh->nrCols(); c++)
                    {
                        demh->data[r][c] = demh->data[r][c] * 0.1;
                    }
                }
            }
            DEM = demh;
        }
    }


    if(g_parser.IsArgSet("d_demfillnational"))
    {
        //(model/inputprepare/elevationbuild.h, shared with the flood model and the interface)
        FFElevationBlendNational(DEM,ff_input_token,customurl);
    }


    //elevation model filters to potentially apply
    if(g_parser.IsArgSet("dfdtm"))
    {
        double sens = g_parser.GetValueD("dfdtm",0);
        double iters = g_parser.GetValueD("dfdtm",1);
        if(!FFElevationDTMFilter(DEM,sens,(int)(iters),ff_input_token,customurl))
        {
            FF::coutE << "Error during land use download, no bands found " << std::endl;
            return {};
        }
    }

    if(g_parser.IsArgSet("dfriver"))
    {
        if(!FFElevationEnforceRivers(DEM,3,ff_input_token))
        {
            FF::coutE << "Could not download the river network, no river enforcement" << std::endl;
        }
    }

#if FF_HAS_OPENCV
    if(g_parser.IsArgSet("dfnoise"))
    {
        //TODO: BILATERAL NOISE FILTER

        int size = g_parser.GetValueI("dfnoise",0);
        double space_range = g_parser.GetValueD("dfnoise",1);
        double val_range = g_parser.GetValueD("dfnoise",2);

        GeoMapf * demf =  BilateralFilter(DEM.get(),size,space_range,val_range);

        if(demf == nullptr)
        {
            FF::coutE << "Could not apply bilateral filter, fatal crash " << std::endl;
            return -1;
        }
        DEM = std::shared_ptr<GeoMapf>(demf);
    }
#endif

    if(g_parser.IsArgSet("dfhydrocut"))
    {
        GeoMapf * res = DEMFilterHydroCut(DEM.get());

        //g_input.DEM = std::shared_ptr<GeoMapf>(res);

        DEM = std::shared_ptr<GeoMapf>(res);
    }
    if(g_parser.IsArgSet("fillgaps"))
    {
        MapDataFill(DEM.get(), g_parser.GetValueI("fillgaps",0),10,true);
    }
    //river bathymetry estimate (model/inputprepare/bathymetry.h), on by default
    if(DEM && !g_parser.IsArgSet("nobathest"))
    {
        FFBathyOptions bo;
        bo.token = ff_input_token;
        if(g_parser.IsArgSet("mult_bath"))
        {
            bo.mult = std::max(0.0,g_parser.GetValueD("mult_bath",0));
        }
        if(bo.mult > 0.0 && DEM->CellSizeXApproximateMeters() <= 250.0)
        {
            try
            {
                GeoMapf * depth = FFEstimateBathymetry(DEM.get(),bo);
                if(depth != nullptr)
                {
                    if(g_parser.IsArgSet("bathout"))
                    {
                        writeRaster(*depth,g_parser.GetValue("bathout",0));
                    }
                    delete depth;
                }
            }catch(...)
            {
                FF::coutE << "The river bathymetry estimate failed, elevation unchanged" << std::endl;
            }
        }
    }

    if(g_parser.IsArgSet("dfhydro"))
    {
        DEM = std::shared_ptr<GeoMapf>(SpreadMonotonicReconstruct(DEM.get(),0.0f,0));
    }



    if(g_parser.IsArgSet("bn"))
    {
        BlockNorth(DEM,1e4);
    }
    if(g_parser.IsArgSet("be"))
    {
        BlockEast(DEM,1e4);
    }
    if(g_parser.IsArgSet("bw"))
    {
        BlockWest(DEM,1e4);
    }
    if(g_parser.IsArgSet("bs"))
    {
        BlockSouth(DEM,1e4);
    }

    if(g_parser.IsArgSet("dout") && DEM)
    {
        writeRaster(*DEM, g_parser.GetValue("dout",0));
        FF::coutI << "Written " << g_parser.GetValue("dout",0) << std::endl;
    }

   {
        auto t2 = std::chrono::high_resolution_clock::now();

        /* Getting number of milliseconds as a double. */
        std::chrono::duration<double, std::milli> ms_double = t2 - t1;
        std::cout << "duration: " <<  ms_double.count()/ 1000.0<< " s\n";
    }
    return 0;
}
