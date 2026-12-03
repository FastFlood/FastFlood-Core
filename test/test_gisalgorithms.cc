#include <gtest/gtest.h>
#include <random>
#include "algorithms/terrain/terrainindices.h"
#include "algorithms/landscape/landscape.h"
#include "algorithms/classify/classify.h"
#include "algorithms/classify/fuzzyrules.h"
#include "algorithms/interpolation/costinterp.h"
#include "algorithms/hydrology/evapotranspiration.h"
#include "algorithms/visibility/visibility.h"
#include "algorithms/vector/coverage.h"
#include "algorithms/animation/animation.h"
#include "algorithms/terrain/landscapeevolution.h"
#include "algorithms/hydrology/groundwater.h"
#include "algorithms/landscape/urbangrowth.h"

using namespace fhalg;

// a V shaped valley along the rows, falling to the bottom row
static Grid ValleyDEM(int n = 100)
{
    Grid g(n,n,10.0,0.0f);
    for(int r = 0; r < n; r++) for(int c = 0; c < n; c++) g.at(r,c) = (float)(std::fabs(c - n / 2.0) * 2.0 + (n - r) * 0.5);
    return g;
}

TEST(GisAlgorithmsSuite, ConvergenceIndex)
{
    Grid dem = ValleyDEM();
    Grid ci = ConvergenceIndex(dem,1);
    EXPECT_LT(ci.at(50,50),-20.0f);                  // the valley line converges
    EXPECT_NEAR(ci.at(50,20),0.0f,2.0f);             // a planar side slope
    //(a ridge: the inverted valley diverges)
    for(float & v : dem.v) v = -v;
    EXPECT_GT(ConvergenceIndex(dem,1).at(50,50),20.0f);
}

TEST(GisAlgorithmsSuite, ValleyBottomFlatness)
{
    Grid d(150,150,10.0,0.0f);
    for(int r = 0; r < 150; r++) for(int c = 0; c < 150; c++) { double x = std::fabs(c - 75.0); d.at(r,c) = (float)(x < 30? 0.01 * r : (x - 30) * 5 + 0.01 * r); }
    Grid vb = MultiResolutionFlatness(d);
    EXPECT_GT(vb.at(75,75),1.5f);                    // a broad flat floor
    EXPECT_LT(vb.at(75,10),0.5f);                    // the steep side
    Grid rt = MultiResolutionFlatness(d,true);
    EXPECT_LT(rt.at(75,75),vb.at(75,75) * 0.5f);     // the floor is far more a valley than a ridge top
    //(the inverted terrain: a plateau is a ridge top)
    for(float & v : d.v) v = -v;
    EXPECT_GT(MultiResolutionFlatness(d,true).at(75,75),1.5f);
}

TEST(GisAlgorithmsSuite, LandscapeMetrics)
{
    Grid lc(60,60,30.0,1.0f);
    for(int r = 0; r < 60; r++) for(int c = 30; c < 60; c++) lc.at(r,c) = (r / 10) % 2? 2.0f : 3.0f;
    LandscapeStats L = Landscape(lc);
    EXPECT_EQ(L.patches.size(),7u);
    EXPECT_EQ(L.richness,3);
    EXPECT_NEAR(L.area,60.0 * 60.0 * 900.0,1.0);
    EXPECT_NEAR(L.shannon,-(0.5 * std::log(0.5) + 2 * 0.25 * std::log(0.25)),1e-6);
    EXPECT_NEAR(L.simpson,1.0 - (0.25 + 2 * 0.0625),1e-6);
    Grid sh = LandscapeWindow(lc,L.label,5,"shannon");
    EXPECT_NEAR(sh.at(30,10),0.0f,1e-6f);            // only class 1 in the window
    EXPECT_GT(sh.at(30,45),0.5f);                    // the stripes of 2 and 3
    Grid rich = LandscapeWindow(lc,L.label,3,"richness");
    EXPECT_EQ(rich.at(30,30),3.0f);
}

