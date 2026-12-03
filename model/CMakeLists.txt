
file(GLOB_RECURSE FH_model_SRC CONFIGURE_DEPENDS
     *.cpp *.cxx *.cc *.c
     *.cppm *.ixx *.mpp)                 # C++20 module units
file(GLOB_RECURSE FH_model_HDR CONFIGURE_DEPENDS
     *.h *.hpp)

if(true)
    add_library(FH_model STATIC ${FH_model_SRC} ${FH_model_HDR})
else()
    add_library(FH_model INTERFACE)
endif()
add_library(FH::model ALIAS FH_model)

target_link_libraries(FH_model
  PUBLIC               # PUBLIC → inherit includes + compile options
    FH::common FH::util FH::external FH::geospatial FH::algorithms FH::math FH::io)

target_include_directories(FH_model
  PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
    $<INSTALL_INTERFACE:include/model>)

target_compile_features(FH_model PUBLIC cxx_std_20)

# Register for the parent script
get_property(targets GLOBAL PROPERTY FH_ALL_TARGETS)
list(APPEND targets model)
set_property(GLOBAL PROPERTY FH_ALL_TARGETS "${targets}")

target_link_libraries(FH_model PUBLIC FH::externallib)
