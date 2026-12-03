#ifndef FULLFLOOD_GPU_H
#define FULLFLOOD_GPU_H

/*
 * GPU solver of the dynamic flood model (OpenGL 4.3 compute shaders), available when FF_HAS_FULLFLOOD_GPU is set: in
 * the app and in fastflood_gpu, not on macOS (no OpenGL 4.3 there). See ffgpu_solver.h.
 */

#include "ffgpu_device.h"
#include "ffgpu_shaders.h"
#if FF_HAS_FULLFLOOD_GPU
#include "ffgpu_solver.h"
#endif

#endif // FULLFLOOD_GPU_H
