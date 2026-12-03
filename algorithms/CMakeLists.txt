# ===== module/CMakeLists.txt  (use real module name instead of “algorithms”) =====
file(GLOB_RECURSE FH_algorithms_SRC CONFIGURE_DEPENDS
     *.cpp *.cxx *.cc *.c
     *.cppm *.ixx *.mpp)                 # C++20 module units
file(GLOB_RECURSE FH_algorithms_HDR CONFIGURE_DEPENDS
     *.h *.hpp)

if(true)
    add_library(FH_algorithms STATIC ${FH_algorithms_SRC} ${FH_algorithms_HDR})
else()
    add_library(FH_algorithms INTERFACE)
endif()
add_library(FH::algorithms ALIAS FH_algorithms)

target_link_libraries(FH_algorithms
  INTERFACE              # PUBLIC → inherit includes + compile options
    FH::common)

target_link_libraries(FH_algorithms
  PUBLIC               # PUBLIC → inherit includes + compile options
    FH::common FH::util FH::external FH::geospatial FH::math FH::externallib)

target_include_directories(FH_algorithms
  INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
    $<BUILD_INTERFACE:${FH_BUNDLED_INCLUDE}>
    $<INSTALL_INTERFACE:include/algorithms>)

target_compile_features(FH_algorithms INTERFACE cxx_std_20)

# Register for the parent script
get_property(targets GLOBAL PROPERTY FH_ALL_TARGETS)
list(APPEND targets algorithms)
set_property(GLOBAL PROPERTY FH_ALL_TARGETS "${targets}")

target_link_libraries(FH_algorithms PUBLIC FH::externallib)
