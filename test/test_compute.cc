// Compute on the GPU (common/gpu/fhcompute.h): kernels of maps on the GPU give what the CPU gives, through whichever
// API the build and the computer have (OpenGL 4.3 or WebGPU; FH_COMPUTE=opengl|webgpu chooses). Skipped without a GPU.
// The GPU solver of the dynamic model is compared with tools/gpu/compare_solver.sh (a model run on both).

#include <gtest/gtest.h>
#include <cmath>
#include "test_helpers.h"
#include "visualization/fhkernel.h"
#if FH_HAS_WEBGPU
#include "common/gpu/fhcompute_webgpu.h"
#endif

namespace
{
GeoMapf * Ramp(int rows, int cols, float a, float b)
{
    std::vector<float> d((size_t)(rows) * cols);
    for(int r = 0; r < rows; r++)
        for(int c = 0; c < cols; c++)
            d[(size_t)(r) * cols + c] = a * (float)(r) - b * (float)(c) + 0.25f * (float)((r * 7 + c * 3) % 11);
    d[5] = std::numeric_limits<float>::quiet_NaN();
    return new GeoMapf(d.data(), rows, cols, 1000.0f, 2000.0f, 10.0f, -10.0f, "");
}

void Same(const GeoMapf * a, const GeoMapf * b, const std::string & what)
{
    ASSERT_EQ(a->nrRows(), b->nrRows());
    int differ = 0;
    std::string first;
    for(int r = 0; r < a->nrRows(); r++)
        for(int c = 0; c < a->nrCols(); c++)
        {
            float x = a->data[r][c], y = b->data[r][c];
            bool mx = pcr::isMV(x) || std::isnan(x), my = pcr::isMV(y) || std::isnan(y);
            if(mx != my || (!mx && std::fabs(x - y) > 2e-4f * std::max(1.0f, std::fabs(x))))
            {
                if(differ++ == 0) first = "row " + std::to_string(r) + " col " + std::to_string(c) + ": GPU " + std::to_string(x) + ", CPU " + std::to_string(y);
            }
        }
    EXPECT_EQ(differ, 0) << what << " (first: " << first << ")";
}
} // namespace

TEST(Compute, KernelsOfMapsMatchTheCpu)
{
    if(FHKernelDevice().rfind("GPU", 0) != 0) GTEST_SKIP() << "no GPU: " << FHKernelDevice();
    std::unique_ptr<GeoMapf> a(Ramp(70, 53, 0.5f, 0.3f)), b(Ramp(70, 53, -0.2f, 0.7f));
    const char * codes[] = {
        "out = a * 2 + b / 3 - (a > b ? 1 : 0)",
        "out = sqrt(abs(a)) + exp(-abs(b) / 10) + log10(abs(a) + 1) + atan2(a, b) + hypot(a, b)",
        "out = min(a, b) + max(a, b) + clamp(a, -1, 1) + round(b) + floor(a) + ceil(b) + sign(a) + a % 3",
        "out = ismv(a) + fill(a, -5) + if(a < 0 && b > 0 || !(a == b), x / 1000, y / 1000) + col + row + cellsize",
        "out = a[1,0] + a[-1,0] + a[0,1] + a[0,-1] - 4 * a",
        "h = max(h + 0.1 * (h[1,0] + h[-1,0] + h[0,1] + h[0,-1] - 4 * h), 0) + iter * 0",
    };
    for(const char * code : codes)
    {
        bool iter = std::string(code).rfind("h =", 0) == 0;
        std::vector<const GeoMapf *> maps = iter? std::vector<const GeoMapf *>{a.get()} : std::vector<const GeoMapf *>{a.get(), b.get()};
        std::vector<std::string> names = iter? std::vector<std::string>{"h"} : std::vector<std::string>{"a", "b"};
        std::map<std::string, std::string> og = {{"gpu", "on"}}, oc = {{"gpu", "off"}};
        if(iter) { og["iterations"] = "20"; oc["iterations"] = "20"; }
        FHKernelResult g = FHRunKernel(code, maps, names, og), c = FHRunKernel(code, maps, names, oc);
        ASSERT_TRUE(g.error.empty()) << code << ": " << g.error;
        ASSERT_TRUE(c.error.empty()) << code << ": " << c.error;
        EXPECT_EQ(g.device.rfind("GPU", 0), 0u) << code << ": ran on " << g.device;
        ASSERT_FALSE(g.maps.empty());
        Same(g.maps.back(), c.maps.back(), code);
        for(GeoMapf * m : g.maps) delete m;
        for(GeoMapf * m : c.maps) delete m;
    }
}

#if FH_HAS_WEBGPU
TEST(Compute, GlslForWebGPU)
{
    std::vector<fhcompute::Param> p;
    std::string g = fhcompute::GlslForWebGPU("#version 430\nlayout(std430, binding = 0) readonly buffer A { float a[]; };\n"
                                             "layout(std430, binding = 1) buffer B { float b[]; };\nuniform int u_n; uniform float u_f;\n"
                                             "void main() { }\n", 2, p);
    ASSERT_EQ(p.size(), 2u);
    EXPECT_EQ(p[0].name, "u_n");
    EXPECT_EQ(p[1].type, fhcompute::Param::Type::Float);
    EXPECT_NE(g.find("#version 450"), std::string::npos);
    EXPECT_NE(g.find("set = 0, binding = 2) uniform Params { int u_n; float u_f; };"), std::string::npos);
    EXPECT_EQ(g.find("uniform int u_n;"), std::string::npos);
    auto b = fhcompute::wgpu_detail::StorageBindings(g, false);
    ASSERT_EQ(b.size(), 2u);
    EXPECT_TRUE(b[0].readonly);
    EXPECT_FALSE(b[1].readonly);
    auto w = fhcompute::wgpu_detail::StorageBindings("@group(0) @binding(3)\nvar<storage, read_write> x: array<f32>;\n@group(0) @binding(1) var<storage> y: array<u32>;", true);
    ASSERT_EQ(w.size(), 2u);
    EXPECT_EQ(w[0].slot, 1);
    EXPECT_TRUE(w[0].readonly);
    EXPECT_FALSE(w[1].readonly);
}
#endif
