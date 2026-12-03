# Cross compilation on Linux for Windows (64 bit) with MinGW-w64:
#   sudo apt install g++-mingw-w64-x86-64-posix nsis        (Debian, Ubuntu; Fedora: mingw64-gcc-c++ mingw32-nsis)
#   cmake -S . -B build-win64 -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/mingw-w64-x86_64.cmake -DCMAKE_BUILD_TYPE=Release \
#         -DFH_MINGW_SYSROOT=<folder with the Windows libraries: GDAL, PROJ, curl, ... (include/, lib/, bin/)>
#   cmake --build build-win64 --target release              FastHazard-<version>-win64.exe and .zip
# The libraries of the program must be there for Windows: the packages mingw-w64-x86_64-* of MSYS2 unpacked into the
# sysroot (pacman -Sw downloads them; tar -xf each into it), or the folders external/ of the sources for Windows.
set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR x86_64)
set(FH_MINGW_PREFIX "x86_64-w64-mingw32" CACHE STRING "The prefix of the MinGW-w64 programs")
# (the posix thread model: std::thread and std::mutex)
find_program(_fh_cc NAMES ${FH_MINGW_PREFIX}-gcc-posix ${FH_MINGW_PREFIX}-gcc)
find_program(_fh_cxx NAMES ${FH_MINGW_PREFIX}-g++-posix ${FH_MINGW_PREFIX}-g++)
set(CMAKE_C_COMPILER ${_fh_cc})
set(CMAKE_CXX_COMPILER ${_fh_cxx})
set(CMAKE_RC_COMPILER ${FH_MINGW_PREFIX}-windres)
set(FH_MINGW_SYSROOT "/usr/${FH_MINGW_PREFIX}" CACHE PATH "The folder with the libraries for Windows")
set(CMAKE_FIND_ROOT_PATH "${FH_MINGW_SYSROOT}" "/usr/${FH_MINGW_PREFIX}")
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
set(ENV{PKG_CONFIG_LIBDIR} "${FH_MINGW_SYSROOT}/lib/pkgconfig")
set(ENV{PKG_CONFIG_SYSROOT_DIR} "${FH_MINGW_SYSROOT}")
# (the tests do not run on the build computer: wine runs them when it is installed)
find_program(_fh_wine wine64 wine)
if(_fh_wine)
  set(CMAKE_CROSSCOMPILING_EMULATOR ${_fh_wine})
endif()
