#ifndef FHCOMPUTE_GL_H
#define FHCOMPUTE_GL_H

/*
 * The OpenGL 4.3 backend of fhcompute.h: the calls the GPU solver and the kernels made before the interface, behind it.
 * The context is a hidden GLFW window (FFGpuMakeContext, ffgpu_device.h; in the app made by the window manager).
 * Only where OpenGL has compute shaders (FF_HAS_FULLFLOOD_GPU: Windows, Linux).
 */

#include "fhcompute.h"
#include "../../common/defines.h"

#if FF_HAS_FULLFLOOD_GPU

#include <map>
#include <unordered_map>
#include <algorithm>
#include "../../model/fullflood/fullflood_gpu/ffgpu_device.h"

namespace fhcompute
{

class GLDevice : public Device
{
    FFGpuContext m_Ctx;
    Info m_Info;
    GLFWwindow * m_Prev = nullptr;
    std::unordered_map<Kernel, std::unordered_map<std::string, GLint>> m_Loc;

    GLint Loc(Kernel k, const char * name)
    {
        auto & m = m_Loc[k];
        auto it = m.find(name);
        if(it != m.end()) return it->second;
        GLint l = glGetUniformLocation((GLuint)(k), name);
        m[name] = l;
        return l;
    }

public:
    // ctx: a context made with FFGpuMakeContext (its window is the context)
    explicit GLDevice(FFGpuContext ctx) : m_Ctx(ctx)
    {
        Begin();
        FFGpuContextInfo i = FFGpuQueryContext();
        GLint v = 8;
        glGetIntegerv(GL_MAX_COMPUTE_SHADER_STORAGE_BLOCKS, &v);
        m_Info.api = "OpenGL " + i.version;
        m_Info.device = i.renderer;
        m_Info.max_buffers = v;
        m_Info.max_buffer_bytes = (size_t)(i.max_ssbo_mb) << 20;
        m_Info.f64 = true;      // (OpenGL 4.0: double precision in shaders)
        m_Compute = i.compute;
        End();
    }
    bool m_Compute = false;

    ~GLDevice() override
    {
        if(m_Ctx.window != nullptr)
        {
            if(glfwGetCurrentContext() == m_Ctx.window) glfwMakeContextCurrent(nullptr);
            if(m_Ctx.destroy) m_Ctx.destroy(m_Ctx.window);
        }
    }

    // the context, for code that also draws with it (the solver hands its results to the map as buffers)
    const FFGpuContext & Context() const { return m_Ctx; }

    Api GetApi() const override { return Api::OpenGL; }
    const Info & GetInfo() const override { return m_Info; }

    // (Begin makes the context current when it is not, and remembers what was; End waits for the GPU and gives the
    // thread back what it had. Both can be called more than once)
    void Begin() override
    {
        if(m_Ctx.window != nullptr && glfwGetCurrentContext() != m_Ctx.window)
        {
            m_Prev = glfwGetCurrentContext();
            glfwMakeContextCurrent(m_Ctx.window);
        }
    }
    void End() override
    {
        if(m_Ctx.window != nullptr && glfwGetCurrentContext() == m_Ctx.window)
        {
            glFinish();
            glfwMakeContextCurrent(m_Prev);
            m_Prev = nullptr;
        }
    }

