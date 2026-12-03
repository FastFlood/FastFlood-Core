file(GLOB_RECURSE FH_common_SRC CONFIGURE_DEPENDS
    *.cpp *.cxx *.c)
file(GLOB_RECURSE FH_common_HDR CONFIGURE_DEPENDS
    *.h  *.hpp)

add_library(FH_common STATIC ${FH_common_SRC} ${FH_common_HDR})
add_library(FH::common ALIAS FH_common)               # export-friendly name

target_include_directories(FH_common
 PUBLIC
   $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
   $<INSTALL_INTERFACE:include/common>)            # install target is optional

target_compile_features(FH_common PUBLIC cxx_std_20)

# Register for the top-level to auto-collect
get_property(_tmp GLOBAL PROPERTY FH_ALL_TARGETS)
list(APPEND _tmp common)
set_property(GLOBAL PROPERTY FH_ALL_TARGETS "${_tmp}")
