#ifndef FHCOMPUTE_WEBGPU_H
#define FHCOMPUTE_WEBGPU_H

/*
 * The WebGPU backend of fhcompute.h, on the standard webgpu.h: natively wgpu-native (Vulkan, Direct3D 12, Metal; the
 * option FH_WEBGPU of CMakeLists.txt, FH_WGPU_NATIVE) or Dawn, later the browser (emdawnwebgpu).
 *
 * How the interface maps onto WebGPU:
 *  - buffers are storage buffers that can also be copied, cleared and used for indirect dispatches
 *  - a kernel is a compute pipeline with an explicit layout: its storage buffers (read-only or read-write, as the source
 *    declares them) and its parameters, a uniform buffer of 32-bit values (struct Params, see fhcompute.h)
 *  - Bind sets slots; Dispatch makes (and keeps) the bind group of the kernel with the buffers of its slots, writes its
 *    parameters and submits the dispatch. Every dispatch is its own submission, so the parameters of one dispatch are
 *    never those of a later one, and the order of dispatches is the order of execution (Barrier has nothing to do)
 *  - Read copies into a buffer that the CPU can map, and waits
 *  - kernel sources: WGSL; or the GLSL of OpenGL, which wgpu-native translates (naga): its free uniforms become the
 *    uniform block Params (GlslForWebGPU), in their order in the source
 */

#include "fhcompute.h"

#if FH_HAS_WEBGPU

#include <webgpu/webgpu.h>
#if FH_WGPU_NATIVE
#include <webgpu/wgpu.h>
#endif
#include <map>
#include <unordered_map>
#include <regex>
#include <cstring>
#include <sstream>
#include <algorithm>
#include <functional>

namespace fhcompute
{

namespace wgpu_detail
{
inline WGPUStringView Str(const std::string & s) { return WGPUStringView{s.data(), s.size()}; }
inline std::string Text(WGPUStringView v) { return v.data == nullptr? std::string() : std::string(v.data, v.length == WGPU_STRLEN? std::strlen(v.data) : v.length); }

struct Binding
{
    int slot = 0;
    bool readonly = false;
};

// the storage buffers a source declares (GLSL: layout(std430, binding = N) [readonly] buffer; WGSL: @binding(N)
// var<storage, read|read_write>)
inline std::vector<Binding> StorageBindings(const std::string & src, bool wgsl)
{
    std::vector<Binding> out;
    std::regex re = wgsl? std::regex(R"(@binding\(\s*(\d+)\s*\)\s*var\s*<\s*storage\s*(?:,\s*(read_write|read))?\s*>)")
                        : std::regex(R"(layout\s*\(\s*std430[^)]*binding\s*=\s*(\d+)[^)]*\)\s*((?:readonly|writeonly|coherent|restrict|volatile|\s)*)buffer)");
    for(std::sregex_iterator it(src.begin(), src.end(), re), end; it != end; ++it)
    {
        Binding b;
        b.slot = std::stoi((*it)[1].str());
        std::string q = (*it)[2].str();
        b.readonly = wgsl? (q.empty() || q == "read") : q.find("readonly") != std::string::npos;
        if(std::none_of(out.begin(), out.end(), [&](const Binding & x){ return x.slot == b.slot; })) out.push_back(b);
    }
    std::sort(out.begin(), out.end(), [](const Binding & a, const Binding & b){ return a.slot < b.slot; });
    return out;
}
} // namespace wgpu_detail

// the GLSL of OpenGL for the translator of wgpu-native (Vulkan rules): version 450, set 0 on the bindings, and the free
// uniforms (uniform int u_x;) in one uniform block at binding `binding`, in their order; params: those uniforms
inline std::string GlslForWebGPU(const std::string & glsl, int binding, std::vector<Param> & params)
{
    std::string s = glsl;
    s = std::regex_replace(s, std::regex(R"(#version\s+4[0-9]0(\s+core)?)"), "#version 450");
    s = std::regex_replace(s, std::regex(R"(layout\s*\(\s*std430\s*,\s*binding)"), "layout(std430, set = 0, binding");
    std::regex uni(R"(uniform\s+(int|uint|float)\s+([A-Za-z_][A-Za-z0-9_]*)\s*;)");
    params.clear();
    std::string block, out;
    size_t first = std::string::npos;
    std::string::const_iterator from = s.begin();
    for(std::sregex_iterator it(s.begin(), s.end(), uni), end; it != end; ++it)
    {
        Param p;
        p.name = (*it)[2].str();
        std::string t = (*it)[1].str();
        p.type = t == "int"? Param::Type::Int : (t == "uint"? Param::Type::UInt : Param::Type::Float);
        params.push_back(p);
        block += " " + t + " " + p.name + ";";
        if(first == std::string::npos) first = out.size() + (size_t)((*it)[0].first - from);
        out.append(from, (*it)[0].first);
        from = (*it)[0].second;
    }
    out.append(from, s.cend());
    if(!params.empty())
    {
        out.insert(first, "layout(std140, set = 0, binding = " + std::to_string(binding) + ") uniform Params {" + block + " };");
    }
    return out;
}

class WebGPUDevice : public Device
{
    struct KernelData
    {
        std::string label;
        WGPUComputePipeline pipeline = nullptr;
        WGPUBindGroupLayout layout = nullptr;
        std::vector<wgpu_detail::Binding> storage;
        std::vector<Param> params;
        std::unordered_map<std::string, size_t> index;
        std::vector<uint32_t> values;          // the parameters as 32-bit words
        int params_binding = -1;
        WGPUBuffer uniform = nullptr;
        bool dirty = true;
    };
    struct BufferData
    {
        WGPUBuffer buffer = nullptr;
        size_t bytes = 0;
    };

