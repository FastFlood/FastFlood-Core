// (MinGW in strict C++ mode has no M_PI in <cmath>)
#include <cmath>
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
// the multiphase solver on the GPU (model/multiphase/mpsolver_gpu.h) gives what the CPU gives: a lake at rest stays at
// rest, a debris flow with entrainment and an inflow follows the CPU step for step, and a debris flow on the real lidar
// of the island runs out as far, with the same volume. Skipped without a GPU (Mesa's llvmpipe under Xvfb is one).

#include <gtest/gtest.h>
#include <chrono>
#include <sstream>
#include "test_helpers.h"
#include "visualization/fhkernel.h"
#include "model/multiphase/mpmaps.h"

namespace
{
bool HaveGpu() { return FHKernelDevice().rfind("GPU",0) == 0; }

// a slope of 25 degrees into a flat runout, a pile of debris at the top, a lake at the bottom, an erodible bed and an
// inflow of water
void Scene(mp::MPSolver & s, const char * material = "debris flow")
{
    int R = 40, C = 120;
    s.Init(R,C,5.0,5.0);
    mp::MPMaterial m;
    mp::MPMaterialByName(material,m);
    mp::MPApplyMaterial(m,s.p);
    if(m.name == "debris flow") s.p.entrainment = 0.002;
    else { s.p.erosion = 0.1; s.p.bed_r = m.r_rel; s.p.virtual_mass = true; s.p.voellmy_xi = 500.0; s.p.broken = 0.8; }
    for(int r = 0; r < R; r++) for(int c = 0; c < C; c++)
    {
        size_t i = s.Id(r,c);
        double x = c * 5.0;
        s.z[i] = x < 300.0? (300.0 - x) * std::tan(25.0 * M_PI / 180.0) : 0.0;
        s.z[i] += 0.3 * std::sin(0.7 * r) * std::cos(0.3 * c);
        s.erodible[i] = x > 60.0 && x < 280.0? 1.0 : 0.0;
    }
    for(int r = 15; r < 25; r++) for(int c = 4; c < 12; c++) s.SetMaterial(r,c,3.0,m.alpha,m.r_rel);
    for(int r = 0; r < R; r++) for(int c = 90; c < C; c++) s.SetMaterial(r,c,std::max(0.0,1.5 - s.z[s.Id(r,c)]),0.0);
    mp::MPInflow f;
    f.r = 5; f.c = 30; f.t = {0.0,10.0,20.0}; f.q = {0.0,20.0,0.0}; f.alpha = 0.0;
    s.inflows.push_back(f);
}
}

TEST(MultiphaseGpuSuite, LakeAtRestStaysAtRest)
{
    if(!HaveGpu()) GTEST_SKIP() << "no GPU: " << FHKernelDevice();
    mp::MPSolver s;
    s.Init(30,30,10.0,10.0);
    s.p.open_boundaries = false;
    for(int r = 0; r < 30; r++) for(int c = 0; c < 30; c++)
    {
        size_t i = s.Id(r,c);
        s.z[i] = 400.0 + 3.0 * std::sin(0.5 * r) * std::cos(0.4 * c);       // (a high bed: single precision is tried)
        s.SetMaterial(r,c,std::max(0.0,405.0 - s.z[i]),0.0);
    }
    double v0 = s.Volume();
    std::string err, run_err;
    bool ok = FHWithGpu([&](fhcompute::Device & d, std::string & e)
    {
        mp::MPGpu g;
        if(!g.Init(s,d,e)) return false;
        g.RunTo(120.0,nullptr,run_err);
        g.Download(s);
        return true;
    },err);
    ASSERT_TRUE(ok) << err;
    ASSERT_TRUE(run_err.empty()) << run_err;
    double vmax = 0;
    for(size_t i = 0; i < s.h.size(); i++) if(s.h[i] > 0.01) vmax = std::max(vmax,std::hypot(s.hu[i],s.hv[i]) / s.h[i]);
    EXPECT_LT(vmax,2e-3) << "the lake moves";
    EXPECT_NEAR(s.Volume(),v0,1e-5 * v0);
}

