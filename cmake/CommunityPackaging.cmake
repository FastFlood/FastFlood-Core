# Packages of the community build (no FastFlood-Core-Private): standalone archives of the programs with the shared
# libraries they need, the data of the interface and the licences. The official builds use the installers of
# FastFlood-Core-Private (private/cmake/Packaging.cmake) instead. Targets: dist (all generators) and dist_zip.
#
#   cmake --build build --target dist     ->  build/packages/FastHazard-Community-<version>[-<build id>]-<system>.zip/.tar.gz
#
# FH_BUILD_ID (for example weekly-20261207-abc1234, set by CI) is added to the file names of the packages.
set(FH_BUILD_ID "" CACHE STRING "A build label added to the names of the packages (CI: weekly-<date>-<commit>)")
set(FH_PACKAGE_PROGRAMS fh fhscript fastflood fastslide fastwind fastheat fasthail fastdrought fastcoast fasttsunami fasterosion
    fastnoise fastrisk fastwildfire fastdem fastexposure ff_cli_gpu CACHE STRING "The programs in the packages")
set(FH_PACKAGE_TARGETS)
foreach(p IN LISTS FH_PACKAGE_PROGRAMS)
  if(TARGET ${p})
    list(APPEND FH_PACKAGE_TARGETS ${p})
  endif()
endforeach()

if(WIN32)
  set(_fh_bin bin)
  set(_fh_lib bin)
else()
  set(_fh_bin bin)
  set(_fh_lib lib)
endif()
set(_fh_data data)
set(_fh_doc .)

include(GNUInstallDirs)
install(TARGETS ${FH_PACKAGE_TARGETS}
        RUNTIME_DEPENDENCY_SET fh_community_runtime
        RUNTIME DESTINATION ${_fh_bin} COMPONENT runtime
        BUNDLE  DESTINATION ${_fh_bin} COMPONENT runtime)
# the shared libraries the programs need (MSYS2, Homebrew or the system), without those of the operating system
get_filename_component(_fh_compiler_dir "${CMAKE_CXX_COMPILER}" DIRECTORY)
install(RUNTIME_DEPENDENCY_SET fh_community_runtime
        DESTINATION ${_fh_lib} COMPONENT runtime
        DIRECTORIES "${_fh_compiler_dir}"
        PRE_EXCLUDE_REGEXES "api-ms-.*" "ext-ms-.*" "^(kernel32|user32|gdi32|shell32|ole32|oleaut32|advapi32|ws2_32|comdlg32|opengl32|winmm|crypt32|bcrypt|secur32|wldap32|normaliz|iphlpapi|dbghelp|psapi|imm32|version|setupapi|cfgmgr32|dwmapi|uxtheme|shlwapi|rpcrt4|ntdll|msvcrt|ucrtbase|winhttp|wininet|mswsock|dnsapi|netapi32|userenv|wtsapi32|hid|winspool|comctl32|mpr|odbc32|activeds|credui|ncrypt|msimg32|usp10|d3d11|dxgi|d3d9|dwrite|d2d1)\\.dll$"
                            "^libGL.*" "^libEGL.*" "^libGLX.*" "^libX.*" "^libxcb.*" "^libc\\.so.*" "^libm\\.so.*" "^libdl\\.so.*" "^libpthread\\.so.*" "^librt\\.so.*" "^ld-linux.*"
        POST_EXCLUDE_REGEXES ".*[Ss]ystem32/.*" "^/lib.*" "^/usr/lib/x86_64-linux-gnu/libc\\..*" "^/System/Library/.*" "^/usr/lib/libSystem.*" "^/usr/lib/libc\\+\\+.*" "^/usr/lib/libobjc.*")
# Windows: proj.db of the PROJ the programs use, next to them (Linux and macOS use the PROJ data of the system)
if(WIN32 AND FH_PROJ_DATA_DIR AND EXISTS "${FH_PROJ_DATA_DIR}/proj.db")
  install(FILES "${FH_PROJ_DATA_DIR}/proj.db" DESTINATION ${_fh_bin} COMPONENT runtime)
endif()
# the data of the interface
foreach(d fonts img docs adaptation examples models country)
  if(EXISTS "${CMAKE_SOURCE_DIR}/data/${d}")
    install(DIRECTORY "${CMAKE_SOURCE_DIR}/data/${d}" DESTINATION ${_fh_data} COMPONENT runtime
            REGEX "/output/" EXCLUDE)
  endif()
endforeach()
install(FILES "${CMAKE_SOURCE_DIR}/LICENSE" "${CMAKE_SOURCE_DIR}/THIRD_PARTY_NOTICES.md" "${CMAKE_SOURCE_DIR}/README.md"
        DESTINATION ${_fh_doc} COMPONENT runtime)

# the name of the system in the file names
string(TOLOWER "${CMAKE_SYSTEM_PROCESSOR}" _fh_arch)
if(_fh_arch MATCHES "amd64|x86_64")
  set(_fh_arch x86_64)
elseif(_fh_arch MATCHES "arm64|aarch64")
  set(_fh_arch arm64)
endif()
if(WIN32)
  set(_fh_system windows-${_fh_arch})
elseif(APPLE)
  set(_fh_system macos-${_fh_arch})
else()
  set(_fh_system linux-${_fh_arch})
endif()
set(_fh_label "${FASTHAZARD_VERSION}")
if(FH_BUILD_ID)
  set(_fh_label "${_fh_label}-${FH_BUILD_ID}")
endif()

set(CPACK_PACKAGE_NAME                "FastHazard-Community")
set(CPACK_PACKAGE_VENDOR              "Fast Hazard B.V.")
set(CPACK_PACKAGE_CONTACT             "Fast Hazard B.V. <info@fasthazard.com>")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "FastHazard community build: hazard models, a geographic application and command line tools")
set(CPACK_PACKAGE_VERSION             ${FASTHAZARD_VERSION})
set(CPACK_PACKAGE_FILE_NAME           "FastHazard-Community-${_fh_label}-${_fh_system}")
set(CPACK_RESOURCE_FILE_LICENSE       "${CMAKE_SOURCE_DIR}/LICENSE")
set(CPACK_OUTPUT_FILE_PREFIX          "${CMAKE_BINARY_DIR}/packages")
set(CPACK_STRIP_FILES                 ON)
set(CPACK_INCLUDE_TOPLEVEL_DIRECTORY  ON)
if(WIN32)
  set(CPACK_GENERATOR ZIP)
else()
  set(CPACK_GENERATOR TGZ)
endif()
include(CPack)

add_custom_target(dist
  COMMAND "${CMAKE_CPACK_COMMAND}" -C $<CONFIG> --config "${CMAKE_BINARY_DIR}/CPackConfig.cmake"
  WORKING_DIRECTORY "${CMAKE_BINARY_DIR}" DEPENDS ${FH_PACKAGE_TARGETS}
  COMMENT "Packaging the community build into ${CMAKE_BINARY_DIR}/packages" VERBATIM)
add_custom_target(dist_zip
  COMMAND "${CMAKE_CPACK_COMMAND}" -G ZIP -C $<CONFIG> --config "${CMAKE_BINARY_DIR}/CPackConfig.cmake"
  WORKING_DIRECTORY "${CMAKE_BINARY_DIR}" DEPENDS ${FH_PACKAGE_TARGETS}
  COMMENT "Packaging the community build (zip) into ${CMAKE_BINARY_DIR}/packages" VERBATIM)
