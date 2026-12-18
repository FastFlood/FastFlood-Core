cmake_minimum_required(VERSION 3.21)          # 3.21 → first to ship module-preview + good WIN32 fixes
cmake_policy(SET CMP0091 NEW)                 # honour CMAKE_<LANG>_FLAGS_<CONFIG>

# ------------------------------------------------------------------------------
# Project + version
# ------------------------------------------------------------------------------
include(cmake/Version.cmake)                  # sets FASTHAZARD_VERSION_*
project(FastHazard
        VERSION ${FASTHAZARD_VERSION}
        LANGUAGES C CXX ASM)
# The same numbers on every platform: no contraction of a * b + c into a fused multiply-add (one rounding instead of
# two). Clang does that by default on ARM64 (Apple Silicon), GCC wherever the CPU has FMA (-march=native); MSVC and
# x86-64 builds without FMA never do. The models and the tests (e.g. test_spline.cc, to the last bit) rely on it.
add_compile_options("$<$<COMPILE_LANG_AND_ID:CXX,GNU,Clang,AppleClang>:-ffp-contract=off>"
                    "$<$<COMPILE_LANG_AND_ID:C,GNU,Clang,AppleClang>:-ffp-contract=off>")

# The oldest compilers the code is built and tested with (.github/workflows/build.yml: GCC 12 on Ubuntu 22.04, Clang 18
# on Ubuntu 24.04, the Apple Clang of macOS): an older one fails somewhere in C++20, with errors that do not say why.
# (Emscripten: its own versions, cmake/Emscripten.cmake)
if(NOT EMSCRIPTEN)
  set(_fh_min_GNU 12)
  set(_fh_min_Clang 18)
  set(_fh_min_AppleClang 15)
  set(_fh_min "${_fh_min_${CMAKE_CXX_COMPILER_ID}}")
  if(_fh_min AND CMAKE_CXX_COMPILER_VERSION VERSION_LESS _fh_min)
    message(FATAL_ERROR "${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION} is too old for FastHazard: "
            "${_fh_min} or newer is needed (C++20)")
  endif()
endif()

# WebAssembly (emcmake cmake ...): the libraries of build/wasm-deps, max compatibility, threads; wasm/README.md
if(EMSCRIPTEN)
  include(cmake/Emscripten.cmake)
endif()

# (macOS: nanogui's platform code is Objective-C++, external/CMakeLists.txt)
if(APPLE)
  enable_language(OBJCXX)
  # (CMake repeats static libraries on the link line so that their mutual references resolve; the linker of Xcode 15
  # and later warns about every repeat, which is expected here)
  include(CheckLinkerFlag)
  check_linker_flag(CXX "LINKER:-no_warn_duplicate_libraries" FH_LD_NO_WARN_DUPLICATE_LIBS)
  if(FH_LD_NO_WARN_DUPLICATE_LIBS)
    add_link_options("LINKER:-no_warn_duplicate_libraries")
  endif()
endif()


# ------------------------------------------------------------------------------
# Helper functions
# ------------------------------------------------------------------------------

function(print_target_contents tgt)
    if(NOT TARGET ${tgt})
        message(STATUS "Target '${tgt}' does not exist yet")
        return()
    endif()

    get_target_property(libs  ${tgt} INTERFACE_LINK_LIBRARIES)
    get_target_property(opts  ${tgt} INTERFACE_LINK_OPTIONS)
    # (a property that is not set reads as <name>-NOTFOUND: nothing to show)
    if(NOT libs)
        set(libs "")
    endif()
    if(NOT opts)
        set(opts "(none)")
    endif()

    message(STATUS "── ${tgt} · INTERFACE_LINK_LIBRARIES")
    foreach(L IN LISTS libs)
        message(STATUS "   ${L}")
    endforeach()

    message(STATUS "── ${tgt} · INTERFACE_LINK_OPTIONS")
    foreach(O IN LISTS opts)
        message(STATUS "   ${O}")
    endforeach()
endfunction()


