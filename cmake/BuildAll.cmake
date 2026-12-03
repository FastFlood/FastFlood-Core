# ------------------------------------------------------------------------------
# Build everything: the programs, optionally the tests (built and run) and optionally the packages
#
#   cmake --build <build> --target build_all        every program: fh, fh_minimal and all command line programs
#                                                   (+ tests and packages when FH_ALL_TESTS / FH_ALL_PACKAGES are ON)
#   cmake --build <build> --target build_programs   only the programs
#   cmake --build <build> --target check            build the programs and the tests, run all tests (ctest)
#   cmake --build <build> --target check_unit       only the unit tests (ctest -L unit)
#   cmake --build <build> --target check_smoke      the programs start and print their options (ctest -L smoke)
#   cmake --build <build> --target check_feature    the models and simulations offline on synthetic data
#   cmake --build <build> --target check_app        feature tests of the application (fh -run, needs FH_TEST_APP)
#   cmake --build <build> --target release          all packages of this platform, with checksums (official builds)
#   cmake --build <build> --target release_all      the tests, then the release
#
# Options (cmake -D...=ON):
#   FH_ALL_TESTS      build_all also builds and runs the tests
#   FH_ALL_PACKAGES   build_all also makes the packages (the targets dist and dist_zip, official builds)
#   FH_TEST_JOBS      the number of tests ctest runs at the same time (default 1: the models use all cores)
# ------------------------------------------------------------------------------

option(FH_ALL_TESTS "build_all: also build and run the tests" OFF)
option(FH_ALL_PACKAGES "build_all: also make the installers, standalone zip and archives" OFF)
set(FH_TEST_JOBS 1 CACHE STRING "Number of tests that ctest runs at the same time")

# every executable defined in a folder (and its sub folders)
function(fh_collect_executables dir out)
  set(result "")
  get_property(targets DIRECTORY "${dir}" PROPERTY BUILDSYSTEM_TARGETS)
  foreach(t IN LISTS targets)
    get_target_property(type ${t} TYPE)
    if(type STREQUAL "EXECUTABLE")
      list(APPEND result ${t})
    endif()
  endforeach()
  get_property(subdirs DIRECTORY "${dir}" PROPERTY SUBDIRECTORIES)
  foreach(sd IN LISTS subdirs)
    fh_collect_executables("${sd}" sub)
    list(APPEND result ${sub})
  endforeach()
  set(${out} "${result}" PARENT_SCOPE)
endfunction()

fh_collect_executables("${CMAKE_SOURCE_DIR}/app" FH_ALL_PROGRAMS)
list(REMOVE_DUPLICATES FH_ALL_PROGRAMS)
message(STATUS "build_all programs: ${FH_ALL_PROGRAMS}")

add_custom_target(build_programs DEPENDS ${FH_ALL_PROGRAMS}
  COMMENT "Built all programs: ${FH_ALL_PROGRAMS}")

# the tests: run with ctest from the build folder, the output of failing tests is shown
set(FH_CTEST_ARGS --output-on-failure -j ${FH_TEST_JOBS} -C $<CONFIG>)
if(TARGET test_suite)
  set(FH_TEST_DEPENDS build_programs test_suite)
  add_custom_target(check
    COMMAND "${CMAKE_CTEST_COMMAND}" ${FH_CTEST_ARGS}
    WORKING_DIRECTORY "${CMAKE_BINARY_DIR}" DEPENDS ${FH_TEST_DEPENDS} USES_TERMINAL VERBATIM
    COMMENT "Running all tests")
  foreach(label unit smoke feature app key)
    add_custom_target(check_${label}
      COMMAND "${CMAKE_CTEST_COMMAND}" ${FH_CTEST_ARGS} -L ${label}
      WORKING_DIRECTORY "${CMAKE_BINARY_DIR}" DEPENDS ${FH_TEST_DEPENDS} USES_TERMINAL VERBATIM
      COMMENT "Running the ${label} tests")
  endforeach()
endif()

# the packages (cpack, as the targets dist and dist_zip, official builds)
set(FH_PACKAGE_COMMAND "")
if(TARGET dist)
  set(FH_PACKAGE_COMMAND COMMAND "${CMAKE_CPACK_COMMAND}" -C $<CONFIG> --config "${CMAKE_BINARY_DIR}/CPackConfig.cmake")
endif()
set(FH_TEST_COMMAND "")
if(TARGET test_suite)
  set(FH_TEST_COMMAND COMMAND "${CMAKE_CTEST_COMMAND}" ${FH_CTEST_ARGS})
endif()

# build_all: the programs, then (with the options) the tests and then the packages: the commands run in this order and
# stop at the first that fails, so no packages are made when a test fails
set(FH_BUILD_ALL_DEPENDS build_programs)
set(FH_BUILD_ALL_COMMANDS "")
if(FH_ALL_TESTS)
  if(TARGET test_suite)
    list(APPEND FH_BUILD_ALL_DEPENDS test_suite)
    list(APPEND FH_BUILD_ALL_COMMANDS ${FH_TEST_COMMAND})
  else()
    message(WARNING "FH_ALL_TESTS: the tests are not built (FH_BUILD_TESTS is OFF)")
  endif()
endif()
if(FH_ALL_PACKAGES)
  if(FH_PACKAGE_COMMAND)
    list(APPEND FH_BUILD_ALL_COMMANDS ${FH_PACKAGE_COMMAND})
  else()
    message(WARNING "FH_ALL_PACKAGES: there is no packaging (ENABLE_INSTALLER is OFF)")
  endif()
endif()
if(FH_BUILD_ALL_COMMANDS)
  add_custom_target(build_all ${FH_BUILD_ALL_COMMANDS}
    WORKING_DIRECTORY "${CMAKE_BINARY_DIR}" DEPENDS ${FH_BUILD_ALL_DEPENDS} USES_TERMINAL VERBATIM
    COMMENT "Building all programs (tests: ${FH_ALL_TESTS}, packages: ${FH_ALL_PACKAGES})")
else()
  add_custom_target(build_all DEPENDS ${FH_BUILD_ALL_DEPENDS}
    COMMENT "Building all programs")
endif()

# release_all (the tests, then the release): official builds
set(FH_RELEASE_DEPENDS build_programs)
if(TARGET test_suite)
  list(APPEND FH_RELEASE_DEPENDS test_suite)
endif()
