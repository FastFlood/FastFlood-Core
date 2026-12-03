#ifndef SCRIPT_SCHEDULER_H
#define SCRIPT_SCHEDULER_H
#pragma  once
/**********************************************************************
*   Tiny threading & scheduling helper for AngelScript                *
*   Author:  <your‑name>                                              *
*   Date  :  2025‑04‑19                                               *
**********************************************************************/
#include <atomic>
#include <cassert>
#include <chrono>
#include <cctype>
#include <condition_variable>
#include <ctime>
#include <functional>
#include <memory>
#include <mutex>
#include <ratio>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

/* ------------------------------------------------------------------ */
/*  Free helpers (also available to scripts)                          */
/* ------------------------------------------------------------------ */

/// Yield execution to another thread
//inline void Yield() noexcept { std::this_thread::yield(); }

/// Number of concurrent threads the host can run (aka CPU cores)
inline int  HWThreads() noexcept { return static_cast<int>(std::thread::hardware_concurrency()); }

/// Epoch‑time helper (seconds since 1970‑01‑01 00:00:00 UTC)
inline double NowEpoch()
{
    using clock = std::chrono::system_clock;
    using secs  = std::chrono::duration<double>;
    return secs(clock::now().time_since_epoch()).count();
}

/* ------------------------------------------------------------------ */
/*  Internal utilities                                                */
/* ------------------------------------------------------------------ */

namespace detail
{
    //  Convert "HH[:MM[:SS]]" → seconds‑of‑day ; throws on bad input
    inline int parse_time_string(const std::string &s)
    {
        if(s.empty()) throw std::invalid_argument("empty time string");

        int h{0}, m{0}, sec{0};
        char colon1{0}, colon2{0};
        std::istringstream iss(s);
        iss >> h;
        if(iss.good()) { colon1 = static_cast<char>(iss.peek()); }
        if(colon1==':') { iss.get(); iss>>m; }
        if(iss.good()) { colon2 = static_cast<char>(iss.peek()); }
        if(colon2==':') { iss.get(); iss>>sec; }

        if(h<0||h>23||m<0||m>59||sec<0||sec>59)
            throw std::invalid_argument("invalid time‑of‑day: "+s);

        return h*3600 + m*60 + sec;
    }

    //  Weekday helpers (0=Sunday to 6=Saturday – AngelScript side uses same)
    inline int today_wd()
    {
        std::time_t t = std::time(nullptr);
        std::tm      tm{};
#if defined(_WIN32)
        localtime_s(&tm,&t);
#else
        localtime_r(&t,&tm);
#endif
        return tm.tm_wday;
    }

    //  Seconds between *now* and next occurrence of clock‑time *tod* on one
    //  of the requested weekdays.  If weekdays empty => every day.
    inline double secs_to_next_run(int tod, const std::vector<int> &weekdays)
    {
        using clock   = std::chrono::system_clock;
        using seconds = std::chrono::duration<double>;
        auto now      = clock::now();
        std::time_t tt = clock::to_time_t(now);
        std::tm tm{};
#if defined(_WIN32)
        localtime_s(&tm,&tt);
#else
        localtime_r(&tt,&tm);
#endif
        int today   = tm.tm_wday;
        int sec_now = tm.tm_hour*3600 + tm.tm_min*60 + tm.tm_sec;

        auto is_allowed = [&](int wd)->bool
        {
            return weekdays.empty() ||
                   std::find(weekdays.begin(),weekdays.end(),wd)!=weekdays.end();
        };

        //  7‑day scan – pick first eligible day
        for(int offset=0; offset<7; ++offset)
        {
            int wd = (today+offset)%7;
            if(!is_allowed(wd)) continue;

            int secs_until =
                ((offset==0 && tod<=sec_now) ? 24*3600 : 0)  // today passed? next week
              + (offset * 24*3600)
              + (tod - sec_now);

            if(secs_until<0) secs_until += 24*3600;
            if(secs_until>0) return static_cast<double>(secs_until);
        }
        return 24*3600;   // fallback – should never hit
    }
} // namespace detail

/* ------------------------------------------------------------------ */
/*  Scheduler class                                                   */
/* ------------------------------------------------------------------ */

class Scheduler
{
public:
    /// enumeration of schedule kinds
    enum class Type { kInterval, kTimeOfDay };

    struct Entry
    {
        Type                          kind;
        std::chrono::duration<double> interval;      // for kInterval
        int                           tod_seconds;   // for kTimeOfDay
        std::vector<int>              weekdays;      // optional
        std::chrono::time_point<std::chrono::system_clock> next_run;

        //  Recompute *next_run* based on *now*
        void plan_next()
        {
            using clock = std::chrono::system_clock;
            if(kind==Type::kInterval)
            {
                next_run = clock::now() +std::chrono::duration_cast<clock::duration>( interval);
            }
            else // time‑of‑day
            {
                double wait = detail::secs_to_next_run(tod_seconds,weekdays);
                next_run    = clock::now() + std::chrono::duration_cast<clock::duration>(std::chrono::duration<double>(wait));
            }
        }
    };

    /* ---------------------- ctors / dtor -------------------------- */
    Scheduler()                               = default;
    explicit Scheduler(std::function<void(void)> cb)
        : m_cb(std::move(cb))
    {}

    /* -------------------- scripting helpers ----------------------- */