    WGPUInstance m_Instance = nullptr;
    WGPUAdapter m_Adapter = nullptr;
    WGPUDevice m_Device = nullptr;
    WGPUQueue m_Queue = nullptr;
    Info m_Info;
    WGPULimits m_Limits = WGPU_LIMITS_INIT;
    std::map<Buffer, BufferData> m_Buffers;
    std::map<Kernel, KernelData> m_Kernels;
    std::map<std::pair<Kernel, std::vector<Buffer>>, WGPUBindGroup> m_Groups;
    std::vector<Buffer> m_Slots;
    uint32_t m_Next = 1;
    std::string m_Error;
    WGPUBuffer m_Dummy = nullptr;
    bool m_HasF64 = false;

    static void OnError(WGPUDevice const *, WGPUErrorType type, WGPUStringView msg, void * self, void *)
    {
        WebGPUDevice * d = static_cast<WebGPUDevice *>(self);
        if(d->m_Error.empty()) d->m_Error = (type == WGPUErrorType_OutOfMemory? "The GPU has not enough memory: " : "WebGPU: ") + wgpu_detail::Text(msg);
    }

    // waits for the callbacks of the work given so far
    void Wait(bool * done)
    {
        for(int i = 0; i < 100000 && (done == nullptr || !*done); i++)
        {
#if FH_WGPU_NATIVE
            wgpuDevicePoll(m_Device, true, nullptr);
#else
            wgpuInstanceProcessEvents(m_Instance);
#endif
            if(done == nullptr) break;
        }
    }

    WGPUBuffer Raw(size_t bytes, WGPUBufferUsage usage)
    {
        WGPUBufferDescriptor bd = WGPU_BUFFER_DESCRIPTOR_INIT;
        bd.size = (bytes + 3) & ~(size_t)(3);
        bd.usage = usage;
        return wgpuDeviceCreateBuffer(m_Device, &bd);
    }

