// unit tests of the analysis functions added for scripts and tools: kernels, the parallel helpers (options,
// parameters, Latin hypercubes, error measures, the optimizer, ensemble statistics), machine learning, class tables,
// design storms, DEM conditioning, visibility, networks, portfolios, the PyTorch data files and the parsers of the
// online data (STAC, AWS, S3, forecasts, sensors) on stored answers (no network is needed)
#include <gtest/gtest.h>
#include <map>
#include <any>
#include <thread>
#include <random>
#include "test_helpers.h"
#include "io/iogdalshape.h"
#include "io/datasetio.h"
#include "visualization/fhkernel.h"
#include "visualization/fhparallel.h"
#include "visualization/fhml.h"
#include "visualization/fhreclass.h"
#include "visualization/fhdesignstorm.h"
#include "visualization/fhdemcondition.h"
#include "visualization/fhvisibility.h"
#include "visualization/fhnetwork.h"
#include "visualization/fhportfolio.h"
#include "visualization/fhtorch.h"
#include "visualization/fhopendata.h"
#include "visualization/fhsensors.h"
#include "scripting/extensions/scriptregistry.h"

namespace
{

using MapPtr = std::unique_ptr<GeoMapf>;

// a map of rows x cols with a function of the row and column
MapPtr MakeMap(int rows, int cols, const std::function<float(int,int)> & f, double dx = 10.0)
{
    MapPtr m(new GeoMapf(MaskedRaster<float>(rows,cols,450000.0,150000.0,dx,-dx),FHTestWKT(),""));
    for(int r = 0; r < rows; r++) for(int c = 0; c < cols; c++) m->data[r][c] = f(r,c);
    return m;
}

double Sum(const GeoMapf * m)
{
    double s = 0;
    for(int r = 0; r < m->nrRows(); r++) for(int c = 0; c < m->nrCols(); c++) if(!pcr::isMV(m->data[r][c])) s += m->data[r][c];
    return s;
}

// a GeoJSON file of lines (x, y in the projection of the test data) with attributes
std::string Lines(const std::string & file, const std::vector<std::vector<std::pair<double,double>>> & lines, const std::vector<std::string> & props = {})
{
    std::ofstream f(file);
    f << "{\"type\":\"FeatureCollection\",\"crs\":{\"type\":\"name\",\"properties\":{\"name\":\"urn:ogc:def:crs:EPSG::28992\"}},\"features\":[";
    for(size_t i = 0; i < lines.size(); i++)
    {
        f << (i? "," : "") << "{\"type\":\"Feature\",\"properties\":{" << (i < props.size()? props[i] : std::string()) << "},\"geometry\":{\"type\":\"LineString\",\"coordinates\":[";
        for(size_t k = 0; k < lines[i].size(); k++) f << (k? "," : "") << "[" << lines[i][k].first << "," << lines[i][k].second << "]";
        f << "]}}";
    }
    f << "]}";
    return file;
}

struct TRes
{
    std::unique_ptr<ToolContext> ctx;
    bool ok = false;
    GeoMapf * Map(size_t i = 0) const { auto o = ctx->Outputs(); return i < o.size()? o[i]->As<GeoMapf>() : nullptr; }
    ShapeFile * Shapes(size_t i = 0) const { auto o = ctx->Outputs(); return i < o.size()? o[i]->As<ShapeFile>() : nullptr; }
};

void Register()
{
    static bool done = false;
    if(done) return;
    done = true;
    FHTestInit();
    RegisterDefaultDataTypes();
    FHRegisterClassTools();
    FHRegisterDEMConditioningTools();
    FHRegisterDesignStormTool();
    FHRegisterVisibilityTools();
    FHRegisterNetworkTools();
    FHRegisterCalibrationTool();
}

TRes Tool(const std::string & id, std::map<std::string,std::any> args, bool expect_ok = true)
{
    Register();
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

FHKernelResult K(const std::string & code, const std::vector<const GeoMapf *> & maps, const std::vector<std::string> & names, std::map<std::string,std::string> o = {})
{
    o["gpu"] = "off";
    return FHRunKernel(code,maps,names,o);
}

void Free(FHKernelResult & r) { for(GeoMapf * m : r.maps) delete m; r.maps.clear(); }

} // namespace

// --- kernels ---------------------------------------------------------------------------------------------------------

TEST(Kernel, ArithmeticAndPrecedence)
{
    FHTestInit();
    MapPtr a = MakeMap(5,7,[](int r, int c){ return (float)(r * 7 + c); });
    FHKernelResult k = K("out = 2 + a * 3 - a / 2 ^ 2 + (a % 4)",{a.get()},{"a"});
    ASSERT_TRUE(k.error.empty()) << k.error;
    ASSERT_EQ(k.maps.size(),1u);
    for(int r = 0; r < 5; r++) for(int c = 0; c < 7; c++)
    {
        double v = r * 7 + c;
        EXPECT_NEAR(k.maps[0]->data[r][c],2 + v * 3 - v / 4.0 + std::fmod(v,4.0),1e-4);
    }
    EXPECT_EQ(k.device,"CPU");
    Free(k);
}

TEST(Kernel, ComparisonsLogicAndSelect)
{
    FHTestInit();
    MapPtr a = MakeMap(4,4,[](int r, int c){ return (float)(r + c); });
    FHKernelResult k = K("out = a > 2 && !(a >= 5) ? 10 : (a == 0 || a != a ? -1 : 0)",{a.get()},{"a"});
    ASSERT_TRUE(k.error.empty()) << k.error;
    for(int r = 0; r < 4; r++) for(int c = 0; c < 4; c++)
    {
        int v = r + c;
        float want = v > 2 && v < 5? 10.0f : (v == 0? -1.0f : 0.0f);
        EXPECT_EQ(k.maps[0]->data[r][c],want) << r << "," << c;
    }
    Free(k);
}

TEST(Kernel, FunctionsAndConstants)
{
    FHTestInit();
    MapPtr a = MakeMap(3,3,[](int r, int c){ return (float)(r - c); });
    FHKernelResult k = K("out = abs(a) + max(a, 0) + min(a, 0) + clamp(a, -1, 1) + if(a > 0, 1, 2) + k * sqrt(4) + round(0.4) + floor(1.7) + hypot(3, 4)",{a.get()},{"a"},{{"k","2.5"}});
    ASSERT_TRUE(k.error.empty()) << k.error;
    for(int r = 0; r < 3; r++) for(int c = 0; c < 3; c++)
    {
        double v = r - c;
        double want = std::fabs(v) + std::max(v,0.0) + std::min(v,0.0) + std::clamp(v,-1.0,1.0) + (v > 0? 1 : 2) + 5.0 + 0 + 1 + 5;
        EXPECT_NEAR(k.maps[0]->data[r][c],want,1e-4);
    }
    Free(k);
}

TEST(Kernel, NeighboursAndCoordinates)
{
    FHTestInit();
    MapPtr a = MakeMap(4,5,[](int r, int c){ return (float)(c + 10 * r); });
    FHKernelResult k = K("e = a[1,0]\nw = a[-1,0]\ns = a[0,1]\ncx = x\nry = row",{a.get()},{"a"});
    ASSERT_TRUE(k.error.empty()) << k.error;
    ASSERT_EQ(k.maps.size(),5u);
    std::map<std::string,GeoMapf *> m;
    for(size_t i = 0; i < k.names.size(); i++) m[k.names[i]] = k.maps[i];
    EXPECT_EQ(m["e"]->data[1][1],12.0f);
    EXPECT_EQ(m["e"]->data[1][4],14.0f);       //(the edge: the nearest cell)
    EXPECT_EQ(m["w"]->data[2][0],20.0f);
    EXPECT_EQ(m["s"]->data[3][2],32.0f);
    EXPECT_NEAR(m["cx"]->data[0][2],150000.0 + 2.5 * 10.0,1e-1);
    EXPECT_EQ(m["ry"]->data[3][0],3.0f);
    EXPECT_EQ(k.last,"ry");
    Free(k);
}

TEST(Kernel, MissingValues)
{
    FHTestInit();
    MapPtr a = MakeMap(3,3,[](int, int){ return 1.0f; });
    pcr::setMV(a->data[1][1]);
    FHKernelResult k = K("out = a * 2\nf = fill(a, 7)\nm = ismv(a)",{a.get()},{"a"});
    ASSERT_TRUE(k.error.empty());
    EXPECT_TRUE(pcr::isMV(k.maps[2]->data[1][1]) || pcr::isMV(k.maps[0]->data[1][1]));
    for(size_t i = 0; i < k.names.size(); i++)
    {
        if(k.names[i] == "out") { EXPECT_TRUE(pcr::isMV(k.maps[i]->data[1][1])); EXPECT_EQ(k.maps[i]->data[0][0],2.0f); }
        if(k.names[i] == "f") EXPECT_EQ(k.maps[i]->data[1][1],7.0f);
        if(k.names[i] == "m") { EXPECT_EQ(k.maps[i]->data[1][1],1.0f); EXPECT_EQ(k.maps[i]->data[0][0],0.0f); }
    }
    Free(k);
}

TEST(Kernel, IterationsDiffuseAndConserve)
{
    FHTestInit();
    MapPtr h = MakeMap(21,21,[](int r, int c){ return r == 10 && c == 10? 100.0f : 0.0f; });
    FHKernelResult k = K("h = h + 0.2 * (h[1,0] + h[-1,0] + h[0,1] + h[0,-1] - 4 * h)",{h.get()},{"h"},{{"iterations","20"}});
    ASSERT_TRUE(k.error.empty());
    EXPECT_NEAR(Sum(k.maps[0]),100.0,1e-2);         //(the mass stays: nothing reaches the edges in 20 steps)
    EXPECT_LT(k.maps[0]->data[10][10],20.0f);
    EXPECT_GT(k.maps[0]->data[10][13],0.0f);
    EXPECT_NEAR(k.maps[0]->data[10][12],k.maps[0]->data[12][10],1e-4);   //(symmetric)
    Free(k);
}

TEST(Kernel, ErrorsAreReported)
{
    FHTestInit();
    MapPtr a = MakeMap(2,2,[](int, int){ return 1.0f; });
    MapPtr b = MakeMap(3,2,[](int, int){ return 1.0f; });
    FHKernelResult k1 = K("out = a +",{a.get()},{"a"});
    EXPECT_FALSE(k1.error.empty());
    FHKernelResult k2 = K("out = q + 1",{a.get()},{"a"});
    EXPECT_NE(k2.error.find("Unknown name"),std::string::npos);
    FHKernelResult k3 = K("out = foo(a)",{a.get()},{"a"});
    EXPECT_NE(k3.error.find("Unknown function"),std::string::npos);
    FHKernelResult k4 = K("out = max(a)",{a.get()},{"a"});
    EXPECT_NE(k4.error.find("argument"),std::string::npos);
    FHKernelResult k5 = K("out = a + b",{a.get(),b.get()},{"a","b"});
    EXPECT_NE(k5.error.find("same rows"),std::string::npos);
    FHKernelResult k6 = K("a[1,0] = 2",{a.get()},{"a"});
    EXPECT_FALSE(k6.error.empty());
    FHKernelResult k7 = K("out = a",{},{});
    EXPECT_FALSE(k7.error.empty());
}

TEST(Kernel, DefaultNamesAndComments)
{
    FHTestInit();
    MapPtr a = MakeMap(2,2,[](int, int){ return 3.0f; });
    MapPtr b = MakeMap(2,2,[](int, int){ return 4.0f; });
    FHKernelResult k = K("// the sum\nout = a + b // here\n",{a.get(),b.get()},{});
    ASSERT_TRUE(k.error.empty()) << k.error;
    EXPECT_EQ(k.maps[0]->data[1][1],7.0f);
    Free(k);
}

TEST(Kernel, ThreadsGiveTheSameResultAsOneRow)
{
    FHTestInit();
    MapPtr a = MakeMap(300,517,[](int r, int c){ return (float)(std::sin(r * 0.1) * std::cos(c * 0.07)); });
    FHKernelResult k = K("out = sqrt(abs(a)) * (a[1,1] - a[-1,-1])",{a.get()},{"a"});
    ASSERT_TRUE(k.error.empty());
    for(int r = 0; r < 300; r += 37) for(int c = 0; c < 517; c += 41)
    {
        auto at = [&](int rr, int cc){ return a->data[std::clamp(rr,0,299)][std::clamp(cc,0,516)]; };
        double want = std::sqrt(std::fabs(a->data[r][c])) * (at(r + 1,c + 1) - at(r - 1,c - 1));
        EXPECT_NEAR(k.maps[0]->data[r][c],want,1e-5);
    }
    Free(k);
}

// --- parallel helpers --------------------------------------------------------------------------------------------------

TEST(Parallel, OptionsAndLists)
{
    FHTestInit();
    auto o = fhpar::Options(" a = 1 ; b=two;flag\nc= 3 ");
    EXPECT_EQ(o["a"],"1");
    EXPECT_EQ(o["b"],"two");
    EXPECT_EQ(o["flag"],"true");
    EXPECT_EQ(o["c"],"3");
    auto l = fhpar::SplitList(" x, ,y ,z");
    ASSERT_EQ(l.size(),3u);
    EXPECT_EQ(l[1],"y");
    EXPECT_EQ(fhpar::Threads({{"threads","3"}},1),3);
    EXPECT_GE(fhpar::Threads({},0),1);
    EXPECT_DOUBLE_EQ(fhpar::ParseNumber(" 2.5e1 "),25.0);
    EXPECT_TRUE(std::isnan(fhpar::ParseNumber("abc")));
}

TEST(Parallel, Parameters)
{
    FHTestInit();
    std::vector<fhpar::Param> ps;
    std::string err;
    ASSERT_TRUE(fhpar::ParseParams("a=0.1..0.5; b=1..100 log; c=10,50,100; d=normal(5,2)",ps,err)) << err;
    ASSERT_EQ(ps.size(),4u);
    EXPECT_EQ(ps[0].kind,"range");
    EXPECT_NEAR(ps[0].FromUnit(0.5),0.3,1e-12);
    EXPECT_EQ(ps[1].kind,"log");
    EXPECT_NEAR(ps[1].FromUnit(0.5),10.0,1e-9);
    EXPECT_NEAR(ps[1].ToUnit(10.0),0.5,1e-9);
    EXPECT_EQ(ps[2].FromUnit(0.0),10.0);
    EXPECT_EQ(ps[2].FromUnit(0.5),50.0);
    EXPECT_EQ(ps[2].FromUnit(1.0),100.0);
    EXPECT_NEAR(ps[3].FromUnit(0.5),5.0,1e-6);
    EXPECT_NEAR(ps[3].FromUnit(0.8413447),7.0,1e-3);
    std::vector<fhpar::Param> bad;
    EXPECT_FALSE(fhpar::ParseParams("a",bad,err));
    EXPECT_FALSE(fhpar::ParseParams("a=-1..5 log",bad,err));
    EXPECT_FALSE(fhpar::ParseParams("",bad,err));
}

TEST(Parallel, LatinHypercubeIsStratified)
{
    FHTestInit();
    std::mt19937 rng(7);
    auto s = fhpar::LatinHypercube(20,3,rng);
    ASSERT_EQ(s.size(),20u);
    for(int d = 0; d < 3; d++)
    {
        std::vector<int> bins(20,0);
        for(auto & p : s) { ASSERT_GE(p[(size_t)(d)],0.0); ASSERT_LT(p[(size_t)(d)],1.0); bins[(size_t)(p[(size_t)(d)] * 20)]++; }
        for(int b : bins) EXPECT_EQ(b,1);
    }
}

TEST(Parallel, ErrorMeasures)
{
    FHTestInit();
    fhpar::Pairs p;
    p.o = {1,2,3,4};
    p.s = {1,2,3,4};
    EXPECT_NEAR(fhpar::Metric(p,"rmse",0),0.0,1e-12);
    EXPECT_NEAR(fhpar::Metric(p,"nse",0),1.0,1e-12);
    EXPECT_NEAR(fhpar::Metric(p,"kge",0),1.0,1e-12);
    p.s = {2,3,4,5};
    EXPECT_NEAR(fhpar::Metric(p,"rmse",0),1.0,1e-12);
    EXPECT_NEAR(fhpar::Metric(p,"bias",0),1.0,1e-12);
    EXPECT_NEAR(fhpar::Metric(p,"mae",0),1.0,1e-12);
    EXPECT_NEAR(fhpar::Metric(p,"nse",0),1.0 - 4.0 / 5.0,1e-12);
    EXPECT_NEAR(fhpar::Metric(p,"peak",0),0.25,1e-12);
    //extents: observed wet 1,1,0,0 ; simulated 1,0,1,0
    p.o = {1,1,0,0};
    p.s = {1,0,1,0};
    EXPECT_NEAR(fhpar::Metric(p,"csi",0.5),1.0 / 3.0,1e-12);
    EXPECT_NEAR(fhpar::Metric(p,"f1",0.5),0.5,1e-12);
    EXPECT_NEAR(fhpar::Metric(p,"hitrate",0.5),0.5,1e-12);
    EXPECT_NEAR(fhpar::Metric(p,"far",0.5),0.5,1e-12);
    EXPECT_NEAR(fhpar::Metric(p,"accuracy",0.5),0.5,1e-12);
    EXPECT_TRUE(fhpar::HigherIsBetter("nse"));
    EXPECT_FALSE(fhpar::HigherIsBetter("rmse"));
    fhpar::Pairs e;
    EXPECT_TRUE(std::isnan(fhpar::Metric(e,"rmse",0)));
}

TEST(Parallel, ErrorsOfMapsSkipMissing)
{
    FHTestInit();
    MapPtr a = MakeMap(3,3,[](int, int){ return 1.0f; });
    MapPtr b = MakeMap(3,3,[](int, int){ return 2.0f; });
    pcr::setMV(b->data[0][0]);
    fhpar::Pairs p = fhpar::PairsOf(*a,*b);
    EXPECT_EQ(p.o.size(),8u);
    EXPECT_NEAR(fhpar::ErrorMaps(*a,*b,"rmse",0),1.0,1e-12);
}

static fhpar::OptResult MinimizeBowl(const std::string & method, int budget)
{
    //a bowl with its minimum at (0.3, 0.7)
    auto batch = [](const std::vector<std::vector<double>> & pts, std::vector<double> & v, std::string &) -> bool
    {
        v.clear();
        for(auto & p : pts) v.push_back((p[0] - 0.3) * (p[0] - 0.3) + 2 * (p[1] - 0.7) * (p[1] - 0.7));
        return true;
    };
    return fhpar::Minimize(2,batch,{{"method",method},{"budget",std::to_string(budget)}},nullptr);
}

TEST(Parallel, MinimizeHybrid)
{
    FHTestInit();
    fhpar::OptResult r = MinimizeBowl("hybrid",120);
    ASSERT_EQ(r.best_unit.size(),2u);
    EXPECT_NEAR(r.best_unit[0],0.3,0.01);
    EXPECT_NEAR(r.best_unit[1],0.7,0.01);
    EXPECT_LE(r.evaluations,130);
    EXPECT_EQ((int)(r.history.size()),r.evaluations);
}

TEST(Parallel, MinimizeOtherMethods)
{
    FHTestInit();
    fhpar::OptResult s = MinimizeBowl("sweep",60);
    EXPECT_LT(s.best,0.05);
    EXPECT_EQ(s.evaluations,60);
    fhpar::OptResult n = MinimizeBowl("nelder-mead",200);
    EXPECT_LT(n.best,1e-4);
    fhpar::OptResult g = MinimizeBowl("gradient",120);
    EXPECT_LT(g.best,1e-3);
    fhpar::OptResult grid = MinimizeBowl("grid",100);
    EXPECT_EQ(grid.evaluations,100);
}

TEST(Parallel, MinimizeSurvivesBadValues)
{
    FHTestInit();
    //NaN for half of the space: those points are skipped, the minimum is still found
    auto batch = [](const std::vector<std::vector<double>> & pts, std::vector<double> & v, std::string &) -> bool
    {
        v.clear();
        for(auto & p : pts) v.push_back(p[0] < 0.5? std::nan("") : (p[0] - 0.8) * (p[0] - 0.8));
        return true;
    };
    fhpar::OptResult r = fhpar::Minimize(1,batch,{{"budget","80"}},nullptr);
    ASSERT_FALSE(r.best_unit.empty());
    EXPECT_NEAR(r.best_unit[0],0.8,0.02);
}

TEST(Parallel, EnsembleStatistics)
{
    FHTestInit();
    fhpar::EnsembleSetup S;
    S.members = 4;
    S.stats = {"mean","std","min","max","p50"};
    S.thresholds = {2.5};
    std::vector<fhpar::CellStats> cs;
    std::vector<MapPtr> maps;
    for(int i = 1; i <= 4; i++) maps.push_back(MakeMap(2,2,[i](int, int){ return (float)(i); }));
    fhpar::StatsInit(cs,0,maps[0].get(),S);
    for(auto & m : maps) cs[0].Add(m.get());
    EXPECT_NEAR(cs[0].mean[0],2.5,1e-12);
    EXPECT_NEAR(std::sqrt(cs[0].m2[0] / 3.0),std::sqrt(5.0 / 3.0),1e-12);
    EXPECT_EQ(cs[0].mn[0],1.0);
    EXPECT_EQ(cs[0].mx[0],4.0);
    EXPECT_EQ(cs[0].exceed[0][0],2);
    ASSERT_TRUE(cs[0].keep);
    GeoMapf * med = cs[0].Make([&](size_t i){ std::vector<float> v; for(auto & x : cs[0].values) v.push_back(x[i]); std::sort(v.begin(),v.end()); return 0.5 * (v[1] + v[2]); });
    EXPECT_NEAR(med->data[1][1],2.5,1e-6);
    delete med;
}

TEST(Parallel, EnsembleSetupWritesTheSamples)
{
    FHTestInit();
    std::string dir = FHTestDir("ensemble_setup");
    fhpar::EnsembleSetup S;
    std::string err;
    ASSERT_TRUE(fhpar::EnsembleSetupFrom("a=0..1; b=1,2",10,"seed=3; table=" + dir + "/t.csv; exceed=1,2; stats=mean",S,err)) << err;
    EXPECT_EQ(S.samples.size(),10u);
    EXPECT_EQ(S.thresholds.size(),2u);
    std::ifstream f(dir + "/t.csv");
    std::string line;
    int n = 0;
    while(std::getline(f,line)) n++;
    EXPECT_EQ(n,11);
}

TEST(Parallel, ComparisonsOfMaps)
{
    FHTestInit();
    MapPtr a = MakeMap(2,3,[](int r, int c){ return (float)(r * 3 + c); });
    MapPtr b = MakeMap(2,3,[](int, int){ return 2.0f; });
    pcr::setMV(a->data[1][2]);
    std::unique_ptr<GeoMapf> gt(fhpar::Gt(*a,*b)), le(fhpar::LeV(*a,2.0)), eq(fhpar::EqV(*a,2.0)), ne(fhpar::Ne(*a,*b)), no(fhpar::Not(*eq));
    EXPECT_EQ(gt->data[0][0],0.0f);
    EXPECT_EQ(gt->data[1][0],1.0f);
    EXPECT_TRUE(pcr::isMV(gt->data[1][2]));
    EXPECT_EQ(le->data[0][2],1.0f);
    EXPECT_EQ(eq->data[0][2],1.0f);
    EXPECT_EQ(ne->data[0][2],0.0f);
    EXPECT_EQ(no->data[0][2],0.0f);
    EXPECT_EQ(no->data[0][1],1.0f);
    std::unique_ptr<GeoMapf> w(fhpar::WhereMV(*gt,*a,-1.0)), w2(fhpar::WhereVV(*gt,5.0,6.0));
    EXPECT_EQ(w->data[0][0],-1.0f);
    EXPECT_EQ(w->data[1][1],4.0f);
    EXPECT_EQ(w2->data[1][0],5.0f);
    EXPECT_EQ(w2->data[0][0],6.0f);
}

TEST(Parallel, BlockProcessEqualsWholeMap)
{
    FHTestInit();
    std::string dir = FHTestDir("block_process");
    MapPtr dem(FHTestValley(150,170));
    std::string in = dir + "/dem.tif";
    writeRaster(*dem,in);
    std::string err;
    bool ok = fhpar::BlockProcess({in},dir + "/out.tif",{{"block","64"},{"overlap","2"},{"threads","3"}},[](const std::vector<GeoMapf *> & m)
    {
        //(a neighbourhood operation: the mean of the 3 x 3 cells)
        GeoMapf * o = m[0]->GetCopy();
        for(int r = 0; r < o->nrRows(); r++) for(int c = 0; c < o->nrCols(); c++)
        {
            double s = 0; int n = 0;
            for(int a = -1; a <= 1; a++) for(int b = -1; b <= 1; b++)
            {
                int rr = r + a, cc = c + b;
                if(rr < 0 || cc < 0 || rr >= o->nrRows() || cc >= o->nrCols()) continue;
                s += m[0]->data[rr][cc]; n++;
            }
            o->data[r][c] = (float)(s / n);
        }
        return o;
    },err);
    ASSERT_TRUE(ok) << err;
    std::unique_ptr<GeoMapf> out(readRaster(dir + "/out.tif"));
    ASSERT_TRUE(out != nullptr);
    ASSERT_EQ(out->nrRows(),150);
    for(int r = 1; r < 149; r += 13) for(int c = 1; c < 169; c += 11)
    {
        double s = 0;
        for(int a = -1; a <= 1; a++) for(int b = -1; b <= 1; b++) s += dem->data[r + a][c + b];
        EXPECT_NEAR(out->data[r][c],s / 9.0,1e-4) << r << "," << c;
    }
}

TEST(Parallel, BlockProcessWarpsOtherGrids)
{
    FHTestInit();
    std::string dir = FHTestDir("block_warp");
    MapPtr a(FHTestValley(80,80,10.0));
    MapPtr b(FHTestValley(40,40,20.0));
    writeRaster(*a,dir + "/a.tif");
    writeRaster(*b,dir + "/b.tif");
    std::string err;
    bool ok = fhpar::BlockProcess({dir + "/a.tif",dir + "/b.tif"},dir + "/o.tif",{{"cog","false"}},[](const std::vector<GeoMapf *> & m)
    {
        EXPECT_EQ(m.size(),2u);
        EXPECT_EQ(m[1]->nrRows(),m[0]->nrRows());
        GeoMapf * o = m[0]->GetCopy();
        for(int r = 0; r < o->nrRows(); r++) for(int c = 0; c < o->nrCols(); c++) o->data[r][c] = m[0]->data[r][c] - m[1]->data[r][c];
        return o;
    },err);
    ASSERT_TRUE(ok) << err;
    std::unique_ptr<GeoMapf> out(readRaster(dir + "/o.tif"));
    EXPECT_LT(std::fabs(Sum(out.get())) / (80 * 80),0.2);
}

TEST(Parallel, BlockProcessReportsBadBlocks)
{
    FHTestInit();
    std::string dir = FHTestDir("block_bad");
    MapPtr a(FHTestValley(50,50));
    writeRaster(*a,dir + "/a.tif");
    std::string err;
    bool ok = fhpar::BlockProcess({dir + "/a.tif"},dir + "/o.tif",{{"block","64"}},[](const std::vector<GeoMapf *> &) -> GeoMapf * { return nullptr; },err);
    EXPECT_FALSE(ok);
    EXPECT_FALSE(err.empty());
    EXPECT_FALSE(fhpar::BlockProcess({dir + "/missing.tif"},dir + "/o2.tif",{},[](const std::vector<GeoMapf *> & m){ return m[0]->GetCopy(); },err));
}

TEST(Parallel, ProjectionsCopyOnManyThreads)
{
    FHTestInit();
    GeoProjection p = GeoProjection::GetFromEPSG(28992);
    std::atomic<int> ok{0};
    std::vector<std::thread> th;
    for(int t = 0; t < 8; t++)
    {
        th.emplace_back([&]()
        {
            for(int i = 0; i < 200; i++)
            {
                GeoProjection q = p;
                GeoProjection r;
                r = q;
                if(r.IsEqualTo(p)) ok++;
            }
        });
    }
    for(auto & x : th) x.join();
    EXPECT_EQ(ok.load(),1600);
}

TEST(Parallel, ToolArgumentsWithLists)
{
    FHTestInit();
    ToolArgs a;
    ScriptParseToolArgs("inputs=a.tif;b.tif; c.tif ;output=x.tif; name=two words; table=10=0.1",a);
    EXPECT_EQ(a.GetText("inputs",""),"a.tif;b.tif;c.tif");
    EXPECT_EQ(a.GetText("output",""),"x.tif");
    EXPECT_EQ(a.GetText("name",""),"two words");
    EXPECT_EQ(a.GetText("table",""),"10=0.1");
}

// --- machine learning --------------------------------------------------------------------------------------------------

namespace
{
fhml::Data Synthetic(int n, const std::function<float(float,float)> & f, unsigned seed = 3)
{
    std::mt19937 rng(seed);
    std::uniform_real_distribution<float> U(-1,1);
    fhml::Data d;
    for(int i = 0; i < n; i++)
    {
        float a = U(rng), b = U(rng);
        d.x.push_back({a,b});
        d.y.push_back(f(a,b));
        d.block.push_back(i % 25);
    }
    return d;
}
}

TEST(MachineLearning, LinearRegressionRecoversCoefficients)
{
    FHTestInit();
    fhml::Data d = Synthetic(500,[](float a, float b){ return 3.0f * a - 2.0f * b + 1.0f; });
    fhml::Glm g;
    g.task = fhml::Task::Regression;
    g.Fit(d,{{"lambda","0"}});
    double out;
    float x[2] = {0.5f,-0.25f};
    g.Predict(x,&out);
    EXPECT_NEAR(out,3 * 0.5 + 0.5 + 1,1e-3);
}

TEST(MachineLearning, LogisticRegressionSeparates)
{
    FHTestInit();
    fhml::Data d = Synthetic(600,[](float a, float b){ return a + b > 0? 1.0f : 0.0f; });
    fhml::Glm g;
    g.task = fhml::Task::Binary;
    g.Fit(d,{});
    std::vector<int> all(d.x.size());
    std::iota(all.begin(),all.end(),0);
    fhml::Score s = fhml::ScoreOf(g,d,all);
    EXPECT_GT(s.main,0.99);
    EXPECT_GT(s.acc,0.95);
}

TEST(MachineLearning, PoissonRegression)
{
    FHTestInit();
    fhml::Data d = Synthetic(800,[](float a, float){ return std::round(std::exp(1.0f + a)); });
    fhml::Glm g;
    g.task = fhml::Task::Count;
    g.Fit(d,{});
    double out;
    float x[2] = {0.0f,0.0f};
    g.Predict(x,&out);
    EXPECT_NEAR(out,std::exp(1.0),0.4);
}

TEST(MachineLearning, ForestClassifiesClasses)
{
    FHTestInit();
    fhml::Data d = Synthetic(900,[](float a, float b){ return a > 0.3f? 2.0f : (b > 0? 1.0f : 0.0f); });
    fhml::Forest f;
    f.task = fhml::Task::Classes;
    f.nclasses = 3;
    f.classes = {0,1,2};
    f.Fit(d,{{"trees","50"}});
    std::vector<int> all(d.x.size());
    std::iota(all.begin(),all.end(),0);
    EXPECT_GT(fhml::ScoreOf(f,d,all).main,0.97);
    double p[3];
    float x[2] = {0.9f,-0.5f};
    f.Predict(x,p);
    EXPECT_GT(p[2],0.8);
    EXPECT_NEAR(p[0] + p[1] + p[2],1.0,1e-9);
}

TEST(MachineLearning, ForestAndBoostRegress)
{
    FHTestInit();
    fhml::Data d = Synthetic(1000,[](float a, float b){ return std::sin(3 * a) + b * b; });
    fhml::Data test = Synthetic(300,[](float a, float b){ return std::sin(3 * a) + b * b; },99);
    std::vector<int> all(test.x.size());
    std::iota(all.begin(),all.end(),0);
    fhml::Forest f;
    f.task = fhml::Task::Regression;
    f.Fit(d,{{"trees","60"}});
    EXPECT_GT(fhml::ScoreOf(f,test,all).main,0.9);
    fhml::Boost b;
    b.task = fhml::Task::Regression;
    b.Fit(d,{{"trees","200"},{"depth","3"}});
    EXPECT_GT(fhml::ScoreOf(b,test,all).main,0.9);
}

TEST(MachineLearning, BoostBinaryAndClasses)
{
    FHTestInit();
    fhml::Data d = Synthetic(800,[](float a, float b){ return a * a + b * b < 0.4f? 1.0f : 0.0f; });
    fhml::Boost b;
    b.task = fhml::Task::Binary;
    b.Fit(d,{{"trees","100"}});
    std::vector<int> all(d.x.size());
    std::iota(all.begin(),all.end(),0);
    EXPECT_GT(fhml::ScoreOf(b,d,all).main,0.97);
    fhml::Data c = Synthetic(800,[](float a, float){ return a < -0.3f? 0.0f : (a < 0.3f? 1.0f : 2.0f); });
    fhml::Boost bc;
    bc.task = fhml::Task::Classes;
    bc.nclasses = 3;
    bc.classes = {0,1,2};
    bc.Fit(c,{{"trees","60"}});
    EXPECT_GT(fhml::ScoreOf(bc,c,all).main,0.95);
}

TEST(MachineLearning, NeuralNetworkLearns)
{
    FHTestInit();
    fhml::Data d = Synthetic(600,[](float a, float b){ return 2 * a + b; });
    fhml::Mlp m;
    m.task = fhml::Task::Regression;
    m.Fit(d,{{"epochs","60"},{"hidden","16"}});
    std::vector<int> all(d.x.size());
    std::iota(all.begin(),all.end(),0);
    EXPECT_GT(fhml::ScoreOf(m,d,all).main,0.95);
    fhml::Data c = Synthetic(600,[](float a, float b){ return a * b > 0? 1.0f : 0.0f; });
    fhml::Mlp mc;
    mc.task = fhml::Task::Binary;
    mc.Fit(c,{{"epochs","120"},{"hidden","16,8"}});
    EXPECT_GT(fhml::ScoreOf(mc,c,all).main,0.9);
}

TEST(MachineLearning, AucAndTasks)
{
    FHTestInit();
    EXPECT_NEAR(fhml::Auc({0.1,0.4,0.35,0.8},{0,0,1,1}),0.75,1e-12);
    EXPECT_NEAR(fhml::Auc({0.1,0.2,0.3,0.4},{0,0,1,1}),1.0,1e-12);
    EXPECT_NEAR(fhml::Auc({0.5,0.5,0.5,0.5},{0,1,0,1}),0.5,1e-12);
    EXPECT_TRUE(std::isnan(fhml::Auc({0.1,0.2},{1,1})));
    EXPECT_EQ(fhml::GuessTask({0,1,1,0}),fhml::Task::Binary);
    EXPECT_EQ(fhml::GuessTask({1,2,3,10}),fhml::Task::Classes);
    EXPECT_EQ(fhml::GuessTask({0.5f,1.5f}),fhml::Task::Regression);
    EXPECT_EQ(fhml::TaskFrom(fhml::TaskName(fhml::Task::Count)),fhml::Task::Count);
}

TEST(MachineLearning, TrainSaveLoadAndPredictMaps)
{
    FHTestInit();
    MapPtr a = MakeMap(60,60,[](int r, int c){ return (float)(r); });
    MapPtr b = MakeMap(60,60,[](int r, int c){ return (float)(c); });
    MapPtr lab = MakeMap(60,60,[](int r, int c){ return r + c > 60? 1.0f : 0.0f; });
    pcr::setMV(lab->data[0][0]);
    pcr::setMV(a->data[5][5]);
    fhml::Data d = fhml::SampleMaps({a.get(),b.get()},lab.get(),100000,10,1);
    EXPECT_EQ(d.x.size(),3600u - 2u);
    std::set<int> blocks(d.block.begin(),d.block.end());
    EXPECT_EQ(blocks.size(),36u);
    fhml::TrainResult tr;
    std::string err;
    for(const char * kind : {"forest","glm","boost","mlp"})
    {
        ASSERT_TRUE(fhml::Train(std::string("t_") + kind,kind,d,fhml::Task::Binary,{"row","col"},{{"trees","30"},{"epochs","20"},{"folds","3"}},tr,err,nullptr)) << kind << ": " << err;
        EXPECT_NE(tr.report.find("cross validated"),std::string::npos) << tr.report;
        EXPECT_EQ(tr.importance.size(),2u);
    }
    EXPECT_FALSE(fhml::Train("x","unknown",d,fhml::Task::Binary,{"row","col"},{},tr,err,nullptr));
    fhml::Data few = d;
    few.x.resize(5); few.y.resize(5); few.block.resize(5);
    EXPECT_FALSE(fhml::Train("x","forest",few,fhml::Task::Binary,{"row","col"},{},tr,err,nullptr));
    //saved and read again: the same predictions
    fhml::Entry & e = fhml::Models()["t_forest"];
    fhml::Entry e2;
    ASSERT_TRUE(fhml::Load(fhml::Save(e),e2,err)) << err;
    std::unique_ptr<GeoMapf> p1(fhml::PredictMaps(*e.model,{a.get(),b.get()},"",0));
    std::unique_ptr<GeoMapf> p2(fhml::PredictMaps(*e2.model,{a.get(),b.get()},"",0));
    EXPECT_NEAR(Sum(p1.get()),Sum(p2.get()),1e-6);
    EXPECT_TRUE(pcr::isMV(p1->data[5][5]));
    EXPECT_GT(p1->data[59][59],0.5f);
    EXPECT_LT(p1->data[0][1],0.5f);
    std::unique_ptr<GeoMapf> cls(fhml::PredictMaps(*e.model,{a.get(),b.get()},"class",0));
    EXPECT_EQ(cls->data[59][59],1.0f);
    for(const char * kind : {"glm","boost","mlp"})
    {
        fhml::Entry & x = fhml::Models()[std::string("t_") + kind];
        fhml::Entry y;
        ASSERT_TRUE(fhml::Load(fhml::Save(x),y,err)) << kind;
        float in[2] = {30,40};
        double o1, o2;
        x.model->Predict(in,&o1);
        y.model->Predict(in,&o2);
        EXPECT_NEAR(o1,o2,1e-9) << kind;
    }
    fhml::Entry bad;
    EXPECT_FALSE(fhml::Load(nlohmann::json::object(),bad,err));
}

TEST(MachineLearning, ClassesKeepTheirLabels)
{
    FHTestInit();
    MapPtr a = MakeMap(40,40,[](int r, int){ return (float)(r); });
    MapPtr lab = MakeMap(40,40,[](int r, int){ return r < 13? 10.0f : (r < 26? 20.0f : 30.0f); });
    fhml::Data d = fhml::SampleMaps({a.get()},lab.get(),100000,8,1);
    fhml::TrainResult tr;
    std::string err;
    ASSERT_TRUE(fhml::Train("cls","forest",d,fhml::Task::Classes,{"row"},{{"trees","20"}},tr,err,nullptr)) << err;
    std::unique_ptr<GeoMapf> p(fhml::PredictMaps(*fhml::Models()["cls"].model,{a.get()},"",0));
    EXPECT_EQ(p->data[2][2],10.0f);
    EXPECT_EQ(p->data[38][2],30.0f);
    std::unique_ptr<GeoMapf> pr(fhml::PredictMaps(*fhml::Models()["cls"].model,{a.get()},"probability",1));
    EXPECT_GT(pr->data[20][3],0.8f);
}

// --- class tables ------------------------------------------------------------------------------------------------------

TEST(ClassTables, ReadsFormats)
{
    FHTestInit();
    std::string dir = FHTestDir("class_tables");
    FHClassTable t;
    std::string err;
    ASSERT_TRUE(FHReadClassTable("preset:worldcover",t,err)) << err;
    EXPECT_EQ(t.Column("manning"),2);
    EXPECT_EQ(t.rows.size(),11u);
    FHClassTable t2;
    ASSERT_TRUE(FHReadClassTable("10=0.12; 20=0.07",t2,err));
    EXPECT_EQ(t2.rows.size(),2u);
    EXPECT_EQ(t2.columns[1],"value");
    {
        std::ofstream f(dir + "/t.csv");
        f << "\"code\";\"name\";\"n\";\"k\"\r\n1;\"Forest; old\";0.1;5\r\n\r\n# comment\r\n2;Grass;0.03;20\r\n";
    }
    FHClassTable t3;
    ASSERT_TRUE(FHReadClassTable(dir + "/t.csv",t3,err)) << err;
    ASSERT_EQ(t3.rows.size(),2u);
    EXPECT_EQ(t3.rows[0][1],"Forest; old");
    EXPECT_EQ(t3.Column("K"),3);
    EXPECT_EQ(t3.Column("2"),1);
    FHClassTable t4;
    ASSERT_TRUE(FHReadClassTable("1,5\n2,6\n",t4,err));
    EXPECT_EQ(t4.rows.size(),2u);
    FHClassTable t5;
    EXPECT_FALSE(FHReadClassTable("preset:nothing",t5,err));
    FHClassTable t6;
    EXPECT_FALSE(FHReadClassTable("only",t6,err));
}

TEST(ClassTables, ReclassifyCodesRangesAndDefault)
{
    FHTestInit();
    FHClassTable t;
    std::string err;
    ASSERT_TRUE(FHReadClassTable("from,to,name,v\n0,10,low,1\n10,20,mid,2\n20,30,high,3\n",t,err));
    int namecol = FHClassNameColumn(t,"");
    EXPECT_EQ(namecol,2);
    std::vector<int> vc = FHClassValueColumns(t,"",std::string(),namecol,err);
    ASSERT_EQ(vc.size(),1u);
    std::vector<FHClassRule> rules;
    ASSERT_TRUE(FHClassRules(t,"",vc,namecol,rules,err)) << err;
    MapPtr m = MakeMap(1,6,[](int, int c){ float v[] = {0,9.99f,10,25,30,40}; return v[c]; });
    int un = 0;
    std::vector<GeoMapf *> out = FHReclassify(m.get(),rules,1,-9,un);
    EXPECT_EQ(out[0]->data[0][0],1.0f);
    EXPECT_EQ(out[0]->data[0][1],1.0f);
    EXPECT_EQ(out[0]->data[0][2],2.0f);
    EXPECT_EQ(out[0]->data[0][3],3.0f);
    EXPECT_EQ(out[0]->data[0][4],3.0f);      //(the last range includes its end)
    EXPECT_EQ(out[0]->data[0][5],-9.0f);
    EXPECT_EQ(un,1);
    for(GeoMapf * x : out) delete x;
    std::string names = FHClassNamesText(rules);
    EXPECT_EQ(FHClassNameOf(names,15),"mid");
    EXPECT_EQ(FHClassNameOf(names,99),"");
    EXPECT_EQ(FHClassNameOf("10=Trees;20=Grass",20.0),"Grass");
}

TEST(ClassTables, ToolMakesSeveralMaps)
{
    FHTestInit();
    MapPtr lu = MakeMap(3,3,[](int r, int c){ float v[] = {10,20,30,40,50,60,80,90,77}; return v[r * 3 + c]; });
    TRes r = Tool("ReclassifyByTable",{{"map",lu.get()},{"table",std::string("preset:worldcover")},{"values",std::string("manning,impervious")},{"other",std::string("0.05")}});
    ASSERT_TRUE(r.ok);
    ASSERT_EQ(r.ctx->Outputs().size(),2u);
    EXPECT_NEAR(r.Map(0)->data[0][0],0.12,1e-6);
    EXPECT_NEAR(r.Map(0)->data[2][2],0.05,1e-6);
    EXPECT_NEAR(r.Map(1)->data[1][1],0.7,1e-6);      //(built-up)
    TRes bad = Tool("ReclassifyByTable",{{"map",lu.get()},{"table",std::string("preset:worldcover")},{"values",std::string("nothing")}},false);
    EXPECT_FALSE(bad.ok);
}

// --- design storms -----------------------------------------------------------------------------------------------------

TEST(DesignStorm, ShermanFitRecoversParameters)
{
    FHTestInit();
    std::vector<double> d = {1,3,6,12,24,48,72,120,240}, i;
    for(double t : d) i.push_back(40.0 / std::pow(t + 0.4,0.72));
    FHSherman s = FHFitSherman(d,i);
    EXPECT_NEAR(s.a,40.0,0.5);
    EXPECT_NEAR(s.b,0.4,0.03);
    EXPECT_NEAR(s.n,0.72,0.01);
    EXPECT_GT(s.r2,0.999);
    FHSherman few = FHFitSherman({1,2},{5,4});
    EXPECT_EQ(few.a,10.0);
}

TEST(DesignStorm, ChicagoStormHasTheDepthOfTheIdf)
{
    FHTestInit();
    FHSherman s;
    s.a = 40; s.b = 0.4; s.n = 0.72;
    for(double r : {0.3,0.5,0.7})
    {
        FHDesignStorm d = FHChicagoStorm(s,6.0,1.0,r);
        ASSERT_EQ(d.steps.size(),360u);
        double idf = s.a / std::pow(6.0 + s.b,s.n) * 6.0;
        EXPECT_NEAR(d.total,idf,0.03 * idf) << r;
        //(the peak where it was asked for)
        size_t peak = 0;
        for(size_t k = 0; k < d.steps.size(); k++) if(d.steps[k].intensity > d.steps[peak].intensity) peak = k;
        EXPECT_NEAR((double)(peak) / d.steps.size(),r,0.02);
        EXPECT_NEAR(d.steps.back().cum,d.total,1e-9);
        EXPECT_NEAR(d.peak,d.steps[peak].intensity,1e-9);
    }
    std::string csv = FHDesignStormCsv(FHChicagoStorm(s,1.0,10.0,0.5));
    EXPECT_NE(csv.find("time_min,intensity_mmh,depth_mm,cumulative_mm"),std::string::npos);
    FHChart ch = FHDesignStormChart(FHChicagoStorm(s,1.0,10.0,0.5));
    EXPECT_EQ(ch.series.size(),2u);
    EXPECT_TRUE(ch.series[1].y2);
}

TEST(DesignStorm, IdfFromChartIsConsistent)
{
    FHTestInit();
    FHChart c;
    //(a curve that rises with the duration and crosses another: made to fall, and larger for longer return periods)
    c.Add("10 years",{1,3,6},{5,8,4});
    c.Add("2 years",{1,3,6},{9,3,2});
    auto idf = FHIdfFromChart(c);
    ASSERT_EQ(idf.size(),2u);
    auto & ten = idf[10.0].second;
    auto & two = idf[2.0].second;
    EXPECT_GE(ten[0],ten[1]);
    EXPECT_GE(ten[1],ten[2]);
    for(size_t j = 0; j < 3; j++) EXPECT_GE(ten[j],two[j]);
}

TEST(DesignStorm, ToolWithOwnParameters)
{
    FHTestInit();
    std::string dir = FHTestDir("design_storm");
    TRes r = Tool("DesignStorm",{{"a",50.0},{"b",0.3},{"n",0.7},{"hours",2.0},{"step",10.0},{"peak",0.4},{"file",dir + "/s.csv"}});
    ASSERT_TRUE(r.ok);
    EXPECT_NE(r.ctx->result_text.find("cumulative_mm"),std::string::npos);
    EXPECT_TRUE(std::filesystem::exists(dir + "/s.csv"));
    int lines = 0;
    for(char ch : r.ctx->result_text) if(ch == '\n') lines++;
    EXPECT_EQ(lines,4 + 12);
}

// --- DEM conditioning --------------------------------------------------------------------------------------------------

TEST(DemConditioning, BurnMakesMonotonicBeds)
{
    FHTestInit();
    MapPtr dem(FHTestValley(60,100));
    //(a bump in the bed: a road across the valley)
    for(int r = 0; r < 60; r++) dem->data[r][50] += 3.0f;
    double yc = 450000.0 - 30 * 10.0;
    std::vector<std::vector<std::pair<double,double>>> lines = {{{150005.0,yc},{150995.0,yc}}};
    MapPtr res(dem->GetCopy());
    int n = fhdem::Burn(res.get(),lines,0.5,10.0,"flat","auto");
    EXPECT_GT(n,90);
    int row = 30;
    for(int c = 1; c < 99; c++) EXPECT_LE(res->data[row][c],res->data[row][c - 1] + 1e-4) << c;
    EXPECT_LT(res->data[row][50],dem->data[row][49]);
    //(cells away from the line are not changed)
    EXPECT_EQ(res->data[5][20],dem->data[5][20]);
    //the direction as drawn: from the low end, the bed can not rise, so it stays at the lowest point
    MapPtr res2(dem->GetCopy());
    fhdem::Burn(res2.get(),{{{150995.0,yc},{150005.0,yc}}},0.0,0.0,"flat","drawn");
    EXPECT_LE(res2->data[row][2],dem->data[row][99] + 1e-4);
}

TEST(DemConditioning, VShapeIsDeepestInTheMiddle)
{
    FHTestInit();
    MapPtr dem = MakeMap(41,41,[](int, int){ return 10.0f; });
    double yc = 450000.0 - 20.5 * 10.0;
    fhdem::Burn(dem.get(),{{{150005.0,yc},{150405.0,yc}}},2.0,60.0,"v","auto");
    EXPECT_LT(dem->data[20][20],dem->data[22][20]);
    EXPECT_LT(dem->data[22][20],dem->data[24][20] + 1e-6);
    EXPECT_NEAR(dem->data[20][20],8.0f,0.2f);
}

TEST(DemConditioning, ToolsWithOwnShapes)
{
    FHTestInit();
    std::string dir = FHTestDir("dem_conditioning");
    MapPtr dem(FHTestValley(60,100));
    std::unique_ptr<ShapeFile> river(LoadVector(Lines(dir + "/r.geojson",{{{150005.0,449705.0},{150995.0,449705.0}}},{"\"name\":\"r\""})));
    ASSERT_TRUE(river != nullptr);
    TRes r = Tool("BurnStreams",{{"dem",dem.get()},{"streams",river.get()},{"depth",2.0},{"width",10.0}});
    ASSERT_TRUE(r.ok);
    EXPECT_LT(Sum(r.Map()),Sum(dem.get()));
    std::unique_ptr<ShapeFile> houses(LoadVector(FHTestPolygons(dir + "/h.geojson",{FHTestBand(150100,150200,449800,40)},{12.0})));
    TRes b = Tool("RaiseBuildings",{{"dem",dem.get()},{"buildings",houses.get()},{"attribute",std::string("value")},{"heights",std::string("fixed")},{"height",3.0}});
    ASSERT_TRUE(b.ok);
    ASSERT_EQ(b.ctx->Outputs().size(),2u);
    EXPECT_NEAR(FHTestStatsOf(b.Map(1)).mx,12.0,1e-4);
    double raised = Sum(b.Map(0)) - Sum(dem.get());
    EXPECT_NEAR(raised,Sum(b.Map(1)),1.0);
    TRes f = Tool("RaiseBuildings",{{"dem",dem.get()},{"buildings",houses.get()},{"attribute",std::string("nothing")},{"heights",std::string("fixed")},{"height",4.0}});
    ASSERT_TRUE(f.ok);
    EXPECT_NEAR(FHTestStatsOf(f.Map(1)).mx,4.0,1e-4);
}

TEST(DemConditioning, ExampleDataOfTheApplication)
{
    FHTestInit();
    //(the files of the examples and the feature tests: a river in UTM over the valley)
    std::string d = std::string(FH_TEST_DATA_DIR) + "/examples/data/";
    if(!std::filesystem::exists(d + "valley_dem.tif")) GTEST_SKIP() << "no example data";
    std::unique_ptr<GeoMapf> dem(readRaster(d + "valley_dem.tif"));
    std::unique_ptr<ShapeFile> river(LoadVector(d + "river.geojson"));
    ASSERT_TRUE(dem != nullptr);
    ASSERT_TRUE(river != nullptr);
    TRes r = Tool("BurnStreams",{{"dem",dem.get()},{"streams",river.get()},{"depth",2.0},{"width",10.0}});
    ASSERT_TRUE(r.ok);
    EXPECT_LT(FHTestStatsOf(r.Map()).mn,FHTestStatsOf(dem.get()).mn);
    std::unique_ptr<ShapeFile> houses(LoadVector(d + "buildings.geojson"));
    TRes b = Tool("RaiseBuildings",{{"dem",dem.get()},{"buildings",houses.get()},{"heights",std::string("fixed")},{"height",3.0}});
    ASSERT_TRUE(b.ok);
    EXPECT_GE(FHTestStatsOf(b.Map(1)).mx,3.0);
}

// --- visibility --------------------------------------------------------------------------------------------------------

TEST(Visibility, FlatPlaneAndWall)
{
    FHTestInit();
    MapPtr dem = MakeMap(50,50,[](int, int c){ return c == 30? 50.0f : 0.0f; });
    MapPtr vis(dem->GetCopy0());
    fhvis::Viewshed(dem.get(),25,10,2.0,0.0,0.0,vis.get());
    EXPECT_EQ(vis->data[25][20],1.0f);
    EXPECT_EQ(vis->data[25][30],1.0f);              //(the wall itself)
    EXPECT_EQ(vis->data[25][40],0.0f);              //(behind the wall)
    MapPtr vis2(dem->GetCopy0());
    fhvis::Viewshed(dem.get(),25,10,2.0,0.0,100.0,vis2.get());
    EXPECT_EQ(vis2->data[25][25],0.0f);             //(beyond the distance)
    EXPECT_EQ(vis2->data[25][15],1.0f);
}

TEST(Visibility, SkyViewFactorAndOpenness)
{
    FHTestInit();
    MapPtr flat = MakeMap(30,30,[](int, int){ return 5.0f; });
    MapPtr svf(flat->GetCopy0()), pos(flat->GetCopy0()), neg(flat->GetCopy0());
    fhvis::SkyView(flat.get(),100.0,16,svf.get(),pos.get(),neg.get());
    EXPECT_NEAR(svf->data[15][15],1.0,1e-6);
    EXPECT_NEAR(pos->data[15][15],90.0,1e-4);
    EXPECT_NEAR(neg->data[15][15],90.0,1e-4);
    MapPtr pit = MakeMap(31,31,[](int r, int c){ return (float)(std::hypot(r - 15.0,c - 15.0) * 5.0); });
    MapPtr s2(pit->GetCopy0()), p2(pit->GetCopy0());
    fhvis::SkyView(pit.get(),100.0,16,s2.get(),p2.get(),nullptr);
    EXPECT_LT(s2->data[15][15],0.9);
    EXPECT_LT(p2->data[15][15],60.0);
    MapPtr hill = MakeMap(31,31,[](int r, int c){ return (float)(100.0 - std::hypot(r - 15.0,c - 15.0) * 5.0); });
    MapPtr s3(hill->GetCopy0());
    fhvis::SkyView(hill.get(),100.0,16,s3.get(),nullptr,nullptr);
    EXPECT_NEAR(s3->data[15][15],1.0,1e-6);
}

TEST(Visibility, Tools)
{
    FHTestInit();
    std::string dir = FHTestDir("visibility_tools");
    MapPtr dem(FHTestValley(60,60));
    std::unique_ptr<ShapeFile> obs(LoadVector(FHTestPoints(dir + "/o.geojson",{{150105.0,449705.0},{150405.0,449805.0}},{1,2})));
    TRes v = Tool("Viewshed",{{"dem",dem.get()},{"observers",obs.get()},{"observer_height",2.0}});
    ASSERT_TRUE(v.ok);
    EXPECT_LE(FHTestStatsOf(v.Map()).mx,2.0);
    EXPECT_GE(FHTestStatsOf(v.Map()).mx,1.0);
    TRes outside = Tool("Viewshed",{{"dem",dem.get()},{"x",0.0},{"y",0.0}},false);
    EXPECT_FALSE(outside.ok);
    TRes s = Tool("SkyViewFactor",{{"dem",dem.get()},{"radius",50.0},{"directions",8},{"openness",true}});
    ASSERT_TRUE(s.ok);
    EXPECT_EQ(s.ctx->Outputs().size(),3u);
}

// --- networks ----------------------------------------------------------------------------------------------------------

TEST(Networks, RoutesTimesAndBlocking)
{
    FHTestInit();
    std::string dir = FHTestDir("networks");
    //a ladder: two parallel roads joined at both ends; the lower one is faster
    std::vector<std::vector<std::pair<double,double>>> roads = {
        {{150000,450000},{151000,450000}},{{150000,449000},{151000,449000}},
        {{150000,450000},{150000,449000}},{{151000,450000},{151000,449000}}};
    std::unique_ptr<ShapeFile> net(LoadVector(Lines(dir + "/n.geojson",roads,{"\"maxspeed\":30","\"maxspeed\":100","\"highway\":\"residential\"","\"highway\":\"residential\""})));
    ASSERT_TRUE(net != nullptr);
    fhnet::Graph g;
    std::string err;
    int blocked = 0;
    ASSERT_TRUE(fhnet::Build(net.get(),"drive",nullptr,0.0,g,err,blocked)) << err;
    EXPECT_EQ(g.xy.size(),4u);
    EXPECT_FALSE(g.geographic);
    double d;
    int a = g.Nearest(150010,450010,d), b = g.Nearest(150990,450010,d);
    std::vector<double> t;
    std::vector<int> prev, src;
    fhnet::Dijkstra(g,{a},t,prev,src);
    //top road: 1000 m at 30 km/h = 120 s; around: 1000 m at 30 + 1000 at 100 + 1000 at 30 = 120 + 36 + 120
    EXPECT_NEAR(t[(size_t)(b)],120.0,1e-6);
    fhnet::Graph w;
    fhnet::Build(net.get(),"walk",nullptr,0.0,w,err,blocked);
    fhnet::Dijkstra(w,{w.Nearest(150010,450010,d)},t,prev,src);
    EXPECT_NEAR(t[(size_t)(w.Nearest(150990,450010,d))],1000.0 / (5.0 / 3.6),1e-6);
    //a hazard on the top road: the way around
    MapPtr hz(new GeoMapf(MaskedRaster<float>(200,200,450500.0,149500.0,10.0,-10.0),FHTestWKT(),""));
    for(int r = 0; r < 200; r++) for(int c = 0; c < 200; c++) hz->data[r][c] = (r >= 45 && r <= 55 && c >= 95 && c <= 105)? 1.0f : 0.0f;
    fhnet::Graph h;
    ASSERT_TRUE(fhnet::Build(net.get(),"drive",hz.get(),0.5,h,err,blocked));
    EXPECT_EQ(blocked,1);
    fhnet::Dijkstra(h,{h.Nearest(150010,450010,d)},t,prev,src);
    EXPECT_NEAR(t[(size_t)(h.Nearest(150990,450010,d))],120.0 + 36.0 + 120.0,1e-6);
    EXPECT_NEAR(fhnet::ClassSpeed("Motorway_link"),100.0,1e-12);
    EXPECT_NEAR(fhnet::ClassSpeed("unknown"),30.0,1e-12);
}

TEST(Networks, Tools)
{
    FHTestInit();
    std::string dir = FHTestDir("network_tools");
    std::vector<std::vector<std::pair<double,double>>> roads;
    for(int i = 0; i <= 5; i++) { roads.push_back({{150000.0,450000.0 - i * 200},{151000.0,450000.0 - i * 200}}); roads.push_back({{150000.0 + i * 200,450000.0},{150000.0 + i * 200,449000.0}}); }
    std::unique_ptr<ShapeFile> net(LoadVector(Lines(dir + "/grid.geojson",roads)));
    std::unique_ptr<ShapeFile> shelters(LoadVector(FHTestPoints(dir + "/s.geojson",{{150000.0,450000.0}},{1})));
    std::unique_ptr<ShapeFile> people(LoadVector(FHTestPoints(dir + "/p.geojson",{{150990.0,449010.0},{150390.0,449790.0},{150010.0,449990.0}},{1,2,3})));
    TRes route = Tool("Route",{{"network",net.get()},{"from_x",150000.0},{"from_y",450000.0},{"to_x",151000.0},{"to_y",449000.0}});
    ASSERT_TRUE(route.ok);
    EXPECT_NE(route.ctx->result_text.find("km"),std::string::npos);
    TRes tt = Tool("TravelTime",{{"network",net.get()},{"origins",shelters.get()},{"max_minutes",1.0}});
    ASSERT_TRUE(tt.ok);
    ASSERT_TRUE(tt.Shapes() != nullptr);
    TRes ev = Tool("Evacuation",{{"network",net.get()},{"people",people.get()},{"shelters",shelters.get()},{"mode",std::string("walk")}});
    ASSERT_TRUE(ev.ok);
    ASSERT_EQ(ev.ctx->Outputs().size(),2u);
    EXPECT_NE(ev.ctx->result_text.find("0 can not reach"),std::string::npos) << ev.ctx->result_text;
    ShapeLayer * l = ev.Shapes(0)->GetLayer(0);
    EXPECT_EQ(l->GetFeatureCount(),3);
    //(the farthest person: 2000 m over the grid at 5 km/h = 24 minutes, plus a few meters to the road)
    double t0 = std::atof(l->GetAttributeValue(l->GetAttributeIndex("time_min"),0).c_str());
    EXPECT_NEAR(t0,24.0,0.3);
}

// --- portfolios --------------------------------------------------------------------------------------------------------

TEST(Portfolio, CurvesAndCsv)
{
    FHTestInit();
    auto c = fhport::Curve("residential");
    EXPECT_EQ(fhport::CurveAt(c,0.0),0.0);
    EXPECT_NEAR(fhport::CurveAt(c,0.25),0.125,1e-12);
    EXPECT_NEAR(fhport::CurveAt(c,1.0),0.4,1e-12);
    EXPECT_EQ(fhport::CurveAt(c,20.0),1.0);
    EXPECT_EQ(fhport::CurveAt(c,std::nan("")),0.0);
    auto own = fhport::Curve("1:0.5, 0:0, 2:1");
    EXPECT_NEAR(fhport::CurveAt(own,1.5),0.75,1e-12);
    EXPECT_TRUE(fhport::Curve("none").empty());
    std::string dir = FHTestDir("portfolio_csv");
    {
        std::ofstream f(dir + "/a.csv");
        f << "id;street;number;postcode;city;value\nA;Main street;1;1234 AB;Town;200000\nB;;;;;\n";
        std::ofstream g(dir + "/b.csv");
        f.close();
        g << "name,lat,lon,value\nX,52.1,5.2,1000\n";
    }
    std::vector<fhport::Asset> a, b;
    std::string err;
    ASSERT_TRUE(fhport::ReadCsv(dir + "/a.csv",a,err)) << err;
    ASSERT_EQ(a.size(),2u);
    EXPECT_EQ(a[0].address,"Main street 1, 1234 AB Town");
    EXPECT_EQ(a[0].value,200000.0);
    EXPECT_EQ(a[1].name,"B");
    EXPECT_TRUE(a[1].address.empty());
    ASSERT_TRUE(fhport::ReadCsv(dir + "/b.csv",b,err));
    EXPECT_NEAR(b[0].lon,5.2,1e-12);
    EXPECT_NEAR(b[0].lat,52.1,1e-12);
    auto hz = fhport::ParseHazards("d10.tif|10; dir/d100.tif|100; other");
    ASSERT_EQ(hz.size(),3u);
    EXPECT_EQ(hz[1].rp,100.0);
    EXPECT_EQ(hz[1].label,"d100 (100 y)");
    EXPECT_EQ(hz[2].rp,0.0);
}

TEST(Portfolio, AssessDamageAndExpectedAnnualDamage)
{
    FHTestInit();
    Register();
    std::string dir = FHTestDir("portfolio_assess");
    //depth maps in longitude and latitude: 1 m (10 years) and 2 m (100 years) east of 5.0
    auto make = [&](float depth, const std::string & f)
    {
        GeoMapf m(MaskedRaster<float>(10,20,53.0,4.9,0.01,-0.01),GeoProjection::GetFromEPSG(4326).GetWKT(),"");
        for(int r = 0; r < 10; r++) for(int c = 0; c < 20; c++) m.data[r][c] = c >= 10? depth : 0.0f;
        writeRaster(m,f);
    };
    make(1.0f,dir + "/d10.tif");
    make(2.0f,dir + "/d100.tif");
    std::vector<fhport::Asset> assets(3);
    assets[0].name = "wet"; assets[0].lon = 5.05; assets[0].lat = 52.95; assets[0].value = 100000;
    assets[1].name = "dry"; assets[1].lon = 4.95; assets[1].lat = 52.95;
    assets[2].name = "lost";
    fhport::Result R;
    std::string err;
    ASSERT_TRUE(fhport::Assess(assets,fhport::ParseHazards(dir + "/d10.tif|10; " + dir + "/d100.tif|100"),{{"geocoder","none"},{"value","50000"}},R,err,nullptr)) << err;
    ASSERT_EQ(R.assets.size(),3u);
    EXPECT_NEAR(R.assets[0].hazard[0],1.0,1e-6);
    EXPECT_NEAR(R.assets[0].damage[0],40000.0,1e-6);
    EXPECT_NEAR(R.assets[0].damage[1],60000.0,1e-6);
    //(trapezoid between p 0.01 and 0.1)
    EXPECT_NEAR(R.assets[0].ead,0.5 * (40000.0 + 60000.0) * 0.09,1e-6);
    EXPECT_NEAR(R.assets[1].hazard[0],0.0,1e-9);
    EXPECT_EQ(R.assets[1].value,50000.0);
    EXPECT_TRUE(std::isnan(R.assets[2].hazard[0]));
    EXPECT_NE(R.summary.find("1 exposed"),std::string::npos) << R.summary;
    fhport::Result R2;
    ASSERT_TRUE(fhport::Assess(assets,fhport::ParseHazards(dir + "/d10.tif|10; " + dir + "/d100.tif|100"),{{"geocoder","none"},{"zero_rp","2"}},R2,err,nullptr));
    EXPECT_NEAR(R2.assets[0].ead,0.5 * (40000.0 + 60000.0) * 0.09 + 0.5 * 40000.0 * 0.4,1e-6);
    std::unique_ptr<ShapeFile> layer(fhport::Layer(R));
    EXPECT_EQ(layer->GetLayer(0)->GetFeatureCount(),2);
    fhport::WriteCsv(R,dir + "/r.csv");
    fhport::WriteReport(R,dir + "/r.html","Test <portfolio>");
    std::ifstream h(dir + "/r.html");
    std::string html((std::istreambuf_iterator<char>(h)),std::istreambuf_iterator<char>());
    EXPECT_NE(html.find("Test &lt;portfolio&gt;"),std::string::npos);
    std::vector<fhport::Asset> none;
    EXPECT_FALSE(fhport::Assess(assets,fhport::ParseHazards(dir + "/missing.tif|10"),{{"geocoder","none"}},R,err,nullptr));
}

// --- PyTorch data files ------------------------------------------------------------------------------------------------

TEST(Torch, NpyRoundTrip)
{
    FHTestInit();
    std::string dir = FHTestDir("torch_npy");
    std::vector<float> v(2 * 3 * 4);
    for(size_t i = 0; i < v.size(); i++) v[i] = (float)(i) * 0.5f;
    ASSERT_TRUE(fhtorch::WriteNpy(dir + "/a.npy",{2,3,4},v.data(),"<f4",4));
    std::vector<size_t> shape;
    std::vector<float> back;
    ASSERT_TRUE(fhtorch::ReadNpy(dir + "/a.npy",shape,back));
    ASSERT_EQ(shape.size(),3u);
    EXPECT_EQ(shape[2],4u);
    EXPECT_EQ(back,v);
    //(the header is a multiple of 64 bytes)
    EXPECT_EQ(std::filesystem::file_size(dir + "/a.npy") - v.size() * 4 % 64,std::filesystem::file_size(dir + "/a.npy") - v.size() * 4 % 64);
    EXPECT_EQ((std::filesystem::file_size(dir + "/a.npy") - v.size() * 4) % 64,0u);
    std::vector<float> one = {7};
    ASSERT_TRUE(fhtorch::WriteNpy(dir + "/b.npy",{1},one.data(),"<f4",4));
    ASSERT_TRUE(fhtorch::ReadNpy(dir + "/b.npy",shape,back));
    EXPECT_EQ(shape.size(),1u);
    std::vector<long long> ints = {1,2};
    ASSERT_TRUE(fhtorch::WriteNpy(dir + "/c.npy",{1,2},ints.data(),"<i8",8));
    EXPECT_FALSE(fhtorch::ReadNpy(dir + "/c.npy",shape,back));     //(not float32)
    EXPECT_FALSE(fhtorch::ReadNpy(dir + "/missing.npy",shape,back));
}

TEST(Torch, DatasetOfPatches)
{
    FHTestInit();
    std::string dir = FHTestDir("torch_dataset");
    MapPtr a = MakeMap(100,100,[](int r, int){ return (float)(r); });
    MapPtr b = MakeMap(100,100,[](int, int c){ return (float)(c); });
    MapPtr lab = MakeMap(100,100,[](int r, int c){ return r > c? 1.0f : 0.0f; });
    for(int r = 0; r < 50; r++) for(int c = 0; c < 50; c++) pcr::setMV(lab->data[r][c]);
    std::string err;
    std::string rep = fhtorch::Dataset({a.get(),b.get()},lab.get(),dir,{{"patch","32"},{"stride","32"},{"validation","0.3"}},{"row","col"},err);
    ASSERT_FALSE(rep.empty()) << err;
    std::vector<size_t> shape;
    std::vector<float> x;
    ASSERT_TRUE(fhtorch::ReadNpy(dir + "/train_x.npy",shape,x));
    ASSERT_EQ(shape.size(),4u);
    EXPECT_EQ(shape[1],2u);
    EXPECT_EQ(shape[2],32u);
    size_t ntrain = shape[0];
    size_t nval = 0;
    if(std::filesystem::exists(dir + "/val_x.npy")) { fhtorch::ReadNpy(dir + "/val_x.npy",shape,x); nval = shape[0]; }
    //(9 positions of 32 cells; the one in the corner without labels is left out)
    EXPECT_EQ(ntrain + nval,8u);
    std::ifstream f(dir + "/dataset.json");
    nlohmann::json meta = nlohmann::json::parse(f);
    EXPECT_EQ(meta["task"],"binary");
    EXPECT_EQ(meta["patch"],32);
    EXPECT_TRUE(std::filesystem::exists(dir + "/fh_torch.py"));
    EXPECT_TRUE(fhtorch::Dataset({a.get()},MakeMap(100,100,[](int, int){ return -1.0f; }).get(),dir + "/x",{{"patch","32"},{"min_labels","2"}},{"row"},err).empty());
}

TEST(Torch, GraphOfLines)
{
    FHTestInit();
    std::string dir = FHTestDir("torch_graph");
    std::unique_ptr<ShapeFile> lines(LoadVector(Lines(dir + "/l.geojson",{{{150000,450000},{150100,450000},{150200,450000}},{{150100,450000},{150100,449900}}},{"\"q\":1","\"q\":2"})));
    MapPtr m(FHTestValley(40,40));
    std::string err;
    std::string rep = fhtorch::GraphFromLines(lines.get(),{m.get()},{"z"},dir,"q",{},err);
    ASSERT_FALSE(rep.empty()) << err;
    std::vector<size_t> shape;
    std::vector<float> x;
    ASSERT_TRUE(fhtorch::ReadNpy(dir + "/nodes_x.npy",shape,x));
    EXPECT_EQ(shape[0],4u);          //(the shared vertex is one node)
    EXPECT_EQ(shape[1],3u);          //(z, x, y)
    std::ifstream f(dir + "/graph.json");
    nlohmann::json meta = nlohmann::json::parse(f);
    EXPECT_EQ(meta["edges"],3);
    EXPECT_EQ(meta["labelled"],4);
}

TEST(Torch, ConfigAndScript)
{
    FHTestInit();
    nlohmann::json c = fhtorch::TrainConfig({{"epochs","10"},{"rate","0.001"},{"arch","unet"},{"augment","false"}});
    EXPECT_TRUE(c["epochs"].is_number_integer());
    EXPECT_TRUE(c["rate"].is_number_float());
    EXPECT_EQ(c["arch"],"unet");
    EXPECT_EQ(c["augment"],false);
    std::string s = fhtorch::Script();
    for(const char * k : {"def train(","def predict(","def graph_train(","ARCHS","\"unet\"","\"resunet\"","\"fcn\"","\"pixel\""}) EXPECT_NE(s.find(k),std::string::npos) << k;
    EXPECT_FALSE(fhtorch::Candidates().empty());
    std::string dir = FHTestDir("torch_script");
    fhtorch::PutScript(dir,true);
    {
        std::ofstream f(dir + "/fh_torch.py");
        f << "# edited";
    }
    fhtorch::PutScript(dir,false);
    std::ifstream f(dir + "/fh_torch.py");
    std::string t((std::istreambuf_iterator<char>(f)),std::istreambuf_iterator<char>());
    EXPECT_EQ(t,"# edited");
}

// --- the parsers of online data ----------------------------------------------------------------------------------------

TEST(OnlineData, AwsRegistryYaml)
{
    FHTestInit();
    const char * y = R"(Name: ERA5 reanalysis
Description: |
  The fifth generation
  ECMWF reanalysis.
Documentation: https://example.org
Contact: x
UpdateFrequency: Monthly
Tags:
  - climate
  - weather
License: CC-BY-4.0
Resources:
  - Description: Zarr store
    ARN: arn:aws:s3:::era5-pds
    Region: us-east-1
    Type: S3 Bucket
  - Description: Notifications
    ARN: arn:aws:sns:us-east-1:1:x
    Region: us-east-1
    Type: SNS Topic
DataAtWork:
  Tutorials:
    - Title: t
)";
    fhod::AwsDataset d = fhod::ParseAwsYaml(y);
    EXPECT_EQ(d.name,"ERA5 reanalysis");
    EXPECT_EQ(d.description,"The fifth generation ECMWF reanalysis.");
    EXPECT_EQ(d.license,"CC-BY-4.0");
    EXPECT_EQ(d.update,"Monthly");
    ASSERT_EQ(d.tags.size(),2u);
    EXPECT_EQ(d.tags[1],"weather");
    ASSERT_EQ(d.resources.size(),2u);
    EXPECT_EQ(d.Bucket(),"era5-pds");
    EXPECT_EQ(d.resources[0].region,"us-east-1");
    EXPECT_EQ(d.resources[1].type,"SNS Topic");
    EXPECT_EQ(d.Bucket(1),"");
}

