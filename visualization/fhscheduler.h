#ifndef FHSCHEDULER_H
#define FHSCHEDULER_H

/*
 * Schedules in scripts: functions that run at times, while the script waits for them (ScheduleWait), and tasks of the
 * computer (Windows Task Scheduler, cron on Linux and macOS) that run a script with the program when it is closed.
 * When (local time):
 *   every 15 min | every 2 hours | every 30 s | hourly | hourly :15 | daily 06:00 | 06:00 | 06:00,18:00
 *   mon,thu 18:30 | weekdays 07:00 | weekends 09:00 | monthly 1 08:00 | 4x per day (also "4 times a day")
 *   once 2026-12-01 08:00 | cron 0 6 * * 1-5 (minute hour day month weekday; *, lists, ranges, steps)
 * Several can be combined with " and " ("daily 06:00 and daily 18:30").
 */

#include <string>
#include <vector>
#include <map>
#include <set>
#include <mutex>
#include <ctime>
#include <cmath>
#include <chrono>
#include <thread>
#include <sstream>
#include <fstream>
#include <algorithm>
#include <filesystem>
#include "fhunicode.h"
#include "fhparallel.h"
#include "fhgisanalysis.h"
#include "../util/platform/processrun.h"
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#elif defined(__APPLE__)
#include <mach-o/dyld.h>
#include <unistd.h>
#else
#include <unistd.h>
#include "fhscriptcall.h"
#endif