static void Bands(Grid & b1, Grid & b2, Grid & tr)
{
    std::mt19937 rg(1);
    std::normal_distribution<double> nd(0,1);
    b1 = Grid(80,80,1.0); b2 = Grid(80,80,1.0); tr = Grid(80,80,1.0);
    for(int r = 0; r < 80; r++) for(int c = 0; c < 80; c++)
    {
        int k = c < 27? 0 : (c < 54? 1 : 2);
        b1.at(r,c) = (float)(k * 5 + nd(rg) * (k == 1? 2.5 : 1.0));
        b2.at(r,c) = (float)(k * 3 + nd(rg));
        tr.at(r,c) = r < 5? (float)(k + 1) : NaNf();
    }
}

TEST(GisAlgorithmsSuite, GaussianMixture)
{
    Grid b1, b2, tr;
    Bands(b1,b2,tr);
    Grid cls, prob;
    std::vector<Gaussian> comps;
    ASSERT_TRUE(GaussianMixture({&b1,&b2},3,cls,prob,comps));
    ASSERT_EQ(comps.size(),3u);
    EXPECT_NEAR(comps[0].mean[0],0.0,0.5);
    EXPECT_NEAR(comps[1].mean[0],5.0,0.5);
    EXPECT_NEAR(comps[2].mean[0],10.0,0.5);
    int wrong = 0;
    for(int r = 0; r < 80; r++) for(int c = 0; c < 80; c++) if((int)(cls.at(r,c)) != (c < 27? 1 : (c < 54? 2 : 3))) wrong++;
    EXPECT_LT(wrong,80 * 80 / 20);
    for(float p : prob.v) { EXPECT_GE(p,0.3f); EXPECT_LE(p,1.0001f); }
}

TEST(GisAlgorithmsSuite, ContextualClassification)
{
    Grid b1, b2, tr;
    Bands(b1,b2,tr);
    auto wrong = [](const Grid & cls) { int w = 0; for(int r = 0; r < 80; r++) for(int c = 0; c < 80; c++) if((int)(cls.at(r,c)) != (c < 27? 1 : (c < 54? 2 : 3))) w++; return w; };
    Grid cls, prob;
    std::string err;
    ASSERT_TRUE(ContextualClassify({&b1,&b2},tr,0.0,1,cls,prob,err)) << err;
    int per_cell = wrong(cls);
    ASSERT_TRUE(ContextualClassify({&b1,&b2},tr,1.5,4,cls,prob,err)) << err;
    int ctx = wrong(cls);
    EXPECT_LT(ctx,per_cell / 5);                     // the neighbourhood removes the salt and pepper
    EXPECT_LT(ctx,40);
    //(one class only is an error)
    Grid one = tr;
    for(float & v : one.v) if(std::isfinite(v)) v = 1;
    EXPECT_FALSE(ContextualClassify({&b1,&b2},one,1.0,2,cls,prob,err));
}

TEST(GisAlgorithmsSuite, FuzzyRules)
{
    std::map<std::string,std::map<std::string,FuzzySet>> sets;
    std::vector<FuzzyRule> rules;
    std::string err;
    ASSERT_TRUE(ParseFuzzySets("slope: flat = 0 0 2 5; steep = 10 20 90 90\nwet: high = 8 12 30 30",sets,err)) << err;
    ASSERT_TRUE(ParseFuzzyRules("wetland = slope.flat & wet.high; ridge = slope.steep & !wet.high; any = (slope.flat | slope.steep)",sets,rules,err)) << err;
    ASSERT_EQ(rules.size(),3u);
    std::map<std::string,double> t = {{"slope.flat",FuzzyValue(sets["slope"]["flat"],3.0)},{"slope.steep",FuzzyValue(sets["slope"]["steep"],3.0)},{"wet.high",FuzzyValue(sets["wet"]["high"],10.0)}};
    EXPECT_NEAR(t["slope.flat"],2.0 / 3.0,1e-9);
    EXPECT_NEAR(FuzzyEval(rules[0].expr,t),0.5,1e-9);          // min(0.667, 0.5)
    EXPECT_NEAR(FuzzyEval(rules[1].expr,t),0.0,1e-9);
    EXPECT_NEAR(FuzzyEval(rules[2].expr,t),2.0 / 3.0,1e-9);
    //(errors name the problem)
    EXPECT_FALSE(ParseFuzzyRules("x = slope.gentle",sets,rules,err));
    EXPECT_NE(err.find("gentle"),std::string::npos);
    EXPECT_FALSE(ParseFuzzySets("slope: flat = 5 2 1",sets,err));
}