TEST(OnlineData, S3Listing)
{
    const char * xml = R"(<?xml version="1.0"?><ListBucketResult><Name>b</Name><Prefix>data/</Prefix>
<Contents><Key>data/</Key><Size>0</Size></Contents>
<Contents><Key>data/a.tif</Key><LastModified>x</LastModified><Size>1234</Size></Contents>
<Contents><Key>data/b.nc</Key><Size>99</Size></Contents>
<CommonPrefixes><Prefix>data/2024/</Prefix></CommonPrefixes><CommonPrefixes><Prefix>data/2025/</Prefix></CommonPrefixes>
<NextContinuationToken>abc==</NextContinuationToken></ListBucketResult>)";
    std::vector<fhod::S3Entry> e;
    std::string next;
    fhod::ParseS3List(xml,"data/",e,next);
    ASSERT_EQ(e.size(),4u);
    EXPECT_TRUE(e[0].dir);
    EXPECT_EQ(e[1].key,"data/2025/");
    EXPECT_EQ(e[2].key,"data/a.tif");
    EXPECT_EQ(e[2].size,1234.0);
    EXPECT_EQ(next,"abc==");
    std::vector<fhod::S3Entry> e2;
    fhod::ParseS3List("<ListBucketResult></ListBucketResult>","",e2,next);
    EXPECT_TRUE(e2.empty());
    EXPECT_TRUE(next.empty());
    EXPECT_EQ(fhod::S3Https("bucket","eu-west-1","a/b.tif"),"https://bucket.s3.eu-west-1.amazonaws.com/a/b.tif");
}

