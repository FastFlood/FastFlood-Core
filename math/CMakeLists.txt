# ===== module/CMakeLists.txt  (use real module name instead of “math”) =====
file(GLOB_RECURSE FH_math_SRC CONFIGURE_DEPENDS
     *.cpp *.cxx *.cc *.c
     *.cppm *.ixx *.mpp)                 # C++20 module units
file(GLOB_RECURSE FH_math_HDR CONFIGURE_DEPENDS
     *.h *.hpp)

if(FH_math_SRC)
    add_library(FH_math STATIC ${FH_math_SRC} ${FH_math_HDR})
else()
    add_library(FH_math INTERFACE)
endif()
add_library(FH::math ALIAS FH_math)

target_link_libraries(FH_math
  INTERFACE              # PUBLIC → inherit includes + compile options
    FH::common)


target_include_directories(FH_math
  INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
    $<INSTALL_INTERFACE:include/math>)

target_compile_features(FH_math INTERFACE cxx_std_20)

# Register for the parent script
get_property(targets GLOBAL PROPERTY FH_ALL_TARGETS)
list(APPEND targets math)
set_property(GLOBAL PROPERTY FH_ALL_TARGETS "${targets}")
