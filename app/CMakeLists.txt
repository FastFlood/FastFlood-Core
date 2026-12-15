# ---------------------------------------------------------------------------
#  app/CMakeLists.txt     –  builds the shared 'app' library plus the two
#                            entry-point executables in this folder.
# ---------------------------------------------------------------------------

# ---------------------------------------------------------------------------
# 1.  Collect every source/header inside app/, except the two main() files
# ---------------------------------------------------------------------------
file(GLOB_RECURSE APP_ALL_SRC CONFIGURE_DEPENDS
     *.cpp  *.cxx  *.cc
     *.hpp  *.h)

# Absolute paths to the entry-points so we can remove them from the list
set(FH_GUI_MAIN      ${CMAKE_CURRENT_SOURCE_DIR}/fh/main.cpp)
set(FH_MINIMAL_MAIN  ${CMAKE_CURRENT_SOURCE_DIR}/fh_minimal/main.cpp)
set(FH_SCRIPT_MAIN   ${CMAKE_CURRENT_SOURCE_DIR}/fhscript/main.cpp)
set(FF_CLI_MAIN      ${CMAKE_CURRENT_SOURCE_DIR}/ff_cli/fastflood_cmd.cpp)
set(FS_CLI_MAIN      ${CMAKE_CURRENT_SOURCE_DIR}/fs_cli/fastslide_cmd.cpp)
set(FW_CLI_MAIN      ${CMAKE_CURRENT_SOURCE_DIR}/fw_cli/fastwind_cmd.cpp)

set(FH_CLI_MAIN      ${CMAKE_CURRENT_SOURCE_DIR}/fh_cli/fastheat_cmd.cpp)

set(FHA_CLI_MAIN      ${CMAKE_CURRENT_SOURCE_DIR}/fha_cli/fasthail_cmd.cpp)

set(FD_CLI_MAIN      ${CMAKE_CURRENT_SOURCE_DIR}/fd_cli/fastdrought_cmd.cpp)

set(FC_CLI_MAIN      ${CMAKE_CURRENT_SOURCE_DIR}/fc_cli/fastcoast_cmd.cpp)

set(FT_CLI_MAIN      ${CMAKE_CURRENT_SOURCE_DIR}/ft_cli/fasttsunami_cmd.cpp)
set(FDEM_CLI_MAIN    ${CMAKE_CURRENT_SOURCE_DIR}/fdem_cli/fastdem_cmd.cpp)
set(FX_CLI_MAIN      ${CMAKE_CURRENT_SOURCE_DIR}/fx_cli/fastexposure_cmd.cpp)

set(FE_CLI_MAIN      ${CMAKE_CURRENT_SOURCE_DIR}/fe_cli/fasterosion_cmd.cpp)

set(FN_CLI_MAIN      ${CMAKE_CURRENT_SOURCE_DIR}/fn_cli/fastnoise_cmd.cpp)

set(FR_CLI_MAIN      ${CMAKE_CURRENT_SOURCE_DIR}/fr_cli/fastrisk_cmd.cpp)

set(FWF_CLI_MAIN      ${CMAKE_CURRENT_SOURCE_DIR}/fwf_cli/fastfire_cmd.cpp)


list(REMOVE_ITEM APP_ALL_SRC
    ${FH_GUI_MAIN}
    ${FH_MINIMAL_MAIN}
    ${FH_SCRIPT_MAIN}
    ${FF_CLI_MAIN}
    ${FS_CLI_MAIN}
    ${FW_CLI_MAIN}
    ${FH_CLI_MAIN}
    ${FHA_CLI_MAIN}
    ${FD_CLI_MAIN}
    ${FC_CLI_MAIN}
    ${FT_CLI_MAIN}
    ${FE_CLI_MAIN}
    ${FN_CLI_MAIN}
    ${FR_CLI_MAIN}
    ${FWF_CLI_MAIN})
