#ifndef MULTITHREADINGSCRIPTING_H
#define MULTITHREADINGSCRIPTING_H

//============================================================//
//  MultiThreadingScripting.h                                 //
//                                                            //
//  AngelScript bindings for multithreaded execution.         //
//                                                            //
//  Exposed script API:                                       //
//    funcdef void ThreadFunc(uint tid);                      //
//    funcdef void LoopFunc1D(uint i);                        //
//    funcdef void LoopFunc2D(uint i, uint j);                //
//    funcdef void LoopFunc3D(uint i, uint j, uint k);        //
//                                                            //
//    RunThreaded(@ThreadFunc, nthreads);                     //
//    RunThreadedLoop(@LoopFunc1D, 0, N, nthreads);           //
//    RunThreadedLoop(@LoopFunc2D, rows, cols, nthreads);     //
//    RunThreadedLoop(@LoopFunc3D, nx, ny, nz, nthreads);     //
//============================================================//

#include "../external/angelscript/angelscript.h"
#include <vector>
#include <thread>
#include <mutex>
#include <atomic>
#include <sstream>
#include <stdexcept>
#include <cassert>
#include <cstdint>

namespace mts // private implementation details
{
//--------------------------------------------------------------------
// Helper structure to aggregate execution results
//--------------------------------------------------------------------
struct Result {
    bool        ok   = true;
    std::string msg  = "";
};

//--------------------------------------------------------------------
// Execute prepared context once and capture failure                 //
//--------------------------------------------------------------------
inline Result executeOnce(asIScriptContext *ctx)
{
    Result r;
    int ex = ctx->Execute();
    if (ex != asEXECUTION_FINISHED) {
        r.ok = false;
        if (ex == asEXECUTION_EXCEPTION)
            r.msg = ctx->GetExceptionString();
        else {
            std::ostringstream oss;
            oss << "Execution failed (code " << ex << ")";
            r.msg = oss.str();
        }
    }
    return r;
}

//--------------------------------------------------------------------
// Called by each worker thread                                      //
//--------------------------------------------------------------------
inline void workerFunc(unsigned int tid,
                       const std::vector<std::tuple<uint32_t,uint32_t,uint32_t>> &work,
                       asIScriptFunction *func,
                       std::vector<asIScriptContext*> &contexts,
                       std::mutex &errMtx,
                       std::vector<std::string> &errors,
                       std::atomic<bool> &anyErr)
{
    asIScriptContext *ctx = contexts[tid];

    for (auto [a,b,c] : work) {
        // a,b,c may be unused depending on arity
        ctx->Prepare(func);
        ctx->SetArgDWord(0, a);
        if (func->GetParamCount() > 1) ctx->SetArgDWord(1, b);
        if (func->GetParamCount() > 2) ctx->SetArgDWord(2, c);
        Result r = executeOnce(ctx);
        if (!r.ok) {
            std::lock_guard<std::mutex> lk(errMtx);
            std::ostringstream oss;
            oss << "Thread " << tid << ": " << r.msg;
            errors.push_back(oss.str());
            anyErr = true;
            break; // stop further iterations for this worker
        }
    }
}

//--------------------------------------------------------------------
// Context creation utility                                          //
//--------------------------------------------------------------------
inline void createContexts(asIScriptEngine *eng, asIScriptFunction *fn,
                           unsigned int n,
                           std::vector<asIScriptContext*> &out)
{
    out.reserve(n);
    for (unsigned int i = 0; i < n; ++i) {
        asIScriptContext *ctx = eng->CreateContext();
        if (!ctx)
            throw std::runtime_error("MultiThreadingScripting: failed to create context");
        out.push_back(ctx);
    }
}

//--------------------------------------------------------------------
// Aggregate and throw combined error                                //
//--------------------------------------------------------------------
inline void throwIfErrors(const std::vector<std::string> &errs)
{
    if (!errs.empty()) {
        std::ostringstream all;
        all << "RunThreaded encountered errors:\n";
        for (const auto &e : errs) all << "  " << e << "\n";
        throw std::runtime_error(all.str());
    }
}
} // namespace mts

