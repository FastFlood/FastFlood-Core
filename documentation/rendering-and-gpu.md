# Rendering and the GPU: would WebGPU fix it all?

An analysis, and the plan that followed from it. Steps 1 and 2 are done (see "Where it stands"); the drawing is still
OpenGL. The numbers come from `tools/dev/gpu_inventory.py` (run it again to follow them).

## Today

FastHazard draws and computes with OpenGL, in three flavours:

| Where | API | Shaders | Notes |
|---|---|---|---|
| Windows, Linux | OpenGL 3.3 to 4.3 (glad) | GLSL 330 to 430 | compute shaders for the GPU flood solver and the kernels |
| macOS | OpenGL 4.1 (deprecated by Apple since 2018, on Metal underneath) | GLSL 330/410 | no compute shaders, no debug output |
| Browser | WebGL 2 (= OpenGL ES 3.0) | GLSL ES 300 (`visualization/gl/glslportable.h` rewrites the shaders) | no compute shaders |

What talks to the GPU (`gpu_inventory.py`, 56 files):

- **550 OpenGL calls, 81 different functions**, in 11 files. Most are in the 3D field view (`fhfield3dview.cpp`, 204),
  the GL helpers (`gl/glutil.cpp`, 106), the kernels (`fhkernel.cpp`, 77), the splash screen and the export.
- **Compute**: the GPU flood solver (`model/fullflood/fullflood_gpu`, 20 compute shaders, GLSL 430, shared memory,
  atomics on integers) and the map kernels (`fhkernel.cpp`: expressions and jump flooding as compute shaders).
- **Double precision in shaders**: the GPU solver keeps its time step and accumulated time in `double`, and with
  `FFG_EXACT` computes its flux terms in double (157 uses). The map shaders use a few.
- **The interface**: Dear ImGui (4 700 calls; the OpenGL 3 backend), nanovg (556 calls: the map widget, lists, the
  gradient editor, ...) and nanogui (279 uses; the window itself is a `nanogui::Screen`).

## Would WebGPU fix it all?

No, but it fixes the two things that hurt most, and it is the only API that runs on all four platforms with compute.

**What it fixes**

- **Compute in the browser.** WebGPU has compute shaders and storage buffers: the GPU flood solver and the kernels could
  run in the browser. This is the biggest gain: today the browser only has the CPU solver.
- **Compute on macOS.** Native WebGPU (Dawn or wgpu) runs on Metal: compute on Macs, and no more dependence on an
  OpenGL that Apple no longer develops.
- **One shading language.** WGSL instead of GLSL 330/400/410/430 and ES 300 with a rewriting layer; WebGPU validates
  everything, so the differences between drivers (the source of most "works on my GPU" bugs) mostly disappear.
- **Explicit errors.** Validation errors with labels, instead of `glGetError` and debug callbacks that macOS lacks.

**What it does not fix, or makes harder**

- **No double precision.** WGSL has no `f64` (and no extension in sight). The GPU solver needs its time in double: keep
  the time on the CPU and give each step its `dt` as float, or emulate it with two floats (double-float arithmetic).
  `FFG_EXACT` (double flux terms) has no direct equivalent; the float path (the default) is the one to port.
- **Limits.** By default a storage buffer binding is at most 128 MiB and a buffer 256 MiB; the adapter usually allows
  more (native often 1 to 4 GiB, browsers less), and has to be asked for it. Large grids need tiling or several buffers.
  Workgroup memory is 16 KiB by default: the 18×18 tiles of `vec4` + `float` of the solver (6.5 KiB) fit.
- **Atomics.** Only on 32-bit integers (as the solver uses them now): fine. No float atomics.
- **Reading back is asynchronous.** `mapAsync` instead of `glGetBufferSubData`: the code that reads results back after
  a step needs to wait for a callback (in the browser it must not block the main thread).
- **The interface libraries.** ImGui has a WebGPU backend (`imgui_impl_wgpu`). **nanovg and nanogui have none**: they are
  OpenGL through and through, and the window of the program is a `nanogui::Screen`. Moving the drawing of the interface
  means porting nanovg's backend (community ports exist) or moving the remaining nanovg/nanogui drawing to ImGui (the
  direction the interface already goes: `FHShell` is ImGui).
- **Browsers.** WebGPU is in Chrome and Edge (since 2023), Safari 26 (2025) and Firefox on Windows (2025; other systems
  later). Older browsers and some Linux and Android setups would still need the WebGL 2 path for drawing, so for some
  years there are two paths in the browser, not one.
