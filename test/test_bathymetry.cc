#include <gtest/gtest.h>
#include "test_fastflood_cli.h"
#include "test_helpers.h"
#include "model/inputprepare/bathymetry.h"

// the river bathymetry estimate (model/inputprepare/bathymetry.h) on synthetic rivers, offline: the water areas are given,
// the OpenStreetMap water and the SWOT reaches are not downloaded

namespace
{
FFBathyOptions OfflineOptions()
{
    FFBathyOptions o;
    o.use_swot = false;
    o.use_osm_water = false;
    o.log = [](const std::string &){};
    return o;
}

// a valley with a flat water surface of a river of width w (m) along it, and the river as a polygon
struct River
{
    std::unique_ptr<GeoMapf> dem;
    std::unique_ptr<ShapeFile> water;
    int row_center = 0;
};

River MakeRiver(const std::string & dir, double w, double stream_w = 0.0)
{
    River rv;
    rv.dem.reset(FHTestValley(200,200,5.0));
    double yc = 450000.0 - 500.0;
    rv.row_center = 100;
    //(the water surface flat across the river, as in lidar)
    for(int r = 0; r < 200; r++)
        for(int c = 0; c < 200; c++)
        {
            double y = 450000.0 - (r + 0.5) * 5.0;
            if(std::fabs(y - yc) <= 0.5 * w) rv.dem->data[r][c] = (float)(20.0 - 0.001 * c * 5.0);
        }
    std::vector<std::vector<std::pair<double,double>>> polys = {FHTestBand(150000.0,151000.0,yc,w)};
    if(stream_w > 0.0) polys.push_back(FHTestBand(150000.0,151000.0,yc - 300.0,stream_w));
    std::string f = FHTestPolygons(dir + "/water.geojson",polys);
    rv.water.reset(LoadVector(f));
    return rv;
}

// the depth cut below the water surface in the middle of the river (as the model): the bankfull depth of hydraulic
// geometry (times the multiplier) minus the height of the banks above the water, at most below_surface_frac of the
// bankfull depth (the default of the model). The banks of MakeRiver are 3 cm per m above the water, measured at the
// first dry cell.
double ExpectedCut(double w, double mult = 1.0)
{
    double hg = mult * ffbathy::HydraulicGeometryDepth(w);
    double bank = 0.03 * (0.5 * w + 2.5);
    double frac = std::clamp(FFBathyOptions().below_surface_frac,0.05,1.0);
    return std::clamp(hg - bank,0.0,frac * hg);
}
}

TEST(BathymetrySuite, ParabolicSectionOfAWideRiver)
{
    FHTestInit();
    River rv = MakeRiver(FHTestDir("bathy_parabola"),60.0);
    ASSERT_TRUE(rv.water && rv.water->GetFeatureCount() == 1);
    GeoMapf * area = nullptr;
    std::unique_ptr<GeoMapf> cut(FFEstimateBathymetry(rv.dem.get(),OfflineOptions(),{},rv.water.get(),&area));
    std::unique_ptr<GeoMapf> area_owned(area);
    ASSERT_TRUE(cut != nullptr);
    //deepest in the middle, shallow at the banks: the bankfull depth of a 60 m river minus the height of its banks
    int c = 100;
    float mid = cut->data[rv.row_center][c];
    float bank = std::max(cut->data[rv.row_center - 5][c],cut->data[rv.row_center + 5][c]);
    double expected = ExpectedCut(60.0);
    EXPECT_GT(mid,bank);
    EXPECT_NEAR(mid,expected,0.25 * expected);
    //nothing outside the river
    EXPECT_FLOAT_EQ(cut->data[rv.row_center - 30][c],0.0f);
    //the cross section area for the 1D channels
    ASSERT_TRUE(area != nullptr);
    EXPECT_GT(area->data[rv.row_center][c],0.0f);
}

