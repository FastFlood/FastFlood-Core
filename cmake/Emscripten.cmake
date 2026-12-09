# The build for WebAssembly, with Emscripten (wasm/README.md):
#
#   (the libraries: external/wasm-deps, prebuilt; or wasm/deps/build_deps.sh for build/wasm-deps)
#   emcmake cmake -S . -B build-wasm -G Ninja -DCMAKE_BUILD_TYPE=Release
#   cmake --build build-wasm --target fasthazard_web     # build-wasm/wasm/web: the page, ready to serve
#
# Included by the top CMakeLists.txt when EMSCRIPTEN is set (the toolchain of emcmake). It sets what is different from
# a build for the desktop before the options are read: the libraries of the prefix FH_WASM_DEPS, max compatibility
# (scripts call C++ in the generic convention), threads everywhere, OpenMP from the runtime of LLVM, GEOS, the OpenGL
# and GLFW of Emscripten, and no tests, programs, installers or Python.

# (the prebuilt libraries of the repository, external/wasm-deps, unless a prefix of your own is built or given)
if(EXISTS "${CMAKE_SOURCE_DIR}/build/wasm-deps/lib/libgdal.a")
  set(_fh_wasm_deps_default "${CMAKE_SOURCE_DIR}/build/wasm-deps")
else()
  set(_fh_wasm_deps_default "${CMAKE_SOURCE_DIR}/external/wasm-deps")
endif()
set(FH_WASM_DEPS "${_fh_wasm_deps_default}" CACHE PATH "The libraries for WebAssembly (external/wasm-deps, or a prefix of wasm/deps/build_deps.sh)")
if(NOT EXISTS "${FH_WASM_DEPS}/lib/libgdal.a")
  message(FATAL_ERROR "No libraries for WebAssembly in ${FH_WASM_DEPS}: external/wasm-deps is missing; run wasm/deps/build_deps.sh (or set -DFH_WASM_DEPS=<prefix>)")
endif()
# (the toolchain finds packages only below CMAKE_FIND_ROOT_PATH: the prefix of the libraries is added to it)
list(APPEND CMAKE_FIND_ROOT_PATH "${FH_WASM_DEPS}")
list(APPEND CMAKE_PREFIX_PATH "${FH_WASM_DEPS}")
set(OPENSSL_ROOT_DIR "${FH_WASM_DEPS}" CACHE PATH "" FORCE)
set(OPENSSL_USE_STATIC_LIBS ON CACHE BOOL "" FORCE)
set(ZLIB_ROOT "${FH_WASM_DEPS}" CACHE PATH "" FORCE)

# (the whole of FastHazard, with GDAL: not the small module of the flood model, FASTFLOOD_WASM in common/defines.h)
add_compile_definitions(FH_WASM_FULL=1)

# what a page does not have or need
set(USE_BUILTIN_EXTERNAL_BINS OFF CACHE BOOL "" FORCE)
set(FF_BUILD_STATIC OFF CACHE BOOL "" FORCE)
set(FF_HAS_OPENCV OFF CACHE BOOL "" FORCE)
set(FH_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(ENABLE_INSTALLER OFF CACHE BOOL "" FORCE)
set(FH_PYTHON OFF CACHE BOOL "" FORCE)
set(FH_SCRIPT_JIT OFF CACHE BOOL "" FORCE)
set(FH_MAX_COMPATIBILITY ON CACHE BOOL "" FORCE)

# threads: every object of a program with threads is compiled with them (atomics, shared memory)
add_compile_options(-pthread)
add_link_options(-pthread)
# the exceptions of C++ (the code uses them): those of WebAssembly itself, as the libraries of wasm/deps
add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:-fwasm-exceptions>")
add_link_options(-fwasm-exceptions)
# setjmp and longjmp (C code, the libraries of wasm/deps): those of WebAssembly too, which go with its exceptions
add_compile_options("$<$<COMPILE_LANGUAGE:C>:-sSUPPORT_LONGJMP=wasm>")
add_link_options(-sSUPPORT_LONGJMP=wasm)
set(THREADS_PREFER_PTHREAD_FLAG ON)

# OpenMP: the runtime of LLVM built for WebAssembly (wasm/deps); the pragmas of the code run on the threads of the
# page, unchanged. GEOS: GDAL calls it for the geometry of vectors (buffers, unions), and the CMake package of a static
# GDAL does not bring it along. Both are linked into whatever is linked here.
foreach(_lib omp geos_c geos)
  if(NOT EXISTS "${FH_WASM_DEPS}/lib/lib${_lib}.a")
    message(FATAL_ERROR "lib${_lib}.a is missing from ${FH_WASM_DEPS}: build the libraries again (wasm/deps/build_deps.sh)")
  endif()
  link_libraries("${FH_WASM_DEPS}/lib/lib${_lib}.a")
endforeach()
add_compile_options("$<$<COMPILE_LANGUAGE:C,CXX>:-fopenmp>")
add_compile_definitions(FF_HAS_OPENMP=1)
set(FF_HAS_OMP ON CACHE BOOL "" FORCE)

# OpenGL (WebGL 2) and GLFW of Emscripten, for the program in the browser (fasthazard_app): the shaders of the program
# are rewritten for GLSL ES as they reach the driver (visualization/gl/glslportable.h); ImGui uses its GL ES 3 backend;
# the functions of GLFW 3.3 and 3.4 that Emscripten does not have are in wasm/glfw_web.cpp
add_compile_definitions(IMGUI_IMPL_OPENGL_ES3)
add_library(OpenGL::GL INTERFACE IMPORTED)
set_target_properties(OpenGL::GL PROPERTIES INTERFACE_LINK_OPTIONS "-sUSE_WEBGL2=1;-sMAX_WEBGL_VERSION=2;-sFULL_ES3=1;-sGL_ENABLE_GET_PROC_ADDRESS=1")
add_library(glfw INTERFACE)
target_link_options(glfw INTERFACE "-sUSE_GLFW=3")

message(STATUS "WebAssembly: libraries of ${FH_WASM_DEPS}, max compatibility, threads")
