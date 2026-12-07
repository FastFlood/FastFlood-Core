#!/usr/bin/env bash
# The WebAssembly build of fastflood_wasm.cpp (see README.md). Needs emcc (emsdk_env) and OPENCV_WASM.
set -euo pipefail
cd "$(dirname "$0")"
: "${OPENCV_WASM:?set OPENCV_WASM to the folder with the OpenCV headers and libraries for WebAssembly}"
lib() { if [ -f "$OPENCV_WASM/lib/$1" ]; then echo "$OPENCV_WASM/lib/$1"; else echo "$OPENCV_WASM/$1"; fi; }
inc="$OPENCV_WASM"; [ -d "$OPENCV_WASM/include/opencv2" ] && inc="$OPENCV_WASM/include"
emcc fastflood_wasm.cpp -O3 -s MODULARIZE=1 -sPROXY_TO_PTHREAD=1 -sEXPORT_NAME=ModuleFF -o fastflood.js \
  -s ALLOW_MEMORY_GROWTH=1 \
  -s EXPORTED_FUNCTIONS="['_do_algo_fastflood','_do_algo_channelshape','_do_algo_hillshade','_do_rasterize_shapes','_do_raster_shape_props','_do_algo_fullflood_init','_do_algo_fullflood_step','_do_algo_fullflood_clean','_do_algo_infil','_do_algo_dtmfilter','_do_algo_ldd','_do_algo_channeldim','_do_algo_accu','_do_algo_demfill','_SaxtonKSat','_do_algo_upscale','_do_algo_demhydro','_malloc','_free']" \
  -sEXPORTED_RUNTIME_METHODS=ccall,cwrap -pthread -sPTHREAD_POOL_SIZE=64 -sSHARED_MEMORY -sERROR_ON_UNDEFINED_SYMBOLS=0 \
  -I ./ -I "$inc" "$(lib libopencv_core.a)" "$(lib libopencv_imgproc.a)"
echo "built fastflood.js, fastflood.wasm, fastflood.worker.js"
