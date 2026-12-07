# WebAssembly build of the FastFlood algorithms

`fastflood_wasm.cpp` exposes the flood model and a set of terrain algorithms to JavaScript (Emscripten). It needs
OpenCV (core, imgproc) built for WebAssembly, which is not part of this repository: build it with Emscripten
(`python opencv/platforms/js/build_js.py build_wasm --build_wasm`) or use your own copy.

```bash
# in an Emscripten environment (emsdk_env), from this folder
OPENCV_WASM=/path/to/opencv-wasm ./build_wasm.sh        # Linux, macOS
set OPENCV_WASM=C:\path\to\opencv-wasm && build_wasm.bat # Windows
```

`OPENCV_WASM` is a folder with the OpenCV headers (`opencv2/...`) and `libopencv_core.a`, `libopencv_imgproc.a`
(directly in it, or in its `lib/`). The output is `fastflood.js`, `fastflood.wasm` and `fastflood.worker.js` here.

The official builds use the prebuilt OpenCV of FastFlood-Core-Private (`external/wasm`).