    void Submit(WGPUCommandEncoder enc)
    {
        WGPUCommandBuffer cb = wgpuCommandEncoderFinish(enc, nullptr);
        wgpuQueueSubmit(m_Queue, 1, &cb);
        wgpuCommandBufferRelease(cb);
        wgpuCommandEncoderRelease(enc);
    }

    // waits for an error scope (pushed before) and gives its message
    std::string PopScope()
    {
        struct R { bool done = false; std::string msg; } r;
        WGPUPopErrorScopeCallbackInfo ci = WGPU_POP_ERROR_SCOPE_CALLBACK_INFO_INIT;
        ci.mode = WGPUCallbackMode_AllowProcessEvents;
        ci.callback = [](WGPUPopErrorScopeStatus, WGPUErrorType type, WGPUStringView msg, void * u, void *)
        {
            R * r = static_cast<R *>(u);
            if(type != WGPUErrorType_NoError) r->msg = wgpu_detail::Text(msg);
            r->done = true;
        };
        ci.userdata1 = &r;
        wgpuDevicePopErrorScope(m_Device, ci);
        Wait(&r.done);
        return r.msg;
    }

    void DropGroups(std::function<bool(const std::pair<Kernel, std::vector<Buffer>> &)> which)
    {
        for(auto it = m_Groups.begin(); it != m_Groups.end();)
        {
            if(which(it->first)) { wgpuBindGroupRelease(it->second); it = m_Groups.erase(it); }
            else ++it;
        }
    }

    WGPUBindGroup Group(Kernel k, KernelData & kd)
    {
        std::vector<Buffer> use;
        for(const auto & b : kd.storage) use.push_back(b.slot < (int)(m_Slots.size())? m_Slots[(size_t)(b.slot)] : 0);
        auto key = std::make_pair(k, use);
        auto it = m_Groups.find(key);
        if(it != m_Groups.end()) return it->second;
        std::vector<WGPUBindGroupEntry> e;
        for(size_t i = 0; i < kd.storage.size(); i++)
        {
            WGPUBindGroupEntry x = WGPU_BIND_GROUP_ENTRY_INIT;
            x.binding = (uint32_t)(kd.storage[i].slot);
            auto b = m_Buffers.find(use[i]);
            //(a slot without a buffer: a small one of zeros, a kernel may declare buffers it does not use)
            x.buffer = b != m_Buffers.end()? b->second.buffer : m_Dummy;
            x.size = WGPU_WHOLE_SIZE;
            e.push_back(x);
        }
        if(kd.uniform != nullptr)
        {
            WGPUBindGroupEntry x = WGPU_BIND_GROUP_ENTRY_INIT;
            x.binding = (uint32_t)(kd.params_binding);
            x.buffer = kd.uniform;
            x.size = WGPU_WHOLE_SIZE;
            e.push_back(x);
        }
        WGPUBindGroupDescriptor gd = WGPU_BIND_GROUP_DESCRIPTOR_INIT;
        gd.layout = kd.layout;
        gd.entryCount = e.size();
        gd.entries = e.data();
        WGPUBindGroup g = wgpuDeviceCreateBindGroup(m_Device, &gd);
        m_Groups[key] = g;
        return g;
    }

    void Prepare(KernelData & kd)
    {
        if(kd.uniform != nullptr && kd.dirty)
        {
            wgpuQueueWriteBuffer(m_Queue, kd.uniform, 0, kd.values.data(), kd.values.size() * 4);
            kd.dirty = false;
        }
    }

