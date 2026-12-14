// the RANS wind solver on the GPU (model/fastwind/rans/fwrans_gpu.h) gives what the CPU gives: the same iteration in
// single precision. Skipped without a GPU (as the other compute tests; on Linux CI Mesa's llvmpipe under Xvfb is one).

#include <gtest/gtest.h>
#include <chrono>
#include "test_helpers.h"
#include "visualization/fhkernel.h"
#include "model/fastwind/rans/fwrans_gpu.h"

namespace
{
// a hill of 80 m in a 60 by 60 grid of 20 m columns, with a block of buildings downwind of it
void MakeHill(fwrans::RansSolver & s, bool buildings, int iterations)
{
    int n = 40;
    std::vector<double> t((size_t)(n) * n), b((size_t)(n) * n,0.0);
    for(int j = 0; j < n; j++) for(int i = 0; i < n; i++)
    {
        double x = (i - 15) * 20.0, y = (j - 20) * 20.0;
        t[(size_t)(j) * n + i] = 60.0 * std::exp(-(x * x + y * y) / (2.0 * 120.0 * 120.0));
        if(buildings && i >= 26 && i < 29 && j >= 18 && j < 23) b[(size_t)(j) * n + i] = 15.0;
    }
    fwrans::RansParams p;
    p.max_iterations = iterations;
    p.direction = 250.0;
    s.Setup(n,n,20.0,20.0,t,buildings? b : std::vector<double>(),{},p);
}

double MaxDiff(const std::vector<double> & a, const std::vector<double> & b)
{
    double m = 0;
    for(size_t q = 0; q < a.size(); q++) m = std::max(m,std::fabs(a[q] - b[q]));
    return m;
}
}

TEST(RansGpuSuite, SameStepsAsTheCpu)
{
    if(FHKernelDevice().rfind("GPU",0) != 0) GTEST_SKIP() << "no GPU: " << FHKernelDevice();
    for(bool buildings : {false,true})
    {
        //a few iterations: the GPU follows the CPU step for step (single precision)
        fwrans::RansSolver c, g;
        MakeHill(c,buildings,40); MakeHill(g,buildings,40);
        c.P.tolerance = g.P.tolerance = 0.0;
        c.Solve();
        std::string err;
        fwrans::RansGpu rg;
        rg.check_every = 1000;
        bool ok = FHWithGpu([&](fhcompute::Device & d, std::string & e) { return rg.Solve(g,d,nullptr,e); },err);
        ASSERT_TRUE(ok) << err;
        EXPECT_EQ(g.iterations,c.iterations);
        EXPECT_LT(MaxDiff(g.u,c.u),1e-3 * 10.0) << "buildings " << buildings;
        EXPECT_LT(MaxDiff(g.v,c.v),1e-3 * 10.0);
        EXPECT_LT(MaxDiff(g.w,c.w),1e-3 * 10.0);
        EXPECT_LT(MaxDiff(g.k,c.k),1e-3 * std::max(1.0,*std::max_element(c.k.begin(),c.k.end())));
        double pm = 1.0;
        for(double x : c.p) pm = std::max(pm,std::fabs(x));
        EXPECT_LT(MaxDiff(g.p,c.p),2e-3 * pm);
    }
}

TEST(RansGpuSuite, ConvergesToTheCpuSolution)
{
    if(FHKernelDevice().rfind("GPU",0) != 0) GTEST_SKIP() << "no GPU: " << FHKernelDevice();
    fwrans::RansSolver c, g;
    MakeHill(c,true,3000); MakeHill(g,true,3000);
    auto t0 = std::chrono::steady_clock::now();
    bool cc = c.Solve();
    double tc = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    std::string err;
    fwrans::RansGpu rg;
    bool gc = false;
    t0 = std::chrono::steady_clock::now();
    bool ok = FHWithGpu([&](fhcompute::Device & d, std::string & e) { return rg.Solve(g,d,nullptr,e,&gc); },err);
    double tg = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    ASSERT_TRUE(ok) << err;
    std::cout << "CPU " << tc << " s (" << c.iterations << " iterations), GPU (" << rg.device_name << ") " << tg << " s (" << g.iterations << ")" << std::endl;
    // the same state after the same iterations, converged or not: the same verdict, about the same divergence
    EXPECT_EQ(gc,cc);
    EXPECT_NEAR(g.MaxDivergence(),c.MaxDivergence(),0.3 * c.MaxDivergence() + 0.01);
    //the wind at 10 m: the same field within a few percent of the speed
    std::vector<double> cx, cy, cz, gx, gy, gz;
    c.At(10.0,cx,cy,cz); g.At(10.0,gx,gy,gz);
    double m = 0;
    for(size_t q = 0; q < cx.size(); q++) m = std::max(m,std::hypot(gx[q] - cx[q],gy[q] - cy[q]));
    EXPECT_LT(m,0.5) << "the largest difference of the wind at 10 m, m/s";
}
