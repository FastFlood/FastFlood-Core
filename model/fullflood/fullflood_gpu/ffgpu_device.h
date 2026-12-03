#ifndef FFGPU_DEVICE_H
#define FFGPU_DEVICE_H

/*
 * GPUs and the OpenGL context of the GPU solver of the dynamic flood model
 *
 * The solver uses OpenGL 4.3 compute shaders through a hidden GLFW window. macOS has no OpenGL 4.3 (it stops at 4.1), so
 * there the solver is not available (FF_HAS_FULLFLOOD_GPU is not set) and the dynamic model runs on the CPU.
 *
 * The GPUs of the computer are listed from the operating system (DXGI on Windows, the drm devices on Linux), with their
 * name, brand and memory. OpenGL itself has no portable way to choose a GPU, so a GPU is chosen as follows:
 *  - Linux: with the PRIME offload variables (DRI_PRIME for Mesa drivers, __NV_PRIME_RENDER_OFFLOAD for NVIDIA), set
 *    before the first window is made (so in the command line program, not in the app that already has a window),
 *  - Windows: the programs ask for the high performance GPU (NvOptimusEnablement, AmdPowerXpressRequestHighPerformance,
 *    see FF_GPU_EXPORT_PREFERENCE); another GPU is chosen per program in the Windows graphics settings.
 * After the context is made, the GPU that OpenGL actually uses is reported (and a warning when it is not the one asked).
 *
 * In the app the context is made by the window manager (it shares the textures of the map window, and GLFW windows must
 * be made on the main thread), see FFGpuSetContextFactory. The command line program makes its own.
 */

#include <string>
#include <vector>
#include <functional>
#include <sstream>
#include <fstream>
#include <filesystem>
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <mutex>

#if FF_HAS_FULLFLOOD_GPU
#include "glad/glad.h"
#ifndef GLFW_INCLUDE_NONE
#define GLFW_INCLUDE_NONE
#endif
#include "GLFW/glfw3.h"
#if defined(_WIN32)
#include <windows.h>
#include <dxgi.h>
#endif

struct FFGpuDeviceInfo
{
    int id = 0;
    std::string name;
    std::string vendor;
    std::string type;            // discrete, integrated, software, unknown
    double memory_mb = 0.0;      // dedicated memory (0: unknown)
    std::string location;        // pci address (linux) or adapter index (windows)
};

inline std::string FFGpuVendorName(unsigned int id)
{
    switch(id)
    {
        case 0x10de: return "NVIDIA";
        case 0x1002: return "AMD";
        case 0x1022: return "AMD";
        case 0x8086: return "Intel";
        case 0x13b5: return "ARM";
        case 0x5143: return "Qualcomm";
        case 0x106b: return "Apple";
        case 0x1414: return "Microsoft";
        default: break;
    }
    std::ostringstream o;
    o << "vendor 0x" << std::hex << id;
    return o.str();
}