TEST(GisAlgorithmsSuite, ReferenceET)
{
    //(FAO-56 example 18: Brussels, 6 July, ET0 3.9 mm/day)
    ET0Input in;
    in.tmax = 21.5; in.tmin = 12.3; in.elevation = 100; in.lat = 50.8; in.doy = 187;
    in.wind = 10.0 / 3.6; in.wind_height = 10; in.rs = 22.07;
    in.rh = 1.409 / (0.5 * (SatVap(21.5) + SatVap(12.3))) * 100.0;
    EXPECT_NEAR(ET0PenmanMonteith(in),3.9,0.1);
    //(extraterrestrial radiation, FAO-56 example 8: 20 S, 3 September, 32.2 MJ/m2/day)
    EXPECT_NEAR(ExtraterrestrialRadiation(-20.0,246),32.2,0.2);
    //(hotter, drier and windier gives more)
    ET0Input hot = in;
    hot.tmax = 35; hot.tmin = 22; hot.rh = 30; hot.wind = 5;
    EXPECT_GT(ET0PenmanMonteith(hot),ET0PenmanMonteith(in) * 1.5);
}

TEST(GisAlgorithmsSuite, CostWeightedInterpolation)
{
    Grid cost(50,50,10.0,1.0f);
    for(int r = 10; r < 40; r++) cost.at(r,25) = NaNf();          // a wall in the middle
    std::vector<CostPoint> pts = {{25,10,0.0},{25,40,10.0}};
    Grid g = CostWeightedInterpolation(cost,pts,2.0);
    EXPECT_LT(g.at(25,23),2.0f);                     // the left of the wall is near the left point
    EXPECT_GT(g.at(25,27),8.0f);
    EXPECT_NEAR(g.at(5,25),5.0f,0.5f);               // around the wall both are equally far
    EXPECT_FLOAT_EQ(g.at(25,10),0.0f);               // exact at the points
    EXPECT_TRUE(std::isnan(g.at(20,25)));            // no value on the barrier
    //(a largest cost: far cells get nothing)
    Grid near = CostWeightedInterpolation(cost,{{25,10,1.0}},2.0,50.0);
    EXPECT_TRUE(std::isnan(near.at(25,40)));
    EXPECT_FLOAT_EQ(near.at(25,12),1.0f);
}

TEST(GisAlgorithmsSuite, VisibilityNetwork)
{
    //(a ridge between the left and the right: they do not see each other, both see the top of the ridge)
    Grid dem(50,100,10.0,0.0f);
    for(int r = 0; r < 50; r++) for(int c = 0; c < 100; c++) dem.at(r,c) = (float)(std::max(0.0,100.0 - std::fabs(c - 50.0) * 10.0));
    std::vector<SightPoint> p = {{10.5,25.5},{90.5,25.5},{50.5,25.5}};
    std::vector<int> seen;
    std::vector<SightPair> net = VisibilityNetwork(dem,p,2.0,2.0,0.0,seen);
    ASSERT_EQ(net.size(),2u);
    for(auto & q : net) EXPECT_TRUE(q.a == 2 || q.b == 2);
    EXPECT_EQ(seen[2],2);
    EXPECT_EQ(seen[0],1);
    //(a high tower sees over the ridge)
    EXPECT_TRUE(LineOfSight(dem,p[0],p[1],250.0,250.0));
    //(a largest distance below the spacing: no pairs)
    EXPECT_TRUE(VisibilityNetwork(dem,p,2.0,2.0,100.0,seen).empty());
}