# ------------------------------------------------------------------------------
# User-facing options
# ------------------------------------------------------------------------------
# The private part of the official builds: the repository FastFlood-Core-Private (the salt of the data tokens,
# installers, branding) with the bundled prebuilt libraries in its folder external/. FastFlood-Core builds without it
# (a community build, with the libraries of the system). Its folder private/ is found, in this order:
#   -DFH_PRIVATE_DIR=<folder>                    given on the command line (empty with FH_FORCE_COMMUNITY_BUILD)
#   the environment variable FH_PRIVATE_DIR
#   <this tree>/private                          a checkout or link inside this tree (ignored by git)
#   <this tree>/../private                       this tree is the submodule core/ of FastFlood-Core-Private
#   <this tree>/../FastFlood-Core-Private/private  the two repositories side by side
option(FH_FORCE_COMMUNITY_BUILD "A community build even when FastFlood-Core-Private is found" OFF)
if(NOT FH_FORCE_COMMUNITY_BUILD AND NOT FH_PRIVATE_DIR)
  foreach(_fh_c "$ENV{FH_PRIVATE_DIR}" "${CMAKE_SOURCE_DIR}/private" "${CMAKE_SOURCE_DIR}/../private"
                "${CMAKE_SOURCE_DIR}/../FastFlood-Core-Private/private")
    if(_fh_c AND EXISTS "${_fh_c}/private.cmake")
      get_filename_component(_fh_c "${_fh_c}" REALPATH)
      set(FH_PRIVATE_DIR "${_fh_c}" CACHE PATH "The folder private/ of FastFlood-Core-Private (empty: a community build)" FORCE)
      break()
    endif()
  endforeach()
endif()
if(FH_FORCE_COMMUNITY_BUILD)
  set(FH_PRIVATE_DIR "" CACHE PATH "The folder private/ of FastFlood-Core-Private (empty: a community build)" FORCE)
endif()
set(FH_PRIVATE_DIR "${FH_PRIVATE_DIR}" CACHE PATH "The folder private/ of FastFlood-Core-Private (empty: a community build)")
if(FH_PRIVATE_DIR AND NOT EXISTS "${FH_PRIVATE_DIR}/private.cmake")
  message(FATAL_ERROR "FH_PRIVATE_DIR=${FH_PRIVATE_DIR} has no private.cmake: give the folder private/ of FastFlood-Core-Private, or configure with -DFH_FORCE_COMMUNITY_BUILD=ON")
endif()

# The bundled prebuilt libraries (static GDAL, PROJ, curl, OpenSSL, OpenCV ... for self-contained programs) are not
# part of FastFlood-Core: they are in FastFlood-Core-Private/external (lib: Windows, lib_linux_x86: Linux, include,
# dist: the PROJ and country data that go with them), or in a folder given with -DFH_BUNDLED_DIR.
if(NOT FH_BUNDLED_DIR AND FH_PRIVATE_DIR AND EXISTS "${FH_PRIVATE_DIR}/../external/include")
  get_filename_component(_fh_b "${FH_PRIVATE_DIR}/../external" REALPATH)
  set(FH_BUNDLED_DIR "${_fh_b}" CACHE PATH "The bundled prebuilt libraries (FastFlood-Core-Private/external)" FORCE)
endif()
set(FH_BUNDLED_DIR "${FH_BUNDLED_DIR}" CACHE PATH "The bundled prebuilt libraries (FastFlood-Core-Private/external)")
if(WIN32)
  set(_fh_bundled_libdir "${FH_BUNDLED_DIR}/lib")
else()
  set(_fh_bundled_libdir "${FH_BUNDLED_DIR}/lib_linux_x86")
endif()

# the libraries: the bundled prebuilt ones (cmake/BuiltinDeps.cmake; the default on Windows when they are there) or
# the libraries of the system, found with find_package (package manager, MSYS2, vcpkg, Homebrew, conda; the default
# otherwise). Either works on every platform where the bundled ones exist: -DUSE_BUILTIN_EXTERNAL_BINS=ON or OFF.
if(WIN32 AND FH_BUNDLED_DIR AND EXISTS "${_fh_bundled_libdir}")
  set(_fh_bundled_default ON)
else()
  set(_fh_bundled_default OFF)
endif()
option(USE_BUILTIN_EXTERNAL_BINS
       "Link the bundled prebuilt libraries of FastFlood-Core-Private/external (ON, the default on Windows when they are found) or the libraries of the system with find_package (OFF)"
       ${_fh_bundled_default})
