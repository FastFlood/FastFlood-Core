# Quick start: a community build

A community build is FastHazard built from this repository by anyone. It has the application, the hazard models,
scripting and all tools, and works with your own data (and with open data from the internet). It has no licence check
and no access to the data services of FastHazard (the elevation, land use, soil and rainfall of an account): those
are only in the official builds.

You need CMake 3.21 or newer, Ninja (or make) and a C++20 compiler. The libraries can come from the system (found with
`find_package`, the default on Linux and macOS) or be the bundled prebuilt libraries of `external/` (the default on
Windows). Either works on every platform: `-DUSE_BUILTIN_EXTERNAL_BINS=OFF` or `ON`.

## Linux (Ubuntu, Debian)

```bash
sudo apt-get install -y build-essential cmake ninja-build git libgdal-dev libproj-dev libcurl4-openssl-dev libssl-dev \
    libopencv-dev zlib1g-dev xorg-dev libgl1-mesa-dev
git clone https://github.com/FastFlood/FastFlood-Kernel.git
cd FastFlood-Kernel
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/app/fh                      # the application
```

Fedora: `sudo dnf install gcc-c++ cmake ninja-build gdal-devel proj-devel libcurl-devel openssl-devel opencv-devel
zlib-devel libX11-devel libXrandr-devel libXinerama-devel libXcursor-devel libXi-devel mesa-libGL-devel`.

## macOS (Homebrew)

```bash
brew install cmake ninja gdal proj curl openssl opencv libomp
git clone https://github.com/FastFlood/FastFlood-Kernel.git
cd FastFlood-Kernel
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_PREFIX_PATH="$(brew --prefix);$(brew --prefix libomp)"
cmake --build build
./build/app/fh
```

## Windows (MSYS2, MinGW-w64)

Install [MSYS2](https://www.msys2.org) and open the **MSYS2 MINGW64** shell.

With the bundled libraries (the default):

```bash
pacman -S --needed git mingw-w64-x86_64-gcc mingw-w64-x86_64-cmake mingw-w64-x86_64-ninja mingw-w64-x86_64-curl \
    mingw-w64-x86_64-zstd mingw-w64-x86_64-bzip2 mingw-w64-x86_64-libxml2 mingw-w64-x86_64-sqlite3 \
    mingw-w64-x86_64-libtiff mingw-w64-x86_64-lerc mingw-w64-x86_64-libssh2 mingw-w64-x86_64-libspatialite \
    mingw-w64-x86_64-openssl mingw-w64-x86_64-crypto++ mingw-w64-x86_64-libidn2 mingw-w64-x86_64-nghttp2 \
    mingw-w64-x86_64-nghttp3 mingw-w64-x86_64-brotli mingw-w64-x86_64-freexl mingw-w64-x86_64-libpsl \
    mingw-w64-x86_64-libiconv mingw-w64-x86_64-gettext mingw-w64-x86_64-libunistring mingw-w64-x86_64-openmp \
    mingw-w64-x86_64-minizip mingw-w64-x86_64-libaec
git clone https://github.com/FastFlood/FastFlood-Kernel.git
cd FastFlood-Kernel
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/app/fh.exe
```

Configure names every library of the bundled build that it can not find. MSYS2 is looked for next to the compiler;
another folder can be given with `-DFH_MINGW_LIB=C:/msys64/mingw64/lib`.

With the libraries of MSYS2 instead:

```bash
pacman -S --needed git mingw-w64-x86_64-gcc mingw-w64-x86_64-cmake mingw-w64-x86_64-ninja mingw-w64-x86_64-gdal \
    mingw-w64-x86_64-proj mingw-w64-x86_64-curl mingw-w64-x86_64-openssl mingw-w64-x86_64-opencv
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DUSE_BUILTIN_EXTERNAL_BINS=OFF
cmake --build build
```

## Options

| Option | Default | |
|--------|---------|-|
| `USE_BUILTIN_EXTERNAL_BINS` | ON on Windows, OFF elsewhere | the bundled libraries of `external/`, or `find_package` |
| `FF_BUILD_STATIC` | as `USE_BUILTIN_EXTERNAL_BINS` | static programs |
| `FF_HAS_VISUAL` | ON | the application (OFF: the command line programs only, no OpenGL needed) |
| `FF_HAS_OPENCV` | ON | image processing tools (OFF when OpenCV is not installed) |
| `FH_BUILD_TESTS` | ON | the tests (`cmake --build build --target check`) |
| `FH_PYTHON` | OFF | the Python package (`python/`) |
| `FH_FORCE_COMMUNITY_BUILD` | OFF | a community build even when the secrets of the official builds are set |

Libraries in another place (vcpkg, conda, your own builds): pass `-DCMAKE_PREFIX_PATH=<folder>`, or for vcpkg
`-DCMAKE_TOOLCHAIN_FILE=<vcpkg>/scripts/buildsystems/vcpkg.cmake`.

## First steps

- **Script > Examples** in the application: example scripts with synthetic data (`data/examples`).
- `./build/app/fhscript script.as` runs a script without a window; `./build/app/fastflood -help` shows the options of
  the flood model.
- Your own elevation model (GeoTIFF) works with every model and tool; the downloads of the data services need an
  official build.
- Tests: `cmake --build build --target check`, or `ctest --test-dir build -L unit`.

Problems with the build: open an issue with the output of the configure step (see the bug report template).
