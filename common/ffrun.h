#ifndef FFRUN_H
#define FFRUN_H

/*
 * The run of a model inside a program that does more (FastHazard runs the hazard models in its own memory, several at
 * once): what belongs to the run, and not to the program.
 *
 *  - its output: the lines it prints (FF::cout and the others of fferror.h) go to the log of the run;
 *  - its folder: files it writes under a name without a folder go there (FFRunPath), as the program of the model would
 *    write them into the folder it runs in;
 *  - stopping it: FFRunStopped() is checked between the steps of the models and in the loops of the solvers;
 *  - whether it prints its debug messages (-debug), and the last error it reported.
 *
 * FFRunScope makes a run current on the thread that runs the model; the parallel loops of GetTPool() carry it on to the
 * threads that do their work (quickpool::task_context). Without a current run everything is as in the program of the
 * model: the output goes to the standard output, files to the current folder, and nothing stops it.
 *
 * The settings and the state of a model are not here: they are in the structures of the model itself (FastFloodOptions,
 * FF_FULLFLOODT, ...), made for every run.
 */

#include "threading/quickpool.hpp"

#include <atomic>
#include <cstdio>
#include <utility>
#include <vector>
#include <filesystem>
#include <functional>
#include <string>
#include <thread>

struct FFRunContext
{
    std::function<void(const std::string &)> print;   // a line of output (nothing: the standard output)
    std::string folder;                                // the folder of the run (empty: the current folder)
    std::atomic<bool> stop{false};                     // asked to stop
    std::function<bool()> stop_asked;                  // asked to stop, by whoever started the run
    bool debug = false;                                // print the debug messages (FF::cout)
    std::string error;                                 // the last error it reported
};

// the run of this thread, or nullptr: the program of a model
inline FFRunContext * FFCurrentRun()
{
    return static_cast<FFRunContext *>(quickpool::task_context());
}

// makes a run current on this thread while it exists
class FFRunScope
{
public:
    explicit FFRunScope(FFRunContext & run) : m_Outer(quickpool::task_context())
    {
        quickpool::task_context() = &run;
    }
    ~FFRunScope()
    {
        quickpool::task_context() = m_Outer;
    }
    FFRunScope(const FFRunScope &) = delete;
    FFRunScope & operator=(const FFRunScope &) = delete;
private:
    void * m_Outer;
};

// a thread that works for the run of this thread (its output goes to the log of the run, it sees whether it is stopped):
// as std::thread(f)
template<class F>
inline std::thread FFRunThread(F && f)
{
    void * run = quickpool::task_context();
    return std::thread([run,f = std::forward<F>(f)]() mutable
    {
        quickpool::task_context() = run;
        f();
    });
}

// whether the run of this thread has been asked to stop (never for the program of a model, which is stopped by ending
// its process)
inline bool FFRunStopped()
{
    FFRunContext * r = FFCurrentRun();
    if(r == nullptr)
    {
        return false;
    }
    if(!r->stop.load(std::memory_order_relaxed) && r->stop_asked && r->stop_asked())
    {
        r->stop = true;
    }
    return r->stop.load(std::memory_order_relaxed);
}

// A series of numbers a model reports while it runs (the water balance of every step of a flood simulation, ...): one
// line of its output, "[series] <name> | <column>=<value> | ...", which FastHazard reads into a table it shows while the
// run goes and with its results (ToolContext::Series, common/registry/clitools.h); the first column is the x of a chart.
// The same line for a program of its own and for a run inside FastHazard.
using FFSeriesRow = std::vector<std::pair<std::string,double>>;   // column (with its unit: "Time (h)") and value
inline std::string FFSeriesLine(const std::string & name, const FFSeriesRow & values)
{
    std::string line = "[series] " + name;
    char v[64];
    for(const auto & x : values)
    {
        std::snprintf(v,sizeof(v),"%.9g",x.second);
        line += " | " + x.first + "=" + v;
    }
    return line;
}

// a file a model writes under its name only (sx.tif): in the folder of the run; other paths stay as they are
inline std::string FFRunPath(const std::string & file)
{
    FFRunContext * r = FFCurrentRun();
    if(r == nullptr || r->folder.empty() || file.empty() || std::filesystem::path(file).is_absolute())
    {
        return file;
    }
    return (std::filesystem::path(r->folder) / file).string();
}

#endif // FFRUN_H
