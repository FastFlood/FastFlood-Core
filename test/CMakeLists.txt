enable_testing()

# ------------------------------------------------------------------------------
# The tests
#   test_suite         unit and feature tests (googletest): functions, tools, scripts, simulations and the command
#                      line programs run in-process offline on synthetic data (labels unit, feature)
#   <program>_help     every command line program and the application start and print their options (label smoke)
#   app_<name>         feature tests of the application: fh -run test/app/<name>.as on real data (label app, needs a
#                      display: FH_TEST_APP=ON)
#   <program>_key      runs that download data, when FF_TEST_API_KEY is set (label key)
#
#   ctest -L unit|feature|smoke|app|key        (or the targets check, check_unit, check_smoke)
# ------------------------------------------------------------------------------

add_executable(
  test_suite
  test_main.cc
  test_cli.cc
  test_geoprojection.cc
  test_shapefile.cc
  test_map.cc
  test_climodelinputs.cc
  test_clicallmodel.cc
  test_mainclifunc.cc
  test_fastflood.cc
  test_inputprepare.cc
  test_fastmodeldata.cc
  test_auth.cc
  test_fastwildfire.cc
  test_fastdrought.cc
  test_bathymetry.cc
  test_compare.cc
  test_histogram.cc
  test_spline.cc
  test_tools.cc
  test_imagebands.cc
  test_analysis.cc
  test_gis.cc
  test_gismore.cc
  test_gisalgorithms.cc
  test_forecast.cc
  test_fire.cc
  test_tooldocs.cc
  test_docimages.cc
  test_filters.cc
  test_services.cc
  test_webservices.cc
  test_agent.cc
  test_scripting.cc
  test_scriptportability.cc
  test_glslportable.cc
  test_toolreference.cc
  test_scenariolink.cc
  test_compute.cc
  test_simulation.cc
  test_rasterflow.cc
  test_multiphase.cc
  test_multiphase_maps.cc
  test_multiphase_gpu.cc
  test_media.cc
  test_desktop.cc
  test_tsunami.cc
  test_structures.cc
  test_defaultfiles.cc
  test_keytoken.cc
  test_fwrans.cc
  test_fwrans_gpu.cc
  test_windrans_maps.cc
  test_cli_fastflood.cc
  test_cli_fastwind.cc
  test_cli_fastheat.cc
  test_cli_fasthail.cc
  test_cli_fastnoise.cc
  test_cli_fastdrought.cc
  test_cli_fastwildfire.cc
  test_cli_fastslide.cc
  test_cli_fastcoast.cc
  test_cli_fasttsunami.cc
  test_cli_fasterosion.cc
  test_cli_fastrisk.cc
  test_ffrun.cc
  test_windwaves.cc
)

set(FF_TEST_API_KEY "" CACHE STRING "API Key for running simulation tests requiring network access")
option(FH_TEST_APP "Feature tests of the application (fh -run scripts; needs a display or a virtual one, xvfb-run)" OFF)

# the files the tests write (cleared for every test), the data of the repository, and proj.db
set(FH_TEST_OUTPUT_DIR "${CMAKE_BINARY_DIR}/test_output")
target_compile_definitions(test_suite PRIVATE
  FH_TEST_BUILD=1
  FH_TEST_OUTPUT_DIR="${FH_TEST_OUTPUT_DIR}"
  FH_TEST_DATA_DIR="${CMAKE_SOURCE_DIR}/data"
  FH_TEST_PROJ_DIR="${FH_PROJ_DATA_DIR}")

target_link_libraries(
  test_suite
  GTest::gtest
  FH::app FH::model FH::algorithms FH::math FH::io FH::web FH::geospatial FH::util FH::common FH::external FH::externallib ${FH_ALL_LIBS} ${FH_LINK_LIBS}
  ${FH_PLATFORM_LIBS}
)

if(NOT "${FF_TEST_API_KEY}" STREQUAL "")
    target_compile_definitions(test_suite PRIVATE FF_TEST_API_KEY="${FF_TEST_API_KEY}")
endif()

# Optional include glfw/opengl if visual
if(FF_HAS_VISUAL)
    target_link_libraries(test_suite glfw OpenGL::GL)
endif()

