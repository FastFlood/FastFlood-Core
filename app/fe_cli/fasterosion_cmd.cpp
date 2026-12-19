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
#include "fe_mainclifunc.h"

#include "../models/hazardmodelentries.h"

// the model as a function: run by the program fasterosion (app/models/modelmain.cpp), by the models module of the
// browser and the Android app (wasm/fhmodels.cpp) and by FastHazard itself (app/models/hazardmodelentries.h)
int FastErosionMain(int argc, const char ** argv)
{
    return femainclifunc(argc, argv);
}