//--------------------------------------------------------------------
// 1. RunThreaded – simple per‑thread callback                       //
//--------------------------------------------------------------------
inline void RunThreaded(asIScriptFunction *func, uint32_t nthreads)
{
    if (!func) throw std::runtime_error("RunThreaded: null function");
    if (nthreads == 0) return;

    asIScriptEngine *eng = func->GetEngine();

    std::vector<asIScriptContext*> ctxs;
    mts::createContexts(eng, func, nthreads, ctxs);

    // Prepare each context once with its thread id
    for (uint32_t i = 0; i < nthreads; ++i) {
        ctxs[i]->Prepare(func);
        ctxs[i]->SetArgDWord(0, i);
    }

    std::mutex              errMtx;
    std::vector<std::string> errors;
    std::atomic<bool>        anyErr{false};
    std::vector<std::thread> workers;

    for (uint32_t i = 0; i < nthreads; ++i) {
        workers.emplace_back([&, i]() {
            mts::Result r = mts::executeOnce(ctxs[i]);
            if (!r.ok) {
                std::lock_guard<std::mutex> lk(errMtx);
                std::ostringstream oss; oss << "Thread " << i << ": " << r.msg;
                errors.push_back(oss.str());
                anyErr = true;
            }
        });
    }
    for (auto &t : workers) t.join();

    for (auto *c : ctxs) c->Release();
    mts::throwIfErrors(errors);
}

//--------------------------------------------------------------------
// 2. RunThreadedLoop helpers                                        //
//--------------------------------------------------------------------

// 1D loop – [first, last) split into chunks
inline void RunThreadedLoop(asIScriptFunction *func,
                            uint32_t first,
                            uint32_t last,
                            uint32_t nthreads)
{
    if (!func) throw std::runtime_error("RunThreadedLoop1D: null function");
    if (nthreads == 0 || last <= first) return;

    asIScriptEngine *eng = func->GetEngine();
    std::vector<asIScriptContext*> ctxs;
    mts::createContexts(eng, func, nthreads, ctxs);

    uint32_t total     = last - first;
    uint32_t chunkSize = (total + nthreads - 1) / nthreads;

    std::mutex              errMtx;
    std::vector<std::string> errors;
    std::atomic<bool>        anyErr{false};
    std::vector<std::thread> workers;

    for (uint32_t tid = 0; tid < nthreads; ++tid) {
        uint32_t a = first + tid * chunkSize;
        uint32_t b = std::min(a + chunkSize, last);
        if (a >= b) break;

        // Build work items for this thread
        std::vector<std::tuple<uint32_t,uint32_t,uint32_t>> work;
        work.reserve(b - a);
        for (uint32_t i = a; i < b; ++i)
            work.emplace_back(i, 0, 0);

        workers.emplace_back([&, tid, work]() {
            mts::workerFunc(tid, work, func, ctxs, errMtx, errors, anyErr);
        });
    }

    for (auto &t : workers) t.join();
    for (auto *c : ctxs) c->Release();
    mts::throwIfErrors(errors);
}

// 2D loop – rows x cols, rows distributed among threads
inline void RunThreadedLoop2D(asIScriptFunction *func,
                            uint32_t rows,
                            uint32_t cols,
                            uint32_t nthreads)
{
    if (!func) throw std::runtime_error("RunThreadedLoop2D: null function");
    if (nthreads == 0 || rows == 0 || cols == 0) return;

    asIScriptEngine *eng = func->GetEngine();
    std::vector<asIScriptContext*> ctxs;
    mts::createContexts(eng, func, nthreads, ctxs);

    uint32_t chunkSize = (rows + nthreads - 1) / nthreads;

    std::mutex              errMtx;
    std::vector<std::string> errors;
    std::atomic<bool>        anyErr{false};
    std::vector<std::thread> workers;

    for (uint32_t tid = 0; tid < nthreads; ++tid) {
        uint32_t r0 = tid * chunkSize;
        uint32_t r1 = std::min(r0 + chunkSize, rows);
        if (r0 >= r1) break;

        std::vector<std::tuple<uint32_t,uint32_t,uint32_t>> work;
        for (uint32_t r = r0; r < r1; ++r)
            for (uint32_t c = 0; c < cols; ++c)
                work.emplace_back(r, c, 0);

        workers.emplace_back([&, tid, work]() {
            mts::workerFunc(tid, work, func, ctxs, errMtx, errors, anyErr);
        });
    }

    for (auto &t : workers) t.join();
    for (auto *c : ctxs) c->Release();
    mts::throwIfErrors(errors);
}