TEST(OnlineData, ForecastIndexes)
{
    FHTestInit();
    std::string ec = "{\"param\": \"2t\", \"levtype\": \"sfc\", \"_offset\": 0, \"_length\": 100}\n"
                     "{\"param\": \"tp\", \"levtype\": \"sfc\", \"_offset\": 100, \"_length\": 50}\n"
                     "{\"param\": \"t\", \"levtype\": \"pl\", \"levelist\": \"850\", \"_offset\": 150, \"_length\": 70}\n"
                     "not json\n";
    std::vector<std::pair<long long,long long>> r;
    std::vector<std::string> got;
    fhod::ParseIndex(ec,false,{"tp","t:pl:850"},r,got);
    ASSERT_EQ(r.size(),2u);
    EXPECT_EQ(r[0],std::make_pair(100LL,149LL));
    EXPECT_EQ(r[1],std::make_pair(150LL,219LL));
    EXPECT_EQ(got[1],"t:pl:850");
    std::string gfs = "1:0:d=2026111900:PRMSL:mean sea level:anl:\n2:1000:d=2026111900:TMP:2 m above ground:anl:\n3:2500:d=2026111900:APCP:surface:0-6 hour acc fcst:\n";
    r.clear(); got.clear();
    fhod::ParseIndex(gfs,true,{"TMP:2 m above ground","APCP"},r,got);
    ASSERT_EQ(r.size(),2u);
    EXPECT_EQ(r[0],std::make_pair(1000LL,2499LL));
    EXPECT_EQ(r[1].first,2500LL);
    EXPECT_EQ(r[1].second,-1LL);
    EXPECT_EQ(fhod::EcmwfUrl("https://data.ecmwf.int/forecasts","ifs","20261119",12,24),"https://data.ecmwf.int/forecasts/20261119/12z/ifs/0p25/oper/20261119120000-24h-oper-fc");
    EXPECT_NE(fhod::EcmwfUrl("b","ifs","20261119",6,3).find("/scda/"),std::string::npos);
    EXPECT_EQ(fhod::GfsUrl("20261119",6,3),"https://noaa-gfs-bdp-pds.s3.amazonaws.com/gfs.20261119/06/atmos/gfs.t06z.pgrb2.0p25.f003");
}

