#include <gtest/gtest.h>
#include <map>
#include <any>
#include "test_helpers.h"
#include "visualization/fhterrainanalysis.h"
#include "visualization/fhhydrotools.h"
#include "visualization/fhinterpolation.h"
#include "visualization/fhstatstools.h"
#include "visualization/fhwindtools.h"
#include "io/iogdalshape.h"
#include "gdal_alg.h"
#include <iostream>

// the tools of the tool registry (the same functions as the Tools ribbon and RunTool in scripts), run on synthetic
// data: every tool has to run without an error and give outputs with sensible values

namespace
{
void RegisterTools()
{
    static bool done = false;
    if(done) return;
    done = true;
    FHTestInit();
    FHRegisterTerrainAnalysisTools();
    FHRegisterHydroTools();
    FHRegisterInterpolationTools();
    FHRegisterStatisticsTools();
    FHRegisterWindTools();
}

struct ToolResult
{
    std::unique_ptr<ToolContext> ctx;
    bool ok = false;
    GeoMapf * Map(size_t i = 0) const
    {
        auto o = ctx->Outputs();
        return i < o.size()? o[i]->As<GeoMapf>() : nullptr;
    }
    std::string Log() const
    {
        std::string s;
        for(const std::string & l : ctx->LogLines()) s += l + "\n";
        return s;
    }
};

// runs a tool as the interface does: defaults, validation, run
ToolResult RunTool(const std::string & id, std::map<std::string,std::any> args)
{
    RegisterTools();
    ToolResult r;
    r.ctx = std::make_unique<ToolContext>();
    r.ctx->add_to_catalog = false;
    const ToolInfo * t = GetToolRegistry().Find(id);
    EXPECT_TRUE(t != nullptr) << "no tool " << id;
    if(t == nullptr) return r;
    for(auto & kv : args) r.ctx->args.Set(kv.first,kv.second);
    r.ok = t->Run(*r.ctx);
    EXPECT_TRUE(r.ok) << id << ": " << r.ctx->error;
    return r;
}
}

TEST(ToolsSuite, TerrainDerivatives)
{
    std::unique_ptr<GeoMapf> dem(FHTestValley(80,100,10.0));
    {
        ToolResult r = RunTool("TerrainSlope",{{"dem",dem.get()},{"units",std::string("percent")}});
        ASSERT_TRUE(r.Map());
        FHTestStats s = FHTestStatsOf(r.Map());
        //the side slopes are 3 %
        EXPECT_NEAR(s.mean(),3.0,0.6);
    }
    for(const char * id : {"TerrainAspect","TerrainRuggedness","TerrainRoughness","TerrainPosition","TerrainWetness","TerrainSmooth"})
    {
        ToolResult r = RunTool(id,{{"dem",dem.get()}});
        ASSERT_TRUE(r.Map()) << id;
        EXPECT_GT(FHTestStatsOf(r.Map()).n,(size_t)(1000)) << id;
    }
    for(const char * type : {"total","profile","planform"})
    {
        ToolResult r = RunTool("TerrainCurvature",{{"dem",dem.get()},{"type",std::string(type)}});
        ASSERT_TRUE(r.Map()) << type;
    }
}

TEST(ToolsSuite, HillshadeLitFromTheNorthWest)
{
    std::unique_ptr<GeoMapf> dem(FHTestValley(80,100,10.0));
    ToolResult r = RunTool("TerrainHillshade",{{"dem",dem.get()},{"azimuth",315.0},{"altitude",45.0}});
    ASSERT_TRUE(r.Map());
    //the slope facing north (south side of the valley) is lighter than the one facing south
    float north_facing = r.Map()->data[70][50], south_facing = r.Map()->data[10][50];
    EXPECT_GT(north_facing,south_facing);
}

TEST(ToolsSuite, HydrologyFillLddAccumulation)
{
    std::unique_ptr<GeoMapf> dem(FHTestBowl(40,40,10.0));
    ToolResult fill = RunTool("HydroFill",{{"dem",dem.get()}});
    ASSERT_TRUE(fill.Map(0) && fill.Map(1));
    //the bowl is filled up to its lowest edge
    EXPECT_GT(FHTestStatsOf(fill.Map(1)).mx,1.0);
    ToolResult ldd = RunTool("Ldd",{{"dem",dem.get()}});
    ASSERT_TRUE(ldd.Map());
}