    template<class T> void Set(Kernel k, const char * name, T v)
    {
        auto it = m_Kernels.find(k);
        if(it == m_Kernels.end()) return;
        auto p = it->second.index.find(name);
        if(p == it->second.index.end()) return;
        uint32_t w;
        std::memcpy(&w, &v, 4);
        if(it->second.values[p->second] != w) { it->second.values[p->second] = w; it->second.dirty = true; }
    }

public:
    bool Open(std::string & err)
    {
        WGPUInstanceDescriptor id = WGPU_INSTANCE_DESCRIPTOR_INIT;
        m_Instance = wgpuCreateInstance(&id);
        if(m_Instance == nullptr) { err = "No WebGPU"; return false; }
        struct A { bool done = false; WGPUAdapter a = nullptr; std::string msg; } ra;
        WGPURequestAdapterOptions ao = WGPU_REQUEST_ADAPTER_OPTIONS_INIT;
        ao.powerPreference = WGPUPowerPreference_HighPerformance;
        WGPURequestAdapterCallbackInfo ac = WGPU_REQUEST_ADAPTER_CALLBACK_INFO_INIT;
        ac.mode = WGPUCallbackMode_AllowProcessEvents;
        ac.callback = [](WGPURequestAdapterStatus st, WGPUAdapter a, WGPUStringView msg, void * u, void *)
        {
            A * r = static_cast<A *>(u);
            if(st == WGPURequestAdapterStatus_Success) r->a = a; else r->msg = wgpu_detail::Text(msg);
            r->done = true;
        };
        ac.userdata1 = &ra;
        wgpuInstanceRequestAdapter(m_Instance, &ao, ac);
        for(int i = 0; i < 10000 && !ra.done; i++) wgpuInstanceProcessEvents(m_Instance);
        if(ra.a == nullptr) { err = "No WebGPU adapter" + (ra.msg.empty()? std::string() : ": " + ra.msg); return false; }
        m_Adapter = ra.a;

        WGPUAdapterInfo ai = WGPU_ADAPTER_INFO_INIT;
        wgpuAdapterGetInfo(m_Adapter, &ai);
        m_Info.device = wgpu_detail::Text(ai.device);
        static const char * backends[] = {"", "", "WebGPU", "Direct3D 11", "Direct3D 12", "Metal", "Vulkan", "OpenGL", "OpenGL ES"};
        int bt = (int)(ai.backendType);
        m_Info.api = std::string("WebGPU") + (bt > 2 && bt < 9? std::string(" (") + backends[bt] + ")" : std::string());
        wgpuAdapterInfoFreeMembers(ai);
        wgpuAdapterGetLimits(m_Adapter, &m_Limits);

        std::vector<WGPUFeatureName> features;
#if FH_WGPU_NATIVE
        if(wgpuAdapterHasFeature(m_Adapter, (WGPUFeatureName)(WGPUNativeFeature_ShaderF64)))
        {
            features.push_back((WGPUFeatureName)(WGPUNativeFeature_ShaderF64));
            m_HasF64 = true;
        }
#endif
        struct D { bool done = false; WGPUDevice d = nullptr; std::string msg; } rd;
        WGPUDeviceDescriptor dd = WGPU_DEVICE_DESCRIPTOR_INIT;
        dd.requiredLimits = &m_Limits;          // (all the adapter has: large maps need large buffers)
        dd.requiredFeatureCount = features.size();
        dd.requiredFeatures = features.data();
        dd.uncapturedErrorCallbackInfo.callback = &WebGPUDevice::OnError;
        dd.uncapturedErrorCallbackInfo.userdata1 = this;
        WGPURequestDeviceCallbackInfo dc = WGPU_REQUEST_DEVICE_CALLBACK_INFO_INIT;
        dc.mode = WGPUCallbackMode_AllowProcessEvents;
        dc.callback = [](WGPURequestDeviceStatus st, WGPUDevice d, WGPUStringView msg, void * u, void *)
        {
            D * r = static_cast<D *>(u);
            if(st == WGPURequestDeviceStatus_Success) r->d = d; else r->msg = wgpu_detail::Text(msg);
            r->done = true;
        };
        dc.userdata1 = &rd;
        wgpuAdapterRequestDevice(m_Adapter, &dd, dc);
        for(int i = 0; i < 10000 && !rd.done; i++) wgpuInstanceProcessEvents(m_Instance);
        if(rd.d == nullptr) { err = "No WebGPU device" + (rd.msg.empty()? std::string() : ": " + rd.msg); return false; }
        m_Device = rd.d;
        m_Queue = wgpuDeviceGetQueue(m_Device);
        m_Info.max_buffer_bytes = (size_t)(std::min<uint64_t>(m_Limits.maxStorageBufferBindingSize, m_Limits.maxBufferSize));
        m_Info.max_buffers = (int)(m_Limits.maxStorageBuffersPerShaderStage);
        m_Info.f64 = m_HasF64;
        m_Dummy = Raw(16, WGPUBufferUsage_Storage);
        return true;
    }

