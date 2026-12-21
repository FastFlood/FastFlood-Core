#!/usr/bin/env bash
# The libraries of the WebAssembly build of FastHazard, built with Emscripten, with threads (-pthread: every object of a
# program with threads must have them), as static libraries in one prefix:
#
#   zlib      compression (GDAL, the code)
#   sqlite3   the amalgamation (GeoPackage, and the database of PROJ)
#   PROJ      projections (proj.db is preloaded by the page)
#   GEOS      the geometry of vectors (buffers, unions, intersections in GDAL/OGR)
#   GDAL      rasters and vectors: GeoTIFF, VRT, MEM, PNG, JPEG; GeoJSON, ESRI Shapefile, GeoPackage, CSV,
#             FlatGeobuf (internal libtiff, libgeotiff, libpng, libjpeg, json-c; zlib above; no expat: no GPX, KML)
#   OpenSSL   hashes and signatures (libcrypto; libssl for curl)
#   curl      the library; its transfers go through the fetch of the browser (wasm/fhwebnet.cpp)
#   libomp    the OpenMP runtime of LLVM (it supports WebAssembly since LLVM 17): the #pragma omp of the code run
#             in parallel on the threads of the page, unchanged
#
# In an Emscripten environment (emsdk_env, or EM_CONFIG for an emscripten of your own):
#   wasm/deps/build_deps.sh [prefix]          (default: build/wasm-deps)
# Downloads go to <prefix>/src. Set SQLITE_AMALGAMATION to a folder with sqlite3.c and sqlite3.h to use your own.
# The CI caches the prefix by the hash of this file: change a version here and everything is built again.
set -euo pipefail

# (the versions: tools/deps/check_deps.py reads them here and says when there are newer ones or known vulnerabilities;
# each can be set from the environment to try another, as the workflow wasm-deps.yml does)
ZLIB_VERSION=${ZLIB_VERSION:-1.3.1}
OPENSSL_VERSION=${OPENSSL_VERSION:-3.4.1}
CURL_VERSION=${CURL_VERSION:-8.12.1}
SQLITE_YEAR=${SQLITE_YEAR:-2025}
SQLITE_VERSION=${SQLITE_VERSION:-3490200}          # 3.49.2
PROJ_VERSION=${PROJ_VERSION:-9.5.1}
GEOS_VERSION=${GEOS_VERSION:-3.13.1}
GDAL_VERSION=${GDAL_VERSION:-3.10.3}
LLVM_VERSION=${LLVM_VERSION:-18.1.8}             # the OpenMP runtime; the version of LLVM of the Emscripten used is fine too

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
PREFIX="$(mkdir -p "${1:-$ROOT/build/wasm-deps}" && cd "${1:-$ROOT/build/wasm-deps}" && pwd)"
SRC="$PREFIX/src"
BUILD="$PREFIX/build"
JOBS="${JOBS:-$(nproc 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null || echo 2)}"
mkdir -p "$SRC" "$BUILD" "$PREFIX/lib" "$PREFIX/include"

command -v emcc >/dev/null || { echo "emcc not found: activate Emscripten first (source emsdk_env.sh)"; exit 1; }
# (newer versions of Emscripten have the OpenMP runtime of LLVM themselves, system/lib/openmp, built by their own
# compiler; cmake/Emscripten.cmake then links that one, and it is not built here)
EM_OWN_OMP=0
[ -d "$(em-config EMSCRIPTEN_ROOT)/system/lib/openmp/src" ] && EM_OWN_OMP=1
# (threads and the same features for every object; the exceptions of C++ as those of WebAssembly, as in the build of
# FastHazard: every C++ object of one program must use the same kind; -O2 for size and speed)
# setjmp and longjmp (libpng, libjpeg and libtiff in GDAL, curl) also those of WebAssembly, which go with its exceptions
export CFLAGS="-O2 -pthread -fPIC -sSUPPORT_LONGJMP=wasm"
export CXXFLAGS="-O2 -pthread -fPIC -fwasm-exceptions -sSUPPORT_LONGJMP=wasm"
# (libc++ 23, in Emscripten 7, no longer includes many standard headers through others; the libraries here still
# count on that in places (GDAL: std::strtoull without <cstdlib>). This macro of libc++ keeps those includes; older
# versions ignore it.)
CXXFLAGS="$CXXFLAGS -D_LIBCPP_KEEP_TRANSITIVE_INCLUDES_LLVM23"
export LDFLAGS="-pthread -fwasm-exceptions -sSUPPORT_LONGJMP=wasm"

