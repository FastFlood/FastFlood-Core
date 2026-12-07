# ===== module/CMakeLists.txt  (use real module name instead of “algorithms”) =====
file(GLOB_RECURSE FH_algorithms_SRC CONFIGURE_DEPENDS
     *.cpp *.cxx *.cc *.c
     *.cppm *.ixx *.mpp)                 # C++20 module units
file(GLOB_RECURSE FH_algorithms_HDR CONFIGURE_DEPENDS
     *.h *.hpp)

# a static library when the folder has source files, else header-only (an INTERFACE library: an archive without
# members is refused by the ar of macOS)
if(FH_algorithms_SRC)
    add_library(FH_algorithms STATIC ${FH_algorithms_SRC} ${FH_algorithms_HDR})
    set(_fh_link PUBLIC)
else()
    add_library(FH_algorithms INTERFACE)
    set(_fh_link INTERFACE)
endif()
add_library(FH::algorithms ALIAS FH_algorithms)

target_link_libraries(FH_algorithms
  INTERFACE              # PUBLIC → inherit includes + compile options
    FH::common)

target_link_libraries(FH_algorithms
  ${_fh_link}               # PUBLIC → inherit includes + compile options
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

target_link_libraries(FH_algorithms ${_fh_link} FH::externallib)
