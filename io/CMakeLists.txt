
file(GLOB_RECURSE FH_io_SRC CONFIGURE_DEPENDS
     *.cpp *.cxx *.cc *.c
     *.cppm *.ixx *.mpp)                 # C++20 module units
file(GLOB_RECURSE FH_io_HDR CONFIGURE_DEPENDS
     *.h *.hpp)

 if(true)
    add_library(FH_io STATIC ${FH_io_SRC} ${FH_io_HDR})
else()
    add_library(FH_io INTERFACE)
endif()
add_library(FH::io ALIAS FH_io)

target_link_libraries(FH_io
  PUBLIC               # PUBLIC → inherit includes + compile options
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
target_link_libraries(FH_io PUBLIC FH::externallib)