// the GPUs of the computer, from the operating system
inline std::vector<FFGpuDeviceInfo> FFGpuListDevices()
{
    std::vector<FFGpuDeviceInfo> list;
#if defined(_WIN32)
    HMODULE dll = LoadLibraryA("dxgi.dll");
    if(dll != nullptr)
    {
        typedef HRESULT (WINAPI * CreateFactoryFn)(REFIID, void **);
        CreateFactoryFn create = (CreateFactoryFn)(void *)(GetProcAddress(dll,"CreateDXGIFactory1"));
        IDXGIFactory1 * factory = nullptr;
        if(create != nullptr && SUCCEEDED(create(__uuidof(IDXGIFactory1),(void **)(&factory))) && factory != nullptr)
        {
            IDXGIAdapter1 * adapter = nullptr;
            for(UINT i = 0; factory->EnumAdapters1(i,&adapter) != DXGI_ERROR_NOT_FOUND; i++)
            {
                DXGI_ADAPTER_DESC1 d;
                if(SUCCEEDED(adapter->GetDesc1(&d)))
                {
                    FFGpuDeviceInfo g;
                    g.id = (int)(list.size());
                    char name[256];
                    WideCharToMultiByte(CP_UTF8,0,d.Description,-1,name,sizeof(name),nullptr,nullptr);
                    g.name = name;
                    g.vendor = FFGpuVendorName(d.VendorId);
                    g.memory_mb = (double)(d.DedicatedVideoMemory)/(1024.0 * 1024.0);
                    if(d.Flags & DXGI_ADAPTER_FLAG_SOFTWARE)
                    {
                        g.type = "software";
                    }else
                    {
                        g.type = d.DedicatedVideoMemory > ((SIZE_T)(512) << 20)? "discrete" : "integrated";
                    }
                    g.location = "adapter " + std::to_string(i);
                    if(g.type != "software")
                    {
                        list.push_back(g);
                    }
                }
                adapter->Release();
            }
            factory->Release();
        }
    }
#elif defined(__linux__)
    namespace fs = std::filesystem;
    std::error_code ec;
    std::vector<std::string> cards;
    for(const auto & e : fs::directory_iterator("/sys/class/drm",ec))
    {
        std::string n = e.path().filename().string();
        if(n.rfind("card",0) == 0 && n.find('-') == std::string::npos)
        {
            cards.push_back(n);
        }
    }
    std::sort(cards.begin(),cards.end());
    auto read = [](const fs::path & p)
    {
        std::ifstream f(p);
        std::string s;
        std::getline(f,s);
        return s;
    };
    for(const std::string & card : cards)
    {
        fs::path dev = fs::path("/sys/class/drm") / card / "device";
        std::string vid = read(dev / "vendor");
        if(vid.empty())
        {
            continue;
        }
        unsigned int v = (unsigned int)(std::strtoul(vid.c_str(),nullptr,16));
        FFGpuDeviceInfo g;
        g.id = (int)(list.size());
        g.vendor = FFGpuVendorName(v);
        fs::path real = fs::canonical(dev,ec);
        g.location = ec? std::string() : real.filename().string();
        std::string vram = read(dev / "mem_info_vram_total");
        if(!vram.empty())
        {
            g.memory_mb = std::strtod(vram.c_str(),nullptr)/(1024.0 * 1024.0);
        }
        //the name: from the nvidia driver, or the device id
        g.name = g.vendor + " " + read(dev / "device");
        if(v == 0x10de)
        {
            for(const auto & e : fs::directory_iterator("/proc/driver/nvidia/gpus",ec))
            {
                if(e.path().filename().string() == g.location || g.location.find(e.path().filename().string()) != std::string::npos)
                {
                    std::ifstream f(e.path() / "information");
                    std::string line;
                    while(std::getline(f,line))
                    {
                        if(line.rfind("Model:",0) == 0)
                        {
                            size_t b = line.find_first_not_of(" \t",6);
                            g.name = b == std::string::npos? g.name : line.substr(b);
                        }
                    }
                }
            }
        }
        g.type = (v == 0x8086)? "integrated" : (g.memory_mb > 0.0 || v == 0x10de? "discrete" : "unknown");
        list.push_back(g);
    }
#endif
    return list;
}

// what OpenGL reports for the context that is current
struct FFGpuContextInfo
{
    std::string vendor;
    std::string renderer;
    std::string version;
    std::string glsl;
    double memory_mb = 0.0;        // total memory (0: unknown)
    double memory_free_mb = 0.0;   // free memory (0: unknown)
    int max_ssbo_mb = 0;
    int max_workgroups = 0;
    int max_invocations = 0;
    int max_shared_kb = 0;
    bool compute = false;
};

