
file(GLOB_RECURSE FH_io_SRC CONFIGURE_DEPENDS
     *.cpp *.cxx *.cc *.c
     *.cppm *.ixx *.mpp)                 # C++20 module units
file(GLOB_RECURSE FH_io_HDR CONFIGURE_DEPENDS
     *.h *.hpp)

# a static library when the folder has source files, else header-only (an INTERFACE library: an archive without
# members is refused by the ar of macOS)
if(FH_io_SRC)
    add_library(FH_io STATIC ${FH_io_SRC} ${FH_io_HDR})
    set(_fh_link PUBLIC)
else()
    add_library(FH_io INTERFACE)
    set(_fh_link INTERFACE)
endif()
add_library(FH::io ALIAS FH_io)

target_link_libraries(FH_io
  ${_fh_link}               # PUBLIC → inherit includes + compile options
    FH::common FH::util FH::external FH::geospatial FH::math)

target_include_directories(FH_io
  INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
    $<INSTALL_INTERFACE:include/io>)

target_compile_features(FH_io INTERFACE cxx_std_20)

# Register for the parent script
get_property(targets GLOBAL PROPERTY FH_ALL_TARGETS)
list(APPEND targets io)
set_property(GLOBAL PROPERTY FH_ALL_TARGETS "${targets}")
target_link_libraries(FH_io ${_fh_link} FH::externallib)
