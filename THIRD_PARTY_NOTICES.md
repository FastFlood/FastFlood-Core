# Third-party notices

FastHazard includes or uses the components below. **They are not the work of Fast Hazard B.V.**: they keep their own
licences, the licence of FastHazard ([LICENSE](LICENSE)) does not apply to them, and they are included only so the
programs build and run with the versions they were made for (build and runtime compatibility). The licence texts are in the folders
of the components (`external/`, `data/fonts/`) or in the header of the file named. Linked libraries are listed with
the licence of the project that makes them; check it against the exact version and package that a build links.

## 1. Source code in this repository

Compiled into the programs; header-only unless a source file is named.

| Component | Where | Use | Licence | Licence text |
|-----------|-------|-----|---------|--------------|
| AngelScript 2.39 (Andreas Jönsson) | `external/angelscript` | the scripting language | zlib (changed copy, marked as the licence asks) | `external/angelscript/LICENSE.txt` |
| asbind20 (HenryAWE) | `external/asbind20` | bindings of the scripting language | MIT | `external/asbind20/LICENSE` |
| CHOC (Julian Storer) | `external/choc` | utilities | ISC | `external/choc/LICENSE.md` |
| pybind11 3.0.1 (Wenzel Jakob) | `external/pybind11` | the optional Python package (python/, FH_PYTHON) | BSD 3-clause (unchanged headers) | `external/pybind11/LICENSE` |
| Jolt Physics (Jorrit Rouwe) | `external/jolt` | the rigid bodies of the experimental multi-hazard system (option FH_EXPERIMENTAL; the library folder only, commit in `VERSION.txt`) | MIT | `external/jolt/LICENSE` |
| Dear ImGui (Omar Cornut) | `external/imgui` | the interface | MIT (changed copy: in `imgui_widgets.cpp` the text field being edited gets a border, marked "FastHazard:") | `external/imgui/LICENSE.txt` |
| ImGuiColorTextEdit | `external/imguitexteditor` | the script editor | MIT | `external/imguitexteditor/LICENSE` |
| ImPlot | `external/implot` | charts | MIT | `external/implot/LICENSE` |
| Eigen | `external/eigen` | linear algebra | MPL 2.0 (unchanged files) | `external/eigen/COPYING.MPL2` |
| glad | `external/glad` | OpenGL loader | MIT; generated code public domain / CC0; `khrplatform.h` Khronos (MIT style) | `external/glad/LICENSE` |
| GLFW | `external/glfw` | windows and input | zlib | `external/glfw/LICENSE.md` |
| NanoGUI (Wenzel Jakob) | `external/nanogui` | the window | BSD 3-clause | `external/nanogui/LICENSE.txt` |
| NanoVG, fontstash (Mikko Mononen) | `external/nanovg` | vector drawing, fonts | zlib | `external/nanovg/LICENSE.txt` |
| stb_image, stb_image_write, stb_truetype (Sean Barrett) | `external/nanovg` | images, fonts | MIT or public domain (your choice) | end of each file |
| NanoSVG (Mikko Mononen) | `external/nanosvg` | SVG icons of points, on the map and in figures | zlib | `external/nanosvg/LICENSE.txt` |
| nanoflann v1.9.0 (Jose Luis Blanco, Marius Muja, David Lowe) | `external/nanoflann` | k-d trees: clusters, nearest neighbours, spatial outliers of points | BSD 2-clause | `external/nanoflann/COPYING` |
| MiniDNN (Yixuan Qiu) with cnpy (Carl Rogers) | `external/minidnn` | convolutional neural networks (ClassifyCNN) | MPL 2.0 (unchanged files); cnpy MIT | `external/minidnn/LICENSE.MPL2`, header of `Utils/cnpy.h` |
| tinygltf v2.9.7 (Syoyo Fujita and others) | `external/tinygltf`, implementation in `visualization/fhmodel3d.cpp` | 3D models (glTF) export and import | MIT | `external/tinygltf/LICENSE` |
| tinyobjloader v2 (Syoyo Fujita and others) | `external/tinyobjloader`, implementation in `visualization/fhstructureio.cpp` | 3D objects (Wavefront OBJ) import for structures | MIT | `external/tinyobjloader/LICENSE` |
| cpp-httplib v0.64.0 (Yuji Hirose) | `external/httplib`, implementation in `visualization/fhserver.cpp` | the server of maps, features, files, APIs and dashboards | MIT | `external/httplib/LICENSE` |
| PDFGen | `external/pdfgen` | PDF export (`pdf_add_content` and stroke transparency added for FastHazard) | Unlicense (public domain) | `external/pdfgen/LICENSE` |
| nlohmann/json | `external/json`, `util/json.hpp` | JSON | MIT | `external/json/LICENSE.MIT`, header of the file |
| simdjson | `util/simdjson.h`, `.cpp` | fast JSON | Apache 2.0 or MIT | header of the file |
| gzip-hpp (Mapbox) | `external/gzip` | compression | BSD 2-clause | `external/gzip/LICENSE.md` |
| Statistics Tool Box (Gerben Voshol) | `external/stats` | statistical tests | Unlicense (public domain) | `external/stats/LICENSE` |
| earcut.hpp (Mapbox) | `geospatial/shape/triangulate.h` | triangles of polygons | ISC | see below |
| jc_voronoi (Mathias Westerdahl) | `geospatial/shape/voronoi.h` | Voronoi diagrams | MIT | header of the file |
| BS::thread_pool (Barak Shoshany) | `common/threading/threadpool.h`, `BS_thread_pool_utils.hpp` | threads | MIT | header of the file |
| quickpool (Thomas Nagler) | `common/threading/quickpool.hpp` | threads | MIT | header of the file |
| CTPL (Vitaliy Vitsentiy) | `common/threading/ctpl_stl.h` | threads | Apache 2.0 | header of the file |