target_include_directories(test_suite PRIVATE "${FH_BUNDLED_INCLUDE}" "${CMAKE_SOURCE_DIR}")
# the experimental multi-hazard system (option FH_EXPERIMENTAL)
if(FH_EXPERIMENTAL)
  target_sources(test_suite PRIVATE test_mhbodies.cc test_multihazard.cc test_mhstructures.cc test_mhscript.cc test_mhgusts.cc test_mhgustsmaps.cc)
endif()
# the pictures of the dynamic models for the documentation (run with FH_DOC_DYNAMIC=1)
target_sources(test_suite PRIVATE test_docdynamic.cc)
target_link_libraries(test_suite FH_includes)

# the data of the programs next to the tests too (the runs of the programs in the tests look next to the program for
# proj.db and the country map, as the programs of build/app do): the list of app/CMakeLists.txt
get_property(_fh_rt_files GLOBAL PROPERTY FH_RUNTIME_FILES)
get_property(_fh_rt_src GLOBAL PROPERTY FH_RUNTIME_SRC)
if(_fh_rt_files AND _fh_rt_src)
  set(_fh_rt_cmds "")
  set(_fh_rt_dirs "")
  foreach(_f ${_fh_rt_files})
    get_filename_component(_d "${_f}" DIRECTORY)
    if(_d AND NOT _d IN_LIST _fh_rt_dirs)
      list(APPEND _fh_rt_dirs "${_d}")
      list(APPEND _fh_rt_cmds COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:test_suite>/${_d}")
    endif()
    list(APPEND _fh_rt_cmds COMMAND ${CMAKE_COMMAND} -E copy_if_different "${_fh_rt_src}/${_f}" "$<TARGET_FILE_DIR:test_suite>/${_f}")
  endforeach()
  add_custom_command(TARGET test_suite POST_BUILD ${_fh_rt_cmds} VERBATIM)
endif()

# the standard library, googletest and the large headers compiled once for all tests (option FH_PCH)
if(FH_PCH)
  target_precompile_headers(test_suite PRIVATE "$<$<COMPILE_LANGUAGE:CXX>:${CMAKE_SOURCE_DIR}/common/fhpch.h>")
endif()

# the unit tests: one ctest test per googletest test; the suites of the programs and simulations are feature tests
include(GoogleTest)
set(FH_FEATURE_SUITES "*CLISuite.*:FullFloodSimulationSuite.*:MainCliFuncSuite.*")
# ctest runs several tests at once, each with a thread per core: the threads of OpenMP that wait sleep instead of
# spinning (GCC's runtime spins), else they take the cores from the threads that work (4 tests at once on 2 cores:
# 244 s instead of 26 s for MultiphaseSuite.LiquefiedDebrisRunsThenStopsAsPorePressureDissipates)
set(FH_TEST_ENV "OMP_WAIT_POLICY=passive")
if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.22)
  gtest_discover_tests(test_suite TEST_FILTER "-${FH_FEATURE_SUITES}"
    WORKING_DIRECTORY "${CMAKE_BINARY_DIR}" PROPERTIES LABELS "unit" ENVIRONMENT "${FH_TEST_ENV}" DISCOVERY_TIMEOUT 120)
  gtest_discover_tests(test_suite TEST_FILTER "${FH_FEATURE_SUITES}"
    WORKING_DIRECTORY "${CMAKE_BINARY_DIR}" PROPERTIES LABELS "feature" TIMEOUT 900 ENVIRONMENT "${FH_TEST_ENV}"
    DISCOVERY_TIMEOUT 120)
else()
  gtest_discover_tests(test_suite WORKING_DIRECTORY "${CMAKE_BINARY_DIR}"
    PROPERTIES LABELS "unit" ENVIRONMENT "${FH_TEST_ENV}" DISCOVERY_TIMEOUT 120)
endif()

# ------------------------------------------------------------------------------
# Smoke tests of the programs: they start, and print their options
# ------------------------------------------------------------------------------
set(FH_TEST_PROGRAMS
  fastflood fastslide fastwind fastheat fasthail fastdrought fastcoast fasttsunami fasterosion fastnoise fastrisk fastwildfire
  fastdem fastexposure ff_cli_gpu fh fh_minimal)
