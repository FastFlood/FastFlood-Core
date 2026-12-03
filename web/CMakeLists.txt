file(GLOB_RECURSE FH_web_SRC CONFIGURE_DEPENDS
    *.cpp *.cxx *.c)
file(GLOB_RECURSE FH_web_HDR CONFIGURE_DEPENDS
    *.h  *.hpp)

add_library(FH_web STATIC ${FH_web_SRC} ${FH_web_HDR})
add_library(FH::web ALIAS FH_web)               # export-friendly name

target_link_libraries(FH_web
  PUBLIC               # PUBLIC → inherit includes + compile options
    FH::common FH::util FH::external FH::geospatial FH::algorithms FH::math FH::io)


target_include_directories(FH_web
 PUBLIC
   $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
   $<INSTALL_INTERFACE:include/web>)            # install target is optional

target_compile_features(FH_web PUBLIC cxx_std_20)

# Register for the top-level to auto-collect
get_property(_tmp GLOBAL PROPERTY FH_ALL_TARGETS)
list(APPEND _tmp web)
set_property(GLOBAL PROPERTY FH_ALL_TARGETS "${_tmp}")

target_link_libraries(FH_web PUBLIC FH::externallib)