# ---------------------------------------------------------------------------
# 2.  Create the 'FH_app' static library from the remaining files
# ---------------------------------------------------------------------------
add_library(FH_app STATIC ${APP_ALL_SRC})
add_library(FH::app ALIAS FH_app)


target_link_libraries(FH_app
  PUBLIC               # PUBLIC → inherit includes + compile options
    FH::algorithms FH::math FH::io FH::common FH::util FH::external FH::geospatial )

target_include_directories(FH_app
  PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
    $<BUILD_INTERFACE:${FH_BUNDLED_INCLUDE}>
    $<INSTALL_INTERFACE:include/app>)

target_compile_features(FH_app PUBLIC cxx_std_20)

# Register with the global list so the top-level script can auto-collect it
get_property(targets GLOBAL PROPERTY FH_ALL_TARGETS)
list(APPEND targets app)
set_property(GLOBAL PROPERTY FH_ALL_TARGETS "${targets}")

# (WebAssembly: only the library; the module for the browser is wasm/CMakeLists.txt, there are no programs)
if(EMSCRIPTEN)
  return()
endif()
message("${FH_ALL_LIBS}")
# ---------------------------------------------------------------------------
# 3.  Pull in the lists prepared by the top-level CMakeLists.txt
# ---------------------------------------------------------------------------
#get_property(FH_ALL_LIBS         GLOBAL PROPERTY FH_ALL_LIBS)
#get_property(FH_LIBS_NO_VIS_SCR  GLOBAL PROPERTY FH_LIBS_NO_VIS_SCRIPT)
#get_property(FH_LINK_LIBS        GLOBAL PROPERTY FH_LINK_LIBS)

# Add the freshly-built app library to the link sets
list(APPEND FH_ALL_LIBS         FH::app)
list(APPEND FH_LIBS_NO_VIS_SCR  FH::app)

if(FF_BUILD_STATIC )
    list(APPEND FH_LINK_LIBS ${fh_static_libs})
    message("Final list of libs to link: ")
    message("${FH_LINK_LIBS}")
    message("${FH_ALL_LIBS}")
endif()

print_target_contents(FH_externallib)

# -----------------------------------------------FH::external----------------------------
# 4.  Build the two executables
# ---------------------------------------------------------------------------
# the visual FastHazard application (map, data catalog, toolbox, hazard models, simulations, scripting)
if(FF_HAS_VISUAL)
    add_executable(fh        ${FH_GUI_MAIN})
    target_include_directories(fh PUBLIC "${FH_BUNDLED_INCLUDE}")
    target_link_libraries(fh  PUBLIC FH::app FH::visualization FH::scripting FH::common FH::util FH::external FH::geospatial FH::model FH::algorithms FH::math FH::io FH::web FH::externallib ${FH_ALL_LIBS} ${FH_LINK_LIBS}
        ${FH_PLATFORM_LIBS} )
    # the GPU solver of the dynamic flood model (OpenGL 4.3 compute shaders, not available on macOS, nor in the browser:
    # WebGL 2 has no compute shaders)
    if(NOT APPLE AND NOT EMSCRIPTEN)
        target_compile_definitions(fh PRIVATE FF_HAS_FULLFLOOD_GPU=1)
        if(TARGET fh_webgpu)
            target_link_libraries(fh PRIVATE fh_webgpu)
        endif()
    endif()
    target_compile_options(fh PRIVATE -O3)
    # on Windows a window program: no console window opens with the application (started from a console, the messages
    # still go there, see util/platform/fhconsole.h); FH_GUI_CONSOLE=ON keeps the console window, for debugging
    option(FH_GUI_CONSOLE "Keep a console window with the visual application on Windows" OFF)
    if(WIN32 AND NOT FH_GUI_CONSOLE)
        if(MSVC)
            target_link_options(fh PRIVATE /SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup)
        else()
            target_link_options(fh PRIVATE -mwindows)
        endif()
    endif()

    # the geographic shell without the hazards (the same modules, configured with FHAppConfig; also the example of a
    # program made with the shell)
    add_executable(fh_minimal ${FH_MINIMAL_MAIN})
    target_include_directories(fh_minimal PUBLIC "${FH_BUNDLED_INCLUDE}")
    target_link_libraries(fh_minimal PUBLIC FH::app FH::visualization FH::scripting FH::common FH::util FH::external FH::geospatial FH::model FH::algorithms FH::math FH::io FH::web FH::externallib ${FH_ALL_LIBS} ${FH_LINK_LIBS}
        ${FH_PLATFORM_LIBS} glfw OpenGL::GL FH_includes)
    target_compile_options(fh_minimal PRIVATE -O3)

    # runs one script without a window and quits (batch work, servers, the script tests): fhscript script.as -wd folder
    add_executable(fhscript ${FH_SCRIPT_MAIN})
    target_include_directories(fhscript PUBLIC "${FH_BUNDLED_INCLUDE}")
    target_link_libraries(fhscript PUBLIC FH::app FH::visualization FH::scripting FH::common FH::util FH::external FH::geospatial FH::model FH::algorithms FH::math FH::io FH::web FH::externallib ${FH_ALL_LIBS} ${FH_LINK_LIBS}
        ${FH_PLATFORM_LIBS} glfw OpenGL::GL FH_includes)
    target_compile_options(fhscript PRIVATE -O3)