if(USE_BUILTIN_EXTERNAL_BINS AND NOT (FH_BUNDLED_DIR AND EXISTS "${_fh_bundled_libdir}" AND EXISTS "${FH_BUNDLED_DIR}/include"))
  message(FATAL_ERROR "USE_BUILTIN_EXTERNAL_BINS=ON needs the bundled libraries of FastFlood-Core-Private (${_fh_bundled_libdir} and ${FH_BUNDLED_DIR}/include; now FH_BUNDLED_DIR='${FH_BUNDLED_DIR}'). "
                      "Check out FastFlood-Core-Private next to this tree (or set -DFH_BUNDLED_DIR), or configure with -DUSE_BUILTIN_EXTERNAL_BINS=OFF for the libraries of the system.")
endif()
option(ENABLE_INSTALLER "Generate a platform installer with CPack" ON)

set(FF_HAS_VISUAL         ON  CACHE BOOL "Build visualisation back-end")
set(FF_HAS_SCRIPT         ON  CACHE BOOL "Build AngelScript back-end")
set(FF_HAS_OPENCV         ON  CACHE BOOL "Enable OpenCV features")
# (static programs with the bundled libraries; with the libraries of the system they are linked as the system has them)
set(FF_BUILD_STATIC ${USE_BUILTIN_EXTERNAL_BINS} CACHE BOOL "Build everything with -static (the default with the bundled libraries)")

# ---------------------------------------------------------------------------
#  Feature flags  (default = ON  →  #define FF_HAS_<FLAG> 1)
# ---------------------------------------------------------------------------
foreach(flag VISUAL OPENCV SCRIPT GDAL CURL MODEL OMP)
    option(FF_HAS_${flag} "Enable ${flag} support" ON)          # creates a cache entry

    # Emit a compile-time define with 0/1
    #   $<BOOL:…>  →  "1" if TRUE, "0" if FALSE
    add_compile_definitions(FF_HAS_${flag}=$<BOOL:${FF_HAS_${flag}}>)
endforeach()

# The parts of the official builds (the salt of the data tokens, installers and branding) are in FastFlood-Core-Private
# (FH_PRIVATE_DIR, found above). Every build runs without a key; with a key, or signed in to an account in the app,
# every build gets data: an official build makes the data token of a key itself, a community build asks the
# authentication service for it (util/keytoken.h).
option(FF_HAS_AUTH "Data tokens made with the salt of the official builds (FastFlood-Core-Private)" ON)
if(FH_PRIVATE_DIR)
  include("${FH_PRIVATE_DIR}/private.cmake")
else()
  set(FH_OFFICIAL_BUILD OFF)
  add_compile_definitions(FF_HAS_AUTH=0)
  message(STATUS "Data tokens of keys: from the authentication service (community build)")
endif()
if(USE_BUILTIN_EXTERNAL_BINS)
  set(_fh_libs_text "bundled (${FH_BUNDLED_DIR})")
else()
  set(_fh_libs_text "of the system (find_package)")
endif()
if(FH_PRIVATE_DIR)
  message(STATUS "FastHazard: official build with ${FH_PRIVATE_DIR}; libraries ${_fh_libs_text}")
else()
  message(STATUS "FastHazard: community build; libraries ${_fh_libs_text}")
endif()

# ------------------------------------------------------------------------------
# Build-type defaults (Debug = –g –O3)   ---------------------------------------
# ------------------------------------------------------------------------------
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Debug CACHE STRING "Debug/Release/RelWithDebInfo/MinSizeRel" FORCE)
endif()

set(CMAKE_CXX_STANDARD            20)
set(CMAKE_CXX_STANDARD_REQUIRED   ON)
set(CMAKE_CXX_EXTENSIONS          OFF)

if(MINGW OR WIN32)
  add_compile_options("-Wa,-mbig-obj")
endif()

set(CMAKE_CXX_FLAGS_DEBUG   "-g -O0")
set(CMAKE_CXX_FLAGS_RELEASE "-O3")
# line numbers in the crash reports of a release build (addr2line -f -C -e fh.exe <address>), a larger executable
# max compatibility: only portable C++ where the code has a choice. Scripts call C++ through the generic convention of
# AngelScript (no native calls: no code for a processor or ABI; scripting/fhscriptcall.h makes the wrappers), as on
# WebAssembly, where this is always on (wasm/). Natively it is the check that the WebAssembly build will work: the CI
# builds and tests it on Linux. A little slower for scripts that call many small functions.
option(FH_MAX_COMPATIBILITY "Max compatibility: scripts call C++ in the generic convention (AS_MAX_PORTABILITY), as on WebAssembly" OFF)
if(EMSCRIPTEN)
  set(FH_MAX_COMPATIBILITY ON CACHE BOOL "" FORCE)
