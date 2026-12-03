# Extracts FASTHAZARD_VERSION_{MAJOR,MINOR,PATCH} from common/version.h
file(STRINGS "${CMAKE_SOURCE_DIR}/common/version.h"
     _VER_H REGEX "#define FASTHAZARD_VERSION_")

foreach(v MAJOR MINOR PATCH)
  if(_VER_H MATCHES "#define FASTHAZARD_VERSION_${v} *([0-9]+)")
    set(FASTHAZARD_VERSION_${v} "${CMAKE_MATCH_1}")
  else()
    message(FATAL_ERROR "Version macro FASTHAZARD_VERSION_${v} missing.")
  endif()
endforeach()

set(FASTHAZARD_VERSION
    "${FASTHAZARD_VERSION_MAJOR}.${FASTHAZARD_VERSION_MINOR}.${FASTHAZARD_VERSION_PATCH}")
message(STATUS "FastHazard version: ${FASTHAZARD_VERSION}")
