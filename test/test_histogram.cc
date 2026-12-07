#include <gtest/gtest.h>
#include "test_helpers.h"
#include "visualization/ui/fhhistogram.h"

// histograms and the ranges of colors from them (visualization/ui/fhhistogram.h)

TEST(HistogramSuite, PercentilesOfALine)
{
    std::vector<float> v;
    for(int i = 0; i <= 1000; i++) v.push_back((float)(i)/10.0f);
    FHHistogram h = FHHistogramOf(v,50);
    ASSERT_TRUE(h.valid);
    EXPECT_NEAR(h.mn,0.0,1e-6);
    EXPECT_NEAR(h.mx,100.0,1e-6);
    EXPECT_NEAR(h.mean,50.0,1e-3);
    EXPECT_NEAR(h.Percentile(50),50.0,0.2);
    double mn, mx;
    ASSERT_TRUE(FHRangeFromHistogram(h,2.0,98.0,mn,mx));
    EXPECT_NEAR(mn,2.0,0.2);
    EXPECT_NEAR(mx,98.0,0.2);
    ASSERT_TRUE(FHRangeFromHistogram(h,0.0,100.0,mn,mx));
    EXPECT_NEAR(mn,0.0,1e-6);
    EXPECT_NEAR(mx,100.0,1e-6);
    float total = 0.0f;
    for(float c : h.counts) total += c;
    EXPECT_FLOAT_EQ(total,1001.0f);
}

TEST(HistogramSuite, MissingValuesAndViews)
{
    FHTestInit();
    std::unique_ptr<GeoMapf> m(FHTestValley(100,100,10.0));
    pcr::setMV(m->data[5][5]);
    m->data[6][6] = std::numeric_limits<float>::quiet_NaN();
    FHHistogram all = FHHistogramOfMap(m.get(),32);
    ASSERT_TRUE(all.valid);
    EXPECT_EQ(all.n,(size_t)(100 * 100 - 2));
    //a view of the west half: higher values (the valley slopes down to the east)
    BoundingBox view(150000.0,150000.0 + 450.0,450000.0 - 1000.0,450000.0);
    FHHistogram west = FHHistogramOfMap(m.get(),32,&view);
    ASSERT_TRUE(west.valid);
    EXPECT_LT(west.n,all.n);
    EXPECT_GT(west.mean,all.mean - 1.0);
}

TEST(HistogramSuite, EmptyAndConstant)
{
    FHHistogram e = FHHistogramOf({},10);
    EXPECT_FALSE(e.valid);
    double mn = 0, mx = 0;
    EXPECT_FALSE(FHRangeFromHistogram(e,2,98,mn,mx));
    FHHistogram c = FHHistogramOf(std::vector<float>(100,3.0f),10);
    ASSERT_TRUE(FHRangeFromHistogram(c,2,98,mn,mx));
    EXPECT_GT(mx,mn);
}