endif()
if(FH_MAX_COMPATIBILITY)
  # (for AngelScript itself, its add-ons and our code alike: they must agree)
  # (Emscripten: as_config.h of AngelScript defines AS_MAX_PORTABILITY itself, a definition here would be a second one)
  if(NOT EMSCRIPTEN)
    add_compile_definitions(AS_MAX_PORTABILITY)
  endif()
  add_compile_definitions(FH_MAX_COMPATIBILITY=1)
  set(FH_SCRIPT_JIT OFF CACHE BOOL "" FORCE)
  message(STATUS "Max compatibility: scripts call C++ in the generic convention")
endif()
# the JIT compiler for scripts (x86 and x86-64; for testing), FH_SCRIPT_JIT=0 in the environment turns it off
option(FH_SCRIPT_JIT "JIT compilation of scripts (BlindMind Studios JIT, x86/x86-64 only; testing)" OFF)
if(FH_SCRIPT_JIT)
  add_compile_definitions(FH_SCRIPT_JIT=1)
endif()
# precompiled headers for the interface and the tests (common/fhpch.h): a shorter build; off when a compiler has
# trouble with them, or to check that every file includes what it uses
option(FH_PCH "Precompiled headers for the interface and the tests (common/fhpch.h)" ON)
option(FH_CRASH_LINES "Line tables in release builds, for the stack of crash reports" OFF)
# the experimental multi-hazard system (experimental/, namespace fhexp, tools Experimental*, Jolt Physics in
# external/jolt): on where it builds (not in the browser yet), so it keeps compiling and its tests run; off for a
# build without it
if(EMSCRIPTEN)
  option(FH_EXPERIMENTAL "The experimental multi-hazard system (experimental/, Jolt Physics)" OFF)
else()
  option(FH_EXPERIMENTAL "The experimental multi-hazard system (experimental/, Jolt Physics)" ON)
endif()
# the Python package fasthazard (python/, off by default): the libraries are then compiled as position independent
# code, which a Python module needs; nothing else changes
option(FH_PYTHON "The Python package fasthazard (python/; pybind11 in external/pybind11)" OFF)
if(FH_PYTHON)
  set(CMAKE_POSITION_INDEPENDENT_CODE ON)
endif()
if(FH_CRASH_LINES)
  set(CMAKE_CXX_FLAGS_RELEASE "-O3 -g1")
endif()
if(FF_BUILD_STATIC)
  if(WIN32)
    string(APPEND CMAKE_CXX_FLAGS_DEBUG   " -static -static-libstdc++ -static-libgcc -Wl,--default-image-base-low")
    string(APPEND CMAKE_CXX_FLAGS_RELEASE " -static -static-libstdc++ -static-libgcc -Wl,--default-image-base-low")
  elseif(NOT APPLE)
    string(APPEND CMAKE_CXX_FLAGS_DEBUG   " -static-libstdc++ -static-libgcc")
    string(APPEND CMAKE_CXX_FLAGS_RELEASE " -static-libstdc++ -static-libgcc")
  endif()
endif()

# installed programs find their shared libraries in ../lib (the Linux and macOS packages)
if(APPLE)
  set(CMAKE_INSTALL_RPATH "@executable_path/../lib")
elseif(UNIX)
  set(CMAKE_INSTALL_RPATH "$ORIGIN/../lib")
endif()
# (only the packaged libraries, not the folders of the build machine)
set(CMAKE_INSTALL_RPATH_USE_LINK_PATH OFF)

# ------------------------------------------------------------------------------
# Platform / tool-chain tweaks
# ------------------------------------------------------------------------------
# OpenMP: the threads of the models and tools (without it every loop runs on one core), with the runtime of the
# compiler: GCC's libgomp. A static build (the bundled libraries) links it statically: on Windows -fopenmp with -static
# does; on Linux the static libgomp.a is among the bundled libraries (BuiltinDeps.cmake), and -fopenmp when linking
# would add the shared one besides. The libraries FindOpenMP names are the shared ones. The browser:
# cmake/Emscripten.cmake.
if(NOT EMSCRIPTEN)
    find_package(OpenMP)                             # optional
    if(OpenMP_CXX_FOUND)
      add_compile_definitions(FF_HAS_OPENMP=1)
      if(FF_BUILD_STATIC)
        separate_arguments(_fh_omp_flags NATIVE_COMMAND "${OpenMP_CXX_FLAGS}")
        add_compile_options("$<$<COMPILE_LANGUAGE:C,CXX>:${_fh_omp_flags}>")
        if(WIN32)
          add_link_options(${_fh_omp_flags})
        endif()
      else()
        set(CMAKE_THREAD_LIBS_INIT  ${OpenMP_CXX_LIBRARIES})
        set(CMAKE_CXX_FLAGS         "${CMAKE_CXX_FLAGS} ${OpenMP_CXX_FLAGS}")
      endif()
      # (the flags above are for every target, so is omp.h: with Apple Clang it comes from Homebrew's libomp, which is
      # not on the default include path)
      if(OpenMP_CXX_INCLUDE_DIRS)
        include_directories(SYSTEM ${OpenMP_CXX_INCLUDE_DIRS})
      endif()
    endif()
