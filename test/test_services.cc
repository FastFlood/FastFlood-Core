// unit tests of the services of scripts and their algorithms: schedules (when of times), distributions and return
// periods, data assimilation (EnKF, ES-MDA, Kalman smoothing, particles), networks and floods (impact, topology,
// components, origin-destination matrix), PatchMatch (gaps with texture, displacement), text in any language (UTF-8),
// isosurfaces of 3D fields, and the web server (tiles, WMS, OGC API Features, dashboards, handlers, tokens) with
// downloads from it
#include <gtest/gtest.h>
#include <map>
#include <any>
#include <random>
#include <thread>
#include <fstream>
#include <filesystem>
#include <iostream>
#include "test_helpers.h"
#include "io/iogdalshape.h"
#include "visualization/fhgisanalysis.h"
#include "visualization/fhscheduler.h"
#include "visualization/fhdistributions.h"
#include "visualization/fhassim.h"
#include "visualization/fhnetworkimpact.h"
#include "visualization/fhpatchmatch.h"
#include "visualization/fhunicode.h"
#include "visualization/fh3dscript.h"
#include "visualization/fhserver.h"
#include "visualization/fhopendata.h"
#include "visualization/fhonnx.h"
#include "visualization/fhcopernicus.h"

namespace
{

using MapPtr = std::unique_ptr<GeoMapf>;

MapPtr Make(int rows, int cols, const std::function<float(int,int)> & f, double dx = 10.0)
{
    MapPtr m(new GeoMapf(MaskedRaster<float>(rows,cols,450000.0,150000.0,dx,-dx),FHTestWKT(),""));
    for(int r = 0; r < rows; r++) for(int c = 0; c < cols; c++) m->data[r][c] = f(r,c);
    return m;
}
struct TRes
{
    std::unique_ptr<ToolContext> ctx;
    bool ok = false;
    GeoMapf * Map(size_t i = 0) const { auto o = ctx->Outputs(); return i < o.size()? o[i]->As<GeoMapf>() : nullptr; }
    ShapeFile * Shapes(size_t i = 0) const { auto o = ctx->Outputs(); return i < o.size()? o[i]->As<ShapeFile>() : nullptr; }
};
TRes Tool(const std::string & id, std::map<std::string,std::any> args, bool expect_ok = true)
{
    static bool done = false;
    if(!done) { done = true; FHTestInit(); RegisterDefaultDataTypes(); FHRegisterGisTools(); }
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
int Features(ShapeFile * s) { int n = 0; for(int i = 0; s && i < s->GetLayerCount(); i++) n += s->GetLayer(i)->GetFeatureCount(); return n; }
double Attr(ShapeFile * s, const std::string & a, int f) { ShapeLayer * l = s->GetLayer(0); return std::atof(l->GetAttributeValue(l->GetAttributeIndex(a),f).c_str()); }
std::time_t At(int y, int mo, int d, int h, int mi) { std::tm t{}; t.tm_year = y - 1900; t.tm_mon = mo - 1; t.tm_mday = d; t.tm_hour = h; t.tm_min = mi; t.tm_isdst = -1; return std::mktime(&t); }

} // namespace

// --- schedules ---------------------------------------------------------------------------------------------------------------

TEST(Schedules, WhenAndTheNextTime)
{
    using namespace fhsched;
    std::string err;
    When w;
    std::time_t t0 = At(2026,11,23,10,7);           // a Monday
    ASSERT_TRUE(Parse("every 15 min",w,err)) << err;
    EXPECT_EQ(Next(w,t0,0,t0),At(2026,11,23,10,15));
    ASSERT_TRUE(Parse("daily 06:00",w,err));
    EXPECT_EQ(Next(w,t0,0,t0),At(2026,11,24,6,0));
    ASSERT_TRUE(Parse("mon,thu 18:30",w,err));
    EXPECT_EQ(Next(w,t0,0,t0),At(2026,11,23,18,30));
    EXPECT_EQ(Next(w,At(2026,11,23,19,0),0,t0),At(2026,11,26,18,30));
    ASSERT_TRUE(Parse("weekdays 07:00",w,err));
    EXPECT_EQ(Next(w,At(2026,11,27,8,0),0,t0),At(2026,11,30,7,0));    // Friday -> Monday
    ASSERT_TRUE(Parse("4x per day",w,err));
    EXPECT_EQ(Next(w,t0,0,t0),At(2026,11,23,12,0));
    ASSERT_TRUE(Parse("hourly :15",w,err));
    EXPECT_EQ(Next(w,t0,0,t0),At(2026,11,23,10,15));
    ASSERT_TRUE(Parse("monthly 1 08:00",w,err));
    EXPECT_EQ(Next(w,t0,0,t0),At(2026,12,1,8,0));
    ASSERT_TRUE(Parse("cron 30 */6 * * 1-5",w,err)) << err;
    EXPECT_EQ(Next(w,t0,0,t0),At(2026,11,23,12,30));
    ASSERT_TRUE(Parse("once 2030-01-02 03:04",w,err));
    EXPECT_EQ(Next(w,t0,0,t0),At(2030,1,2,3,4));
    EXPECT_EQ(Next(w,At(2030,1,3,0,0),0,t0),0);
    ASSERT_TRUE(Parse("every 90 min",w,err));
    EXPECT_EQ(Next(w,t0,0,t0),t0 + 5400);
    EXPECT_EQ(Next(w,t0 + 6000,t0 + 5400,t0),t0 + 10800);
    ASSERT_TRUE(Parse("daily 06:00 and daily 18:30",w,err));
    EXPECT_EQ(Next(w,t0,0,t0),At(2026,11,23,18,30));
    EXPECT_FALSE(Parse("sometimes",w,err));
    EXPECT_FALSE(Parse("cron 61 * * * *",w,err));
    EXPECT_FALSE(Parse("daily 25:00",w,err));
}

// --- distributions ---------------------------------------------------------------------------------------------------------

TEST(Distributions, FitQuantilesAndReturnPeriods)
{
    using namespace fhdist;
    std::string err;
    //samples of a GEV (location 100, scale 20, shape 0.1) fitted back with L-moments
    Dist truth{"gev",{100.0,20.0,0.1},true};
    std::mt19937 rng(5);
    std::uniform_real_distribution<double> U(0.0,1.0);
    std::vector<double> x;
    for(int i = 0; i < 5000; i++) x.push_back(Quantile(truth,U(rng)));
    Dist g = Fit("gev",x,err);
    ASSERT_TRUE(g.ok) << err;
    EXPECT_NEAR(g.p[0],100.0,2.0);
    EXPECT_NEAR(g.p[1],20.0,1.5);
    EXPECT_NEAR(g.p[2],0.1,0.05);
    EXPECT_NEAR(ReturnLevel(g,100.0),ReturnLevel(truth,100.0),0.06 * ReturnLevel(truth,100.0));
    EXPECT_NEAR(ReturnPeriod(g,ReturnLevel(g,50.0)),50.0,1e-6);
    //the cdf and the quantile are each other's inverse for every distribution
    for(const std::string & n : All())
    {
        std::vector<double> pos;
        for(double v : x) pos.push_back(std::max(1.0,v));
        Dist d = Fit(n,pos,err);
        ASSERT_TRUE(d.ok) << n << ": " << err;
        for(double q : {0.01,0.3,0.5,0.9,0.999})
        {
            double v = Quantile(d,q);
            EXPECT_NEAR(Cdf(d,v),q,1e-5) << n << " " << q;
        }
        //(the density is the derivative of the cdf)
        double v = Quantile(d,0.6), h = 1e-4 * std::max(1.0,std::fabs(v));
        EXPECT_NEAR(Pdf(d,v),(Cdf(d,v + h) - Cdf(d,v - h)) / (2 * h),1e-3 * std::max(1e-3,Pdf(d,v)) + 1e-6) << n;
    }
    //Gumbel by L-moments: scale l2 / ln 2
    std::vector<double> gm = {45.2,63.4,37.8,45.1,39.3,58.6,33.2,31.0,44.5,50.8,56.9,47.5,55.7,41.0,27.0,31.5,27.4,39.0,44.2,39.8};
    Dist gu = Fit("gumbel",gm,err);
    double l1, l2, t3, t4;
    ASSERT_TRUE(LMoments(gm,l1,l2,t3,t4));
    EXPECT_NEAR(gu.p[1],l2 / std::log(2.0),1e-9);
    //the comparison puts a fitting distribution first; the GEV data: AIC of gev below that of normal
    std::vector<Compared> c = Compare(x,{"normal","gev","gumbel"});
    ASSERT_EQ(c.size(),3u);
    EXPECT_NE(c[0].d.name,"normal");
    EXPECT_GT(c[0].g.ppcc,0.99);
    //bounds contain the level of the fit
    std::vector<double> lo, hi;
    ASSERT_TRUE(Bounds("gumbel",gm,{10.0,100.0},0.9,300,1,lo,hi,err)) << err;
    EXPECT_LT(lo[1],ReturnLevel(gu,100.0));
    EXPECT_GT(hi[1],ReturnLevel(gu,100.0));
    EXPECT_FALSE(Fit("lognormal",{1.0,-2.0,3.0,4.0},err).ok);
    EXPECT_FALSE(Fit("nonsense",x,err).ok);
    //a joint histogram counts every pair once
    double a0, a1, b0, b1;
    std::vector<double> h = Histogram2D({0,1,2,3,4},{4,3,2,1,0},5,5,a0,a1,b0,b1);
    double total = 0;
    for(double v : h) total += v;
    EXPECT_EQ(total,5.0);
    EXPECT_EQ(h[(size_t)(0) * 5 + 0],1.0);      // (x low, y high: top left)
}

// --- assimilation ------------------------------------------------------------------------------------------------------------

TEST(Assimilation, KalmanUpdatesSmoothingAndParticles)
{
    using namespace fhassim;
    //one state N(0, 1) observed as 1 with variance 1: the posterior has mean 0.5 and variance 0.5
    int N = 4000;
    std::mt19937 rng(3);
    std::normal_distribution<double> nd(0.0,1.0);
    Mat X(1,N), HX(1,N);
    for(int j = 0; j < N; j++) { X(0,j) = nd(rng); HX(0,j) = X(0,j); }
    Vec y(1), sd(1);
    y << 1.0; sd << 1.0;
    Mat Xa = EnKF(X,HX,y,sd,rng);
    double m = Xa.mean(), v = (Xa.array() - m).square().sum() / (N - 1);
    EXPECT_NEAR(m,0.5,0.05);
    EXPECT_NEAR(v,0.5,0.05);
    //ES-MDA: two parameters of a linear model with 3 observations
    auto model = [](const std::vector<double> & p){ return std::vector<double>{p[0] + p[1],p[0] - p[1],2 * p[0]}; };
    Mat ens;
    std::string err;
    ASSERT_TRUE(EsMda(model,{0.0,0.0},{5.0,5.0},{4.0,0.0,4.0},{0.05,0.05,0.05},200,4,1,ens,err)) << err;
    EXPECT_NEAR(ens.row(0).mean(),2.0,0.05);
    EXPECT_NEAR(ens.row(1).mean(),2.0,0.05);
    //a noisy level with a gap: smoothed near the level, the gap filled
    std::vector<double> s, xs, ps;
    for(int t = 0; t < 200; t++) s.push_back((t >= 80 && t < 100)? NAN : 5.0 + 0.5 * nd(rng));
    KalmanSmooth(s,1e-4,0.25,xs,ps);
    for(int t = 80; t < 100; t++) EXPECT_NEAR(xs[(size_t)(t)],5.0,0.25);
    //particles: the member that predicts the observation gets most weight
    std::vector<double> w = ParticleWeights({0.0,1.0,5.0},3,{1.0},{0.3});
    EXPECT_NEAR(w[0] + w[1] + w[2],1.0,1e-12);
    EXPECT_GT(w[1],w[0]);
    EXPECT_GT(w[0],w[2]);
    std::vector<int> keep = Resample({0.0,1.0,0.0},1);
    for(int k : keep) EXPECT_EQ(k,1);
    EXPECT_NEAR(EffectiveSize({0.25,0.25,0.25,0.25}),4.0,1e-12);
}

// --- networks and floods -----------------------------------------------------------------------------------------------------

namespace
{
// a grid of roads (every 100 m, 5 x 5 junctions) from x 150000 to 150400, y 449600 to 450000
std::unique_ptr<ShapeFile> Roads()
{
    ShapeLayer * l = nullptr;
    std::unique_ptr<ShapeFile> s(fhgis::NewLayer(FHTestWKT(),{"maxspeed"},l));
    for(int i = 0; i < 5; i++)
    {
        int f = fhgis::AddLine(l,{{150000.0,450000.0 - 100.0 * i},{150400.0,450000.0 - 100.0 * i}});
        l->SetFeatureAttribute(f,"maxspeed",36.0);
        f = fhgis::AddLine(l,{{150000.0 + 100.0 * i,450000.0},{150000.0 + 100.0 * i,449600.0}});
        l->SetFeatureAttribute(f,"maxspeed",36.0);
    }
    return s;
}
}

TEST(Networks, FloodImpactTopologyComponentsAndMatrix)
{
    std::unique_ptr<ShapeFile> lines = Roads();
    //topology: the lines only meet where they cross; split there they make a network of 25 junctions
    TRes top = Tool("NetworkTopology",{{"lines",lines.get()},{"split_crossings",true}});
    ASSERT_TRUE(top.ok);
    EXPECT_GE(Features(top.Shapes(0)),36);
    EXPECT_NE(top.ctx->result_text.find("(0 dead ends)"),std::string::npos) << top.ctx->result_text;
    TRes top2 = Tool("NetworkTopology",{{"lines",lines.get()},{"split_crossings",false}});
    //(without: only where ends touch, the corners and the ends on the outer lines)
    EXPECT_LT(Features(top2.Shapes(0)),Features(top.Shapes(0)));
    ShapeFile * roads = top.Shapes(0);
    //a flood over the column x 150180 to 150220: the north-south road at 150200 and the crossings on it
    MapPtr flood = Make(41,41,[](int, int c){ return (c >= 18 && c < 22)? 1.0f : 0.0f; });
    ShapeLayer * l = nullptr;
    std::unique_ptr<ShapeFile> places(fhgis::NewLayer(FHTestWKT(),{"people"},l));
    int f = fhgis::AddPoint(l,150010.0,449790.0); l->SetFeatureAttribute(f,"people",10.0);   // west, with the hospital
    f = fhgis::AddPoint(l,150390.0,449790.0); l->SetFeatureAttribute(f,"people",20.0);       // east: cut off
    f = fhgis::AddPoint(l,150200.0,449790.0); l->SetFeatureAttribute(f,"people",5.0);        // in the flood
    std::unique_ptr<ShapeFile> fac(fhgis::NewLayer(FHTestWKT(),{},l));
    fhgis::AddPoint(l,150000.0,450000.0);
    TRes t = Tool("NetworkFloodImpact",{{"roads",roads},{"hazard",flood.get()},{"threshold",0.3},{"places",places.get()},{"facilities",fac.get()},{"people",std::string("people")}});
    ASSERT_TRUE(t.ok);
    ShapeFile * p = t.Shapes(1);
    ASSERT_TRUE(p != nullptr);
    EXPECT_EQ(Attr(p,"state",0),0.0);
    EXPECT_EQ(Attr(p,"state",1),2.0);
    EXPECT_EQ(Attr(p,"state",2),3.0);
    EXPECT_GT(Attr(p,"time_before",1),0.0);
    EXPECT_EQ(Attr(p,"time_after",1),-1.0);
    EXPECT_NE(t.ctx->result_text.find("10 reachable, 0 slower, 20 cut off, 5 flooded"),std::string::npos) << t.ctx->result_text;
    EXPECT_NE(t.ctx->result_text.find("in 2 parts"),std::string::npos) << t.ctx->result_text;
    //(every closed road is deep, every open road is dry)
    ShapeFile * r = t.Shapes(0);
    int cut = 0;
    for(int i = 0; i < Features(r); i++)
    {
        if(Attr(r,"cut",i) > 0) { cut++; EXPECT_GT(Attr(r,"depth_max",i),0.3); }
        else EXPECT_LE(Attr(r,"depth_max",i),0.3);
    }
    EXPECT_GT(cut,0);
    //components: one network before the flood
    TRes comp = Tool("NetworkComponents",{{"lines",roads}});
    EXPECT_EQ(comp.ctx->result_text,"1 connected parts");
    //an origin-destination matrix: from the north-west corner to the east place, 400 m east and 200 m south
    TRes od = Tool("NetworkODMatrix",{{"roads",roads},{"origins",fac.get()},{"destinations",places.get()}});
    ASSERT_TRUE(od.ok);
    EXPECT_EQ(Features(od.Shapes(0)),3);
    EXPECT_NEAR(Attr(od.Shapes(0),"km",1),0.6,0.011);
    EXPECT_GT(Attr(od.Shapes(0),"time_min",1),0.0);
    //and with the flood: the east place can not be reached
    TRes od2 = Tool("NetworkODMatrix",{{"roads",roads},{"origins",fac.get()},{"destinations",places.get()},{"hazard",flood.get()}});
    ASSERT_TRUE(od2.ok);
    EXPECT_LT(Features(od2.Shapes(0)),3);
}

// --- PatchMatch --------------------------------------------------------------------------------------------------------------

TEST(PatchMatch, TextureFillsGapsAndShiftsAreFound)
{
    //stripes with a square gap: filled with stripes (not with their mean)
    int R = 64, C = 64;
    MapPtr img = Make(R,C,[](int r, int c){ return ((c / 3) % 2)? 10.0f : 0.0f; });
    for(int r = 24; r < 40; r++) for(int c = 24; c < 40; c++) pcr::setMV(img->data[r][c]);
    TRes t = Tool("InpaintPatches",{{"map",img.get()},{"patch",7.0},{"iterations",6.0}});
    ASSERT_TRUE(t.ok);
    GeoMapf * o = t.Map(0);
    double err = 0, mean_err = 0;
    for(int r = 24; r < 40; r++) for(int c = 24; c < 40; c++)
    {
        double truth = ((c / 3) % 2)? 10.0 : 0.0;
        err += std::fabs(o->data[r][c] - truth);
        mean_err += std::fabs(5.0 - truth);
    }
    EXPECT_LT(err,0.35 * mean_err);
    //a texture moved 3 columns east and 2 rows south: dx 30 m, dy -20 m
    std::mt19937 rng(2);
    std::normal_distribution<float> nd(0.0f,1.0f);
    std::vector<float> tex((size_t)(R + 10) * (C + 10));
    for(float & v : tex) v = nd(rng);
    auto smooth = [&](int r, int c){ float s = 0; for(int a = 0; a < 2; a++) for(int b = 0; b < 2; b++) s += tex[(size_t)(r + a) * (C + 10) + c + b]; return s; };
    MapPtr a = Make(R,C,[&](int r, int c){ return smooth(r + 5,c + 5); });
    MapPtr b = Make(R,C,[&](int r, int c){ return smooth(r + 5 - 2,c + 5 - 3); });
    TRes d = Tool("PatchDisplacement",{{"before",a.get()},{"after",b.get()},{"patch",9.0},{"max_shift",8.0}});
    ASSERT_TRUE(d.ok);
    int good = 0, n = 0;
    for(int r = 16; r < 48; r++) for(int c = 16; c < 48; c++) { n++; if(std::fabs(d.Map(0)->data[r][c] - 30.0f) < 0.1f && std::fabs(d.Map(1)->data[r][c] + 20.0f) < 0.1f) good++; }
    EXPECT_GT(good,(int)(0.95 * n));
    EXPECT_GT(d.Map(3)->data[32][32],0.95f);
}

// a valley with a channel and a square gap over it: filled without new depressions, the channel carried through
TEST(PatchMatch, TerrainGapsDrainAndChannelsContinue)
{
    int R = 96, C = 96;
    std::mt19937 rng(5);
    std::normal_distribution<float> nd(0.0f,0.3f);
    std::vector<float> rough((size_t)(R) * C);
    for(float & v : rough) v = nd(rng);
    //(slopes down to the south and to a channel in the middle column, 2 m deep; a little roughness)
    auto zf = [&](int r, int c){ float z = 100.0f - 0.2f * r + 0.15f * std::fabs((float)(c - 48)); if(std::abs(c - 48) <= 1) z -= 2.0f; return z + 0.05f * rough[(size_t)(r) * C + c]; };
    MapPtr dem = Make(R,C,zf);
    for(int r = 30; r < 60; r++) for(int c = 30; c < 66; c++) pcr::setMV(dem->data[r][c]);
    TRes t = Tool("InpaintTerrain",{{"dem",dem.get()},{"channel_cells",200.0},{"seed",3.0}});
    ASSERT_TRUE(t.ok) << t.ctx->error;
    GeoMapf * o = t.Map(0);
    //every cell of the gap has a neighbour that is not higher than it, down to the edge of the gap: no pits
    int pits = 0;
    for(int r = 30; r < 60; r++) for(int c = 30; c < 66; c++)
    {
        float z = o->data[r][c];
        ASSERT_FALSE(pcr::isMV(z));
        bool lower = false;
        for(int a = -1; a <= 1; a++) for(int b = -1; b <= 1; b++) if((a || b) && o->data[r + a][c + b] <= z) lower = true;
        if(!lower) pits++;
    }
    EXPECT_EQ(pits,0);
    //the channel goes on through the gap: in the middle of the gap the lowest cell of the row is near column 48
    for(int r : {38,45,52})
    {
        int best = 30;
        for(int c = 30; c < 66; c++) if(o->data[r][c] < o->data[r][best]) best = c;
        EXPECT_NEAR(best,48,3) << "row " << r;
    }
    //the known cells are as they were; the channels output marks the carved cells
    EXPECT_EQ(o->data[10][10],dem->data[10][10]);
    int carved = 0;
    for(int r = 30; r < 60; r++) for(int c = 30; c < 66; c++) if(!pcr::isMV(t.Map(2)->data[r][c])) carved++;
    EXPECT_GT(carved,20);
}

// --- text in any language ---------------------------------------------------------------------------------------------------

TEST(Unicode, CharactersCaseAndPdfText)
{
    using namespace fhutf8;
    std::string s = "Zürich – Ωμέγα Привет 東京 🌊";
    EXPECT_EQ(Decode(s).size(),26u);
    EXPECT_EQ(Encode(Decode(s)),s);
    EXPECT_TRUE(Valid(s));
    EXPECT_FALSE(Valid(std::string("ab\xC3")));
    EXPECT_FALSE(Valid(std::string("\xC0\xAF")));        // an overlong slash
    EXPECT_EQ(ToUpper("zürich ωμέγα привет ǆ"),std::string("ZÜRICH ΩΜΈΓΑ ПРИВЕТ ǆ"));
    EXPECT_EQ(ToLower("ÄÖÜ ÉÇÑ ŁŹŻ ΣΩ АБВ Ё"),std::string("äöü éçñ łźż σω абв ё"));
    EXPECT_EQ(ToUpper("ĸ ŉ ı"),std::string("ĸ ŉ I"));
    EXPECT_EQ(ToWinAnsi("é€ 5°C ž"),std::string("\xE9\x80 5\xB0" "C \x9E"));
    EXPECT_EQ(ToWinAnsi("東"),"?");
    EXPECT_EQ(U8Path("données/água.tif").filename(),U8Path("água.tif"));
}

// --- isosurfaces ---------------------------------------------------------------------------------------------------------------

TEST(Model3D, IsosurfaceOfASphereAndScriptParts)
{
    //the distance to the middle of a 40 x 40 x 40 field (10 m cells): the surface at 120 m is a sphere
    FHScriptField3D f;
    f.nx = f.ny = f.nz = 40;
    f.west = 0; f.north = 400; f.dx = 10; f.dy = -10;
    for(int k = 0; k < 40; k++) f.levels.push_back(5.0 + 10.0 * k);
    f.Allocate(0.0f);
    for(int k = 0; k < 40; k++) for(int r = 0; r < 40; r++) for(int c = 0; c < 40; c++)
        f.values[f.Index(c,r,k)] = (float)(std::sqrt(std::pow(5 + 10 * c - 200.0,2) + std::pow(400 - (5 + 10 * r) - 200.0,2) + std::pow(5 + 10 * k - 200.0,2)));
    fh3d::Frame fr = fh3ds::FrameOf(f,1.0);
    FHMesh3D m = fh3ds::Isosurface(f,120.0,fr);
    ASSERT_GT(m.index.size(),3000u);
    double worst = 0;
    for(size_t i = 0; i < m.pos.size(); i += 3)
    {
        //(the middle of the field in the frame: x 0, z 0, y 195 above the lowest level)
        double d = std::sqrt(m.pos[i] * m.pos[i] + std::pow(m.pos[i + 1] - 195.0,2) + m.pos[i + 2] * m.pos[i + 2]);
        worst = std::max(worst,std::fabs(d - 120.0));
    }
    EXPECT_LT(worst,3.0);
    //the normals point outward (to the higher distances): from the middle
    //(the normals all point the same way through the sphere: oriented)
    size_t in = 0, out = 0;
    for(size_t i = 0; i + 2 < m.normal.size(); i += 3)
    {
        double d = m.normal[i] * m.pos[i] + m.normal[i + 1] * (m.pos[i + 1] - 195.0) + m.normal[i + 2] * m.pos[i + 2];
        (d > 0? out : in)++;
    }
    EXPECT_GT(std::max(in,out),(size_t)(0.98 * (in + out)));
    //a model of terrain and an isosurface, saved and its surface read back
    MapPtr dem = Make(30,30,[](int r, int c){ return 50.0f + 0.2f * c; });
    fh3ds::Model3D x;
    ASSERT_TRUE(fh3ds::MTerrain(dem.get(),"",&x));
    std::string file = (std::filesystem::temp_directory_path() / "fh_test_model3d.glb").string();
    ASSERT_TRUE(fh3ds::MSave(file,&x));
    fh3ds::Model3D * y = fh3ds::Load(file,"");
    ASSERT_TRUE(y != nullptr);
    EXPECT_EQ(fh3ds::MTriangles(y),fh3ds::MTriangles(&x));
    GeoMapf * s = fh3ds::MSurfaceRef(dem.get(),y);
    ASSERT_TRUE(s != nullptr);
    EXPECT_NEAR(s->data[10][10],dem->data[10][10],0.05);
    delete s;
    y->Release();
    std::filesystem::remove(file);
}

// --- the web server ---------------------------------------------------------------------------------------------------------------

TEST(Server, TilesWmsFeaturesDashboardsHandlersAndTokens)
{
    FHTestInit();
    fhserve::Options o;
    o.port = 18763;
    o.token = "s3cret";
    std::string err;
    ASSERT_TRUE(fhserve::Start(o,err)) << err;
    std::string base = "http://127.0.0.1:18763";
    //a map in web mercator: a raster with its colors
    auto r = std::make_shared<fhserve::Raster>();
    r->w = 100; r->h = 100;
    r->gt[0] = 0; r->gt[1] = 1000; r->gt[3] = 100000; r->gt[5] = -1000;
    r->v.assign(10000,1.0f);
    r->lut.assign(256,std::array<unsigned char,4>{255,0,0,255});
    r->west = 0; r->east = 0.9; r->south = 0; r->north = 0.9;
    fhserve::PublishRaster("red",r);
    fhserve::PublishGeoJson("pts",R"({"type":"FeatureCollection","features":[{"type":"Feature","properties":{"a":1},"geometry":{"type":"Point","coordinates":[0.1,0.1]}}]})","{}",{0.1,0.1,0.1,0.1});
    std::string out;
    long status = 0;
    fhod::Http h;
    //without the token: 401
    EXPECT_FALSE(fhod::Request(base + "/collections",h,&out,"",err,&status));
    EXPECT_EQ(status,401);
    h.headers = {"Authorization: Bearer s3cret"};
    ASSERT_TRUE(fhod::Request(base + "/collections",h,&out,"",err,&status)) << err;
    EXPECT_NE(out.find("\"pts\""),std::string::npos);
    ASSERT_TRUE(fhod::Request(base + "/collections/pts/items",h,&out,"",err));
    EXPECT_NE(out.find("FeatureCollection"),std::string::npos);
    //a tile over the raster (zoom 10 near 0, 0) is a PNG
    ASSERT_TRUE(fhod::Request(base + "/tiles/red/10/512/511.png",h,&out,"",err)) << err;
    ASSERT_GT(out.size(),8u);
    EXPECT_EQ(out.substr(1,3),"PNG");
    ASSERT_TRUE(fhod::Request(base + "/wms?SERVICE=WMS&REQUEST=GetCapabilities&token=s3cret",fhod::Http(),&out,"",err)) << err;
    EXPECT_NE(out.find("<Name>red</Name>"),std::string::npos);
    ASSERT_TRUE(fhod::Request(base + "/wms?SERVICE=WMS&REQUEST=GetMap&LAYERS=red&CRS=EPSG:3857&BBOX=0,0,50000,50000&WIDTH=64&HEIGHT=64&FORMAT=image/png",h,&out,"",err)) << err;
    EXPECT_EQ(out.substr(1,3),"PNG");
    //a dashboard: its state as JSON, a change raises the version
    fhserve::Dashboard("flood","Flood watch","");
    fhserve::Widget("flood","Depth","value",R"({"value":"1.2","unit":"m"})",1);
    ASSERT_TRUE(fhod::Request(base + "/dash/flood/state?since=-1",h,&out,"",err));
    nlohmann::json st = nlohmann::json::parse(out);
    EXPECT_EQ(st["title"],"Flood watch");
    EXPECT_EQ(st["widgets"][0]["data"]["value"],"1.2");
    long v = st["version"];
    std::thread later([]{ std::this_thread::sleep_for(std::chrono::milliseconds(300)); fhserve::Widget("flood","Depth","value",R"({"value":"1.5"})",1); });
    ASSERT_TRUE(fhod::Request(base + "/dash/flood/state?since=" + std::to_string(v),h,&out,"",err));
    later.join();
    EXPECT_GT(nlohmann::json::parse(out)["version"].get<long>(),v);
    ASSERT_TRUE(fhod::Request(base + "/dash/flood",h,&out,"",err));
    EXPECT_NE(out.find("<!doctype html>"),std::string::npos);
    //a handler: the request waits until the script (here a thread) answers
    fhserve::AllowHandler("echo",true);
    std::thread script([]{ fhserve::Pending p; for(int i = 0; i < 100 && !fhserve::Take(p,100); i++) {} if(p.reply) p.reply(200,"{\"got\":\"" + p.body + "\"}","application/json"); });
    fhod::Http post = h;
    post.method = "POST";
    post.body = "hello";
    ASSERT_TRUE(fhod::Request(base + "/api/echo",post,&out,"",err)) << err;
    script.join();
    EXPECT_EQ(out,"{\"got\":\"hello\"}");
    EXPECT_FALSE(fhod::Request(base + "/api/nothing",h,&out,"",err,&status));
    EXPECT_EQ(status,404);
    //files of a folder, with ranges (downloads of the scripts use the same requests)
    std::filesystem::path dir = std::filesystem::temp_directory_path() / "fh_serve_test";
    std::filesystem::create_directories(dir);
    { std::ofstream f(dir / "a.txt"); f << "0123456789"; }
    ASSERT_TRUE(fhserve::PublishFolder("data",dir.string(),err)) << err;
    std::string file = (dir / "copy.txt").string();
    ASSERT_TRUE(fhod::Request(base + "/files/data/a.txt?token=s3cret",fhod::Http(),nullptr,file,err)) << err;
    std::string text;
    {
        std::ifstream in(file);
        text.assign((std::istreambuf_iterator<char>(in)),std::istreambuf_iterator<char>());
    }
    EXPECT_EQ(text,"0123456789");
    fhod::Http range = h;
    range.range = "2-4";
    ASSERT_TRUE(fhod::Request(base + "/files/data/a.txt",range,&out,"",err));
    EXPECT_EQ(out,"234");
    EXPECT_FALSE(fhod::Request(base + "/files/data/../../etc/passwd",h,&out,"",err,&status));
    fhserve::Stop();
    EXPECT_FALSE(fhserve::Running());
    std::filesystem::remove_all(dir);
}

// the checks of every request: a random token when none is given, the names the server answers to, requests of other web
// pages, tokens in the query only for reading, wrong tokens blocked, files only inside the published folders
TEST(Server, SafetyChecks)
{
    FHTestInit();
    fhserve::Options o;
    o.port = 18764;
    std::string err;
    ASSERT_TRUE(fhserve::Start(o,err)) << err;
    std::string token = fhserve::Token();
    EXPECT_EQ(token.size(),64u);
    std::string base = "http://127.0.0.1:18764";
    std::string out;
    long status = 0;
    fhod::Http h;
    EXPECT_FALSE(fhod::Request(base + "/collections",h,&out,"",err,&status));
    EXPECT_EQ(status,401);
    h.headers = {"Authorization: Bearer " + token};
    ASSERT_TRUE(fhod::Request(base + "/collections",h,&out,"",err,&status)) << err;
    //(DNS rebinding: another name than localhost is refused)
    fhod::Http other = h;
    other.headers.push_back("Host: attacker.example:18764");
    EXPECT_FALSE(fhod::Request(base + "/collections",other,&out,"",err,&status));
    EXPECT_EQ(status,421);
    //(a handler called by another web page: refused, also with the token)
    fhserve::AllowHandler("echo",true);
    fhod::Http post = h;
    post.method = "POST";
    post.body = "x";
    post.headers.push_back("Origin: https://attacker.example");
    EXPECT_FALSE(fhod::Request(base + "/api/echo",post,&out,"",err,&status));
    EXPECT_EQ(status,403);
    //(the token in the query is for reading only)
    fhod::Http qpost;
    qpost.method = "POST";
    qpost.body = "x";
    EXPECT_FALSE(fhod::Request(base + "/api/echo?token=" + token,qpost,&out,"",err,&status));
    EXPECT_EQ(status,401);
    //(files: no hidden files)
    std::filesystem::path dir = std::filesystem::temp_directory_path() / "fh_serve_safety";
    std::filesystem::create_directories(dir);
    { std::ofstream f(dir / ".secret"); f << "x"; }
    { std::ofstream f(dir / "ok.txt"); f << "ok"; }
    ASSERT_TRUE(fhserve::PublishFolder("d",dir.string(),err)) << err;
    ASSERT_TRUE(fhod::Request(base + "/files/d/ok.txt",h,&out,"",err,&status)) << err;
    EXPECT_EQ(out,"ok");
    EXPECT_FALSE(fhod::Request(base + "/files/d/.secret",h,&out,"",err,&status));
    EXPECT_EQ(status,403);
    //(methods other than GET, HEAD, POST, OPTIONS)
    fhod::Http del = h;
    del.method = "DELETE";
    EXPECT_FALSE(fhod::Request(base + "/collections",del,&out,"",err,&status));
    EXPECT_EQ(status,405);
    //(wrong tokens: the address is blocked, also for the right token)
    fhod::Http wrong;
    wrong.headers = {"Authorization: Bearer wrong"};
    for(int i = 0; i < 10; i++) fhod::Request(base + "/collections",wrong,&out,"",err,&status);
    EXPECT_FALSE(fhod::Request(base + "/collections",h,&out,"",err,&status));
    EXPECT_EQ(status,429);
    fhserve::Stop();
    //(other computers: never without a token)
    fhserve::Options pub;
    pub.port = 18765;
    pub.bind = "0.0.0.0";
    pub.open = true;
    EXPECT_FALSE(fhserve::Start(pub,err));
    std::filesystem::remove_all(dir);
}

// --- ONNX models (skipped without a Python with onnxruntime) ---------------------------------------------------------------------

namespace
{
std::string OnnxModel(const std::string & f)
{
    //(appended in place: "string(...) + ... + f" makes GCC 14 warn -Wstringop-overflow, a false positive)
    std::string p(FH_TEST_DATA_DIR);
    p += "/../test/data/onnx/";
    p += f;
    return p;
}
bool HaveOnnx()
{
#ifdef _WIN32
    _putenv_s("FH_DATA_DIR",FH_TEST_DATA_DIR);
#else
    setenv("FH_DATA_DIR",FH_TEST_DATA_DIR,0);
#endif
    static bool h = fhonnx::Python().found;
    return h;
}
}

TEST(Onnx, WhatAModelNeedsIsReadAndTold)
{
    if(!HaveOnnx()) GTEST_SKIP() << fhonnx::Describe(fhonnx::Python());
    std::string err;
    fhonnx::Spec s;
    //the metadata of Deepness: classes, 10 m cells, tiles of 32 with 25 % overlap, images of 0 to 255
    ASSERT_TRUE(fhonnx::Resolve(OnnxModel("seg_deepness.onnx"),{},s,err)) << err;
    EXPECT_EQ(s.task,"classes");
    EXPECT_EQ(s.bands,3);
    EXPECT_FALSE(s.tile_fixed);
    EXPECT_EQ(s.tile_h,32);
    EXPECT_EQ(s.overlap,8);
    EXPECT_NEAR(s.resolution,10.0,1e-9);
    ASSERT_EQ(s.classes.size(),2u);
    EXPECT_EQ(s.classes[1].name,"wet");
    EXPECT_NEAR(s.scale[0],1.0 / 255.0,1e-12);
    std::string t = fhonnx::Explain(s);
    EXPECT_NE(t.find("3 bands"),std::string::npos) << t;
    EXPECT_NE(t.find("32 x 32 cells (the model takes any size"),std::string::npos) << t;
    EXPECT_NE(t.find("about 10 m"),std::string::npos) << t;
    EXPECT_NE(t.find("1 wet"),std::string::npos) << t;
    EXPECT_NE(t.find("[the metadata of the model"),std::string::npos) << t;
    //options override the model; a fixed tile is kept (with a note)
    ASSERT_TRUE(fhonnx::Resolve(OnnxModel("sr_x2.onnx"),{{"tile","64"}},s,err)) << err;
    EXPECT_EQ(s.task,"super_resolution");
    EXPECT_EQ(s.sr_scale,2);
    EXPECT_TRUE(s.tile_fixed);
    EXPECT_EQ(s.tile_h,16);
    EXPECT_EQ(s.overlap,2);                        // (from the description next to it)
    EXPECT_NEAR(s.scale[0],1.0 / 255.0,1e-12);     // (min-max 0 to 255 of the description)
    EXPECT_EQ(s.band_names.size(),1u);
    EXPECT_NE(fhonnx::Explain(s).find("is not used: the model takes tiles of 16 x 16"),std::string::npos);
    ASSERT_TRUE(fhonnx::Resolve(OnnxModel("scene_8.onnx"),{},s,err)) << err;
    EXPECT_EQ(s.task,"scene");
    EXPECT_EQ(s.bands,2);
    EXPECT_FALSE(fhonnx::Resolve(OnnxModel("scene_8.onnx"),{{"task","instance-segmentation"}},s,err));
    EXPECT_NE(err.find("is not one of classes"),std::string::npos) << err;
    EXPECT_FALSE(fhonnx::Resolve(OnnxModel("scene_8.onnx"),{{"tiel","5"}},s,err));
    EXPECT_NE(err.find("Unknown option tiel"),std::string::npos);
}

TEST(Onnx, MapsAreCheckedThenApplied)
{
    if(!HaveOnnx()) GTEST_SKIP() << fhonnx::Describe(fhonnx::Python());
    std::string err, report;
    //segmentation of 3 bands of 10 m: wet where band 1 > band 2 (any size, cut into overlapping tiles)
    MapPtr b1 = Make(70,90,[](int r, int c){ return (float)(100 + 2 * c); });
    MapPtr b2 = Make(70,90,[](int r, int c){ return (float)(100 + 2 * r + 30); });
    MapPtr b3 = Make(70,90,[](int, int){ return 50.0f; });
    pcr::setMV(b1->data[5][5]);
    std::vector<fhonnx::Output> outs;
    //(two bands for a model of three: told plainly, nothing runs)
    EXPECT_FALSE(fhonnx::Apply(OnnxModel("seg_deepness.onnx"),{b1.get(),b2.get()},{},outs,report,err));
    EXPECT_NE(err.find("The model takes 3 bands; 2 maps were given"),std::string::npos) << err;
    //(cells of 1 m for a model of 10 m)
    MapPtr fine = Make(70,90,[](int, int){ return 1.0f; },1.0);
    EXPECT_FALSE(fhonnx::Apply(OnnxModel("seg_deepness.onnx"),{fine.get(),fine.get(),fine.get()},{},outs,report,err));
    EXPECT_NE(err.find("resample the maps to about 10"),std::string::npos) << err;
    ASSERT_TRUE(fhonnx::Apply(OnnxModel("seg_deepness.onnx"),{b1.get(),b2.get(),b3.get()},{{"output","all"}},outs,report,err)) << err;
    ASSERT_EQ(outs.size(),3u);
    GeoMapf * cls = outs[0].map;
    int wrong = 0;
    for(int r = 0; r < 70; r++) for(int c = 0; c < 90; c++)
    {
        if(r == 5 && c == 5) { EXPECT_TRUE(pcr::isMV(cls->data[r][c])); continue; }
        float d = b1->data[r][c] - b2->data[r][c];
        if(std::fabs(d) > 2 && cls->data[r][c] != (d > 0? 1.0f : 0.0f)) wrong++;
    }
    EXPECT_EQ(wrong,0);
    EXPECT_NEAR(outs[1].map->data[60][2] + outs[2].map->data[60][2],1.0,1e-5);   // (probabilities)
    EXPECT_NE(report.find("Classes:"),std::string::npos) << report;
    for(auto & o : outs) delete o.map;
    outs.clear();
    //super resolution x2 in fixed tiles of 16: the cells halve, the values stay (scaled to 0-1 and back)
    MapPtr g = Make(37,41,[](int r, int c){ return (float)((r * 7 + c * 3) % 200); });
    ASSERT_TRUE(fhonnx::Apply(OnnxModel("sr_x2.onnx"),{g.get()},{},outs,report,err)) << err;
    ASSERT_EQ(outs.size(),1u);
    GeoMapf * sr = outs[0].map;
    ASSERT_EQ(sr->nrRows(),74);
    ASSERT_EQ(sr->nrCols(),82);
    EXPECT_NEAR(sr->cellSizeX(),5.0,1e-9);
    EXPECT_NEAR(sr->west(),g->west(),1e-9);
    int off = 0;
    for(int r = 0; r < 74; r++) for(int c = 0; c < 82; c++) if(std::fabs(sr->data[r][c] - g->data[r / 2][c / 2]) > 1e-3) off++;
    EXPECT_EQ(off,0);
    delete sr;
    outs.clear();
    //classification of scenes: a class per tile of 8 x 8
    MapPtr s1 = Make(16,16,[](int r, int){ return r < 8? 1.0f : 0.0f; });
    MapPtr s2 = Make(16,16,[](int r, int){ return r < 8? 0.0f : 1.0f; });
    ASSERT_TRUE(fhonnx::Apply(OnnxModel("scene_8.onnx"),{s1.get(),s2.get()},{{"overlap","0"}},outs,report,err)) << err;
    EXPECT_EQ(outs[0].map->data[2][3],0.0f);
    EXPECT_EQ(outs[0].map->data[12][3],1.0f);
    for(auto & o : outs) delete o.map;
    //a description to fill in, read back as the same requirements
    fhonnx::Spec s, back;
    ASSERT_TRUE(fhonnx::Resolve(OnnxModel("seg_deepness.onnx"),{},s,err));
    std::filesystem::path dir = std::filesystem::temp_directory_path() / "fh_onnx_card";
    std::filesystem::create_directories(dir);
    std::filesystem::copy_file(OnnxModel("scene_8.onnx"),dir / "m.onnx",std::filesystem::copy_options::overwrite_existing);
    s.model = (dir / "m.onnx").string();
    { std::ofstream f(dir / "m.onnx.json"); f << fhonnx::Card(s); }
    ASSERT_TRUE(fhonnx::Resolve((dir / "m.onnx").string(),{},back,err)) << err;
    EXPECT_EQ(back.classes.size(),2u);
    EXPECT_NEAR(back.resolution,10.0,1e-9);
    EXPECT_NEAR(back.scale[0],1.0 / 255.0,1e-9);
    std::filesystem::remove_all(dir);
}

TEST(Onnx, ObjectsAreDetectedAsBoxes)
{
    if(!HaveOnnx()) GTEST_SKIP() << fhonnx::Describe(fhonnx::Python());
    std::string err, report;
    fhonnx::Spec s;
    ASSERT_TRUE(fhonnx::Resolve(OnnxModel("detect_32.onnx"),{},s,err)) << err;
    EXPECT_EQ(s.task,"detection");
    EXPECT_NE(fhonnx::Explain(s).find("OnnxDetect"),std::string::npos);
    //4 tiles of 32 x 32 (no overlap): in each two overlapping boxes become one, the weak box is left out
    MapPtr b = Make(64,64,[](int, int){ return 100.0f; });
    std::vector<fhonnx::Output> outs;
    ASSERT_TRUE(fhonnx::Apply(OnnxModel("detect_32.onnx"),{b.get(),b.get(),b.get()},{{"overlap","0"}},outs,report,err)) << err;
    ASSERT_EQ(outs.size(),1u);
    ShapeFile * sf = outs[0].shapes;
    ASSERT_TRUE(sf != nullptr);
    ASSERT_EQ(Features(sf),4);
    EXPECT_NEAR(Attr(sf,"score",0),0.9,1e-5);
    EXPECT_NEAR(Attr(sf,"width_m",0),60.0,1e-6);
    EXPECT_NE(report.find("4 objects (4 plane)"),std::string::npos) << report;
    //(the first box: cells 7 to 13 of the first tile)
    BoundingBox bb = sf->GetLayer(0)->GetFeature(0)->GetBoundingBox();
    EXPECT_NEAR(bb.GetMinX(),150070.0,1e-6);
    EXPECT_NEAR(bb.GetMaxY(),450000.0 - 70.0,1e-6);
    sf->Destroy();
    delete sf;
}

TEST(Onnx, ModelsOfTheCatalogAreDownloadedCheckedAndUsed)
{
    HaveOnnx();
    //SHA-256 (of a download): two known values, the second over many blocks
    std::filesystem::path tmp = std::filesystem::temp_directory_path() / "fh_sha_test";
    { std::ofstream f(tmp,std::ios::binary); f << "abc"; }
    EXPECT_EQ(fhonnx::Sha256(tmp),"ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    { std::ofstream f(tmp,std::ios::binary); f << std::string(1000000,'a'); }
    EXPECT_EQ(fhonnx::Sha256(tmp),"cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
    std::filesystem::remove(tmp);
    //the catalog of the program: names, links, licences and what the models need
    std::string err;
    std::vector<fhonnx::Entry> cat = fhonnx::Catalog(&err);
    EXPECT_TRUE(err.empty()) << err;
    const fhonnx::Entry * e = fhonnx::Find(cat,"s2-esrgan-x4");
    ASSERT_TRUE(e != nullptr) << "data/models/catalog.json";
    EXPECT_EQ(e->licence,"Apache-2.0");
    EXPECT_EQ(e->sha256.size(),64u);
    EXPECT_EQ(e->input["bands"].size(),4u);
    for(const fhonnx::Entry & x : cat) { EXPECT_FALSE(x.url.empty()) << x.name; EXPECT_FALSE(x.licence.empty()) << x.name; EXPECT_FALSE(x.task.empty()) << x.name; }
    //a catalog next to the program adds a model: downloaded once into models next to the program, checked and used
    std::filesystem::path dir = fhonnx::ModelDir();
    std::filesystem::path card = dir / "catalog.json";
    ASSERT_FALSE(std::filesystem::exists(card)) << "a catalog.json of the user is in " << dir;
    std::string url = "file://" + std::filesystem::absolute(OnnxModel("sr_x2.onnx")).generic_string();
    std::string sha = fhonnx::Sha256(OnnxModel("sr_x2.onnx"));
    {
        std::ofstream f(card);
        f << nlohmann::json({{"models",{{{"name","test-sr"},{"title","A test of super resolution"},{"task","super_resolution"},{"url",url},{"file","fh-test-sr.onnx"},{"sha256",sha},{"licence","MIT"},
                              {"input",{{"bands",{"grey"}},{"range",{0,255}},{"units","8-bit"}}},{"options",{{"scale",0.5}}}},
                             {{"name","test-bad"},{"task","super_resolution"},{"url",url},{"file","fh-test-bad.onnx"},{"sha256",std::string(64,'0')},{"licence","MIT"}}}}}).dump();
    }
    if(HaveOnnx())
    {
        std::string file = fhonnx::ModelFile("test-sr",err);
        ASSERT_FALSE(file.empty()) << err;
        EXPECT_TRUE(std::filesystem::exists(dir / "fh-test-sr.onnx"));
        fhonnx::Spec s;
        ASSERT_TRUE(fhonnx::Resolve(file,{},s,err)) << err;
        EXPECT_NEAR(s.scale[0],0.5,1e-12);                      // (the catalog over the description of the model)
        EXPECT_EQ(s.licence,"MIT");
        std::string t = fhonnx::Explain(s);
        EXPECT_NE(t.find("A test of super resolution"),std::string::npos) << t;
        EXPECT_NE(t.find("expects values of 0 to 255 (8-bit)"),std::string::npos) << t;
        //(values far outside what the model expects: a warning)
        MapPtr g = Make(16,16,[](int, int){ return 9000.0f; });
        std::vector<std::string> problems, warnings;
        fhonnx::Check(s,{g.get()},problems,warnings);
        ASSERT_FALSE(warnings.empty());
        EXPECT_NE(warnings[0].find("the model expects 0 to 255 (8-bit)"),std::string::npos) << warnings[0];
    }
    EXPECT_TRUE(fhonnx::ModelFile("test-bad",err).empty());
    EXPECT_NE(err.find("is not the file of the catalog"),std::string::npos) << err;
    EXPECT_FALSE(std::filesystem::exists(dir / "fh-test-bad.onnx"));
    EXPECT_TRUE(fhonnx::ModelFile("no-such-model",err).empty());
    std::filesystem::remove(card);
    std::filesystem::remove(dir / "fh-test-sr.onnx");
}

// --- Copernicus (a stand-in for its token and processing services: the server of FastHazard) --------------------------------------

namespace
{
// the processing service: a GeoTIFF of the size asked, band k with the value 1000 k + the column of the whole grid
void StandIn(std::atomic<bool> & stop, double west, double dx, std::atomic<int> & requests)
{
    while(!stop)
    {
        fhserve::Pending p;
        if(!fhserve::Take(p,50)) continue;
        if(p.name == "token") { p.reply(200,"{\"access_token\":\"tok\",\"expires_in\":600}","application/json"); continue; }
        nlohmann::json b = nlohmann::json::parse(p.body,nullptr,false);
        if(b.is_discarded() || !b.contains("output")) { p.reply(400,"bad request","text/plain"); continue; }
        requests++;
        int w = b["output"]["width"], h = b["output"]["height"];
        std::string es = b["evalscript"];
        size_t q = es.find("bands: ",es.find("output"));
        int n = std::atoi(es.c_str() + q + 7);
        double x0 = b["input"]["bounds"]["bbox"][0];
        int c0 = (int)(std::lround((x0 - west) / dx));
        GDALDriver * drv = GetGDALDriverManager()->GetDriverByName("GTiff");
        std::string mem = "/vsimem/standin_" + std::to_string(requests.load()) + ".tif";
        GDALDataset * ds = drv->Create(mem.c_str(),w,h,n,GDT_Float32,nullptr);
        std::vector<float> v((size_t)(w) * h);
        for(int k = 0; k < n; k++)
        {
            for(int r = 0; r < h; r++) for(int c = 0; c < w; c++) v[(size_t)(r) * w + c] = (c0 + c == 3)? NAN : (float)(1000 * k + c0 + c);
            CPLErr e = ds->GetRasterBand(k + 1)->RasterIO(GF_Write,0,0,w,h,v.data(),w,h,GDT_Float32,0,0);
            (void)e;
        }
        GDALClose(ds);
        vsi_l_offset len = 0;
        GByte * data = VSIGetMemFileBuffer(mem.c_str(),&len,TRUE);
        p.reply(200,std::string((const char *)(data),(size_t)(len)),"image/tiff");
        CPLFree(data);
    }
}
}

TEST(Copernicus, DatesGridsAndRequestsInTiles)
{
    FHTestInit();
    std::string from, to, err;
    ASSERT_TRUE(fhcop::Dates("2024-Q2",from,to,err));
    EXPECT_EQ(from,"2024-04-01T00:00:00Z"); EXPECT_EQ(to,"2024-06-30T23:59:59Z");
    ASSERT_TRUE(fhcop::Dates("2024-02",from,to,err));
    EXPECT_EQ(to,"2024-02-29T23:59:59Z");
    ASSERT_TRUE(fhcop::Dates("2023-05-01/2023-Q3",from,to,err));
    EXPECT_EQ(from,"2023-05-01T00:00:00Z"); EXPECT_EQ(to,"2023-09-30T23:59:59Z");
    EXPECT_FALSE(fhcop::Dates("2024-Q5",from,to,err));
    EXPECT_FALSE(fhcop::Dates("spring",from,to,err));
    //an area in degrees: in UTM of its middle, on whole cells
    fhcop::Grid g;
    ASSERT_TRUE(fhcop::GridOfRegion(BoundingBox(5.0,5.1,52.0,52.05),10.0,0,g,err)) << err;
    EXPECT_EQ(g.epsg,32631);
    EXPECT_NEAR(std::fmod(g.west,10.0),0.0,1e-9);
    EXPECT_GT(g.cols,600); EXPECT_GT(g.rows,500);
    //(a request: bounds in the system of the grid, the bands and a mask in the evalscript, the period, the least cloudy)
    std::map<std::string,std::string> o = {{"cloud","20"}};
    nlohmann::json b = fhcop::Body(*fhcop::PresetOf("s2-l2a"),"sentinel-2-l2a",{"B04","B08"},"2024-06-01T00:00:00Z","2024-06-30T23:59:59Z",o,g,0,0,100,50);
    EXPECT_EQ(b["input"]["bounds"]["properties"]["crs"],"http://www.opengis.net/def/crs/EPSG/0/32631");
    EXPECT_EQ(b["input"]["data"][0]["dataFilter"]["maxCloudCoverage"],20.0);
    EXPECT_EQ(b["input"]["data"][0]["dataFilter"]["mosaickingOrder"],"leastCC");
    EXPECT_EQ(b["output"]["width"],100);
    std::string es = b["evalscript"];
    EXPECT_NE(es.find("bands: [\"B04\",\"B08\",\"dataMask\"], units: \"DN\""),std::string::npos) << es;
    EXPECT_NE(es.find("bands: 2, sampleType: \"FLOAT32\""),std::string::npos) << es;
    //(the DEM: no period)
    EXPECT_FALSE(fhcop::Body(*fhcop::PresetOf("dem"),"dem",{"DEM"},"","",{},g,0,0,10,10)["input"]["data"][0]["dataFilter"].contains("timeRange"));
    //requests in tiles of 64 x 64 to a stand-in of Copernicus, joined into one grid
    fhserve::Options so;
    so.port = 18771;
    so.open = true;
    ASSERT_TRUE(fhserve::Start(so,err)) << err;
    fhserve::AllowHandler("token",true);
    fhserve::AllowHandler("process",true);
#ifdef _WIN32
    _putenv_s("FH_CDSE_TOKEN_URL","http://127.0.0.1:18771/api/token");
    _putenv_s("FH_CDSE_PROCESS_URL","http://127.0.0.1:18771/api/process");
#else
    setenv("FH_CDSE_TOKEN_URL","http://127.0.0.1:18771/api/token",1);
    setenv("FH_CDSE_PROCESS_URL","http://127.0.0.1:18771/api/process",1);
#endif
    fhcop::Grid t;
    t.epsg = 32631; t.wkt = fhcop::WktOf(32631); t.west = 600000; t.north = 5800000; t.dx = 10; t.dy = -10; t.cols = 150; t.rows = 100;
    std::atomic<bool> stop{false};
    std::atomic<int> requests{0};
    std::thread service([&]{ StandIn(stop,t.west,t.dx,requests); });
    //(without an account: told how to get one)
    fhcop::Login("","");
    std::vector<GeoMapf *> maps;
    std::vector<std::string> names;
#ifdef _WIN32
    _putenv_s("FH_CDSE_CLIENT_ID",""); _putenv_s("FH_CDSE_CLIENT_SECRET","");
#else
    unsetenv("FH_CDSE_CLIENT_ID"); unsetenv("FH_CDSE_CLIENT_SECRET");
#endif
    EXPECT_FALSE(fhcop::Load("s2-mosaic",t,"2024-Q2",{},maps,names,err));
    EXPECT_NE(err.find("OAuth client"),std::string::npos) << err;
    fhcop::Login("id","secret");
    err.clear();
    ASSERT_TRUE(fhcop::Load("s2-mosaic",t,"2024-Q2",{{"tile","64"},{"bands","B04,B03,B02"}},maps,names,err)) << err;
    EXPECT_EQ(requests.load(),6);
    ASSERT_EQ(maps.size(),3u);
    int off = 0;
    for(size_t k = 0; k < 3; k++) for(int r = 0; r < 100; r++) for(int c = 0; c < 150; c++)
    {
        float v = maps[k]->data[r][c];
        if(c == 3) { if(!pcr::isMV(v)) off++; }
        else if(v != (float)(1000 * k + c)) off++;
    }
    EXPECT_EQ(off,0);
    EXPECT_NEAR(maps[0]->west(),600000.0,1e-9);
    EXPECT_EQ(names[1],"s2-mosaic B03 2024-Q2");
    for(GeoMapf * m : maps) delete m;
    maps.clear();
    EXPECT_FALSE(fhcop::Load("s2-mosaic",t,"2024-Q2",{{"bands","B05"}},maps,names,err));
    EXPECT_NE(err.find("has no band B05"),std::string::npos) << err;
    //Sentinel-2 with a model in one step: the bands in the order of the model (red, green, blue: B04, B03, B02), from the mosaic
    if(HaveOnnx())
    {
        fhcop::ModelRun run;
        err.clear();
        ASSERT_TRUE(fhcop::Sentinel2Model(t,"2024-Q2",OnnxModel("seg_deepness.onnx"),{{"bands","red,green,blue"},{"resolution_check","false"},{"tile","64"}},run,err)) << err;
        ASSERT_EQ(run.bands.size(),3u);
        EXPECT_EQ(run.bands[0]->data[10][20],20.0f);       // (B04)
        EXPECT_EQ(run.bands[1]->data[10][20],1020.0f);     // (B03)
        ASSERT_FALSE(run.outs.empty());
        EXPECT_EQ(run.outs[0].map->data[10][20],0.0f);     // (red < green: dry)
        EXPECT_NE(run.report.find("s2-mosaic"),std::string::npos) << run.report;
        for(GeoMapf * m : run.bands) delete m;
        for(auto & x : run.outs) delete x.map;
    }
    stop = true;
    service.join();
    fhserve::Stop();
}
