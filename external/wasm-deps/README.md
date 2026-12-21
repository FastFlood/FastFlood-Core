# Prebuilt libraries for WebAssembly

The libraries of the build of FastHazard for the browser (`wasm/`), built by `wasm/deps/build_deps.sh` and copied
here by `wasm/deps/package_deps.sh`: static libraries for `wasm32-unknown-emscripten`, with threads (`-pthread`)
and the exceptions of WebAssembly (`-fwasm-exceptions`). `cmake/Emscripten.cmake` uses them when no other prefix is
given (`-DFH_WASM_DEPS`), so the WebAssembly build does not build them (about 30 minutes).

Built with: emcc (Emscripten gcc/clang-like replacement + linker emulating GNU ld) 3.1.51-git (c0c2ca1314672a25699846b4663701bcb6f69cca)

| Library | Version | Licence |
|---|---|---|
| zlib | 1.3.1 | zlib (`LICENSES/zlib.txt`) |
| OpenSSL | 3.4.1 | Apache 2.0 (`LICENSES/openssl-Apache-2.0.txt`) |
| curl | 8.12.1 | curl, MIT-style (`LICENSES/curl.txt`) |
| SQLite | 3490200 | public domain |
| PROJ | 9.5.1 | MIT (`LICENSES/proj.txt`) |
| GEOS | 3.13.1 | LGPL 2.1 (`LICENSES/geos-LGPL-2.1.txt`): linked statically, as in the builds of the program; the sources of FastHazard and these scripts let anyone link the module again with another GEOS |
| GDAL | 3.10.3 (with the PMTiles and MVT drivers) | MIT, with the notices of its parts (`LICENSES/gdal.txt`) |
| libtiff, libgeotiff, libpng, libjpeg, json-c (inside GDAL) | | BSD-style, libpng, IJG, MIT (`LICENSES/`) |
| OpenMP runtime of LLVM | 18.1.8 | Apache 2.0 with LLVM exception (`LICENSES/llvm-openmp-*.txt`) |

This software is based in part on the work of the Independent JPEG Group.

The OpenMP runtime has one change for WebAssembly (in build_deps.sh): the outlined function of a parallel region is
called with its own type, not through a variadic function pointer (WebAssembly checks the type of an indirect call),
with up to 64 arguments (the shared variables of the region; the switch of LLVM stops at 15).

To build them again (a new version, another Emscripten): change `build_deps.sh`, then run both scripts and commit
this folder. A very different version of Emscripten may need them built with it.

They do not update themselves: once a month `.github/workflows/deps-check.yml` (`tools/deps/check_deps.py`) compares
the versions with the newest releases and asks the NVD for known vulnerabilities, and keeps an issue (label
dependencies) with what to do. `.github/workflows/wasm-deps.yml` (by hand, with other versions if wanted) builds them
again, tests the build for the browser with them and proposes them in a pull request.

GDAL was built again on 2026-12-21 with its PMTiles and MVT drivers (the vector tiles of rivers, roads and buildings
that the models download; without them a fluvial flood model has no river boundary conditions), with the options of
`build_deps.sh` and the other libraries of this folder as they were: Emscripten 3.1.51 (c0c2ca13) with LLVM 18.1.3
and Binaryen 116. `lib/libgdal.a` and `lib/cmake/gdal/GDAL-targets.cmake` (MVT links SQLite and GEOS) changed.
