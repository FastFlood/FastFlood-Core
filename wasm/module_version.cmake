# The version of a built module for the cache of the browser (fh-cache.js): the first 16 hexadecimal digits of the
# SHA-1 of its .wasm, in module-version.txt next to it. The files of one version belong together.
#   cmake -DWASM=<file.wasm> -DOUT=<module-version.txt> -P module_version.cmake
file(SHA1 "${WASM}" _h)
string(SUBSTRING "${_h}" 0 16 _v)
file(WRITE "${OUT}" "${_v}\n")