- **Toolchain.** Emscripten's old built-in WebGPU (`-sUSE_WEBGPU`) is replaced by Dawn's port (`emdawnwebgpu`), which
  needs a recent Emscripten (4.x; the build uses 3.1.51). Native needs Dawn (large C++ build, Google's) or wgpu-native
  (prebuilt C library, Mozilla's); both implement the same `webgpu.h` header.

## Recommendation

Do it in steps, compute first, each step useful on its own:

1. **A seam for compute (prepare).** One small interface for the two compute users (the solver and the kernels):
   buffers, a kernel from source, dispatch, barrier, read back with a callback. Its first implementation is the
   OpenGL code of today: nothing changes for users, and the solver and kernels stop calling OpenGL directly.
2. **WebGPU compute.** A second implementation of that interface with WebGPU (wgpu-native or Dawn natively,
   emdawnwebgpu in the browser), the shaders of the solver and kernels in WGSL (float, the time on the CPU). This brings
   the GPU solver to the browser and to macOS. The picture is still drawn with OpenGL/WebGL 2: results go to it as
   textures or arrays, as the CPU solver's do now.
3. **The interface on ImGui only.** Move what nanovg and nanogui still draw (the map widget, lists, menus, the window)
   to ImGui and plain GL helpers: fewer libraries, and the drawing of the interface then has one backend to change.
4. **WebGPU drawing**, only when 1 to 3 are done and browser support makes the WebGL 2 path unnecessary: the ImGui
   WebGPU backend, the map and 3D shaders in WGSL.

Steps 1 and 2 give most of the value (the GPU solver everywhere) for a fraction of the work of 3 and 4. Before step 2:
upgrade Emscripten (also useful on its own: see `deps-check.yml`), and check that the solver's float path gives the
same results within the tolerance of its tests.

## Where it stands

**Step 1, the seam: done.** `common/gpu/fhcompute.h` is the interface (buffers, kernels from source, parameters by
name, bind, dispatch, indirect dispatch, barrier, read back). The GPU solver (`ffgpu_solver.h`) and the kernels of maps
(`visualization/fhkernel.cpp`) use only it. `fhcompute_gl.h` is the OpenGL 4.3 code they had before: the solver gives
the same results, to the bit, as before the change.

**Step 2, WebGPU compute: done natively.** `fhcompute_webgpu.h` implements the interface on the standard `webgpu.h`;
the option `FH_WEBGPU` (with `FH_WEBGPU_DIR`, a release of wgpu-native) builds it. `MakeDevice` takes OpenGL where it
has compute shaders and WebGPU otherwise (macOS through Metal, a computer without OpenGL 4.3); `FH_COMPUTE=webgpu`
chooses WebGPU anyway, to test it.
- The kernels of maps: their WGSL is made next to their GLSL from the same expression (`ShaderWgsl`).
- The GPU solver: its 21 kernels in WGSL are made from the GLSL by `tools/gpu/make_wgsl.py` (glslang to SPIR-V, naga
  to WGSL; `double` becomes `float`, `isnan`/`isinf` and `findMSB` are written out) into `ffgpu_wgsl.h`, which CI keeps
  current. The control block crosses in single precision (`FFGpuCtrlF`); `-gpuexact` has no effect on WebGPU.
- Tested on a software GPU (lavapipe, Vulkan): `tools/gpu/compare_solver.py` runs a model on OpenGL and WebGPU and
  compares, `test_compute.cc` compares the kernels of maps with the CPU.

**Not yet:**
- **The browser.** WebGPU there needs Emscripten 4 with Dawn's port (`--use-port=emdawnwebgpu`), and the solver and
  kernels run on the engine thread, where WebGPU's waiting is asynchronous: `Read` must become a callback (or JSPI)
  there. The interface is ready for it; the build is not.
- **Speed.** Every dispatch is its own submission (simple and correct: the parameters of one dispatch are never those
  of a later one). Batching dispatches with a ring of parameter blocks and dynamic offsets is the next step for speed.
- **Steps 3 and 4** (the interface on ImGui only, then drawing with WebGPU).

## To measure before deciding

- The solver's float path against the double path on the test cases (the error after 24 h of simulation).
- The largest grid a browser adapter allows in one storage buffer on typical laptops (`adapter.limits`).
- The time of `mapAsync` read backs per step in the browser, compared with the step itself.