    Buffer CreateBuffer(size_t bytes, const void * data) override
    {
        GLuint b = 0;
        glGenBuffers(1, &b);
        glBindBuffer(GL_SHADER_STORAGE_BUFFER, b);
        glBufferData(GL_SHADER_STORAGE_BUFFER, (GLsizeiptr)(std::max<size_t>(bytes, 16)), data, GL_DYNAMIC_DRAW);
        if(data == nullptr)
        {
            GLuint zero = 0;
            glClearBufferData(GL_SHADER_STORAGE_BUFFER, GL_R32UI, GL_RED_INTEGER, GL_UNSIGNED_INT, &zero);
        }
        glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);
        return (Buffer)(b);
    }
    void DestroyBuffer(Buffer b) override
    {
        if(b != 0)
        {
            GLuint g = (GLuint)(b);
            glDeleteBuffers(1, &g);
        }
    }
    void Write(Buffer b, size_t offset, size_t bytes, const void * data) override
    {
        glBindBuffer(GL_SHADER_STORAGE_BUFFER, (GLuint)(b));
        glBufferSubData(GL_SHADER_STORAGE_BUFFER, (GLintptr)(offset), (GLsizeiptr)(bytes), data);
        glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);
    }
    void Read(Buffer b, size_t offset, size_t bytes, void * out) override
    {
        glBindBuffer(GL_SHADER_STORAGE_BUFFER, (GLuint)(b));
        glGetBufferSubData(GL_SHADER_STORAGE_BUFFER, (GLintptr)(offset), (GLsizeiptr)(bytes), out);
        glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);
    }
    void Clear(Buffer b) override
    {
        glBindBuffer(GL_SHADER_STORAGE_BUFFER, (GLuint)(b));
        GLuint zero = 0;
        glClearBufferData(GL_SHADER_STORAGE_BUFFER, GL_R32UI, GL_RED_INTEGER, GL_UNSIGNED_INT, &zero);
        glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);
    }

    Kernel CreateKernel(const KernelSource & src, std::string & err) override
    {
        if(src.glsl.empty())
        {
            err = "The kernel " + src.label + " has no GLSL";
            return 0;
        }
        GLuint sh = glCreateShader(GL_COMPUTE_SHADER);
        const char * s = src.glsl.c_str();
        glShaderSource(sh, 1, &s, nullptr);
        glCompileShader(sh);
        GLint ok = 0;
        glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
        if(!ok)
        {
            char log[4096] = {0};
            glGetShaderInfoLog(sh, sizeof(log), nullptr, log);
            err = "The GPU could not compile " + src.label + ": " + log;
            glDeleteShader(sh);
            return 0;
        }
        GLuint p = glCreateProgram();
        glAttachShader(p, sh);
        glLinkProgram(p);
        glDeleteShader(sh);
        glGetProgramiv(p, GL_LINK_STATUS, &ok);
        if(!ok)
        {
            char log[4096] = {0};
            glGetProgramInfoLog(p, sizeof(log), nullptr, log);
            err = "The GPU could not link " + src.label + ": " + log;
            glDeleteProgram(p);
            return 0;
        }
        return (Kernel)(p);
    }
    void DestroyKernel(Kernel k) override
    {
        if(k != 0)
        {
            glDeleteProgram((GLuint)(k));
            m_Loc.erase(k);
        }
    }
    void SetInt(Kernel k, const char * name, int32_t v) override { GLint l = Loc(k, name); if(l >= 0) glProgramUniform1i((GLuint)(k), l, v); }
    void SetUInt(Kernel k, const char * name, uint32_t v) override { GLint l = Loc(k, name); if(l >= 0) glProgramUniform1ui((GLuint)(k), l, v); }
    void SetFloat(Kernel k, const char * name, float v) override { GLint l = Loc(k, name); if(l >= 0) glProgramUniform1f((GLuint)(k), l, v); }

    void Bind(int slot, Buffer b) override { glBindBufferBase(GL_SHADER_STORAGE_BUFFER, (GLuint)(slot), (GLuint)(b)); }
    void Dispatch(Kernel k, uint32_t gx, uint32_t gy, uint32_t gz) override
    {
        glUseProgram((GLuint)(k));
        glDispatchCompute(gx, gy, gz);
    }
    void DispatchIndirect(Kernel k, Buffer args, size_t offset) override
    {
        glUseProgram((GLuint)(k));
        glBindBuffer(GL_DISPATCH_INDIRECT_BUFFER, (GLuint)(args));
        glDispatchComputeIndirect((GLintptr)(offset));
    }
    void Barrier() override
    {
        glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT | GL_COMMAND_BARRIER_BIT | GL_BUFFER_UPDATE_BARRIER_BIT);
    }
    void Flush() override { glFlush(); }
    void Finish() override { glFinish(); }
    bool TakeError(std::string & err) override
    {
        GLenum e = glGetError();
        if(e == GL_NO_ERROR) return false;
        while(glGetError() != GL_NO_ERROR) {}
        err = e == GL_OUT_OF_MEMORY? "The GPU has not enough memory" : "OpenGL error " + std::to_string((int)(e));
        return true;
    }
};

// an OpenGL device with its own context (null with err when there is none, or no compute shaders)
inline std::unique_ptr<Device> MakeGLDevice(std::string & err)
{
    FFGpuContext ctx = FFGpuMakeContext(err);
    if(ctx.window == nullptr || !err.empty())
    {
        if(err.empty()) err = "No OpenGL context";
        return nullptr;
    }
    std::unique_ptr<GLDevice> d(new GLDevice(ctx));
    if(!d->m_Compute)
    {
        err = "The GPU has no compute shaders (OpenGL 4.3)";
        return nullptr;
    }
    return d;
}

} // namespace fhcompute

#endif // FF_HAS_FULLFLOOD_GPU
#endif // FHCOMPUTE_GL_H