    ~WebGPUDevice() override
    {
        for(auto & g : m_Groups) wgpuBindGroupRelease(g.second);
        for(auto & k : m_Kernels) { if(k.second.uniform) wgpuBufferRelease(k.second.uniform); wgpuComputePipelineRelease(k.second.pipeline); wgpuBindGroupLayoutRelease(k.second.layout); }
        for(auto & b : m_Buffers) wgpuBufferRelease(b.second.buffer);
        if(m_Dummy) wgpuBufferRelease(m_Dummy);
        if(m_Queue) wgpuQueueRelease(m_Queue);
        if(m_Device) wgpuDeviceRelease(m_Device);
        if(m_Adapter) wgpuAdapterRelease(m_Adapter);
        if(m_Instance) wgpuInstanceRelease(m_Instance);
    }

    Api GetApi() const override { return Api::WebGPU; }
    const Info & GetInfo() const override { return m_Info; }

    Buffer CreateBuffer(size_t bytes, const void * data) override
    {
        bytes = std::max<size_t>(bytes, 16);
        WGPUBuffer b = Raw(bytes, WGPUBufferUsage_Storage | WGPUBufferUsage_CopySrc | WGPUBufferUsage_CopyDst | WGPUBufferUsage_Indirect);
        if(b == nullptr) return 0;
        Buffer id = m_Next++;
        m_Buffers[id] = BufferData{b, (bytes + 3) & ~(size_t)(3)};
        if(data != nullptr) Write(id, 0, bytes, data);    // (new buffers are zeros in WebGPU)
        return id;
    }
    void DestroyBuffer(Buffer b) override
    {
        auto it = m_Buffers.find(b);
        if(it == m_Buffers.end()) return;
        DropGroups([b](const std::pair<Kernel, std::vector<Buffer>> & k){ return std::find(k.second.begin(), k.second.end(), b) != k.second.end(); });
        wgpuBufferRelease(it->second.buffer);
        m_Buffers.erase(it);
    }
    void Write(Buffer b, size_t offset, size_t bytes, const void * data) override
    {
        auto it = m_Buffers.find(b);
        if(it == m_Buffers.end() || bytes == 0) return;
        //(WebGPU writes multiples of 4 bytes at multiples of 4)
        if((offset % 4) == 0 && (bytes % 4) == 0)
        {
            wgpuQueueWriteBuffer(m_Queue, it->second.buffer, offset, data, bytes);
            return;
        }
        size_t a = offset & ~(size_t)(3), e = std::min(it->second.bytes, (offset + bytes + 3) & ~(size_t)(3));
        std::vector<uint8_t> tmp(e - a);
        Read(b, a, tmp.size(), tmp.data());
        std::memcpy(tmp.data() + (offset - a), data, bytes);
        wgpuQueueWriteBuffer(m_Queue, it->second.buffer, a, tmp.data(), tmp.size());
    }
    void Read(Buffer b, size_t offset, size_t bytes, void * out) override
    {
        auto it = m_Buffers.find(b);
        if(it == m_Buffers.end() || bytes == 0) return;
        size_t a = offset & ~(size_t)(3), e = std::min(it->second.bytes, (offset + bytes + 3) & ~(size_t)(3));
        size_t n = e - a;
        WGPUBuffer st = Raw(n, WGPUBufferUsage_MapRead | WGPUBufferUsage_CopyDst);
        WGPUCommandEncoder enc = wgpuDeviceCreateCommandEncoder(m_Device, nullptr);
        wgpuCommandEncoderCopyBufferToBuffer(enc, it->second.buffer, a, st, 0, n);
        Submit(enc);
        struct M { bool done = false; bool ok = false; } m;
        WGPUBufferMapCallbackInfo mc = WGPU_BUFFER_MAP_CALLBACK_INFO_INIT;
        mc.mode = WGPUCallbackMode_AllowProcessEvents;
        mc.callback = [](WGPUMapAsyncStatus s, WGPUStringView, void * u, void *) { M * r = static_cast<M *>(u); r->ok = s == WGPUMapAsyncStatus_Success; r->done = true; };
        mc.userdata1 = &m;
        wgpuBufferMapAsync(st, WGPUMapMode_Read, 0, n, mc);
        Wait(&m.done);
        if(m.ok)
        {
            const uint8_t * p = static_cast<const uint8_t *>(wgpuBufferGetConstMappedRange(st, 0, n));
            if(p != nullptr) std::memcpy(out, p + (offset - a), bytes);
            wgpuBufferUnmap(st);
        }else if(m_Error.empty())
        {
            m_Error = "WebGPU: a buffer could not be read back";
        }
        wgpuBufferRelease(st);
    }
    void Clear(Buffer b) override
    {
        auto it = m_Buffers.find(b);
        if(it == m_Buffers.end()) return;
        WGPUCommandEncoder enc = wgpuDeviceCreateCommandEncoder(m_Device, nullptr);
        wgpuCommandEncoderClearBuffer(enc, it->second.buffer, 0, it->second.bytes);
        Submit(enc);
    }