class MultiphaseGpuMaterials : public testing::TestWithParam<const char *> {};
INSTANTIATE_TEST_SUITE_P(MultiphaseGpuSuite,MultiphaseGpuMaterials,testing::Values("debris flow","mudflow"),[](const auto & t) { return std::string(t.param).substr(0,3); });

// a debris flow, and mud with everything that is off by default
TEST_P(MultiphaseGpuMaterials, FollowsTheCpu)
{
    if(!HaveGpu()) GTEST_SKIP() << "no GPU: " << FHKernelDevice();
    mp::MPSolver c, g;
    Scene(c,GetParam()); Scene(g,GetParam());
    c.RunTo(40.0);
    std::string err, run_err;
    bool ok = FHWithGpu([&](fhcompute::Device & d, std::string & e)
    {
        mp::MPGpu G;
        if(!G.Init(g,d,e)) return false;
        G.RunTo(40.0,nullptr,run_err);
        G.Download(g);
        return true;
    },err);
    ASSERT_TRUE(ok) << err;
    ASSERT_TRUE(run_err.empty()) << run_err;
    EXPECT_NEAR(g.time,c.time,1e-6);
    //the volumes: what is there, what came in (inflow and entrainment) and what left
    EXPECT_NEAR(g.volume_in,c.volume_in,0.01 * c.volume_in + 1.0);
    EXPECT_NEAR(g.Volume() + g.volume_out - g.volume_in,c.Volume() + c.volume_out - c.volume_in,1e-3 * c.Volume());
    EXPECT_NEAR(g.Solids(),c.Solids(),0.01 * c.Solids());
    //the fields. The GPU runs in single precision with the rounding of its own hardware (fused multiply-adds, its own
    //exp and pow), the CPU in double: the flow as a whole is the same, but a cell at a surge or at the edge of the
    //entrainment can be a step ahead or behind (on the CPU itself a change of 1e-5 m in the bed moves single cells by
    //centimetres). So: the depth and the peak depth close as a whole (the sum of the differences against the sum of
    //the depths), and no cell far off.
    double hmax = 0, dh = 0, dmax = 0, l1 = 0, l1max = 0, hsum = 0, hmsum = 0, solids = 0;
    size_t worst = 0;
    for(size_t i = 0; i < c.h.size(); i++)
    {
        hmax = std::max(hmax,c.h_max[i]);
        double d = std::fabs(g.h[i] - c.h[i]);
        if(d > dh) { dh = d; worst = i; }
        dmax = std::max(dmax,std::fabs(g.h_max[i] - c.h_max[i]));
        l1 += d; l1max += std::fabs(g.h_max[i] - c.h_max[i]);
        hsum += c.h[i]; hmsum += c.h_max[i];
        solids += std::fabs(g.a_peak[i] - c.a_peak[i]) * c.h_max[i];
    }
    std::ostringstream at;
    at << "GPU " << g.h[worst] << " m, CPU " << c.h[worst] << " m at row " << worst / c.nc << ", column " << worst % c.nc
       << "; the depth differs by " << l1 / hsum * 100.0 << " % as a whole, the peak depth by " << l1max / hmsum * 100.0
       << " %; " << g.steps << " / " << c.steps << " steps (" << FHKernelDevice() << ")";
    SCOPED_TRACE(at.str());
    EXPECT_LT(l1,0.01 * hsum) << "the depth differs as a whole";
    EXPECT_LT(l1max,0.01 * hmsum) << "the peak depth differs as a whole";
    EXPECT_LT(solids,0.01 * hmsum) << "the solid fraction at the peak differs as a whole";
    EXPECT_LT(dh,0.25 * hmax) << "the depth differs by " << dh << " m in one cell (peak " << hmax << " m)";
    EXPECT_LT(dmax,0.25 * hmax) << "the peak depth differs by " << dmax << " m in one cell";
    auto front = [](const mp::MPSolver & s) { int f = 0; for(int r = 0; r < s.nr; r++) for(int c = 0; c < s.nc; c++) if(s.h_max[s.Id(r,c)] > 0.05 && s.hs[s.Id(r,c)] + s.eroded[s.Id(r,c)] > 0.0) f = std::max(f,c); return f; };
    EXPECT_NEAR(front(g),front(c),2);
}

