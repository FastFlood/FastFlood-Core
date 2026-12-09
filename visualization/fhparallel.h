#ifndef FHPARALLEL_H
#define FHPARALLEL_H

/*
 * Parallel work in scripts:
 *  - ParallelMap / ParallelMaps / ParallelValues: a script function for many items (files, tiles, scenarios) at the
 *    same time, each call in its own script context on a worker thread; the results in the order of the items. The
 *    function may read global variables, but must not change them (the calls run at the same time).
 *  - MapStream: a function on blocks of rasters of any size (with an overlap for neighbourhood operations), the results
 *    written into one GeoTIFF or COG, block by block (the rasters are never in memory as a whole).
 *  - Ensemble: a tool (or a script function) for many sets of parameters (Latin hypercube samples of ranges, choices,
 *    normal distributions), with the statistics of the results per cell: mean, standard deviation, minimum, maximum,
 *    percentiles and the chance to exceed thresholds.
 *  - Calibrate: the parameters that minimize an error (a script function of the parameters, or a tool compared with
 *    observations): a sweep of the parameter space, then gradient descent (gradients and line searches evaluated in
 *    parallel) from the best points, then a Nelder-Mead polish.
 *  - Kernel: cell by cell expressions on the GPU (see fhkernel.h); comparisons of maps that return maps: Lt, Gt, Le,
 *    Ge, Eq, Ne, Not, Where.
 */

#include <string>
#include <vector>
#include <map>
#include <thread>
#include <atomic>
#include <mutex>
#include <chrono>
#include <random>
#include <cmath>
#include <sstream>
#include <fstream>
#include <functional>
#include <algorithm>
#include <limits>
#include <cfloat>
#include <locale>
#include <filesystem>
#include <set>
#include <gdal_priv.h>
#include <gdal_utils.h>
#include <cpl_string.h>
#include "../scripting/scriptengine.h"
#include "../scripting/scriptmanager.h"
#include "../external/angelscript/scriptarray.h"
#include "../common/registry/toolregistry.h"
#include "../common/registry/datacatalog.h"
#include "../scripting/extensions/scriptregistry.h"
#include "../geospatial/map/map.h"
#include "fhdebugger.h"
#include "fhkernel.h"
#include "fhstream.h"
#include "fhscriptcall.h"

using FHScriptReg = std::function<void(const char *, const asSFuncPtr &, const char *, const char *)>;

namespace fhpar
{

inline bool StopRequested()
{
    return FHScriptDebugger::Get().StopRequested();
}

// the line callback of the worker contexts: stops them when the script is stopped
inline void WorkerLine(asIScriptContext * ctx, void *)
{
    if(StopRequested())
    {
        ctx->Abort();
    }
}

inline std::string Trim(std::string s)
{
    while(!s.empty() && std::isspace((unsigned char)(s.back()))) s.pop_back();
    while(!s.empty() && std::isspace((unsigned char)(s.front()))) s.erase(s.begin());
    return s;
}

// name=value pairs separated by ; or new lines
inline std::map<std::string,std::string> Options(const std::string & text)
{
    std::map<std::string,std::string> o;
    std::string cur;
    for(char c : text + ";")
    {
        if(c == ';' || c == '\n')
        {
            size_t eq = cur.find('=');
            if(eq != std::string::npos) o[Trim(cur.substr(0,eq))] = Trim(cur.substr(eq + 1));
            else if(!Trim(cur).empty()) o[Trim(cur)] = "true";
            cur.clear();
        }else
        {
            cur.push_back(c);
        }
    }
    return o;
}

inline std::vector<std::string> SplitList(const std::string & s, char sep = ',')
{
    std::vector<std::string> v;
    std::string cur;
    for(char c : s + std::string(1,sep))
    {
        if(c == sep)
        {
            if(!Trim(cur).empty()) v.push_back(Trim(cur));
            cur.clear();
        }else
        {
            cur.push_back(c);
        }
    }
    return v;
}

inline int Threads(const std::map<std::string,std::string> & o, int def)
{
    auto it = o.find("threads");
    int hw = std::max(1,(int)(std::thread::hardware_concurrency()));
    if(it == o.end() || it->second == "auto" || it->second.empty()) return def <= 0? hw : def;
    int n = std::atoi(it->second.c_str());
    return n <= 0? hw : n;
}

// calls a script function n times (index 0..n-1) on threads; set: the arguments of call i; get: its result. Returns
// false with err when a call failed (the other calls stop too)
inline bool Run(asIScriptFunction * fn, int n, int threads, const std::function<void(asIScriptContext *, int)> & set,
                const std::function<void(asIScriptContext *, int)> & get, std::string & err, const std::string & what = "")
{
    if(fn == nullptr)
    {
        err = "No function";
        return false;
    }
    if(n <= 0)
    {
        return true;
    }
    asIScriptEngine * engine = fn->GetEngine();
    threads = std::max(1,std::min(threads,n));
    std::atomic<int> next{0};
    std::atomic<int> done{0};
    std::atomic<bool> failed{false};
    std::atomic<int> exited{0};
    std::mutex emutex;
    std::function<void(std::string)> print;
    {
        std::lock_guard<std::mutex> lock(g_logfunctionmutex);
        auto it = g_PrintCallbacks.find(std::this_thread::get_id());
        if(it != g_PrintCallbacks.end()) print = it->second;
    }
    auto worker = [&]()
    {
        if(print)
        {
            std::lock_guard<std::mutex> lock(g_logfunctionmutex);
            g_PrintCallbacks[std::this_thread::get_id()] = print;
        }
        asIScriptContext * ctx = engine->CreateContext();
        ctx->SetLineCallback(asFUNCTION(WorkerLine),nullptr,asCALL_CDECL);
        while(!failed)
        {
            int i = next.fetch_add(1);
            if(i >= n) break;
            if(ctx->Prepare(fn) < 0)
            {
                std::lock_guard<std::mutex> lock(emutex);
                err = "Could not prepare the function";
                failed = true;
                break;
            }
            set(ctx,i);
            int r = ctx->Execute();
            if(r == asEXECUTION_FINISHED)
            {
                get(ctx,i);
                done++;
            }else
            {
                std::lock_guard<std::mutex> lock(emutex);
                if(err.empty())
                {
                    if(r == asEXECUTION_EXCEPTION)
                    {
                        const char * sec = nullptr;
                        int line = ctx->GetExceptionLineNumber(nullptr,&sec);
                        err = std::string(ctx->GetExceptionString() == nullptr? "error" : ctx->GetExceptionString()) + " (line " + std::to_string(line) + ", item " + std::to_string(i + 1) + ")";
                    }else
                    {
                        err = StopRequested()? std::string("Stopped") : std::string("The function did not finish (item ") + std::to_string(i + 1) + ")";
                    }
                }
                failed = true;
            }
            ctx->Unprepare();
        }
        ctx->Release();
        if(print)
        {
            std::lock_guard<std::mutex> lock(g_logfunctionmutex);
            g_PrintCallbacks.erase(std::this_thread::get_id());
        }
        asThreadCleanup();
    };
    std::vector<std::thread> th;
    for(int t = 0; t < threads; t++) th.emplace_back([&worker,&exited](){ worker(); exited++; });
    //(progress now and then, from the thread of the script)
    auto last = std::chrono::steady_clock::now();
    while(exited < threads)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        auto now = std::chrono::steady_clock::now();
        if(!what.empty() && std::chrono::duration<double>(now - last).count() > 5.0)
        {
            last = now;
            AS_PRINT_STRING(what + ": " + std::to_string(done.load()) + " of " + std::to_string(n) + " done");
        }
    }
    for(std::thread & t : th) t.join();
    return !failed;
}

inline asIScriptEngine * Engine()
{
    asIScriptContext * c = asGetActiveContext();
    return c == nullptr? nullptr : c->GetEngine();
}

inline CScriptArray * MapArray(const std::vector<GeoMapf *> & maps)
{
    asITypeInfo * ti = Engine()->GetTypeInfoByDecl("array<Map@>");
    CScriptArray * a = CScriptArray::Create(ti,(asUINT)(maps.size()));
    for(size_t i = 0; i < maps.size(); i++)
    {
        *(GeoMapf **)(a->At((asUINT)(i))) = maps[i];
    }
    return a;
}

inline CScriptArray * DoubleArray(const std::vector<double> & v)
{
    asITypeInfo * ti = Engine()->GetTypeInfoByDecl("array<double>");
    CScriptArray * a = CScriptArray::Create(ti,(asUINT)(v.size()));
    for(size_t i = 0; i < v.size(); i++) *(double *)(a->At((asUINT)(i))) = v[i];
    return a;
}

inline std::vector<std::string> Strings(const CScriptArray * a)
{
    std::vector<std::string> v;
    if(a == nullptr) return v;
    for(asUINT i = 0; i < a->GetSize(); i++) v.push_back(*(const std::string *)(a->At(i)));
    return v;
}

// --- the parallel map functions -------------------------------------------------------------------------------------

// a number from text without changing the locale (parseFloat of the string add-on sets the locale and must not be used
// in functions that run in parallel)
inline double ParseNumber(const std::string & s)
{
    std::string t = Trim(s);
    std::istringstream is(t);
    is.imbue(std::locale::classic());
    double v = 0.0;
    //(a failed read gives 0 in the stream; not a number here)
    if(!(is >> v)) return std::numeric_limits<double>::quiet_NaN();
    return v;
}

inline CScriptArray * ParallelMap(asIScriptFunction * fn, const CScriptArray * items, int threads)
{
    std::vector<std::string> in = Strings(items);
    std::vector<std::string> out(in.size());
    std::string err;
    bool ok = Run(fn,(int)(in.size()),threads <= 0? (int)(std::thread::hardware_concurrency()) : threads,
                  [&in](asIScriptContext * c, int i){ c->SetArgAddress(0,&in[(size_t)(i)]); },
                  [&out](asIScriptContext * c, int i){ out[(size_t)(i)] = *(std::string *)(c->GetAddressOfReturnValue()); },err,"ParallelMap");
    if(fn) fn->Release();
    if(!ok) ScriptSetException("ParallelMap: " + err);
    return ScriptStringArray(out);
}

inline CScriptArray * ParallelMaps(asIScriptFunction * fn, const CScriptArray * items, int threads)
{
    std::vector<std::string> in = Strings(items);
    std::vector<GeoMapf *> out(in.size(),nullptr);
    std::string err;
    bool ok = Run(fn,(int)(in.size()),threads <= 0? (int)(std::thread::hardware_concurrency()) : threads,
                  [&in](asIScriptContext * c, int i){ c->SetArgAddress(0,&in[(size_t)(i)]); },
                  [&out](asIScriptContext * c, int i)
                  {
                      GeoMapf * m = (GeoMapf *)(c->GetReturnObject());
                      if(m != nullptr) ObjectAddRef(m);
                      out[(size_t)(i)] = m;
                  },err,"ParallelMaps");
    if(fn) fn->Release();
    if(!ok)
    {
        for(GeoMapf * m : out) if(m) ObjectRelease(m);
        ScriptSetException("ParallelMaps: " + err);
        return MapArray({});
    }
    return MapArray(out);
}