TEST(ToolsSuite, InterpolationMethods)
{
    std::unique_ptr<GeoMapf> ref(FHTestValley(50,50,10.0));
    //a grid with 4 values, all other cells missing: a plane z = x/10 (column)
    std::unique_ptr<GeoMapf> pts(ref->GetCopy0());
    for(int r = 0; r < 50; r++) for(int c = 0; c < 50; c++) pcr::setMV(pts->data[r][c]);
    for(auto rc : std::vector<std::pair<int,int>>{{5,5},{5,45},{45,5},{45,45},{25,25}}) pts->data[rc.first][rc.second] = (float)(rc.second);
    for(const char * m : {"inverse distance","nearest","linear","moving average"})
    {
        //(linear: Delaunay triangles of GDAL, which needs QHull)
        if(std::string(m) == "linear" && !GDALHasTriangulation()) { std::cout << "skipped linear: GDAL is built without QHull" << std::endl; continue; }
        ToolResult r = RunTool("Interpolate",{{"grid",pts.get()},{"method",std::string(m)},{"radius",100.0}});
        ASSERT_TRUE(r.Map()) << m;
        FHTestStats s = FHTestStatsOf(r.Map());
        EXPECT_GT(s.n,(size_t)(100)) << m;
        EXPECT_GE(s.mn,5.0 - 1e-3) << m;
        EXPECT_LE(s.mx,45.0 + 1e-3) << m;
    }
    //linear on a plane is exact inside the points (Delaunay of GDAL: only when GDAL has QHull)
    if(GDALHasTriangulation())
    {
        ToolResult lin = RunTool("Interpolate",{{"grid",pts.get()},{"method",std::string("linear")}});
        ASSERT_TRUE(lin.Map());
        EXPECT_NEAR(lin.Map()->data[25][15],15.0,0.6);
    }
}

TEST(ToolsSuite, InterpolationFromPoints)
{
    std::string dir = FHTestDir("tools_points");
    std::unique_ptr<GeoMapf> ref(FHTestValley(40,40,10.0));
    std::unique_ptr<ShapeFile> sf(LoadVector(FHTestPoints(dir + "/p.geojson",{{150050.0,449950.0},{150350.0,449950.0},{150050.0,449650.0},{150350.0,449650.0}},{1.0,2.0,3.0,4.0})));
    ASSERT_TRUE(sf != nullptr);
    ToolResult r = RunTool("Interpolate",{{"points",sf.get()},{"attribute",std::string("value")},{"reference",ref.get()},{"method",std::string("inverse distance")},{"radius",0.0}});
    ASSERT_TRUE(r.Map());
    FHTestStats s = FHTestStatsOf(r.Map());
    EXPECT_EQ(s.n,(size_t)(1600));
    EXPECT_GE(s.mn,1.0 - 1e-3);
    EXPECT_LE(s.mx,4.0 + 1e-3);
}

TEST(ToolsSuite, FillMissing)
{
    std::unique_ptr<GeoMapf> m(FHTestValley(40,40,10.0));
    for(int r = 15; r < 25; r++) for(int c = 15; c < 25; c++) pcr::setMV(m->data[r][c]);
    ToolResult g = RunTool("FillMissing",{{"map",m.get()},{"distance",200.0}});
    ASSERT_TRUE(g.Map());
    EXPECT_EQ(FHTestStatsOf(g.Map()).n,(size_t)(1600));
    ToolResult k = RunTool("FillMissingConstant",{{"map",m.get()},{"value",-5.0}});
    ASSERT_TRUE(k.Map());
    EXPECT_FLOAT_EQ(k.Map()->data[20][20],-5.0f);
    EXPECT_FLOAT_EQ(k.Map()->data[0][0],m->data[0][0]);
}

TEST(ToolsSuite, StatisticsAndCorrelation)
{
    std::unique_ptr<GeoMapf> a(FHTestValley(40,40,10.0));
    ToolResult st = RunTool("Statistics",{{"map",a.get()},{"bins",10.0}});
    EXPECT_NE(st.Log().find("percentiles"),std::string::npos);
    //b = 2 a + 1: r = 1, the regression found again
    std::unique_ptr<GeoMapf> b(a->GetCopy());
    for(int r = 0; r < 40; r++) for(int c = 0; c < 40; c++) b->data[r][c] = 2.0f * a->data[r][c] + 1.0f;
    ToolResult co = RunTool("Correlation",{{"a",a.get()},{"b",b.get()}});
    ASSERT_TRUE(co.Map());
    std::string log = co.Log();
    EXPECT_NE(log.find("Pearson r 1"),std::string::npos) << log;
    EXPECT_NE(log.find("b = 2 a + 1"),std::string::npos) << log;
    ToolResult zs = RunTool("Standardize",{{"map",a.get()},{"method",std::string("z-score")}});
    ASSERT_TRUE(zs.Map());
    FHTestStats s = FHTestStatsOf(zs.Map());
    EXPECT_NEAR(s.mean(),0.0,1e-3);
}

