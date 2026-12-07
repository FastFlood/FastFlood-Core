// The tools of fhgismore (terrain indices, landscape metrics, classification, fuzzy rules, cost weighted
// interpolation, visibility network, reference evapotranspiration) on small synthetic maps.
#include <gtest/gtest.h>
#include <map>
#include <any>
#include <random>
#include "test_helpers.h"
#include "io/iogdalshape.h"
#include "io/datasetio.h"
#include "visualization/fhgisanalysis.h"
#include "visualization/fhgismore.h"

namespace
{

using MapPtr = std::unique_ptr<GeoMapf>;

// GDAL, PROJ, the data types and the tools, once, before the first map is made: ctest runs every test in its own
// process, so a test that puts maps in the catalog before it runs a tool must not find these uninitialised
void Init()
{
    static bool done = false;
    if(!done) { done = true; FHTestInit(); RegisterDefaultDataTypes(); FHRegisterGisMoreTools(); }
}

MapPtr Make(int rows, int cols, const std::function<float(int,int)> & f, double dx = 10.0)
{
    Init();
    MapPtr m(new GeoMapf(MaskedRaster<float>(rows,cols,450000.0,150000.0,dx,-dx),FHTestWKT(),""));
    for(int r = 0; r < rows; r++) for(int c = 0; c < cols; c++) m->data[r][c] = f(r,c);
    return m;
}

// the names this file put in the catalog
std::vector<std::string> & NamedMaps() { static std::vector<std::string> n; return n; }

// a map in the catalog (for the tools that take maps by name)
std::string Named(const std::string & name, int rows, int cols, const std::function<float(int,int)> & f)
{
    GetDataCatalog().Add<GeoMapf>(Make(rows,cols,f).release(),name);
    NamedMaps().push_back(name);
    return name;
}

// takes the maps of Named out of the catalog at the end of a test: the catalog is a global object, and maps left in it
// would only be deleted when the program ends, after GDAL and PROJ may already be gone (a crash on exit)
struct NamedCleanup
{
    ~NamedCleanup()
    {
        for(const std::string & n : NamedMaps()) GetDataCatalog().Remove(n);
        NamedMaps().clear();
    }
};

struct TRes
{
    std::unique_ptr<ToolContext> ctx;
    bool ok = false;
    GeoMapf * Map(size_t i = 0) const { auto o = ctx->Outputs(); return i < o.size()? o[i]->As<GeoMapf>() : nullptr; }
    ShapeFile * Shapes(size_t i = 0) const { auto o = ctx->Outputs(); return i < o.size()? o[i]->As<ShapeFile>() : nullptr; }
};

TRes Tool(const std::string & id, std::map<std::string,std::any> args, bool expect_ok = true)
{
    Init();
    TRes r;
    r.ctx = std::make_unique<ToolContext>();
    r.ctx->add_to_catalog = false;
    const ToolInfo * t = GetToolRegistry().Find(id);
    EXPECT_TRUE(t != nullptr) << "no tool " << id;
    if(t == nullptr) return r;
    for(auto & kv : args) r.ctx->args.Set(kv.first,kv.second);
    t->ApplyDefaults(r.ctx->args);
    r.ok = t->Run(*r.ctx);
    if(expect_ok) EXPECT_TRUE(r.ok) << id << ": " << r.ctx->error;
    return r;
}

std::pair<double,double> XY(int r, int c) { return {150000.0 + (c + 0.5) * 10.0,450000.0 - (r + 0.5) * 10.0}; }

}