inline FFGpuContextInfo FFGpuQueryContext()
{
    FFGpuContextInfo i;
    auto str = [](GLenum e){ const GLubyte * s = glGetString(e); return s == nullptr? std::string() : std::string((const char *)(s)); };
    i.vendor = str(GL_VENDOR);
    i.renderer = str(GL_RENDERER);
    i.version = str(GL_VERSION);
    i.glsl = str(GL_SHADING_LANGUAGE_VERSION);
    GLint major = 0, minor = 0;
    glGetIntegerv(GL_MAJOR_VERSION,&major);
    glGetIntegerv(GL_MINOR_VERSION,&minor);
    i.compute = major > 4 || (major == 4 && minor >= 3);
    if(i.compute)
    {
        GLint v = 0;
        GLint64 v64 = 0;
        glGetInteger64v(GL_MAX_SHADER_STORAGE_BLOCK_SIZE,&v64);
        i.max_ssbo_mb = (int)(std::min<GLint64>(v64 >> 20,(GLint64)(1) << 30));
        glGetIntegeri_v(GL_MAX_COMPUTE_WORK_GROUP_COUNT,0,&v);
        i.max_workgroups = v;
        glGetIntegerv(GL_MAX_COMPUTE_WORK_GROUP_INVOCATIONS,&v);
        i.max_invocations = v;
        glGetIntegerv(GL_MAX_COMPUTE_SHARED_MEMORY_SIZE,&v);
        i.max_shared_kb = v/1024;
    }
    //memory: NVX_gpu_memory_info (nvidia), ATI_meminfo (amd)
    GLint n = 0;
    glGetIntegerv(GL_NUM_EXTENSIONS,&n);
    bool nvx = false, ati = false;
    for(GLint k = 0; k < n; k++)
    {
        const char * e = (const char *)(glGetStringi(GL_EXTENSIONS,(GLuint)(k)));
        if(e == nullptr) continue;
        if(std::strcmp(e,"GL_NVX_gpu_memory_info") == 0) nvx = true;
        if(std::strcmp(e,"GL_ATI_meminfo") == 0) ati = true;
    }
    if(nvx)
    {
        GLint t = 0, f = 0;
        glGetIntegerv(0x9048,&t);   //GPU_MEMORY_INFO_TOTAL_AVAILABLE_MEMORY_NVX (kb)
        glGetIntegerv(0x9049,&f);   //GPU_MEMORY_INFO_CURRENT_AVAILABLE_VIDMEM_NVX (kb)
        i.memory_mb = t/1024.0;
        i.memory_free_mb = f/1024.0;
    }else if(ati)
    {
        GLint f[4] = {0,0,0,0};
        glGetIntegerv(0x87FB,f);    //VBO_FREE_MEMORY_ATI (kb)
        i.memory_free_mb = f[0]/1024.0;
    }
    while(glGetError() != GL_NO_ERROR) {}
    return i;
}

// a hidden window with an OpenGL 4.3 context for the solver
struct FFGpuContext
{
    GLFWwindow * window = nullptr;
    std::function<void(GLFWwindow *)> destroy;
};

using FFGpuContextFactory = std::function<FFGpuContext()>;

inline FFGpuContextFactory & FFGpuContextFactoryRef()
{
    static FFGpuContextFactory f;
    return f;
}

// the app sets how its contexts are made (on its main thread, sharing its window)
inline void FFGpuSetContextFactory(FFGpuContextFactory f)
{
    FFGpuContextFactoryRef() = f;
}

// the GPU asked for on the command line (-1: the default one)
inline int & FFGpuRequestedDevice()
{
    static int d = -1;
    return d;
}

// chooses a GPU before the first window is made (see the top of this file), returns a note for the log
inline std::string FFGpuSelectDevice(int id)
{
    FFGpuRequestedDevice() = id;
    if(id < 0)
    {
        return "";
    }
    std::vector<FFGpuDeviceInfo> devs = FFGpuListDevices();
    if(id >= (int)(devs.size()))
    {
        return "There is no GPU " + std::to_string(id) + " (see -gpulist), the default GPU is used";
    }
#if defined(__linux__)
    const FFGpuDeviceInfo & d = devs[id];
    if(d.vendor == "NVIDIA")
    {
        setenv("__NV_PRIME_RENDER_OFFLOAD","1",1);
        setenv("__GLX_VENDOR_LIBRARY_NAME","nvidia",1);
    }else if(!d.location.empty())
    {
        std::string loc = d.location;
        std::replace(loc.begin(),loc.end(),':','_');
        std::replace(loc.begin(),loc.end(),'.','_');
        setenv("DRI_PRIME",("pci-" + loc).c_str(),1);
    }
    return "Selected GPU " + std::to_string(id) + ": " + d.name;
#else
    return "Selected GPU " + std::to_string(id) + ": " + devs[id].name + " (on Windows the GPU of a program is set in the Windows graphics settings, the high performance GPU is asked for)";
#endif
}

