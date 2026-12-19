# The version of the built modules of a page for the cache of the browser (fh-cache.js): the first 16 hexadecimal
# digits of a SHA-1 of the SHA-1 of every .wasm in its folder (the program and the models module of app/ belong
# together), in module-version.txt there. The files of one version belong together.
#   cmake -DDIR=<folder> -DOUT=<module-version.txt> -P module_version.cmake
file(GLOB _wasm LIST_DIRECTORIES false "${DIR}/*.wasm")
list(SORT _wasm)
set(_all "")
foreach(_f IN LISTS _wasm)
  file(SHA1 "${_f}" _h)
  string(APPEND _all "${_h}")
endforeach()
string(SHA1 _h "${_all}")
string(SUBSTRING "${_h}" 0 16 _v)
file(WRITE "${OUT}" "${_v}\n")
