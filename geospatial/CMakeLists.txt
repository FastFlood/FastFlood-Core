file(GLOB_RECURSE FH_geospatial_SRC CONFIGURE_DEPENDS
    *.cpp *.cxx *.c)
file(GLOB_RECURSE FH_geospatial_HDR CONFIGURE_DEPENDS
    *.h  *.hpp)

add_library(FH_geospatial STATIC ${FH_geospatial_SRC} ${FH_geospatial_HDR})
add_library(FH::geospatial ALIAS FH_geospatial)

# Link against utility, common, external, and the pre-built static archive interfaces
target_link_libraries(FH_geospatial
  PUBLIC
    FH::util
    FH::common
    FH::external
    FH::externallib)

# Include directories: project sources, shared external headers, and install path
target_include_directories(FH_geospatial
  PUBLIC
    # 1) Module's own source directory
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
    # 2) Shared 'external/include' folder for dependencies
    $<BUILD_INTERFACE:${FH_BUNDLED_INCLUDE}>
    # 3) Installed headers path
    $<INSTALL_INTERFACE:include/geospatial>)

target_compile_features(FH_geospatial PUBLIC cxx_std_20)

# Register with the top-level for auto-collection
get_property(_tmp GLOBAL PROPERTY FH_ALL_TARGETS)
list(APPEND _tmp geospatial)
set_property(GLOBAL PROPERTY FH_ALL_TARGETS "${_tmp}")
