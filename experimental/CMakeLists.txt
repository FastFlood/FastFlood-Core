# EXPERIMENTAL: the multi-hazard system (option FH_EXPERIMENTAL). Its own library, namespace (fhexp) and tool names
# (Experimental*), so it can change without touching the established models; Jolt Physics for the rigid bodies
# (external/jolt, MIT). The tools (multihazard/mhtools.cpp) are compiled into the interface library, which registers
# them (visualization/CMakeLists.txt).
add_subdirectory(${CMAKE_SOURCE_DIR}/external/jolt ${CMAKE_BINARY_DIR}/external/jolt)

add_library(FH_experimental STATIC
  multihazard/mhbodies.cpp
  multihazard/mhbodies.h
  multihazard/mhcoupler.h
  multihazard/mhtrees.h
  multihazard/mhtrigger.h
  multihazard/mhgusts.h
  multihazard/mhgustsmaps.h)
add_library(FH::experimental ALIAS FH_experimental)
target_link_libraries(FH_experimental PUBLIC Jolt FH::model FH::geospatial FH::util FH::common)
target_include_directories(FH_experimental PUBLIC
  $<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}>
  $<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/model>
  $<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/geospatial>
  $<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/common>
  $<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/util>
  $<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/math>
  $<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/external>
  $<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/io>)
target_compile_definitions(FH_experimental PUBLIC FH_EXPERIMENTAL=1)
target_compile_features(FH_experimental PUBLIC cxx_std_20)
