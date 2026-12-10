# ------------------------------------------------------------------------------
# Signing the Windows programs and installer with signtool (Windows SDK), as part of packaging (CPack):
#   - after the files are staged, before they are packed: every .exe and .dll of ours (CPACK_PRE_BUILD_SCRIPTS)
#   - after the packages are made: the installer (.exe) itself (CPACK_POST_BUILD_SCRIPTS)
# and the target sign_programs signs the programs in the build folder (to try them signed without packaging).
#
# The certificate, one of:
#   FH_SIGN_CERT_THUMBPRINT   the SHA-1 thumbprint of a certificate in the store of the user (Cert:\CurrentUser\My),
#                             as tools/windows/new_signing_cert.ps1 makes and prints it (no file, no password)
#   FH_SIGN_PFX               a .pfx file; its password in the environment variable FH_SIGN_PASSWORD (never in the
#                             cache or the code). Keep the file out of the repository (private/secrets/)
# FH_SIGN_TIMESTAMP: the timestamp server (empty: none). A timestamp keeps the signature valid after the certificate
# expires; it needs the network while signing.
#
# A self-signed certificate proves that the files are not changed after signing, on the computers that trust it
# (tools/windows/trust_signing_cert.ps1 adds it to the trusted roots and publishers). For everyone else Windows still
# warns (SmartScreen, "unknown publisher"): that takes a certificate of a certificate authority.
# ------------------------------------------------------------------------------

if(NOT WIN32)
  return()
endif()

set(FH_SIGN_CERT_THUMBPRINT "" CACHE STRING "Signing: the SHA-1 thumbprint of a code signing certificate in Cert:\\CurrentUser\\My")
set(FH_SIGN_PFX "" CACHE FILEPATH "Signing: a .pfx certificate (password in the environment variable FH_SIGN_PASSWORD)")
set(FH_SIGN_TIMESTAMP "http://timestamp.digicert.com" CACHE STRING "Signing: the RFC 3161 timestamp server (empty: no timestamp)")

if(FH_SIGN_CERT_THUMBPRINT STREQUAL "" AND FH_SIGN_PFX STREQUAL "")
  message(STATUS "Signing: off (set FH_SIGN_CERT_THUMBPRINT or FH_SIGN_PFX; tools/windows/new_signing_cert.ps1 makes a certificate)")
  return()
endif()

# signtool: on the PATH, else the newest of the Windows SDKs
find_program(FH_SIGNTOOL signtool)
if(NOT FH_SIGNTOOL)
  file(GLOB _fh_signtools "C:/Program Files (x86)/Windows Kits/10/bin/*/x64/signtool.exe" "C:/Program Files/Windows Kits/10/bin/*/x64/signtool.exe")
  if(_fh_signtools)
    list(SORT _fh_signtools COMPARE NATURAL ORDER DESCENDING)
    list(GET _fh_signtools 0 FH_SIGNTOOL)
    set(FH_SIGNTOOL "${FH_SIGNTOOL}" CACHE FILEPATH "signtool.exe" FORCE)
  endif()
endif()
if(NOT FH_SIGNTOOL)
  message(WARNING "Signing: signtool.exe not found (it comes with the Windows SDK: Visual Studio Installer, 'Windows SDK'); not signing")
  return()
endif()
message(STATUS "Signing: ${FH_SIGNTOOL}, certificate ${FH_SIGN_CERT_THUMBPRINT}${FH_SIGN_PFX}")

# (the settings for the scripts that CPack runs: a file, CPack does not see the variables of this configuration)
set(FH_SIGN_SETTINGS "${CMAKE_BINARY_DIR}/fh_sign_settings.cmake")
file(WRITE "${FH_SIGN_SETTINGS}"
  "set(FH_SIGNTOOL [==[${FH_SIGNTOOL}]==])\n"
  "set(FH_SIGN_CERT_THUMBPRINT [==[${FH_SIGN_CERT_THUMBPRINT}]==])\n"
  "set(FH_SIGN_PFX [==[${FH_SIGN_PFX}]==])\n"
  "set(FH_SIGN_TIMESTAMP [==[${FH_SIGN_TIMESTAMP}]==])\n"
  "set(FH_SIGN_DESCRIPTION [==[FastHazard]==])\n"
  "set(FH_SIGN_URL [==[https://www.fasthazard.com]==])\n")

list(APPEND CPACK_PRE_BUILD_SCRIPTS "${CMAKE_SOURCE_DIR}/cmake/fh_sign_staged.cmake")
list(APPEND CPACK_POST_BUILD_SCRIPTS "${CMAKE_SOURCE_DIR}/cmake/fh_sign_packages.cmake")
set(CPACK_FH_SIGN_SETTINGS "${FH_SIGN_SETTINGS}")

# the programs in the build folder, signed (fh, the command line programs)
add_custom_target(sign_programs
  COMMAND ${CMAKE_COMMAND} -DFH_SIGN_SETTINGS=${FH_SIGN_SETTINGS} -DFH_SIGN_DIR=${CMAKE_BINARY_DIR}/app -P ${CMAKE_SOURCE_DIR}/cmake/fh_sign_files.cmake
  COMMENT "Signing the programs in ${CMAKE_BINARY_DIR}/app")
