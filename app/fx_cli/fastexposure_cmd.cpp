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
#include "fastrisk/fastrisk.h"
#include <string>
#include "filesystem"
#include "proj.h"


#include "mainclifunc.h"

inline void AddCLExposureOptions(ArgParser &g_parser)
{
    g_parser.AddOption("version","Prints the version and compilation date",0,{},{},false);
    g_parser.AddOption("verbose","Output extra debug info",0,{},{},false);
    g_parser.AddOption("help","Prints the command line options",0,{},{},false);
    g_parser.AddOption("helpfull","Prints the command line options, and descriptions of all other parameters",0,{},{},false);
    g_parser.AddOption("i1","First intensity input",1,{"STRING"},{"The location of the geotiff file to load for the intensity data"},false);
    g_parser.AddOption("i2","Second intensity input",1,{"STRING"},{"The location of the geotiff file to load for the intensity data"},false);
    g_parser.AddOption("i3","Third intensity input",1,{"STRING"},{"The location of the geotiff file to load for the intensity data"},false);
    g_parser.AddOption("key","API access token",1,{"STRING"},{"The API Access token to be used in verification of data access or local simulation"},false);
    g_parser.AddOption("use_key_cache","Use cached API access token",0,{},{"The API Access token to be used in verification of data access or local simulation is taken from local cache"},false);
    g_parser.AddOption("token","API data access token, usually automatically the same as the key",1,{"STRING"},{"The API Access token to be used in data access, usually not required as it can be the same as your key"},false);
    g_parser.AddOption("pmtile","Whether to provide the output also as .pmtiles files",0,{},{},false);
    g_parser.AddOption("cores","The number of CPU cores to use when running the model, note that the fastflood method scales well up to 4 cores",1,{"INT"},{"Core count"},false);

    g_parser.AddOption("i1_impactthreshold","Minimum value of i1 for an element to be considered impacted",1,{"DOUBLE"},{"threshold value"},false);

    g_parser.AddOption("bout","Building output filename (without extension, will be gpkg and pmtiles)",1,{"String"},{"Filename"},false);
    g_parser.AddOption("rout","Roads output filename (without extension, will be gpkg and pmtiles)",1,{"String"},{"Filename"},false);
    g_parser.AddOption("pout","Population output filename (without extension, will be gpkg and pmtiles)",1,{"String"},{"Filename"},false);
    g_parser.AddOption("dout","District output filename (without extension, will be gpkg and pmtiles)",1,{"String"},{"Filename"},false);
    g_parser.AddOption("popdataout","population data output as a goetiff",1,{"String"},{"Filename"},false);

}

