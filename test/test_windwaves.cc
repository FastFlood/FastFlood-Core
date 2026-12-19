#include <gtest/gtest.h>
#include "model/fastflood/windwaves.h"

// the waves of the wind for FastWave (model/fastflood/windwaves.h)

TEST(WindWavesSuite, GrowWithWindFetchAndDepth)
{
    // SPM 1984, deep water: 20 m/s over 100 km gives waves of about 4.6 m and 8.8 s
    ffwave::Waves deep = ffwave::WindWaves(20.0,100.0e3,0.0);
    EXPECT_NEAR(deep.height_m,4.57,0.05);
    EXPECT_NEAR(deep.period_s,8.82,0.05);
    // more wind, more fetch: higher; shallow water: lower
    EXPECT_GT(ffwave::WindWaves(30.0,100.0e3,0.0).height_m,deep.height_m);
    EXPECT_GT(ffwave::WindWaves(20.0,300.0e3,0.0).height_m,deep.height_m);
    EXPECT_LT(ffwave::WindWaves(20.0,100.0e3,5.0).height_m,deep.height_m);
    // very deep water is deep water
    EXPECT_NEAR(ffwave::WindWaves(20.0,100.0e3,5000.0).height_m,deep.height_m,0.15 * deep.height_m);
    // the fully developed sea is the limit
    EXPECT_NEAR(ffwave::WindWaves(20.0,1.0e9,0.0).height_m,ffwave::WindWaves(20.0,1.0e10,0.0).height_m,1e-9);
    // no wind or fetch: no waves
    EXPECT_EQ(ffwave::WindWaves(0.0,1.0e5,10.0).height_m,0.0);
    EXPECT_EQ(ffwave::WindWaves(20.0,0.0,10.0).height_m,0.0);
}

TEST(WindWavesSuite, BreakAndSetup)
{
    EXPECT_DOUBLE_EQ(ffwave::BreakingHeight(4.0,2.0),0.78 * 2.0);
    EXPECT_DOUBLE_EQ(ffwave::BreakingHeight(1.0,10.0),1.0);
    EXPECT_DOUBLE_EQ(ffwave::BreakingHeight(3.0,0.0),3.0);
    EXPECT_NEAR(ffwave::WaveSetup(2.0),0.38,1e-12);
}

// a sea of 100 x 100 cells of 1 km, 20 m deep, with land in the west half of the bottom rows
TEST(WindWavesSuite, FetchOverTheSea)
{
    ffwave::DepthGrid g;
    g.nr = 100; g.nc = 100; g.cell_m = 1000.0;
    g.depth.assign(10000,20.0f);
    for(int r = 80; r < 100; r++) for(int c = 0; c < 50; c++) g.depth[(size_t)(r) * 100 + c] = NAN;
    // from cell (79,25), just north of the land: a wind from the south has no fetch, from the north the whole sea
    ffwave::Fetch south = ffwave::FetchAt(g,79,25,180.0,0.0,1);
    ffwave::Fetch north = ffwave::FetchAt(g,79,25,0.0,0.0,1);
    EXPECT_LT(south.fetch_m,1000.0);
    EXPECT_NEAR(north.fetch_m,79.5e3,1000.0);
    EXPECT_TRUE(north.open);
    EXPECT_NEAR(north.depth_m,20.0,1e-6);
    // spread rays: the mean, at most the longest ray
    ffwave::Fetch spread = ffwave::FetchAt(g,79,25,0.0);
    EXPECT_GT(spread.fetch_m,0.0);
    EXPECT_LE(spread.fetch_m,85.0e3);
    // the nearest sea of a land cell
    int r = 90, c = 10;
    ASSERT_TRUE(ffwave::NearestSea(g,r,c));
    EXPECT_TRUE(g.Sea(r,c));
    EXPECT_EQ(r,79);
}
