#ifndef COMMON_DEFINES_H
#define COMMON_DEFINES_H

#include <string>
//==========================================================
//              Version section
//
//This section contains macro definitions related to arch.
//==========================================================

#include "version.h"

//==========================================================
//              Architecture section
//
//This section contains macro definitions related to arch.
//==========================================================
#include <map>
#include "threading/quickpool.hpp"
inline quickpool::ThreadPool g_tpool;

inline quickpool::ThreadPool & GetTPool()
{
    return g_tpool;
}


inline static std::mutex vsimem_mutex;


#define ENV_64BIT
#define FF_OMP 1

#ifndef M_E
#define M_E	2.71828182845904523536
#endif
#ifndef M_LOG2E
#define M_LOG2E	1.44269504088896340736
#endif
#ifndef M_LOG10E
#define M_LOG10E 0.434294481903251827651
#endif
#ifndef M_LN2
#define M_LN2 0.693147180559945309417
#endif
#ifndef M_LN10
#define M_LN10 2.30258509299404568402
#endif
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
#ifndef M_PI_2
#define M_PI_2 1.57079632679489661923
#endif
#ifndef M_PI_4
#define M_PI_4 0.785398163397448309616
#endif
#ifndef M_1_PI
#define M_1_PI 0.318309886183790671538
#endif
#ifndef M_2_PI
#define M_2_PI 0.636619772367581343076
#endif
#ifndef M_2_SQRTPI
#define M_2_SQRTPI 1.12837916709551257390
#endif
#ifndef M_SQRT2
#define M_SQRT2	1.41421356237309504880
#endif
#ifndef M_SQRT1_2
#define M_SQRT1_2 0.707106781186547524401
#endif

//==========================================================
//              Build options section
//
//This section contains macro definitions aimed at
//determining which sections of code have to be compiled
//and consequences from that
//==========================================================

//flag for the main fastflood.cpp file, which we include
// (FASTFLOOD_WASM: the small module of the flood model, wasm/fastflood_wasm.cpp, without GDAL; the whole of FastHazard
// for the browser, wasm/CMakeLists.txt, sets FH_WASM_FULL and has GDAL)
#if defined(__EMSCRIPTEN__) && !defined(FH_WASM_FULL)
#define FASTFLOOD_WASM

#define FF_OMP 0
#else //we are doing webassembly

//OpenMP doesnt work in web assembly, unless manually compiled and linked (FH_WASM_FULL: the runtime of LLVM, wasm/deps)
#define FF_OMP 1
#endif

#ifndef EMSCRIPTEN_KEEPALIVE
#define EMSCRIPTEN_KEEPALIVE
#endif

//#define FF_STATIC
//Defined through CMAKE
//#define FF_HAS_VISUAL 1
//#define FF_HAS_OPENCV 1
//#define FF_HAS_SCRIPT 1
#ifndef FF_HAS_AUTH
#define FF_HAS_AUTH 1
#endif
#define FF_HAS_GDAL 1
#define FF_HAS_CURL 1
#define FF_HAS_MODEL 1
#define FF_HAS_OMP 1

#ifndef CURL_STATICLIB
#ifdef FF_STATIC
#define CURL_STATICLIB
#endif
#endif

//==========================================================
//              Platform section
//
//This section contains macro definitions aimed at
//helping with the platform detection, and dealing
//with the consequences from this
//==========================================================


//#define FF_TARGET_EMSCRIPTEN
#define FF_TARGET_WINDOWS
//#define FF_TARGET_LINUX
//#define FF_TARGET_MAC

//if we are on emscripten, fastflood must use angelscript with generic calling conventions, as
//no native stack manipulation is available
#ifdef FF_TARGET_EMSCRIPTEN
#define FF_USE_ANGELSCRIPT_GENERIC
#endif



//==========================================================
//              Warning reduction section
//
//This section contains some definitions to help reduce
//the number of warnings thrown by compilers for things we
//can not really avoid
//==========================================================


// This macro is used to avoid warnings about unused variables.
// Usually where the variables are only used in debug mode.
#define UNUSED_VAR(x) (void)(x)

#include "fferror.h"


template<typename T> inline void safe_delete(T*& a) {
  delete a;
  a = nullptr;
}

#define SAFE_DELETE(x) safe_delete(x)


//==========================================================
//              Threading
//
//Global threadpool object
//==========================================================



//==========================================================
//              Misc definition section
//
//==========================================================

template <typename T>
inline void swapf(T &x, T&y)
{
    T z = x;
    x = y;
    y=z;
}

#include "mapdefines.h"



//Manning multiplier used in the cross-section (channel/floodplain) conveyance of the rapid FastFlood model
//(the former compile-time constant MANNING_MULT_CSCPROF = 2.0; can be set at run time with -man_cscprof).
//Why 2.0: the cross-section solves use the SLOPE map, which is the SUM of the four one-sided gradients
//(|gx1|+|gx2|+|gy1|+|gy2|, about 2x to 2.8x the true bed slope), floored at 0.001, and normal depth without
//backwater. Q ~ sqrt(S)/n, so the slope alone needs n x 1.4-1.7; the rest compensates the slope floor on
//flat rivers and the missing backwater/storage. Lowering it (1.0) gives too little water compared with the
//dynamic model and the observations.
//(default 1.0 since the conveyance uses the reach slope with a minimum of 1e-5: the factor 2.0 compensated the former
//minimum slope of 1e-2, which made lowland rivers too shallow; -man_cscprof 2 gives the former behaviour of the factor)
inline float g_ff_manning_mult_cscprof = 1.0f;

#endif