TEST(OnlineData, StacItems)
{
    FHTestInit();
    nlohmann::json j = nlohmann::json::parse(R"({"type":"FeatureCollection","features":[
     {"id":"S2A_1","collection":"sentinel-2-l2a","bbox":[4,51,5,52],"properties":{"datetime":"2024-06-01T10:00:00Z","eo:cloud_cover":12.5},
      "assets":{"B04":{"href":"https://x.blob.core.windows.net/a/B04.tif","type":"image/tiff; application=geotiff; profile=cloud-optimized","title":"Red"},
                "thumbnail":{"href":"https://x/t.png","type":"image/png"}}},
     {"id":"S2A_2","collection":"sentinel-2-l2a","properties":{"datetime":null,"start_datetime":"2024-06-02T00:00:00Z","eo:cloud_cover":80}}]})");
    auto items = fhod::ItemsFromJson(j,"planetary-computer",-1);
    ASSERT_EQ(items.size(),2u);
    EXPECT_EQ(items[0].key,"planetary-computer|sentinel-2-l2a|S2A_1");
    EXPECT_EQ(items[0].cloud,12.5);
    EXPECT_EQ(items[1].datetime,"2024-06-02T00:00:00Z");
    EXPECT_NEAR(items[0].bbox.GetMaxY(),52.0,1e-12);
    auto low = fhod::ItemsFromJson(j,"pc",50);
    EXPECT_EQ(low.size(),1u);
    fhod::StacItem it;
    ASSERT_TRUE(fhod::ItemOf("planetary-computer|sentinel-2-l2a|S2A_1",it));
    auto assets = fhod::Assets(it);
    ASSERT_EQ(assets.size(),2u);
    EXPECT_TRUE(fhod::IsCog(it.raw["assets"]["B04"]));
    EXPECT_FALSE(fhod::IsCog(it.raw["assets"]["thumbnail"]));
    std::string err;
    EXPECT_EQ(fhod::AssetUrl(it,"s3://bucket/key/a.tif",err),"https://bucket.s3.amazonaws.com/key/a.tif");
    EXPECT_TRUE(fhod::FindCatalog("earth-search") != nullptr);
    EXPECT_TRUE(fhod::FindCatalog("nothing") == nullptr);
    EXPECT_EQ(fhod::UrlEncode("a b/é"),"a%20b%2F%C3%A9");
}