TEST(GisMoreSuite, TerrainIndices)
{
    MapPtr dem = Make(100,100,[](int r, int c) { return (float)(std::fabs(c - 50.0) * 2.0 + (100 - r) * 0.5); });
    TRes ci = Tool("ConvergenceIndex",{{"dem",dem.get()}});
    ASSERT_TRUE(ci.ok);
    EXPECT_LT(ci.Map()->data[50][50],-20.0f);
    EXPECT_NEAR(ci.Map()->data[50][20],0.0f,2.0f);
    MapPtr floor = Make(150,150,[](int r, int c) { double x = std::fabs(c - 75.0); return (float)(x < 30? 0.01 * r : (x - 30) * 5 + 0.01 * r); });
    TRes vb = Tool("ValleyBottomFlatness",{{"dem",floor.get()}});
    ASSERT_TRUE(vb.ok);
    ASSERT_EQ(vb.ctx->Outputs().size(),2u);
    EXPECT_GT(vb.Map(0)->data[75][75],1.5f);
    EXPECT_LT(vb.Map(0)->data[75][10],0.5f);
    EXPECT_LT(vb.Map(1)->data[75][75],vb.Map(0)->data[75][75]);
}

TEST(GisMoreSuite, Landscape)
{
    MapPtr lc = Make(60,60,[](int r, int c) { return c < 30? 1.0f : ((r / 10) % 2? 2.0f : 3.0f); },30.0);
    TRes m = Tool("LandscapeMetrics",{{"classes",lc.get()}});
    ASSERT_TRUE(m.ok);
    EXPECT_NE(m.ctx->result_text.find("7 patches"),std::string::npos) << m.ctx->result_text;
    EXPECT_NE(m.ctx->result_text.find("Shannon"),std::string::npos);
    EXPECT_NEAR(m.Map(1)->data[0][0],60 * 30 * 900 / 10000.0,1e-3);     // the area of the patch of class 1 (ha)
    TRes w = Tool("LandscapeWindow",{{"classes",lc.get()},{"metric",std::string("richness")},{"radius",3}});
    ASSERT_TRUE(w.ok);
    EXPECT_EQ(w.Map()->data[30][10],1.0f);
    EXPECT_EQ(w.Map()->data[30][30],3.0f);
    TRes pd = Tool("LandscapeWindow",{{"classes",lc.get()},{"metric",std::string("patch_density")},{"radius",3}});
    ASSERT_TRUE(pd.ok);
    EXPECT_GT(pd.Map()->data[30][45],pd.Map()->data[30][10]);
}

TEST(GisMoreSuite, Classification)
{
    NamedCleanup cleanup;
    std::mt19937 rg(3);
    std::normal_distribution<double> nd(0,1);
    std::vector<float> n1(6400), n2(6400);
    for(size_t i = 0; i < n1.size(); i++) { n1[i] = (float)(nd(rg)); n2[i] = (float)(nd(rg)); }
    auto k = [](int c) { return c < 27? 0 : (c < 54? 1 : 2); };
    std::string b1 = Named("gm_b1",80,80,[&](int r, int c) { return (float)(k(c) * 5 + n1[(size_t)(r * 80 + c)] * (k(c) == 1? 2.5 : 1.0)); });
    std::string b2 = Named("gm_b2",80,80,[&](int r, int c) { return (float)(k(c) * 3 + n2[(size_t)(r * 80 + c)]); });
    TRes g = Tool("GaussianMixture",{{"bands",b1 + "," + b2},{"classes",3}});
    ASSERT_TRUE(g.ok);
    int wrong = 0;
    for(int r = 0; r < 80; r++) for(int c = 0; c < 80; c++) if((int)(g.Map()->data[r][c]) != k(c) + 1) wrong++;
    EXPECT_LT(wrong,320);
    EXPECT_NE(g.ctx->result_text.find("cluster"),std::string::npos);
    MapPtr tr = Make(80,80,[&](int r, int c) { return r < 5? (float)(k(c) + 1) : 0.0f; });
    TRes s = Tool("ContextualClassification",{{"bands",b1 + "," + b2},{"training",tr.get()}});
    ASSERT_TRUE(s.ok);
    wrong = 0;
    for(int r = 0; r < 80; r++) for(int c = 0; c < 80; c++) if((int)(s.Map()->data[r][c]) != k(c) + 1) wrong++;
    EXPECT_LT(wrong,60);
    TRes bad = Tool("ContextualClassification",{{"bands",std::string("gm_nothing")},{"training",tr.get()}},false);
    EXPECT_FALSE(bad.ok);
}

