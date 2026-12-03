# ------------------------------------------------------------------------------
# The bundled (prebuilt) libraries: USE_BUILTIN_EXTERNAL_BINS=ON (the default on Windows)
#
# The libraries of FastHazard in external/lib (Windows) and external/lib_linux_x86 (Linux), and static libraries of
# the tool chain: on Windows of MSYS2 MinGW-w64 (FH_MINGW_LIB, found next to the compiler), on Linux of the system
# (FH_SYSTEM_LIB, /usr/lib/<architecture>) and of GCC (asked from the compiler). The folders can be set on the
# command line (-DFH_MINGW_LIB=..., -DFH_SYSTEM_LIB=...). With USE_BUILTIN_EXTERNAL_BINS=OFF the libraries of the
# system are found with find_package instead (CMakeLists.txt).
# ------------------------------------------------------------------------------
get_filename_component(_fh_cc_dir "${CMAKE_CXX_COMPILER}" DIRECTORY)
get_filename_component(_fh_cc_root "${_fh_cc_dir}" DIRECTORY)
set(FH_MINGW_LIB "${_fh_cc_root}/lib" CACHE PATH "The static libraries of MSYS2 MinGW-w64 (bundled build on Windows)")
set(FH_SYSTEM_LIB "/usr/lib/${CMAKE_LIBRARY_ARCHITECTURE}" CACHE PATH "The static libraries of the system (bundled build on Linux)")
if(UNIX AND NOT APPLE)
  foreach(_fh_gl gomp gfortran quadmath)
    string(TOUPPER ${_fh_gl} _fh_glu)
    execute_process(COMMAND ${CMAKE_CXX_COMPILER} -print-file-name=lib${_fh_gl}.a OUTPUT_VARIABLE FH_GCC_LIB${_fh_glu} OUTPUT_STRIP_TRAILING_WHITESPACE)
  endforeach()
endif()

set(FH_STATIC_LIBS)                         # upper-case for clarity

#some libs require definitions to be set, in order to have the right header definition to match the 
#function names (mangled) in the .a lib file

add_definitions(-DLERC_STATIC)
add_definitions(-DCURL_STATICLIB)
add_definitions(-DLIBXML_STATIC)
add_definitions(-DSPATIALITE_STATIC)
if(WIN32)
  list(APPEND FH_STATIC_LIBS
      "${FH_MINGW_LIB}/libzstd.a"
      "${FH_MINGW_LIB}/libbz2.a"

      "${FH_MINGW_LIB}/libxml2.a"
      "${FH_MINGW_LIB}/libsqlite3.a"
      "${CMAKE_SOURCE_DIR}/external/lib/libproj.a"
      "${CMAKE_SOURCE_DIR}/external/lib/libgdal.a"
      #"C:/msys64/mingw64/bin/libgdal-35.dll"
      "${FH_MINGW_LIB}/libcurl.a"
      "${FH_MINGW_LIB}/libtiff.a"
      "${FH_MINGW_LIB}/libz.a"
      "${FH_MINGW_LIB}/libLerc.a"
      "${FH_MINGW_LIB}/libssh2.a"
      "${FH_MINGW_LIB}/libspatialite.a"
      "${FH_MINGW_LIB}/libcrypto.a"
      "${FH_MINGW_LIB}/libcryptopp.a"
      "${FH_MINGW_LIB}/libbcrypt.a"
      "${FH_MINGW_LIB}/libidn2.a"
      "${FH_MINGW_LIB}/libinetcfg.a"
      "${FH_MINGW_LIB}/libnghttp2.a"
      "${FH_MINGW_LIB}/libnghttp3.a"
      "${FH_MINGW_LIB}/libbrotlidec.a"
      "${FH_MINGW_LIB}/libfreexl.a"
      "${FH_MINGW_LIB}/libpsl.a"
      "${FH_MINGW_LIB}/libiconv.a"
      "${FH_MINGW_LIB}/libintl.a"
      "${FH_MINGW_LIB}/libunistring.a"
      "${FH_MINGW_LIB}/libbrotlicommon.a"
      "${FH_MINGW_LIB}/libomp.a"
      "${FH_MINGW_LIB}/libminizip.a"
      "${FH_MINGW_LIB}/libsqlite3.a"
      "${CMAKE_SOURCE_DIR}/external/lib/libdeflate.a"
      "${CMAKE_SOURCE_DIR}/external/lib/libgeos.a"
      "${CMAKE_SOURCE_DIR}/external/lib/libgeos_c.a"
      "${CMAKE_SOURCE_DIR}/external/lib/libhdf5.a"
      "${CMAKE_SOURCE_DIR}/external/lib/libhdf5_cpp.a"
      "${CMAKE_SOURCE_DIR}/external/lib/libtinyxml2.a"
      "${CMAKE_SOURCE_DIR}/external/lib/libopencv_core4100.a"
      "${CMAKE_SOURCE_DIR}/external/lib/libopencv_imgproc4100.a"
      "${FH_MINGW_LIB}/libsz.a"
   "${FH_MINGW_LIB}/libxml2.a"
      # system DLLs that are acceptable in a fully-static exe
      #"WS2_32.dll"  "CRYPT32.dll" "MSVCRT.dll" "user32.dll" "PSAPI.dll"

      "ws2_32"
      "crypt32"
      "msvcrt"
      "wldap32"
      "user32"
      "iphlpapi"
      "psapi"
      "advapi32"
      "${FH_MINGW_LIB}/libssl.a"
      "wldap32"
      "bcrypt"
      "${FH_MINGW_LIB}/libws2_32.a"
  )
  if(FF_AUTH)
    list(APPEND FH_STATIC_LIBS "iphlpapi")
  endif()
  if(FF_HAS_VISUAL)
      list(APPEND FH_STATIC_LIBS
          "opengl32")
    endif()