TEST(GisAlgorithmsSuite, GeneralizeCoverage)
{
    //(two squares with a shared zigzag border, and an island in a hole of the right one)
    Ring2 border;
    for(int i = 0; i <= 20; i++) border.push_back({10.0 + ((i > 0 && i < 20)? (i % 2? 0.2 : -0.2) : 0.0),(double)(i)});
    Ring2 a = {{0,0}};
    a.insert(a.end(),border.begin(),border.end());
    a.push_back({0,20});
    Ring2 b = {{20,0},{20,20}};
    for(int i = 20; i >= 0; i--) b.push_back(border[(size_t)(i)]);
    Ring2 hole = {{14,8},{16,8},{16.05,10},{16,12},{14,12}}, island = {{14,8},{14,12},{16,12},{16.05,10},{16,8}};
    std::vector<Shape2> in = {{Poly2{{a}}},{Poly2{{b,hole}}},{Poly2{{island}}}};
    CoverageOptions o;
    o.tolerance = 0.5;
    CoverageReport rep;
    std::vector<Shape2> out = GeneralizeCoverage(in,o,rep);
    ASSERT_EQ(out.size(),3u);
    EXPECT_EQ(rep.nodes,2u);                         // the ends of the shared border
    EXPECT_LT(rep.vertices_out,rep.vertices_in / 2);
    //(the shared border is the same straight line in both)
    auto has = [](const Ring2 & r, double x, double y) { for(auto & p : r) if(std::fabs(p.x - x) < 1e-9 && std::fabs(p.y - y) < 1e-9) return true; return false; };
    EXPECT_EQ(out[0][0].rings[0].size(),4u);
    EXPECT_TRUE(has(out[0][0].rings[0],10,0) && has(out[0][0].rings[0],10,20));
    EXPECT_TRUE(has(out[1][0].rings[0],10,0) && has(out[1][0].rings[0],10,20));
    //(the hole and the island stay the same ring)
    ASSERT_EQ(out[1][0].rings.size(),2u);
    ASSERT_EQ(out[2][0].rings[0].size(),out[1][0].rings[1].size());
    for(auto & p : out[2][0].rings[0]) EXPECT_TRUE(has(out[1][0].rings[1],p.x,p.y));
    //(a tolerance larger than the island: the island and its hole go together)
    o.tolerance = 3;
    out = GeneralizeCoverage(in,o,rep);
    EXPECT_TRUE(out[2].empty());
    EXPECT_EQ(out[1][0].rings.size(),1u);
    //(douglas peucker, visvalingam and chaikin keep the ends)
    std::vector<P2> line = {{0,0},{1,0.1},{2,-0.1},{3,5},{4,6},{5,7}};
    std::vector<P2> dp = DouglasPeucker(line,0.5);
    EXPECT_EQ(dp.front().x,0.0); EXPECT_EQ(dp.back().x,5.0); EXPECT_LT(dp.size(),line.size());
    EXPECT_EQ(Visvalingam(line,0.5).back().x,5.0);
    std::vector<P2> ch = Chaikin(line,2);
    EXPECT_EQ(ch.front().x,0.0); EXPECT_EQ(ch.back().x,5.0); EXPECT_GT(ch.size(),line.size());
}

