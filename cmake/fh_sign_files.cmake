# Signs files with signtool (cmake/WindowsSigning.cmake). Run with cmake -P, or included by the CPack scripts:
#   FH_SIGN_SETTINGS  the settings file of WindowsSigning.cmake
#   FH_SIGN_DIR       a folder: its .exe and .dll (all levels) of FastHazard; or
#   FH_SIGN_FILES     files (a list)
# Files with a valid signature already (the DLLs of libraries that come signed) keep it; the other DLLs that come
# with the program (unsigned libraries) are signed with it, as the publisher of the package. A file that does not
# get signed stops the packaging: an unsigned file in a signed release is worse than no release.
include("${FH_SIGN_SETTINGS}")

if(DEFINED FH_SIGN_DIR AND NOT "${FH_SIGN_DIR}" STREQUAL "")
  file(GLOB_RECURSE FH_SIGN_FILES "${FH_SIGN_DIR}/*.exe" "${FH_SIGN_DIR}/*.dll")
endif()

set(_cert)
if(NOT "${FH_SIGN_CERT_THUMBPRINT}" STREQUAL "")
  string(REGEX REPLACE "[^0-9A-Fa-f]" "" _thumb "${FH_SIGN_CERT_THUMBPRINT}")
  set(_cert /sha1 ${_thumb} /s My)
else()
  if(NOT EXISTS "${FH_SIGN_PFX}")
    message(FATAL_ERROR "Signing: the certificate ${FH_SIGN_PFX} is not there")
  endif()
  set(_cert /f "${FH_SIGN_PFX}")
  if(DEFINED ENV{FH_SIGN_PASSWORD})
    list(APPEND _cert /p "$ENV{FH_SIGN_PASSWORD}")
  endif()
endif()
set(_ts)
if(NOT "${FH_SIGN_TIMESTAMP}" STREQUAL "")
  set(_ts /tr "${FH_SIGN_TIMESTAMP}" /td sha256)
endif()

set(_n 0)
foreach(_f IN LISTS FH_SIGN_FILES)
  # (a valid signature already, as the libraries of others that come signed: left as it is; what is built here is not
  # signed yet)
  execute_process(COMMAND "${FH_SIGNTOOL}" verify /pa /q "${_f}" RESULT_VARIABLE _signed OUTPUT_QUIET ERROR_QUIET)
  if(_signed EQUAL 0)
    continue()
  endif()
  # (the timestamp server can be busy: three tries)
  foreach(_try 1 2 3)
    execute_process(COMMAND "${FH_SIGNTOOL}" sign /fd sha256 ${_cert} ${_ts} /d "${FH_SIGN_DESCRIPTION}" /du "${FH_SIGN_URL}" "${_f}"
                    RESULT_VARIABLE _r OUTPUT_VARIABLE _out ERROR_VARIABLE _err)
    if(_r EQUAL 0)
      break()
    endif()
    execute_process(COMMAND ${CMAKE_COMMAND} -E sleep 3)
  endforeach()
  if(NOT _r EQUAL 0)
    # (the message of signtool without the password)
    if(DEFINED ENV{FH_SIGN_PASSWORD} AND NOT "$ENV{FH_SIGN_PASSWORD}" STREQUAL "")
      string(REPLACE "$ENV{FH_SIGN_PASSWORD}" "***" _err "${_err}")
      string(REPLACE "$ENV{FH_SIGN_PASSWORD}" "***" _out "${_out}")
    endif()
    message(FATAL_ERROR "Signing ${_f} failed:\n${_out}${_err}")
  endif()
  math(EXPR _n "${_n} + 1")
endforeach()
message(STATUS "Signed ${_n} files")
