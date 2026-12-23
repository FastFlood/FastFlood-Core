# FastHazard in the browser (cmake/Emscripten.cmake, README.md): two pages, each ready to be served from
# <build>/wasm (wasm/run.sh, run.command or run.bat: built when needed, served and opened):
#
#   toolbox/   fasthazard_web: the tools and the scripting language in a worker, around a map of MapLibre (toolbox/)
#   app/       fasthazard_app: the program itself, its window drawn by WebGL 2 in the page (app/), and next to it
#              fasthazard_models: the hazard models, every run in a worker of its own (fhmodels.cpp, app/models.js)
#
# Both link the same libraries with the same options (fh_wasm_module below); they differ in how the page calls them.

find_package(Python3 COMPONENTS Interpreter REQUIRED)
set(FH_WASM_OUT "${CMAKE_CURRENT_BINARY_DIR}")

# the libraries of FastHazard as archives, for weaken_omp_locks.py
get_property(_fh_targets GLOBAL PROPERTY FH_ALL_TARGETS)
set(_fh_archives)
foreach(_t IN LISTS _fh_targets)
  if(TARGET FH_${_t})
    get_target_property(_type FH_${_t} TYPE)
    if(_type STREQUAL "STATIC_LIBRARY")
      list(APPEND _fh_archives "$<TARGET_FILE:FH_${_t}>")
    endif()
  endif()
endforeach()

