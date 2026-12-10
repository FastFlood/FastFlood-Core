# CPack, before packing (CPACK_PRE_BUILD_SCRIPTS): the programs and libraries in the staging folder, signed, so that the
# installer and the zip carry signed files (cmake/WindowsSigning.cmake)
set(FH_SIGN_SETTINGS "${CPACK_FH_SIGN_SETTINGS}")
set(FH_SIGN_DIR "${CPACK_TEMPORARY_INSTALL_DIRECTORY}")
include("${CMAKE_CURRENT_LIST_DIR}/fh_sign_files.cmake")
