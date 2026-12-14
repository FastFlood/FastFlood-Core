// the RANS wind tool (SimulateWindRANS) on real terrain, the lidar of the steep island of the example data, and around
// buildings
#include <gtest/gtest.h>
#include <map>
#include <any>
#include <filesystem>
#include <algorithm>
#include "test_helpers.h"
#include "io/iogdal.h"
#include "visualization/fhwindrans.h"
#include "common/registry/toolregistry.h"

namespace
{
struct RansToolResult
{
    std::unique_ptr<ToolContext> ctx;
    bool ok = false;
    GeoMapf * Out(const std::string & name) const
    {
        for(const auto & o : ctx->Outputs()) if(o->Name() == name) return o->As<GeoMapf>();
        return nullptr;
    }
};

RansToolResult RunRans(std::map<std::string,std::any> args)
{
    static bool done = false;
    if(!done) { FHTestInit(); FHRegisterWindRansTools(); done = true; }
    RansToolResult r;
    r.ctx = std::make_unique<ToolContext>();
    r.ctx->add_to_catalog = false;
    const ToolInfo * t = GetToolRegistry().Find("SimulateWindRANS");
    EXPECT_TRUE(t != nullptr);
    if(t == nullptr) return r;
    for(auto & kv : args) r.ctx->args.Set(kv.first,kv.second);
    r.ok = t->Run(*r.ctx);
    return r;
}
}

// the wind over a block of the island (3 by 3 km of lidar at 20 m, solved at 60 m columns): faster on the ridges than in
// the valleys, from the west on the high ground, gusty where it is slow
TEST(WindRansMapsSuite, WindOverRealTerrain)
{
    FHTestInit();
    std::string f = (std::filesystem::path(FH_TEST_DATA_DIR) / "examples" / "data" / "island_dem.tif").string();
    std::unique_ptr<GeoMapf> island(readRaster(f));
    ASSERT_TRUE(island);
    // a block without the sea, inside the island
    const int r0 = 180, c0 = 100, n = 150;
    std::unique_ptr<GeoMapf> dem(FHTestValley(n,n,20.0));
    for(int r = 0; r < n; r++) for(int c = 0; c < n; c++) dem->data[r][c] = island->data[r0 + r][c0 + c];
    int mv = 0;
    for(int r = 0; r < n; r++) for(int c = 0; c < n; c++) if(pcr::isMV(dem->data[r][c])) mv++;
    ASSERT_EQ(mv,0) << "the block reaches the sea";
    RansToolResult r = RunRans({{"dem",dem.get()},{"speed",10.0},{"direction",270.0},{"coarsen",3.0},{"heights",std::string("10,50")},{"iterations",3000.0}});
    ASSERT_TRUE(r.ok) << r.ctx->error;
    GeoMapf * sp = r.Out("speed_10m"), * dir = r.Out("direction_10m"), * ti = r.Out("turbulence_10m"), * sp50 = r.Out("speed_50m"), * dir50 = r.Out("direction_50m");
    ASSERT_TRUE(sp && dir && ti && sp50 && dir50 && r.Out("gust_10m"));
    // the high and the low tenth of the block
    std::vector<float> z;
    for(int y = 0; y < n; y++) for(int x = 0; x < n; x++) z.push_back(dem->data[y][x]);
    std::sort(z.begin(),z.end());
    float lo = z[z.size() / 10], hi = z[z.size() * 9 / 10];
    double s_hi = 0, s_lo = 0, d_hi = 0, d50_hi = 0, t_hi = 0, t_lo = 0; int n_hi = 0, n_lo = 0;
    for(int y = 6; y < n - 6; y++) for(int x = 6; x < n - 6; x++)
    {
        float h = dem->data[y][x];
        if(h >= hi) { s_hi += sp->data[y][x]; d_hi += std::fabs(dir->data[y][x] - 270.0); d50_hi += std::fabs(dir50->data[y][x] - 270.0); t_hi += ti->data[y][x]; n_hi++; }
        if(h <= lo) { s_lo += sp->data[y][x]; t_lo += ti->data[y][x]; n_lo++; }
    }
    ASSERT_GT(n_hi,10); ASSERT_GT(n_lo,10);
    EXPECT_GT(s_hi / n_hi,1.2 * s_lo / n_lo) << "ridges " << s_hi / n_hi << " valleys " << s_lo / n_lo;
    // near the ground the ridges and gullies turn the wind; 50 m up it keeps more to the west
    EXPECT_LT(d50_hi / n_hi,d_hi / n_hi) << "turning at 10 m " << d_hi / n_hi << ", at 50 m " << d50_hi / n_hi;
    EXPECT_LT(d50_hi / n_hi,30.0);
    EXPECT_LT(d_hi / n_hi,45.0);
    EXPECT_GT(t_lo / n_lo,t_hi / n_hi);
    // higher up the wind is faster
    double m10 = 0, m50 = 0;
    for(int y = 0; y < n; y++) for(int x = 0; x < n; x++) { m10 += sp->data[y][x]; m50 += sp50->data[y][x]; }
    EXPECT_GT(m50,m10);
}

// buildings on flat ground: the lee of a block of buildings is calm, the street beside it is not
TEST(WindRansMapsSuite, WindAroundBuildings)
{
    const int n = 50;
    std::unique_ptr<GeoMapf> dem(FHTestValley(n,n,4.0)), b(FHTestValley(n,n,4.0));
    for(int r = 0; r < n; r++) for(int c = 0; c < n; c++) { dem->data[r][c] = 5.0f; b->data[r][c] = (r >= 20 && r < 30 && c >= 20 && c < 26)? 15.0f : 0.0f; }
    RansToolResult r = RunRans({{"dem",dem.get()},{"buildings",b.get()},{"speed",8.0},{"direction",270.0},{"z0",0.1},{"heights",std::string("4")},{"iterations",3000.0}});
    ASSERT_TRUE(r.ok) << r.ctx->error;
    GeoMapf * sp = r.Out("speed_4m");
    ASSERT_TRUE(sp);
    double lee = sp->data[25][30], street = sp->data[35][23], up = sp->data[25][5];
    EXPECT_LT(lee,0.5 * up) << "lee " << lee << " street " << street << " upstream " << up;
    EXPECT_GT(street,0.8 * up);
}