    /// AngelScript will supply a delegate; store as IScriptFunction
    void SetCallback(asIScriptFunction *func)
    {
        m_scriptFunc = func;
        if(m_scriptFunc) m_scriptFunc->AddRef();
    }

    /// Add an "every *seconds*" interval
    void AddInterval(double seconds)
    {
        assert(seconds>0);
        Entry e;
        e.kind     = Type::kInterval;
        e.interval = std::chrono::duration<double>(seconds);
        e.plan_next();
        m_entries.emplace_back(std::move(e));
    }

    /// Add "HH[:MM[:SS]]" daily trigger for every day
    void AddDaily(const std::string &timeOfDay)
    {
        AddDailyWD(timeOfDay, std::vector<int>{});
    }

    /// Add "HH[:MM[:SS]]" but only on *weekdays* (0‑Sunday … 6‑Saturday)
    void AddDailyWD(const std::string &timeOfDay,
                    const std::vector<int> &weekdays)
    {
        Entry e;
        e.kind        = Type::kTimeOfDay;
        e.tod_seconds = detail::parse_time_string(timeOfDay);
        e.weekdays    = weekdays;
        e.plan_next();
        m_entries.emplace_back(std::move(e));
    }

    /// Remove all jobs
    void Clear()            { m_entries.clear(); }

    /// User‑driven polling (call in a loop from script)
    void Check()
    {
        using clock = std::chrono::system_clock;
        auto now    = clock::now();

        for(auto &e : m_entries)
        {
            if(now >= e.next_run)
            {
                invoke_callback();
                e.plan_next();      // schedule next
            }
        }
    }

    /* ------------------- AngelScript plumbing -------------------- */
    void AddRef()           { ++m_ref; }
    void Release()
    {
        if(--m_ref==0)
        {
            if(m_scriptFunc) m_scriptFunc->Release();
            delete this;
        }
    }

private:
    void invoke_callback()
    {
        if(m_cb) { m_cb(); return; }

        //  Otherwise call AngelScript delegate (no args / no ret)
        if(m_scriptFunc && m_scriptFunc->GetEngine())
        {
            asIScriptContext *ctx =
                m_scriptFunc->GetEngine()->CreateContext();
            ctx->Prepare(m_scriptFunc);
            ctx->Execute();           // ignore return value
            ctx->Release();
        }
    }

    std::vector<Entry>                    m_entries;
    std::function<void(void)>             m_cb;          // C++ lambda path
    asIScriptFunction                    *m_scriptFunc{};// AngelScript path
    std::atomic<int>                      m_ref{1};
};

/* ------------------------------------------------------------------ */
/*  AngelScript registration                                          */
/* ------------------------------------------------------------------ */
inline void RegisterThreadScheduling(asIScriptEngine *engine)
{
    int r{0};

    /*–‑‑‑ global helpers –‑‑*/
        r = engine->RegisterGlobalFunction("int  HWThreads()",
                                       asFUNCTION(HWThreads),asCALL_CDECL);assert(r>=0);
    r = engine->RegisterGlobalFunction("double EpochNow()",
                                       asFUNCTION(NowEpoch), asCALL_CDECL);assert(r>=0);

    /*–‑‑‑ Scheduler object –‑‑*/
    r = engine->RegisterObjectType("Scheduler", 0, asOBJ_REF);          assert(r>=0);

    /* constructors (factory) */
    auto factory = +[]()->Scheduler*{ return new Scheduler(); };
    r = engine->RegisterObjectBehaviour("Scheduler", asBEHAVE_FACTORY,
                                        "Scheduler@+ F()", asFUNCTION(factory),
                                        asCALL_CDECL);                    assert(r>=0);

    /* ref‑counting */
    r = engine->RegisterObjectBehaviour("Scheduler", asBEHAVE_ADDREF,
                                        "void f()", asMETHOD(Scheduler,AddRef),
                                        asCALL_THISCALL);                 assert(r>=0);
    r = engine->RegisterObjectBehaviour("Scheduler", asBEHAVE_RELEASE,
                                        "void f()", asMETHOD(Scheduler,Release),
                                        asCALL_THISCALL);                 assert(r>=0);

    /* methods */
    r = engine->RegisterObjectMethod("Scheduler",
        "void SetCallback(const ?&in cb)",
        asMETHOD(Scheduler,SetCallback), asCALL_THISCALL);                assert(r>=0);

    r = engine->RegisterObjectMethod("Scheduler",
        "void AddInterval(double seconds)",
        asMETHOD(Scheduler,AddInterval), asCALL_THISCALL);                assert(r>=0);

    r = engine->RegisterObjectMethod("Scheduler",
        "void AddDaily(const string &in time)",
        asMETHOD(Scheduler,AddDaily),   asCALL_THISCALL);                 assert(r>=0);

    r = engine->RegisterObjectMethod("Scheduler",
        "void AddDailyWD(const string &in time, const array<int>@ weekdays)",
        asMETHOD(Scheduler,AddDailyWD), asCALL_THISCALL);                 assert(r>=0);

    r = engine->RegisterObjectMethod("Scheduler",
        "void Clear()",  asMETHOD(Scheduler,Clear),  asCALL_THISCALL);    assert(r>=0);

    r = engine->RegisterObjectMethod("Scheduler",
        "void Check()",  asMETHOD(Scheduler,Check),  asCALL_THISCALL);    assert(r>=0);
}

#endif /* SCRIPT_SCHEDULER_H */
