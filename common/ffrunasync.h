#ifndef FFRUNASYNC_H
#define FFRUNASYNC_H

#include "ffrun.h"

#include <future>
#include <utility>
#include <atomic>
#include <algorithm>
#include <cstdlib>
#include <type_traits>

// the most threads FFRunAsync runs at once (FF_ASYNC_MAX_THREADS; 0, unset: no limit). In the browser a model runs in a
// worker that can not make a thread while the model runs (wasm/app/models.js): its threads come from a pool made at the
// start, and a thread beyond it never starts. Beyond the limit the work runs at once on the calling thread.
inline int FFRunAsyncLimit()
{
    static const int limit = []()
    {
        const char * v = std::getenv("FF_ASYNC_MAX_THREADS");
        return v != nullptr? std::max(0,std::atoi(v)) : 0;
    }();
    return limit;
}
inline std::atomic<int> & FFRunAsyncRunning()
{
    static std::atomic<int> n{0};
    return n;
}

// work for the run of this thread on a thread of its own (its output goes to the log of the run, it sees whether the
// run is stopped): as std::async(std::launch::async,f,args...), or done before it returns when FFRunAsyncLimit threads
// run already (the future is then ready, also when no one waits for it)
template<class F, class... A>
inline auto FFRunAsync(F && f, A &&... a) -> std::future<std::invoke_result_t<std::decay_t<F> &,std::decay_t<A> &...>>
{
    using R = std::invoke_result_t<std::decay_t<F> &,std::decay_t<A> &...>;
    const int limit = FFRunAsyncLimit();
    if(limit > 0 && FFRunAsyncRunning().fetch_add(1) >= limit)
    {
        FFRunAsyncRunning().fetch_sub(1);
        std::promise<R> p;
        try
        {
            if constexpr(std::is_void_v<R>) { f(a...); p.set_value(); }
            else p.set_value(f(a...));
        }catch(...)
        {
            p.set_exception(std::current_exception());
        }
        return p.get_future();
    }
    void * run = quickpool::task_context();
    return std::async(std::launch::async,[run,limit,f = std::forward<F>(f),... a = std::forward<A>(a)]() mutable -> R
    {
        quickpool::task_context() = run;
        struct Done { int l; ~Done() { if(l > 0) FFRunAsyncRunning().fetch_sub(1); } } done{limit};
        return f(a...);
    });
}

#endif // FFRUNASYNC_H
