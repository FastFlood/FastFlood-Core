# Compiler warnings of FastHazard's own code (option FH_WARNINGS, off by default): -Wall -Wextra on the targets of the
# source folders, the programs and the tests; not on the third-party code (external/, glfw, googletest).
#
#   cmake -S . -B build-warnings -G Ninja -DFH_WARNINGS=ON
#   cmake --build build-warnings -- -k 0 2>&1 | tee build-warnings.log
#   python tools/warnings_report.py build-warnings.log > warnings.txt
#
# FH_WARNINGS_EXTRA adds flags (for example "-Wshadow;-Wconversion"); FH_WARNINGS_AS_ERRORS makes them errors.
option(FH_WARNINGS "Compiler warnings (-Wall -Wextra) for FastHazard's own code" OFF)
set(FH_WARNINGS_EXTRA "" CACHE STRING "More warning flags with FH_WARNINGS (a list, e.g. -Wshadow;-Wconversion)")
option(FH_WARNINGS_AS_ERRORS "With FH_WARNINGS: warnings are errors (-Werror)" OFF)

function(fh_enable_warnings)
  if(NOT FH_WARNINGS)
    return()
  endif()
  if(MSVC)
    set(_flags /W4)
  else()
    set(_flags -Wall -Wextra ${FH_WARNINGS_EXTRA})
  endif()
  if(FH_WARNINGS_AS_ERRORS)
    list(APPEND _flags $<IF:$<BOOL:${MSVC}>,/WX,-Werror>)
  endif()
  # the folders with FastHazard's own code (external/ is third-party)
  set(_dirs ${FH_SUBDIRS} app test)
  list(REMOVE_ITEM _dirs external)
  # (only the folders that are part of this build: test/ is not with FH_BUILD_TESTS=OFF)
  get_property(_added DIRECTORY "${CMAKE_SOURCE_DIR}" PROPERTY SUBDIRECTORIES)
  set(_n 0)
  foreach(d IN LISTS _dirs)
    if(NOT "${CMAKE_SOURCE_DIR}/${d}" IN_LIST _added)
      continue()
    endif()
    get_property(_targets DIRECTORY "${CMAKE_SOURCE_DIR}/${d}" PROPERTY BUILDSYSTEM_TARGETS)
    foreach(t IN LISTS _targets)
      get_target_property(_type ${t} TYPE)
      if(_type MATCHES "^(STATIC_LIBRARY|SHARED_LIBRARY|MODULE_LIBRARY|OBJECT_LIBRARY|EXECUTABLE)$")
        target_compile_options(${t} PRIVATE ${_flags})
        math(EXPR _n "${_n} + 1")
      endif()
    endforeach()
  endforeach()
  string(REPLACE ";" " " _ft "${_flags}")
  message(STATUS "Warnings: ${_ft} on ${_n} targets of FastHazard's own code")
endfunction()