TEST(GisAlgorithmsSuite, Animation)
{
    for(const std::string & n : EasingNames())
    {
        EXPECT_NEAR(Ease(n,0.0),0.0,1e-9) << n;
        EXPECT_NEAR(Ease(n,1.0),1.0,1e-9) << n;
    }
    EXPECT_NEAR(Ease("linear",0.3),0.3,1e-12);
    EXPECT_LT(Ease("in",0.5),0.5);
    EXPECT_GT(Ease("out",0.5),0.5);
    EXPECT_GT(Ease("back",0.6),Ease("linear",0.6));            // overshoots
    //(a track: eased between keys, held outside them)
    Track t;
    t.Key(10.0,100.0);
    t.Key(0.0,0.0,"in_out");
    EXPECT_NEAR(t.At(-5.0),0.0,1e-12);
    EXPECT_NEAR(t.At(5.0),50.0,1e-9);
    EXPECT_LT(t.At(2.0),20.0);
    EXPECT_NEAR(t.At(20.0),100.0,1e-12);
    //(angles the short way round)
    Track a;
    a.angle = true;
    a.Key(0.0,350.0);
    a.Key(1.0,10.0);
    EXPECT_NEAR(a.At(0.5),0.0,1e-9);
    EXPECT_NEAR(a.At(0.25),355.0,1e-9);
    //(a timeline with eased spacing of the frames)
    Timeline tl;
    tl.start = 6; tl.end = 18; tl.frames = 5;
    EXPECT_NEAR(tl.Time(2),12.0,1e-12);
    tl.time_ease = "in";
    EXPECT_LT(tl.Time(1) - tl.Time(0),tl.Time(4) - tl.Time(3));
    //(the index: frames in the order of their times, a missing layer repeats its file)
    History h;
    h.Set(1.0,"water","w1.tif");
    h.Set(0.0,"water","w0.tif");
    h.Set(0.0,"dem","dem.tif");
    ASSERT_EQ(h.times.size(),2u);
    EXPECT_EQ(h.times[0],0.0);
    std::string j = h.Json();
    EXPECT_NE(j.find("\"fasthazard-simulation-history\""),std::string::npos);
    EXPECT_NE(j.find("[\"w1.tif\",\"dem.tif\"]"),std::string::npos) << j;
    EXPECT_EQ(History::FileName("a b",3),"a_b_00003.tif");
}

TEST(GisAlgorithmsSuite, LandscapeEvolution)
{
    //(a tilted plane: the volume lost is what was eroded minus what was deposited; channels lower the mean)
    int n = 60;
    Grid z(n,n,10.0,0.0f);
    for(int r = 0; r < n; r++) for(int c = 0; c < n; c++) z.at(r,c) = (float)(0.5 * (n - 1 - r) + 0.2 * std::sin(c * 1.7) * std::cos(r * 0.9));
    Grid z0 = z;
    EvolutionOptions o;
    o.years_per_step = 50;
    double ero = 0, dep = 0;
    for(int k = 0; k < 10; k++) { EvolutionStep s = EvolveStep(z,o); for(size_t i = 0; i < z.v.size(); i++) { ero += s.erosion.v[i]; dep += s.deposition.v[i]; } }
    double lost = 0;
    for(size_t i = 0; i < z.v.size(); i++) lost += z0.v[i] - z.v[i];
    EXPECT_GT(ero,0.0);
    EXPECT_NEAR(lost,ero - dep,0.01 * ero + 1.0);
    EXPECT_FLOAT_EQ(z.at(0,30),z0.at(0,30));                       // the edges are the base level
    //(a steep slope onto a plain: a fan at its foot)
    Grid f(60,30,10.0,0.0f), out(60,30,10.0,0.0f);
    for(int r = 0; r < 60; r++) for(int c = 0; c < 30; c++) f.at(r,c) = r < 30? (float)(30.0 + (30 - r) * 2.0 - 0.5 * std::fabs(c - 15)) : (float)((60 - r) * 0.02);
    for(int c = 0; c < 30; c++) out.at(59,c) = 1.0f;
    EvolutionOptions o2;
    o2.years_per_step = 20;
    o2.fixed_edges = false;
    double foot = 0, slope = 0;
    for(int k = 0; k < 10; k++) { EvolutionStep s = EvolveStep(f,o2,nullptr,&out); for(int c = 0; c < 30; c++) { for(int r = 30; r < 36; r++) foot += s.deposition.at(r,c); for(int r = 5; r < 20; r++) slope += s.deposition.at(r,c); } }
    EXPECT_GT(foot,5.0 * slope);
    //(creep alone conserves the volume and smooths a step)
    Grid d(30,30,1.0,0.0f);
    for(int r = 0; r < 30; r++) for(int c = 0; c < 15; c++) d.at(r,c) = 1.0f;
    EvolutionOptions o3;
    o3.kt = 0; o3.ke = 0; o3.creep = 0.1; o3.years_per_step = 10; o3.fixed_edges = false;
    double m0 = std::accumulate(d.v.begin(),d.v.end(),0.0);
    EvolveStep(d,o3);
    EXPECT_NEAR(std::accumulate(d.v.begin(),d.v.end(),0.0),m0,1e-3);
    EXPECT_GT(d.at(15,15),0.2f);
    EXPECT_LT(d.at(15,14),0.8f);
}

