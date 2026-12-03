#ifndef FHBACKGROUND_H
#define FHBACKGROUND_H

/*
 * Work in the background of the interface (downloads, sign in, lookups, building data) without holding up the
 * window: FHRunInBackground runs a function on a thread of its own, as a detached std::thread did, but
 *  - an exception that leaves the function is caught and reported (one that leaves a thread ends the program),
 *  - the running tasks are counted (FHBackgroundRunning), so the end of the program can wait for them a little, and
 *  - after FHBackgroundStop no new tasks start, and long tasks can ask FHBackgroundStopping to end early.
 * A thread per task, as before (no pool): these tasks mostly wait on the network, and a pool of a few threads would
 * let one slow download hold up the others. Results go back to the window with UIPost (uicommands.h).
 */

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <exception>
#include <functional>
#include <iostream>
#include <mutex>
#include <string>
#include <thread>
#include <map>
#include <vector>
#include <utility>

class FHBackgroundTasks
{
public:
    static FHBackgroundTasks & Get()
    {
        static FHBackgroundTasks b;
        return b;
    }
    std::atomic<int> running{0};
    std::atomic<bool> stopping{false};
    std::mutex mutex;
    std::condition_variable done;
    std::map<unsigned long long,std::pair<std::string,std::chrono::steady_clock::time_point>> tasks;   // the running ones
    unsigned long long next = 0;
};

// runs f on a thread of its own; what: a few words for the report when it fails. False when the program is stopping
// (f is not run) or no thread could be made.
inline bool FHRunInBackground(std::function<void()> f, const char * what = "a task in the background")
{
    FHBackgroundTasks & b = FHBackgroundTasks::Get();
    if(b.stopping) return false;
    unsigned long long id = 0;
    {
        std::lock_guard<std::mutex> lock(b.mutex);
        id = b.next++;
        b.tasks[id] = {what,std::chrono::steady_clock::now()};
        b.running++;
    }
    try
    {
        std::thread([f = std::move(f), what, id]()
        {
            FHBackgroundTasks & bt = FHBackgroundTasks::Get();
            try
            {
                f();
            }catch(const std::exception & e)
            {
                std::cerr << "Failed: " << what << ": " << e.what() << std::endl;
            }catch(...)
            {
                std::cerr << "Failed: " << what << std::endl;
            }
            {
                std::lock_guard<std::mutex> lock(bt.mutex);
                bt.running--;
                bt.tasks.erase(id);
            }
            bt.done.notify_all();
        }).detach();
    }catch(const std::exception & e)
    {
        //(no thread: out of resources)
        {
            std::lock_guard<std::mutex> lock(b.mutex);
            b.running--;
            b.tasks.erase(id);
        }
        std::cerr << "Could not start " << what << ": " << e.what() << std::endl;
        return false;
    }
    return true;
}

// the tasks that run now
inline int FHBackgroundRunning()
{
    return FHBackgroundTasks::Get().running;
}

// what runs in the background now, with the seconds it runs (for the notifications of the interface)
inline std::vector<std::pair<std::string,double>> FHBackgroundTaskList()
{
    FHBackgroundTasks & b = FHBackgroundTasks::Get();
    std::vector<std::pair<std::string,double>> v;
    std::lock_guard<std::mutex> lock(b.mutex);
    auto now = std::chrono::steady_clock::now();
    for(const auto & t : b.tasks) v.push_back({t.second.first,std::chrono::duration<double>(now - t.second.second).count()});
    return v;
}

// true once the program stops: long tasks can end early
inline bool FHBackgroundStopping()
{
    return FHBackgroundTasks::Get().stopping;
}

// no new tasks from now on; waits at most seconds for the running ones; true when none runs any more
inline bool FHBackgroundStop(double seconds)
{
    FHBackgroundTasks & b = FHBackgroundTasks::Get();
    b.stopping = true;
    std::unique_lock<std::mutex> lock(b.mutex);
    return b.done.wait_for(lock,std::chrono::duration<double>(seconds),[&b](){ return b.running.load() == 0; });
}

#endif // FHBACKGROUND_H