TEST(BathymetrySuite, NarrowStreamsAreLeftToThe1DChannels)
{
    FHTestInit();
    River rv = MakeRiver(FHTestDir("bathy_stream"),60.0,6.0);
    std::unique_ptr<GeoMapf> cut(FFEstimateBathymetry(rv.dem.get(),OfflineOptions(),{},rv.water.get()));
    ASSERT_TRUE(cut != nullptr);
    //the stream (300 m south of the river, 6 m wide: about one cell) is not lowered
    int rs = rv.row_center + 60;
    for(int r = rs - 3; r <= rs + 3; r++) EXPECT_FLOAT_EQ(cut->data[r][100],0.0f);
}

TEST(BathymetrySuite, DepthMultiplier)
{
    FHTestInit();
    River a = MakeRiver(FHTestDir("bathy_mult1"),60.0);
    River b = MakeRiver(FHTestDir("bathy_mult2"),60.0);
    FFBathyOptions o1 = OfflineOptions(), o2 = OfflineOptions();
    o2.mult = 2.0;
    std::unique_ptr<GeoMapf> c1(FFEstimateBathymetry(a.dem.get(),o1,{},a.water.get()));
    std::unique_ptr<GeoMapf> c2(FFEstimateBathymetry(b.dem.get(),o2,{},b.water.get()));
    ASSERT_TRUE(c1 && c2);
    //(the banks stay as they are: the multiplier works on the bankfull depth, so the cut grows by more than the factor)
    double m1 = FHTestStatsOf(c1.get()).mx, m2 = FHTestStatsOf(c2.get()).mx;
    EXPECT_NEAR(m1,ExpectedCut(60.0,1.0),0.25 * ExpectedCut(60.0,1.0));
    EXPECT_NEAR(m2,ExpectedCut(60.0,2.0),0.25 * ExpectedCut(60.0,2.0));
    EXPECT_GT(m2,2.0 * m1);
}

TEST(BathymetrySuite, NoWaterNoChange)
{
    FHTestInit();
    std::string dir = FHTestDir("bathy_none");
    std::unique_ptr<GeoMapf> dem(FHTestValley(50,50,5.0));
    std::unique_ptr<GeoMapf> before(dem->GetCopy());
    //(a polygon far outside the grid)
    std::unique_ptr<ShapeFile> w(LoadVector(FHTestPolygons(dir + "/w.geojson",{FHTestBand(160000.0,161000.0,460000.0,50.0)})));
    std::unique_ptr<GeoMapf> cut(FFEstimateBathymetry(dem.get(),OfflineOptions(),{},w.get()));
    EXPECT_TRUE(cut == nullptr);
    EXPECT_FLOAT_EQ(dem->data[25][25],before->data[25][25]);
}

TEST(BathymetrySuite, BedNeverAboveTheElevation)
{
    FHTestInit();
    River rv = MakeRiver(FHTestDir("bathy_below"),80.0);
    std::unique_ptr<GeoMapf> before(rv.dem->GetCopy());
    std::unique_ptr<GeoMapf> cut(FFEstimateBathymetry(rv.dem.get(),OfflineOptions(),{},rv.water.get()));
    ASSERT_TRUE(cut != nullptr);
    for(int r = 0; r < 200; r++)
        for(int c = 0; c < 200; c++)
            EXPECT_LE(rv.dem->data[r][c],before->data[r][c] + 1e-4f);
}