inline CScriptArray * ParallelValues(asIScriptFunction * fn, int n, int threads)
{
    std::vector<double> out((size_t)(std::max(0,n)),0.0);
    std::string err;
    bool ok = Run(fn,n,threads <= 0? (int)(std::thread::hardware_concurrency()) : threads,
                  [](asIScriptContext * c, int i){ c->SetArgDWord(0,(asDWORD)(i)); },
                  [&out](asIScriptContext * c, int i){ out[(size_t)(i)] = c->GetReturnDouble(); },err,"ParallelValues");
    if(fn) fn->Release();
    if(!ok) ScriptSetException("ParallelValues: " + err);
    return DoubleArray(out);
}

// evaluates a function of an array of numbers for many points in parallel (for Ensemble and Calibrate)
inline bool EvalPoints(asIScriptFunction * fn, const std::vector<std::vector<double>> & pts, int threads, std::vector<double> * values,
                       std::vector<std::vector<GeoMapf *>> * maps, std::string & err)
{
    asIScriptEngine * eng = fn->GetEngine();
    asITypeInfo * ti = eng->GetTypeInfoByDecl("array<double>");
    std::vector<CScriptArray *> args;
    for(const std::vector<double> & p : pts)
    {
        CScriptArray * a = CScriptArray::Create(ti,(asUINT)(p.size()));
        for(size_t i = 0; i < p.size(); i++) *(double *)(a->At((asUINT)(i))) = p[i];
        args.push_back(a);
    }
    if(values) values->assign(pts.size(),std::numeric_limits<double>::quiet_NaN());
    if(maps) maps->assign(pts.size(),{});
    bool ok = Run(fn,(int)(pts.size()),threads,
                  [&args](asIScriptContext * c, int i){ c->SetArgAddress(0,args[(size_t)(i)]); },
                  [values,maps](asIScriptContext * c, int i)
                  {
                      if(values) (*values)[(size_t)(i)] = c->GetReturnDouble();
                      if(maps)
                      {
                          CScriptArray * a = (CScriptArray *)(c->GetReturnObject());
                          if(a == nullptr) return;
                          for(asUINT k = 0; k < a->GetSize(); k++)
                          {
                              GeoMapf * m = *(GeoMapf **)(a->At(k));
                              if(m) ObjectAddRef(m);
                              (*maps)[(size_t)(i)].push_back(m);
                          }
                      }
                  },err);
    for(CScriptArray * a : args) a->Release();
    return ok;
}

// --- comparisons and selection of maps -----------------------------------------------------------------------------

inline GeoMapf * Compare2(const GeoMapf * a, const GeoMapf * b, float bv, int k)
{
    if(a == nullptr)
    {
        ScriptSetException("No map");
        return nullptr;
    }
    if(b != nullptr && (b->nrRows() != a->nrRows() || b->nrCols() != a->nrCols()))
    {
        ScriptSetException("The maps differ in size");
        return nullptr;
    }
    GeoMapf * m = a->GetCopy();
    for(int r = 0; r < a->nrRows(); r++)
    {
        for(int c = 0; c < a->nrCols(); c++)
        {
            float x = a->data[r][c];
            float y = b? b->data[r][c] : bv;
            if(pcr::isMV(x) || pcr::isMV(y))
            {
                pcr::setMV(m->data[r][c]);
                continue;
            }
            bool v = false;
            switch(k)
            {
                case 0: v = x < y; break;
                case 1: v = x <= y; break;
                case 2: v = x > y; break;
                case 3: v = x >= y; break;
                case 4: v = x == y; break;
                case 5: v = x != y; break;
            }
            m->data[r][c] = v? 1.0f : 0.0f;
        }
    }
    return m;
}
inline GeoMapf * Lt(const GeoMapf & a, const GeoMapf & b) { return Compare2(&a,&b,0,0); }
inline GeoMapf * Le(const GeoMapf & a, const GeoMapf & b) { return Compare2(&a,&b,0,1); }
inline GeoMapf * Gt(const GeoMapf & a, const GeoMapf & b) { return Compare2(&a,&b,0,2); }
inline GeoMapf * Ge(const GeoMapf & a, const GeoMapf & b) { return Compare2(&a,&b,0,3); }
inline GeoMapf * Eq(const GeoMapf & a, const GeoMapf & b) { return Compare2(&a,&b,0,4); }
inline GeoMapf * Ne(const GeoMapf & a, const GeoMapf & b) { return Compare2(&a,&b,0,5); }
inline GeoMapf * LtV(const GeoMapf & a, double b) { return Compare2(&a,nullptr,(float)(b),0); }
inline GeoMapf * LeV(const GeoMapf & a, double b) { return Compare2(&a,nullptr,(float)(b),1); }
inline GeoMapf * GtV(const GeoMapf & a, double b) { return Compare2(&a,nullptr,(float)(b),2); }
inline GeoMapf * GeV(const GeoMapf & a, double b) { return Compare2(&a,nullptr,(float)(b),3); }
inline GeoMapf * EqV(const GeoMapf & a, double b) { return Compare2(&a,nullptr,(float)(b),4); }
inline GeoMapf * NeV(const GeoMapf & a, double b) { return Compare2(&a,nullptr,(float)(b),5); }

inline GeoMapf * Not(const GeoMapf & a)
{
    GeoMapf * m = a.GetCopy();
    for(int r = 0; r < a.nrRows(); r++)
    {
        for(int c = 0; c < a.nrCols(); c++)
        {
            if(!pcr::isMV(a.data[r][c])) m->data[r][c] = a.data[r][c] == 0.0f? 1.0f : 0.0f;
        }
    }
    return m;
}

// where the condition is not 0 the first, else the second (maps or numbers)
inline GeoMapf * WhereImpl(const GeoMapf & cond, const GeoMapf * a, float av, const GeoMapf * b, float bv)
{
    for(const GeoMapf * x : {a,b})
    {
        if(x != nullptr && (x->nrRows() != cond.nrRows() || x->nrCols() != cond.nrCols()))
        {
            ScriptSetException("Where: the maps differ in size");
            return cond.GetCopy();
        }
    }
    GeoMapf * m = cond.GetCopy();
    for(int r = 0; r < cond.nrRows(); r++)
    {
        for(int c = 0; c < cond.nrCols(); c++)
        {
            float k = cond.data[r][c];
            if(pcr::isMV(k)) continue;
            m->data[r][c] = k != 0.0f? (a? a->data[r][c] : av) : (b? b->data[r][c] : bv);
        }
    }
    return m;
}
inline GeoMapf * WhereMM(const GeoMapf & c, const GeoMapf & a, const GeoMapf & b) { return WhereImpl(c,&a,0,&b,0); }
inline GeoMapf * WhereMV(const GeoMapf & c, const GeoMapf & a, double b) { return WhereImpl(c,&a,0,nullptr,(float)(b)); }
inline GeoMapf * WhereVM(const GeoMapf & c, double a, const GeoMapf & b) { return WhereImpl(c,nullptr,(float)(a),&b,0); }
inline GeoMapf * WhereVV(const GeoMapf & c, double a, double b) { return WhereImpl(c,nullptr,(float)(a),nullptr,(float)(b)); }

// --- Kernel -------------------------------------------------------------------------------------------------------------

inline FHKernelResult KernelRun(const std::string & code, const CScriptArray * maps, const std::string & names, const std::string & options)
{
    std::vector<const GeoMapf *> m;
    if(maps)
    {
        for(asUINT i = 0; i < maps->GetSize(); i++) m.push_back(*(const GeoMapf * const *)(maps->At(i)));
    }
    FHKernelResult r = FHRunKernel(code,m,SplitList(names),Options(options),[](){ return StopRequested(); });
    if(!r.warning.empty())
    {
        static std::atomic<bool> warned{false};
        if(!warned.exchange(true)) AS_PRINT_STRING("Warning: " + r.warning);
    }
    return r;
}

inline GeoMapf * Kernel(const std::string & code, const CScriptArray * maps, const std::string & names, const std::string & options)
{
    FHKernelResult r = KernelRun(code,maps,names,options);
    if(!r.error.empty() || r.maps.empty())
    {
        ScriptSetException(r.error.empty()? std::string("The kernel made no map") : r.error);
        for(GeoMapf * x : r.maps) delete x;
        return nullptr;
    }
    //(out, else the map of the last statement)
    size_t pick = r.maps.size() - 1;
    for(size_t i = 0; i < r.names.size(); i++) if(r.names[i] == r.last) pick = i;
    for(size_t i = 0; i < r.names.size(); i++) if(r.names[i] == "out") pick = i;
    GeoMapf * out = r.maps[pick];
    for(size_t i = 0; i < r.maps.size(); i++) if(i != pick) delete r.maps[i];
    return out;
}

inline CScriptArray * KernelMaps(const std::string & code, const CScriptArray * maps, const std::string & names, const std::string & options)
{
    FHKernelResult r = KernelRun(code,maps,names,options);
    if(!r.error.empty())
    {
        ScriptSetException(r.error);
        return MapArray({});
    }
    //(the array holds a reference of every map)
    for(GeoMapf * m : r.maps) ObjectAddRef(m);
    return MapArray(r.maps);
}

inline std::string KernelDevice()
{
    return FHKernelDevice();
}

// --- MapStream: blocks of rasters of any size (see fhstream.h) -------------------------------------------------------

// the stream options from name=value options
inline bool StreamOptions(const std::map<std::string,std::string> & o, fhstream::Options & s, std::string & err)
{
    return fhstream::ParseOptions(o,s,err);
}

// a C++ function on blocks of rasters of any size, written into one GeoTIFF/COG (options: block, overlap (cells or
// n%), blend=none|linear|smooth, threads, cog, compress, resampling); f gets the blocks of the inputs (with the
// overlap) and returns a map of the same size
inline bool BlockProcess(const std::vector<std::string> & files, const std::string & output, const std::map<std::string,std::string> & o,
                         const std::function<GeoMapf *(const std::vector<GeoMapf *> &)> & f, std::string & err, const std::function<bool(double)> & progress = nullptr)
{
    fhstream::Options so;
    if(!StreamOptions(o,so,err)) return false;
    fhstream::Result res;
    auto row = fhstream::ParallelBlocks([&f](fhstream::Block & b, std::string & e) -> bool
    {
        GeoMapf * m = f(b.in);
        if(m == nullptr) { e = "A block could not be computed"; return false; }
        b.out.push_back(m);
        return true;
    },so.threads);
    auto prog = [&progress](double d) -> bool { if(StopRequested()) return false; return progress? progress(d) : true; };
    return fhstream::Run(files,output,{"result"},so,row,res,err,prog);
}