fetch() { # url file
    [ -s "$SRC/$2" ] || { echo "download $1"; curl -fsSL --retry 3 -o "$SRC/$2.part" "$1" && mv "$SRC/$2.part" "$SRC/$2"; }
}
stamp() { [ -f "$PREFIX/.$1" ]; }
done_() { touch "$PREFIX/.$1"; }

# --- zlib -----------------------------------------------------------------------------------------------------------
if ! stamp zlib-$ZLIB_VERSION; then
    fetch "https://github.com/madler/zlib/releases/download/v$ZLIB_VERSION/zlib-$ZLIB_VERSION.tar.gz" zlib.tar.gz
    rm -rf "$BUILD/zlib-src" && mkdir -p "$BUILD/zlib-src" && tar xzf "$SRC/zlib.tar.gz" -C "$BUILD/zlib-src" --strip-components=1
    # (the sources directly: its CMake makes two targets of the same libz.a for Emscripten)
    mkdir -p "$BUILD/zlib"
    for c in adler32 compress crc32 deflate gzclose gzlib gzread gzwrite infback inffast inflate inftrees trees uncompr zutil; do
        emcc $CFLAGS -DHAVE_UNISTD_H -c "$BUILD/zlib-src/$c.c" -o "$BUILD/zlib/$c.o"
    done
    emar rcs "$BUILD/zlib/libz.a" "$BUILD"/zlib/*.o
    mkdir -p "$PREFIX/lib" "$PREFIX/include"
    cp "$BUILD/zlib/libz.a" "$PREFIX/lib/libz.a"
    cp "$BUILD/zlib-src/zlib.h" "$BUILD/zlib-src/zconf.h" "$PREFIX/include/"
    done_ zlib-$ZLIB_VERSION
fi

# --- OpenSSL ---------------------------------------------------------------------------------------------------------
if ! stamp openssl-$OPENSSL_VERSION; then
    fetch "https://github.com/openssl/openssl/releases/download/openssl-$OPENSSL_VERSION/openssl-$OPENSSL_VERSION.tar.gz" openssl.tar.gz
    rm -rf "$BUILD/openssl" && mkdir -p "$BUILD/openssl" && tar xzf "$SRC/openssl.tar.gz" -C "$BUILD/openssl" --strip-components=1
    # (a 32-bit target without assembly; no engines, modules or tests)
    (cd "$BUILD/openssl" && emconfigure ./Configure linux-x32 no-asm no-shared no-dso no-engine no-module no-tests \
        no-afalgeng no-ui-console no-secure-memory no-apps --prefix="$PREFIX" --libdir=lib CFLAGS="$CFLAGS" \
        CC=emcc AR=emar RANLIB=emranlib && \
        sed -i 's/^CROSS_COMPILE=.*/CROSS_COMPILE=/' Makefile && \
        emmake make -j "$JOBS" build_libs && emmake make install_dev)
    done_ openssl-$OPENSSL_VERSION
fi

# --- curl ------------------------------------------------------------------------------------------------------------
if ! stamp curl-$CURL_VERSION; then
    fetch "https://github.com/curl/curl/releases/download/curl-${CURL_VERSION//./_}/curl-$CURL_VERSION.tar.xz" curl.tar.xz
    rm -rf "$BUILD/curl-src" && mkdir -p "$BUILD/curl-src" && tar xJf "$SRC/curl.tar.xz" -C "$BUILD/curl-src" --strip-components=1
    rm -rf "$BUILD/curl"
    emcmake cmake -S "$BUILD/curl-src" -B "$BUILD/curl" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$PREFIX" \
        -DCMAKE_PREFIX_PATH="$PREFIX" -DCMAKE_FIND_ROOT_PATH="$PREFIX" \
        -DBUILD_SHARED_LIBS=OFF -DBUILD_STATIC_LIBS=ON -DBUILD_CURL_EXE=OFF -DBUILD_TESTING=OFF -DBUILD_LIBCURL_DOCS=OFF \
        -DBUILD_MISC_DOCS=OFF -DENABLE_CURL_MANUAL=OFF -DCURL_USE_OPENSSL=ON -DOPENSSL_ROOT_DIR="$PREFIX" \
        -DOPENSSL_USE_STATIC_LIBS=ON -DCURL_USE_LIBPSL=OFF -DCURL_USE_LIBSSH2=OFF -DUSE_LIBIDN2=OFF -DUSE_NGHTTP2=OFF \
        -DCURL_BROTLI=OFF -DCURL_ZSTD=OFF -DZLIB_INCLUDE_DIR="$PREFIX/include" -DZLIB_LIBRARY="$PREFIX/lib/libz.a" \
        -DENABLE_THREADED_RESOLVER=OFF -DCURL_DISABLE_LDAP=ON -DCMAKE_C_FLAGS="$CFLAGS"
    cmake --build "$BUILD/curl" -j "$JOBS"
    cmake --install "$BUILD/curl"
    done_ curl-$CURL_VERSION