endif()
# ------------------------------------------------------------------------------
# External dependencies
# ------------------------------------------------------------------------------
list(APPEND FH_LINK_LIBS)        # collect libs that every target needs
if(FF_HAS_VISUAL)
find_package(OpenGL REQUIRED)
add_library(glad STATIC "external/glad/src/glad.c")
target_include_directories(glad PUBLIC ${CMAKE_SOURCE_DIR}/external/glad/include)   # glad’s `glad/glad.h`
add_library(FH::glad ALIAS glad)
list(APPEND FH_LINK_LIBS FH::glad)
endif()
find_package(Threads REQUIRED)
list(APPEND FH_LINK_LIBS Threads::Threads)

# WebGPU for compute on the GPU (common/gpu/fhcompute.h): the GPU solver of the dynamic model and the kernels of maps,
# also where OpenGL 4.3 is not (macOS: Metal; Vulkan, Direct3D 12). wgpu-native: a release from
# https://github.com/gfx-rs/wgpu-native/releases unpacked in FH_WEBGPU_DIR (include/webgpu/webgpu.h, wgpu.h; lib/).
# FH_COMPUTE=webgpu in the environment uses it where OpenGL could too (to test it).
option(FH_WEBGPU "Compute on the GPU also with WebGPU (wgpu-native)" OFF)
set(FH_WEBGPU_DIR "" CACHE PATH "The unpacked release of wgpu-native (include/, lib/)")
if(FH_WEBGPU)
  find_path(FH_WEBGPU_INCLUDE webgpu/webgpu.h HINTS "${FH_WEBGPU_DIR}/include" REQUIRED)
  find_library(FH_WEBGPU_LIB NAMES wgpu_native HINTS "${FH_WEBGPU_DIR}/lib" REQUIRED)
  add_library(fh_webgpu INTERFACE)
  target_include_directories(fh_webgpu INTERFACE "${FH_WEBGPU_INCLUDE}")
  target_compile_definitions(fh_webgpu INTERFACE FH_HAS_WEBGPU=1 FH_WGPU_NATIVE=1)
  target_link_libraries(fh_webgpu INTERFACE "${FH_WEBGPU_LIB}")
  if(WIN32)
    target_link_libraries(fh_webgpu INTERFACE ws2_32 userenv bcrypt ntdll d3dcompiler opengl32 propsys runtimeobject)
  elseif(APPLE)
    target_link_libraries(fh_webgpu INTERFACE "-framework Metal" "-framework QuartzCore" "-framework CoreFoundation")
  endif()
  # (linked to the targets with the GPU code, as FF_HAS_FULLFLOOD_GPU: app/CMakeLists.txt, visualization/CMakeLists.txt)
  message(STATUS "WebGPU: ${FH_WEBGPU_LIB}")
endif()
if(USE_BUILTIN_EXTERNAL_BINS)
  include(cmake/BuiltinDeps.cmake)               # populates FH_LINK_LIBS