    Kernel CreateKernel(const KernelSource & src, std::string & err) override
    {
        KernelData kd;
        kd.label = src.label;
        bool wgsl = !src.wgsl.empty();
        std::string code;
        if(wgsl)
        {
            code = src.wgsl;
            kd.params = src.params;
            //(the binding of the parameters: as given, else where the WGSL declares its var<uniform>)
            kd.params_binding = src.params_binding;
            std::smatch m;
            if(kd.params_binding < 0 && std::regex_search(code, m, std::regex(R"(@binding\(\s*(\d+)\s*\)\s*var\s*<\s*uniform\s*>)")))
            {
                kd.params_binding = std::stoi(m[1].str());
            }
            if(kd.params_binding < 0) kd.params_binding = src.ParamsBinding();
        }else
        {
#if FH_WGPU_NATIVE
            if(src.glsl.empty()) { err = "The kernel " + src.label + " has no source"; return 0; }
            kd.storage = wgpu_detail::StorageBindings(src.glsl, false);
            int pb = src.params_binding;
            if(pb < 0) { pb = 0; for(const auto & b : kd.storage) pb = std::max(pb, b.slot + 1); }
            code = GlslForWebGPU(src.glsl, pb, kd.params);
            kd.params_binding = pb;
#else
            err = "The kernel " + src.label + " has no WGSL";
            return 0;
#endif
        }
        if(wgsl) kd.storage = wgpu_detail::StorageBindings(code, true);
        if(src.needs_f64 && !m_HasF64) { err = "The GPU has no double precision in WebGPU shaders (" + src.label + ")"; return 0; }
        for(size_t i = 0; i < kd.params.size(); i++) kd.index[kd.params[i].name] = i;
        kd.values.assign(kd.params.size(), 0u);

        wgpuDevicePushErrorScope(m_Device, WGPUErrorFilter_Validation);
        WGPUShaderModuleDescriptor md = WGPU_SHADER_MODULE_DESCRIPTOR_INIT;
        md.label = wgpu_detail::Str(src.label);
        WGPUShaderSourceWGSL sw = WGPU_SHADER_SOURCE_WGSL_INIT;
#if FH_WGPU_NATIVE
        WGPUShaderSourceGLSL sg = {};
#endif
        if(wgsl)
        {
            sw.code = wgpu_detail::Str(code);
            md.nextInChain = &sw.chain;
        }
#if FH_WGPU_NATIVE
        else
        {
            sg.chain.sType = (WGPUSType)(WGPUSType_ShaderSourceGLSL);
            sg.stage = WGPUShaderStage_Compute;
            sg.code = wgpu_detail::Str(code);
            md.nextInChain = &sg.chain;
        }
#endif
        WGPUShaderModule mod = wgpuDeviceCreateShaderModule(m_Device, &md);
        //(a module that does not translate: an error here, before the pipeline; wgpu-native aborts the program when a
        // pipeline is made from an invalid module)
        {
            std::string merr = PopScope();
            if(!merr.empty() || mod == nullptr)
            {
                err = "WebGPU could not compile the kernel " + src.label + ": " + (merr.empty()? std::string("no module") : merr);
                if(mod) wgpuShaderModuleRelease(mod);
                if(kd.uniform) wgpuBufferRelease(kd.uniform);
                return 0;
            }
            wgpuDevicePushErrorScope(m_Device, WGPUErrorFilter_Validation);
        }

        //(the layout: the storage buffers as the source declares them, the parameters)
        std::vector<WGPUBindGroupLayoutEntry> le;
        for(const auto & b : kd.storage)
        {
            WGPUBindGroupLayoutEntry x = WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT;
            x.binding = (uint32_t)(b.slot);
            x.visibility = WGPUShaderStage_Compute;
            x.buffer.type = b.readonly? WGPUBufferBindingType_ReadOnlyStorage : WGPUBufferBindingType_Storage;
            le.push_back(x);
        }
        if(!kd.params.empty())
        {
            WGPUBindGroupLayoutEntry x = WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT;
            x.binding = (uint32_t)(kd.params_binding);
            x.visibility = WGPUShaderStage_Compute;
            x.buffer.type = WGPUBufferBindingType_Uniform;
            le.push_back(x);
            kd.uniform = Raw(std::max<size_t>(16, (kd.params.size() * 4 + 15) & ~(size_t)(15)), WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst);
        }
        WGPUBindGroupLayoutDescriptor ld = WGPU_BIND_GROUP_LAYOUT_DESCRIPTOR_INIT;
        ld.entryCount = le.size();
        ld.entries = le.data();
        kd.layout = wgpuDeviceCreateBindGroupLayout(m_Device, &ld);
        WGPUPipelineLayoutDescriptor pd = WGPU_PIPELINE_LAYOUT_DESCRIPTOR_INIT;
        pd.bindGroupLayoutCount = 1;
        pd.bindGroupLayouts = &kd.layout;
        WGPUPipelineLayout pl = wgpuDeviceCreatePipelineLayout(m_Device, &pd);
        WGPUComputePipelineDescriptor cd = WGPU_COMPUTE_PIPELINE_DESCRIPTOR_INIT;
        cd.label = wgpu_detail::Str(src.label);
        cd.layout = pl;
        cd.compute.module = mod;
        cd.compute.entryPoint = wgpu_detail::Str("main");
        kd.pipeline = wgpuDeviceCreateComputePipeline(m_Device, &cd);
        wgpuPipelineLayoutRelease(pl);
        wgpuShaderModuleRelease(mod);
        std::string msg = PopScope();
        if(!msg.empty() || kd.pipeline == nullptr)
        {
            err = "WebGPU could not make the kernel " + src.label + ": " + (msg.empty()? std::string("no pipeline") : msg);
            if(kd.pipeline) wgpuComputePipelineRelease(kd.pipeline);
            if(kd.layout) wgpuBindGroupLayoutRelease(kd.layout);
            if(kd.uniform) wgpuBufferRelease(kd.uniform);
            return 0;
        }
        Kernel id = m_Next++;
        m_Kernels[id] = std::move(kd);
        return id;
    }
    void DestroyKernel(Kernel k) override
    {
        auto it = m_Kernels.find(k);
        if(it == m_Kernels.end()) return;
        DropGroups([k](const std::pair<Kernel, std::vector<Buffer>> & x){ return x.first == k; });
        if(it->second.uniform) wgpuBufferRelease(it->second.uniform);
        wgpuComputePipelineRelease(it->second.pipeline);
        wgpuBindGroupLayoutRelease(it->second.layout);
        m_Kernels.erase(it);
    }
    void SetInt(Kernel k, const char * name, int32_t v) override { Set(k, name, v); }
    void SetUInt(Kernel k, const char * name, uint32_t v) override { Set(k, name, v); }
    void SetFloat(Kernel k, const char * name, float v) override { Set(k, name, v); }