TEST(GisAlgorithmsSuite, Groundwater)
{
    //(between two fixed heads: linear heads, the flow K A dh / L)
    Aquifer a;
    a.rows = 1; a.cols = 51; a.layers = 1; a.dx = a.dy = 10; a.dz = {10};
    size_t N = a.N();
    a.kh.assign(N,5); a.kv.assign(N,5); a.ss.assign(N,1e-4); a.head0.assign(N,0); a.fixed.assign(N,NAN); a.source.assign(N,0);
    a.fixed[0] = 10; a.fixed[50] = 0;
    GroundwaterResult r = GroundwaterFlow(a,0,1);
    EXPECT_NEAR(r.head[25],5.0,1e-6);
    EXPECT_NEAR(r.head[40],2.0,1e-6);
    EXPECT_NEAR(r.balance.fixed_out,10.0,1e-6);
    EXPECT_GT(r.vx[25],0.0);                                       // flows east, down the gradient
    //(recharge between two rivers: the parabolic mound R x (L - x) / 2T)
    for(double & s : a.source) s = 0.001 * a.dx * a.dy;
    a.fixed[0] = 0;
    r = GroundwaterFlow(a,0,1);
    EXPECT_NEAR(r.head[25],0.001 / (2 * 50.0) * 250 * 250,1e-6);
    EXPECT_NEAR(r.balance.fixed_out,r.balance.recharge,1e-6);
    //(a pumping well in the lower layer of two: the deepest drawdown below it, the balance closes, transient below steady)
    Aquifer b;
    b.rows = 21; b.cols = 21; b.layers = 2; b.dx = b.dy = 20; b.dz = {10,10};
    N = b.N();
    b.kh.assign(N,10); b.kv.assign(N,1); b.ss.assign(N,1e-4); b.head0.assign(N,20); b.fixed.assign(N,NAN); b.source.assign(N,0);
    for(int rr = 0; rr < 21; rr++) for(int cc = 0; cc < 21; cc++) if(rr == 0 || cc == 0 || rr == 20 || cc == 20) b.fixed[b.Id(0,rr,cc)] = 20;
    b.source[b.Id(1,10,10)] = -500;
    GroundwaterResult g = GroundwaterFlow(b,0,1);
    double bottom = 20 - g.head[b.Id(1,10,10)], topd = 20 - g.head[b.Id(0,10,10)], edge = 20 - g.head[b.Id(0,10,2)];
    EXPECT_GT(bottom,topd);
    EXPECT_GT(topd,edge);
    EXPECT_NEAR(g.balance.fixed_in,500.0,1e-3);
    GroundwaterResult t = GroundwaterFlow(b,0.01,1);
    EXPECT_LT(20 - t.head[b.Id(1,10,10)],bottom);
}