// a saturated pile on a steep slope with two frictions, which move with the material, into a sea with an open edge: the
// trough of the wave that leaves flows back in
TEST(MultiphaseGpuSuite, FrictionOfTheSourcesAndASeaAsOnTheCpu)
{
    if(!HaveGpu()) GTEST_SKIP() << "no GPU: " << FHKernelDevice();
    auto make = [](mp::MPSolver & s)
    {
        s.Init(60,120,2.0,2.0);
        s.p.use_mu_I = false; s.p.open_sea = true; s.still_level = 302.0;
        for(int r = 0; r < s.nr; r++) for(int c = 0; c < s.nc; c++)
        {
            const double x = c * s.dx;
            s.z[s.Id(r,c)] = 300.0 + (x < 140.0? 0.6 * (140.0 - x) : 0.0);
            const double d = std::hypot(x - 40.0,(r - 30) * s.dy);
            if(d < 16.0) s.SetMaterial(r,c,3.0 * (1.0 - d / 16.0),0.6,1.4);
            else if(s.z[s.Id(r,c)] < 302.0) s.SetMaterial(r,c,302.0 - s.z[s.Id(r,c)],0.0);
        }
        for(int r = 0; r < s.nr; r++) for(int c = 0; c < s.nc; c++) if(s.h[s.Id(r,c)] > 0.0) s.SetProperty(mp::MP_MU,r,c,r < 30? 0.25 : 0.5);
    };
    mp::MPSolver c, g;
    make(c); make(g);
    c.RunTo(40.0);
    std::string err, run_err;
    ASSERT_TRUE(FHWithGpu([&](fhcompute::Device & d, std::string & e)
    {
        mp::MPGpu G;
        if(!G.Init(g,d,e)) return false;
        G.RunTo(40.0,nullptr,run_err);
        G.Download(g);
        return true;
    },err)) << err;
    ASSERT_TRUE(run_err.empty()) << run_err;
    double l1 = 0, sum = 0, friction = 0, slip = 0, slip_sum = 0;
    for(size_t i = 0; i < c.h.size(); i++)
    {
        l1 += std::fabs(g.h[i] - c.h[i]); sum += c.h[i]; friction += std::fabs(g.carried[mp::MP_MU][i] - c.carried[mp::MP_MU][i]);
        slip += std::fabs(g.hdu[i] - c.hdu[i]); slip_sum += std::fabs(c.hdu[i]);
    }
    EXPECT_LT(l1,0.01 * sum);
    EXPECT_LT(friction,0.01 * sum * c.highest[mp::MP_MU]);
    EXPECT_LT(slip,0.05 * slip_sum + 1e-3);
    EXPECT_NEAR(g.Solids(),c.Solids(),1e-3 * c.Solids());
    EXPECT_NEAR(g.volume_out,c.volume_out,0.02 * std::fabs(c.volume_out) + 1.0);
}

