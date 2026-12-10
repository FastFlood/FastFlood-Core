# ------------------------------------------------------------------------------
# Fuzzing (option FH_FUZZ, clang): programs of libFuzzer that feed random and mutated input to the code that reads
# what comes from elsewhere, with AddressSanitizer and UndefinedBehaviorSanitizer:
#   fuzz_scenariolink   links to scenarios and the answers of the share service (scenariolink.h, simhistory.h)
#   fuzz_pmtiles        the directories of PMTiles archives (io/pmtiles.h)
#   fuzz_script         the compiler of scripts (the preprocessor and AngelScript; compiled, never run)
# Each starts from its corpus (test/fuzz/corpus/<name>); .github/workflows/fuzz.yml runs them (weekly, by hand, or on
# a pull request with the label fuzz) and keeps what made them crash. By hand:
#   cmake -S . -B build-fuzz -G Ninja -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ -DFH_FUZZ=ON \
#         -DCMAKE_CXX_FLAGS="-fsanitize=fuzzer-no-link,address,undefined" -DCMAKE_C_FLAGS="-fsanitize=fuzzer-no-link,address,undefined"
#   cmake --build build-fuzz --target fuzz_scenariolink && build-fuzz/test/fuzz/fuzz_scenariolink -max_total_time=60 test/fuzz/corpus/scenariolink
# ------------------------------------------------------------------------------

if(NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  message(WARNING "FH_FUZZ needs clang (libFuzzer): no fuzz targets")
  return()
endif()

foreach(_fz IN ITEMS scenariolink pmtiles script)
  add_executable(fuzz_${_fz} fuzz_${_fz}.cc)
  target_compile_options(fuzz_${_fz} PRIVATE -fsanitize=fuzzer,address,undefined)
  target_link_options(fuzz_${_fz} PRIVATE -fsanitize=fuzzer,address,undefined)
  target_compile_definitions(fuzz_${_fz} PRIVATE
    FH_TEST_BUILD=1
    FH_TEST_OUTPUT_DIR="${CMAKE_BINARY_DIR}/test_output"
    FH_TEST_DATA_DIR="${CMAKE_SOURCE_DIR}/data"
    FH_TEST_PROJ_DIR="${FH_PROJ_DATA_DIR}")
  target_include_directories(fuzz_${_fz} PRIVATE "${FH_BUNDLED_INCLUDE}" "${CMAKE_SOURCE_DIR}")
  target_link_libraries(fuzz_${_fz} PRIVATE
    FH::app FH::model FH::algorithms FH::math FH::io FH::web FH::geospatial FH::util FH::common FH::external FH::externallib
    ${FH_ALL_LIBS} ${FH_LINK_LIBS} ${FH_PLATFORM_LIBS} FH_includes)
  if(FF_HAS_VISUAL)
    target_link_libraries(fuzz_${_fz} PRIVATE glfw OpenGL::GL)
  endif()
endforeach()
