# ------------------------------------------------------------------------------
# The Python package fasthazard (option FH_PYTHON, off by default): the module fasthazard._core (pybind11, the headers
# in external/pybind11) with the Python files of python/fasthazard next to it.
#
#   cmake -S . -B build-py -DCMAKE_BUILD_TYPE=Release -DFH_PYTHON=ON
#   cmake --build build-py --target fasthazard_core      ->  build-py/python/fasthazard (import with PYTHONPATH=build-py/python)
#   pip wheel ./python                                     ->  a wheel (pyproject.toml: scikit-build-core, this CMake)
#
# The wheel holds the module, the Python files, the libraries it needs (GDAL, PROJ, curl, ...; FH_PYTHON_BUNDLE), the
# data of PROJ and a font, and with FH_PYTHON_PROGRAMS the programs of the hazard models (fastflood, fastslide, ...).
# Nothing here changes the other targets: with FH_PYTHON the libraries are only compiled as position independent code
# (CMakeLists.txt), which a module needs.
# ------------------------------------------------------------------------------

option(FH_PYTHON_PROGRAMS "Python package: also the programs of the hazard models (fastflood, fastslide, ...) in it" ON)
option(FH_PYTHON_BUNDLE "Python package: the shared libraries the module needs in it (fasthazard/lib; on Windows fasthazard/bin)" ON)

find_package(Python3 3.8 REQUIRED COMPONENTS Interpreter Development.Module)

# the data of the PROJ and GDAL libraries the module uses (proj.db must be that of the same PROJ): as set, else from
# the environment (PROJ_DATA, GDAL_DATA), else that of the PROJ library linked (FH_PROJ_DATA_DIR, CMakeLists.txt)
set(FH_PYTHON_PROJ_DATA "" CACHE PATH "Python package: the folder with proj.db of the PROJ library (empty: PROJ_DATA, else FH_PROJ_DATA_DIR)")
set(FH_PYTHON_GDAL_DATA "" CACHE PATH "Python package: the GDAL data folder (empty: GDAL_DATA, else none)")
set(_fh_proj_data "${FH_PYTHON_PROJ_DATA}")
if(NOT _fh_proj_data AND DEFINED ENV{PROJ_DATA} AND EXISTS "$ENV{PROJ_DATA}/proj.db")
  set(_fh_proj_data "$ENV{PROJ_DATA}")
endif()
if(NOT _fh_proj_data)
  set(_fh_proj_data "${FH_PROJ_DATA_DIR}")
endif()
set(_fh_gdal_data "${FH_PYTHON_GDAL_DATA}")
if(NOT _fh_gdal_data AND DEFINED ENV{GDAL_DATA} AND EXISTS "$ENV{GDAL_DATA}")
  set(_fh_gdal_data "$ENV{GDAL_DATA}")
endif()
message(STATUS "Python package: PROJ data ${_fh_proj_data}; GDAL data ${_fh_gdal_data}")

set(FH_PY_DIR "${CMAKE_BINARY_DIR}/python/fasthazard")

Python3_add_library(fasthazard_core MODULE WITH_SOABI src/fhpy_module.cpp)
set_target_properties(fasthazard_core PROPERTIES
  OUTPUT_NAME "_core"
  LIBRARY_OUTPUT_DIRECTORY "${FH_PY_DIR}"
  RUNTIME_OUTPUT_DIRECTORY "${FH_PY_DIR}"
  CXX_VISIBILITY_PRESET hidden
  VISIBILITY_INLINES_HIDDEN ON)
foreach(_cfg IN ITEMS DEBUG RELEASE RELWITHDEBINFO MINSIZEREL)
  set_target_properties(fasthazard_core PROPERTIES LIBRARY_OUTPUT_DIRECTORY_${_cfg} "${FH_PY_DIR}" RUNTIME_OUTPUT_DIRECTORY_${_cfg} "${FH_PY_DIR}")
endforeach()
target_include_directories(fasthazard_core PRIVATE
  "${CMAKE_SOURCE_DIR}/external/pybind11/include"
  "${CMAKE_SOURCE_DIR}"
  "${CMAKE_SOURCE_DIR}/app"
  "${CMAKE_SOURCE_DIR}/app/fh"
  "${FH_BUNDLED_INCLUDE}")
target_compile_features(fasthazard_core PRIVATE cxx_std_20)
target_link_libraries(fasthazard_core PRIVATE
  FH::app FH::visualization FH::model FH::algorithms FH::math FH::io FH::web FH::geospatial FH::util FH::common FH::external FH::externallib
  ${FH_ALL_LIBS} ${FH_LINK_LIBS} ${FH_PLATFORM_LIBS} FH_includes)
if(FF_HAS_VISUAL)
  target_link_libraries(fasthazard_core PRIVATE glfw OpenGL::GL)
endif()
if(WIN32)
  target_link_libraries(fasthazard_core PRIVATE ws2_32)
endif()
# (the module finds the libraries in fasthazard/lib; the programs in fasthazard/bin find them in ../lib, as in the
# packages of the program; on Windows the libraries are in fasthazard/bin, the package adds that folder)
if(APPLE)
  set_target_properties(fasthazard_core PROPERTIES INSTALL_RPATH "@loader_path/lib;@loader_path")
elseif(UNIX)
  set_target_properties(fasthazard_core PROPERTIES INSTALL_RPATH "$ORIGIN/lib:$ORIGIN")
endif()