TEST(MultiphaseGpuSuite, DebrisFlowOnTheIslandAsOnTheCpu)
{
    if(!HaveGpu()) GTEST_SKIP() << "no GPU: " << FHKernelDevice();
    FHTestInit();
    std::unique_ptr<GeoMapf> island(readRaster((std::filesystem::path(FH_TEST_DATA_DIR) / "examples" / "data" / "island_dem.tif").string()));
    ASSERT_TRUE(island);
    int n = 150, r0 = 180, c0 = 100;
    std::unique_ptr<GeoMapf> dem(FHTestValley(n,n,20.0));
    for(int r = 0; r < n; r++) for(int c = 0; c < n; c++) dem->data[r][c] = island->data[r0 + r][c0 + c];
    std::unique_ptr<GeoMapf> rel(dem->GetCopy0());
    int rc = 40, cc = 75; double hi = -1e30;
    for(int r = 20; r < 60; r++) for(int c = 55; c < 95; c++) if(dem->data[r][c] > hi) { hi = dem->data[r][c]; rc = r; cc = c; }
    for(int r = 0; r < n; r++) for(int c = 0; c < n; c++) rel->data[r][c] = std::hypot(r - rc,c - cc) <= 3.0? 3.0f : 0.0f;
    auto run = [&](bool gpu, double & sec)
    {
        mp::MPMapInputs in;
        in.dem = dem.get(); in.release = rel.get();
        mp::MPMaterial m; mp::MPMaterialByName("debris flow",m); mp::MPApplyMaterial(m,in.params);
        in.alpha = m.alpha; in.r_rel = m.r_rel;
        in.params.entrainment = 0.002; in.erodible_value = 1.0;
        in.duration = 120.0;
        if(gpu) { in.gpu = FHWithGpu; in.gpu_required = true; }
        auto t0 = std::chrono::steady_clock::now();
        mp::MPMapResults r = mp::MPRun(in);
        sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        return r;
    };
    double tc, tg;
    mp::MPMapResults c = run(false,tc), g = run(true,tg);
    ASSERT_TRUE(c.error.empty()) << c.error;
    ASSERT_TRUE(g.error.empty()) << g.error;
    EXPECT_EQ(g.device,"GPU");
    std::cout << "CPU " << tc << " s, GPU " << tg << " s; volume at the end " << c.volume_end << " / " << g.volume_end << " m3" << std::endl;
    EXPECT_NEAR(g.volume_end,c.volume_end,0.03 * c.volume_end);
    int ac = 0, ag = 0;
    for(int r = 0; r < n; r++) for(int cc2 = 0; cc2 < n; cc2++)
    {
        float a = c.h_max->data[r][cc2], b = g.h_max->data[r][cc2];
        if(!pcr::isMV(a) && a > 0.1f) ac++;
        if(!pcr::isMV(b) && b > 0.1f) ag++;
    }
    EXPECT_NEAR(ag,ac,0.1 * ac) << "the area reached: CPU " << ac << " cells, GPU " << ag;
}

#if FF_HAS_FULLFLOOD_GPU || FH_HAS_WEBGPU
#include "common/gpu/fhcompute_devices.h"
#include "model/fastwind/rans/fwrans_gpu.h"
// every kernel of the multiphase and the RANS solver compiles for every API there is here (OpenGL, and WebGPU through
// the translation of its GLSL by wgpu-native: macOS and the browser)
TEST(MultiphaseGpuSuite, KernelsCompileForEveryApi)
{
    int tried = 0;
    for(fhcompute::Api api : {fhcompute::Api::OpenGL,fhcompute::Api::WebGPU})
    {
        std::string err;
        std::unique_ptr<fhcompute::Device> d = fhcompute::MakeDevice(api,err);
        if(!d) { std::cout << fhcompute::ApiName(api) << ": none (" << err << ")" << std::endl; continue; }
        tried++;
        d->Begin();
        std::vector<fhcompute::KernelSource> all = mp::MPGpu::Sources();
        for(const fhcompute::KernelSource & s : fwrans::RansGpu::Sources()) all.push_back(s);
        for(const fhcompute::KernelSource & s : all)
        {
            std::string e;
            fhcompute::Kernel k = d->CreateKernel(s,e);
            EXPECT_NE(k,0u) << fhcompute::ApiName(api) << ": " << s.label << ": " << e;
            if(k) d->DestroyKernel(k);
        }
        d->End();
    }
    if(tried == 0) GTEST_SKIP() << "no GPU API";
}
#endif
