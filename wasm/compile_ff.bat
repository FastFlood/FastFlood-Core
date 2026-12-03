call compile_env.bat
cd C:/data/dev/FastFlood-Kernel
call emcc fastflood_wasm.cpp -O3 -s MODULARIZE=1 -sPROXY_TO_PTHREAD=1 -sEXPORT_NAME=ModuleFF -o fastflood.js -s ALLOW_MEMORY_GROWTH=1 -s EXPORTED_FUNCTIONS="['_do_algo_fastflood','_do_algo_channelshape','_do_algo_hillshade','_do_rasterize_shapes','_do_raster_shape_props','_do_algo_fullflood_init','_do_algo_fullflood_step','_do_algo_fullflood_clean','_do_algo_infil','_do_algo_dtmfilter','_do_algo_ldd','_do_algo_channeldim','_do_algo_accu','_do_algo_demfill','_SaxtonKSat','_do_algo_upscale','_do_algo_demhydro','_malloc','_free']" -sEXPORTED_RUNTIME_METHODS=ccall,cwrap -pthread -sPTHREAD_POOL_SIZE=64 -sSHARED_MEMORY -sERROR_ON_UNDEFINED_SYMBOLS=0 -I ./ opencv2/libopencv_core.a opencv2/libopencv_imgproc.a
echo copyfiles
call copy "fastflood.js" "../FastFloodApp/js_flood/wasm/"
call copy "fastflood.wasm" "../FastFloodApp/js_flood/wasm/"
call copy "fastflood.worker.js" "../FastFloodApp/js_flood/wasm/"
call copy "fastflood.js" "../FastFloodApp/js_flood/"
call copy "fastflood.wasm" "../FastFloodApp/js_flood/"
call copy "fastflood.worker.js" "../FastFloodApp/js_flood/"
call copy "fastflood.js" "../FastFloodApp"
call copy "fastflood.wasm" "../FastFloodApp"
call copy "fastflood.worker.js" "../FastFloodApp"



call copy "fastflood.js" "../../electron/app/js_flood/wasm/fastflood.js"
call copy "fastflood.wasm" "../../electron/app/js_flood/wasm/"
call copy "fastflood.worker.js" "../../electron/app/js_flood/wasm/"
call copy "fastflood.js" "../../electron/app/js_flood/"
call copy "fastflood.wasm" "../../electron/app/js_flood/"
call copy "fastflood.worker.js" "../../electron/app/js_flood/"
call copy "fastflood.js" "../../electron/app"
call copy "fastflood.wasm" "../../electron/app"
call copy "fastflood.worker.js" "../../electron/app"

call copy "fastflood.js" "../../electron/fastflood-win32-x64/resources/app/app/js_flood/wasm/"
call copy "fastflood.wasm" "../../electron/fastflood-win32-x64/resources/app/app/js_flood/wasm/"
call copy "fastflood.worker.js" "../../electron/fastflood-win32-x64/resources/app/app/js_flood/wasm/"
call copy "fastflood.js" "../../electron/fastflood-win32-x64/resources/app/app/js_flood/"
call copy "fastflood.wasm" "../../electron/fastflood-win32-x64/resources/app/app/js_flood/"
call copy "fastflood.worker.js" "../../electron/fastflood-win32-x64/resources/app/app/js_flood/"
call copy "fastflood.js" "../../electron/fastflood-win32-x64/resources/app/app/"
call copy "fastflood.wasm" "../../electron/fastflood-win32-x64/resources/app/app/"
call copy "fastflood.worker.js" "../../electron/fastflood-win32-x64/resources/app/app/"

call powershell -Command "(gc fastflood.js) -replace 'var isFileURI=filename=>', 'var isFileURI=filename=>{true};let filename =\"test\";' | Out-File -encoding utf8 ../../electron/fastflood-win32-x64/resources/app/app/js_flood/wasm/fastflood.js"
call powershell -Command "(gc fastflood.js) -replace 'var isFileURI=filename=>', 'var isFileURI=filename=>{true};let filename =\"test\";' | Out-File -encoding utf8 ../../electron/app/js_flood/wasm/fastflood.js"
call powershell -Command "(gc fastflood.js) -replace 'var isFileURI=filename=>', 'var isFileURI=filename=>{true};let filename =\"test\";' | Out-File -encoding utf8 fastflood_wasmgl_electron.js"
echo copy_with_change

echo done