//fastflood.exe -key <your-api-key> -i1 whout.tif -bout buildings -rout roads -pout population -pmtile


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


    //load primary hazard intensity, optionally secundary and tertiary intensities to check

    std::shared_ptr<GeoMapf> I1;
    std::shared_ptr<GeoMapf> I2;
    std::shared_ptr<GeoMapf> I3;

    if(g_parser.IsArgSet("i1"))
    {
        I1 = LoadFFInputMap(g_parser.GetValue("i1",0));
        if(!I1)
        {
            ff_error = "Error while reading i1 raster: " + g_parser.GetValue("i1",0);

            FF::coutI << "Error while reading i1 raster: " + g_parser.GetValue("i1",0) << std::endl;
            return 1;
        }
    }
    if(g_parser.IsArgSet("i2"))
    {
        I2 = LoadFFInputMap(g_parser.GetValue("i2",0));
        if(!I2)
        {
            ff_error = "Error while reading i2 raster: " + g_parser.GetValue("i2",0);
            FF::coutI << "Error while reading i2 raster: " + g_parser.GetValue("i2",0) << std::endl;
            return 1;
        }
    }
    if(g_parser.IsArgSet("i3"))
    {
        I3 = LoadFFInputMap(g_parser.GetValue("i3",0));
        if(!I3)
        {
            ff_error = "Error while reading i3 raster: " + g_parser.GetValue("i3",0);
            FF::coutI << "Error while reading i3 raster: " + g_parser.GetValue("i3",0) << std::endl;
            return 1;
        }
    }

    //user specific settings for ranges of intensity variables

    double impact_threshold = 0.1;
    if(g_parser.IsArgSet("i1_impactthreshold"))
    {
        impact_threshold = g_parser.GetValueD("i1_impactthreshold",0);
    }

    if (!I1 && !I2 && !I3) {
        ff_error = "Error while reading i rasters, non provided " ;
        FF::coutI << "Error while reading i rasters, non provided " << std::endl;
        return 1;
    }



    //fetch all roads
    //fetch all buildings
    ShapeFile* data_globalosm = FastRisk::DownloadGlobalOSM(I1.get(), ff_input_token);
    ShapeFile* data_build = FastRisk::DownloadGlobalBuildings(I1.get(), ff_input_token);

    if (data_globalosm) {
        FF::coutI << "osm shapecount in region: " <<  data_globalosm->GetShapeCount() << std::endl;
    }

    ShapeFile* data_globaladm = FastRisk::DownloadGlobalAdmin(I1.get(), ff_input_token);

    ShapeFile * build =  data_build;//GetVectorLayerByName(data_globalosm,"buildings");
    ShapeFile * roads = data_globalosm ? GetVectorLayerByName(data_globalosm,"roads") : nullptr;

    if (g_parser.IsArgSet("pout") && I1) {
        std::string popdataout_file = g_parser.IsArgSet("popdataout") ? g_parser.GetValue("popdataout", 0) : "";
        FastRisk::PopulationExposureResult pop_res = FastRisk::ComputePopulationExposure(I1.get(), data_globaladm, impact_threshold, ff_input_token, popdataout_file);

        if(data_globaladm)
        {
            SaveVector(data_globaladm,g_parser.GetValue("pout",0)+ ".gpkg","GPKG",true);

            if(g_parser.IsArgSet("pmtile"))
            {
                SaveVectorPMTiles(data_globaladm,g_parser.GetValue("pout",0)+ ".pmtiles","administrative bounds",10,16,50000);
            }
        }

        if(pop_res.grid_shape)
        {
            SaveVector(pop_res.grid_shape,g_parser.GetValue("pout",0)+ "_grid.gpkg","GPKG",true);

            if(g_parser.IsArgSet("pmtile"))
            {
                SaveVectorPMTiles(pop_res.grid_shape,g_parser.GetValue("pout",0)+ "_grid.pmtiles","administrative bounds",10,16,50000);
            }

            pop_res.grid_shape->Destroy();
            delete pop_res.grid_shape;
        }
    }


    {
         auto t2 = std::chrono::high_resolution_clock::now();

         /* Getting number of milliseconds as a double. */
         std::chrono::duration<double, std::milli> ms_double = t2 - t1;
         std::cout << "duration to downloads done: " <<  ms_double.count()/ 1000.0<< " s\n";
     }


    //apply inverse rasterization (propert assignment to vectors based on rasters)


    if(roads)
    {
        if(I1){
            FastRisk::SampleIntensityOnVectors(roads,"i1",I1.get());
        }
        if(I2){
            FastRisk::SampleIntensityOnVectors(roads,"i2",I2.get());
        }
        if(I3){
            FastRisk::SampleIntensityOnVectors(roads,"i3",I3.get());
        }
    }

    if(build)
    {
        if(I1){
            FastRisk::SampleIntensityOnVectors(build,"i1",I1.get());
        }
        if(I2){
            FastRisk::SampleIntensityOnVectors(build,"i2",I2.get());
        }
        if(I3)
        {
            FastRisk::SampleIntensityOnVectors(build,"i3",I3.get());
        }
    }


    {
         auto t2 = std::chrono::high_resolution_clock::now();

         /* Getting number of milliseconds as a double. */
         std::chrono::duration<double, std::milli> ms_double = t2 - t1;
         std::cout << "duration to rasterization done: " <<  ms_double.count()/ 1000.0<< " s\n";
     }

    std::vector<float> threshold = {1.0f * (float)impact_threshold, 2.0f * (float)impact_threshold, 5.0f * (float)impact_threshold, 10.0f * (float)impact_threshold, 20.0f * (float)impact_threshold, 50.0f * (float)impact_threshold};
    std::vector<int> count = FastRisk::ComputeThresholdCounts(build, "i1", threshold);
    std::vector<int> count_r = FastRisk::ComputeThresholdCounts(roads, "i1", threshold);

    std::cout << "Thresholded impact numbers buildings: " << std::endl;
    for(size_t i = 0; i < threshold.size(); i++)
    {
        std::cout << "Threshold " << threshold[i] << " count " << count[i] << std::endl;
    }
    std::cout << "Thresholded impact numbers roads: " << std::endl;
    for(size_t i = 0; i < threshold.size(); i++)
    {
        std::cout << "Threshold " << threshold[i] << " count " << count_r[i] << std::endl;
    }


    {
         auto t2 = std::chrono::high_resolution_clock::now();

         /* Getting number of milliseconds as a double. */
         std::chrono::duration<double, std::milli> ms_double = t2 - t1;
         std::cout << "duration to stats done: " <<  ms_double.count()/ 1000.0<< " s\n";
     }

    //export as gpkg
    if(g_parser.IsArgSet("pmtile"))
    {
        if(build){

            SaveVector(build,g_parser.GetValue("bout",0)+ ".gpkg","GPKG",true);
        }
        if(roads)
        {
            SaveVector(roads,g_parser.GetValue("rout",0)+ ".gpkg","GPKG",true);
        }

    }

    //export as pmtiles
    if(g_parser.IsArgSet("pmtile"))
    {
        if(build){
            SaveVectorPMTiles(build,g_parser.GetValue("bout",0)+ ".pmtiles","buildings",10,16,50000);
        }
        if(roads)
        {
            SaveVectorPMTiles(roads,g_parser.GetValue("rout",0)+ ".pmtiles","roads",10,16,50000);
        }
    }


    {
         auto t2 = std::chrono::high_resolution_clock::now();

         /* Getting number of milliseconds as a double. */
         std::chrono::duration<double, std::milli> ms_double = t2 - t1;
         std::cout << "duration to file output done: " <<  ms_double.count()/ 1000.0<< " s\n";
     }



    //finally create table with stats

    if(roads)
    {
        delete roads; roads = 0;
    }
    if(build)
    {
        delete build; build = 0;
    }
    if(data_globalosm)
    {
        delete data_globalosm; data_globalosm = 0;
    }
    if(data_globaladm)
    {
        delete data_globaladm; data_globaladm = 0;
    }


   {
        auto t2 = std::chrono::high_resolution_clock::now();

        /* Getting number of milliseconds as a double. */
        std::chrono::duration<double, std::milli> ms_double = t2 - t1;
        std::cout << "duration: " <<  ms_double.count()/ 1000.0<< " s\n";
    }


    return 0;
}
