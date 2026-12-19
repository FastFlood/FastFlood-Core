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


#include "climodelinputs.h"
#include "ffoptions.h"
#include "../io/iorunfile.h"

#include "../math/spline.h"

#if FF_HAS_AUTH
#include "../util/auth.h"
#else
#include "../util/auth.h"
#endif

#include "ffinputprepare.h"
#include "clicallmodel.h"
#include "ffoutput.h"
#include <string>
#include "filesystem"
#include "proj.h"

#include "mainclifunc.h"

#if FF_CLI_GPU && defined(_WIN32)
//ask the drivers of laptops with two GPUs for the high performance GPU (for the GPU solver of the dynamic model)
extern "C"
{
    __declspec(dllexport) unsigned long NvOptimusEnablement = 1;
    __declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}
#endif

#include "../models/hazardmodelentries.h"

// the model as a function: run by the program fastflood (app/models/modelmain.cpp), by the models module of the
// browser and the Android app (wasm/fhmodels.cpp) and by FastHazard itself (app/models/hazardmodelentries.h)
int FastFloodMain(int argc, const char ** argv)
{
    return MainCLIFunc(argc, argv);
}