endif()

add_executable(fastflood ${FF_CLI_MAIN})
target_include_directories(fastflood PUBLIC "${FH_BUNDLED_INCLUDE}")
target_link_libraries(fastflood PUBLIC FH::app FH::model FH::algorithms FH::math FH::io FH::web FH::geospatial FH::util FH::common FH::external  FH::externallib ${FH_ALL_LIBS} ${FH_LINK_LIBS}
   ${FH_PLATFORM_LIBS} )

# fastflood with the GPU solver of the dynamic model (options -gpu, -gpudevice, -gpulist, -gpuexact): the same code as
# fastflood, linked with glfw and OpenGL. Not on macOS (no OpenGL 4.3 compute shaders there).
if(FF_HAS_VISUAL AND NOT APPLE)
    add_executable(ff_cli_gpu ${FF_CLI_MAIN})
    set_target_properties(ff_cli_gpu PROPERTIES OUTPUT_NAME fastflood_gpu)
    target_compile_definitions(ff_cli_gpu PRIVATE FF_CLI_GPU=1 FF_HAS_FULLFLOOD_GPU=1)
    target_include_directories(ff_cli_gpu PUBLIC "${FH_BUNDLED_INCLUDE}")
    target_link_libraries(ff_cli_gpu PUBLIC FH::app FH::model FH::algorithms FH::math FH::io FH::web FH::geospatial FH::util FH::common FH::external  FH::externallib ${FH_ALL_LIBS} ${FH_LINK_LIBS}
       glfw glad OpenGL::GL ${FH_PLATFORM_LIBS} )
    if(TARGET fh_webgpu)
        target_link_libraries(ff_cli_gpu PRIVATE fh_webgpu)
    endif()
endif()


add_executable(fastslide ${FS_CLI_MAIN})
target_include_directories(fastslide PUBLIC "${FH_BUNDLED_INCLUDE}")
target_link_libraries(fastslide PUBLIC FH::app FH::model FH::algorithms FH::math FH::io FH::web FH::geospatial FH::util FH::common FH::external  FH::externallib ${FH_ALL_LIBS} ${FH_LINK_LIBS}
        ${FH_PLATFORM_LIBS} )

add_executable(fastwind ${FW_CLI_MAIN})
target_include_directories(fastwind PUBLIC "${FH_BUNDLED_INCLUDE}")
target_link_libraries(fastwind PUBLIC FH::app FH::model FH::algorithms FH::math FH::io FH::web FH::geospatial FH::util FH::common FH::external  FH::externallib ${FH_ALL_LIBS} ${FH_LINK_LIBS}
        ${FH_PLATFORM_LIBS} )

