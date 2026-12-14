# Jolt Physics (https://github.com/jrouwe/JoltPhysics, MIT, LICENSE in this folder; the commit in VERSION.txt): the rigid
# bodies of the experimental multi-hazard system (experimental/, option FH_EXPERIMENTAL). Only the library folder Jolt/
# is here, built with its own Jolt/Jolt.cmake and these settings, without the samples, the compute shaders, the debug
# renderer and the profiler. Instruction sets: the baseline of the processor (SSE2 on x86-64), so the programs run on
# every computer as the rest of FastHazard (Jolt's options are public flags of its target and would reach our code).
set(PHYSICS_REPO_ROOT ${CMAKE_CURRENT_SOURCE_DIR})
foreach(_jph_off USE_SSE4_1 USE_SSE4_2 USE_AVX USE_AVX2 USE_AVX512 USE_LZCNT USE_TZCNT USE_F16C USE_FMADD
                 JPH_USE_DX12 JPH_USE_VK JPH_USE_MTL JPH_USE_WGPU JPH_USE_CPU_COMPUTE
                 DEBUG_RENDERER_IN_DEBUG_AND_RELEASE DEBUG_RENDERER_IN_DISTRIBUTION PROFILER_IN_DEBUG_AND_RELEASE PROFILER_IN_DISTRIBUTION
                 ENABLE_OBJECT_STREAM JPH_BUILD_SHARED_LIBS FLOATING_POINT_EXCEPTIONS_ENABLED USE_ASSERTS DOUBLE_PRECISION
                 CROSS_PLATFORM_DETERMINISTIC GENERATE_DEBUG_SYMBOLS JPH_USE_EXTERNAL_PROFILE)
  set(${_jph_off} OFF)
endforeach()
set(USE_VSX OFF)
include(${PHYSICS_REPO_ROOT}/Jolt/Jolt.cmake)
set_target_properties(Jolt PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_compile_features(Jolt PUBLIC cxx_std_17)
# (third-party code: its warnings are not ours to fix)
if(NOT MSVC)
  target_compile_options(Jolt PRIVATE -w)
else()
  target_compile_options(Jolt PRIVATE /w)
endif()
