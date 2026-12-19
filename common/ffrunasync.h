#ifndef FFRUNASYNC_H
#define FFRUNASYNC_H

#include "ffrun.h"

#include <future>
#include <utility>

// work for the run of this thread on a thread of its own (its output goes to the log of the run, it sees whether the
// run is stopped): as std::async(std::launch::async,f,args...)
template<class F, class... A>
inline auto FFRunAsync(F && f, A &&... a)
{
    void * run = quickpool::task_context();
    return std::async(std::launch::async,[run,f = std::forward<F>(f),... a = std::forward<A>(a)]() mutable
    {
        quickpool::task_context() = run;
        return f(a...);
    });
}

#endif // FFRUNASYNC_H
