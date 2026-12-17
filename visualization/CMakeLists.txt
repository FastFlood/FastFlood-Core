file(GLOB_RECURSE FH_visualization_SRC CONFIGURE_DEPENDS
    *.cpp *.cxx *.c)
file(GLOB_RECURSE FH_visualization_HDR CONFIGURE_DEPENDS
    *.h  *.hpp)

add_library(FH_visualization STATIC ${FH_visualization_SRC} ${FH_visualization_HDR})
add_library(FH::visualization ALIAS FH_visualization)               # export-friendly name


target_link_libraries(FH_visualization
  PUBLIC               # PUBLIC → inherit includes + compile options
    FH::util FH::scripting FH::external FH::geospatial FH::model FH::algorithms FH::math FH::io FH::web FH::common FH::externallib )

target_include_directories(FH_visualization
 PUBLIC
   $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
   $<BUILD_INTERFACE:${FH_BUNDLED_INCLUDE}>
   $<INSTALL_INTERFACE:include/visualization>)            # install target is optional

target_compile_features(FH_visualization PUBLIC cxx_std_20)

# the standard library and the large headers compiled once for all files of the interface (option FH_PCH)
if(FH_PCH)
  target_precompile_headers(FH_visualization PRIVATE "$<$<COMPILE_LANGUAGE:CXX>:${CMAKE_SOURCE_DIR}/common/fhpch.h>")
  # (files that need the native handles of GLFW: their define has to come before any GLFW header)
  set_source_files_properties(${CMAKE_CURRENT_SOURCE_DIR}/ui/fhdesktopui.cpp ${CMAKE_CURRENT_SOURCE_DIR}/ui/fhdesktopattention.cpp
                              ${CMAKE_CURRENT_SOURCE_DIR}/ui/fhdesktoptouch.cpp
                              PROPERTIES SKIP_PRECOMPILE_HEADERS ON)
endif()

# the GPU solver of the dynamic flood model (the window manager makes its contexts): OpenGL 4.3 compute shaders, not on
# macOS and not in the browser (WebGL 2 has no compute shaders)
if(NOT APPLE AND NOT EMSCRIPTEN)
    target_compile_definitions(FH_visualization PRIVATE FF_HAS_FULLFLOOD_GPU=1)
    if(TARGET fh_webgpu)
        target_link_libraries(FH_visualization PUBLIC fh_webgpu)
    endif()
endif()

# the experimental multi-hazard system: its tools (option FH_EXPERIMENTAL, experimental/CMakeLists.txt)
if(FH_EXPERIMENTAL)
  target_sources(FH_visualization PRIVATE ${CMAKE_SOURCE_DIR}/experimental/multihazard/mhtools.cpp)
  target_link_libraries(FH_visualization PUBLIC FH_experimental)
endif()

# Register for the top-level to auto-collect
get_property(_tmp GLOBAL PROPERTY FH_ALL_TARGETS)
list(APPEND _tmp visualization)
set_property(GLOBAL PROPERTY FH_ALL_TARGETS "${_tmp}")

target_link_libraries(FH_visualization PUBLIC FH::externallib)

# the server (cpp-httplib, fhserver.cpp) uses the sockets of Windows
if(WIN32)
  target_link_libraries(FH_visualization PUBLIC ws2_32)
endif()
