call compile_env.bat
cd C:/data/FastFlood/app/cpp/
call emcc fastrocks.cpp -O3 -o fastrocks.js -s ALLOW_MEMORY_GROWTH=1 -s EXPORTED_FUNCTIONS="['_do_algo_stability','_soil_to_properties','_do_algo_soildepth','_do_algo_channelshape','_do_algo_hillshade','_do_rasterize_shapes','_do_algo_infil','_do_algo_ldd','_do_algo_channeldim','_do_algo_accu','_do_algo_demfill','_SaxtonKSat','_do_algo_upscale','_do_algo_demhydro','_malloc','_free']" -sEXPORTED_RUNTIME_METHODS=ccall,cwrap -pthread -sPTHREAD_POOL_SIZE=8 -sSHARED_MEMORY -sERROR_ON_UNDEFINED_SYMBOLS=0 -I ./ libopencv_core.a libopencv_imgproc.a
echo copyfiles
call copy "fastrocks.js" "../js_rocks/wasm/"
call copy "fastrocks.wasm" "../js_rocks/wasm/"
call copy "fastrocks.worker.js" "../js_rocks/wasm/"
echo done