# the Python files and the data next to the module in the build folder (import with PYTHONPATH=<build>/python)
file(GLOB _fh_py_files CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/fasthazard/*.py")
add_custom_command(TARGET fasthazard_core POST_BUILD
  COMMAND "${CMAKE_COMMAND}" -E make_directory "${FH_PY_DIR}/data/fonts" "${FH_PY_DIR}/data/proj"
  COMMAND "${CMAKE_COMMAND}" -E copy_if_different ${_fh_py_files} "${FH_PY_DIR}"
  COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${CMAKE_SOURCE_DIR}/data/fonts/Inter-Regular.ttf" "${CMAKE_SOURCE_DIR}/data/fonts/Inter-LICENSE.txt" "${FH_PY_DIR}/data/fonts"
  COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${_fh_proj_data}/proj.db" "${FH_PY_DIR}/data/proj"
  VERBATIM)

# --- install: the layout of the wheel (component python; pyproject.toml installs only it) ----------------------------
install(TARGETS fasthazard_core
        RUNTIME_DEPENDENCY_SET fh_python_runtime
        LIBRARY DESTINATION fasthazard COMPONENT python
        RUNTIME DESTINATION fasthazard COMPONENT python)
install(FILES ${_fh_py_files} DESTINATION fasthazard COMPONENT python)
install(FILES "${CMAKE_SOURCE_DIR}/data/fonts/Inter-Regular.ttf" "${CMAKE_SOURCE_DIR}/data/fonts/Inter-LICENSE.txt"
        DESTINATION fasthazard/data/fonts COMPONENT python)
install(DIRECTORY "${_fh_proj_data}/" DESTINATION fasthazard/data/proj COMPONENT python
        FILES_MATCHING PATTERN "proj.db" PATTERN "proj.ini" PATTERN "*.json")
if(_fh_gdal_data)
  install(DIRECTORY "${_fh_gdal_data}/" DESTINATION fasthazard/data/gdal COMPONENT python)
endif()
# (the licence and the notices of the libraries in the wheel: python/ci/check_wheels.py checks they are there)
install(FILES "${CMAKE_SOURCE_DIR}/LICENSE" "${CMAKE_SOURCE_DIR}/THIRD_PARTY_NOTICES.md" DESTINATION fasthazard COMPONENT python)

# the programs of the hazard models in fasthazard/bin (the module finds them there)
if(FH_PYTHON_PROGRAMS)
  set(_fh_py_programs)
  foreach(p IN ITEMS fastflood fastslide fastwind fastheat fasthail fastdrought fastcoast fasttsunami fasterosion fastnoise fastrisk fastwildfire)
    if(TARGET ${p})
      list(APPEND _fh_py_programs ${p})
    endif()
  endforeach()
  if(_fh_py_programs)
    install(TARGETS ${_fh_py_programs} RUNTIME_DEPENDENCY_SET fh_python_runtime RUNTIME DESTINATION fasthazard/bin COMPONENT python OPTIONAL)
  endif()
endif()
# everything of the wheel (pyproject.toml builds this target)
add_custom_target(fasthazard_wheel DEPENDS fasthazard_core ${_fh_py_programs})

# the shared libraries they need (not those of the system), in fasthazard/lib; on Windows in fasthazard/bin
if(FH_PYTHON_BUNDLE)
  get_filename_component(_fh_py_compiler_dir "${CMAKE_CXX_COMPILER}" DIRECTORY)
  if(WIN32)
    set(_fh_py_libs fasthazard/bin)
  else()
    set(_fh_py_libs fasthazard/lib)
  endif()
  # (the shared libraries of the bundled build, when it is one)
  set(_fh_py_bundled_dirs)
  if(USE_BUILTIN_EXTERNAL_BINS)
    set(_fh_py_bundled_dirs "${FH_BUNDLED_DIR}/dist" "${FH_BUNDLED_DIR}/lib" "${FH_BUNDLED_DIR}/lib_linux_x86")
  endif()
  install(RUNTIME_DEPENDENCY_SET fh_python_runtime
          DESTINATION ${_fh_py_libs} COMPONENT python
          DIRECTORIES "${_fh_py_compiler_dir}" ${_fh_py_bundled_dirs}
          PRE_EXCLUDE_REGEXES "api-ms-.*" "ext-ms-.*" "^python[0-9]*\\.dll$" "^libpython.*"
                              "^(kernel32|user32|gdi32|shell32|ole32|oleaut32|advapi32|ws2_32|comdlg32|opengl32|winmm|crypt32|bcrypt|secur32|wldap32|normaliz|iphlpapi|dbghelp|psapi|imm32|version|setupapi|cfgmgr32|dwmapi|uxtheme|shlwapi|rpcrt4|ntdll|msvcrt|ucrtbase)\\.dll$"
                              "^libGL.*" "^libEGL.*" "^libGLX.*" "^libX.*" "^libxcb.*" "^libc\\.so.*" "^libm\\.so.*" "^libdl\\.so.*" "^libpthread\\.so.*" "^librt\\.so.*" "^ld-linux.*"
          POST_EXCLUDE_REGEXES ".*[Ss]ystem32/.*" "^/lib.*" "^/usr/lib/x86_64-linux-gnu/libc\\..*" "^/System/Library/.*" "^/usr/lib/libSystem.*" "^/usr/lib/libc\\+\\+.*" "^/usr/lib/libobjc.*")
endif()