// a script function on the blocks of a stream: mode 0: Map@ f(Map@), 1: Map@ f(array<Map@>@), 2: array<Map@>@ f(array<Map@>@)
inline fhstream::RowFunction ScriptBlocks(asIScriptFunction * fn, int mode, int threads)
{
    return [fn, mode, threads](std::vector<fhstream::Block> & blocks, std::string & err) -> bool
    {
        asIScriptEngine * eng = fn->GetEngine();
        asITypeInfo * mapsti = eng->GetTypeInfoByDecl("array<Map@>");
        size_t n = blocks.size();
        //(the script holds references to the inputs: they are released after the calls, not deleted by the stream)
        std::vector<std::vector<GeoMapf *>> held(n);
        std::vector<CScriptArray *> arrays(n,nullptr);
        for(size_t i = 0; i < n; i++)
        {
            held[i] = blocks[i].in;
            blocks[i].in.clear();
            for(GeoMapf * m : held[i]) ObjectAddRef(m);
        }
        std::atomic<bool> bad{false};
        std::mutex em;
        std::string e2;
        bool ok = Run(fn,(int)(n),threads,
                      [&](asIScriptContext * c, int i)
                      {
                          if(mode == 0) { c->SetArgObject(0,held[(size_t)(i)][0]); return; }
                          CScriptArray * a = CScriptArray::Create(mapsti,(asUINT)(held[(size_t)(i)].size()));
                          for(size_t k = 0; k < held[(size_t)(i)].size(); k++) { ObjectAddRef(held[(size_t)(i)][k]); *(GeoMapf **)(a->At((asUINT)(k))) = held[(size_t)(i)][k]; }
                          arrays[(size_t)(i)] = a;
                          c->SetArgObject(0,a);
                      },
                      [&](asIScriptContext * c, int i)
                      {
                          fhstream::Block & b = blocks[(size_t)(i)];
                          if(mode == 2)
                          {
                              CScriptArray * a = (CScriptArray *)(c->GetReturnObject());
                              if(a == nullptr) { std::lock_guard<std::mutex> lock(em); bad = true; if(e2.empty()) e2 = "The function returned no maps"; return; }
                              for(asUINT k = 0; k < a->GetSize(); k++)
                              {
                                  GeoMapf * m = *(GeoMapf **)(a->At(k));
                                  b.out.push_back(m == nullptr? nullptr : m->GetCopy());
                              }
                          }else
                          {
                              GeoMapf * m = (GeoMapf *)(c->GetReturnObject());
                              b.out.push_back(m == nullptr? nullptr : m->GetCopy());
                          }
                      },err,"MapStream (blocks)");
        for(size_t i = 0; i < n; i++)
        {
            if(arrays[i]) arrays[i]->Release();
            for(GeoMapf * m : held[i]) ObjectRelease(m);
        }
        if(bad) { err = e2; return false; }
        return ok;
    };
}

inline std::string StreamRun(asIScriptFunction * fn, int mode, const std::string & inputs, const std::string & output, const std::string & options_text)
{
    std::map<std::string,std::string> o = Options(options_text);
    fhstream::Options so;
    std::string err;
    std::vector<std::string> files = SplitList(inputs,';');
    if(files.empty() || output.empty()) err = "give the input file(s) and an output file";
    if(err.empty()) StreamOptions(o,so,err);
    std::vector<std::string> names;
    if(o.count("names")) names = SplitList(o["names"],',');
    else if(mode != 2) names = {"result"};
    std::string fname = mode == 0? "MapStream" : (mode == 1? "MapStreamMulti" : "MapStreamBands");
    fhstream::Result res;
    if(err.empty())
    {
        auto check = [&](const std::vector<fhstream::Band> & b)
        {
            if(mode == 0 && b.size() != 1) AS_PRINT_STRING(fname + ": " + std::to_string(b.size()) + " bands, the function gets the first (MapStreamMulti or MapStreamBands give all)");
        };
        auto prog = [](double) -> bool { return !StopRequested(); };
        fhstream::Run(files,output,names,so,ScriptBlocks(fn,mode,so.threads > 0? so.threads : Threads(o,0)),res,err,prog,check);
    }
    if(fn) fn->Release();
    if(!err.empty())
    {
        ScriptSetException(fname + ": " + err);
        return "";
    }
    std::string list;
    for(const std::string & f : res.files) list += (list.empty()? "" : ";") + f;
    AS_PRINT_STRING(fname + ": " + std::to_string(res.blocks) + " blocks (overlap " + std::to_string(res.overlap) + " cells, blend " + so.blend + ") written to " + list);
    return list;
}

inline std::string MapStream(asIScriptFunction * fn, const std::string & input, const std::string & output, const std::string & options)
{
    return StreamRun(fn,0,input,output,options);
}
inline std::string MapStreamMulti(asIScriptFunction * fn, const std::string & inputs, const std::string & output, const std::string & options)
{
    return StreamRun(fn,1,inputs,output,options);
}
inline std::string MapStreamBands(asIScriptFunction * fn, const std::string & inputs, const std::string & output, const std::string & options)
{
    return StreamRun(fn,2,inputs,output,options);
}

// a tool on blocks: map parameters given as files (map=s2.tif:8) are streamed, the other arguments are passed as they
// are; the map outputs of the tool become the bands (or files) of the output. overlap=auto: how far the tool looks;
// tools that depend on the whole map only run with approximate=true (then results near the edges of blocks differ)
inline std::string ToolStream(const std::string & id, const std::string & args, const std::string & output, const std::string & options_text)
{
    const ToolInfo * t = GetToolRegistry().Find(id);
    if(t == nullptr) { ScriptSetException("ToolStream: no tool " + id); return ""; }
    std::map<std::string,std::string> o = Options(options_text);
    fhstream::Options so;
    so.threads = 1;   //(a tool uses all cores itself; threads=N runs N blocks at the same time)
    std::string err;
    if(!StreamOptions(o,so,err)) { ScriptSetException("ToolStream: " + err); return ""; }
    if(!o.count("overlap")) so.overlap = "auto";
    bool approximate = o.count("approximate") && (o["approximate"] == "true" || o["approximate"] == "1" || o["approximate"] == "yes");
    if(fhstream::ToolIsGlobal(t->id,t->category))
    {
        std::string warn = id + " depends on the whole map: streamed in blocks, its results near the edges of the blocks differ from a run on the whole map.";
        if(!approximate) { ScriptSetException("ToolStream: " + warn + " Run it on the whole map, or add approximate=true (best with a large overlap and blend=smooth) to accept that."); return ""; }
        AS_PRINT_STRING("Warning: " + warn);
    }
    //the map parameters that are streamed (files), the other arguments
    ToolArgs base;
    ScriptParseToolArgs(args,base);
    std::vector<std::string> pnames, files;
    for(const ToolParam & p : t->params)
    {
        if(p.type != ParamType::Data || p.data_type != "Map" || !base.Has(p.name)) continue;
        std::string v = base.GetText(p.name,"");
        std::string file, bl;
        fhstream::SplitBands(v,file,bl);
        if(!std::filesystem::exists(file)) { ScriptSetException("ToolStream: " + p.name + "=" + v + " is not a file (streaming reads maps from files)"); return ""; }
        if(bl.find(',') != std::string::npos || bl.find('*') != std::string::npos) { ScriptSetException("ToolStream: " + p.name + " takes one band (file:band)"); return ""; }
        pnames.push_back(p.name);
        files.push_back(v);
        base.Remove(p.name);
    }
    if(files.empty()) { ScriptSetException("ToolStream: give at least one map parameter as a file, for example map=dem.tif"); return ""; }
    if(so.overlap == "auto")
    {
        ToolArgs a = base;
        t->ApplyDefaults(a);
        int h = fhstream::ToolHalo(t->id,[&a](const char * k, double d){ return a.GetNumber(k,d); },fhstream::FirstCellSize(files));
        if(h < 0)
        {
            if(!approximate) { ScriptSetException("ToolStream: how far " + id + " looks around a cell is not known; give overlap= (cells or n%)"); return ""; }
            h = (int)(std::ceil(0.1 * so.block));
        }
        so.overlap = std::to_string(h);
    }
    std::vector<std::string> names;
    if(o.count("names")) names = SplitList(o["names"],',');
    std::mutex logm;
    auto row = fhstream::ParallelBlocks([t, base, pnames](fhstream::Block & b, std::string & e) -> bool
    {
        ToolContext ctx;
        ctx.args = base;
        ctx.add_to_catalog = false;
        for(size_t i = 0; i < pnames.size() && i < b.in.size(); i++) ctx.args.Set(pnames[i],std::any(b.in[i]));
        t->ApplyDefaults(ctx.args);
        bool ok = false;
        try { ok = t->Run(ctx); } catch(...) { ok = false; }
        if(!ok) { e = t->id + ": " + (ctx.error.empty()? std::string("failed") : ctx.error); return false; }
        for(auto & item : ctx.Outputs()) if(GeoMapf * m = item->As<GeoMapf>()) b.out.push_back(m->GetCopy());
        return true;
    },so.threads);
    fhstream::Result res;
    auto prog = [](double) -> bool { return !StopRequested(); };
    if(names.empty())
    {
        for(const ToolOutputInfo & oi : t->outputs) if(oi.data_type == "Map") names.push_back(oi.name);
    }
    if(!fhstream::Run(files,output,{},so,row,res,err,prog)) { ScriptSetException("ToolStream: " + err); return ""; }
    //(the names of the bands: the outputs of the tool, in their order)
    if(so.outputs.empty() && !res.files.empty())
    {
        GDALDataset * d = (GDALDataset *)(GDALOpen(res.files[0].c_str(),GA_Update));
        if(d) { for(int b = 1; b <= d->GetRasterCount() && b <= (int)(names.size()); b++) d->GetRasterBand(b)->SetDescription(names[(size_t)(b - 1)].c_str()); GDALClose(d); }
    }
    std::string list;
    for(const std::string & f : res.files) list += (list.empty()? "" : ";") + f;
    AS_PRINT_STRING("ToolStream " + id + ": " + std::to_string(res.blocks) + " blocks (overlap " + std::to_string(res.overlap) + " cells, blend " + so.blend + ") written to " + list);
    return list;
}