else()
  # libraries of the system (package manager, vcpkg, homebrew, snap stage packages)
  # (the oldest versions the build is tested with: those of Ubuntu 22.04, .github/workflows/build.yml)
  find_package(GDAL 3.4 REQUIRED)
  find_package(CURL 7.81 REQUIRED)
  find_package(OpenSSL REQUIRED)
  message(STATUS "Libraries of the system: GDAL ${GDAL_VERSION}, curl ${CURL_VERSION_STRING}, OpenSSL ${OPENSSL_VERSION}")
  add_library(FH_externallib INTERFACE)
  add_library(FH::externallib ALIAS FH_externallib)
  target_link_libraries(FH_externallib INTERFACE GDAL::GDAL CURL::libcurl OpenSSL::SSL OpenSSL::Crypto ${CMAKE_DL_LIBS})
  find_package(ZLIB REQUIRED)
  target_link_libraries(FH_externallib INTERFACE ZLIB::ZLIB)
  #(PROJ: its CMake package where it has one, else the library)
  find_package(PROJ CONFIG QUIET)
  if(TARGET PROJ::proj)
    target_link_libraries(FH_externallib INTERFACE PROJ::proj)
  else()
    find_library(FH_PROJ_LIB NAMES proj)
    if(FH_PROJ_LIB)
      target_link_libraries(FH_externallib INTERFACE ${FH_PROJ_LIB})
    endif()
  endif()
  if(FF_HAS_OPENCV)
    find_package(OpenCV COMPONENTS core imgproc QUIET)
    if(OpenCV_FOUND)
      target_link_libraries(FH_externallib INTERFACE opencv_core opencv_imgproc)
    else()
      message(FATAL_ERROR "OpenCV not found, install it or configure with -DFF_HAS_OPENCV=OFF")
    endif()
  endif()
  # (the browser: cmake/Emscripten.cmake links the OpenMP runtime itself; FindOpenMP would name every library of
  # Emscripten's own link instead, libc++ without exceptions among them)
  if(FF_HAS_OMP AND NOT EMSCRIPTEN)
    find_package(OpenMP)
    if(OpenMP_CXX_FOUND)
      target_link_libraries(FH_externallib INTERFACE OpenMP::OpenMP_CXX)
    endif()
  endif()
  # the headers of the system libraries come before the bundled (windows) headers in external/include
  get_target_property(_fh_gdal_inc GDAL::GDAL INTERFACE_INCLUDE_DIRECTORIES)
  # (as system headers: the warnings of other projects' headers are theirs, not shown in this build)
  include_directories(BEFORE SYSTEM ${_fh_gdal_inc} ${CURL_INCLUDE_DIRS} ${OPENSSL_INCLUDE_DIR})
  list(APPEND FH_LINK_LIBS FH::externallib)
endif()

# the PROJ database (proj.db) for the tests and the Python package: it must be that of the PROJ library linked, so of
# the bundled libraries (their dist/), else of the PROJ of the system, else the copy in data/dist
if(NOT FH_PROJ_DATA_DIR)
  if(USE_BUILTIN_EXTERNAL_BINS AND EXISTS "${FH_BUNDLED_DIR}/dist/proj.db")
    set(_fh_proj_dir "${FH_BUNDLED_DIR}/dist")
  else()
    find_path(FH_SYSTEM_PROJ_DATA_DIR proj.db PATH_SUFFIXES share/proj proj)
    if(FH_SYSTEM_PROJ_DATA_DIR)
      set(_fh_proj_dir "${FH_SYSTEM_PROJ_DATA_DIR}")
    else()
      set(_fh_proj_dir "${CMAKE_SOURCE_DIR}/data/dist")
    endif()
  endif()
  set(FH_PROJ_DATA_DIR "${_fh_proj_dir}" CACHE PATH "The folder with proj.db of the PROJ library linked (tests, Python package)" FORCE)
endif()

# headers of the bundled (prebuilt) libraries, only for the build with the bundled libraries; with the libraries of the
# system their own headers are used
if(USE_BUILTIN_EXTERNAL_BINS)
  set(FH_BUNDLED_INCLUDE ${FH_BUNDLED_DIR}/include)
  # (third-party headers: as system headers, their warnings are not shown; -isystem wins over the -I of the targets)
  include_directories(SYSTEM ${FH_BUNDLED_INCLUDE})
else()
  set(FH_BUNDLED_INCLUDE ${CMAKE_BINARY_DIR}/generated)
  file(MAKE_DIRECTORY ${FH_BUNDLED_INCLUDE})
endif()

# libraries that the executables link directly (only the static windows build needs one)
set(FH_PLATFORM_LIBS)
if(WIN32 AND USE_BUILTIN_EXTERNAL_BINS)
  set(FH_PLATFORM_LIBS "${FH_MINGW_LIB}/libcurl.a")
endif()
message("Print external contents")
print_target_contents(FH_externallib)
set_property(GLOBAL PROPERTY FH_3P_TARGET FH::externallib)

