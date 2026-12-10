#ifndef FHCOMPUTE_DEVICES_H
#define FHCOMPUTE_DEVICES_H

/*
 * The devices of fhcompute.h in this build: OpenGL 4.3 (Windows, Linux: FF_HAS_FULLFLOOD_GPU) and WebGPU (FH_WEBGPU).
 * MakeDevice(Api::Auto) takes OpenGL first where it has compute shaders (what ran before), then WebGPU (macOS, the
 * browser, a computer without OpenGL 4.3). FH_COMPUTE=opengl|webgpu in the environment chooses one.
 */

#include "fhcompute.h"
#include "fhcompute_gl.h"
#include "fhcompute_webgpu.h"
#include <cstdlib>
#include <string>

namespace fhcompute
{

// (static: targets are built with different APIs, FF_HAS_FULLFLOOD_GPU and FH_HAS_WEBGPU; every one has its own)
static inline std::vector<Api> AvailableApis()
{
    std::vector<Api> a;
#if FF_HAS_FULLFLOOD_GPU
    a.push_back(Api::OpenGL);
#endif
#if FH_HAS_WEBGPU
    a.push_back(Api::WebGPU);
#endif
    return a;
}

// FH_COMPUTE=opengl|webgpu (else Auto)
static inline Api ApiFromEnvironment()
{
    const char * e = std::getenv("FH_COMPUTE");
    std::string v = e? e : "";
    if(v == "opengl" || v == "gl") return Api::OpenGL;
    if(v == "webgpu" || v == "wgpu") return Api::WebGPU;
    return Api::Auto;
}

static inline std::unique_ptr<Device> MakeDevice(Api api, std::string & err)
{
    if(api == Api::Auto) api = ApiFromEnvironment();
    std::vector<Api> tries = api == Api::Auto? AvailableApis() : std::vector<Api>{api};
    std::string errs;
    for(Api a : tries)
    {
        std::string e;
        std::unique_ptr<Device> d;
#if FF_HAS_FULLFLOOD_GPU
        if(a == Api::OpenGL) d = MakeGLDevice(e);
#endif
#if FH_HAS_WEBGPU
        if(a == Api::WebGPU) d = MakeWebGPUDevice(e);
#endif
        if(d)
        {
            err.clear();
            return d;
        }
        if(e.empty()) e = std::string(ApiName(a)) + " is not in this build";
        errs += (errs.empty()? "" : "; ") + e;
    }
    err = errs.empty()? std::string("No GPU compute in this build") : errs;
    return nullptr;
}

} // namespace fhcompute

#endif // FHCOMPUTE_DEVICES_H
