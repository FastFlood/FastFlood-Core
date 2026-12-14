#ifndef FHOMP_H
#define FHOMP_H

// FH_OMP_MASKED: the block after it runs on the primary thread of the team only. "#pragma omp masked" (OpenMP 5.1)
// replaces "#pragma omp master", which newer compilers report as deprecated. A compiler that does not know "masked"
// would ignore it and run the block on every thread, so it is only used where it is known (GCC 12, Clang 14 and newer,
// or a compiler that announces OpenMP 5.1); elsewhere "master", which does the same.
#if defined(_OPENMP) && (_OPENMP >= 202011 || (defined(__clang__) && __clang_major__ >= 14) || \
    (!defined(__clang__) && defined(__GNUC__) && __GNUC__ >= 12))
#define FH_OMP_MASKED _Pragma("omp masked")
#else
#define FH_OMP_MASKED _Pragma("omp master")
#endif

// Dynamic schedules are written "schedule(monotonic:dynamic, n)" (OpenMP 4.5). OpenMP 5 makes a plain "dynamic" non-
// monotonic, and the runtime of LLVM (libomp, Clang 18 at least) then steals work between threads and can stop the
// program on small loops ("OMP: Error #13: Assertion failure at kmp_dispatch.cpp(1617)"; with 8 threads, half the
// runs of MultiphaseSuite.DispersiveWavesTravelAtTheirPhaseSpeed). GCC's runtime schedules both the same way.

#endif // FHOMP_H
