#!/usr/bin/env bash
# Copies the libraries that build_deps.sh made into external/wasm-deps, the prebuilt libraries of the repository, with
# the licence of every library (LICENSES/) and a list of the versions: the WebAssembly build then needs no build of
# them (about 30 minutes). Run it after build_deps.sh, with the same prefix:
#
#   wasm/deps/build_deps.sh build/wasm-deps && wasm/deps/package_deps.sh build/wasm-deps [folder]
#
# The folder: external/wasm-deps for Emscripten 3 (3.1.51, the version of CI), external/wasm-deps-em<major> for a
# newer major version (libraries of one major version do not link with another); cmake/Emscripten.cmake takes the one
# of the Emscripten it builds with.
# What is kept: lib/*.a, lib/cmake (the CMake packages of GDAL, GEOS, PROJ, curl, OpenSSL), include/, share/proj/proj.db.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
PREFIX="$(cd "${1:-$ROOT/build/wasm-deps}" && pwd)"
EM_MAJOR="$(emcc -dumpversion | cut -d. -f1)"
if [ "$EM_MAJOR" = 3 ]; then OUT_DEFAULT="$ROOT/external/wasm-deps"; else OUT_DEFAULT="$ROOT/external/wasm-deps-em$EM_MAJOR"; fi
OUT="${2:-$OUT_DEFAULT}"
B="$PREFIX/build"
[ -f "$PREFIX/lib/libgdal.a" ] || { echo "no libraries in $PREFIX: run build_deps.sh first"; exit 1; }
[ -d "$B/gdal-src" ] || { echo "no sources in $PREFIX/build (the licences are taken from them): run build_deps.sh again"; exit 1; }

rm -rf "$OUT"
mkdir -p "$OUT/lib" "$OUT/share/proj" "$OUT/LICENSES"
cp "$PREFIX"/lib/*.a "$OUT/lib/"
cp -r "$PREFIX/lib/cmake" "$OUT/lib/"
cp -r "$PREFIX/include" "$OUT/"
cp "$PREFIX/share/proj/proj.db" "$OUT/share/proj/"

# the licences, from the sources that were built
L="$OUT/LICENSES"
cp "$B/zlib-src/LICENSE" "$L/zlib.txt"
cp "$B/openssl/LICENSE.txt" "$L/openssl-Apache-2.0.txt"
cp "$B/curl-src/COPYING" "$L/curl.txt"
cp "$B/proj-src/COPYING" "$L/proj.txt"
cp "$B/gdal-src/LICENSE.TXT" "$L/gdal.txt"
cp "$B/geos-src/COPYING" "$L/geos-LGPL-2.1.txt"
cp "$B/gdal-src/frmts/png/libpng/LICENSE" "$L/libpng.txt"
cp "$B/gdal-src/frmts/jpeg/libjpeg/README" "$L/libjpeg-IJG.txt"
cp "$B/gdal-src/ogr/ogrsf_frmts/geojson/libjson/COPYING" "$L/json-c.txt"
# (the OpenMP runtime only when it was built here: newer Emscripten has its own)
OMP_ROW="| OpenMP runtime of LLVM | (that of Emscripten) | |"
if [ -f "$PREFIX/lib/libomp.a" ]; then
    cp "$B/llvm/openmp/LICENSE.TXT" "$L/llvm-openmp-Apache-2.0-with-LLVM-exception.txt"
    OMP_ROW="| OpenMP runtime of LLVM | $(grep -m1 '^LLVM_VERSION=' "$ROOT/wasm/deps/build_deps.sh" | sed -E 's/.*:-([^}]*)[}].*/\1/') | Apache 2.0 with LLVM exception (\`LICENSES/llvm-openmp-*.txt\`) |"
fi
# (libtiff and libgeotiff have their licences in the headers of their sources)
sed -n '1,/\*\//p' "$B/gdal-src/frmts/gtiff/libtiff/tiff.h" > "$L/libtiff.txt"
sed -n '1,/\*\//p' "$B/gdal-src/frmts/gtiff/libgeotiff/geotiff.h" > "$L/libgeotiff.txt"
printf 'SQLite is in the public domain: https://www.sqlite.org/copyright.html\n' > "$L/sqlite.txt"

# (the version built: from the environment when set there, as build_deps.sh takes it, else its default in the script)
v() { local e="${!1:-}"; if [ -n "$e" ]; then echo "$e"; return; fi
      grep -m1 "^$1=" "$ROOT/wasm/deps/build_deps.sh" | sed -E 's/^[^=]*=[$][{][A-Z_]+:-([^}]*)[}].*/\1/; s/^[^=]*=([^ ]*).*/\1/'; }
emver="$(emcc --version | head -1)"
cat > "$OUT/README.md" <<EOF
# Prebuilt libraries for WebAssembly

The libraries of the build of FastHazard for the browser (\`wasm/\`), built by \`wasm/deps/build_deps.sh\` and copied
here by \`wasm/deps/package_deps.sh\`: static libraries for \`wasm32-unknown-emscripten\`, with threads (\`-pthread\`)
and the exceptions of WebAssembly (\`-fwasm-exceptions\`). \`cmake/Emscripten.cmake\` uses them when no other prefix is
given (\`-DFH_WASM_DEPS\`), so the WebAssembly build does not build them (about 30 minutes).

Built with: $emver

| Library | Version | Licence |
|---|---|---|
| zlib | $(v ZLIB_VERSION) | zlib (\`LICENSES/zlib.txt\`) |
| OpenSSL | $(v OPENSSL_VERSION) | Apache 2.0 (\`LICENSES/openssl-Apache-2.0.txt\`) |
| curl | $(v CURL_VERSION) | curl, MIT-style (\`LICENSES/curl.txt\`) |
| SQLite | $(v SQLITE_VERSION) | public domain |
| PROJ | $(v PROJ_VERSION) | MIT (\`LICENSES/proj.txt\`) |
| GEOS | $(v GEOS_VERSION) | LGPL 2.1 (\`LICENSES/geos-LGPL-2.1.txt\`): linked statically, as in the builds of the program; the sources of FastHazard and these scripts let anyone link the module again with another GEOS |
| GDAL | $(v GDAL_VERSION) | MIT, with the notices of its parts (\`LICENSES/gdal.txt\`) |
| libtiff, libgeotiff, libpng, libjpeg, json-c (inside GDAL) | | BSD-style, libpng, IJG, MIT (\`LICENSES/\`) |
$OMP_ROW

This software is based in part on the work of the Independent JPEG Group.

The OpenMP runtime has one change for WebAssembly (in build_deps.sh): the outlined function of a parallel region is
called with its own type, not through a variadic function pointer (WebAssembly checks the type of an indirect call),
with up to 64 arguments (the shared variables of the region; the switch of LLVM stops at 15).

To build them again (a new version, another Emscripten): change \`build_deps.sh\`, then run both scripts and commit
this folder. A very different version of Emscripten may need them built with it.

They do not update themselves: once a month \`.github/workflows/deps-check.yml\` (\`tools/deps/check_deps.py\`) compares
the versions with the newest releases and asks the NVD for known vulnerabilities, and keeps an issue (label
dependencies) with what to do. \`.github/workflows/wasm-deps.yml\` (by hand, with other versions if wanted) builds them
again, tests the build for the browser with them and proposes them in a pull request.
EOF
du -sh "$OUT"
echo "prebuilt libraries in $OUT"
