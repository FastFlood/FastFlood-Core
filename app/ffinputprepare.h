#ifndef FFINPUTPREPARE_H
#define FFINPUTPREPARE_H

#include "inputprepare/autorefine.h"
#include "inputprepare/rainfallprocess.h"
#include "inputprepare/forecastprocess.h"
#include "inputprepare/autoboundarycondition.h"
#include "../geospatial/map/algorithms.h"
#include "../web/cogtif/cogtif.h"
#include "fferror.h"
#include "map/map.h"
#include "cl/clargparser.h"
#include "../algorithms/rasteralgorithms/distancefield.h"
#include "../algorithms/rasteralgorithms/gridboundary.h"
#include "../geospatial/shape/shapefile.h"
#include "../util/datetime.h"
#include "projtools.h"
#include "../math/quantile.h"
#include "../math/spline.h"
#include "rasteralgorithms/datafill.h"
#include "rasteralgorithms/rasterblend.h"
#include "rasteralgorithms/mapdistance.h"
#include "ffoutput.h"
#include "rasteralgorithms/catchments.h"
#include "rasteralgorithms/vectorize.h"
#include <mutex>
#include "../model/fastmodeldata/modeldatafetcher.h"
#include "../model/fastmodeldata/fastmodeldata.h"
#include "demdownload.h"
#include "../algorithms/filter/dtmfilter.h"
#include "../algorithms/rasteralgorithms/rasterreduce.h"
#include "../algorithms/rasteralgorithms/precipitationalg.h"
#include "../algorithms/filter/filter.h"
#include "../algorithms/rasteralgorithms/demproc.h"
#include "../util/auth.h"

inline void CLIHelpPrinting(ArgParser &parser)
{

    if(parser.IsArgSet("help"))
    {
        parser.PrintOptions();
        return;
    }
    if(parser.IsArgSet("helpfull"))
    {
        parser.PrintOptionsAll();
        return;
    }
    if(parser.IsArgSet("version"))
    {
        FF::cout << "FastFlood command line tool, version 0.3.5, " << __DATE__ << std::endl;
#if FF_HAS_OMP
        FF::cout << "Number of threads: " << omp_get_num_threads() << std::endl;
#endif
        return;
    }

}
inline void CLIInitGDAL()
{

#if FF_HAS_GDAL
    FF::cout <<"Initializing GDAL" <<std::endl;

#if defined(_WIN32) || defined(WIN32)
    PreInitializeGDAL(std::filesystem::current_path().generic_string());
#else
    PreInitializeGDAL(std::filesystem::current_path());
#endif
    InitializeGDAL();

    FF::cout << "Done initializing gdal" << std::endl;
#endif
}

#ifdef FH_TEST_BUILD
// the test suite runs the models offline on synthetic data, without data downloads (FHTestOffline() = true). The
// programs are not built with FH_TEST_BUILD, so this does not exist in them.
inline bool & FHTestOffline()
{
    static bool offline = false;
    return offline;
}
#endif

// the data token of a run: from -token, or from the key (-key); without either the program runs as well, with local
// data only (the data services of FastHazard need a token). There is no licence check: the programs need no key, the
// servers check every request for data themselves.
inline std::string CLICheckAuth(ArgParser &g_parser,std::string ff_input_token)
{
#ifdef FH_TEST_BUILD
    if(FHTestOffline())
    {
        return ff_input_token.empty()? std::string("offline") : ff_input_token;
    }
#endif
    if(g_parser.IsArgSet("token"))
    {
        ff_input_token = g_parser.GetValue("token",0);
    }else if(g_parser.IsArgSet("key"))
    {
        ff_input_token = FHDataToken(g_parser.GetValue("key",0));
    }
    if(ff_input_token.empty())
    {
        FF::coutI << "No key (-key) or token (-token): local data only, the downloads of FastHazard need one" << std::endl;
    }
    return ff_input_token;
}
//generic input preparation (model/inputprepare): national elevation models and sea level rise
#include "inputprepare/nationaldem.h"
#include "inputprepare/sealevel.h"

//flood model input preparation (app/ff_cli/inputprepare), the steps and their order are in ffpreppipeline.h
#include "ff_cli/inputprepare/ffpreppipeline.h"
#include "ff_cli/inputprepare/ffprepoutput.h"

#endif // FFINPUTPREPARE_H