// a kernel (cell by cell expressions, see Kernel) on blocks: inputs as name=file:band;...; results: the maps named in
// results= (default: out, else the last assigned map); overlap=auto from the neighbours the code uses (name[dx,dy])
inline std::string KernelStream(const std::string & code, const std::string & inputs, const std::string & output, const std::string & options_text)
{
    std::map<std::string,std::string> o = Options(options_text);
    fhstream::Options so;
    so.threads = 1;   //(one kernel at a time: it uses the GPU or all cores)
    std::string err;
    if(!StreamOptions(o,so,err)) { ScriptSetException("KernelStream: " + err); return ""; }
    if(!o.count("overlap")) so.overlap = "auto";
    if(so.overlap == "auto") so.overlap = std::to_string(fhstream::KernelHalo(code));
    std::vector<std::string> vnames, files;
    for(const std::string & part : SplitList(inputs,';'))
    {
        size_t eq = part.find('=');
        if(eq == std::string::npos) { vnames.push_back(std::string(1,(char)('a' + vnames.size()))); files.push_back(Trim(part)); }
        else { vnames.push_back(Trim(part.substr(0,eq))); files.push_back(Trim(part.substr(eq + 1))); }
    }
    if(files.empty()) { ScriptSetException("KernelStream: give the inputs, for example a=s2.tif:8; b=s2.tif:4"); return ""; }
    std::vector<std::string> results = o.count("results")? SplitList(o["results"],',') : std::vector<std::string>{};
    //(the options of the kernel: without those of the stream)
    std::map<std::string,std::string> ko;
    static const std::set<std::string> streamkeys = {"block","overlap","blend","threads","cog","compress","resampling","out","outputs","results","names"};
    for(auto & kv : o) if(!streamkeys.count(kv.first)) ko[kv.first] = kv.second;
    std::vector<std::string> outnames;
    std::mutex nm;
    auto row = fhstream::ParallelBlocks([&](fhstream::Block & b, std::string & e) -> bool
    {
        std::vector<const GeoMapf *> m(b.in.begin(),b.in.end());
        FHKernelResult r = FHRunKernel(code,m,vnames,ko,[](){ return StopRequested(); });
        if(!r.error.empty()) { for(GeoMapf * x : r.maps) delete x; e = r.error; return false; }
        std::vector<std::string> want = results;
        if(want.empty())
        {
            std::string pick = r.last;
            for(const std::string & n : r.names) if(n == "out") pick = n;
            want = {pick};
        }
        for(const std::string & w : want)
        {
            GeoMapf * found = nullptr;
            for(size_t i = 0; i < r.names.size(); i++) if(r.names[i] == w) found = r.maps[i];
            if(found == nullptr) { e = "the kernel has no result " + w; for(GeoMapf * x : r.maps) delete x; for(GeoMapf * x : b.out) delete x; b.out.clear(); return false; }
            b.out.push_back(found->GetCopy());
        }
        for(GeoMapf * x : r.maps) delete x;
        { std::lock_guard<std::mutex> lock(nm); if(outnames.empty()) outnames = want; }
        return true;
    },so.threads);
    fhstream::Result res;
    auto prog = [](double) -> bool { return !StopRequested(); };
    if(!fhstream::Run(files,output,results,so,row,res,err,prog)) { ScriptSetException("KernelStream: " + err); return ""; }
    std::string list;
    for(const std::string & f : res.files) list += (list.empty()? "" : ";") + f;
    AS_PRINT_STRING("KernelStream: " + std::to_string(res.blocks) + " blocks (overlap " + std::to_string(res.overlap) + " cells) written to " + list);
    return list;
}

// --- parameters: ranges, choices and distributions -------------------------------------------------------------------

struct Param
{
    std::string name;
    std::string kind;              // range, log, choice, normal
    double lo = 0.0, hi = 1.0;     // range and log: the bounds; normal: mean and standard deviation
    std::vector<double> choices;
    // a value from a fraction 0..1
    double FromUnit(double u) const
    {
        u = std::clamp(u,0.0,1.0);
        if(kind == "log") return std::exp(std::log(lo) + u * (std::log(hi) - std::log(lo)));
        if(kind == "choice") return choices[std::min(choices.size() - 1,(size_t)(u * (double)(choices.size())))];
        if(kind == "normal")
        {
            //(the inverse normal by bisection of the error function)
            double a = -8.0, b = 8.0;
            double t = std::clamp(u,1e-9,1.0 - 1e-9);
            for(int i = 0; i < 60; i++)
            {
                double m = 0.5 * (a + b);
                if(0.5 * std::erfc(-m / std::sqrt(2.0)) < t) a = m; else b = m;
            }
            return lo + hi * 0.5 * (a + b);
        }
        return lo + u * (hi - lo);
    }
    double ToUnit(double v) const
    {
        if(kind == "log") return (std::log(std::max(v,1e-300)) - std::log(lo)) / (std::log(hi) - std::log(lo));
        if(hi == lo) return 0.0;
        return (v - lo) / (hi - lo);
    }
};

// "a=0.1..0.5; b=1..100 log; c=10,50,100; d=normal(1,0.2)"
inline bool ParseParams(const std::string & text, std::vector<Param> & ps, std::string & err)
{
    for(const auto & part : SplitList(text,';'))
    {
        size_t eq = part.find('=');
        if(eq == std::string::npos) { err = "A parameter is name=low..high, name=a,b,c or name=normal(mean,sd): " + part; return false; }
        Param p;
        p.name = Trim(part.substr(0,eq));
        std::string v = Trim(part.substr(eq + 1));
        if(v.rfind("normal(",0) == 0)
        {
            p.kind = "normal";
            std::vector<std::string> a = SplitList(v.substr(7,v.find(')') - 7));
            if(a.size() != 2) { err = "normal(mean, standard deviation): " + part; return false; }
            p.lo = std::atof(a[0].c_str());
            p.hi = std::atof(a[1].c_str());
        }else if(v.find("..") != std::string::npos)
        {
            p.kind = "range";
            size_t d = v.find("..");
            std::string rest = v.substr(d + 2);
            if(rest.find("log") != std::string::npos) { p.kind = "log"; rest = rest.substr(0,rest.find("log")); }
            p.lo = std::atof(v.substr(0,d).c_str());
            p.hi = std::atof(Trim(rest).c_str());
            if(p.kind == "log" && (p.lo <= 0.0 || p.hi <= 0.0)) { err = "A log range must be positive: " + part; return false; }
        }else
        {
            p.kind = "choice";
            for(const std::string & c : SplitList(v)) p.choices.push_back(std::atof(c.c_str()));
            if(p.choices.empty()) { err = "No values: " + part; return false; }
        }
        ps.push_back(p);
    }
    if(ps.empty()) { err = "No parameters"; return false; }
    return true;
}

// Latin hypercube samples in the unit cube
inline std::vector<std::vector<double>> LatinHypercube(int n, int dim, std::mt19937 & rng)
{
    std::vector<std::vector<double>> s((size_t)(n),std::vector<double>((size_t)(dim)));
    std::uniform_real_distribution<double> U(0.0,1.0);
    for(int d = 0; d < dim; d++)
    {
        std::vector<int> perm((size_t)(n));
        for(int i = 0; i < n; i++) perm[(size_t)(i)] = i;
        std::shuffle(perm.begin(),perm.end(),rng);
        for(int i = 0; i < n; i++) s[(size_t)(i)][(size_t)(d)] = (perm[(size_t)(i)] + U(rng)) / n;
    }
    return s;
}

inline std::vector<double> FromUnit(const std::vector<Param> & ps, const std::vector<double> & u)
{
    std::vector<double> v(ps.size());
    for(size_t i = 0; i < ps.size(); i++) v[i] = ps[i].FromUnit(u[i]);
    return v;
}

inline std::string FormatNumber(double v)
{
    std::ostringstream o;
    o.precision(6);
    o << v;
    return o.str();
}

// --- error measures --------------------------------------------------------------------------------------------------

struct Pairs
{
    std::vector<double> o, s;
};

inline Pairs PairsOf(const GeoMapf & obs, const GeoMapf & sim)
{
    Pairs p;
    if(obs.nrRows() != sim.nrRows() || obs.nrCols() != sim.nrCols())
    {
        ScriptSetException("The maps differ in size");
        return p;
    }
    for(int r = 0; r < obs.nrRows(); r++) for(int c = 0; c < obs.nrCols(); c++)
    {
        float a = obs.data[r][c], b = sim.data[r][c];
        if(!pcr::isMV(a) && !pcr::isMV(b)) { p.o.push_back(a); p.s.push_back(b); }
    }
    return p;
}
inline Pairs PairsOf(const CScriptArray * obs, const CScriptArray * sim)
{
    Pairs p;
    if(obs == nullptr || sim == nullptr) return p;
    asUINT n = std::min(obs->GetSize(),sim->GetSize());
    for(asUINT i = 0; i < n; i++)
    {
        double a = *(const double *)(obs->At(i)), b = *(const double *)(sim->At(i));
        if(std::isfinite(a) && std::isfinite(b)) { p.o.push_back(a); p.s.push_back(b); }
    }
    return p;
}

inline double Metric(const Pairs & p, const std::string & m, double threshold)
{
    size_t n = p.o.size();
    if(n == 0) return std::numeric_limits<double>::quiet_NaN();
    double mo = 0, ms = 0;
    for(size_t i = 0; i < n; i++) { mo += p.o[i]; ms += p.s[i]; }
    mo /= n; ms /= n;
    if(m == "rmse" || m == "mse" || m == "mae" || m == "bias")
    {
        double e = 0;
        for(size_t i = 0; i < n; i++)
        {
            double d = p.s[i] - p.o[i];
            e += m == "mae"? std::fabs(d) : (m == "bias"? d : d * d);
        }
        e /= n;
        return m == "rmse"? std::sqrt(e) : e;
    }
    if(m == "nse")
    {
        double a = 0, b = 0;
        for(size_t i = 0; i < n; i++) { a += (p.s[i] - p.o[i]) * (p.s[i] - p.o[i]); b += (p.o[i] - mo) * (p.o[i] - mo); }
        return b == 0? std::numeric_limits<double>::quiet_NaN() : 1.0 - a / b;
    }
    if(m == "kge")
    {
        double so = 0, ss = 0, cov = 0;
        for(size_t i = 0; i < n; i++) { so += (p.o[i] - mo) * (p.o[i] - mo); ss += (p.s[i] - ms) * (p.s[i] - ms); cov += (p.o[i] - mo) * (p.s[i] - ms); }
        so = std::sqrt(so / n); ss = std::sqrt(ss / n); cov /= n;
        if(so == 0 || ss == 0 || mo == 0) return std::numeric_limits<double>::quiet_NaN();
        double r = cov / (so * ss), alpha = ss / so, beta = ms / mo;
        return 1.0 - std::sqrt((r - 1) * (r - 1) + (alpha - 1) * (alpha - 1) + (beta - 1) * (beta - 1));
    }
    if(m == "peak")
    {
        double po = *std::max_element(p.o.begin(),p.o.end()), ps = *std::max_element(p.s.begin(),p.s.end());
        return po == 0? std::numeric_limits<double>::quiet_NaN() : (ps - po) / po;
    }
    //(flood extents: wet where above the threshold)
    double hits = 0, miss = 0, fa = 0, cn = 0;
    for(size_t i = 0; i < n; i++)
    {
        bool wo = p.o[i] > threshold, ws = p.s[i] > threshold;
        if(wo && ws) hits++; else if(wo) miss++; else if(ws) fa++; else cn++;
    }
    if(m == "csi") return hits + miss + fa == 0? std::numeric_limits<double>::quiet_NaN() : hits / (hits + miss + fa);
    if(m == "f1") return 2 * hits + miss + fa == 0? std::numeric_limits<double>::quiet_NaN() : 2 * hits / (2 * hits + miss + fa);
    if(m == "hitrate") return hits + miss == 0? std::numeric_limits<double>::quiet_NaN() : hits / (hits + miss);
    if(m == "far") return hits + fa == 0? std::numeric_limits<double>::quiet_NaN() : fa / (hits + fa);
    if(m == "accuracy") return (hits + cn) / n;
    ScriptSetException("Unknown error measure " + m + " (rmse, mse, mae, bias, nse, kge, peak, csi, f1, hitrate, far, accuracy)");
    return std::numeric_limits<double>::quiet_NaN();
}

