#ifndef FHCOMPUTE_H
#define FHCOMPUTE_H

/*
 * Compute on the GPU, without saying with which API: the seam between the code that computes on the GPU (the GPU
 * solver of the dynamic flood model, model/fullflood/fullflood_gpu; the kernels of maps, visualization/fhkernel.cpp)
 * and the graphics APIs that run it. See documentation/rendering-and-gpu.md for why.
 *
 *   OpenGL 4.3 (fhcompute_gl.h)    Windows and Linux: what ran before this interface, unchanged
 *   WebGPU (fhcompute_webgpu.h)    wherever there is WebGPU: Vulkan, Direct3D 12 and Metal through wgpu-native or Dawn
 *                                  (option FH_WEBGPU), later the browser (emdawnwebgpu)
 *
 *   std::string err;
 *   std::unique_ptr<fhcompute::Device> d = fhcompute::MakeDevice(fhcompute::Api::Auto, err);   // fhcompute_devices.h
 *   d->Begin();                                           // (OpenGL: its context current on this thread)
 *   fhcompute::Buffer a = d->CreateBuffer(bytes, data);   // storage buffers; nullptr: zeros
 *   fhcompute::Kernel k = d->CreateKernel(src, err);      // a compute shader from its source (GLSL and/or WGSL)
 *   d->SetInt(k, "u_cols", cols);                         // parameters by name (the uniforms of src)
 *   d->Bind(0, a);                                        // storage buffers by slot (binding)
 *   d->Dispatch(k, gx, gy);                               // work groups
 *   d->Barrier();                                         // writes of a dispatch visible to the next
 *   d->Read(a, 0, bytes, out);                            // waits for the GPU
 *   d->End();
 *
 * Kernels: KernelSource has the GLSL 430 of OpenGL and, for WebGPU, WGSL (or the GLSL, translated when the WebGPU of
 * the system can: wgpu-native). Parameters are 32-bit int, uint or float, declared in KernelSource::params in the order
 * of the uniform block of the WGSL (struct Params at @group(0) @binding(KernelSource::params_binding)); OpenGL ignores
 * the order and finds them by name. Storage buffers are slots 0 .. buffers-1, @group(0) @binding(slot) in WGSL.
 *
 * A device is used from one thread at a time, between Begin and End.
 */

#include <cstdint>
#include <cstddef>
#include <memory>
#include <string>
#include <vector>

namespace fhcompute
{

using Buffer = uint32_t;     // 0: none
using Kernel = uint32_t;     // 0: none

enum class Api { Auto, OpenGL, WebGPU };

struct Param
{
    enum class Type { Int, UInt, Float };
    std::string name;
    Type type = Type::Int;
};

struct KernelSource
{
    std::string label;                 // for messages
    std::string glsl;                  // GLSL 430 compute shader (OpenGL; the WebGPU of wgpu-native can translate it)
    std::string wgsl;                  // WGSL compute shader (WebGPU)
    std::vector<Param> params;         // the parameters (uniforms), in the order of struct Params of the WGSL
    int buffers = 0;                   // storage buffers: slots 0 .. buffers-1
    std::vector<int> readonly;         // the slots the kernel only reads (WebGPU: read-only storage)
    int params_binding = -1;           // WGSL binding of the parameters (-1: the first after the buffers)
    bool needs_f64 = false;            // double precision in the shader (not every GPU, never WebGPU in a browser)

    int ParamsBinding() const { return params_binding >= 0? params_binding : buffers; }
};

struct Info
{
    std::string api;                   // "OpenGL 4.6", "WebGPU (Vulkan)", ...
    std::string device;                // the name of the GPU
    size_t max_buffer_bytes = 0;       // the largest buffer one kernel can bind
    int max_buffers = 8;               // storage buffers one kernel can bind
    bool f64 = false;                  // double precision in shaders
};

class Device
{
public:
    virtual ~Device() = default;

    virtual Api GetApi() const = 0;
    virtual const Info & GetInfo() const = 0;

    // (OpenGL: makes the context current on this thread, and gives it back; WebGPU: nothing)
    virtual void Begin() {}
    virtual void End() {}

    virtual Buffer CreateBuffer(size_t bytes, const void * data = nullptr) = 0;
    virtual void DestroyBuffer(Buffer b) = 0;
    virtual void Write(Buffer b, size_t offset, size_t bytes, const void * data) = 0;
    virtual void Read(Buffer b, size_t offset, size_t bytes, void * out) = 0;    // waits for the work before it
    virtual void Clear(Buffer b) = 0;                                              // zeros

    virtual Kernel CreateKernel(const KernelSource & src, std::string & err) = 0;
    virtual void DestroyKernel(Kernel k) = 0;
    virtual void SetInt(Kernel k, const char * name, int32_t v) = 0;
    virtual void SetUInt(Kernel k, const char * name, uint32_t v) = 0;
    virtual void SetFloat(Kernel k, const char * name, float v) = 0;

    virtual void Bind(int slot, Buffer b) = 0;
    virtual void Dispatch(Kernel k, uint32_t gx, uint32_t gy = 1, uint32_t gz = 1) = 0;
    // the numbers of work groups from args (three uint32 at offset, written by an earlier kernel)
    virtual void DispatchIndirect(Kernel k, Buffer args, size_t offset = 0) = 0;
    virtual void Barrier() = 0;
    virtual void Flush() = 0;          // starts the work given so far
    virtual void Finish() = 0;         // waits for it

    // an error of the API since the last call (out of memory, a lost device); false: none
    virtual bool TakeError(std::string & err) = 0;
};

inline const char * ApiName(Api a)
{
    switch(a)
    {
    case Api::OpenGL: return "OpenGL";
    case Api::WebGPU: return "WebGPU";
    default: return "automatic";
    }
}

// (the devices themselves: fhcompute_devices.h, MakeDevice and AvailableApis)

} // namespace fhcompute

#endif // FHCOMPUTE_H