# std::atomic of a type that is not lock-free (quickpool's padded loop state) calls __atomic_* functions of libatomic;
# GCC and Clang only link libatomic themselves on some platforms, so link it where a program needs it to link
include(CheckCXXSourceCompiles)
set(_fh_atomic_src "
#include <atomic>
struct alignas(64) S { int a; int b; char pad[56]; };
int main() { std::atomic<S> x{S{}}; S e = x.load(); S d{}; d.a = 1; x.compare_exchange_weak(e, d); return x.load().a; }")
check_cxx_source_compiles("${_fh_atomic_src}" FH_ATOMIC_LINKS_WITHOUT_LIBATOMIC)
if(NOT FH_ATOMIC_LINKS_WITHOUT_LIBATOMIC)
  set(CMAKE_REQUIRED_LIBRARIES atomic)
  check_cxx_source_compiles("${_fh_atomic_src}" FH_ATOMIC_LINKS_WITH_LIBATOMIC)
  unset(CMAKE_REQUIRED_LIBRARIES)
  if(FH_ATOMIC_LINKS_WITH_LIBATOMIC)
    link_libraries(atomic)
  else()
    message(WARNING "std::atomic of large types does not link, also not with libatomic (install libatomic)")
  endif()
endif()

# GCC 12 reports -Wstringop-overflow inside libstdc++ for "text" + std::string (a false positive of its analysis of
# basic_string, fixed in GCC 13); only for GCC 12, where every such string concatenation would be reported
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND CMAKE_CXX_COMPILER_VERSION VERSION_GREATER_EQUAL 12 AND CMAKE_CXX_COMPILER_VERSION VERSION_LESS 13)
  add_compile_options($<$<COMPILE_LANGUAGE:CXX>:-Wno-stringop-overflow>)
endif()

if(FF_HAS_VISUAL AND NOT EMSCRIPTEN)
    message("add glfw dir")
    # (glfw is linked statically: its headers and library are not part of the packages)
    set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
    # (only the library: its examples, tests and docs are not needed and do not build here)
    set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
    add_subdirectory(external/glfw)
    # (third-party C code: its own warnings are not ours to fix)
    foreach(_fh_glfw_t glfw glfw_objects)
      if(TARGET ${_fh_glfw_t} AND NOT MSVC)
        target_compile_options(${_fh_glfw_t} PRIVATE -w)
      endif()
    endforeach()

endif()
# headers that come with the bundled libraries (glfw, glad) and nlohmann json: <nlohmann/json.hpp> always forwards to
# the copy in external/json, the same file as "json/json.hpp" (a json of the system, of another version, mixed with
# the bundled one in other files would break the one definition rule)
if(FF_HAS_VISUAL)
  include_directories(${CMAKE_SOURCE_DIR}/external/glfw/include ${CMAKE_SOURCE_DIR}/external/glad/include)
endif()
# (written only when it changes: a new time stamp at every configure would compile everything again)
file(CONFIGURE OUTPUT ${CMAKE_BINARY_DIR}/generated/nlohmann/json.hpp CONTENT "#include \"${CMAKE_SOURCE_DIR}/external/json/json.hpp\"\n")
include_directories(BEFORE ${CMAKE_BINARY_DIR}/generated)
# eigen is bundled as external/eigen, included as Eigen/... (the same folder on case insensitive file systems)
if(NOT WIN32 AND NOT APPLE AND NOT EXISTS ${CMAKE_SOURCE_DIR}/external/Eigen)
  file(MAKE_DIRECTORY ${CMAKE_BINARY_DIR}/generated)
  file(CREATE_LINK ${CMAKE_SOURCE_DIR}/external/eigen ${CMAKE_BINARY_DIR}/generated/Eigen SYMBOLIC)
  include_directories(${CMAKE_BINARY_DIR}/generated)
endif()

# ------------------------------------------------------------------------------
# Sub-directories  -------------------------------------------------------------
# ------------------------------------------------------------------------------
set(FH_SUBDIRS
    external common util math geospatial io algorithms web  model scripting visualization)

# (experimental/: before the libraries that link it; nothing in model/ includes it)
if(FH_EXPERIMENTAL)
  add_subdirectory(experimental)
endif()

foreach(dir IN LISTS FH_SUBDIRS)
  add_subdirectory(${dir})
endforeach()

set(FH_ALL_INCLUDE_DIRS)
foreach(dir IN LISTS FH_SUBDIRS)
    list(APPEND FH_ALL_INCLUDE_DIRS  "${CMAKE_CURRENT_SOURCE_DIR}/${dir}")
endforeach()

