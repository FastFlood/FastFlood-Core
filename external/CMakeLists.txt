file(GLOB_RECURSE FH_external_SRC CONFIGURE_DEPENDS
    *.cpp *.cxx *.c)
file(GLOB_RECURSE FH_external_HDR CONFIGURE_DEPENDS
    *.h  *.hpp)

file(GLOB_RECURSE GLAD_SRC
     "glad.c"
)
file(GLOB_RECURSE GLFW_EXT_SRC
     "glfw/*.c"
)

list(REMOVE_ITEM FH_external_SRC ${GLAD_SRC})
list(REMOVE_ITEM FH_external_SRC ${GLFW_EXT_SRC})
add_library(FH_external STATIC ${FH_external_SRC} ${FH_external_HDR})
add_library(FH::external ALIAS FH_external)               # export-friendly name
target_include_directories(FH_external SYSTEM
  INTERFACE
    # 1) your own GDAL build’s headers
    $<BUILD_INTERFACE:${FH_BUNDLED_INCLUDE}>
    # 2) then everything MSYS2 provides
    $<$<BOOL:${MINGW}>:$<BUILD_INTERFACE:/mingw64/include>>
)

# (third-party code: its headers are system headers for the rest of the build, and its own sources compile without
# warnings, they are not ours to fix; a change to a copy here is marked "FastHazard change" in the file)
if(NOT MSVC)
  target_compile_options(FH_external PRIVATE -w)
endif()
target_include_directories(FH_external SYSTEM
 PUBLIC
   $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
   # the interface (Dear ImGui, ImPlot and the text editor)
   $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/imgui>
   $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/imgui/backends>
   $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/implot>
   $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/imguitexteditor>
   $<INSTALL_INTERFACE:include/external>)            # install target is optional


target_compile_features(FH_external PUBLIC cxx_std_20)

# the window and opengl libraries for nanogui (glfw is built from external/glfw)
if(FF_HAS_VISUAL)
  if(TARGET glfw)
    target_link_libraries(FH_external PUBLIC glfw)
  endif()
  if(TARGET glad)
    target_link_libraries(FH_external PUBLIC glad)
  endif()
  target_link_libraries(FH_external PUBLIC OpenGL::GL)
endif()

# Register for the top-level to auto-collect
get_property(tmp GLOBAL PROPERTY FH_ALL_TARGETS)
list(APPEND tmp external)
set_property(GLOBAL PROPERTY FH_ALL_TARGETS "${tmp}")
