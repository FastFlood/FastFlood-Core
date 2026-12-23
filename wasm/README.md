# FastHazard in the browser (WebAssembly)

FastHazard compiled with [Emscripten](https://emscripten.org) to WebAssembly: the same C++ as the program (GDAL, PROJ,
GEOS, the tools, the scripting language, the interface), nothing rewritten, running in a page on all the cores of the
computer, with nothing to install. Two pages:

- **Toolbox** (`toolbox/`): the algorithms on a map of [MapLibre](https://maplibre.org). Add layers from the example
  data, local files (open them, or drop them anywhere; shapefiles as their parts or zipped) or the web (`https://`,
  `s3://`, `gs://`, `az://`: the server has to allow other pages, CORS). Run any of the 400+ tools as a form, or a
  script; their progress shows while they run and they can be stopped; their results come back as layers and in the
  history. Export a layer as GeoTIFF, cloud optimized GeoTIFF, GeoPackage, GeoJSON or a zipped shapefile. Base maps
  without keys: OpenStreetMap, OpenTopoMap, Esri imagery and topography, the Sentinel-2 cloudless mosaic of EOX, or
  none. Layers are ordered by dragging (mouse or finger); a raster gets its colours from a ramp to tap, reversed or
  not, linear or logarithmic, in a range chosen on its histogram or typed, with what is outside it hidden or not, and
  relief; a vector its colour, line and fill. On a phone the panels are a sheet below the map.
- **Program** (`app/`): the FastHazard program itself, its window drawn by WebGL 2 in the page.

Not in the browser: the GPU solvers (compute shaders: WebGL 2 has none). The hazard models with the data of the whole
world run at [www.fastflood.org](https://www.fastflood.org).

## Run it

```bash
wasm/run.sh            # Linux        (toolbox | app: straight to one of the pages)
wasm/run.command       # macOS        (also a double click in Finder)
wasm\run.bat           # Windows      (also a double click)
```

They build what changed (the first time takes a while), serve `build-wasm/wasm` on http://localhost:8000 with the
headers threads need, and open the browser (`run.py --help`: port, build folder, `--no-build` to serve the build as it
is, `--build-only`). Emscripten is activated when it is not yet (`tools/wasm/activate_emsdk`: the emsdk in `EMSDK`,
`~/emsdk`, `C:\emsdk` or next to this repository); CMake and Ninja must be on the PATH (`python -m pip install cmake
ninja`). Any static server works too: the pages make themselves cross-origin isolated (`coi-serviceworker.js`). The
Android app is built and run the same way: `android/run.sh` or `android\run.bat` (android/README.md).

## Build

```bash
# Emscripten (once): https://emscripten.org/docs/getting_started/downloads.html
git clone https://github.com/emscripten-core/emsdk && cd emsdk && ./emsdk install 3.1.51 && ./emsdk activate 3.1.51
source ./emsdk_env.sh && cd ..

# FastHazard (the libraries for WebAssembly are prebuilt in external/wasm-deps, external/wasm-deps-em7: see below;
# run.py builds them first when they are missing)
emcmake cmake -S . -B build-wasm -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-wasm --target fasthazard_web fasthazard_app

# the tests (node): a script, a tool and a raster; every example of the documentation
node wasm/smoke_test.mjs build-wasm/wasm/toolbox
node wasm/run_examples.mjs build-wasm/wasm/toolbox [part of a title]
```

`build-wasm/wasm` is then what is served: `index.html` (the choice), `toolbox/` (its page, `fasthazard.js` and
`.wasm`, the example data in `data/`, `proj/proj.db`, the country map in `country/`, `examples.json`) and `app/` (its page, `fasthazard_app.js`,
`.wasm` and `.data`: the example data, `proj.db` and the country map packed; and the models module, `fasthazard_models.js` and `.wasm`).

## The libraries for WebAssembly

The program links zlib, OpenSSL, curl, SQLite, PROJ, GEOS, GDAL and the OpenMP runtime of LLVM, built for
WebAssembly with threads and the exceptions of WebAssembly. They are prebuilt in the repository, one folder per major
version of Emscripten, because libraries of one major version do not link with another:

| Folder | Emscripten | Made by |
|---|---|---|
| `external/wasm-deps` | 3 (3.1.51, as CI) | the workflow `wasm-deps` (Actions > wasm-deps > Run workflow, with "pull request") |
| `external/wasm-deps-em7` | 7 (7.0.5, as the Android app) | `deps\build_deps.bat 7.0.5` on Windows (in WSL), or `build_deps.sh` + `package_deps.sh` |
| `build/wasm-deps` | any | your own `deps/build_deps.sh` (taken before the others when it is there) |

`cmake/Emscripten.cmake` takes the folder of the Emscripten it builds with (`-DFH_WASM_DEPS=<folder>` to choose one),
and warns at the configuration when its GDAL can not read vector tiles.

**GDAL needs its PMTiles and MVT drivers.** The models download rivers, waterways, roads and buildings as PMTiles
archives of Mapbox Vector Tiles, which GDAL reads with its PMTiles and MVT drivers. Without them every archive fails
("This GDAL has no PMTiles or MVT driver" in the log of a run): a fluvial flood model then has no rivers and so no river
boundary conditions, and the other models no roads or buildings. `deps/build_deps.sh` builds GDAL with
`-DOGR_ENABLE_DRIVER_MVT=ON -DOGR_ENABLE_DRIVER_PMTILES=ON` (MVT needs SQLite, built with it; PMTiles is not built with
MVT unless asked for, the optional drivers being off). A prefix with an older GDAL gets GDAL built again (the stamp
`.gdal-<version>-tiles`); the other libraries stay.

**`run.py` checks them before every build** (`run.bat`, `run.sh`, `android\run.bat` all go through it): when the
folder of the active Emscripten is missing, or its GDAL lacks those drivers, it builds the libraries and puts them there
first, then configures `build-wasm` with them:

- Windows: in WSL (`deps/build_deps_wsl.sh`): its own emsdk of the same version in `~/.fasthazard/emsdk` of Linux,
  the build in `~/.fasthazard/wasm-deps/<version>` (on the disk of Linux: much faster than a Windows folder), then
  copied into the repository by `package_deps.sh`. WSL is needed once: as administrator `wsl --install -d Ubuntu`,
  restart. The first time about an hour; a second time only what is missing (GDAL again: about 20 minutes).
- Linux and macOS: with the Emscripten that is active, in `~/.fasthazard/wasm-deps/<version>`, then copied.

`--no-deps` skips this (the build then warns). To build them by hand:

```bash
# Windows (in a terminal, Emscripten 7 as the Android app; WSL does the work)
wasm\deps\build_deps.bat 7.0.5

# Linux, macOS, WSL: with the Emscripten of that version active (emsdk activate <version>)
wasm/deps/build_deps.sh ~/.fasthazard/wasm-deps/7.0.5      # zlib ... GDAL, the OpenMP runtime
wasm/deps/package_deps.sh ~/.fasthazard/wasm-deps/7.0.5    # into external/wasm-deps-em7, with the licences
```

Then commit the folder (`external/wasm-deps-em7`), so other computers and CI need no build of them. To check a folder:
`grep -c RegisterOGRPMTiles external/wasm-deps-em7/lib/libgdal.a` and the same for `RegisterOGRMVT` (1 or more: the
driver is there). Delete `build-wasm`
once when its configuration points at a folder that has changed version (`run.py` configures again by itself when the
folder differs).

## The hazard models of the program

On a computer every model is a program of its own. In the browser and the Android app no program can be started, so
the models are one module, `fasthazard_models` (`fhmodels.cpp`: its first argument names the model, the functions are
those of the programs, `app/models/hazardmodelentries.h`), and every run is a worker of its own with that module:

```
 program thread (CLIRunProgram) --ProcessRunner--> processrunweb.cpp --fhModels.start--> app/models.js (page)
                                <--lines, end------                   <--fh_webprocess_*-- worker: the module, the files
                                                                                           of the run, callMain
```

The page copies the folder of the run and the files named in the arguments into the worker, and the files the model
wrote back; a run is stopped by ending its worker. The program finds the module when the page sets `FH_MODELS`.
With `-DFH_WASM_APP_MODELS=ON` the program also has the models itself, to run them in its own memory when chosen in
the settings of the models (as FastHazard on a computer can, `common/ffrun.h`).

## How the toolbox fits together

```
 page (app.js)  --postMessage-->  worker (worker.js)  --fh_post-->  engine thread (fasthazard_web.cpp)
    MapLibre, layers,               the module, its file             the commands, one after the other; the tools
    tools, script  <--answers----   system, fetch        <--fhAnswer, start and join threads of their own
                   <--progress-----                     <--fhEvent--  (print, progress)
```

Every part has one job, and each fact is in one place:

| File | What it is |
|---|---|
| `fasthazard_web.cpp` | the module of the toolbox: the commands (`Dispatch`, documented at the top of the file), the engine thread, the events, `fh_cancel` |
| `toolbox/fhclient.js` | the commands as promises (`post`, `json`): shared by the worker of the page and by node |
| `toolbox/worker.js` | loads the module and the example data; passes the commands of the page on, in order; reads and writes the file system; downloads |
| `toolbox/app.js` | the page: the map, layers (style, stats, attributes and classes, selection), tools, script, history, export, progress |
| `toolbox/raster.js` | the colours of rasters: ramps, classes, the guess of the right one, relief, the picture |
| `toolbox/stats.js` | the statistics of the layers: raster values and classes, the fields of vectors, lengths and areas |
| `toolbox/index.html`, `toolbox/style.css` | the layout and the house style; `toolbox/vendor/`: MapLibre GL JS 4.7.1 (BSD-3) |
| `app/index.html` | the page of the program: the canvas, the start screen |
| `glfw_web.cpp` | the window of the program follows the size of the page |
| `fhmodels.cpp`, `app/models.js` | the models module and the workers of its runs (see above); `../util/platform/processrunweb.cpp` the side of the program |
| `app/touch.js` | fingers as the mouse, two fingers on the map as `fhGesture` (pan and zoom together, the 3D view turned and tilted); the keyboard of a phone, and what its password manager fills in for the sign-in |
| `index.html`, `coi-serviceworker.js` | the choice of the two pages; cross-origin isolation (threads need `SharedArrayBuffer`) on hosts that can not send the headers, such as GitHub Pages ([coi-serviceworker](https://github.com/gzuidhof/coi-serviceworker), MIT) |
| `run.py`, `run.sh`, `run.command`, `run.bat` | build when needed, serve, open |
| `CMakeLists.txt` | the targets `fasthazard_web`, `fasthazard_app` and `fasthazard_models`, with what they share in `fh_wasm_module` (threads, memory, network, the files of the page) |
| `../cmake/Emscripten.cmake` | everything else that differs from a desktop build: the libraries, max compatibility, threads, exceptions, OpenMP, GEOS, WebGL, GLFW and ImGui for GL ES |
| `fhwebnet.cpp` | libcurl over the fetch of the browser (`--wrap`): the downloads of the code work unchanged |
| `weaken_omp_locks.py` | makes the locks of `omp critical` weak symbols before the link (wasm-ld refuses them as duplicates) |
| `examples.py`, `manifest.cmake` | `examples.json` (the examples of the documentation that run on the example data) and `data/files.json` |
| `fhnode.mjs`, `smoke_test.mjs`, `run_examples.mjs` | the module under node, for the CI |
| `deps/build_deps.sh`, `deps/package_deps.sh` | the libraries (zlib, OpenSSL, curl, sqlite, PROJ, GEOS, GDAL with its PMTiles and MVT drivers, the OpenMP runtime of LLVM), built and copied with their licences to `external/wasm-deps` (Emscripten 3) or `external/wasm-deps-em<major>`; on Windows `deps\build_deps.bat [version]` does both in WSL; `run.py` does it when they are missing or GDAL can not read vector tiles (see "The libraries for WebAssembly") |

**Adding a command** (something the toolbox asks of the C++): a function and a line in `Dispatch` in
`fasthazard_web.cpp`, a line in `handle` in `toolbox/worker.js`, and `request('name', {...})` in `app.js`. Long work
calls `ctx.Progress` (tools) and is shown and stopped by the page without anything more.

## Starting fast

- **Kept in the browser.** The service worker of the pages (`coi-serviceworker.js`, which also gives the headers
  threads need) keeps the module, its data, the database of projections and the example data in the browser
  (`fh-cache.js`, Cache Storage), under the version of the build (`module-version.txt`, the hash of the `.wasm`,
  written by `module_version.cmake`). A second visit starts without downloading them (locally about 10 s to 2.5 s);
  a new build is fetched once and the old one removed. Only where the service worker runs: a server that sends the
  isolation headers itself (`run.py`) has none, and gets nothing from it.
- **Compressed on the wire.** GitHub Pages compresses with gzip; `run.py` too (brotli when the brotli package is
  installed): the toolbox module goes from 38 MB to about 11 MB.
- **One module per page.** The toolbox and the program are separate modules: a page loads only its own.
- Not done: splitting a module in parts loaded when needed (side modules of Emscripten with threads are fragile), and
  the example data of the program (`fasthazard_app.data`) loaded on demand instead of with the module.

## Memory

A page gives the module at most 4 GB (`-sMAXIMUM_MEMORY=4GB`, the most 32-bit WebAssembly addresses). It starts
with 256 MB and grows with what it needs: only that is taken. A shared memory reserves the address space of its
maximum, which some devices refuse (a 32-bit Android WebView, an older Safari), so the page makes the memory itself
(`Module.wasmMemory`): 4 GB, else 2 GB, else 1 GB, and tells the module its limit (`FH_MEMORY_LIMIT` in the app, the
memory request of the toolbox). The files added to the toolbox are kept in the page besides. So the toolbox refuses
files over 1.2 GB (2 GB with 4 GB of memory) with a message (a cloud optimized GeoTIFF from the web is the way for large rasters), shows the memory the module has taken on
the status (its tooltip), warns when it is above 85 %, and turns "out of memory" into what to do (a smaller area, a
coarser resolution, the program on the computer). The program in the page knows its limit too
(`fhplatform::Caps().memory_limit`). Later: 64-bit WebAssembly (`-sMEMORY64`, in Chrome and Firefox since 2025) lifts
the 4 GB ceiling, but needs every library of `external/wasm-deps` built for it, and Safari does not have it yet.

## What is different in WebAssembly, and where

All of it is switched on by the compiler or by `cmake/Emscripten.cmake`; the code of the program is the same, and the
desktop builds behave as before.

**Scripts calling C++.** AngelScript calls C++ natively, with code of its own for every processor; WebAssembly has
none, so there every function is called through the generic convention. `scripting/fhscriptcall.h` makes those wrappers
at compile time from the same registrations:

```cpp
engine->RegisterGlobalFunction("Map@ Slope(const Map &in)", FH_SCRIPT_FUNCTIONPR(Slope,(const Map &),Map *));
// native:   asFUNCTIONPR(Slope,(const Map &),Map *), asCALL_CDECL
// generic:  asFUNCTION(fhscriptcall::CDecl<static_cast<Map *(*)(const Map &)>(Slope)>::Call), asCALL_GENERIC
```

The CMake option `FH_MAX_COMPATIBILITY` (always on for Emscripten) switches a desktop build to the generic calls too:
the CI builds and tests Linux that way (`linux-portable`), so a registration that would fail in the browser fails there
first. `tools/wasm/convert_script_registrations.py --check` (in the CI) fails when a native-only registration is added.

**Threads.** Everything is compiled with `-pthread`. A module makes a pool of workers at the start (the cores and four
more, at least 8; more are made when the tools need them), each with 8 MB of stack as on Linux; memory grows up to
2 GB (shared memory reserves its maximum, and phones refuse more). The thread that
loaded the module never waits: Emscripten gives the workers of threads that end back to the pool, and frees their
memory, on that thread, so a call that blocked it would run out of workers and memory after a few tools. Hence the
engine thread of the toolbox, and the frames of the program as callbacks of the browser (below).

**The main loop of the program.** On the desktop the frames run on a thread of their own and the input on the main
thread. `FFApp::Frame()` (`app/fh/app.cpp`) is one frame; the desktop thread calls it in its loop, as before, and in
the browser `FFApp::MainLoop` hands it to `emscripten_set_main_loop`, so the browser calls it for every frame of the
display and gives the input to GLFW in between. `main` then returns (`app/fh/main.cpp`); the program keeps running.

**OpenMP.** The `#pragma omp` loops run in parallel with the OpenMP runtime of LLVM, built for WebAssembly by
`deps/build_deps.sh` with one change (the outlined function of a parallel region is called with its own type, as
WebAssembly checks the type of an indirect call; up to 64 shared variables).

**Shaders.** `visualization/gl/glslportable.h` rewrites the desktop GLSL of the program (330 to 430) for GLSL ES 3.00
as it reaches the driver (glad's `glShaderSource` and `glLinkProgram` are replaced by `InstallPortableShaders()` after
glad is loaded): version and precisions, interface blocks as single variables, the values of uniforms set after the
link, double as float, the functions of old GLSL. The shaders compile and link in the WebGL 2 of Chrome
(`test/test_glslportable.cc` keeps what GLSL ES refuses out of them); desktop builds are unchanged. ImGui uses its own
GL ES 3 backend (`IMGUI_IMPL_OPENGL_ES3`).

**Network.** libcurl is linked with `-Wl,--wrap` of its transfer functions to `fhwebnet.cpp`, which does them with
synchronous XMLHttpRequest (allowed in workers). Only servers that allow other pages (CORS) can be read, unless the
requests go through a proxy that makes them itself (`fhWebRoute` in `app/index.html`, `RouteOf` in `fhwebnet.cpp`):

- the Android app does: its page asks `/__fhproxy?u=<address>` on its own site and the app makes the request
  (`MainActivity.kt`), the body of a POST along in the header `X-FH-Body` (Android does not show the app bodies);
- a website can name a proxy of its own, which takes the escaped address after its own address and answers with CORS:
  `<meta name="fh-web-proxy" content="https://proxy.example.com/?url=">` in `app/index.html`.

**Files.** A page can not wait for the file picker: `openFileDialog` opens the picker of the browser and returns at
once; the chosen files are copied to `/uploads` and come in a later frame, to the function of `openFileDialogThen`
or else opened as data. A save dialog returns a path in `/downloads`, and the file is handed over once written: a
download, or the "save as" of Android (`util/platform/filedialog.h`, `window.fhDownload` in `app/index.html`).

## The flood model for fastflood.org (`fastflood_wasm.cpp`)

The older module of the website: the flood model and a set of terrain algorithms with a C interface. It needs OpenCV
(core, imgproc) built for WebAssembly, which is not part of this repository: build it with Emscripten
(`python opencv/platforms/js/build_js.py build_wasm --build_wasm`) or use your own copy.

```bash
# in an Emscripten environment (emsdk_env), from this folder
OPENCV_WASM=/path/to/opencv-wasm ./build_wasm.sh        # Linux, macOS
set OPENCV_WASM=C:\path\to\opencv-wasm && build_wasm.bat # Windows
```

`OPENCV_WASM` is a folder with the OpenCV headers (`opencv2/...`) and `libopencv_core.a`, `libopencv_imgproc.a`
(directly in it, or in its `lib/`). The output is `fastflood.js`, `fastflood.wasm` and `fastflood.worker.js` here.
The official builds use the prebuilt OpenCV of FastFlood-Core-Private (`external/wasm`).