// measures where higher is better (minimized as their negative or 1 - value)
inline bool HigherIsBetter(const std::string & m)
{
    return m == "nse" || m == "kge" || m == "csi" || m == "f1" || m == "hitrate" || m == "accuracy";
}

inline double ErrorMaps(const GeoMapf & obs, const GeoMapf & sim, const std::string & m, double thr) { return Metric(PairsOf(obs,sim),m,thr); }
inline double ErrorSeries(const CScriptArray * obs, const CScriptArray * sim, const std::string & m) { return Metric(PairsOf(obs,sim),m,0.0); }

// --- the optimizer ---------------------------------------------------------------------------------------------------

struct OptResult
{
    std::vector<double> best_unit;
    double best = std::numeric_limits<double>::infinity();
    int evaluations = 0;
    std::vector<std::pair<std::vector<double>,double>> history;   // unit coordinates and value
    std::string error;
};

// minimizes f over the unit cube; batch: evaluates many points (in parallel); budget: the number of evaluations
inline OptResult Minimize(int dim, const std::function<bool(const std::vector<std::vector<double>> &, std::vector<double> &, std::string &)> & batch,
                          const std::map<std::string,std::string> & o, const std::function<void(const std::string &)> & log)
{
    OptResult R;
    std::string method = o.count("method")? o.at("method") : "hybrid";
    int budget = std::max(dim + 2,o.count("budget")? std::atoi(o.at("budget").c_str()) : 100 + 20 * dim);
    double sweep_frac = o.count("sweep")? std::atof(o.at("sweep").c_str()) : (method == "sweep"? 1.0 : 0.4);
    int starts = std::max(1,o.count("starts")? std::atoi(o.at("starts").c_str()) : 2);
    unsigned seed = o.count("seed")? (unsigned)(std::atoi(o.at("seed").c_str())) : 12345u;
    std::mt19937 rng(seed);
    auto eval = [&](const std::vector<std::vector<double>> & pts, std::vector<double> & vals) -> bool
    {
        std::vector<std::vector<double>> clipped = pts;
        for(auto & p : clipped) for(double & v : p) v = std::clamp(v,0.0,1.0);
        if(!batch(clipped,vals,R.error)) return false;
        for(size_t i = 0; i < clipped.size(); i++)
        {
            double v = std::isfinite(vals[i])? vals[i] : std::numeric_limits<double>::infinity();
            vals[i] = v;
            R.history.push_back({clipped[i],v});
            R.evaluations++;
            if(v < R.best) { R.best = v; R.best_unit = clipped[i]; }
        }
        return true;
    };
    auto left = [&](){ return budget - R.evaluations; };
    //1. the sweep: a Latin hypercube (or a grid when asked)
    std::vector<std::vector<double>> pts;
    if(method == "grid" || (o.count("grid") && o.at("grid") != "false"))
    {
        int per = std::max(2,(int)(std::floor(std::pow((double)(budget),1.0 / dim))));
        int total = 1;
        for(int d = 0; d < dim; d++) total *= per;
        for(int k = 0; k < total; k++)
        {
            std::vector<double> p((size_t)(dim));
            int q = k;
            for(int d = 0; d < dim; d++) { p[(size_t)(d)] = (q % per) / (double)(per - 1); q /= per; }
            pts.push_back(p);
        }
    }else
    {
        int n = method == "nelder-mead" || method == "gradient"? 1 : std::max(dim + 1,(int)(budget * sweep_frac));
        if(n == 1) pts.push_back(std::vector<double>((size_t)(dim),0.5));
        else pts = LatinHypercube(n,dim,rng);
    }
    std::vector<double> vals;
    if(!eval(pts,vals)) return R;
    if(log) log("Sweep of " + std::to_string(pts.size()) + " points: best " + FormatNumber(R.best));
    if(method == "sweep" || method == "grid" || left() <= 0) return R;
    //the starting points: the best of the sweep, apart from each other
    std::vector<size_t> order(R.history.size());
    for(size_t i = 0; i < order.size(); i++) order[i] = i;
    std::sort(order.begin(),order.end(),[&R](size_t a, size_t b){ return R.history[a].second < R.history[b].second; });
    std::vector<std::vector<double>> st;
    for(size_t i : order)
    {
        bool apart = true;
        for(const auto & s : st)
        {
            double d = 0;
            for(int k = 0; k < dim; k++) d += (s[(size_t)(k)] - R.history[i].first[(size_t)(k)]) * (s[(size_t)(k)] - R.history[i].first[(size_t)(k)]);
            if(std::sqrt(d) < 0.15) apart = false;
        }
        if(apart) st.push_back(R.history[i].first);
        if((int)(st.size()) >= starts) break;
    }
    //2. gradient descent: forward differences and a line search of a few steps, each evaluated as a batch
    if(method == "hybrid" || method == "gradient")
    {
        int share = std::max(dim + 4,(int)(left() * (method == "gradient"? 1.0 : 0.6)) / (int)(st.size()));
        for(size_t s = 0; s < st.size() && left() > dim + 3; s++)
        {
            std::vector<double> x = st[s];
            double fx = std::numeric_limits<double>::infinity();
            for(const auto & h : R.history) if(h.first == x) { fx = h.second; break; }
            double step = 0.2;
            double h = 0.01;
            int used = 0;
            while(used + dim + 4 <= share && left() >= dim + 4 && step > 1e-4)
            {
                std::vector<std::vector<double>> gp;
                for(int k = 0; k < dim; k++)
                {
                    std::vector<double> p = x;
                    p[(size_t)(k)] = x[(size_t)(k)] + h <= 1.0? x[(size_t)(k)] + h : x[(size_t)(k)] - h;
                    gp.push_back(p);
                }
                std::vector<double> gv;
                if(!eval(gp,gv)) return R;
                used += dim;
                std::vector<double> g((size_t)(dim));
                double norm = 0;
                for(int k = 0; k < dim; k++)
                {
                    double dk = gp[(size_t)(k)][(size_t)(k)] - x[(size_t)(k)];
                    g[(size_t)(k)] = std::isfinite(gv[(size_t)(k)]) && std::isfinite(fx)? (gv[(size_t)(k)] - fx) / dk : 0.0;
                    norm += g[(size_t)(k)] * g[(size_t)(k)];
                }
                norm = std::sqrt(norm);
                if(norm == 0) break;
                //(a line search of 4 steps along the gradient, as one batch)
                std::vector<std::vector<double>> lp;
                for(double f : {0.25,0.5,1.0,2.0})
                {
                    std::vector<double> p = x;
                    for(int k = 0; k < dim; k++) p[(size_t)(k)] = std::clamp(x[(size_t)(k)] - step * f * g[(size_t)(k)] / norm,0.0,1.0);
                    lp.push_back(p);
                }
                std::vector<double> lv;
                if(!eval(lp,lv)) return R;
                used += 4;
                size_t bi = (size_t)(std::min_element(lv.begin(),lv.end()) - lv.begin());
                if(lv[bi] < fx)
                {
                    x = lp[bi];
                    fx = lv[bi];
                    step *= bi == 3? 2.0 : (bi == 0? 0.5 : 1.0);
                }else
                {
                    step *= 0.25;
                    h = std::max(1e-4,h * 0.5);
                }
                if(StopRequested()) { R.error = "Stopped"; return R; }
            }
            if(log) log("Gradient descent from start " + std::to_string(s + 1) + ": " + FormatNumber(fx));
        }
    }
    //3. Nelder-Mead from the best point (the rest of the budget)
    if((method == "hybrid" || method == "nelder-mead") && left() > dim + 1)
    {
        std::vector<std::vector<double>> sx;
        sx.push_back(R.best_unit);
        double sz = method == "nelder-mead"? 0.25 : 0.05;
        for(int k = 0; k < dim; k++)
        {
            std::vector<double> p = R.best_unit;
            p[(size_t)(k)] = p[(size_t)(k)] + sz <= 1.0? p[(size_t)(k)] + sz : p[(size_t)(k)] - sz;
            sx.push_back(p);
        }
        std::vector<double> fv;
        std::vector<std::vector<double>> rest(sx.begin() + 1,sx.end());
        std::vector<double> rv;
        if(!eval(rest,rv)) return R;
        fv.push_back(R.best);
        for(double v : rv) fv.push_back(v);
        auto one = [&](const std::vector<double> & p) -> double
        {
            std::vector<double> v;
            if(!eval({p},v)) return std::numeric_limits<double>::infinity();
            return v[0];
        };
        while(left() > 0 && R.error.empty())
        {
            std::vector<size_t> idx(sx.size());
            for(size_t i = 0; i < idx.size(); i++) idx[i] = i;
            std::sort(idx.begin(),idx.end(),[&fv](size_t a, size_t b){ return fv[a] < fv[b]; });
            std::vector<std::vector<double>> s2;
            std::vector<double> f2;
            for(size_t i : idx) { s2.push_back(sx[i]); f2.push_back(fv[i]); }
            sx = s2; fv = f2;
            double spread = 0;
            for(size_t i = 1; i < sx.size(); i++) for(int k = 0; k < dim; k++) spread = std::max(spread,std::fabs(sx[i][(size_t)(k)] - sx[0][(size_t)(k)]));
            if(spread < 1e-5) break;
            std::vector<double> cen((size_t)(dim),0.0);
            for(size_t i = 0; i + 1 < sx.size(); i++) for(int k = 0; k < dim; k++) cen[(size_t)(k)] += sx[i][(size_t)(k)] / dim;
            auto along = [&](double t){ std::vector<double> p((size_t)(dim)); for(int k = 0; k < dim; k++) p[(size_t)(k)] = std::clamp(cen[(size_t)(k)] + t * (sx.back()[(size_t)(k)] - cen[(size_t)(k)]),0.0,1.0); return p; };
            std::vector<double> xr = along(-1.0);
            double fr = one(xr);
            if(fr < fv[0])
            {
                std::vector<double> xe = along(-2.0);
                double fe = left() > 0? one(xe) : std::numeric_limits<double>::infinity();
                if(fe < fr) { sx.back() = xe; fv.back() = fe; } else { sx.back() = xr; fv.back() = fr; }
            }else if(fr < fv[fv.size() - 2])
            {
                sx.back() = xr; fv.back() = fr;
            }else
            {
                std::vector<double> xc = along(0.5);
                double fc = left() > 0? one(xc) : std::numeric_limits<double>::infinity();
                if(fc < fv.back()) { sx.back() = xc; fv.back() = fc; }
                else
                {
                    for(size_t i = 1; i < sx.size() && left() > 0; i++)
                    {
                        for(int k = 0; k < dim; k++) sx[i][(size_t)(k)] = sx[0][(size_t)(k)] + 0.5 * (sx[i][(size_t)(k)] - sx[0][(size_t)(k)]);
                        fv[i] = one(sx[i]);
                    }
                }
            }
            if(StopRequested()) { R.error = "Stopped"; break; }
        }
        if(log) log("Nelder-Mead polish: " + FormatNumber(R.best));
    }
    return R;
}