# fastwind with the GPU for the dynamic mode (-dynamic, -dynamic_gpu): the same code, linked with glfw and OpenGL, as
# fastflood_gpu
if(FF_HAS_VISUAL AND NOT APPLE)
    add_executable(fw_cli_gpu ${FW_CLI_MAIN})
    set_target_properties(fw_cli_gpu PROPERTIES OUTPUT_NAME fastwind_gpu)
    target_compile_definitions(fw_cli_gpu PRIVATE FF_HAS_FULLFLOOD_GPU=1)
    target_include_directories(fw_cli_gpu PUBLIC "${FH_BUNDLED_INCLUDE}")
    target_link_libraries(fw_cli_gpu PUBLIC FH::app FH::model FH::algorithms FH::math FH::io FH::web FH::geospatial FH::util FH::common FH::external  FH::externallib ${FH_ALL_LIBS} ${FH_LINK_LIBS}
       glfw glad OpenGL::GL ${FH_PLATFORM_LIBS} )
    if(TARGET fh_webgpu)
        target_link_libraries(fw_cli_gpu PRIVATE fh_webgpu)
    endif()
endif()


add_executable(fastheat ${FH_CLI_MAIN})
target_include_directories(fastheat PUBLIC "${FH_BUNDLED_INCLUDE}")
target_link_libraries(fastheat PUBLIC FH::app FH::model FH::algorithms FH::math FH::io FH::web FH::geospatial FH::util FH::common FH::external  FH::externallib ${FH_ALL_LIBS} ${FH_LINK_LIBS}
        ${FH_PLATFORM_LIBS} )

add_executable(fasthail ${FHA_CLI_MAIN})
target_include_directories(fasthail PUBLIC "${FH_BUNDLED_INCLUDE}")
target_link_libraries(fasthail PUBLIC FH::app FH::model FH::algorithms FH::math FH::io FH::web FH::geospatial FH::util FH::common FH::external  FH::externallib ${FH_ALL_LIBS} ${FH_LINK_LIBS}
        ${FH_PLATFORM_LIBS} )

add_executable(fastdrought ${FD_CLI_MAIN})
target_include_directories(fastdrought PUBLIC "${FH_BUNDLED_INCLUDE}")
target_link_libraries(fastdrought PUBLIC FH::app FH::model FH::algorithms FH::math FH::io FH::web FH::geospatial FH::util FH::common FH::external  FH::externallib ${FH_ALL_LIBS} ${FH_LINK_LIBS}
        ${FH_PLATFORM_LIBS} )


add_executable(fastcoast ${FC_CLI_MAIN})
target_include_directories(fastcoast PUBLIC "${FH_BUNDLED_INCLUDE}")
target_link_libraries(fastcoast PUBLIC FH::app FH::model FH::algorithms FH::math FH::io FH::web FH::geospatial FH::util FH::common FH::external  FH::externallib ${FH_ALL_LIBS} ${FH_LINK_LIBS}
        ${FH_PLATFORM_LIBS} )


add_executable(fasttsunami ${FT_CLI_MAIN})
target_include_directories(fasttsunami PUBLIC "${FH_BUNDLED_INCLUDE}")
target_link_libraries(fasttsunami PUBLIC FH::app FH::model FH::algorithms FH::math FH::io FH::web FH::geospatial FH::util FH::common FH::external  FH::externallib ${FH_ALL_LIBS} ${FH_LINK_LIBS}
        ${FH_PLATFORM_LIBS} )

# elevation (national and global elevation, DTM filter, rivers) and exposure (buildings, roads, population) of an area
add_executable(fastdem ${FDEM_CLI_MAIN})
target_include_directories(fastdem PUBLIC "${FH_BUNDLED_INCLUDE}")
target_link_libraries(fastdem PUBLIC FH::app FH::model FH::algorithms FH::math FH::io FH::web FH::geospatial FH::util FH::common FH::external  FH::externallib ${FH_ALL_LIBS} ${FH_LINK_LIBS}
        ${FH_PLATFORM_LIBS} )

