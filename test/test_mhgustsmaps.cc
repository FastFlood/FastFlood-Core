// EXPERIMENTAL: the gust mode on maps (experimental/multihazard/mhgustsmaps.h): a box of the LES over the real lidar of
// the island, driven by the RANS field: gusts everywhere in the box, above the mean wind, and the mean wind faster on the
// ridges than in the valleys, as the RANS field has it.

#include <gtest/gtest.h>
#include "test_helpers.h"
#include "experimental/multihazard/mhgustsmaps.h"

using namespace fhexp::multihazard;

TEST(ExperimentalGustsSuite, GustsOverTheIsland)
{
    FHTestInit();
    std::unique_ptr<GeoMapf> island(readRaster((std::filesystem::path(FH_TEST_DATA_DIR) / "examples" / "data" / "island_dem.tif").string()));
    ASSERT_TRUE(island);
    int n = 75, r0 = 180, c0 = 100;
    std::unique_ptr<GeoMapf> dem(FHTestValley(n,n,20.0));
    for(int r = 0; r < n; r++) for(int c = 0; c < n; c++) dem->data[r][c] = island->data[r0 + r][c0 + c];
    GustMapInputs in;
    in.dem = dem.get();
    in.speed = 15.0; in.direction = 270.0;
    in.length = 1300.0; in.width = 900.0;
    in.top = 150.0;
    in.lbm.dl = 25.0; in.lbm.spinup = 90.0; in.lbm.sample = 150.0;
    GustMapResults r = RunGustsOnMaps(in);
    ASSERT_TRUE(r.error.empty()) << r.error;
    std::cout << r.log;
    int n_in = 0, above = 0;
    std::vector<std::pair<float,float>> zm;
    for(int rr = 0; rr < n; rr++) for(int cc = 0; cc < n; cc++)
    {
        float m = r.mean->data[rr][cc], g = r.gust->data[rr][cc];
        if(pcr::isMV(m)) continue;
        n_in++;
        if(g > m) above++;
        zm.push_back({dem->data[rr][cc],m});
    }
    ASSERT_GT(n_in,1000);
    EXPECT_GT(above,0.95 * n_in);
    std::sort(zm.begin(),zm.end());
    double lo = 0, hi = 0; size_t q = zm.size() / 10;
    for(size_t k = 0; k < q; k++) { lo += zm[k].second; hi += zm[zm.size() - 1 - k].second; }
    std::cout << "mean wind: high tenth " << hi / q << " m/s, low tenth " << lo / q << " m/s" << std::endl;
    EXPECT_GT(hi,1.1 * lo);
}
