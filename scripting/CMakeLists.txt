file(GLOB_RECURSE FH_scripting_SRC CONFIGURE_DEPENDS
    *.cpp *.cxx *.c)
file(GLOB_RECURSE FH_scripting_HDR CONFIGURE_DEPENDS
    *.h  *.hpp)

add_library(FH_scripting STATIC ${FH_scripting_SRC} ${FH_scripting_HDR})
add_library(FH::scripting ALIAS FH_scripting)               # export-friendly name

target_link_libraries(FH_scripting
  PUBLIC               # PUBLIC → inherit includes + compile options
    FH::geospatial FH::model FH::algorithms FH::math FH::io FH::web FH::util FH::common FH::util FH::external FH::externallib)


target_include_directories(FH_scripting
 PUBLIC
   $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
   $<BUILD_INTERFACE:${FH_BUNDLED_INCLUDE}>
   $<INSTALL_INTERFACE:include/scripting>)            # install target is optional

target_compile_features(FH_scripting PUBLIC cxx_std_20)

# Register for the top-level to auto-collect
get_property(_tmp GLOBAL PROPERTY FH_ALL_TARGETS)
list(APPEND _tmp scripting)
set_property(GLOBAL PROPERTY FH_ALL_TARGETS "${_tmp}")

target_link_libraries(FH_scripting PUBLIC FH::externallib)