earcut.hpp, ISC licence: Copyright (c) 2015, Mapbox. Permission to use, copy, modify, and/or distribute this software
for any purpose with or without fee is hereby granted, provided that the above copyright notice and this permission
notice appear in all copies. THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL WARRANTIES WITH REGARD TO
THIS SOFTWARE INCLUDING ALL IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE AUTHOR BE LIABLE
FOR ANY SPECIAL, DIRECT, INDIRECT, OR CONSEQUENTIAL DAMAGES OR ANY DAMAGES WHATSOEVER RESULTING FROM LOSS OF USE, DATA
OR PROFITS, WHETHER IN AN ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING OUT OF OR IN CONNECTION
WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.

## 1b. Third-party prebuilt libraries and runtime files of the official builds

These are no longer in this repository (since December 2026): they are in the private repository of the official
builds (FastFlood-Core-Private, folder `external/`) and are linked into, or shipped with, the official programs. The
notices are kept here because they apply to those programs.

Not ours: copies of the files of other projects, kept unchanged so a build links the same versions everywhere. Each
keeps the licence of its project (sections 1 and 2), and its source code is available from that project in the version
named in the file names.

| Folder | What | Project and licence |
|--------|------|---------------------|
| `include`, `include_linux` | headers of the linked libraries (GDAL, PROJ, GEOS, curl, ...) | the projects of section 2 |
| `lib` | Windows libraries (GDAL, PROJ, GEOS, HDF5, OpenCV, libdeflate, tinyxml2, GoogleTest) | the projects of section 2 |
| `lib_linux_x86` | Linux static libraries (including the C library and the copyleft libraries of section 2) | the projects of section 2 |
| `dist` | runtime files: the PROJ grids and database files, `libwinpthread-1.dll` | PROJ (MIT), MinGW-w64 (MIT and ZPL) |
| `wasm` (`opencv2`, `lib_opencv`) | OpenCV headers and its WebAssembly build (with its 3rdparty libraries) | OpenCV (Apache 2.0) |
| `openmp-llvm` (`libomp*.a`) | LLVM OpenMP runtime | LLVM (Apache 2.0 with LLVM exception) |

The libraries under the GPL or LGPL (section 2) ask that whoever distributes them also makes their source code
available: it is the source of the same library and version from its project (or the package collection the binary came
from). Contact info@fasthazard.com if you can not find it.

## 1c. The prebuilt libraries for WebAssembly (`external/wasm-deps`)

The libraries of the build for the browser (`wasm/`), built from their released sources by `wasm/deps/build_deps.sh`
and kept in this repository so that the WebAssembly build need not build them: zlib (zlib), OpenSSL (Apache 2.0),
curl (curl, MIT-style), SQLite (public domain), PROJ (MIT), GEOS (LGPL 2.1, linked statically as in the other builds:
with the sources and `wasm/deps` the module can be linked again with another GEOS), GDAL (MIT, with libtiff, libgeotiff,
libpng, libjpeg and json-c inside it) and the OpenMP runtime of LLVM (Apache 2.0 with LLVM exception; one change for WebAssembly, described
in `external/wasm-deps/README.md`). Their licences are in `external/wasm-deps/LICENSES`; the versions in its README.
This software is based in part on the work of the Independent JPEG Group.

