[![FastHazard](documentation/image/readme-banner.png)](https://www.fastflood.org)

# FastHazard and FastFlood

[![ci](https://github.com/FastFlood/FastFlood-Core/actions/workflows/ci.yml/badge.svg)](https://github.com/FastFlood/FastFlood-Core/actions/workflows/ci.yml)
[![weekly](https://github.com/FastFlood/FastFlood-Core/actions/workflows/weekly.yml/badge.svg)](https://github.com/FastFlood/FastFlood-Core/actions/workflows/weekly.yml)
[![documentation](https://img.shields.io/badge/documentation-fastflood.github.io-0E2A4E)](https://fastflood.github.io/FastFlood-Core/)
[![online](https://img.shields.io/badge/online-www.fastflood.org-FF6600)](https://www.fastflood.org)

FastHazard is a desktop GIS for natural hazards, built on the FastFlood kernel: fast models for floods, landslides,
wind, heat, hail, drought, coastal flooding, erosion, noise, wildfire and risk, with the data they need, a map with
GIS tools, a scripting language in which everything can be done, and command-line programs of every model.
It is made by Fast Hazard B.V. ([www.fasthazard.com](https://www.fasthazard.com), [www.fastflood.org](https://www.fastflood.org)).

**Online**: the models also run in the browser, for any area on Earth, at [www.fastflood.org](https://www.fastflood.org).

**In the browser (WebAssembly)**: the [full program](https://fastflood.github.io/FastFlood-Core/main/playground/app/) and the
[toolbox](https://fastflood.github.io/FastFlood-Core/main/playground/toolbox/), built from this repository (`wasm/`), run on your
computer in the page; your files stay on your computer.

**Documentation**: [fastflood.github.io/FastFlood-Core](https://fastflood.github.io/FastFlood-Core/), with the guides,
the hazard models, every tool and script function with its parameters and an example, the command line programs, and
the code (building, architecture, a map of the code and the API reference). It is generated from this repository
(`documentation/site/README.md`). Adding a tool of your own: [documentation/adding-a-tool.md](documentation/adding-a-tool.md).

## What is in it

- **Hazard models**: FastFlood (steady state) and FullFlood (dynamic, CPU and GPU), FastSlide, FastWind, FastHeat,
  FastHail, FastDrought, FastCoast, FastTsunami, FastErosion, FastNoise, FastWildfire and FastRisk; each as a
  command-line program (`fastflood`, `fastwind`, ...) and in the application. Tsunamis from earthquakes, landslides
  and craters with global bathymetry and return periods: [documentation/tsunami.md](documentation/tsunami.md).
- **Structures**: levees, walls, buildings, bridges and imported 3D objects that the models flow around, with the loads
  of water and wind on their faces: [documentation/structures.md](documentation/structures.md).
- **The application** (`fh`): a map with raster, vector, tile and PMTiles layers, styles, hillshading and a 3D view;
  a data catalog; tools (hydrology, terrain, statistics, interpolation, 26 GIS tools for vectors and rasters); live
  simulations with history and playback; projects; selection, measuring, profiles, export of maps and figures;
  comparison of maps (swipe, lens, side by side, and the live difference of two rasters on the GPU) and of the runs of a
  model as scenarios (a slider between them, with the change in area and volume); a
  script editor with debugger; the 3D field view (slices, transects, volume rendering); web services (WMS, WMTS, WFS,
  OGC API Features, ArcGIS REST); and an agent that works with your own Claude, OpenAI, Gemini or Mistral account.
- **The scripting language** (AngelScript): maps, vectors, tables, 3D fields (`Field3D`, from NetCDF, HDF5, Zarr and
  multi-band COG) and matrices as values, every tool and model as a function, file names as values
  (`slope.tif = Slope(dem.tif);`). Examples with synthetic data are in `data/examples` (Script > Examples).
- **Data services**: elevation, land use, soils, rainfall, climate and more for any area, with an account
  (official builds only, see below).

## Quick start

A community build from source: [documentation/community-build.md](documentation/community-build.md) has the commands
for Linux, macOS and Windows. In short, on Ubuntu:

```bash
sudo apt-get install -y build-essential cmake ninja-build libgdal-dev libproj-dev libcurl4-openssl-dev libssl-dev \
    libopencv-dev zlib1g-dev xorg-dev libgl1-mesa-dev
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release && cmake --build build && ./build/app/fh
```

## Building

CMake 3.21 or newer, Ninja (or make) and a C++20 compiler (MinGW-w64 GCC in the MSYS2 UCRT64 shell on Windows, GCC
or Clang on Linux and macOS). The same commands on every platform, from the folder of this repository:

```bash
# configure (once; again after changing options)
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DFH_ALL_TESTS=ON -DFH_ALL_PACKAGES=ON

# build
cmake --build build --target build_all        # everything: all programs, then the tests, then the packages
cmake --build build                           # only the programs
cmake --build build --target fh               # one program (fh, fastflood, fhscript, ...)
```

`build_all` stops at the first step that fails, so no packages are made when a test fails (`cmake/BuildAll.cmake`).
The programs are in `build/app`, the packages in `build/packages`. A Debug build: `-DCMAKE_BUILD_TYPE=Debug` in another
folder (`-B build-debug`). Delete a build folder made by another machine or an older checkout before configuring:
its CMake cache keeps the old paths.

Dependencies: GDAL (with PROJ), libcurl, OpenSSL, OpenMP (optional), OpenGL and GLFW (the application), OpenCV
(optional), from the system (package manager, MSYS2, Homebrew, vcpkg, conda), found with `find_package`. `external/` in
this repository holds only third-party source code and header-only libraries (ImGui, NanoGUI, GLFW, Eigen, ...), built
with the programs. There are no prebuilt libraries here: those of the official builds are in `external/` of the private
repository FastFlood-Core-Private (below).

Useful options: `FF_HAS_VISUAL` (the application), `FH_BUILD_TESTS`, `FH_GUI_CONSOLE` (Windows: keep a console window
with the application).

### Official and community builds

This repository builds a **community build**: all models, tools and the application. It runs without a key, with your
own data; signed in to an account in the application, or with a key (`-key`) for the programs, it gets the data of
the FastHazard services like an official build (the servers check every request). The installers, the branding and
the salt of the data tokens of the official builds are in the private repository FastFlood-Core-Private, with the
prebuilt static libraries of the official programs.
Checked out next to this repository (`../FastFlood-Core-Private`), or given with `-DFH_PRIVATE_DIR`, the same CMake
makes the official build (`-DFH_FORCE_COMMUNITY_BUILD=ON` for a community build anyway). The first line of the
configure output says which build it is.

```bash
# with ../FastFlood-Core-Private next to this folder: the official build, the same commands as above
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DFH_ALL_TESTS=ON -DFH_ALL_PACKAGES=ON
cmake --build build --target build_all        # programs, tests, installers and archives
cmake --build build --target release          # the release: installers, archives, AppImage, checksums

# the prebuilt static libraries in FastFlood-Core-Private/external (the default on Windows; on Linux for self-contained programs)
cmake -S . -B build-static -G Ninja -DCMAKE_BUILD_TYPE=Release -DUSE_BUILTIN_EXTERNAL_BINS=ON -DFH_ALL_TESTS=ON -DFH_ALL_PACKAGES=ON
cmake --build build-static --target build_all
```

## Testing

```bash
cmake --build build --target check            # all tests
ctest --test-dir build -L unit                # labels: unit, feature, smoke, app, key
fh -run script.as                             # a script in the application; exit code 0 when it ended well
```

See [test/README.md](test/README.md).

## Validation

The models are tested against exact solutions, laboratory tests and real disasters: floods, tsunamis, coasts, landslides, wildfires, heat, drought, hail, noise, wind, and Hurricane Maria on Dominica with several of them at once. Everything is in [`validation/`](validation/README.md): the cases, their input data, the figures, and also what does not agree yet.

[![A square for every case](validation/results/overview.png)](validation/results/RESULTS.md)

- [Results per hazard](validation/results/RESULTS.md), with maps and plots and every case explained
- [Examples](validation/examples/README.md) to run the same simulations yourself, on the command line or with a script
- [What the validation repaired](validation/FIXES.md)

## Documentation

- [ARCHITECTURE.md](ARCHITECTURE.md): the structure of the code and its philosophy
- the README of every module (`app/`, `visualization/`, `scripting/`, `model/`, ...)
- the help of the application (F1; the Reference group of the Script tab), made from `data/docs/*.json` and the descriptions that the
  functions register themselves; `tools/docs` exports it
- `data/examples`: example scripts with synthetic data
- [CONTRIBUTING.md](CONTRIBUTING.md), [CONTRIBUTORS.md](CONTRIBUTORS.md), [CODE_OF_CONDUCT.md](CODE_OF_CONDUCT.md),
  [SECURITY.md](SECURITY.md), [documentation/community-build.md](documentation/community-build.md), [styleguide.md](styleguide.md)

## Building a release

One target makes every package of the platform, with the version in the file names (the programs inside keep their
names: `fh`, `fastflood`, ...), and `SHA256SUMS.txt`:

```
cmake -S . -B build-release -DCMAKE_BUILD_TYPE=Release
cmake --build build-release --target release        # release_all: the tests first
```

| Platform | Packages in `build-release/packages` |
|----------|---------------------------------------|
| Windows | `FastHazard-<version>-win64.exe` (installer, needs NSIS) and `FastHazard-<version>-win64.zip` |
| Linux | `FastHazard-<version>-<arch>.AppImage` (one file for every distribution), `.tar.gz`, `.zip`, `.deb` (and `.rpm` with rpmbuild) |
| macOS | `FastHazard-<version>-macos-<arch>.dmg` and `.zip` |

The AppImage needs appimagetool: it is used when found, else downloaded once into `build-release/tools`
(`-DFH_APPIMAGETOOL=<path>`, or `-DFH_RELEASE_APPIMAGE=OFF`). Users run it with `chmod +x FastHazard-*.AppImage`; on
distributions without FUSE 2 with `--appimage-extract-and-run`; other programs with `--program fastflood ...`.

Cross compilation: toolchain files in `cmake/toolchains/` for Windows from Linux (MinGW-w64), Linux ARM 64 and macOS
(osxcross), each with the commands at its top. The libraries of the program must be there for the target (a sysroot).

Pre-built AI models are not in the packages: `data/models/catalog.json` lists them with their links, licences and
checksums, and they are downloaded on their first use into the folder `models` next to the program (or of the user).

## External libraries and their licences

All third-party code keeps its own licence; the full list, the licence texts and a review are in
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

| Library | Use | Licence | Kind |
|---------|-----|---------|------|
| AngelScript, asbind20 | scripting language and its bindings | zlib (changed copy), MIT | source in `external/` |
| Dear ImGui, ImPlot, ImGuiColorTextEdit | interface, charts, script editor | MIT | source in `external/` |
| NanoGUI, NanoVG, GLFW, glad | window, vector drawing, OpenGL | BSD 3-clause, zlib, zlib, MIT | source in `external/` |
| NanoSVG | SVG icons (map and figures) | zlib | header only |
| nanoflann | k-d trees (point clusters, nearest neighbours, outliers) | BSD 2-clause | header only |
| MiniDNN | convolutional networks (ClassifyCNN) | MPL 2.0 (unchanged) | header only |
| tinygltf | 3D models (glTF export and import) | MIT | header only |
| cpp-httplib | the server of maps, APIs and dashboards | MIT | header only |
| Leaflet | maps of the dashboards (loaded by the browser) | BSD 2-clause | not shipped |
| AI models (`data/models/catalog.json`) | downloaded on request | per model (in the catalog) | not shipped |
| stb_image, stb_image_write, stb_truetype | images, fonts | MIT / public domain | header only |
| PDFGen | PDF export | Unlicense | source in `external/` (extended) |
| Eigen | linear algebra | MPL 2.0 (unchanged) | header only |
| nlohmann/json, simdjson | JSON | MIT; Apache 2.0 or MIT | header only / source |
| CHOC, gzip-hpp, Statistics Tool Box | utilities, compression, statistics | ISC, BSD 2-clause, Unlicense | header only |
| earcut.hpp, jc_voronoi, BS::thread_pool, quickpool, CTPL | triangles, Voronoi, threads | ISC, MIT, MIT, MIT, Apache 2.0 | in the source tree |
| GDAL/OGR, PROJ | raster and vector formats, projections | MIT | linked |
| GEOS | geometry (through GDAL) | LGPL 2.1+ | linked |
| libcurl, OpenSSL | downloads, secure connections | curl, Apache 2.0 | linked |
| OpenCV (core, imgproc) | optional image processing | Apache 2.0 | linked (optional) |
| Compression, image and database libraries of GDAL | zlib, zstd, libtiff, libjpeg, libwebp, HDF5, SQLite, ... | permissive or LGPL, see the notices | linked |
| GoogleTest | tests | BSD 3-clause | tests only |
| Inter, Lucide | font, icons | SIL OFL 1.1, ISC | `data/fonts/` |

New dependencies are header-only (or system libraries) under a permissive licence (zlib, MIT, BSD, ISC, Boost,
Apache 2.0, public domain), or MPL 2.0 when used unchanged. Static builds on Linux link a few GPL libraries through
GDAL, libtiff and libcurl that should be left out of distributed programs; see the review in the notices.

## Licence

The source code is available under the **PolyForm Noncommercial License 1.0.0** ([LICENSE](LICENSE)): free for any
noncommercial purpose (personal use, study, research and teaching, and use by charities, educational and public
research institutions and government bodies), including changes and distribution under the same terms. Commercial use
needs a licence agreed with Fast Hazard B.V. (info@fasthazard.com). The licence covers only the work of Fast Hazard B.V.:
the third-party code and data in this repository (`external/`, `data/fonts/`) are not ours, are included only for build and runtime
compatibility, and keep their own licences ([THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)). The official binaries come with their own end user licence
agreement.

Results of the models are estimates with uncertainty; they support, and do not replace, professional judgement.
