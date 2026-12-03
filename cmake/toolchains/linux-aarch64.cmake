# Cross compilation on Linux x86_64 for Linux ARM 64 bit (aarch64: Raspberry Pi 4 and 5, ARM servers):
#   sudo apt install g++-aarch64-linux-gnu qemu-user-static
#   cmake -S . -B build-arm64 -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/linux-aarch64.cmake -DCMAKE_BUILD_TYPE=Release \
#         -DFH_AARCH64_SYSROOT=<a root of an arm64 system with the libraries: GDAL, PROJ, curl, ... (debootstrap --arch=arm64)>
#   cmake --build build-arm64 --target release              .tar.gz, .zip, .deb and FastHazard-<version>-aarch64.AppImage
set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR aarch64)
set(CMAKE_C_COMPILER aarch64-linux-gnu-gcc)
set(CMAKE_CXX_COMPILER aarch64-linux-gnu-g++)
set(FH_AARCH64_SYSROOT "" CACHE PATH "The root of an arm64 system with the libraries")
if(FH_AARCH64_SYSROOT)
  set(CMAKE_SYSROOT "${FH_AARCH64_SYSROOT}")
  set(ENV{PKG_CONFIG_LIBDIR} "${FH_AARCH64_SYSROOT}/usr/lib/aarch64-linux-gnu/pkgconfig:${FH_AARCH64_SYSROOT}/usr/share/pkgconfig")
  set(ENV{PKG_CONFIG_SYSROOT_DIR} "${FH_AARCH64_SYSROOT}")
endif()
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
# (the deb names the architecture of the target; the tests run with qemu when it is installed)
set(CPACK_DEBIAN_PACKAGE_ARCHITECTURE arm64)
find_program(_fh_qemu qemu-aarch64-static qemu-aarch64)
if(_fh_qemu)
  if(FH_AARCH64_SYSROOT)
    set(CMAKE_CROSSCOMPILING_EMULATOR ${_fh_qemu} -L ${FH_AARCH64_SYSROOT})
  else()
    set(CMAKE_CROSSCOMPILING_EMULATOR ${_fh_qemu})
  endif()
endif()