fi

# --- sqlite3 ---------------------------------------------------------------------------------------------------------
if ! stamp sqlite-$SQLITE_VERSION; then
    if [ -n "${SQLITE_AMALGAMATION:-}" ]; then
        sq="$SQLITE_AMALGAMATION"
    else
        fetch "https://www.sqlite.org/$SQLITE_YEAR/sqlite-amalgamation-$SQLITE_VERSION.zip" sqlite.zip
        rm -rf "$BUILD/sqlite" && mkdir -p "$BUILD/sqlite" && (cd "$BUILD/sqlite" && unzip -q -o "$SRC/sqlite.zip")
        sq="$(echo "$BUILD"/sqlite/sqlite-amalgamation-*)"
    fi
    mkdir -p "$BUILD/sqlite-obj"
    emcc $CFLAGS -c "$sq/sqlite3.c" -o "$BUILD/sqlite-obj/sqlite3.o" \
        -DSQLITE_THREADSAFE=1 -DSQLITE_OMIT_LOAD_EXTENSION -DSQLITE_ENABLE_RTREE -DSQLITE_ENABLE_COLUMN_METADATA \
        -DSQLITE_ENABLE_FTS5 -DSQLITE_ENABLE_MATH_FUNCTIONS -DSQLITE_DEFAULT_FOREIGN_KEYS=0
    emar rcs "$PREFIX/lib/libsqlite3.a" "$BUILD/sqlite-obj/sqlite3.o"
    cp "$sq/sqlite3.h" "$sq/sqlite3ext.h" "$PREFIX/include/"
    done_ sqlite-$SQLITE_VERSION
fi

# --- PROJ ------------------------------------------------------------------------------------------------------------
if ! stamp proj-$PROJ_VERSION; then
    fetch "https://github.com/OSGeo/PROJ/releases/download/$PROJ_VERSION/proj-$PROJ_VERSION.tar.gz" proj.tar.gz
    rm -rf "$BUILD/proj-src" && mkdir -p "$BUILD/proj-src" && tar xzf "$SRC/proj.tar.gz" -C "$BUILD/proj-src" --strip-components=1
    # (proj.db is made with the sqlite3 program of the build machine)
    EXE_SQLITE3="$(command -v sqlite3 || true)"
    [ -n "$EXE_SQLITE3" ] || { echo "PROJ needs the program sqlite3 of the build machine (apt install sqlite3)"; exit 1; }
    rm -rf "$BUILD/proj"
    emcmake cmake -S "$BUILD/proj-src" -B "$BUILD/proj" -G Ninja -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_INSTALL_PREFIX="$PREFIX" -DCMAKE_PREFIX_PATH="$PREFIX" -DCMAKE_FIND_ROOT_PATH="$PREFIX" \
        -DBUILD_SHARED_LIBS=OFF -DBUILD_APPS=OFF -DBUILD_TESTING=OFF -DBUILD_EXAMPLES=OFF \
        -DENABLE_TIFF=OFF -DENABLE_CURL=OFF -DEMBED_RESOURCE_FILES=OFF \
        -DSQLite3_INCLUDE_DIR="$PREFIX/include" -DSQLite3_LIBRARY="$PREFIX/lib/libsqlite3.a" -DEXE_SQLITE3="$EXE_SQLITE3"
    cmake --build "$BUILD/proj" -j "$JOBS"
    cmake --install "$BUILD/proj"
    done_ proj-$PROJ_VERSION
fi

# --- GEOS ------------------------------------------------------------------------------------------------------------
if ! stamp geos-$GEOS_VERSION; then
    fetch "https://github.com/libgeos/geos/releases/download/$GEOS_VERSION/geos-$GEOS_VERSION.tar.bz2" geos.tar.bz2
    rm -rf "$BUILD/geos-src" && mkdir -p "$BUILD/geos-src" && tar xjf "$SRC/geos.tar.bz2" -C "$BUILD/geos-src" --strip-components=1
    # (CoordinateSequence.h uses std::add_const without <type_traits>: older libc++ brought it along through other
    # headers, newer (Emscripten 4 and later) does not; a header of the program too, so it is added to the source)
    cs="$BUILD/geos-src/include/geos/geom/CoordinateSequence.h"
    grep -q '#include <type_traits>' "$cs" || sed -i '0,/^#include </s//#include <type_traits>\n#include </' "$cs"
    rm -rf "$BUILD/geos"
    emcmake cmake -S "$BUILD/geos-src" -B "$BUILD/geos" -G Ninja -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_INSTALL_PREFIX="$PREFIX" -DBUILD_SHARED_LIBS=OFF -DBUILD_TESTING=OFF -DBUILD_BENCHMARKS=OFF \
        -DBUILD_GEOSOP=OFF -DBUILD_DOCUMENTATION=OFF \
        -DCMAKE_C_FLAGS="$CFLAGS" -DCMAKE_CXX_FLAGS="$CXXFLAGS"
    cmake --build "$BUILD/geos" -j "$JOBS"
    cmake --install "$BUILD/geos"
    rm -f "$PREFIX/.gdal-$GDAL_VERSION-tiles"    # (GDAL again, with GEOS)
    done_ geos-$GEOS_VERSION