The pages for the browser (`wasm/`) also contain `coi-serviceworker.js` (coi-serviceworker, Guido Zuidhof and
contributors, MIT) and, in the toolbox, MapLibre GL JS 4.7.1 (`wasm/toolbox/vendor`, MapLibre contributors, BSD
3-clause, its licence next to it). The base maps of the toolbox are loaded from their providers when chosen (OpenStreetMap
contributors, OpenTopoMap, Esri, EOX Sentinel-2 cloudless), with their attribution on the map.

## 2. Linked libraries

Static builds (`FF_BUILD_STATIC`, `cmake/BuiltinDeps.cmake`) link the libraries below into the programs; other builds
use the libraries of the system, dynamically. "W" is the Windows list, "L" the Linux list, "both" both.

**Permissive** (keep the notice):

| Library | Build | Licence |
|---------|-------|---------|
| GDAL/OGR | both | MIT |
| PROJ | both | MIT |
| libcurl | both | curl (MIT style) |
| OpenSSL (libssl, libcrypto) | both | Apache 2.0 (OpenSSL 3) |
| libssh2 | W | BSD 3-clause |
| zlib, minizip | both | zlib |
| zstd | both | BSD 3-clause (or GPL 2.0, BSD chosen) |
| bzip2 | both | bzip2 (BSD style) |
| xz / liblzma | L | 0BSD / public domain |
| libdeflate | both | MIT |
| LERC | both | Apache 2.0 |
| libtiff | both | libtiff (BSD style) |
| libjpeg-turbo | L | IJG and BSD 3-clause |
| libwebp, sharpyuv | L | BSD 3-clause |
| libxml2 | W | MIT |
| SQLite | both | public domain |
| SpatiaLite | W | MPL 1.1 / GPL 2.0+ / LGPL 2.1+ (MPL chosen) |
| FreeXL | W | MPL 1.1 / GPL 2.0+ / LGPL 2.1+ (MPL chosen) |
| HDF5 | W | BSD 3-clause style |
| libaec (libsz) | both | BSD 2-clause |
| c-blosc, snappy | L | BSD 3-clause |
| tinyxml2 | W | zlib |
| protobuf | L | BSD 3-clause |
| nghttp2, nghttp3, brotli, libpsl | both | MIT |
| Crypto++ | W | Boost 1.0 |
| LLVM OpenMP (libomp) | W | Apache 2.0 with LLVM exception |
| OpenCV core, imgproc; ADE | both | Apache 2.0 |
| Armadillo | L | Apache 2.0 |
| ARPACK-NG, BLAS, LAPACK | L | BSD 3-clause |
| libgomp, libgfortran, libquadmath (GCC) | L | GPL 3.0+ with the GCC Runtime Library Exception (no obligations for programs) |
| PostgreSQL client (libpq, libpgport, libpgcommon, libecpg, libpgtypes) | L | PostgreSQL (BSD style) |
| OpenLDAP (libldap, liblber) | L | OpenLDAP Public License 2.8 |
| Cyrus SASL | L | BSD style (CMU) |
| p11-kit | L | BSD 3-clause |
| MIT Kerberos (libgssapi_krb5, dynamic) | L | MIT |
| GoogleTest (tests only) | both | BSD 3-clause |

**LGPL** (weak copyleft): a program that links them statically must let its users relink it with a changed version of
the library (for example by offering the object files of the program), and ship the licence text; linking them
dynamically is the simple way to meet this.

| Library | Build | Licence |
|---------|-------|---------|
| GEOS | both | LGPL 2.1+ |
| libssh | L | LGPL 2.1 |
| libidn2 (both), libidn (L) | both | LGPL 3.0+ or GPL 2.0+ |
| libunistring | both | LGPL 3.0+ or GPL 2.0+ |
| libiconv, libintl (gettext) | W | LGPL 2.1+ |
| libgcrypt, libgpg-error, GPGME | L | LGPL 2.1+ |
| Nettle | L | LGPL 3.0+ or GPL 2.0+ |
| libtasn1 | L | LGPL 2.1+ |
| libxcrypt (libcrypt) | L | LGPL 2.1+ |
| GnuTLS (dynamic) | L | LGPL 2.1+ |
| librtmp (dynamic) | L | LGPL 2.1 |

**Strong copyleft** (in the Linux static list; see the review below):

