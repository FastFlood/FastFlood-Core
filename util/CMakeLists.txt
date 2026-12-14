file(GLOB_RECURSE FH_util_SRC CONFIGURE_DEPENDS
    *.cpp *.cxx *.c)
file(GLOB_RECURSE FH_util_HDR CONFIGURE_DEPENDS
    *.h  *.hpp)

add_library(FH_util STATIC ${FH_util_SRC} ${FH_util_HDR})
add_library(FH::util ALIAS FH_util)               # export-friendly name


target_link_libraries(FH_util
  PUBLIC               # PUBLIC → inherit includes + compile options
    FH::common FH::external)

target_include_directories(FH_util
 PUBLIC
   $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
   $<INSTALL_INTERFACE:include/util>)            # install target is optional

target_compile_features(FH_util PUBLIC cxx_std_20)

# Register for the top-level to auto-collect
get_property(_tmp GLOBAL PROPERTY FH_ALL_TARGETS)
list(APPEND _tmp util)
set_property(GLOBAL PROPERTY FH_ALL_TARGETS "${_tmp}")

target_link_libraries(FH_util PUBLIC FH::externallib)

# the clipboard and drag and drop of files (platform/fhclipboard.cpp): system libraries of Windows
# (and the taskbar progress, notifications and keeping awake of platform/fhdesktop.h)
if(WIN32)
  target_link_libraries(FH_util PUBLIC ole32 shell32 uuid user32 crypt32)
endif()
# macOS: the Dock badge and the attention of the window through the Objective-C runtime (platform/fhdesktop.h,
# visualization/ui/fhdesktopattention.cpp)
if(APPLE)
  target_link_libraries(FH_util PUBLIC objc "-framework AppKit")
endif()

# the proj.db of the PROJ the programs are linked with (FH_PROJ_DATA_DIR): a place platform/fhprojpaths.cpp looks for it,
# so programs run from the build folder find it (an install has proj.db next to the programs)
if(FH_PROJ_DATA_DIR)
  set_source_files_properties(platform/fhprojpaths.cpp PROPERTIES COMPILE_DEFINITIONS "FH_PROJ_BUILD_DIR=\"${FH_PROJ_DATA_DIR}\"")
endif()