foreach(dir IN LISTS FH_SUBDIRS)
    include_directories("${CMAKE_CURRENT_SOURCE_DIR}/${dir}")
endforeach()

add_library(FH_includes INTERFACE)

target_include_directories(FH_includes INTERFACE ${FH_ALL_INCLUDE_DIRS})
# Later:   target_link_libraries(<any target>  PUBLIC FH_includes)


# ------------------------------------------------------------------------------
# Link libraries into the two executables in /app
# ------------------------------------------------------------------------------
# Every sub-dir creates a STATIC library named FH::<name> (see template below).
# Collect the ones that exist; this way the CMakeLists in /app does not need
# manual maintenance when you add/remove modules.
get_property(all_targets GLOBAL PROPERTY FH_ALL_TARGETS)
foreach(t IN LISTS all_targets)
  list(APPEND FH_ALL_LIBS FH::${t})
endforeach()

message("${FH_ALL_LIBS}")

add_subdirectory(app)

# the module for the browser (wasm/CMakeLists.txt)
if(EMSCRIPTEN)
  add_subdirectory(wasm)
endif()

# the Python package (python/CMakeLists.txt)
if(FH_PYTHON)
  add_subdirectory(python)
endif()

# signing with signtool on Windows (before the packaging: it adds to the scripts of CPack), cmake/WindowsSigning.cmake
include(cmake/WindowsSigning.cmake)

# installers and standalone archives of the official builds (private/): the targets dist and dist_zip
if(ENABLE_INSTALLER AND FH_PRIVATE_DIR AND EXISTS "${FH_PRIVATE_DIR}/cmake/Packaging.cmake")
  include("${FH_PRIVATE_DIR}/cmake/Packaging.cmake")
elseif(ENABLE_INSTALLER)
  # (the community build: standalone archives, cmake/CommunityPackaging.cmake)
  include(cmake/CommunityPackaging.cmake)
endif()

# ------------------------------------------------------------------------------
# Experimental switch for C++20 modules
# ------------------------------------------------------------------------------
if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.28)
  set(CMAKE_EXPERIMENTAL_CXX_MODULE_CMAKE_API "cxx20" CACHE STRING "" FORCE)
endif()




# ------------------------------------------------------------------------------
# Unit testing
# ------------------------------------------------------------------------------
option(FH_BUILD_TESTS "Build tests" ON)
option(FH_WINDOWS_UTF8 "Windows: UTF-8 as the code page of the programs (a manifest; file names and text in any language)" ON)
if(FH_BUILD_TESTS)
  # (here, in the top folder: ctest runs from the build folder and finds the tests of test/)
  enable_testing()
  include(FetchContent)
  # (the files of the download get the time they were extracted, so a new download rebuilds what uses them)
  if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
  endif()
  FetchContent_Declare(
    googletest
    # (a release: its CMake needs no compatibility with old CMake versions, which newer CMake warns about)
    URL https://github.com/google/googletest/releases/download/v1.17.0/googletest-1.17.0.tar.gz
  )
  # For Windows: Prevent overriding the parent project's compiler/linker settings
  set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
  # (googletest is only for the tests: not in the packages, no gmock)
  set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
  set(BUILD_GMOCK OFF CACHE BOOL "" FORCE)
  FetchContent_MakeAvailable(googletest)
  # (third-party: its own warnings are not ours to fix)
  foreach(_fh_gt gtest gtest_main)
    if(TARGET ${_fh_gt} AND NOT MSVC)
      target_compile_options(${_fh_gt} PRIVATE -w)
    endif()
  endforeach()

  add_subdirectory("test")
endif()

# compiler warnings of FastHazard's own code (option FH_WARNINGS, cmake/Warnings.cmake)
include(cmake/Warnings.cmake)
fh_enable_warnings()

# the targets build_all, build_programs, check (check_unit, check_smoke, ...) and release_all
include(cmake/BuildAll.cmake)
# the target release of the official builds (private/): installers, archives, AppImage, checksums
if(FH_PRIVATE_DIR)
  include("${FH_PRIVATE_DIR}/cmake/Release.cmake" OPTIONAL)
endif()

# ------------------------------------------------------------------------------
# Final flags to be set for the default options
# ------------------------------------------------------------------------------
SET(GLFW_BUILD_DOCS OFF)
SET(GLFW_BUILD_TESTS OFF)
SET(GLFW_BUILD_EXAMPLES OFF)
SET(GLFW_INSTALL OFF)