| Library | Licence |
|---------|---------|
| JBIG-KIT (libjbig) | GPL 2.0+ |
| GNU GSS (libgss) | GPL 3.0+ |
| GNU Shishi (libshishi, dynamic) | GPL 3.0+ |
| gpm (libgpm) | GPL 2.0+ |
| MySQL client (libmysqlclient, libmysqlservices) | GPL 2.0 with the Universal FOSS Exception |
| Berkeley DB 5.3 (libdb) | Sleepycat (the source of programs that use it must be available) |

## 3. Fonts, icons and data

| Component | Use | Licence |
|-----------|-----|---------|
| Inter (Rasmus Andersson) | font | SIL Open Font License 1.1 (`data/fonts/Inter-LICENSE.txt`) |
| Lucide icons | icons of the interface | ISC (`data/fonts/Lucide-LICENSE.txt`) |
| Noto Sans CJK (Adobe, Google) | the Chinese and Japanese characters of the interface, a subset (`data/fonts/NotoSansCJK-FastHazard.ttf`) | SIL Open Font License 1.1 (`data/fonts/NotoSansCJK-LICENSE.txt`) |
| Built-in point icons (`visualization/layers/geo/fhsvgicons.cpp`) | icons of points | made for FastHazard |

Data from online services (elevation, land use, OpenStreetMap, satellite images, web map services) is subject to the
terms of its providers, shown in the application where it is used. Copernicus data (Sentinel, the Copernicus DEM)
comes under the legal notice on the use of Copernicus Sentinel data and service information.

Loaded or downloaded at run time, not part of the programs:

| Component | Use | Licence |
|-----------|-----|---------|
| Leaflet 1.9.4 (Volodymyr Agafonkin and others) | the maps of the dashboards of the server, loaded by the browser from unpkg.com | BSD 2-clause |
| The AI models of `data/models/catalog.json` | links to public files of their authors, downloaded by the user on request (OnnxFetch, Download ONNX model); FastHazard does not distribute them | per model, in the catalog and shown at the download (licence, source, training data); for some the training data is non-commercial (landcover-aerial), the code of the architecture GPL-3.0 (planes), or no licence is stated (ships, landcover-s2, buildings-aerial, roads-aerial, hat-x4): these terms apply to the user of the model |
| onnxruntime, numpy, PyTorch | run by the Python of the user (not shipped) | MIT; BSD 3-clause; BSD 3-clause |

Build tools: appimagetool (MIT) makes the AppImage of Linux; its runtime (MIT) is the start of every AppImage.

## 4. Licence review (November 2026)

- The parts of FastHazard that build on LISEM come from LISEM Hazard, the code of Bastian van den Bout, not from
  openLISEM (GPL); its contributors, including Victor Jetten, contributed knowing that it is commercial code (see
  CONTRIBUTORS.md). It is not third-party GPL code.
- The licences of FastHazard (PolyForm Noncommercial 1.0.0 for the source, an end user licence for official binaries)
  add terms that the GPL does not allow. The GPL libraries of the Linux static list (JBIG-KIT, GNU GSS, Shishi, gpm,
  the MySQL client) and Berkeley DB should not be linked into distributed programs. They come in through GDAL drivers
  (MySQL), libtiff (JBIG), libcurl and libpq (GSS) and are not needed for the functions of FastHazard: build these
  libraries without them (GDAL `-DGDAL_USE_MYSQL=OFF`, libtiff `--disable-jbig`, libcurl without GSS-API, no
  Berkeley DB) and remove them from `cmake/BuiltinDeps.cmake`. The Windows list has none of them.
- LGPL libraries in static builds: link GEOS (and on Linux libssh, libgcrypt, Nettle, ...) dynamically and ship the
  shared library with its licence, or offer the object files of the programs for relinking. On Windows, libidn2 and
  libunistring come with the IDN support of libcurl (a build with the Windows IDN functions does without them), and
  libiconv and libintl with libxml2/gettext.
- Eigen and MiniDNN (MPL 2.0) are used unchanged; changes to their files would have to be published under the MPL.
- AngelScript (zlib) is a changed copy and is marked as changed in `external/angelscript/LICENSE.txt`.
- Dear ImGui (MIT) is a changed copy: one change in `imgui_widgets.cpp`, marked with a comment "FastHazard:"; the MIT licence
  only asks that its notice is kept, which it is.
- Header-only libraries added for FastHazard are permissive only (zlib, MIT, BSD, ISC, Boost, Apache 2.0,
  public domain), or MPL 2.0 when used unchanged.
