// The models module (fasthazard_models): the programs of the hazard models in one module of WebAssembly, for the
// browser and the Android app, where no program can be started. The page runs every model in a worker of its own with
// this module (wasm/app/models.js), as a computer runs a program in a process of its own: its own memory and threads,
// its own folders, and a run is stopped by ending its worker.
//
// The first argument names the model, as the name of the program does on a computer: fastflood -dem dem.tif ...
// (app/models/hazardmodelentries.h has the models and their functions, the same as the programs call)

#include "models/hazardmodelentries.h"

#include <clocale>
#include <cstdio>

int main(int argc, const char ** argv)
{
    std::setlocale(LC_NUMERIC,"C");
    HazardModelFunction model = argc >= 2? FindHazardModel(argv[1]) : nullptr;
    if(model == nullptr)
    {
        std::fprintf(stderr,"fasthazard_models: the first argument names the model, one of:");
        for(const HazardModelEntry & e : HazardModelEntries())
        {
            std::fprintf(stderr," %s",e.program.c_str());
        }
        std::fprintf(stderr,"\n");
        return 2;
    }
    // (the model sees its own name as the program, and its arguments after it)
    return model(argc - 1,argv + 1);
}