elseif(UNIX AND NOT APPLE)
  list(APPEND FH_STATIC_LIBS
      "${CMAKE_SOURCE_DIR}/external/lib_linux_x86/libbz2.a"
      "${FH_SYSTEM_LIB}/libsqlite3.a"
      "${CMAKE_SOURCE_DIR}/external/lib_linux_x86/libgdal.a"
      "${CMAKE_SOURCE_DIR}/external/lib_linux_x86/libssh.a"
      "${FH_SYSTEM_LIB}/libcurl.a"
      "${FH_SYSTEM_LIB}/libz.a"
      "${FH_SYSTEM_LIB}/libLerc.a"
      "${CMAKE_SOURCE_DIR}/external/lib_linux_x86/libproj.a"
      "${CMAKE_SOURCE_DIR}/external/lib_linux_x86/libnghttp2.a"
      "${CMAKE_SOURCE_DIR}/external/lib_linux_x86/libnghttp3.a"
      "${CMAKE_SOURCE_DIR}/external/lib_linux_x86/libbrotlidec.a"
      "${FH_SYSTEM_LIB}/libpsl.a"
      "${CMAKE_SOURCE_DIR}/external/lib_linux_x86/libunistring.a"
      "${CMAKE_SOURCE_DIR}/external/lib_linux_x86/libbrotlicommon.a"
      "${CMAKE_SOURCE_DIR}/external/lib_linux_x86/libopencv_imgproc.a"
      "${CMAKE_SOURCE_DIR}/external/lib_linux_x86/libopencv_core.a"
      "${FH_SYSTEM_LIB}/libgss.a"
      "${FH_SYSTEM_LIB}/libshishi.so"
      "${FH_SYSTEM_LIB}/libmysqlclient.a"
      "${FH_SYSTEM_LIB}/libmysqlservices.a"
      "${CMAKE_SOURCE_DIR}/external/lib_linux_x86/libgeos_c.a"
      "${CMAKE_SOURCE_DIR}/external/lib_linux_x86/libgeos.a"
      "${CMAKE_SOURCE_DIR}/external/lib_linux_x86/libsz.a"
      "${CMAKE_SOURCE_DIR}/external/lib_linux_x86/libade.a"
      "${CMAKE_SOURCE_DIR}/external/lib_linux_x86/liblibprotobuf.a"
      "${FH_SYSTEM_LIB}/libblas.a"
      "${FH_SYSTEM_LIB}/liblapack.a"
      "${CMAKE_SOURCE_DIR}/external/lib_linux_x86/libarmadillo.a"
      "${FH_SYSTEM_LIB}/liblapack_pic.a"
      "${FH_SYSTEM_LIB}/libarpack.a"
      "${FH_SYSTEM_LIB}/libpq.a"
      "${FH_SYSTEM_LIB}/libdb.a"
      "${FH_SYSTEM_LIB}/libdb-5.3.a"
      "${FH_SYSTEM_LIB}/libwebp.a"
      "${FH_SYSTEM_LIB}/libwebpdecoder.a"
      "${FH_SYSTEM_LIB}/libjpeg.a"
      "${FH_SYSTEM_LIB}/libjbig.a"
      "${FH_SYSTEM_LIB}/libdeflate.a"
      "${FH_SYSTEM_LIB}/libtiff.a"
      "${FH_SYSTEM_LIB}/libldap.a"
      "${FH_SYSTEM_LIB}/libsasl2.a"
      "${FH_SYSTEM_LIB}/libgpm.a"
      "${FH_SYSTEM_LIB}/librtmp.so"
      "${FH_SYSTEM_LIB}/liblber.a"
      "${CMAKE_SOURCE_DIR}/external/lib_linux_x86/libblosc.a"
      "${CMAKE_SOURCE_DIR}/external/lib_linux_x86/libsnappy.a"
      "${FH_SYSTEM_LIB}/libcrypt.a"
      "${FH_SYSTEM_LIB}/libcrypto.a"
      "${FH_SYSTEM_LIB}/libssl.so"
      "${FH_SYSTEM_LIB}/libzstd.a"
      "${FH_SYSTEM_LIB}/liblzma.a"
      "${FH_SYSTEM_LIB}/libgcrypt.a"
      "${FH_SYSTEM_LIB}/libgpg-error.a"
      "${FH_SYSTEM_LIB}/libgpgme.a"
      "${FH_SYSTEM_LIB}/libsharpyuv.a"
      "${FH_SYSTEM_LIB}/libnettle.a"
      "${FH_SYSTEM_LIB}/libgssapi_krb5.so.2"
      "${FH_GCC_LIBGOMP}"
      "${FH_GCC_LIBGFORTRAN}"
      "${FH_GCC_LIBQUADMATH}"
      "${FH_SYSTEM_LIB}/libgnutls.so"
      "${FH_SYSTEM_LIB}/libgnutls-dane.so"
      "${FH_SYSTEM_LIB}/libgnutls-openssl.so"
      "${CMAKE_SOURCE_DIR}/external/lib_linux_x86/libpgfeutils.a"
      "${CMAKE_SOURCE_DIR}/external/lib_linux_x86/libpgcommon.a"
      "${CMAKE_SOURCE_DIR}/external/lib_linux_x86/libpgcommon_srv.a"
      "${CMAKE_SOURCE_DIR}/external/lib_linux_x86/libpgcommon_shlib.a"
      "${CMAKE_SOURCE_DIR}/external/lib_linux_x86/libpgport.a"
      "${CMAKE_SOURCE_DIR}/external/lib_linux_x86/libpgport_shlib.a"
      "${CMAKE_SOURCE_DIR}/external/lib_linux_x86/libpgport_srv.a"
      "${CMAKE_SOURCE_DIR}/external/lib_linux_x86/libecpg.a"
      "${CMAKE_SOURCE_DIR}/external/lib_linux_x86/libecpg_compat.a"
      "${CMAKE_SOURCE_DIR}/external/lib_linux_x86/libpgtypes.a"
      "${CMAKE_SOURCE_DIR}/external/lib_linux_x86/libpgcommon_excluded_shlib.a"
      "${FH_SYSTEM_LIB}/libtasn1.a"
      "${FH_SYSTEM_LIB}/libp11-kit.so"
      "${FH_SYSTEM_LIB}/libidn.a"
      "${FH_SYSTEM_LIB}/libidn2.a")
