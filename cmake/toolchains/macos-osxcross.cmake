# Cross compilation on Linux for macOS with osxcross (https://github.com/tpoechtrager/osxcross; it needs the macOS SDK,
# which may only be used under the licence of Apple, on Apple hardware):
#   cmake -S . -B build-mac -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/macos-osxcross.cmake -DCMAKE_BUILD_TYPE=Release \
#         -DFH_OSXCROSS=<osxcross/target> -DFH_OSX_ARCH=arm64 (or x86_64) -DFH_OSX_SYSROOT=<the libraries for macOS>
#   cmake --build build-mac --target release                FastHazard-<version>-macos-<arch>.zip (the .dmg needs macOS)
# A build on a Mac is simpler: brew install gdal proj curl ... and cmake --build build --target release.
set(CMAKE_SYSTEM_NAME Darwin)
set(FH_OSXCROSS "" CACHE PATH "The folder target of osxcross")
set(FH_OSX_ARCH "arm64" CACHE STRING "arm64 or x86_64")
set(FH_OSX_SYSROOT "" CACHE PATH "The folder with the libraries for macOS")
set(CMAKE_SYSTEM_PROCESSOR ${FH_OSX_ARCH})
file(GLOB _fh_osx_cc "${FH_OSXCROSS}/bin/${FH_OSX_ARCH}-apple-darwin*-clang")
file(GLOB _fh_osx_cxx "${FH_OSXCROSS}/bin/${FH_OSX_ARCH}-apple-darwin*-clang++")
set(CMAKE_C_COMPILER ${_fh_osx_cc})
set(CMAKE_CXX_COMPILER ${_fh_osx_cxx})
set(CMAKE_OSX_ARCHITECTURES ${FH_OSX_ARCH})
set(CMAKE_FIND_ROOT_PATH "${FH_OSXCROSS}/SDK" "${FH_OSX_SYSROOT}")
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
