#ifndef HAZARDMODELENTRIES_H
#define HAZARDMODELENTRIES_H

/*
 * The hazard models as functions
 *
 * Every hazard model is one function that takes the arguments of its command line, exactly as its program gets them
 * (argv[0] is the name of the program), and returns its exit code. The same function is run by:
 *  - the program of the model (fastflood, fastslide, ...: app/models/modelmain.cpp, a main that calls it),
 *  - the models module of the browser and the Android app (wasm/fhmodels.cpp: every run in a worker of its own),
 *  - FastHazard itself, when it runs a model inside its own memory (common/registry/clitools.h).
 * The functions are in the library FH_models (app/CMakeLists.txt); a model is added with its function below and a line
 * in HazardModelEntries (hazardmodelentries.cpp).
 */

#include <string>
#include <vector>

using HazardModelFunction = int (*)(int argc, const char ** argv);

int FastFloodMain(int argc, const char ** argv);
int FastSlideMain(int argc, const char ** argv);
int FastWindMain(int argc, const char ** argv);
int FastHeatMain(int argc, const char ** argv);
int FastHailMain(int argc, const char ** argv);
int FastDroughtMain(int argc, const char ** argv);
int FastCoastMain(int argc, const char ** argv);
int FastTsunamiMain(int argc, const char ** argv);
int FastErosionMain(int argc, const char ** argv);
int FastNoiseMain(int argc, const char ** argv);
int FastRiskMain(int argc, const char ** argv);
int FastWildfireMain(int argc, const char ** argv);

struct HazardModelEntry
{
    std::string program;          // the name of its program (fastflood), as CommandLineProgram::executable
    HazardModelFunction run;
};

// every model, in the order of the programs
const std::vector<HazardModelEntry> & HazardModelEntries();

// the function of a program: by its name, also as a path or with an extension (C:/FastHazard/fastflood.exe);
// nullptr when there is none
HazardModelFunction FindHazardModel(const std::string & program);

// runs a model with the arguments after the name of its program (as they would follow it on a command line); its exit
// code, or -1 when there is no such model
int RunHazardModel(const std::string & program, const std::vector<std::string> & args);

#endif // HAZARDMODELENTRIES_H