// a step of 1.5 m in the water surface (as between two tiles of an elevation model) and a cliff of 25 m along the bank,
// on a large grid (the estimate on a coarser grid, interpolated back): the bed has no step, and no hole next to the cliff
TEST(BathymetrySuite, NoStepsNoHoleAtACliff)
{
    std::string dir = FHTestDir("bathymetry_step");
    const int n = 360;
    const double cs = 5.0, w = 150.0, yc = 450000.0 - 0.5 * n * cs;
    std::unique_ptr<GeoMapf> dem(FHTestValley(n,n,cs));
    int rtop = -1;
    for(int r = 0; r < n; r++)
        for(int c = 0; c < n; c++)
        {
            double y = 450000.0 - (r + 0.5) * cs;
            if(std::fabs(y - yc) <= 0.5 * w) { dem->data[r][c] = (float)(20.0 - 0.001 * c * cs + (c >= n/2? 1.5 : 0.0)); if(rtop < 0) rtop = r; }
            else if(y > yc + 0.5 * w && y < yc + 0.5 * w + 40.0 && c > 60 && c < 300) dem->data[r][c] += 25.0f;
        }
    std::unique_ptr<ShapeFile> water(LoadVector(FHTestPolygons(dir + "/water.geojson",{FHTestBand(150000.0,150000.0 + n * cs,yc,w)})));
    FFBathyOptions o = OfflineOptions();
    o.max_cells = 40000;
    std::unique_ptr<GeoMapf> cut(FFEstimateBathymetry(dem.get(),o,{},water.get()));
    ASSERT_TRUE(cut != nullptr);
    double jump = 0.0;
    for(int r = rtop; r < rtop + (int)(w/cs); r++)
        for(int c = 20; c < n - 21; c++)
            if(cut->data[r][c] > 0.01f && cut->data[r][c + 1] > 0.01f) jump = std::max(jump,(double)(std::fabs(dem->data[r][c + 1] - dem->data[r][c])));
    EXPECT_LT(jump,0.3);
    //(next to the cliff the cut is no deeper than in the middle of the river)
    double mid = cut->data[(int)((450000.0 - yc)/cs)][200];
    EXPECT_LE(cut->data[rtop + 1][200],mid + 0.05);
}

// a wide estuary with a bumpy bank and a tributary, next to narrow channels (so the median half width is small and
// most of the estuary is far from the centre line): the cut varies smoothly, no jumps between neighbouring cells
TEST(BathymetrySuite, WideWaterWithoutSeams)
{
    std::string dir = FHTestDir("bathymetry_estuary");
    const int n = 400;
    const double cs = 10.0, x0 = 150000.0, y0 = 450000.0;
    std::unique_ptr<GeoMapf> dem(FHTestValley(n,n,cs));
    for(int r = 0; r < n; r++) for(int c = 0; c < n; c++) dem->data[r][c] = (float)(5.0 + 0.002 * c * cs + 0.01 * r * cs);
    std::vector<std::vector<std::pair<double,double>>> polys;
    std::vector<std::pair<double,double>> e;
    for(int c = 0; c <= n; c += 10) e.push_back({x0 + c * cs,y0 - 100 * cs - 60.0 * std::sin(c * 0.11) - (c > 150 && c < 200? 150.0 : 0.0)});
    for(int c = n; c >= 0; c -= 10) e.push_back({x0 + c * cs,y0 - 220 * cs});
    polys.push_back(e);
    polys.push_back({{x0 + 247 * cs,y0 - 400 * cs},{x0 + 253 * cs,y0 - 400 * cs},{x0 + 253 * cs,y0 - 215 * cs},{x0 + 247 * cs,y0 - 215 * cs}});
    for(int k = 0; k < 8; k++) polys.push_back(FHTestBand(x0 + 20 * cs,x0 + 380 * cs,y0 - (10 + 10 * k) * cs,40.0));
    std::unique_ptr<ShapeFile> w(LoadVector(FHTestPolygons(dir + "/water.geojson",polys)));
    std::unique_ptr<GeoMapf> cut(FFEstimateBathymetry(dem.get(),OfflineOptions(),{},w.get()));
    ASSERT_TRUE(cut != nullptr);
    double jump = 0.0;
    for(int r = 1; r < n - 1; r++)
        for(int c = 1; c < n - 1; c++)
        {
            if(!(cut->data[r][c] > 0.01f)) continue;
            if(cut->data[r][c + 1] > 0.01f) jump = std::max(jump,(double)(std::fabs(cut->data[r][c + 1] - cut->data[r][c])));
            if(cut->data[r + 1][c] > 0.01f) jump = std::max(jump,(double)(std::fabs(cut->data[r + 1][c] - cut->data[r][c])));
        }
    EXPECT_LT(jump,1.0);
}
