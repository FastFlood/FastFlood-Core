#include <gtest/gtest.h>
#include <memory>
#include "map/map.h"
#include "algorithms/rasteralgorithms/ldd.h"
#include "model/fullflood/fullflood.h"
#include "model/fullflood/regularflood.h"
#include "algorithms/rasteralgorithms/rasterflow.h"
#include "test_helpers.h"
#ifdef _OPENMP
#include <omp.h>
#endif

// the script function FlowDynamic: a run of many steps gives the same with one thread and with more (a thread that is late
// must not take the time step that another one has already reset)
TEST(RasterFlowSuite, DynamicWaveDoesNotDependOnTheThreads)
{
    const int n = 61;
    auto map = [&](double v)
    {
        std::unique_ptr<GeoMapf> m(new GeoMapf(MaskedRaster<float>(n,n,0.0,0.0,2.0,-2.0),FHTestWKT(),""));
        for(int r = 0; r < n; r++) for(int c = 0; c < n; c++) m->data[r][c] = (float)(v);
        return m;
    };
    auto run = [&]()
    {
        auto dem = map(0), man = map(0.05), h = map(1), vx = map(3), vy = map(0);
        for(int r = 0; r < n; r++) for(int c = 0; c < n; c++) dem->data[r][c] = 100.0f - 0.2f * c;
        std::vector<GeoMapf *> out = DynamicWave(dem.get(),man.get(),h.get(),vx.get(),vy.get(),1.0f,0.1f,0.0f);
        const float v = out[1]->data[n / 2][n / 2];
        for(GeoMapf * m : out) delete m;
        return v;
    };
#ifdef _OPENMP
    const int threads = omp_get_max_threads();
    omp_set_num_threads(1);
    const float one = run();
    omp_set_num_threads(4);
    for(int k = 0; k < 5; k++) EXPECT_FLOAT_EQ(run(),one);
    omp_set_num_threads(threads);
#else
    EXPECT_GT(run(),3.0f);
#endif
}