TEST(OnlineData, SensorThings)
{
    FHTestInit();
    nlohmann::json j = nlohmann::json::parse(R"({"value":[{"location":{"type":"Point","coordinates":[2.35,48.85]},"Things":[{"@iot.id":7,"name":"Paris gauge",
      "Datastreams":[{"@iot.id":70,"name":"level","unitOfMeasurement":{"symbol":"m"},"ObservedProperty":{"name":"Water level"},
         "Observations":[{"phenomenonTime":"2026-11-19T10:00:00Z","result":2.5}]},
       {"@iot.id":71,"name":"flow","unitOfMeasurement":{"name":"cubic meter per second"},"ObservedProperty":{"name":"Discharge"},"Observations":[]}]}]},
      {"location":{"geometry":{"type":"Point","coordinates":[3,49]}},"Things":[{"@iot.id":8,"name":"Other","Datastreams":[{"@iot.id":80,"ObservedProperty":{"name":"Water level"},"Observations":[{"result":"1.25"}]}]}]}]})");
    fhsens::Provider p{"x","X","sensorthings","https://s/v1.1",""};
    std::vector<fhsens::Reading> r;
    fhsens::ParseSensorThings(j,p,"",r);
    ASSERT_EQ(r.size(),3u);
    EXPECT_EQ(r[0].station,"Paris gauge");
    EXPECT_EQ(r[0].quantity,"Water level");
    EXPECT_EQ(r[0].value,2.5);
    EXPECT_EQ(r[0].unit,"m");
    EXPECT_EQ(r[0].series,"https://s/v1.1/Datastreams(70)");
    EXPECT_TRUE(std::isnan(r[1].value));
    EXPECT_EQ(r[1].unit,"cubic meter per second");
    EXPECT_EQ(r[2].lon,3.0);
    EXPECT_EQ(r[2].value,1.25);
    std::vector<fhsens::Reading> f;
    fhsens::ParseSensorThings(j,p,"level",f);
    EXPECT_EQ(f.size(),2u);
}