// makes a hidden window with an OpenGL 4.3 core context (the factory of the app, or glfw directly)
inline FFGpuContext FFGpuMakeContext(std::string & err)
{
    if(FFGpuContextFactoryRef())
    {
        FFGpuContext c = FFGpuContextFactoryRef()();
        if(c.window == nullptr)
        {
            err = "Could not make an OpenGL 4.3 context for the GPU solver";
        }
        return c;
    }
    FFGpuContext c;
    static std::once_flag once;
    static bool init_ok = false;
    std::call_once(once,[](){ init_ok = glfwInit() == GLFW_TRUE; });
    if(!init_ok)
    {
        err = "Could not start GLFW (is there a display?)";
        return c;
    }
    glfwDefaultWindowHints();
    glfwWindowHint(GLFW_VISIBLE,GLFW_FALSE);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR,4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR,3);
    glfwWindowHint(GLFW_OPENGL_PROFILE,GLFW_OPENGL_CORE_PROFILE);
    c.window = glfwCreateWindow(16,16,"FastFlood GPU",nullptr,nullptr);
    if(c.window == nullptr)
    {
        err = "Could not make an OpenGL 4.3 context: the GPU or driver does not support compute shaders";
        return c;
    }
    c.destroy = [](GLFWwindow * w){ glfwDestroyWindow(w); };
    glfwMakeContextCurrent(c.window);
    if(!gladLoadGLLoader((GLADloadproc)(glfwGetProcAddress)))
    {
        err = "Could not load the OpenGL functions";
    }
    glfwMakeContextCurrent(nullptr);
    return c;
}

// a description of the GPUs and the GPU of the context, for the log
inline std::string FFGpuReport(const std::vector<FFGpuDeviceInfo> & devs, const FFGpuContextInfo * ctx)
{
    std::ostringstream o;
    o << "GPUs of this computer:";
    if(devs.empty())
    {
        o << " (none found by the operating system)";
    }
    o << "\n";
    for(const FFGpuDeviceInfo & d : devs)
    {
        o << "  [" << d.id << "] " << d.name << "  (" << d.vendor << ", " << d.type;
        if(d.memory_mb > 0.0)
        {
            o << ", " << (int)(d.memory_mb + 0.5) << " MB";
        }
        if(!d.location.empty())
        {
            o << ", " << d.location;
        }
        o << ")\n";
    }
    if(ctx != nullptr)
    {
        o << "OpenGL device: " << ctx->renderer << " (" << ctx->vendor << ")\n";
        o << "  OpenGL " << ctx->version << ", GLSL " << ctx->glsl << "\n";
        o << "  compute shaders: " << (ctx->compute? "yes" : "no");
        if(ctx->compute)
        {
            o << ", storage buffers up to " << ctx->max_ssbo_mb << " MB, " << ctx->max_invocations << " threads per group, "
              << ctx->max_shared_kb << " KB shared memory";
        }
        o << "\n";
        if(ctx->memory_mb > 0.0)
        {
            o << "  memory: " << (int)(ctx->memory_mb + 0.5) << " MB";
            if(ctx->memory_free_mb > 0.0)
            {
                o << " (" << (int)(ctx->memory_free_mb + 0.5) << " MB free)";
            }
            o << "\n";
        }else if(ctx->memory_free_mb > 0.0)
        {
            o << "  memory: " << (int)(ctx->memory_free_mb + 0.5) << " MB free\n";
        }
    }
    return o.str();
}

// the GPUs of the computer and the OpenGL device (makes a context for a moment), as for -gpulist
inline std::string FFGpuDescribe()
{
    std::string err;
    FFGpuContext c = FFGpuMakeContext(err);
    FFGpuContextInfo info;
    bool has = false;
    if(c.window != nullptr)
    {
        GLFWwindow * prev = glfwGetCurrentContext();
        glfwMakeContextCurrent(c.window);
        info = FFGpuQueryContext();
        has = true;
        glfwMakeContextCurrent(prev);
        if(c.destroy)
        {
            c.destroy(c.window);
        }
    }
    std::string s = FFGpuReport(FFGpuListDevices(),has? &info : nullptr);
    if(!has)
    {
        s += "No OpenGL 4.3 context: " + err + "\n";
    }
    return s;
}

#endif // FF_HAS_FULLFLOOD_GPU

#endif // FFGPU_DEVICE_H
