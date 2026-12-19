// The program of one hazard model (fastflood, fastslide, ...): its function (FH_MODEL_MAIN, set by app/CMakeLists.txt)
// with the arguments of the command line. The models themselves are in the library FH_models
// (app/models/hazardmodelentries.h).

#include <clocale>
#include "hazardmodelentries.h"

#ifndef FH_MODEL_MAIN
#error "FH_MODEL_MAIN: the function of the model (app/CMakeLists.txt)"
#endif

int main(int argc, const char ** argv)
{
    // (numbers in files and arguments with a point, whatever the language of the system)
    std::setlocale(LC_NUMERIC,"C");
    return FH_MODEL_MAIN(argc,argv);
}