TEST(GisMoreSuite, FuzzyRules)
{
    NamedCleanup cleanup;
    Named("fz_slope",20,20,[](int, int c) { return (float)(c); });          // 0 to 19 degrees
    Named("fz_wet",20,20,[](int r, int) { return (float)(r); });            // 0 to 19
    TRes f = Tool("FuzzyRules",{{"variables",std::string("slope = fz_slope, wet = fz_wet")},
        {"sets",std::string("slope: flat = 0 0 2 5; steep = 8 15 90 90 | wet: high = 8 12 30 30")},
        {"rules",std::string("wetland = slope.flat & wet.high; ridge = slope.steep & !wet.high")}});
    ASSERT_TRUE(f.ok);
    ASSERT_EQ(f.ctx->Outputs().size(),4u);
    EXPECT_EQ(f.Map(0)->data[15][1],1.0f);         // flat and wet
    EXPECT_EQ(f.Map(0)->data[2][18],2.0f);         // steep and dry
    EXPECT_EQ(f.Map(0)->data[2][1],0.0f);          // flat and dry: no rule
    EXPECT_NEAR(f.Map(1)->data[15][1],1.0f,1e-6f);
    EXPECT_NEAR(f.Map(2)->data[10][3],std::min(2.0 / 3.0,0.5),1e-5);
    TRes bad = Tool("FuzzyRules",{{"variables",std::string("slope = fz_slope")},{"sets",std::string("slope: flat = 0 0 2 5")},{"rules",std::string("x = slope.gentle")}},false);
    EXPECT_FALSE(bad.ok);
    EXPECT_NE(bad.ctx->error.find("gentle"),std::string::npos);
}

TEST(GisMoreSuite, CostWeightedInterpolation)
{
    std::string dir = FHTestDir("gismore_icw");
    MapPtr cost = Make(50,50,[](int r, int c) { (void)(r); (void)(c); return 1.0f; });
    for(int r = 10; r < 40; r++) pcr::setMV(cost->data[r][25]);
    std::unique_ptr<ShapeFile> p(LoadVector(FHTestPoints(dir + "/p.geojson",{XY(25,10),XY(25,40)},{0.0,10.0})));
    TRes t = Tool("CostWeightedInterpolation",{{"points",p.get()},{"cost",cost.get()}});
    ASSERT_TRUE(t.ok);
    EXPECT_LT(t.Map()->data[25][23],2.0f);
    EXPECT_GT(t.Map()->data[25][27],8.0f);
    EXPECT_NEAR(t.Map()->data[5][25],5.0f,0.5f);
    EXPECT_TRUE(pcr::isMV(t.Map()->data[20][25]));
}

TEST(GisMoreSuite, VisibilityNetwork)
{
    std::string dir = FHTestDir("gismore_vis");
    MapPtr dem = Make(50,100,[](int, int c) { return (float)(std::max(0.0,100.0 - std::fabs(c - 50.0) * 10.0)); });
    std::unique_ptr<ShapeFile> p(LoadVector(FHTestPoints(dir + "/p.geojson",{XY(25,10),XY(25,90),XY(25,50)},{1,2,3})));
    TRes v = Tool("VisibilityNetwork",{{"dem",dem.get()},{"points",p.get()}});
    ASSERT_TRUE(v.ok);
    ASSERT_NE(v.Shapes(0),nullptr);
    EXPECT_EQ(v.Shapes(0)->GetLayer(0)->GetFeatureCount(),2);
    EXPECT_EQ(v.Shapes(1)->GetLayer(0)->GetFeatureCount(),3);
    TRes tall = Tool("VisibilityNetwork",{{"dem",dem.get()},{"points",p.get()},{"observer",250.0},{"target",250.0}});
    ASSERT_TRUE(tall.ok);
    EXPECT_EQ(tall.Shapes(0)->GetLayer(0)->GetFeatureCount(),3);
}