namespace fhsched
{

// --- when ---------------------------------------------------------------------------------------------------------------

// a cron rule: the allowed minutes, hours, days of the month, months and weekdays (0 Sunday)
struct Cron
{
    std::vector<bool> minute = std::vector<bool>(60,false), hour = std::vector<bool>(24,false), mday = std::vector<bool>(32,false),
                      month = std::vector<bool>(13,false), wday = std::vector<bool>(7,false);
    bool any_mday = true, any_wday = true;
    std::string text;
};

// one part of a schedule: a cron rule, an interval (seconds), or a single time
struct Rule
{
    int kind = 0;              // 0 cron, 1 interval, 2 once
    Cron cron;
    double seconds = 0;
    std::time_t at = 0;
};

struct When
{
    std::vector<Rule> rules;
    std::string text;
};

inline std::string Lower(std::string s) { for(char & c : s) c = (char)(std::tolower((unsigned char)(c))); return s; }
inline std::string Trim(const std::string & s) { size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n"); return a == std::string::npos? "" : s.substr(a,b - a + 1); }

// a field of cron: *, n, a-b, a,b, */s, a-b/s; names of weekdays and months
inline bool CronField(const std::string & f, std::vector<bool> & set, int lo, int hi, bool & any, std::string & err)
{
    static const std::map<std::string,int> names = {{"sun",0},{"mon",1},{"tue",2},{"wed",3},{"thu",4},{"fri",5},{"sat",6},
        {"jan",1},{"feb",2},{"mar",3},{"apr",4},{"may",5},{"jun",6},{"jul",7},{"aug",8},{"sep",9},{"oct",10},{"nov",11},{"dec",12}};
    auto num = [&](const std::string & t, int & v)
    {
        auto it = names.find(Lower(t).substr(0,3));
        if(t.size() >= 3 && it != names.end()) { v = it->second; return true; }
        char * e = nullptr;
        long x = std::strtol(t.c_str(),&e,10);
        if(t.empty() || *e != 0) return false;
        v = (int)(x);
        return true;
    };
    any = f == "*";
    std::stringstream ss(f);
    std::string part;
    while(std::getline(ss,part,','))
    {
        int step = 1;
        size_t sl = part.find('/');
        if(sl != std::string::npos) { if(!num(part.substr(sl + 1),step) || step <= 0) { err = "Not a step: " + part; return false; } part = part.substr(0,sl); }
        int a = lo, b = hi;
        if(part != "*")
        {
            size_t d = part.find('-');
            if(d != std::string::npos) { if(!num(part.substr(0,d),a) || !num(part.substr(d + 1),b)) { err = "Not a range: " + part; return false; } }
            else { if(!num(part,a)) { err = "Not a number: " + part; return false; } b = sl != std::string::npos? hi : a; }
        }
        if(hi == 6 && b == 7) b = 6;      // (7 is Sunday too)
        if(hi == 6 && a == 7) a = 0;
        if(a < lo || b > hi || a > b) { err = "Out of range (" + std::to_string(lo) + "-" + std::to_string(hi) + "): " + f; return false; }
        for(int v = a; v <= b; v += step) set[(size_t)(v)] = true;
    }
    return true;
}

inline bool ParseCron(const std::string & text, Cron & c, std::string & err)
{
    std::stringstream ss(text);
    std::vector<std::string> f;
    std::string t;
    while(ss >> t) f.push_back(t);
    if(f.size() != 5) { err = "cron needs 5 fields (minute hour day month weekday): " + text; return false; }
    bool a = false;
    if(!CronField(f[0],c.minute,0,59,a,err) || !CronField(f[1],c.hour,0,23,a,err) || !CronField(f[2],c.mday,1,31,c.any_mday,err) ||
       !CronField(f[3],c.month,1,12,a,err) || !CronField(f[4],c.wday,0,6,c.any_wday,err)) return false;
    c.text = text;
    return true;
}

inline bool Matches(const Cron & c, const std::tm & t)
{
    if(!c.minute[(size_t)(t.tm_min)] || !c.hour[(size_t)(t.tm_hour)] || !c.month[(size_t)(t.tm_mon + 1)]) return false;
    bool md = c.mday[(size_t)(t.tm_mday)], wd = c.wday[(size_t)(t.tm_wday)];
    //(as cron: when both are restricted, either day matches)
    if(!c.any_mday && !c.any_wday) return md || wd;
    return md && wd;
}

inline std::tm Local(std::time_t t)
{
    std::tm r{};
#ifdef _WIN32
    localtime_s(&r,&t);
#else
    localtime_r(&t,&r);
#endif
    return r;
}

// the first minute after t that the rule allows (within 5 years; 0: none)
inline std::time_t NextCron(const Cron & c, std::time_t t)
{
    std::tm tm = Local(t);
    tm.tm_sec = 0;
    tm.tm_min += 1;
    tm.tm_isdst = -1;
    std::time_t x = std::mktime(&tm);
    for(int i = 0; i < 5 * 366 * 24 * 60; i++)
    {
        std::tm l = Local(x);
        if(!c.month[(size_t)(l.tm_mon + 1)]) { l.tm_mon += 1; l.tm_mday = 1; l.tm_hour = 0; l.tm_min = 0; l.tm_isdst = -1; x = std::mktime(&l); continue; }
        bool dayok = (!c.any_mday && !c.any_wday)? (c.mday[(size_t)(l.tm_mday)] || c.wday[(size_t)(l.tm_wday)]) : (c.mday[(size_t)(l.tm_mday)] && c.wday[(size_t)(l.tm_wday)]);
        if(!dayok) { l.tm_mday += 1; l.tm_hour = 0; l.tm_min = 0; l.tm_isdst = -1; x = std::mktime(&l); continue; }
        if(!c.hour[(size_t)(l.tm_hour)]) { l.tm_hour += 1; l.tm_min = 0; l.tm_isdst = -1; x = std::mktime(&l); continue; }
        if(c.minute[(size_t)(l.tm_min)]) return x;
        x += 60;
    }
    return 0;
}

// hh:mm into hour and minute
inline bool Clock(const std::string & s, int & h, int & m)
{
    int a = -1, b = -1;
    char sep = 0;
    std::stringstream ss(s);
    if(!(ss >> a >> sep >> b) || sep != ':' || a < 0 || a > 23 || b < 0 || b > 59) return false;
    h = a; m = b;
    return true;
}

inline bool ParsePart(const std::string & text, Rule & r, std::string & err)
{
    std::string t = Lower(Trim(text));
    std::vector<std::string> w;
    {
        std::stringstream ss(t);
        std::string x;
        while(ss >> x) w.push_back(x);
    }
    if(w.empty()) { err = "Empty schedule"; return false; }
    auto cron = [&](const std::string & c){ r.kind = 0; return ParseCron(c,r.cron,err); };
    auto times = [&](const std::string & clocks, const std::string & dom, const std::string & dow)
    {
        //(several times of a day: a rule per time, joined in the minutes and hours only when they share the minute)
        std::vector<std::pair<int,int>> hm;
        std::stringstream ss(clocks);
        std::string c;
        while(std::getline(ss,c,','))
        {
            int h, m;
            if(!Clock(Trim(c),h,m)) { err = "Not a time (hh:mm): " + c; return false; }
            hm.push_back({h,m});
        }
        std::set<int> minutes;
        for(auto & p : hm) minutes.insert(p.second);
        if(minutes.size() != 1) { err = "Times with different minutes need \" and \": daily 06:00 and daily 18:30"; return false; }
        std::string hours;
        for(auto & p : hm) hours += (hours.empty()? "" : ",") + std::to_string(p.first);
        return cron(std::to_string(hm[0].second) + " " + hours + " " + dom + " * " + dow);
    };
    if(w[0] == "cron") return cron(t.substr(4));
    if(w[0] == "every" && w.size() >= 2)
    {
        double n = 1;
        size_t u = 1;
        char * e = nullptr;
        double x = std::strtod(w[1].c_str(),&e);
        if(e != w[1].c_str()) { n = x; u = 2; if(*e != 0) { w.insert(w.begin() + 2,std::string(e)); } }
        if(u >= w.size() || !(n > 0)) { err = "every <number> s, min, hours or days"; return false; }
        std::string unit = w[u];
        double s = unit[0] == 's'? 1 : (unit.rfind("min",0) == 0 || unit == "m"? 60 : (unit[0] == 'h'? 3600 : (unit[0] == 'd'? 86400 : (unit[0] == 'w'? 604800 : 0))));
        if(s == 0) { err = "The unit is s, min, hours, days or weeks: " + unit; return false; }
        double sec = n * s;
        //(whole minutes that divide an hour, and hours that divide a day: on the clock, as cron)
        if(s == 60 && n == std::floor(n) && 60 % (int)(n) == 0) return cron("*/" + std::to_string((int)(n)) + " * * * *");
        if(s == 3600 && n == std::floor(n) && 24 % (int)(n) == 0) return cron("0 */" + std::to_string((int)(n)) + " * * *");
        if(s == 86400 && n == 1) return cron("0 0 * * *");
        r.kind = 1;
        r.seconds = std::max(1.0,sec);
        return true;
    }
    if(w[0] == "hourly")
    {
        int m = 0;
        if(w.size() > 1) { std::string x = w[1]; if(!x.empty() && x[0] == ':') x = x.substr(1); m = std::atoi(x.c_str()); if(m < 0 || m > 59) { err = "hourly :mm"; return false; } }
        return cron(std::to_string(m) + " * * * *");
    }
    if(w[0] == "daily") return w.size() > 1? times(w[1],"*","*") : cron("0 0 * * *");
    if(w[0] == "weekdays" || w[0] == "weekends") return times(w.size() > 1? w[1] : "00:00","*",w[0] == "weekdays"? "1-5" : "0,6");
    if(w[0] == "monthly")
    {
        int d = w.size() > 1? std::atoi(w[1].c_str()) : 1;
        if(d < 1 || d > 31) { err = "monthly <day> hh:mm"; return false; }
        return times(w.size() > 2? w[2] : "00:00",std::to_string(d),"*");
    }
    if(w[0] == "once" || (w[0].size() == 10 && w[0][4] == '-'))
    {
        std::string d = w[0] == "once"? (w.size() > 1? w[1] : "") : w[0], c = w[0] == "once"? (w.size() > 2? w[2] : "00:00") : (w.size() > 1? w[1] : "00:00");
        std::tm tm{};
        int h = 0, m = 0;
        if(std::sscanf(d.c_str(),"%d-%d-%d",&tm.tm_year,&tm.tm_mon,&tm.tm_mday) != 3 || !Clock(c,h,m)) { err = "once yyyy-mm-dd hh:mm"; return false; }
        tm.tm_year -= 1900; tm.tm_mon -= 1; tm.tm_hour = h; tm.tm_min = m; tm.tm_isdst = -1;
        r.kind = 2;
        r.at = std::mktime(&tm);
        return true;
    }
    //"4x per day", "4 times a day"
    if(w.size() >= 3 && (w[0].back() == 'x' || w[1] == "times") && (w.back() == "day" || w.back() == "daily"))
    {
        int n = std::atoi(w[0].c_str());
        if(n < 1 || n > 24 || 24 % n != 0) { err = "n times a day: n divides 24 (1, 2, 3, 4, 6, 8, 12, 24)"; return false; }
        return cron("0 */" + std::to_string(24 / n) + " * * *");
    }
    //weekdays by name, then the time: "mon,thu 18:30"
    {
        std::string err2;
        std::vector<bool> d(7,false);
        bool any = false;
        if(w.size() >= 1 && CronField(w[0],d,0,6,any,err2) && w[0].find_first_of("abcdefghijklmnopqrstuvwxyz") != std::string::npos) return times(w.size() > 1? w[1] : "00:00","*",w[0]);
    }
    //only times: daily
    int h, m;
    if(Clock(w[0].substr(0,w[0].find(',')),h,m)) return times(w[0],"*","*");
    err = "Not understood: " + text + " (examples: every 15 min, daily 06:00, mon,thu 18:30, once 2026-12-01 08:00, cron 0 6 * * *)";
    return false;
}

inline bool Parse(const std::string & text, When & w, std::string & err)
{
    w = When();
    w.text = Trim(text);
    std::string t = w.text;
    size_t p = 0;
    while(true)
    {
        size_t a = Lower(t).find(" and ",p);
        Rule r;
        if(!ParsePart(t.substr(p,a == std::string::npos? std::string::npos : a - p),r,err)) return false;
        w.rules.push_back(r);
        if(a == std::string::npos) break;
        p = a + 5;
    }
    return true;
}

// the next time after now (0: never again); interval rules count from their last run (or from the start)
inline std::time_t Next(const When & w, std::time_t now, std::time_t last, std::time_t start)
{
    std::time_t best = 0;
    for(const Rule & r : w.rules)
    {
        std::time_t t = 0;
        if(r.kind == 0) t = NextCron(r.cron,now);
        else if(r.kind == 1) { std::time_t base = last > 0? last : start; t = base + (std::time_t)(r.seconds); if(t <= now) t = now + 1; }
        else if(r.at > now) t = r.at;
        if(t > 0 && (best == 0 || t < best)) best = t;
    }
    return best;
}

inline std::string TimeText(std::time_t t)
{
    if(t == 0) return "never";
    std::tm l = Local(t);
    char b[32];
    std::strftime(b,sizeof(b),"%Y-%m-%d %H:%M:%S",&l);
    return b;
}

// --- schedules of the script ---------------------------------------------------------------------------------------------

struct Job
{
    int id = 0;
    asIScriptModule * module = nullptr;
    When when;
    asIScriptFunction * fn = nullptr;
    std::time_t start = 0, last = 0, next = 0;
    int runs = 0;
};

inline std::mutex & Mutex() { static std::mutex m; return m; }
inline std::map<int,Job> & Jobs() { static std::map<int,Job> j; return j; }

// the schedules of other scripts (that ended) are removed: only the script that made a schedule runs it
inline asIScriptModule * ActiveModule()
{
    asIScriptContext * ctx = asGetActiveContext();
    asIScriptFunction * f = ctx? ctx->GetFunction(ctx->GetCallstackSize() - 1) : nullptr;
    return f? f->GetModule() : nullptr;
}
inline void Purge()
{
    asIScriptModule * m = ActiveModule();
    std::lock_guard<std::mutex> l(Mutex());
    for(auto it = Jobs().begin(); it != Jobs().end();)
    {
        if(it->second.module != m) { if(it->second.fn) it->second.fn->Release(); it = Jobs().erase(it); }
        else ++it;
    }
}

inline int Schedule(const std::string & when, asIScriptFunction * fn)
{
    Purge();
    if(fn == nullptr) { ScriptSetException("No function"); return -1; }
    Job j;
    std::string err;
    if(!Parse(when,j.when,err)) { fn->Release(); ScriptSetException(err); return -1; }
    static int next = 1;
    std::lock_guard<std::mutex> l(Mutex());
    j.id = next++;
    j.fn = fn;          // (the reference of the handle that was passed)
    j.module = ActiveModule();
    j.start = std::time(nullptr);
    j.next = Next(j.when,j.start,0,j.start);
    Jobs()[j.id] = j;
    return j.id;
}

inline bool ScheduleCancel(int id)
{
    std::lock_guard<std::mutex> l(Mutex());
    auto it = Jobs().find(id);
    if(it == Jobs().end()) return false;
    if(it->second.fn) it->second.fn->Release();
    Jobs().erase(it);
    return true;
}

inline void CancelAll()
{
    std::lock_guard<std::mutex> l(Mutex());
    for(auto & kv : Jobs()) if(kv.second.fn) kv.second.fn->Release();
    Jobs().clear();
}

inline std::string ScheduleNext(int id)
{
    std::lock_guard<std::mutex> l(Mutex());
    auto it = Jobs().find(id);
    return it == Jobs().end()? std::string() : TimeText(it->second.next);
}

inline CScriptArray * Schedules()
{
    std::vector<std::string> v;
    {
        std::lock_guard<std::mutex> l(Mutex());
        for(auto & kv : Jobs()) v.push_back(std::to_string(kv.first) + "\t" + kv.second.when.text + "\t" + TimeText(kv.second.next) + "\t" + std::to_string(kv.second.runs));
    }
    asIScriptContext * ctx = asGetActiveContext();
    CScriptArray * a = CScriptArray::Create(ctx->GetEngine()->GetTypeInfoByDecl("array<string>"),(asUINT)(v.size()));
    for(size_t i = 0; i < v.size(); i++) *(std::string *)(a->At((asUINT)(i))) = v[i];
    return a;
}

// a call of a script function from a native function of the script (nested in the context of the script)
inline bool Call(asIScriptFunction * fn, std::string & err)
{
    asIScriptContext * ctx = asGetActiveContext();
    if(ctx == nullptr) { err = "No script"; return false; }
    bool nested = ctx->PushState() >= 0;
    asIScriptContext * c = nested? ctx : fn->GetEngine()->CreateContext();
    int r = c->Prepare(fn);
    if(r >= 0) r = c->Execute();
    bool ok = r == asEXECUTION_FINISHED;
    if(!ok)
    {
        if(r == asEXECUTION_EXCEPTION) err = std::string(c->GetExceptionString()? c->GetExceptionString() : "error") + " (line " + std::to_string(c->GetExceptionLineNumber()) + ")";
        else err = fhpar::StopRequested()? "Stopped" : "The function did not finish";
    }
    if(nested) ctx->PopState(); else c->Release();
    return ok;
}

// runs the functions that are due now (once each); returns the number of runs, -1 with err when one failed
inline int RunDue(std::string & err)
{
    int runs = 0;
    std::set<int> done;
    while(true)
    {
        std::time_t now = std::time(nullptr);
        asIScriptFunction * fn = nullptr;
        {
            std::lock_guard<std::mutex> l(Mutex());
            asIScriptModule * m = ActiveModule();
            int due = -1;
            for(auto & kv : Jobs())
            {
                if(kv.second.next == 0 || kv.second.next > now || kv.second.module != m || done.count(kv.first)) continue;
                if(due < 0 || kv.second.next < Jobs()[due].next) due = kv.first;
            }
            if(due < 0) return runs;
            Job & j = Jobs()[due];
            j.last = now;
            j.runs++;
            j.next = Next(j.when,now,j.last,j.start);
            fn = j.fn;
            fn->AddRef();
            done.insert(due);
        }
        bool ok = Call(fn,err);
        fn->Release();
        runs++;
        if(!ok) return -1;
    }
}

// runs the functions when they are due, until no schedule is left, hours have passed (0: no limit), or the script is
// stopped; returns the number of runs. An error in a function stops the wait with that error.
inline int ScheduleWait(double hours)
{
    Purge();
    auto t0 = std::chrono::steady_clock::now();
    int runs = 0;
    while(true)
    {
        if(fhpar::StopRequested()) break;
        if(hours > 0 && std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() > hours * 3600.0) break;
        std::time_t now = std::time(nullptr);
        int due = -1;
        asIScriptFunction * fn = nullptr;
        {
            std::lock_guard<std::mutex> l(Mutex());
            if(Jobs().empty()) break;
            bool alive = false;
            for(auto & kv : Jobs())
            {
                if(kv.second.next == 0) continue;
                alive = true;
                if(kv.second.next <= now && (due < 0 || kv.second.next < Jobs()[due].next)) due = kv.first;
            }
            if(!alive) break;
            if(due >= 0)
            {
                Job & j = Jobs()[due];
                j.last = now;
                j.runs++;
                j.next = Next(j.when,now,j.last,j.start);
                fn = j.fn;
                fn->AddRef();
            }
        }
        if(fn != nullptr)
        {
            std::string err;
            bool ok = Call(fn,err);
            fn->Release();
            runs++;
            if(!ok) { ScriptSetException("Scheduled function: " + err); return runs; }
            continue;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(250));
    }
    return runs;
}

// --- tasks of the computer ---------------------------------------------------------------------------------------------

inline std::string ProgramPath()
{
#ifdef _WIN32
    wchar_t w[4096];
    DWORD n = GetModuleFileNameW(nullptr,w,4096);
    if(n == 0 || n >= 4096) return "";
    int len = WideCharToMultiByte(CP_UTF8,0,w,(int)(n),nullptr,0,nullptr,nullptr);
    std::string s((size_t)(len),'\0');
    WideCharToMultiByte(CP_UTF8,0,w,(int)(n),s.data(),len,nullptr,nullptr);
    return s;
#elif defined(__APPLE__)
    char b[4096];
    uint32_t size = sizeof(b);
    if(_NSGetExecutablePath(b,&size) != 0) return "";
    return std::filesystem::weakly_canonical(b).string();
#else
    char b[4096];
    ssize_t n = readlink("/proc/self/exe",b,sizeof(b) - 1);
    if(n <= 0) return "";
    b[n] = 0;
    return b;
#endif
}

inline bool SafeName(const std::string & n)
{
    if(n.empty() || n.size() > 64) return false;
    for(char c : n) if(!(std::isalnum((unsigned char)(c)) || c == '_' || c == '-' || c == ' ')) return false;
    return true;
}

// runs a program of the system with its arguments (no shell, so nothing in a name or a path becomes a command); its
// output into out (with the error output when with_errors), the exit code
inline int RunCommand(const std::string & program, const std::vector<std::string> & args, std::string & out, bool with_errors = true)
{
    return ProcessCapture(program,args,out,with_errors);
}

// a path as one word of the shell that cron runs the line with (in single quotes); false for paths cron or the shell
// can not take as they are (% ends the command in cron, line ends end the line)
inline bool CronWord(const std::string & s, std::string & word)
{
    word = "'";
    for(char ch : s)
    {
        if(ch == '%' || ch == '\n' || ch == '\r' || ch == '\0') return false;
        if(ch == '\'') word += "'\\''"; else word += ch;
    }
    word += "'";
    return true;
}

#ifdef _WIN32
// the triggers of a task in the XML of the Task Scheduler (independent of the language of Windows)
inline bool Triggers(const When & w, std::string & xml, std::string & err)
{
    static const char * days[] = {"Sunday","Monday","Tuesday","Wednesday","Thursday","Friday","Saturday"};
    char start[40];
    std::tm now = Local(std::time(nullptr));
    for(const Rule & r : w.rules)
    {
        if(r.kind == 2)
        {
            std::tm a = Local(r.at);
            std::strftime(start,sizeof(start),"%Y-%m-%dT%H:%M:00",&a);
            xml += std::string("<TimeTrigger><StartBoundary>") + start + "</StartBoundary><Enabled>true</Enabled></TimeTrigger>";
            continue;
        }
        if(r.kind == 1)
        {
            long m = std::max(1L,(long)(std::lround(r.seconds / 60.0)));
            std::strftime(start,sizeof(start),"%Y-%m-%dT%H:%M:00",&now);
            xml += std::string("<TimeTrigger><StartBoundary>") + start + "</StartBoundary><Repetition><Interval>PT" + std::to_string(m) + "M</Interval></Repetition><Enabled>true</Enabled></TimeTrigger>";
            continue;
        }
        //cron: a trigger per hour and minute (at most 96), daily, weekly or monthly; a step of minutes: repetition
        const Cron & c = r.cron;
        std::vector<int> mins, hrs;
        for(int i = 0; i < 60; i++) if(c.minute[(size_t)(i)]) mins.push_back(i);
        for(int i = 0; i < 24; i++) if(c.hour[(size_t)(i)]) hrs.push_back(i);
        bool all_months = true;
        for(int i = 1; i <= 12; i++) all_months = all_months && c.month[(size_t)(i)];
        if(!all_months) { err = "Tasks of the computer need all months (" + c.text + ")"; return false; }
        std::string sched;
        if(!c.any_wday && c.any_mday)
        {
            sched = "<ScheduleByWeek><WeeksInterval>1</WeeksInterval><DaysOfWeek>";
            for(int d = 0; d < 7; d++) if(c.wday[(size_t)(d)]) sched += std::string("<") + days[d] + "/>";
            sched += "</DaysOfWeek></ScheduleByWeek>";
        }else if(!c.any_mday && c.any_wday)
        {
            sched = "<ScheduleByMonth><DaysOfMonth>";
            for(int d = 1; d <= 31; d++) if(c.mday[(size_t)(d)]) sched += "<Day>" + std::to_string(d) + "</Day>";
            sched += "</DaysOfMonth><Months><January/><February/><March/><April/><May/><June/><July/><August/><September/><October/><November/><December/></Months></ScheduleByMonth>";
        }else if(c.any_mday && c.any_wday) sched = "<ScheduleByDay><DaysInterval>1</DaysInterval></ScheduleByDay>";
        else { err = "Tasks of the computer can not limit both days of the month and weekdays (" + c.text + ")"; return false; }
        //(every n minutes: one trigger at midnight repeated every n minutes for a day)
        if(hrs.size() == 24 && mins.size() > 1)
        {
            int step = mins.size() > 1? mins[1] - mins[0] : 60;
            for(size_t i = 1; i < mins.size(); i++) if(mins[i] - mins[i - 1] != step) { err = "Minutes of a task of the computer need even steps (" + c.text + ")"; return false; }
            std::tm s = now; s.tm_hour = 0; s.tm_min = mins[0]; s.tm_sec = 0;
            std::strftime(start,sizeof(start),"%Y-%m-%dT%H:%M:00",&s);
            xml += std::string("<CalendarTrigger><StartBoundary>") + start + "</StartBoundary><Repetition><Interval>PT" + std::to_string(step) + "M</Interval><Duration>P1D</Duration></Repetition><Enabled>true</Enabled>" + sched + "</CalendarTrigger>";
            continue;
        }
        if(hrs.size() * mins.size() > 96) { err = "Too many times a day for a task of the computer (" + c.text + ")"; return false; }
        for(int h : hrs) for(int m : mins)
        {
            std::tm s = now; s.tm_hour = h; s.tm_min = m; s.tm_sec = 0;
            std::strftime(start,sizeof(start),"%Y-%m-%dT%H:%M:00",&s);
            xml += std::string("<CalendarTrigger><StartBoundary>") + start + "</StartBoundary><Enabled>true</Enabled>" + sched + "</CalendarTrigger>";
        }
    }
    return true;
}
inline std::string XmlText(const std::string & s)
{
    std::string o;
    for(char c : s) { if(c == '&') o += "&amp;"; else if(c == '<') o += "&lt;"; else if(c == '>') o += "&gt;"; else if(c == '"') o += "&quot;"; else o += c; }
    return o;
}
inline std::wstring Wide(const std::string & s)
{
    int n = MultiByteToWideChar(CP_UTF8,0,s.c_str(),(int)(s.size()),nullptr,0);
    std::wstring w((size_t)(n),L'\0');
    MultiByteToWideChar(CP_UTF8,0,s.c_str(),(int)(s.size()),w.data(),n);
    return w;
}
#endif

// a task of the computer that runs a script with this program at the times of when
inline bool ScheduleSystemTask(const std::string & name, const std::string & when, const std::string & script)
{
    if(!SafeName(name)) { ScriptSetException("The name of a task: letters, digits, spaces, - and _ (at most 64)"); return false; }
    When w;
    std::string err;
    if(!Parse(when,w,err)) { ScriptSetException(err); return false; }
    std::string exe = ProgramPath();
    std::string file = fhutf8::PathText(std::filesystem::absolute(fhutf8::U8Path(fhgisapi::ScriptPath(script))));
    std::error_code ec;
    if(!std::filesystem::exists(fhutf8::U8Path(file),ec)) { ScriptSetException("No script " + file); return false; }
    if(exe.empty()) { ScriptSetException("The path of this program is not known"); return false; }
#ifdef _WIN32
    std::string trig;
    if(!Triggers(w,trig,err)) { ScriptSetException(err); return false; }
    std::string xml = "<?xml version=\"1.0\" encoding=\"UTF-16\"?><Task version=\"1.2\" xmlns=\"http://schemas.microsoft.com/windows/2004/02/mit/task\">"
        "<RegistrationInfo><Description>FastHazard: " + XmlText(w.text) + "</Description></RegistrationInfo><Triggers>" + trig + "</Triggers>"
        "<Settings><MultipleInstancesPolicy>IgnoreNew</MultipleInstancesPolicy><StartWhenAvailable>true</StartWhenAvailable><ExecutionTimeLimit>PT0S</ExecutionTimeLimit><Enabled>true</Enabled></Settings>"
        "<Actions><Exec><Command>" + XmlText(exe) + "</Command><Arguments>-run \"" + XmlText(file) + "\"</Arguments></Exec></Actions></Task>";
    std::filesystem::path tmp = std::filesystem::temp_directory_path(ec) / ("fh_task_" + std::to_string(std::time(nullptr)) + ".xml");
    {
        std::wstring wx = Wide(xml);
        std::ofstream o(tmp,std::ios::binary);
        o.put((char)(0xFF)); o.put((char)(0xFE));
        o.write((const char *)(wx.data()),(std::streamsize)(wx.size() * sizeof(wchar_t)));
    }
    std::string out;
    int r = RunCommand("schtasks",{"/Create","/F","/TN","FastHazard\\" + name,"/XML",tmp.string()},out);
    std::filesystem::remove(tmp,ec);
    if(r != 0) { ScriptSetException("The task could not be made: " + Trim(out)); return false; }
    return true;
#else
    std::string lines;
    for(const Rule & r : w.rules)
    {
        if(r.kind != 0) { ScriptSetException("cron runs tasks at times of the clock: give times or cron rules (not intervals or a single date) for a task of the computer"); return false; }
        //(cron runs the line with the shell: the program and the script as single words, nothing in them a command)
        std::string qexe, qfile;
        if(!CronWord(exe,qexe) || !CronWord(file,qfile))
        {
            ScriptSetException("cron can not run a program or script whose path has % or a line end in it: " + file);
            return false;
        }
        lines += r.cron.text + " " + qexe + " -run " + qfile + " # FastHazard:" + name + "\n";
    }
    std::string cur;
    RunCommand("crontab",{"-l"},cur,false);
    std::stringstream ss(cur);
    std::string line, keep;
    while(std::getline(ss,line)) if(line.find("# FastHazard:" + name) == std::string::npos) keep += line + "\n";
    keep += lines;
    std::filesystem::path tmp = std::filesystem::temp_directory_path(ec) / ("fh_cron_" + std::to_string(std::time(nullptr)));
    { std::ofstream o(tmp); o << keep; }
    std::string out;
    int r = RunCommand("crontab",{tmp.string()},out);
    std::filesystem::remove(tmp,ec);
    if(r != 0) { ScriptSetException("The task could not be made: " + Trim(out)); return false; }
    return true;
#endif
}

inline bool ScheduleSystemRemove(const std::string & name)
{
    if(!SafeName(name)) { ScriptSetException("Not a name of a task: " + name); return false; }
    std::string out;
#ifdef _WIN32
    return RunCommand("schtasks",{"/Delete","/F","/TN","FastHazard\\" + name},out) == 0;
#else
    std::string cur;
    RunCommand("crontab",{"-l"},cur,false);
    std::stringstream ss(cur);
    std::string line, keep;
    bool found = false;
    while(std::getline(ss,line)) { if(line.find("# FastHazard:" + name) != std::string::npos) found = true; else keep += line + "\n"; }
    if(!found) return false;
    std::error_code ec;
    std::filesystem::path tmp = std::filesystem::temp_directory_path(ec) / ("fh_cron_" + std::to_string(std::time(nullptr)));
    { std::ofstream o(tmp); o << keep; }
    int r = RunCommand("crontab",{tmp.string()},out);
    std::filesystem::remove(tmp,ec);
    return r == 0;
#endif
}

inline CScriptArray * ScheduleSystemTasks()
{
    std::vector<std::string> v;
    std::string out;
#ifdef _WIN32
    RunCommand("schtasks",{"/Query","/FO","CSV","/NH"},out,false);
    std::stringstream ss(out);
    std::string line;
    while(std::getline(ss,line))
    {
        size_t p = line.find("\\FastHazard\\");
        if(p == std::string::npos) continue;
        size_t e = line.find('"',p);
        v.push_back(line.substr(p + 12,e == std::string::npos? std::string::npos : e - p - 12));
    }
#else
    RunCommand("crontab",{"-l"},out,false);
    std::stringstream ss(out);
    std::string line;
    while(std::getline(ss,line))
    {
        size_t p = line.find("# FastHazard:");
        if(p != std::string::npos) v.push_back(line.substr(p + 13) + "\t" + Trim(line.substr(0,p)));
    }
#endif
    asIScriptContext * ctx = asGetActiveContext();
    CScriptArray * a = CScriptArray::Create(ctx->GetEngine()->GetTypeInfoByDecl("array<string>"),(asUINT)(v.size()));
    for(size_t i = 0; i < v.size(); i++) *(std::string *)(a->At((asUINT)(i))) = v[i];
    return a;
}

inline std::string ScheduleNextTime(const std::string & when)
{
    When w;
    std::string err;
    if(!Parse(when,w,err)) { ScriptSetException(err); return ""; }
    std::time_t now = std::time(nullptr);
    return TimeText(Next(w,now,0,now));
}

} // namespace fhsched

inline void FHRegisterSchedulerScripting(asIScriptEngine * engine, const FHScriptReg & reg)
{
    using namespace fhsched;
    engine->RegisterFuncdef("void ScheduledFunction()");
    const char * cat = "Scripts/Schedules";
    reg("int Schedule(const string &in when, ScheduledFunction@ f)",FH_SCRIPT_PTR_FUNCTION(Schedule),cat,"Runs a function at times while the script waits (ScheduleWait); returns its number. When (local time): every 15 min, every 2 hours, every 30 s, hourly, hourly :15, daily 06:00, 06:00, mon,thu 18:30, weekdays 07:00, weekends 09:00, monthly 1 08:00, 4x per day, once 2026-12-01 08:00, cron 0 6 * * 1-5; several joined with \" and \".");
    reg("int ScheduleWait(double hours = 0)",FH_SCRIPT_PTR_FUNCTION(ScheduleWait),cat,"Runs the scheduled functions when they are due, until none is left, the hours have passed (0: no limit) or the script is stopped; returns the number of runs.");
    reg("bool ScheduleCancel(int schedule)",FH_SCRIPT_PTR_FUNCTION(ScheduleCancel),cat,"Removes a schedule.");
    reg("string ScheduleNext(int schedule)",FH_SCRIPT_PTR_FUNCTION(ScheduleNext),cat,"The next time a schedule runs (yyyy-mm-dd hh:mm:ss, or never).");
    reg("string ScheduleNextTime(const string &in when)",FH_SCRIPT_PTR_FUNCTION(ScheduleNextTime),cat,"The next time of a description of times (to check it).");
    reg("array<string>@ Schedules()",FH_SCRIPT_PTR_FUNCTION(Schedules),cat,"The schedules: number, when, next time and runs, separated by tabs.");
    reg("bool ScheduleSystemTask(const string &in name, const string &in when, const string &in script)",FH_SCRIPT_PTR_FUNCTION(ScheduleSystemTask),cat,"A task of the computer (Windows Task Scheduler; cron on Linux and macOS) that runs a script with this program at the times of when, also when the program is closed. Replaces a task of the same name.");
    reg("bool ScheduleSystemRemove(const string &in name)",FH_SCRIPT_PTR_FUNCTION(ScheduleSystemRemove),cat,"Removes a task of the computer made by ScheduleSystemTask.");
    reg("array<string>@ ScheduleSystemTasks()",FH_SCRIPT_PTR_FUNCTION(ScheduleSystemTasks),cat,"The tasks of the computer made by ScheduleSystemTask.");
}

#endif // FHSCHEDULER_H