inline void WriteHistory(const std::string & file, const std::vector<Param> & ps, const OptResult & R, const std::string & value_name)
{
    std::ofstream f(file);
    for(const Param & p : ps) f << p.name << ",";
    f << value_name << "\n";
    for(const auto & h : R.history)
    {
        std::vector<double> v = FromUnit(ps,h.first);
        for(double x : v) f << FormatNumber(x) << ",";
        f << FormatNumber(h.second) << "\n";
    }
}

inline CScriptArray * Calibrate(asIScriptFunction * fn, const std::string & params, const std::string & options)
{
    std::vector<Param> ps;
    std::string err;
    std::map<std::string,std::string> o = Options(options);
    if(!ParseParams(params,ps,err))
    {
        if(fn) fn->Release();
        ScriptSetException("Calibrate: " + err);
        return DoubleArray({});
    }
    int threads = Threads(o,0);
    bool maximize = o.count("maximize") && o["maximize"] != "false";
    auto batch = [&](const std::vector<std::vector<double>> & pts, std::vector<double> & vals, std::string & e) -> bool
    {
        std::vector<std::vector<double>> real;
        for(const auto & u : pts) real.push_back(FromUnit(ps,u));
        if(!EvalPoints(fn,real,threads,&vals,nullptr,e)) return false;
        if(maximize) for(double & v : vals) v = -v;
        return true;
    };
    OptResult R = Minimize((int)(ps.size()),batch,o,[](const std::string & l){ AS_PRINT_STRING("Calibrate: " + l); });
    if(fn) fn->Release();
    if(R.best_unit.empty())
    {
        ScriptSetException("Calibrate: " + (R.error.empty()? std::string("no evaluation succeeded") : R.error));
        return DoubleArray({});
    }
    std::vector<double> best = FromUnit(ps,R.best_unit);
    std::ostringstream s;
    s << "Calibrate: best after " << R.evaluations << " evaluations: ";
    for(size_t i = 0; i < ps.size(); i++) s << (i? "; " : "") << ps[i].name << "=" << FormatNumber(best[i]);
    s << " (" << (maximize? "value " : "error ") << FormatNumber(maximize? -R.best : R.best) << ")";
    AS_PRINT_STRING(s.str());
    if(o.count("history"))
    {
        if(maximize) for(auto & h : R.history) h.second = -h.second;
        WriteHistory(o["history"],ps,R,maximize? "value" : "error");
    }
    if(!R.error.empty() && R.error != "Stopped") AS_PRINT_STRING("Calibrate stopped early: " + R.error);
    return DoubleArray(best);
}

// --- ensembles -------------------------------------------------------------------------------------------------------

// statistics of maps over the members, per cell
struct CellStats
{
    int rows = 0, cols = 0;
    std::vector<double> mean, m2, mn, mx;
    std::vector<int> n;
    std::vector<double> thresholds;
    std::vector<std::vector<int>> exceed;
    bool keep = false;
    std::vector<std::vector<float>> values;     // per member (for percentiles)
    const GeoMapf * like = nullptr;

    void Add(const GeoMapf * m)
    {
        if(rows == 0)
        {
            rows = m->nrRows(); cols = m->nrCols();
            size_t c = (size_t)(rows) * (size_t)(cols);
            mean.assign(c,0); m2.assign(c,0); mn.assign(c,std::numeric_limits<double>::infinity()); mx.assign(c,-std::numeric_limits<double>::infinity()); n.assign(c,0);
            exceed.assign(thresholds.size(),std::vector<int>(c,0));
        }
        if(m->nrRows() != rows || m->nrCols() != cols) return;
        if(keep) values.emplace_back((size_t)(rows) * (size_t)(cols),std::numeric_limits<float>::quiet_NaN());
        for(int r = 0; r < rows; r++) for(int c = 0; c < cols; c++)
        {
            float v = m->data[r][c];
            if(pcr::isMV(v)) continue;
            size_t i = (size_t)(r) * (size_t)(cols) + (size_t)(c);
            n[i]++;
            double d = v - mean[i];
            mean[i] += d / n[i];
            m2[i] += d * (v - mean[i]);
            mn[i] = std::min(mn[i],(double)(v));
            mx[i] = std::max(mx[i],(double)(v));
            for(size_t t = 0; t < thresholds.size(); t++) if(v > thresholds[t]) exceed[t][i]++;
            if(keep) values.back()[i] = v;
        }
    }
    GeoMapf * Make(const std::function<double(size_t)> & f) const
    {
        GeoMapf * m = like->GetCopy();
        for(int r = 0; r < rows; r++) for(int c = 0; c < cols; c++)
        {
            size_t i = (size_t)(r) * (size_t)(cols) + (size_t)(c);
            double v = n[i] > 0? f(i) : std::numeric_limits<double>::quiet_NaN();
            if(std::isfinite(v)) m->data[r][c] = (float)(v); else pcr::setMV(m->data[r][c]);
        }
        return m;
    }
};

struct EnsembleSetup
{
    std::vector<Param> ps;
    int members = 50;
    std::vector<std::vector<double>> samples;
    std::vector<std::string> stats;
    std::vector<double> thresholds;
    std::string prefix = "Ensemble";
};

inline bool EnsembleSetupFrom(const std::string & params, int members, const std::string & options, EnsembleSetup & S, std::string & err)
{
    if(!ParseParams(params,S.ps,err)) return false;
    std::map<std::string,std::string> o = Options(options);
    S.members = std::max(2,members);
    std::mt19937 rng(o.count("seed")? (unsigned)(std::atoi(o["seed"].c_str())) : 12345u);
    for(const auto & u : LatinHypercube(S.members,(int)(S.ps.size()),rng)) S.samples.push_back(FromUnit(S.ps,u));
    S.stats = SplitList(o.count("stats")? o["stats"] : "mean,std,min,max,p10,p50,p90");
    for(const std::string & t : SplitList(o.count("exceed")? o["exceed"] : "")) S.thresholds.push_back(std::atof(t.c_str()));
    if(o.count("name")) S.prefix = o["name"];
    if(o.count("table"))
    {
        std::ofstream f(o["table"]);
        f << "member";
        for(const Param & p : S.ps) f << "," << p.name;
        f << "\n";
        for(size_t i = 0; i < S.samples.size(); i++)
        {
            f << i + 1;
            for(double v : S.samples[i]) f << "," << FormatNumber(v);
            f << "\n";
        }
    }
    return true;
}

// the statistics maps into the catalog; returns their names
inline std::vector<std::string> EnsembleFinish(const EnsembleSetup & S, std::vector<CellStats> & cs, const std::vector<std::string> & outnames)
{
    std::vector<std::string> names;
    for(size_t k = 0; k < cs.size(); k++)
    {
        CellStats & c = cs[k];
        if(c.rows == 0) continue;
        std::string base = S.prefix + " " + (k < outnames.size()? outnames[k] : "output " + std::to_string(k + 1));
        auto add = [&](const std::string & what, GeoMapf * m)
        {
            std::string nm = GetDataCatalog().UniqueName(base + " " + what);
            GetDataCatalog().Add<GeoMapf>(m,nm,"Results/Ensemble","Ensemble of " + std::to_string(S.members) + " members: " + what);
            names.push_back(nm);
        };
        for(const std::string & st : S.stats)
        {
            if(st == "mean") add("mean",c.Make([&c](size_t i){ return c.mean[i]; }));
            else if(st == "std") add("std",c.Make([&c](size_t i){ return c.n[i] > 1? std::sqrt(c.m2[i] / (c.n[i] - 1)) : 0.0; }));
            else if(st == "min") add("min",c.Make([&c](size_t i){ return c.mn[i]; }));
            else if(st == "max") add("max",c.Make([&c](size_t i){ return c.mx[i]; }));
            else if(st.size() > 1 && st[0] == 'p' && c.keep)
            {
                double q = std::atof(st.c_str() + 1) / 100.0;
                add(st,c.Make([&c,q](size_t i)
                {
                    std::vector<float> v;
                    for(const auto & mv : c.values) if(std::isfinite(mv[i])) v.push_back(mv[i]);
                    if(v.empty()) return std::numeric_limits<double>::quiet_NaN();
                    std::sort(v.begin(),v.end());
                    double pos = q * (double)(v.size() - 1);
                    size_t lo = (size_t)(std::floor(pos));
                    size_t hi = std::min(v.size() - 1,lo + 1);
                    return (double)(v[lo]) + (pos - (double)(lo)) * (double)(v[hi] - v[lo]);
                }));
            }
        }
        for(size_t t = 0; t < c.thresholds.size(); t++)
        {
            add("chance above " + FormatNumber(c.thresholds[t]),c.Make([&c,t](size_t i){ return (double)(c.exceed[t][i]) / (double)(c.n[i]); }));
        }
    }
    return names;
}

inline void StatsInit(std::vector<CellStats> & cs, size_t k, const GeoMapf * like, const EnsembleSetup & S)
{
    while(cs.size() <= k) cs.emplace_back();
    CellStats & c = cs[k];
    if(c.like != nullptr) return;
    c.like = like;
    c.thresholds = S.thresholds;
    bool wants_p = std::any_of(S.stats.begin(),S.stats.end(),[](const std::string & s){ return s.size() > 1 && s[0] == 'p'; });
    double bytes = (double)(like->nrRows()) * like->nrCols() * 4.0 * S.members;
    c.keep = wants_p && bytes < 2.0e9;
    if(wants_p && !c.keep) AS_PRINT_STRING("Ensemble: the maps are too large to keep every member, no percentiles");
}