    void Bind(int slot, Buffer b) override
    {
        if(slot < 0) return;
        if((size_t)(slot) >= m_Slots.size()) m_Slots.resize((size_t)(slot) + 1, 0);
        m_Slots[(size_t)(slot)] = b;
    }
    void Dispatch(Kernel k, uint32_t gx, uint32_t gy, uint32_t gz) override
    {
        auto it = m_Kernels.find(k);
        if(it == m_Kernels.end() || gx == 0 || gy == 0 || gz == 0) return;
        Prepare(it->second);
        WGPUBindGroup g = Group(k, it->second);
        WGPUCommandEncoder enc = wgpuDeviceCreateCommandEncoder(m_Device, nullptr);
        WGPUComputePassEncoder pass = wgpuCommandEncoderBeginComputePass(enc, nullptr);
        wgpuComputePassEncoderSetPipeline(pass, it->second.pipeline);
        wgpuComputePassEncoderSetBindGroup(pass, 0, g, 0, nullptr);
        wgpuComputePassEncoderDispatchWorkgroups(pass, gx, gy, gz);
        wgpuComputePassEncoderEnd(pass);
        wgpuComputePassEncoderRelease(pass);
        Submit(enc);
    }
    void DispatchIndirect(Kernel k, Buffer args, size_t offset) override
    {
        auto it = m_Kernels.find(k);
        auto ab = m_Buffers.find(args);
        if(it == m_Kernels.end() || ab == m_Buffers.end()) return;
        Prepare(it->second);
        WGPUBindGroup g = Group(k, it->second);
        WGPUCommandEncoder enc = wgpuDeviceCreateCommandEncoder(m_Device, nullptr);
        WGPUComputePassEncoder pass = wgpuCommandEncoderBeginComputePass(enc, nullptr);
        wgpuComputePassEncoderSetPipeline(pass, it->second.pipeline);
        wgpuComputePassEncoderSetBindGroup(pass, 0, g, 0, nullptr);
        wgpuComputePassEncoderDispatchWorkgroupsIndirect(pass, ab->second.buffer, offset);
        wgpuComputePassEncoderEnd(pass);
        wgpuComputePassEncoderRelease(pass);
        Submit(enc);
    }
    void Barrier() override {}
    void Flush() override {}
    void Finish() override { Wait(nullptr); }
    bool TakeError(std::string & err) override
    {
        if(m_Error.empty()) return false;
        err = m_Error;
        m_Error.clear();
        return true;
    }
};

inline std::unique_ptr<Device> MakeWebGPUDevice(std::string & err)
{
    std::unique_ptr<WebGPUDevice> d(new WebGPUDevice());
    if(!d->Open(err)) return nullptr;
    return d;
}

} // namespace fhcompute

#endif // FH_HAS_WEBGPU
#endif // FHCOMPUTE_WEBGPU_H
