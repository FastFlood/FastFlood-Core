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

#include "fs_mainclifunc.h"

#include "../models/hazardmodelentries.h"

// the model as a function: run by the program fastslide (app/models/modelmain.cpp), by the models module of the
// browser and the Android app (wasm/fhmodels.cpp) and by FastHazard itself (app/models/hazardmodelentries.h)
int FastSlideMain(int argc, const char ** argv)
{
    return fsmainclifunc(argc, argv);
}