# what every module of FastHazard for the browser has: the libraries, threads, memory, the network, names of functions
function(fh_wasm_module target folder name)
  # (NO_PAGE: a module that goes with the page of another, which copies the files of the folder)
  cmake_parse_arguments(_fhw "NO_PAGE" "" "" ${ARGN})
  target_include_directories(${target} PRIVATE "${FH_BUNDLED_INCLUDE}")
  target_link_libraries(${target} PRIVATE
    FH::app FH::visualization FH::scripting FH::common FH::util FH::external FH::geospatial FH::model FH::algorithms
    FH::math FH::io FH::web FH::externallib ${FH_ALL_LIBS} ${FH_LINK_LIBS})
  set_target_properties(${target} PROPERTIES OUTPUT_NAME ${name} SUFFIX ".js" RUNTIME_OUTPUT_DIRECTORY "${FH_WASM_OUT}/${folder}")
  target_link_options(${target} PRIVATE
    # memory: 256 MB at the start, growing with the data up to 4 GB, the most 32-bit WebAssembly can address (only
    # what is used is taken; a shared memory reserves the address space of its maximum, and a device that refuses
    # 4 GB is given 2 or 1 GB by the page: the module is then told its limit, see wasm/README.md); threads:
    # the cores and a few more made at the start, others when they are needed (the thread of the page stays free for
    # that); 8 MB of stack for every thread, as on Linux (the recursion of the hydrology: a smaller stack overruns the
    # memory below it)
    "-sALLOW_MEMORY_GROWTH=1" "-sINITIAL_MEMORY=268435456" "-sMAXIMUM_MEMORY=4GB"
    "-sPTHREAD_POOL_SIZE=Math.max(8,(navigator.hardwareConcurrency||2)+4)" "-sPTHREAD_POOL_SIZE_STRICT=0"
    "-sSTACK_SIZE=8388608" "-sDEFAULT_PTHREAD_STACK_SIZE=8388608"
    "-sEXIT_RUNTIME=0" "-sFORCE_FILESYSTEM=1"
    # (a function no library has stops the module when it is called, and is listed when linking)
    "-sERROR_ON_UNDEFINED_SYMBOLS=0" "-sWARN_ON_UNDEFINED_SYMBOLS=1"
    # the network: the transfers of libcurl through the fetch of the browser (fhwebnet.cpp)
    "-Wl,--wrap=curl_easy_setopt" "-Wl,--wrap=curl_easy_perform" "-Wl,--wrap=curl_easy_getinfo"
    "-Wl,--wrap=curl_easy_cleanup" "-Wl,--wrap=curl_easy_reset" "-Wl,--wrap=curl_easy_duphandle"
    "-Wl,--wrap=curl_multi_add_handle" "-Wl,--wrap=curl_multi_remove_handle" "-Wl,--wrap=curl_multi_perform"
    "-Wl,--wrap=curl_multi_info_read" "-Wl,--wrap=curl_multi_poll" "-Wl,--wrap=curl_multi_wait"
    "-Wl,--wrap=curl_multi_cleanup"
    # the names of the functions in the module: the stack of an error says where it happened (a few MB)
    "--profiling-funcs"
    "$<$<CONFIG:Release>:-O3>")
  # the locks of "omp critical" (.gomp_critical_user_*): common symbols on other platforms, but in every object of
  # WebAssembly a definition of its own, which wasm-ld refuses as duplicates. They are made weak before the link
  # (weaken_omp_locks.py): the linker takes one, and every critical section uses that same lock, as it should.
  add_custom_command(TARGET ${target} PRE_LINK
    COMMAND Python3::Interpreter "${CMAKE_CURRENT_SOURCE_DIR}/weaken_omp_locks.py" ${_fh_archives} "$<TARGET_OBJECTS:${target}>"
    COMMAND_EXPAND_LISTS
    COMMENT "The locks of omp critical as weak symbols")
  add_custom_command(TARGET ${target} POST_BUILD
    # (the version of the modules of the folder, for the cache of the browser: fh-cache.js)
    COMMAND ${CMAKE_COMMAND} "-DDIR=${FH_WASM_OUT}/${folder}" "-DOUT=${FH_WASM_OUT}/${folder}/module-version.txt"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/module_version.cmake")
  if(_fhw_NO_PAGE)
    return()
  endif()
  # the files of the page with their folders (toolbox/vendor), and the service worker that makes it cross-origin
  # isolated (threads): copied whenever one of them changes, also when the module does not (a target of their own)
  file(GLOB_RECURSE _fh_page_files CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/${folder}/*")
  set(_fh_page_stamp "${CMAKE_CURRENT_BINARY_DIR}/${target}_page.stamp")
  add_custom_command(OUTPUT "${_fh_page_stamp}"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/${folder}" "${FH_WASM_OUT}/${folder}"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/coi-serviceworker.js" "${CMAKE_CURRENT_SOURCE_DIR}/fh-cache.js" "${FH_WASM_OUT}/${folder}/"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/index.html" "${FH_WASM_OUT}/index.html"
    COMMAND ${CMAKE_COMMAND} -E touch "${_fh_page_stamp}"
    DEPENDS ${_fh_page_files} "${CMAKE_CURRENT_SOURCE_DIR}/coi-serviceworker.js" "${CMAKE_CURRENT_SOURCE_DIR}/fh-cache.js"
            "${CMAKE_CURRENT_SOURCE_DIR}/index.html"
    COMMENT "The files of the page (${folder})")
  add_custom_target(${target}_page DEPENDS "${_fh_page_stamp}")
  add_dependencies(${target} ${target}_page)
endfunction()

# --- the toolbox: the commands of fasthazard_web.cpp, in a worker of the page --------------------------------------
add_executable(fasthazard_web fasthazard_web.cpp fhwebnet.cpp)
fh_wasm_module(fasthazard_web toolbox fasthazard)
target_link_options(fasthazard_web PRIVATE
  # a module made by a function (the worker of the page loads it; node too, for the tests)
  "-sMODULARIZE=1" "-sEXPORT_NAME=FastHazardModule" "-sENVIRONMENT=web,worker,node"
  "-sEXPORTED_FUNCTIONS=_fh_post,_fh_cancel,_malloc,_free"
  "-sEXPORTED_RUNTIME_METHODS=ccall,cwrap,FS,UTF8ToString")
# (the example data and the database of PROJ next to it; the list of the files and the examples of the documentation)
set(_tb "${FH_WASM_OUT}/toolbox")
file(GLOB _fh_example_files LIST_DIRECTORIES false CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/data/examples/data/*")
add_custom_command(TARGET fasthazard_web POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E make_directory "${_tb}/data" "${_tb}/proj" "${_tb}/country"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different ${_fh_example_files} "${_tb}/data/"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${FH_WASM_DEPS}/share/proj/proj.db" "${_tb}/proj/proj.db"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_SOURCE_DIR}/data/country/country_compress_byte_v3.tif" "${_tb}/country/"
  COMMAND ${CMAKE_COMMAND} -DDIR=${_tb}/data -P "${CMAKE_CURRENT_SOURCE_DIR}/manifest.cmake"
  COMMAND Python3::Interpreter "${CMAKE_CURRENT_SOURCE_DIR}/examples.py" "${CMAKE_SOURCE_DIR}/data/docs" "${_tb}/examples.json"
  COMMENT "The toolbox in ${_tb}")

# --- the program: app/fh/main.cpp, its window in the canvas of the page --------------------------------------------
# (the frames are callbacks of the browser on the thread of the page, FFApp::MainLoop; the example data and proj.db are
# packed with it into fasthazard_app.data)
add_executable(fasthazard_app "${CMAKE_SOURCE_DIR}/app/fh/main.cpp" fhwebnet.cpp glfw_web.cpp)
fh_wasm_module(fasthazard_app app fasthazard_app)
target_link_libraries(fasthazard_app PRIVATE glfw OpenGL::GL)
# (the hazard models also inside the program, to run them in its memory when chosen in the settings of the models; off:
# a smaller program, the models run in workers of their own, fasthazard_models below)
option(FH_WASM_APP_MODELS "The hazard models also inside the program of the page" OFF)
if(FH_WASM_APP_MODELS)
  target_link_libraries(fasthazard_app PRIVATE FH::models)
  target_compile_definitions(fasthazard_app PRIVATE FH_HAS_INAPP_MODELS=1)
endif()
target_link_options(fasthazard_app PRIVATE
  "-sENVIRONMENT=web,worker" "-sMIN_WEBGL_VERSION=2" "-sMAX_WEBGL_VERSION=2"
  # (ccall: the page passes the output of the models to the program, util/platform/processrunweb.cpp)
  "-sEXPORTED_RUNTIME_METHODS=FS,ENV,callMain,ccall"
  # (SHELL: each option with its file stays a pair: CMake would merge two plain "--preload-file" into one)
  "SHELL:--preload-file \"${CMAKE_SOURCE_DIR}/data/examples/data@/examples\""
  "SHELL:--preload-file \"${FH_WASM_DEPS}/share/proj/proj.db@/proj/proj.db\""
  # the fonts of the interface (Inter and the icons of Lucide: without them the icons are question marks) and the small
  # files it reads: /data, where DataFolder() finds them from the current folder (visualization/ui/fhui.cpp)
  "SHELL:--preload-file \"${CMAKE_SOURCE_DIR}/data/fonts@/data/fonts\""
  "SHELL:--preload-file \"${CMAKE_SOURCE_DIR}/data/img@/data/img\""   # (the pictures of the hazards, 7 MB)
  "SHELL:--preload-file \"${CMAKE_SOURCE_DIR}/data/models@/data/models\""
  # (the country map: which national elevation models an area has, model/inputprepare/nationaldem.h; models.js gives it
  # to every run of a model)
  "SHELL:--preload-file \"${CMAKE_SOURCE_DIR}/data/country@/data/country\""
  "SHELL:--preload-file \"${CMAKE_SOURCE_DIR}/data/adaptation@/data/adaptation\"")

# --- the hazard models, next to the program: every run in a worker of its own (app/models.js) -----------------------
# (fhmodels.cpp: the first argument names the model; the functions are the same as the programs of a computer run,
# app/models/hazardmodelentries.h. A module made by a function, started by the worker, which copies the files of a run
# into its file system and back, with the proj.db and the country map of the program: no data of its own)
add_executable(fasthazard_models fhmodels.cpp fhwebnet.cpp)
fh_wasm_module(fasthazard_models app fasthazard_models NO_PAGE)
target_link_libraries(fasthazard_models PRIVATE FH::models)
target_link_options(fasthazard_models PRIVATE
  # the model on a thread of its own (fhmodels.cpp): the thread of the worker stays free to start the threads other
  # threads ask for (OpenMP in a download, FFRunAsync), to run their file system and to pass on the output; held by the
  # model, as before, a thread asked for by another thread never started and the run waited forever
  "-sPROXY_TO_PTHREAD=1"
  # (a pool made at the start, so that a run does not wait for workers to load; app/models.js bounds OpenMP and
  # FFRunAsync; this setting comes after the one of fh_wasm_module and replaces it)
  "-sPTHREAD_POOL_SIZE=2*(navigator.hardwareConcurrency||2)+12"
  "-sMODULARIZE=1" "-sEXPORT_NAME=FastHazardModels" "-sENVIRONMENT=worker" "-sINVOKE_RUN=0"
  "-sEXPORTED_RUNTIME_METHODS=FS,ENV,callMain")
# (the version of app/ covers both modules: the program is linked after the models)
add_dependencies(fasthazard_app fasthazard_models)