set(FH_TEST_PROGRAM_TARGETS "")
foreach(p IN LISTS FH_TEST_PROGRAMS)
  if(TARGET ${p})
    list(APPEND FH_TEST_PROGRAM_TARGETS ${p})
    add_test(NAME ${p}_help COMMAND $<TARGET_FILE:${p}> -help WORKING_DIRECTORY $<TARGET_FILE_DIR:${p}>)
    set_tests_properties(${p}_help PROPERTIES LABELS "smoke" TIMEOUT 60
      FAIL_REGULAR_EXPRESSION "Segmentation fault|Unknown option|Error encountered while parsing")
  endif()
endforeach()
set(FH_TEST_PROGRAM_TARGETS "${FH_TEST_PROGRAM_TARGETS}" PARENT_SCOPE)

# ------------------------------------------------------------------------------
# Feature tests of the application: fh -run <script> (closes when the script is done, exit code 1 when it failed)
# ------------------------------------------------------------------------------
if(TARGET fh)
  file(GLOB FH_APP_TEST_SCRIPTS CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/app/*.as.in")
  foreach(script IN LISTS FH_APP_TEST_SCRIPTS)
    get_filename_component(name "${script}" NAME_WE)
    set(FH_TEST_DATA_DIR "${CMAKE_SOURCE_DIR}/data")
    set(FH_TEST_APP_OUT "${FH_TEST_OUTPUT_DIR}/${name}")
    file(MAKE_DIRECTORY "${FH_TEST_APP_OUT}")
    configure_file("${script}" "${CMAKE_BINARY_DIR}/test_app/${name}.as" @ONLY)
    if(FH_TEST_APP)
      add_test(NAME ${name} COMMAND $<TARGET_FILE:fh> -run "${CMAKE_BINARY_DIR}/test_app/${name}.as" WORKING_DIRECTORY $<TARGET_FILE_DIR:fh>)
      set_tests_properties(${name} PROPERTIES LABELS "app" TIMEOUT 900 FAIL_REGULAR_EXPRESSION "\\[run\\] failed")
    endif()
  endforeach()
endif()

# ------------------------------------------------------------------------------
# Script tests: fhscript runs the scripts of test/scripts on the example data (data/examples/data); a script fails
# (exit code 1) when an Assert in it does not hold. script_*_fails: scripts that must fail
# ------------------------------------------------------------------------------
if(TARGET fhscript)
  file(GLOB FH_SCRIPT_TESTS CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/scripts/*.as.in")
  foreach(script IN LISTS FH_SCRIPT_TESTS)
    get_filename_component(name "${script}" NAME_WE)
    set(FH_TEST_DATA_DIR "${CMAKE_SOURCE_DIR}/data")
    set(FH_SCRIPT_OUT "${FH_TEST_OUTPUT_DIR}/scripts/${name}")
    file(MAKE_DIRECTORY "${FH_SCRIPT_OUT}")
    configure_file("${script}" "${CMAKE_BINARY_DIR}/test_scripts/${name}.as" @ONLY)
    add_test(NAME ${name} COMMAND $<TARGET_FILE:fhscript> "${CMAKE_BINARY_DIR}/test_scripts/${name}.as" -wd "${FH_SCRIPT_OUT}" -quiet
      WORKING_DIRECTORY $<TARGET_FILE_DIR:fhscript>)
    set_tests_properties(${name} PROPERTIES LABELS "script" TIMEOUT 300)
    if(name MATCHES "_fails$")
      set_tests_properties(${name} PROPERTIES WILL_FAIL TRUE)
    endif()
  endforeach()
endif()

# ------------------------------------------------------------------------------
# The example scripts (data/examples/scripts/<category>) that run without a window, an account or the internet: fhscript
# runs each in its own folder (so its file names work); a script fails when it stops with an error. The others (the
# interactive flood model, the map export, the 3D view, downloads with an account) are left out.
# ------------------------------------------------------------------------------
if(TARGET fhscript)
  set(FH_EXAMPLE_SCRIPTS
    "Animation/01_sun_and_sea_level"
    "Basics/02_map_algebra"
    "Data and downloads/02_data_downloads"
    "Data and downloads/03_tiles_and_cogs"
    "Flood models/02_live_river_flood_flowdynamic"
    "Hydrology/01_drainage_and_streams"
    "Hydrology/02_rain_gauges_to_a_rain_map"
    "Hydrology/03_groundwater_and_springs"
    "Imagery and classification/01_land_cover_classification"
    "Machine learning/01_landslide_susceptibility_ml"
    "Machine learning/02_parallel_calibration_and_learning"
    "Statistics/01_statistics_and_charts"
    "Statistics/02_distributions_and_extremes"
    "Statistics/03_return_periods_gumbel"
    "Terrain/01_terrain_analysis"
    "Terrain/02_dem_download_and_terrain_products"
    "Vectors/01_vector_processing")
  foreach(ex IN LISTS FH_EXAMPLE_SCRIPTS)
    get_filename_component(ex_dir "${CMAKE_SOURCE_DIR}/data/examples/scripts/${ex}.as" DIRECTORY)
    string(REGEX REPLACE "[^A-Za-z0-9_]+" "_" ex_name "example_${ex}")
    add_test(NAME ${ex_name} COMMAND $<TARGET_FILE:fhscript> "${CMAKE_SOURCE_DIR}/data/examples/scripts/${ex}.as" -wd "${ex_dir}" -quiet
      WORKING_DIRECTORY $<TARGET_FILE_DIR:fhscript>)
    set_tests_properties(${ex_name} PROPERTIES LABELS "script;example" TIMEOUT 600)
  endforeach()
endif()

# ------------------------------------------------------------------------------
# Runs with downloaded data (a key is needed)
# ------------------------------------------------------------------------------
if(NOT "${FF_TEST_API_KEY}" STREQUAL "")
  set(FH_KEY_OUT "${FH_TEST_OUTPUT_DIR}/key")
  file(MAKE_DIRECTORY "${FH_KEY_OUT}")
  # the area of the unit test MainCliFuncSuite.AutoHazardSimulation (EPSG:3857)
  set(FH_KEY_AREA -6827737.551573 1722546.650921 -6822960.237306 1714291.451866)
  if(TARGET fastflood)
    add_test(NAME fastflood_key_autohazard COMMAND $<TARGET_FILE:fastflood> -sim -key ${FF_TEST_API_KEY}
      -autohazard ${FH_KEY_AREA} flashfloodfluvialflood 50 medium -whout "${FH_KEY_OUT}/ff_wh.tif"
      WORKING_DIRECTORY $<TARGET_FILE_DIR:fastflood>)
    set_tests_properties(fastflood_key_autohazard PROPERTIES LABELS "key" TIMEOUT 1800)
  endif()
endif()

# ------------------------------------------------------------------------------
# PROJ for the programs run by the tests (fh, fhscript, the command-line programs): they look for proj.db next to the
# program and in the working folder, where a build has none, so they get the proj.db of the PROJ library linked
# (FH_PROJ_DATA_DIR, as the unit tests). Without it, coordinate systems are unknown ("Failed to process SRS
# definition: EPSG:4326") and the scripts fail. A PROJ_DATA set in the environment of ctest is kept.
# ------------------------------------------------------------------------------
if(DEFINED ENV{PROJ_DATA})
  set(_fh_test_proj "$ENV{PROJ_DATA}")
else()
  set(_fh_test_proj "${FH_PROJ_DATA_DIR}")
endif()
get_property(_fh_cli_tests DIRECTORY PROPERTY TESTS)
if(_fh_cli_tests AND EXISTS "${_fh_test_proj}/proj.db")
  set_property(TEST ${_fh_cli_tests} APPEND PROPERTY ENVIRONMENT "PROJ_DATA=${_fh_test_proj}")
elseif(_fh_cli_tests)
  message(WARNING "No proj.db in ${_fh_test_proj} (FH_PROJ_DATA_DIR): the script and example tests will fail. "
    "Set -DFH_PROJ_DATA_DIR=<folder with the proj.db of the PROJ library linked>.")
endif()

# fuzzing with libFuzzer (clang): test/fuzz/CMakeLists.txt
option(FH_FUZZ "Fuzz targets (libFuzzer; clang, with -fsanitize=fuzzer-no-link,address,undefined for the whole build)" OFF)
if(FH_FUZZ)
  add_subdirectory(fuzz)
endif()