fi

# --- GDAL ------------------------------------------------------------------------------------------------------------
if ! stamp gdal-$GDAL_VERSION-tiles; then   # (-tiles: the drivers of vector tiles were added, an older build is built again)
    fetch "https://github.com/OSGeo/gdal/releases/download/v$GDAL_VERSION/gdal-$GDAL_VERSION.tar.gz" gdal.tar.gz
    rm -rf "$BUILD/gdal-src" && mkdir -p "$BUILD/gdal-src" && tar xzf "$SRC/gdal.tar.gz" -C "$BUILD/gdal-src" --strip-components=1
    drivers=()
    for d in GTIFF VRT MEM PNG JPEG COG; do drivers+=("-DGDAL_ENABLE_DRIVER_$d=ON"); done
    # (PMTiles and MVT: the archives of vector tiles of rivers, waterways, roads and buildings that the models download;
    # without them they are not read. MVT needs SQLite; PMTiles is not built with MVT unless asked for)
    for d in GEOJSON SHAPE GPKG CSV FLATGEOBUF MEM VRT SQLITE MVT PMTILES; do drivers+=("-DOGR_ENABLE_DRIVER_$d=ON"); done
    rm -rf "$BUILD/gdal"
    emcmake cmake -S "$BUILD/gdal-src" -B "$BUILD/gdal" -G Ninja -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_INSTALL_PREFIX="$PREFIX" -DCMAKE_PREFIX_PATH="$PREFIX" -DCMAKE_FIND_ROOT_PATH="$PREFIX" \
        -DBUILD_SHARED_LIBS=OFF -DBUILD_APPS=OFF -DBUILD_TESTING=OFF -DBUILD_PYTHON_BINDINGS=OFF \
        -DBUILD_JAVA_BINDINGS=OFF -DBUILD_CSHARP_BINDINGS=OFF -DBUILD_DOCS=OFF -DENABLE_IPO=OFF \
        -DGDAL_USE_EXTERNAL_LIBS=OFF -DGDAL_USE_INTERNAL_LIBS=ON \
        -DGDAL_USE_ZLIB=ON -DGDAL_USE_ZLIB_INTERNAL=OFF -DZLIB_INCLUDE_DIR="$PREFIX/include" -DZLIB_LIBRARY="$PREFIX/lib/libz.a" \
        -DGDAL_USE_GEOS=ON -DGEOS_DIR="$PREFIX/lib/cmake/GEOS" \
        -DGDAL_USE_SQLITE3=ON -DSQLite3_INCLUDE_DIR="$PREFIX/include" -DSQLite3_LIBRARY="$PREFIX/lib/libsqlite3.a" \
        -DPROJ_DIR="$PREFIX/lib/cmake/proj" -DPROJ_INCLUDE_DIR="$PREFIX/include" -DPROJ_LIBRARY="$PREFIX/lib/libproj.a" \
        -DGDAL_BUILD_OPTIONAL_DRIVERS=OFF -DOGR_BUILD_OPTIONAL_DRIVERS=OFF "${drivers[@]}" \
        -DCMAKE_C_FLAGS="$CFLAGS" -DCMAKE_CXX_FLAGS="$CXXFLAGS"
    cmake --build "$BUILD/gdal" -j "$JOBS"
    cmake --install "$BUILD/gdal"
    done_ gdal-$GDAL_VERSION-tiles
fi

# --- the OpenMP runtime of LLVM --------------------------------------------------------------------------------------
if [ "$EM_OWN_OMP" = 1 ]; then
    echo "the OpenMP runtime: that of Emscripten"