TEST(GisAlgorithmsSuite, GroundwaterSeepage)
{
    //(a V shaped valley with recharge and no fixed heads: the water seeps out in the valley, the balance closes, more
    // recharge wets a wider valley floor)
    auto run = [](double recharge, int & seeping, GroundwaterResult & r)
    {
        Aquifer a;
        a.rows = 1; a.cols = 101; a.layers = 1; a.dx = a.dy = 10; a.dz = {20};
        size_t N = a.N();
        a.kh.assign(N,1); a.kv.assign(N,1); a.ss.assign(N,1e-4); a.head0.assign(N,0); a.fixed.assign(N,NAN); a.source.assign(N,recharge * 100);
        std::vector<double> top(N);
        for(size_t i = 0; i < N; i++) top[i] = std::fabs((double)(i) - 50) * 0.5;
        r = GroundwaterFlowSeepage(a,top,0,1,&seeping);
        double over = 0;
        for(size_t i = 0; i < N; i++) over = std::max(over,r.head[i] - top[i]);
        return over;
    };
    int s1 = 0, s2 = 0;
    GroundwaterResult r1, r2;
    double o1 = run(0.0002,s1,r1), o2 = run(0.002,s2,r2);
    EXPECT_NEAR(r1.balance.seepage,r1.balance.recharge,1e-6 * r1.balance.recharge + 1e-9);
    EXPECT_NEAR(r2.balance.seepage,r2.balance.recharge,1e-6 * r2.balance.recharge + 1e-9);
    EXPECT_GE(s1,1);
    EXPECT_GT(s2,s1);
    EXPECT_LT(o1,1.0);                                             // only the resistance of the drains above the terrain
    EXPECT_LT(o2,1.0);
}

TEST(GisAlgorithmsSuite, UrbanGrowth)
{
    //(a town that grew from 8 to 12 cells radius: the fitted potential falls with distance and steep slopes; the
    // growth stays near the town, off the steep side and out of the mask)
    int n = 100;
    Grid dist(n,n,30,0.0f), slope(n,n,30,0.0f), dev(n,n,30,0.0f), early(n,n,30,0.0f), mask(n,n,30,1.0f);
    for(int r = 0; r < n; r++) for(int c = 0; c < n; c++)
    {
        double d = std::hypot(r - 50,c - 30);
        dist.at(r,c) = (float)(d); slope.at(r,c) = c > 70? 20.0f : 2.0f;
        early.at(r,c) = d < 8? 1.0f : 0.0f; dev.at(r,c) = d < 12? 1.0f : 0.0f;
        if(c > 85) mask.at(r,c) = 0.0f;
    }
    UrbanOptions o;
    o.steps = 5; o.demand = 150;
    std::string err;
    UrbanResult u = UrbanGrowth({&dist,&slope},dev,&early,&mask,o,{},&err);
    ASSERT_TRUE(err.empty()) << err;
    ASSERT_EQ(u.model.coef.size(),4u);
    EXPECT_LT(u.model.coef[1],0.0);                                // farther: less likely
    EXPECT_GT(u.model.coef[3],0.0);                                // more pressure: more likely
    EXPECT_EQ(u.developed,750);
    int near = 0, far = 0, masked = 0;
    for(int r = 0; r < n; r++) for(int c = 0; c < n; c++) { float s = u.step.at(r,c); if(!(s > 0)) continue; if(dist.at(r,c) < 25) near++; else far++; if(c > 85) masked++; }
    EXPECT_GT(near,10 * far);
    EXPECT_EQ(masked,0);
    //(given coefficients; too few of them is an error)
    UrbanResult g = UrbanGrowth({&dist},dev,nullptr,nullptr,o,{-2.0,-0.1,0.05},&err);
    EXPECT_EQ(g.developed,750);
    std::string e2;
    UrbanGrowth({&dist},dev,nullptr,nullptr,o,{1.0},&e2);
    EXPECT_FALSE(e2.empty());
}