endif()

# (a library of the list that is not there: named here, rather than as an error of the linker)
set(_fh_missing)
foreach(_fh_l IN LISTS FH_STATIC_LIBS)
  if(IS_ABSOLUTE "${_fh_l}" AND NOT EXISTS "${_fh_l}")
    list(APPEND _fh_missing "${_fh_l}")
  endif()
endforeach()
if(_fh_missing)
  string(REPLACE ";" "\n  " _fh_missing_text "${_fh_missing}")
  message(FATAL_ERROR "Libraries of the bundled build are missing:\n  ${_fh_missing_text}\nInstall them, set FH_MINGW_LIB or FH_SYSTEM_LIB, or configure with -DUSE_BUILTIN_EXTERNAL_BINS=OFF to use find_package")
endif()

message("Detected external static libs for static build")
message("${FH_STATIC_LIBS}")

# ---------------------------------------------------------------------------
#  Create an INTERFACE target that carries all pre-built archives
# ---------------------------------------------------------------------------
add_library(FH_externallib INTERFACE)          # <-- keep this exact name
add_library(FH::externallib ALIAS FH_externallib)

#   On GNU/Clang linkers we must enclose mutually-dependent libs in a group
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang" AND NOT APPLE)
    target_link_libraries(FH_externallib INTERFACE
       $<LINK_GROUP:RESCAN,${FH_STATIC_LIBS}>)   # now lives in INTERFACE_LINK_LIBRARIES
else()
    target_link_libraries(FH_externallib INTERFACE ${FH_STATIC_LIBS})
endif()



# ────────────────────────────────────────────────────────────────────────────
# Helper: print everything that FH::externallib contributes to the link line
# ────────────────────────────────────────────────────────────────────────────
macro(print_externals)
    get_target_property(ext_libs FH_externallib INTERFACE_LINK_LIBRARIES)
    if(NOT ext_libs)
        message(STATUS "FH::externallib is empty!")
    else()
        message(STATUS "FH::externallib →")
        foreach(item IN LISTS ext_libs)
            message(STATUS "    ${item}")
        endforeach()
    endif()
endmacro()

print_externals()

