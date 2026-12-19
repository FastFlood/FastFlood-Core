#ifndef PROCESSRUNWEB_H
#define PROCESSRUNWEB_H

// The programs of the browser and the Android app (processrun.h): a hazard model run by the models module
// (fasthazard_models, wasm/fhmodels.cpp) in a worker of its own, as a program runs in a process of its own on a computer.
// The page does the work (wasm/app/models.js): it copies the run folder and the files named in the arguments into the
// worker, starts the model, passes its output on line by line, and copies the files it wrote back when it ends. A run
// is stopped by ending its worker.
//
// Whether the models module is there: fhplatform::Caps().run_models (the page says so, FH_MODELS).
//
// Called from a thread of the program (the tools run on their own), never from the thread of the page, which has to
// stay free for the worker to start.

#include <string>
#include <vector>

// starts a model: the name of its program (fastflood, also as a path), its arguments, the folder it runs in; the id of
// the run, or -1 with the reason in error
int FHWebProcessStart(const std::string & program, const std::vector<std::string> & args, const std::string & dir,
                      std::string & error);

// waits at most timeout_ms for output: the lines that came are appended to lines; true when the run has ended, with its
// exit code (and the reason in error when it could not run)
bool FHWebProcessWait(int id, int timeout_ms, std::vector<std::string> & lines, int & exit_code, std::string & error);

// stops a run (its worker is ended); FHWebProcessWait then reports it as ended
void FHWebProcessKill(int id);

// forgets a run that has ended
void FHWebProcessRelease(int id);

#endif // PROCESSRUNWEB_H
