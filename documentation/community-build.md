# Quick start: a community build

A community build is FastHazard built from this repository by anyone. It has the application, the hazard models,
scripting and all tools, and works with your own data (and with open data from the internet) without a key. Sign in
to your account in the application, or give the programs your CLI key with `-key`, and it gets the data services of
FastHazard (elevation, land use, soil, rainfall) as the official builds do.

You need CMake 3.21 or newer, Ninja (or make) and a C++20 compiler, and the libraries of your system (package
manager, MSYS2, Homebrew, vcpkg or conda), found with `find_package`. The repository has only source code and
header-only libraries; it builds the same on Linux, Windows and macOS.

## Linux (Ubuntu, Debian)

```bash
sudo apt-get install -y build-essential cmake ninja-build git libgdal-dev libproj-dev libcurl4-openssl-dev libssl-dev \
    libopencv-dev zlib1g-dev xorg-dev libgl1-mesa-dev
git clone https://github.com/FastFlood/FastFlood-Core.git
cd FastFlood-Core
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/app/fh                      # the application
```

Fedora: `sudo dnf install gcc-c++ cmake ninja-build gdal-devel proj-devel libcurl-devel openssl-devel opencv-devel
zlib-devel libX11-devel libXrandr-devel libXinerama-devel libXcursor-devel libXi-devel mesa-libGL-devel`.

## macOS (Homebrew)

```bash
brew install cmake ninja gdal proj curl openssl opencv libomp
git clone https://github.com/FastFlood/FastFlood-Core.git
cd FastFlood-Core
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_PREFIX_PATH="$(brew --prefix);$(brew --prefix libomp)"
cmake --build build
./build/app/fh
```

## Windows (MSYS2, MinGW-w64)

Install [MSYS2](https://www.msys2.org) and open the **MSYS2 UCRT64** shell (MSYS2 no longer has GDAL, PROJ and OpenCV for
MINGW64).

```bash
pacman -S --needed git mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-cmake mingw-w64-ucrt-x86_64-ninja \
    mingw-w64-ucrt-x86_64-gdal mingw-w64-ucrt-x86_64-proj mingw-w64-ucrt-x86_64-curl mingw-w64-ucrt-x86_64-openssl \
    mingw-w64-ucrt-x86_64-opencv
git clone https://github.com/FastFlood/FastFlood-Core.git
cd FastFlood-Core
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/app/fh.exe
```

The programs use the DLLs of MSYS2: run them from the UCRT64 shell, or put `C:\msys64\ucrt64\bin` on the PATH.

## Options

| Option | Default | |
|--------|---------|-|
| `USE_BUILTIN_EXTERNAL_BINS` | OFF (ON on Windows with FastFlood-Core-Private) | the bundled prebuilt libraries of the official builds (FastFlood-Core-Private), or `find_package` |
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