TEST(OnlineData, EnvironmentAgencyPegelonlineUsgs)
{
    FHTestInit();
    nlohmann::json m = nlohmann::json::parse(R"({"items":[{"@id":"http://e/id/measures/1-level","stationReference":"S1","label":"m","parameter":"level","parameterName":"Water Level","qualifier":"Stage","unitName":"m",
       "latestReading":{"dateTime":"2026-11-19T10:00:00Z","value":3.2}},{"@id":"x","stationReference":"S9","parameterName":"Flow","latestReading":{"value":1}}]})");
    nlohmann::json st = nlohmann::json::parse(R"({"items":[{"stationReference":"S1","label":"Bridge","lat":51.5,"long":-0.1,"stageScale":{"typicalRangeHigh":3.0}}]})");
    fhsens::Provider ea{"ea","EA","ea","https://e",""};
    auto r = fhsens::ParseEA(m,st,ea,"");
    ASSERT_EQ(r.size(),1u);       //(the second station has no place)
    EXPECT_EQ(r[0].station,"Bridge");
    EXPECT_EQ(r[0].quantity,"Water Level (Stage)");
    EXPECT_EQ(r[0].high,3.0);
    EXPECT_GT(r[0].value,r[0].high);
    nlohmann::json pg = nlohmann::json::parse(R"([{"uuid":"u1","longname":"KOELN","longitude":6.96,"latitude":50.94,"water":{"longname":"RHEIN"},
        "timeseries":[{"shortname":"W","longname":"WASSERSTAND ROHDATEN","unit":"cm","currentMeasurement":{"timestamp":"2026-11-19T10:00:00+01:00","value":345.0}},
                      {"shortname":"Q","longname":"ABFLUSS","unit":"m3/s","currentMeasurement":{"value":1800}}]},
        {"uuid":"u2","longname":"FAR","longitude":13.0,"latitude":54.0,"timeseries":[]}])");
    fhsens::Provider po{"pegelonline","P","pegelonline","https://p",""};
    auto rp = fhsens::ParsePegel(pg,po,BoundingBox(6,8,50,52),"wasserstand");
    ASSERT_EQ(rp.size(),1u);
    EXPECT_EQ(rp[0].station,"KOELN (RHEIN)");
    EXPECT_EQ(rp[0].value,345.0);
    EXPECT_EQ(rp[0].series,"https://p/stations/u1/W");
    EXPECT_EQ(fhsens::ParsePegel(pg,po,BoundingBox(6,8,50,52),"").size(),2u);
    nlohmann::json us = nlohmann::json::parse(R"({"type":"FeatureCollection","features":[{"type":"Feature","geometry":{"type":"Point","coordinates":[-77.0,38.9]},
        "properties":{"monitoring_location_id":"USGS-01646500","parameter_code":"00060","value":"5230","unit_of_measure":"ft^3/s","time":"2026-11-19T10:00:00Z"}}]})");
    fhsens::Provider uo{"usgs","U","usgs","https://u",""};
    auto ru = fhsens::ParseUsgs(us,uo,"00060");
    ASSERT_EQ(ru.size(),1u);
    EXPECT_EQ(ru[0].quantity,"Discharge");
    EXPECT_EQ(ru[0].value,5230.0);
    EXPECT_EQ(ru[0].lat,38.9);
    EXPECT_NE(ru[0].series.find("USGS-01646500"),std::string::npos);
    EXPECT_NE(fhsens::Wkt(BoundingBox(1,2,3,4)).find("POLYGON((1.000000 3.000000"),std::string::npos);
    EXPECT_TRUE(fhsens::FindProvider("pegelonline") != nullptr);
}