TEST(GisMoreSuite, ReferenceET)
{
    MapPtr tmax = Make(10,10,[](int, int c) { return (float)(20 + c); });
    MapPtr tmin = Make(10,10,[](int, int c) { return (float)(10 + c); });
    TRes e = Tool("ReferenceET",{{"tmax",tmax.get()},{"tmin",tmin.get()},{"date",std::string("2026-07-06")},{"latitude",50.8},{"humidity_value",65.0},{"wind_value",2.8}});
    ASSERT_TRUE(e.ok);
    float a = e.Map()->data[5][0], b = e.Map()->data[5][9];
    EXPECT_GT(a,1.5f);
    EXPECT_LT(a,6.0f);
    EXPECT_GT(b,a);                                // warmer: more evapotranspiration
    MapPtr small = Make(5,5,[](int, int) { return 20.0f; });
    EXPECT_FALSE(Tool("ReferenceET",{{"tmax",tmax.get()},{"tmin",small.get()}},false).ok);
}

TEST(GisMoreSuite, EvolutionGroundwaterAndUrban)
{
    MapPtr dem = Make(40,40,[](int r, int c) { return (float)(0.5 * (40 - r) + 0.3 * std::sin(c * 1.3)); });
    TRes e = Tool("LandscapeEvolution",{{"dem",dem.get()},{"years",200.0},{"years_per_step",20.0}});
    ASSERT_TRUE(e.ok);
    ASSERT_EQ(e.ctx->Outputs().size(),4u);
    EXPECT_GT(e.Map(2)->data[20][20] + e.Map(3)->data[20][20],-1.0f);
    TRes g = Tool("Groundwater",{{"top",dem.get()},{"layers",2},{"recharge",300.0},{"conductivity",2.0}});
    ASSERT_TRUE(g.ok);
    ASSERT_EQ(g.ctx->Outputs().size(),4u);                         // two heads, depth and velocity
    EXPECT_NE(g.ctx->result_text.find("water balance"),std::string::npos);
    //(with seepage the water table stays near the terrain: never far above it)
    EXPECT_NE(g.ctx->result_text.find("seepage"),std::string::npos);
    for(int r = 0; r < 40; r++) for(int c = 0; c < 40; c++) EXPECT_GT(g.Map(2)->data[r][c],-2.0f);
    TRes ge = Tool("Groundwater",{{"top",dem.get()},{"layers",1},{"recharge",300.0},{"seepage",false},{"fixed_edges",true}});
    ASSERT_TRUE(ge.ok);
    EXPECT_NEAR(ge.Map(0)->data[20][20],dem->data[20][20] - 2.0f,1.0f);   // held by the edges near the starting depth
    TRes gw = Tool("Groundwater",{{"top",dem.get()},{"layers",1},{"recharge",3000.0},{"seepage",false},{"fixed_edges",true}});
    ASSERT_TRUE(gw.ok);
    EXPECT_GT(gw.Map(0)->data[20][20],ge.Map(0)->data[20][20]);   // more recharge: a higher water table
    MapPtr dev = Make(60,60,[](int r, int c) { return std::hypot(r - 30,c - 30) < 6? 1.0f : 0.0f; });
    MapPtr early = Make(60,60,[](int r, int c) { return std::hypot(r - 30,c - 30) < 4? 1.0f : 0.0f; });
    std::string dname = "ug_dist";
    GetDataCatalog().Add<GeoMapf>(Make(60,60,[](int r, int c) { return (float)(std::hypot(r - 30,c - 30)); }).release(),dname);
    TRes u = Tool("UrbanGrowth",{{"developed",dev.get()},{"earlier",early.get()},{"predictors",dname},{"steps",3},{"demand",40}});
    ASSERT_TRUE(u.ok);
    int grown = 0;
    for(int r = 0; r < 60; r++) for(int c = 0; c < 60; c++) if(u.Map(0)->data[r][c] > 0) grown++;
    EXPECT_EQ(grown,120);
    EXPECT_NE(u.ctx->result_text.find("coefficients"),std::string::npos);
}