// 3D loop – nx x ny x nz, z‑slices distributed among threads
inline void RunThreadedLoop3D(asIScriptFunction *func,
                            uint32_t nx,
                            uint32_t ny,
                            uint32_t nz,
                            uint32_t nthreads)
{
    if (!func) throw std::runtime_error("RunThreadedLoop3D: null function");
    if (nthreads == 0 || nx == 0 || ny == 0 || nz == 0) return;

    asIScriptEngine *eng = func->GetEngine();
    std::vector<asIScriptContext*> ctxs;
    mts::createContexts(eng, func, nthreads, ctxs);

    uint32_t chunkSize = (nz + nthreads - 1) / nthreads;

    std::mutex              errMtx;
    std::vector<std::string> errors;
    std::atomic<bool>        anyErr{false};
    std::vector<std::thread> workers;

    for (uint32_t tid = 0; tid < nthreads; ++tid) {
        uint32_t z0 = tid * chunkSize;
        uint32_t z1 = std::min(z0 + chunkSize, nz);
        if (z0 >= z1) break;

        std::vector<std::tuple<uint32_t,uint32_t,uint32_t>> work;
        for (uint32_t k = z0; k < z1; ++k)
            for (uint32_t j = 0; j < ny; ++j)
                for (uint32_t i = 0; i < nx; ++i)
                    work.emplace_back(i, j, k);

        workers.emplace_back([&, tid, work]() {
            mts::workerFunc(tid, work, func, ctxs, errMtx, errors, anyErr);
        });
    }

    for (auto &t : workers) t.join();
    for (auto *c : ctxs) c->Release();
    mts::throwIfErrors(errors);
}

//--------------------------------------------------------------------
//  Registration helper                                              //
//--------------------------------------------------------------------
inline void RegisterScriptThreading(asIScriptEngine *engine)
{
    int r;
    // funcdefs
    r = engine->RegisterFuncdef("void ThreadFunc(uint)"); assert(r >= 0);
    r = engine->RegisterFuncdef("void LoopFunc1D(uint)");  assert(r >= 0);
    r = engine->RegisterFuncdef("void LoopFunc2D(uint,uint)"); assert(r >= 0);
    r = engine->RegisterFuncdef("void LoopFunc3D(uint,uint,uint)"); assert(r >= 0);

    // simple threaded call
    r = engine->RegisterGlobalFunction("void RunThreaded(ThreadFunc@, uint)",
                                       asFUNCTION(RunThreaded), asCALL_CDECL); assert(r >= 0);

    // 1D loop
    r = engine->RegisterGlobalFunction("void RunThreadedLoop(LoopFunc1D@, uint, uint, uint)",
                                       asFUNCTIONPR(RunThreadedLoop,(asIScriptFunction*,uint32_t,uint32_t,uint32_t),void),
                                       asCALL_CDECL); assert(r >= 0);
    // 2D loop
    r = engine->RegisterGlobalFunction("void RunThreadedLoop(LoopFunc2D@, uint, uint, uint)",
                                       asFUNCTIONPR(RunThreadedLoop2D,(asIScriptFunction*,uint32_t,uint32_t,uint32_t),void),
                                       asCALL_CDECL); assert(r >= 0);
    // 3D loop
    r = engine->RegisterGlobalFunction("void RunThreadedLoop(LoopFunc3D@, uint, uint, uint, uint)",
                                       asFUNCTIONPR(RunThreadedLoop3D,(asIScriptFunction*,uint32_t,uint32_t,uint32_t,uint32_t),void),
                                       asCALL_CDECL); assert(r >= 0);
}

#endif // MULTITHREADINGSCRIPTING_H

