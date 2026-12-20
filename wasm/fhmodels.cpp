// The models module (fasthazard_models): the programs of the hazard models in one module of WebAssembly, for the
// browser and the Android app, where no program can be started. The page runs every model in a worker of its own with
// this module (wasm/app/models.js), as a computer runs a program in a process of its own: its own memory and threads,
// its own folders, and a run is stopped by ending its worker.
//
// The first argument names the model, as the name of the program does on a computer: fastflood -dem dem.tif ...
// (app/models/hazardmodelentries.h has the models and their functions, the same as the programs call)

#include <emscripten/emscripten.h>
#include <exception>
#include <cstdio>
#include "models/hazardmodelentries.h"

#include <clocale>
#include <cstdio>

// The model runs on a thread of its own (-sPROXY_TO_PTHREAD, wasm/CMakeLists.txt), so that the thread of the worker
// stays free: in Emscripten a thread made by another thread is started by that one (the threads of OpenMP in a
// download, of FFRunAsync), and a worker held by the model could start none, the run then waited forever. Its end
// goes to the worker (app/models.js, fhRunDone), which sends the files back: the runtime stays, no exit.
static int FHModelsDone(int code)
{
    std::fflush(stdout);
    std::fflush(stderr);
    MAIN_THREAD_EM_ASM({ if (Module["fhRunDone"]) Module["fhRunDone"]($0); }, code);
    emscripten_exit_with_live_runtime();
    return code;
}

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
        return FHModelsDone(2);
    }
    // (the model sees its own name as the program, and its arguments after it; an exception ends the run with its
    // message, as an uncaught one ends a program on a computer)
    int code = -1;
    try
    {
        code = model(argc - 1,argv + 1);
    }catch(const std::exception & e)
    {
        std::fprintf(stderr,"the model stopped: %s\n",e.what());
    }catch(...)
    {
        std::fprintf(stderr,"the model stopped: an exception\n");
    }
    return FHModelsDone(code);
}
