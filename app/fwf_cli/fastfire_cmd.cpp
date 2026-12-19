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

// Include all definitions that impact all header files
#undef FF_HAS_AUTH
#define FF_HAS_AUTH 1

#include "../common/defines.h"
#include "../common/fferror.h"

#include <Eigen/Core>
#include "../io/csv.h"
#include "../io/ffio.h"

#if FF_HAS_OMP
#include "omp.h"
#endif

#include "../climodelinputs.h"
#include "json/json.hpp"
#include "map/map.h"
#include "../geospatial/map/algorithms.h"

#include "../util/cl/clargparser.h"

#include "../ffinputprepare.h"
#include "fwf_mainclifunc.h"

#include "../models/hazardmodelentries.h"

// the model as a function: run by the program fastwildfire (app/models/modelmain.cpp), by the models module of the
// browser and the Android app (wasm/fhmodels.cpp) and by FastHazard itself (app/models/hazardmodelentries.h)
int FastWildfireMain(int argc, const char ** argv)
{
    return fwfmainclifunc(argc, argv);
}