elif ! stamp omp-$LLVM_VERSION; then
    fetch "https://github.com/llvm/llvm-project/releases/download/llvmorg-$LLVM_VERSION/openmp-$LLVM_VERSION.src.tar.xz" openmp.tar.xz
    fetch "https://github.com/llvm/llvm-project/releases/download/llvmorg-$LLVM_VERSION/cmake-$LLVM_VERSION.src.tar.xz" llvm-cmake.tar.xz
    rm -rf "$BUILD/llvm" && mkdir -p "$BUILD/llvm/openmp" "$BUILD/llvm/cmake"
    tar xJf "$SRC/openmp.tar.xz" -C "$BUILD/llvm/openmp" --strip-components=1
    tar xJf "$SRC/llvm-cmake.tar.xz" -C "$BUILD/llvm/cmake" --strip-components=1
    # WebAssembly checks the type of every indirect call: the outlined function of a parallel region is called with
    # its own type (int *, int *, void *...), not through the variadic microtask_t (whose arguments would arrive as a
    # pointer to a buffer: the region would run on the wrong memory)
    python3 - "$BUILD/llvm/openmp/runtime/src/z_Linux_util.cpp" <<'PY'
import sys
p = sys.argv[1]
s = open(p).read()
helper = ("#if KMP_ARCH_WASM\n"
          "template <typename... A> static inline void __kmp_wasm_invoke(microtask_t f, int *g, int *t, A... a) {\n"
          "  ((void (*)(int *, int *, A...))(f))(g, t, a...);\n}\n"
          "#define KMP_WASM_CALL(f, ...) __kmp_wasm_invoke(f, __VA_ARGS__)\n"
          "template <size_t... I> static inline void __kmp_wasm_call_n(microtask_t f, int *g, int *t, void **a, std::index_sequence<I...>) {\n"
          "  ((void (*)(int *, int *, decltype((void)I, (void *)0)...))(f))(g, t, a[I]...);\n}\n"
          "template <size_t N> static inline bool __kmp_wasm_dispatch(microtask_t f, int *g, int *t, int argc, void **a) {\n"
          "  if (argc == (int)N) { __kmp_wasm_call_n(f, g, t, a, std::make_index_sequence<N>{}); return true; }\n"
          "  if constexpr (N > 0) return __kmp_wasm_dispatch<N - 1>(f, g, t, argc, a); else return false;\n}\n"
          "#else\n#define KMP_WASM_CALL(f, ...) (*f)(__VA_ARGS__)\n#endif\n\n")
anchor = "int __kmp_invoke_microtask(microtask_t pkfn, int gtid, int tid, int argc,"
assert anchor in s and "(*pkfn)(&gtid, &tid" in s
s = s.replace(anchor, "#include <utility>\n" + helper + anchor, 1).replace("(*pkfn)(&gtid, &tid", "KMP_WASM_CALL(pkfn, &gtid, &tid")
# (a parallel region with many shared variables has more than the 15 arguments of the switch: up to 64 here)
sw = "  switch (argc) {\n  default:\n    fprintf(stderr, \"Too many args to microtask"
assert sw in s
s = s.replace(sw, "#if KMP_ARCH_WASM\n  if (__kmp_wasm_dispatch<64>(pkfn, &gtid, &tid, argc, p_argv)) return 1;\n#endif\n" + sw, 1)
open(p, "w").write(s)
PY
    rm -rf "$BUILD/omp"
    emcmake cmake -S "$BUILD/llvm/openmp" -B "$BUILD/omp" -G Ninja -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_INSTALL_PREFIX="$PREFIX" -DOPENMP_STANDALONE_BUILD=ON -DLIBOMP_ENABLE_SHARED=OFF \
        -DLIBOMP_OMPT_SUPPORT=OFF -DLIBOMP_USE_HWLOC=OFF -DOPENMP_ENABLE_LIBOMPTARGET=OFF -DLIBOMP_FORTRAN_MODULES=OFF \
        -DOPENMP_ENABLE_OMPT_TOOLS=OFF -DLIBOMP_INSTALL_ALIASES=OFF -DOPENMP_ENABLE_TESTING=OFF \
        -DCMAKE_C_FLAGS="$CFLAGS -DPAGESIZE=65536" -DCMAKE_CXX_FLAGS="$CXXFLAGS -DPAGESIZE=65536"
    # (PAGESIZE: the page of the memory of WebAssembly, 64 KiB; WASI defines it, Emscripten does not)
    cmake --build "$BUILD/omp" -j "$JOBS"
    cmake --install "$BUILD/omp"
    done_ omp-$LLVM_VERSION
fi

# (only what the build of FastHazard needs is kept in a cache: the sources and the build folders can go)
echo "libraries for WebAssembly in $PREFIX:"
ls "$PREFIX/lib"/*.a