add_executable(fastexposure ${FX_CLI_MAIN})
target_include_directories(fastexposure PUBLIC "${FH_BUNDLED_INCLUDE}")
target_link_libraries(fastexposure PUBLIC FH::app FH::model FH::algorithms FH::math FH::io FH::web FH::geospatial FH::util FH::common FH::external  FH::externallib ${FH_ALL_LIBS} ${FH_LINK_LIBS}
        ${FH_PLATFORM_LIBS} )

add_executable(fasterosion ${FE_CLI_MAIN})
target_include_directories(fasterosion PUBLIC "${FH_BUNDLED_INCLUDE}")
target_link_libraries(fasterosion PUBLIC FH::app FH::model FH::algorithms FH::math FH::io FH::web FH::geospatial FH::util FH::common FH::external  FH::externallib ${FH_ALL_LIBS} ${FH_LINK_LIBS}
        ${FH_PLATFORM_LIBS} )

add_executable(fastnoise ${FN_CLI_MAIN})
target_include_directories(fastnoise PUBLIC "${FH_BUNDLED_INCLUDE}")
target_link_libraries(fastnoise PUBLIC FH::app FH::model FH::algorithms FH::math FH::io FH::web FH::geospatial FH::util FH::common FH::external  FH::externallib ${FH_ALL_LIBS} ${FH_LINK_LIBS}
        ${FH_PLATFORM_LIBS} )

add_executable(fastrisk ${FR_CLI_MAIN})
target_include_directories(fastrisk PUBLIC "${FH_BUNDLED_INCLUDE}")
target_link_libraries(fastrisk PUBLIC FH::app FH::model FH::algorithms FH::math FH::io FH::web FH::geospatial FH::util FH::common FH::external  FH::externallib ${FH_ALL_LIBS} ${FH_LINK_LIBS}
        ${FH_PLATFORM_LIBS} )

add_executable(fastwildfire ${FWF_CLI_MAIN})
target_include_directories(fastwildfire PUBLIC "${FH_BUNDLED_INCLUDE}")
target_link_libraries(fastwildfire PUBLIC FH::app FH::model FH::algorithms FH::math FH::io FH::web FH::geospatial FH::util FH::common FH::external  FH::externallib ${FH_ALL_LIBS} ${FH_LINK_LIBS}
        ${FH_PLATFORM_LIBS} )

if(FF_HAS_VISUAL)
    message("Link opengl and glfw for visual")
    target_link_libraries(fastflood PUBLIC glfw)
    target_link_libraries(fh PUBLIC glfw)

    target_link_libraries(fastflood PUBLIC OpenGL::GL)
    target_link_libraries(fh PUBLIC OpenGL::GL)
    target_link_libraries(fh PUBLIC FH_includes)
endif()

#target_link_libraries(fh PUBLIC FH_includes)
target_link_libraries(fastflood PUBLIC FH_includes)

# Optional: install from this sub-tree; or leave install() to the parent.
# install(TARGETS fh fastflood RUNTIME DESTINATION bin)