// a tool for every member
inline CScriptArray * EnsembleTool(const std::string & tool, const std::string & args, const std::string & params, int members, const std::string & options)
{
    EnsembleSetup S;
    std::string err;
    if(!EnsembleSetupFrom(params,members,options,S,err))
    {
        ScriptSetException("Ensemble: " + err);
        return ScriptStringArray({});
    }
    const ToolInfo * t = GetToolRegistry().Find(tool);
    if(t == nullptr)
    {
        ScriptSetException("Ensemble: no tool " + tool);
        return ScriptStringArray({});
    }
    if(S.prefix == "Ensemble") S.prefix = tool;
    std::map<std::string,std::string> o = Options(options);
    int threads = Threads(o,1);
    std::vector<CellStats> cs;
    std::vector<std::string> outnames;
    std::vector<std::shared_ptr<DataItem>> keepalive;
    std::mutex sm;
    std::atomic<int> next{0}, done{0};
    std::atomic<bool> failed{false};
    auto worker = [&]()
    {
        while(!failed)
        {
            int i = next.fetch_add(1);
            if(i >= S.members) break;
            ToolContext ctx;
            ScriptParseToolArgs(args,ctx.args);
            for(size_t k = 0; k < S.ps.size(); k++) ctx.args.Set(S.ps[k].name,FormatNumber(S.samples[(size_t)(i)][k]));
            ctx.add_to_catalog = false;
            t->ApplyDefaults(ctx.args);
            if(!t->Run(ctx))
            {
                std::lock_guard<std::mutex> lock(sm);
                if(err.empty()) err = "member " + std::to_string(i + 1) + ": " + ctx.error;
                failed = true;
                break;
            }
            std::lock_guard<std::mutex> lock(sm);
            std::vector<std::shared_ptr<DataItem>> outs = ctx.Outputs();
            size_t k = 0;
            for(const auto & d : outs)
            {
                GeoMapf * m = d->As<GeoMapf>();
                if(m == nullptr) continue;
                if(outnames.size() <= k) outnames.push_back(d->Name());
                StatsInit(cs,k,m,S);
                if(cs[k].like == m) keepalive.push_back(d);
                cs[k].Add(m);
                k++;
            }
            done++;
            if(StopRequested()) { failed = true; err = "Stopped"; }
        }
    };
    std::vector<std::thread> th;
    for(int k = 0; k < std::max(1,std::min(threads,S.members)); k++) th.emplace_back(worker);
    auto last = std::chrono::steady_clock::now();
    while(done < S.members && !failed)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        if(std::chrono::duration<double>(std::chrono::steady_clock::now() - last).count() > 5.0)
        {
            last = std::chrono::steady_clock::now();
            AS_PRINT_STRING("Ensemble: " + std::to_string(done.load()) + " of " + std::to_string(S.members) + " members done");
        }
        if(next >= S.members + threads && done < S.members) break;
    }
    for(std::thread & x : th) x.join();
    if(failed)
    {
        ScriptSetException("Ensemble: " + err);
        return ScriptStringArray({});
    }
    return ScriptStringArray(EnsembleFinish(S,cs,outnames));
}

// a script function for every member (the values of the parameters in their order), returning its maps
inline CScriptArray * EnsembleRun(asIScriptFunction * fn, const std::string & params, int members, const std::string & options)
{
    EnsembleSetup S;
    std::string err;
    if(!EnsembleSetupFrom(params,members,options,S,err))
    {
        if(fn) fn->Release();
        ScriptSetException("Ensemble: " + err);
        return ScriptStringArray({});
    }
    std::map<std::string,std::string> o = Options(options);
    int threads = Threads(o,0);
    std::vector<CellStats> cs;
    std::vector<GeoMapf *> likes;
    //(in batches, so the maps of all members are not in memory at once)
    int bs = std::max(threads,8);
    for(int b0 = 0; b0 < S.members; b0 += bs)
    {
        std::vector<std::vector<double>> pts(S.samples.begin() + b0,S.samples.begin() + std::min(S.members,b0 + bs));
        std::vector<std::vector<GeoMapf *>> maps;
        if(!EvalPoints(fn,pts,threads,nullptr,&maps,err))
        {
            for(auto & v : maps) for(GeoMapf * m : v) if(m) ObjectRelease(m);
            for(GeoMapf * m : likes) ObjectRelease(m);
            if(fn) fn->Release();
            ScriptSetException("Ensemble: " + err);
            return ScriptStringArray({});
        }
        for(auto & v : maps)
        {
            for(size_t k = 0; k < v.size(); k++)
            {
                if(v[k] == nullptr) continue;
                if(cs.size() <= k || cs[k].like == nullptr)
                {
                    ObjectAddRef(v[k]);
                    likes.push_back(v[k]);
                    StatsInit(cs,k,v[k],S);
                }
                cs[k].Add(v[k]);
            }
            for(GeoMapf * m : v) if(m) ObjectRelease(m);
        }
        AS_PRINT_STRING("Ensemble: " + std::to_string(std::min(S.members,b0 + bs)) + " of " + std::to_string(S.members) + " members done");
    }
    if(fn) fn->Release();
    std::vector<std::string> outnames;
    for(size_t k = 0; k < cs.size(); k++) outnames.push_back("output " + std::to_string(k + 1));
    if(o.count("outputs"))
    {
        std::vector<std::string> on = SplitList(o["outputs"]);
        for(size_t k = 0; k < on.size() && k < outnames.size(); k++) outnames[k] = on[k];
    }
    std::vector<std::string> names = EnsembleFinish(S,cs,outnames);
    for(GeoMapf * m : likes) ObjectRelease(m);
    return ScriptStringArray(names);
}

// --- calibration of a tool against observations (also a tool of its own, for the form) -------------------------------

inline bool CalibrateToolRun(const std::string & tool, const std::string & args, const std::string & params, const std::string & observed,
                             const std::string & output, const std::string & metric, double threshold, const std::string & options,
                             std::vector<std::string> & names, std::vector<double> & best, double & best_err, std::string & report,
                             std::string & err, ToolContext * progress)
{
    const ToolInfo * t = GetToolRegistry().Find(tool);
    if(t == nullptr) { err = "No tool " + tool; return false; }
    std::vector<Param> ps;
    if(!ParseParams(params,ps,err)) return false;
    std::shared_ptr<DataItem> obs_item = GetDataCatalog().Find(observed);
    std::unique_ptr<GeoMapf> obs_file;
    const GeoMapf * obs = obs_item? obs_item->As<GeoMapf>() : nullptr;
    if(obs == nullptr)
    {
        std::shared_ptr<DataItem> it = GetDataCatalog().Read(observed,"","");
        if(it) { obs_item = it; obs = it->As<GeoMapf>(); }
    }
    if(obs == nullptr) { err = "No observed map " + observed + " (a name of data or a file)"; return false; }
    std::map<std::string,std::string> o = Options(options);
    int threads = Threads(o,1);
    bool higher = HigherIsBetter(metric);
    auto batch = [&](const std::vector<std::vector<double>> & pts, std::vector<double> & vals, std::string & e) -> bool
    {
        vals.assign(pts.size(),std::numeric_limits<double>::infinity());
        std::atomic<size_t> next{0};
        std::mutex em;
        auto worker = [&]()
        {
            while(true)
            {
                size_t i = next.fetch_add(1);
                if(i >= pts.size()) break;
                std::vector<double> v = FromUnit(ps,pts[i]);
                ToolContext ctx;
                ScriptParseToolArgs(args,ctx.args);
                for(size_t k = 0; k < ps.size(); k++) ctx.args.Set(ps[k].name,FormatNumber(v[k]));
                ctx.add_to_catalog = false;
                t->ApplyDefaults(ctx.args);
                if(!t->Run(ctx))
                {
                    std::lock_guard<std::mutex> lock(em);
                    if(e.empty()) e = ctx.error;
                    continue;
                }
                const GeoMapf * sim = nullptr;
                for(const auto & d : ctx.Outputs())
                {
                    GeoMapf * m = d->As<GeoMapf>();
                    if(m == nullptr) continue;
                    if(sim == nullptr || (!output.empty() && d->Name().find(output) != std::string::npos)) sim = m;
                }
                if(sim == nullptr) continue;
                double m = Metric(PairsOf(*obs,*sim),metric,threshold);
                vals[i] = higher? -m : m;
            }
        };
        std::vector<std::thread> th;
        for(int k = 0; k < std::max(1,std::min(threads,(int)(pts.size()))); k++) th.emplace_back(worker);
        for(std::thread & x : th) x.join();
        if(progress && progress->Cancelled()) { e = "Cancelled"; return false; }
        bool any = std::any_of(vals.begin(),vals.end(),[](double v){ return std::isfinite(v); });
        return any || e.empty();
    };
    std::ostringstream rep;
    int budget = o.count("budget")? std::atoi(o["budget"].c_str()) : 100 + 20 * (int)(ps.size());
    OptResult R = Minimize((int)(ps.size()),[&](const std::vector<std::vector<double>> & pts, std::vector<double> & vals, std::string & e)
    {
        bool ok = batch(pts,vals,e);
        if(progress) progress->Progress(0.0,"");
        return ok;
    },o,[&](const std::string & l)
    {
        rep << l << "\n";
        if(progress) { progress->Log(l); }
    });
    (void)(budget);
    if(R.best_unit.empty()) { err = R.error.empty()? std::string("No run succeeded") : R.error; return false; }
    best = FromUnit(ps,R.best_unit);
    best_err = higher? -R.best : R.best;
    for(const Param & p : ps) names.push_back(p.name);
    rep << "Best after " << R.evaluations << " runs: ";
    for(size_t i = 0; i < ps.size(); i++) rep << (i? "; " : "") << ps[i].name << "=" << FormatNumber(best[i]);
    rep << "  (" << metric << " " << FormatNumber(best_err) << ")";
    report = rep.str();
    if(o.count("history"))
    {
        if(higher) for(auto & h : R.history) h.second = -h.second;
        WriteHistory(o["history"],ps,R,metric);
    }
    return true;
}

inline CScriptArray * CalibrateTool(const std::string & tool, const std::string & args, const std::string & params, const std::string & observed,
                                    const std::string & metric, const std::string & options)
{
    std::map<std::string,std::string> o = Options(options);
    std::vector<std::string> names;
    std::vector<double> best;
    double e = 0;
    std::string report, err;
    if(!CalibrateToolRun(tool,args,params,observed,o.count("output")? o["output"] : "",metric,o.count("threshold")? std::atof(o["threshold"].c_str()) : 0.1,
                         options,names,best,e,report,err,nullptr))
    {
        ScriptSetException("CalibrateTool: " + err);
        return DoubleArray({});
    }
    AS_PRINT_STRING(report);
    return DoubleArray(best);
}

} // namespace fhpar

// the Calibrate tool (Tools tab): a tool compared with an observed map
// (defined in fhparallel.cpp: the tools are registered in one file, not compiled in every file that includes
// this one)
void FHRegisterCalibrationTool();