TEST(ToolsSuite, ZonalStatistics)
{
    std::unique_ptr<GeoMapf> v(FHTestValley(20,20,10.0));
    std::unique_ptr<GeoMapf> z(v->GetCopy0());
    for(int r = 0; r < 20; r++) for(int c = 0; c < 20; c++) { v->data[r][c] = (float)(c < 10? 1.0 : 3.0); z->data[r][c] = (float)(c < 10? 1 : 2); }
    ToolResult r = RunTool("ZonalStatistics",{{"map",v.get()},{"zones",z.get()},{"statistic",std::string("mean")}});
    ASSERT_TRUE(r.Map());
    EXPECT_FLOAT_EQ(r.Map()->data[5][2],1.0f);
    EXPECT_FLOAT_EQ(r.Map()->data[5][15],3.0f);
}

TEST(ToolsSuite, ValidationRejectsBadArguments)
{
    RegisterTools();
    const ToolInfo * t = GetToolRegistry().Find("Standardize");
    ASSERT_TRUE(t != nullptr);
    ToolArgs a;
    a.Set("method",std::string("not a method"));
    t->ApplyDefaults(a);
    EXPECT_NE(t->Validate(a),"");
}

// the 3D wind field of the wind model with all inputs given: every layer has its components, the wind is slower in
// the lee of a building than beside it, and the layers are where they were asked
TEST(ToolsSuite, WindFieldAroundABuilding)
{
    std::unique_ptr<GeoMapf> dem(FHTestValley(60,60,5.0));
    for(int r = 0; r < 60; r++) for(int c = 0; c < 60; c++) dem->data[r][c] = 10.0f;
    std::unique_ptr<GeoMapf> bh(dem->GetCopy0());
    for(int r = 0; r < 60; r++) for(int c = 0; c < 60; c++) bh->data[r][c] = (r >= 25 && r < 35 && c >= 25 && c < 35)? 20.0f : 0.0f;
    ToolResult w = RunTool("WindField",{{"dem",dem.get()},{"buildings",bh.get()},{"speed",10.0},{"angle",0.0},
                                        {"layers",std::string("2,10")},{"layer_scales",std::string("1,1")},{"flow_iterations",60.0},{"multigrid_levels",1.0}});
    ASSERT_TRUE(w.ok);
    auto o = w.ctx->Outputs();
    ASSERT_EQ(o.size(),10u);
    EXPECT_EQ(o[0]->Name(),"u_2m");
    EXPECT_EQ(o[5]->Name(),"u_10m");
    GeoMapf * u = w.Map(5), * v = w.Map(6);
    ASSERT_TRUE(u && v);
    double finite = 0;
    for(int r = 0; r < u->nrRows(); r++) for(int c = 0; c < u->nrCols(); c++) if(std::isfinite(u->data[r][c]) && std::isfinite(v->data[r][c])) finite++;
    EXPECT_EQ(finite,(double)(u->nrRows()) * u->nrCols());
    //(the wind along +y: the lee is on one side of the building in y; beside it the wind passes)
    auto speed = [&](int r, int c){ return std::hypot(u->data[r][c],v->data[r][c]); };
    double lee = std::min(speed(22,30),speed(38,30)), side = speed(30,10);
    EXPECT_LT(lee,side);
    EXPECT_GT(side,1.0);
    //(inconsistent layers: an error, not a crash)
    ToolContext bad;
    bad.add_to_catalog = false;
    bad.args.Set("dem",std::any(dem.get()));
    bad.args.Set("layers",std::any(std::string("2,10,20")));
    bad.args.Set("layer_scales",std::any(std::string("1,1")));
    EXPECT_FALSE(GetToolRegistry().Find("WindField")->Run(bad));
    EXPECT_FALSE(bad.error.empty());
}