# Windows: the icon and the version information of the official builds (private/app/branding.cmake); a community
# build only gets the manifest (UTF-8 as the code page of the program, and long paths: cmake/windows/fasthazard.manifest)
if(WIN32)
    enable_language(RC)
    if(FH_PRIVATE_DIR AND EXISTS "${FH_PRIVATE_DIR}/app/branding.cmake")
        include("${FH_PRIVATE_DIR}/app/branding.cmake")
    elseif(FH_WINDOWS_UTF8)
        get_property(_fh_app_targets DIRECTORY PROPERTY BUILDSYSTEM_TARGETS)
        foreach(t IN LISTS _fh_app_targets)
            get_target_property(_type ${t} TYPE)
            if(_type STREQUAL "EXECUTABLE")
                file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/rc/${t}.rc" "1 24 \"${CMAKE_SOURCE_DIR}/cmake/windows/fasthazard.manifest\"\n")
                target_sources(${t} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/rc/${t}.rc")
            endif()
        endforeach()
    endif()
endif()

# the build folder as an install: the data the programs need next to them, so they run from the build folder as
# installed (without it PROJ has no proj.db, every coordinate system fails, areas come out as 0 km2 and cells as 0 m;
# the national elevation is not blended in without the country map):
#  - with the bundled libraries: everything in their dist folder (proj.db and the PROJ grids, the country map,
#    dem20.if, libwinpthread), as the install puts it next to the programs
#  - else proj.db of the PROJ the programs are linked with (FH_PROJ_DATA_DIR)
# Copied on every build when changed (copy_if_different), also into a build folder made before this.
set(_fh_runtime_cmds "")
if(USE_BUILTIN_EXTERNAL_BINS AND FH_BUNDLED_DIR AND EXISTS "${FH_BUNDLED_DIR}/dist")
  file(GLOB_RECURSE _fh_dist_files RELATIVE "${FH_BUNDLED_DIR}/dist" "${FH_BUNDLED_DIR}/dist/*")
  set(_fh_runtime_src "${FH_BUNDLED_DIR}/dist")
elseif(FH_PROJ_DATA_DIR AND EXISTS "${FH_PROJ_DATA_DIR}/proj.db")
  set(_fh_dist_files proj.db)
  set(_fh_runtime_src "${FH_PROJ_DATA_DIR}")
else()
  set(_fh_dist_files "")
  message(WARNING "No proj.db found for the PROJ library (FH_PROJ_DATA_DIR='${FH_PROJ_DATA_DIR}'): the programs of the build "
    "need PROJ_DATA set. Set -DFH_PROJ_DATA_DIR=<the folder with the proj.db of the PROJ the programs link>.")
endif()
if(_fh_dist_files)
  # (one command per file into a folder: copy_if_different of a list into the folder, keeping the sub folders)
  function(fh_runtime_copy_commands out_var dest)
    set(_cmds "")
    set(_dirs "")
    foreach(_f ${_fh_dist_files})
      get_filename_component(_d "${_f}" DIRECTORY)
      if(_d AND NOT _d IN_LIST _dirs)
        list(APPEND _dirs "${_d}")
        list(APPEND _cmds COMMAND ${CMAKE_COMMAND} -E make_directory "${dest}/${_d}")
      endif()
      list(APPEND _cmds COMMAND ${CMAKE_COMMAND} -E copy_if_different "${_fh_runtime_src}/${_f}" "${dest}/${_f}")
    endforeach()
    set(${out_var} ${_cmds} PARENT_SCOPE)
  endfunction()
  # (for other folders, as the tests: the files and where they come from)
  set_property(GLOBAL PROPERTY FH_RUNTIME_FILES "${_fh_dist_files}")
  set_property(GLOBAL PROPERTY FH_RUNTIME_SRC "${_fh_runtime_src}")
  fh_runtime_copy_commands(_fh_cmds_here "${CMAKE_CURRENT_BINARY_DIR}")
  add_custom_target(fh_runtime_files ALL ${_fh_cmds_here}
    COMMENT "Data of the programs (proj.db, ...) next to them"
    VERBATIM)
  # (programs written elsewhere, CMAKE_RUNTIME_OUTPUT_DIRECTORY: also next to them)
  fh_runtime_copy_commands(_fh_cmds_target "$<TARGET_FILE_DIR:@T@>")
  foreach(_fh_t fh fh_minimal fhscript fastflood ff_cli_gpu fastslide fastwind fw_cli_gpu fastheat fasthail fastdrought fastcoast fasttsunami fasterosion fastnoise fastrisk fastwildfire fastdem fastexposure)
    if(TARGET ${_fh_t})
      string(REPLACE "@T@" "${_fh_t}" _cmds "${_fh_cmds_target}")
      add_custom_command(TARGET ${_fh_t} POST_BUILD ${_cmds} VERBATIM)
    endif()
  endforeach()
endif()