inline void FHRegisterParallelScripting(asIScriptEngine * engine, const FHScriptReg & reg)
{
    using namespace fhpar;
    engine->RegisterFuncdef("string ParallelTextFunction(const string &in item)");
    engine->RegisterFuncdef("Map@ ParallelMapFunction(const string &in item)");
    engine->RegisterFuncdef("double ParallelValueFunction(int index)");
    engine->RegisterFuncdef("Map@ MapStreamFunction(Map@ block)");
    engine->RegisterFuncdef("Map@ MapStreamMultiFunction(array<Map@>@ blocks)");
    engine->RegisterFuncdef("array<Map@>@ MapStreamBandsFunction(array<Map@>@ blocks)");
    engine->RegisterFuncdef("double CalibrationFunction(const array<double> &in values)");
    engine->RegisterFuncdef("array<Map@>@ EnsembleFunction(const array<double> &in values)");
    reg("double ParseNumber(const string &in text)",FH_SCRIPT_PTR_FUNCTION(ParseNumber),"Parallel","A number from text (NaN when it is not a number); safe in functions that run in parallel (parseFloat is not: it changes the locale of the program).");
    reg("array<string>@ ParallelMap(ParallelTextFunction@ f, const array<string> &in items, int threads = 0)",FH_SCRIPT_PTR_FUNCTION(ParallelMap),"Parallel","Calls a function for every item at the same time (threads: 0 = all cores) and returns the results in the order of the items. The function may read global variables but must not change them; use ParseNumber, not parseFloat, in it.");
    reg("array<Map@>@ ParallelMaps(ParallelMapFunction@ f, const array<string> &in items, int threads = 0)",FH_SCRIPT_PTR_FUNCTION(ParallelMaps),"Parallel","As ParallelMap, for a function that returns a map per item (for example a file).");
    reg("array<double>@ ParallelValues(ParallelValueFunction@ f, int n, int threads = 0)",FH_SCRIPT_PTR_FUNCTION(ParallelValues),"Parallel","Calls a function for 0..n-1 at the same time and returns its values.");
    reg("string MapStream(MapStreamFunction@ f, const string &in input, const string &in output, const string &in options = \"\")",FH_SCRIPT_PTR_FUNCTION(MapStream),"Parallel","Runs a function on blocks of a raster of any size and writes the results into one GeoTIFF/COG; the raster is never in memory as a whole. The function gets a block (with the overlap) and must return a map of the same size. input file:2 reads band 2. options: block=1024 (cells), overlap=0 (cells around a block, or n% of the block, for neighbourhood operations), blend=none|linear|smooth (none: only the cells of the block itself, exact when the overlap is as far as the function looks; linear and smooth: overlapping results are weighted from the edge of the overlap inwards, without seams), threads=auto, cog=true, compress=DEFLATE, names=a,b (of the bands), out=a.tif;b.tif (a file per result instead of one file with a band per result).");
    reg("string MapStreamMulti(MapStreamMultiFunction@ f, const string &in inputs, const string &in output, const string &in options = \"\")",FH_SCRIPT_PTR_FUNCTION(MapStreamMulti),"Parallel","MapStream for several rasters or bands (separated by ;, file:4,8 or file:* for bands of a file): the function gets the blocks of all of them (rasters on other grids are warped to the grid of the first; resampling=bilinear).");
    reg("string MapStreamBands(MapStreamBandsFunction@ f, const string &in inputs, const string &in output, const string &in options = \"\")",FH_SCRIPT_PTR_FUNCTION(MapStreamBands),"Parallel","As MapStreamMulti, for a function that returns several maps: they become the bands of the output (names=ndvi,ndwi), or one file each (out=ndvi.tif;ndwi.tif). Returns the files written.");
    reg("string ToolStream(const string &in tool, const string &in arguments, const string &in output, const string &in options = \"\")",FH_SCRIPT_PTR_FUNCTION(ToolStream),"Parallel","Runs a tool on blocks of rasters of any size: map arguments given as files (map=s2.tif:8) are streamed, the other arguments are passed as they are; the map outputs of the tool become the bands of the output. overlap=auto (default) from how far the tool looks. Tools that depend on the whole map (flow, regions, distances) stop with a warning unless approximate=true; then use a large overlap and blend=smooth. threads=1: one block at a time (the tool uses all cores). Other options as MapStream.");
    reg("string KernelStream(const string &in code, const string &in inputs, const string &in output, const string &in options = \"\")",FH_SCRIPT_PTR_FUNCTION(KernelStream),"Parallel","A kernel (see Kernel) on blocks of rasters of any size: inputs as name=file:band separated by ; (a=s2.tif:8; b=s2.tif:4); results=out,x for several results (bands of the output); overlap=auto from the neighbours the code uses. Other options as MapStream.");
    reg("Map@+ Kernel(const string &in code, const array<Map@> &in maps, const string &in names = \"\", const string &in options = \"\")",FH_SCRIPT_PTR_FUNCTION(Kernel),"Parallel","Cell by cell expressions on the GPU (on all CPU cores when there is no GPU, with a warning): statements name = expression; the maps by their names (a, b, c, ... by default); neighbours as name[dx,dy]; comparisons, && || !, c ? a : b; functions abs sqrt exp log min max clamp if ismv fill ...; x, y, row, col, cellsize, iter. options: iterations=N, gpu=auto|on|off, other name=value constants. Returns out, or the last assigned map.");
    reg("array<Map@>@ KernelMaps(const string &in code, const array<Map@> &in maps, const string &in names = \"\", const string &in options = \"\")",FH_SCRIPT_PTR_FUNCTION(KernelMaps),"Parallel","As Kernel, returns all assigned maps (in the order of their names).");
    reg("string KernelDevice()",FH_SCRIPT_PTR_FUNCTION(KernelDevice),"Parallel","Where kernels run: GPU, or CPU with the reason.");
    reg("Map@+ Lt(const Map &in a, const Map &in b)",FH_SCRIPT_PTR_FUNCTION(Lt),"Map/Compare","1 where a < b, else 0 (missing where either is missing).");
    reg("Map@+ Le(const Map &in a, const Map &in b)",FH_SCRIPT_PTR_FUNCTION(Le),"Map/Compare","1 where a <= b, else 0.");
    reg("Map@+ Gt(const Map &in a, const Map &in b)",FH_SCRIPT_PTR_FUNCTION(Gt),"Map/Compare","1 where a > b, else 0.");
    reg("Map@+ Ge(const Map &in a, const Map &in b)",FH_SCRIPT_PTR_FUNCTION(Ge),"Map/Compare","1 where a >= b, else 0.");
    reg("Map@+ Eq(const Map &in a, const Map &in b)",FH_SCRIPT_PTR_FUNCTION(Eq),"Map/Compare","1 where a == b, else 0.");
    reg("Map@+ Ne(const Map &in a, const Map &in b)",FH_SCRIPT_PTR_FUNCTION(Ne),"Map/Compare","1 where a != b, else 0.");
    reg("Map@+ Lt(const Map &in a, double b)",FH_SCRIPT_PTR_FUNCTION(LtV),"Map/Compare","1 where a < b, else 0.");
    reg("Map@+ Le(const Map &in a, double b)",FH_SCRIPT_PTR_FUNCTION(LeV),"Map/Compare","1 where a <= b, else 0.");
    reg("Map@+ Gt(const Map &in a, double b)",FH_SCRIPT_PTR_FUNCTION(GtV),"Map/Compare","1 where a > b, else 0.");
    reg("Map@+ Ge(const Map &in a, double b)",FH_SCRIPT_PTR_FUNCTION(GeV),"Map/Compare","1 where a >= b, else 0.");
    reg("Map@+ Eq(const Map &in a, double b)",FH_SCRIPT_PTR_FUNCTION(EqV),"Map/Compare","1 where a == b, else 0.");
    reg("Map@+ Ne(const Map &in a, double b)",FH_SCRIPT_PTR_FUNCTION(NeV),"Map/Compare","1 where a != b, else 0.");
    reg("Map@+ Not(const Map &in a)",FH_SCRIPT_PTR_FUNCTION(Not),"Map/Compare","1 where a is 0, else 0.");
    reg("Map@+ Where(const Map &in condition, const Map &in a, const Map &in b)",FH_SCRIPT_PTR_FUNCTION(WhereMM),"Map/Compare","a where the condition is not 0, else b.");
    reg("Map@+ Where(const Map &in condition, const Map &in a, double b)",FH_SCRIPT_PTR_FUNCTION(WhereMV),"Map/Compare","a where the condition is not 0, else b.");
    reg("Map@+ Where(const Map &in condition, double a, const Map &in b)",FH_SCRIPT_PTR_FUNCTION(WhereVM),"Map/Compare","a where the condition is not 0, else b.");
    reg("Map@+ Where(const Map &in condition, double a, double b)",FH_SCRIPT_PTR_FUNCTION(WhereVV),"Map/Compare","a where the condition is not 0, else b.");
    reg("array<double>@ Calibrate(CalibrationFunction@ f, const string &in parameters, const string &in options = \"\")",FH_SCRIPT_PTR_FUNCTION(Calibrate),"Calibration","The parameter values that minimize the error a function returns. parameters: name=low..high (log: logarithmic), name=a,b,c, name=normal(mean,sd); options: method=hybrid|sweep|grid|gradient|nelder-mead, budget (evaluations), threads, seed, maximize=true, history=file.csv. hybrid: a Latin hypercube sweep, gradient descent from the best points, a Nelder-Mead polish; evaluations run in parallel.");
    reg("array<double>@ CalibrateTool(const string &in tool, const string &in arguments, const string &in parameters, const string &in observed, const string &in metric = \"rmse\", const string &in options = \"\")",FH_SCRIPT_PTR_FUNCTION(CalibrateTool),"Calibration","Calibrates a tool against an observed map (data or file): the error measure (rmse, mae, nse, kge, csi, f1, ...) between the observed map and an output of the tool (options output=, threshold= for extents, method, budget, threads, history).");
    reg("double ErrorOf(const Map &in observed, const Map &in simulated, const string &in metric = \"rmse\", double threshold = 0.1)",FH_SCRIPT_PTR_FUNCTION(ErrorMaps),"Calibration","An error measure between maps: rmse, mse, mae, bias, nse, kge, peak, and for extents (wet above the threshold) csi, f1, hitrate, far, accuracy.");
    reg("double ErrorOf(const array<double> &in observed, const array<double> &in simulated, const string &in metric = \"nse\")",FH_SCRIPT_PTR_FUNCTION(ErrorSeries),"Calibration","An error measure between series (hydrographs): nse, kge, rmse, mae, bias, peak.");
    reg("array<string>@ Ensemble(const string &in tool, const string &in arguments, const string &in parameters, int members = 50, const string &in options = \"\")",FH_SCRIPT_PTR_FUNCTION(EnsembleTool),"Ensembles","Runs a tool for Latin hypercube samples of parameters (name=low..high, log ranges, choices, normal(mean,sd)) and adds the statistics of its maps per cell: options stats=mean,std,min,max,p10,p50,p90, exceed=0.5,1 (the chance to exceed), threads (1 for models that are not thread safe), seed, name, table=file.csv (the samples). Returns the names of the maps.");
    reg("array<string>@ EnsembleRun(EnsembleFunction@ f, const string &in parameters, int members = 50, const string &in options = \"\")",FH_SCRIPT_PTR_FUNCTION(EnsembleRun),"Ensembles","Ensemble of a script function: it gets the values of the parameters (in their order) and returns its maps; the statistics per cell as with Ensemble (options outputs=names of the maps).");
}

#endif // FHPARALLEL_H
