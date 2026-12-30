// (MinGW in strict C++ mode has no M_PI in <cmath>)
#include <cmath>
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
// EXPERIMENTAL: the live multi-hazard model (experimental/multihazard/mhcoupler.h) on the real lidar of the steep
// island in the example data (data/examples/data/island_dem.tif, 20 m): rain wets the soils until slopes fail and run
// out as debris flows that carry boulders, a storm throws trees on the exposed ridges first, and the wind sets up a
// lake as the shallow-water balance says. Water is conserved through rain, infiltration, failures and the edges.
// (The island has no canopy map: where trees are needed, the tests assume a forest of 20 m on the gentler slopes.)

#include <gtest/gtest.h>
#include "test_helpers.h"
#include "experimental/multihazard/mhcoupler.h"
#include "visualization/fhkernel.h"

using namespace fhexp::multihazard;

namespace
{
// a block of the island (inside it, no sea), n by n cells of 20 m
std::unique_ptr<GeoMapf> IslandBlock(int r0, int c0, int n)
{
    FHTestInit();
    std::string f = (std::filesystem::path(FH_TEST_DATA_DIR) / "examples" / "data" / "island_dem.tif").string();
    std::unique_ptr<GeoMapf> island(readRaster(f));
    if(!island) return nullptr;
    std::unique_ptr<GeoMapf> dem(FHTestValley(n,n,20.0));
    for(int r = 0; r < n; r++) for(int c = 0; c < n; c++) dem->data[r][c] = island->data[r0 + r][c0 + c];
    return dem;
}

MHSettings StormSettings(double rain, double duration)
{
    MHSettings S;
    S.landslides = true;
    S.SetRain(rain);
    S.duration = duration;
    S.slope.soil_depth = 1.0;
    S.slope.friction_deg = 33.0;
    S.slope.cohesion = 2500.0;
    S.slope.wetness0 = 0.7;
    S.slope.ks = rain / 3.6e6;
    return S;
}

double Slope(const MultiHazard & m, size_t i)
{
    return m.slopes.SlopeAngle(m.flow.z,(int)(i / (size_t)(m.flow.nc)),(int)(i % (size_t)(m.flow.nc))) * 180.0 / M_PI;
}
}

TEST(ExperimentalMultiHazardSuite, WithoutRainTheSlopesStand)
{
    std::unique_ptr<GeoMapf> dem = IslandBlock(180,100,100);
    ASSERT_TRUE(dem);
    MultiHazard m;
    ASSERT_TRUE(m.Setup(dem.get(),nullptr,nullptr,nullptr,StormSettings(0.0,600.0))) << m.error;
    ASSERT_TRUE(m.Run()) << m.error;
    EXPECT_EQ(m.released_volume,0.0);
    EXPECT_TRUE(m.events.empty());
}

// a slope that just stands loses its foot: the scarp makes the soil above it fail in turn, up to where the slope is gentler
TEST(ExperimentalMultiHazardSuite, AFailureGrowsUpToWhereTheSlopeStands)
{
    const int nr = 60, nc = 9;
    SlopeParams p;
    p.soil_depth = 1.5; p.cohesion = 6500.0; p.cohesion_spread = 0.0; p.wetness0 = 1.0;
    SlopeField f;
    f.Init(nr,nc,10.0,10.0,p);
    f.depth_given = true;
    std::vector<double> z(f.depth.size());
    for(int r = nr - 1; r >= 0; r--) for(int c = 0; c < nc; c++) z[r * nc + c] = r == nr - 1? 0.0 : z[(r + 1) * nc + c] + 10.0 * (r >= 25? 0.6 : 0.3);
    const std::vector<uint8_t> active(z.size(),1);
    const auto no_roots = [](size_t) { return 0.0; };
    std::vector<size_t> failing;
    f.Check(z,active,no_roots,failing,true);
    ASSERT_TRUE(failing.empty()) << "the slope does not stand by itself";
    int failed = 0, rounds = 0;
    const auto fail = [&](size_t i) { z[i] -= f.depth[i]; f.Fail((int)(i) / nc,(int)(i) % nc); failed++; };
    for(int c = 3; c < 6; c++) fail((size_t)(50) * nc + c);
    for(f.Check(z,active,no_roots,failing); !failing.empty(); f.Check(z,active,no_roots,failing),rounds++) for(size_t i : failing) fail(i);
    EXPECT_GT(rounds,10);
    EXPECT_GT(failed,20 * nc);
    for(int r = 0; r < 20; r++) for(int c = 0; c < nc; c++) EXPECT_FALSE(f.failed[r * nc + c]) << "the gentle slope failed in row " << r;
}

// the weak and strong spots of the soil have their own size, not that of the cells
TEST(ExperimentalMultiHazardSuite, TheSpotsOfWeakSoilDoNotFollowTheCells)
{
    for(double cell : {10.0,20.0})
    {
        SlopeParams p;
        SlopeField f;
        f.Init(400,400,cell,cell,p);
        double mean = 0, var = 0, along = 0;
        const int lag = (int)(p.spot_size / cell);
        for(double c : f.cohesion) mean += c / f.cohesion.size();
        for(int r = 0; r < 400; r++) for(int c = 0; c < 400 - lag; c++)
        {
            const double a = f.cohesion[r * 400 + c] - mean, b = f.cohesion[r * 400 + c + lag] - mean;
            var += a * a; along += a * b;
        }
        EXPECT_NEAR(mean,p.cohesion,0.03 * p.cohesion) << cell;
        EXPECT_NEAR(std::sqrt(var / (400.0 * (400 - lag))),p.cohesion_spread * p.cohesion,0.05 * p.cohesion) << cell;
        EXPECT_NEAR(along / var,std::exp(-0.5),0.08) << "at the size of a spot, with cells of " << cell << " m";
    }
}

// the same storm with the flow on the GPU: as much soil fails, and it runs as far (Mesa's llvmpipe under Xvfb is a GPU)
TEST(ExperimentalMultiHazardSuite, TheFlowOnTheGpuGivesTheSame)
{
    if(FHKernelDevice().rfind("GPU",0) != 0) GTEST_SKIP() << "no GPU: " << FHKernelDevice();
    std::unique_ptr<GeoMapf> dem = IslandBlock(180,100,60);
    ASSERT_TRUE(dem);
    MHSettings S = StormSettings(200.0,900.0);
    S.bodies = false;
    MultiHazard c, g;
    ASSERT_TRUE(c.Setup(dem.get(),nullptr,nullptr,nullptr,S)) << c.error;
    ASSERT_TRUE(c.Run()) << c.error;
    S.gpu = FHWithGpu;
    ASSERT_TRUE(g.Setup(dem.get(),nullptr,nullptr,nullptr,S)) << g.error;
    std::string said;
    g.log = [&](const std::string & x) { said += x + " "; };
    ASSERT_TRUE(g.Run()) << g.error;
    EXPECT_EQ(said.find("can not"),std::string::npos) << said;
    ASSERT_GT(c.released_volume,0.0);
    EXPECT_NEAR(g.flow.time,c.flow.time,1e-6);
    EXPECT_NEAR(g.released_volume,c.released_volume,0.02 * c.released_volume);
    EXPECT_NEAR(g.flow.Volume(),c.flow.Volume(),0.01 * c.flow.Volume());
    // single cells are not the same: many small flows meet, and on the CPU itself 1 mm in the bed of one cell moves the
    // largest depths by 20% as a whole. The ground that is reached and the outflow are
    int reached_c = 0, reached_g = 0;
    double l1 = 0, sum = 0;
    for(size_t i = 0; i < c.flow.h.size(); i++)
    {
        l1 += std::fabs(g.flow.h_max[i] - c.flow.h_max[i]); sum += c.flow.h_max[i];
        reached_c += c.flow.h_max[i] > 0.2; reached_g += g.flow.h_max[i] > 0.2;
    }
    EXPECT_LT(l1,0.4 * sum) << "the largest depth differs by " << 100.0 * l1 / sum << "% as a whole";
    EXPECT_NEAR(reached_g,reached_c,0.05 * reached_c);
    EXPECT_NEAR(g.flow.volume_out,c.flow.volume_out,0.1 * c.flow.volume_out);
    const double in = g.released_volume + g.rain_volume - g.infiltrated_volume;
    EXPECT_NEAR(g.flow.Volume() + g.flow.volume_out,in,1e-3 * in);
}

TEST(ExperimentalMultiHazardSuite, RainTriggersLandslidesThatRunOutWithBoulders)
{
    std::unique_ptr<GeoMapf> dem = IslandBlock(180,100,100);
    ASSERT_TRUE(dem);
    MHSettings S = StormSettings(200.0,1200.0);
    S.slope.cohesion = 6500.0;     // (soil that stands on the steep slopes before the storm)
    S.bodies = true;
    S.boulders_per_release = 3;
    MultiHazard m;
    ASSERT_TRUE(m.Setup(dem.get(),nullptr,nullptr,nullptr,S)) << m.error;
    std::vector<double> before(m.flow.z.size());     // (the slopes before the failures cut into them)
    for(size_t i = 0; i < before.size(); i++) before[i] = Slope(m,i);
    // the boulders' start, to see them move
    ASSERT_TRUE(m.Run()) << m.error;
    //slopes failed during the storm, not at the start
    ASSERT_GT(m.released_volume,0.0);
    ASSERT_FALSE(m.events.empty());
    EXPECT_EQ(m.events.front().kind,"release");
    EXPECT_GT(m.events.front().t,0.0) << "a slope failed before the rain wetted it";
    //on the steeper slopes: the failed cells are steeper than the island's typical slope
    double s_failed = 0, s_all = 0; int n_failed = 0, n_all = 0;
    for(size_t i = 0; i < m.released.size(); i++)
    {
        if(!m.flow.active[i]) continue;
        double s = before[i];
        s_all += s; n_all++;
        if(m.released[i] > 0.0) { s_failed += s; n_failed++; }
    }
    ASSERT_GT(n_failed,0);
    std::cout << n_failed << " cells failed (" << m.released_volume << " m3), first at " << m.events.front().t << " s; their slope " << s_failed / n_failed
              << " degrees, all " << s_all / n_all << "; " << m.bodies.Count() << " boulders" << std::endl;
    EXPECT_GT(s_failed / n_failed,s_all / n_all + 3.0) << "failed slopes " << s_failed / n_failed << " degrees, all " << s_all / n_all;
    //as landslides, not as loose cells
    int together = 0;
    for(int r = 1; r < 179; r++) for(int c = 1; c < 179; c++)
    {
        if(m.released[m.flow.Id(r,c)] <= 0.0) continue;
        int beside = 0;
        for(int dr = -1; dr <= 1; dr++) for(int dc = -1; dc <= 1; dc++) beside += (dr || dc) && m.released[m.flow.Id(r + dr,c + dc)] > 0.0;
        together += beside >= 2;
    }
    EXPECT_GT(together,n_failed * 3 / 4) << "the failed cells do not gather into landslides";
    //they ran out: material reached cells that did not fail, and lower down
    int reached = 0;
    for(size_t i = 0; i < m.released.size(); i++) if(m.released[i] == 0.0 && m.flow.h_max[i] > 0.2) reached++;
    EXPECT_GT(reached,n_failed / 2) << "the debris stayed where it failed";
    //water and soil are conserved: what is in the flow and what left equals the failures and the rain that did not infiltrate
    double in = m.released_volume + m.rain_volume - m.infiltrated_volume;
    double now = m.flow.Volume() + m.flow.volume_out;
    EXPECT_NEAR(now,in,1e-3 * in);
    //the boulders of the failures went down the slopes
    ASSERT_GT(m.bodies.Count(),0);
    int down = 0, total = 0;
    for(const BodyState & b : m.bodies.States())
    {
        const std::vector<double> & p = m.bodies.Path(b.id);
        if(p.size() < 6) continue;
        total++;
        if(p[p.size() - 2] < p[1] - 5.0) down++;
    }
    ASSERT_GT(total,0);
    EXPECT_GT(down,total / 2) << down << " of " << total << " boulders went down more than 5 m";
}

TEST(ExperimentalMultiHazardSuite, WindSetsUpALake)
{
    //a flat lake of 2 m depth, 2 km long, in a basin; a wind of 20 m/s along it for an hour: the surface tilts by
    //dEta/dx = tau / (rho g h), tau = rho_air Cd U^2 (the steady balance of a closed basin)
    int R = 20, C = 100;
    double dx = 20.0;
    std::unique_ptr<GeoMapf> dem(FHTestValley(R,C,dx));
    for(int r = 0; r < R; r++) for(int c = 0; c < C; c++) dem->data[r][c] = (r == 0 || c == 0 || r == R - 1 || c == C - 1)? 10.0f : 0.0f;
    std::unique_ptr<GeoMapf> lake(dem->GetCopy0());
    for(int r = 0; r < R; r++) for(int c = 0; c < C; c++) lake->data[r][c] = dem->data[r][c] > 5.0f? 0.0f : 2.0f;
    MHSettings S;
    S.material = "water";
    S.release_alpha = 0.0;
    S.wind = true;
    S.wind_speed = {20.0}; S.wind_dir = {270.0};    // from the west: towards the east (columns)
    S.wind_every = 1e9;                              // (one wind field)
    S.wind_coarsen = 2;
    S.wind_iterations = 800;
    S.duration = 3600.0;
    MultiHazard m;
    ASSERT_TRUE(m.Setup(dem.get(),nullptr,nullptr,lake.get(),S)) << m.error;
    m.flow.p.manning = 0.02;
    m.flow.p.open_boundaries = false;
    // the set-up averaged over the last quarter hour: the lake seiches about it
    double slope = 0; int ns = 0;
    for(double t = 600.0; t <= S.duration + 1e-9; t += 30.0)
    {
        ASSERT_TRUE(m.Run(t)) << m.error;
        if(t < S.duration - 900.0) continue;
        double sx = 0, sy = 0, sxx = 0, sxy = 0; int n = 0;
        for(int c = 10; c < C - 10; c++)
        {
            size_t i = m.flow.Id(R / 2,c);
            double x = c * dx, y = m.flow.z[i] + m.flow.h[i];
            sx += x; sy += y; sxx += x * x; sxy += x * y; n++;
        }
        slope += (n * sxy - sx * sy) / (n * sxx - sx * sx); ns++;
    }
    slope /= ns;
    //the wind at 10 m over the lake is about the wind given
    double U = 0; int n = 0;
    for(int c = 20; c < 80; c++) { U += m.wind_u[m.flow.Id(R / 2,c)]; n++; }
    U /= n;
    EXPECT_NEAR(U,20.0,4.0);
    double tau = 1.225 * S.wind_drag * U * U;
    double expect = tau / (1000.0 * 9.81 * 2.0);
    std::cout << "set-up slope " << slope << ", the balance " << expect << " (wind at 10 m " << U << " m/s)" << std::endl;
    EXPECT_GT(slope,0.0) << "the water piles up downwind";
    EXPECT_NEAR(slope,expect,0.35 * expect) << "set-up slope " << slope << ", the balance " << expect;
}

TEST(ExperimentalMultiHazardSuite, StormThrowsTreesOnTheExposedRidgesFirst)
{
    std::unique_ptr<GeoMapf> dem = IslandBlock(180,100,75);
    ASSERT_TRUE(dem);
    std::unique_ptr<GeoMapf> canopy(dem->GetCopy0());
    for(int r = 0; r < 75; r++) for(int c = 0; c < 75; c++) canopy->data[r][c] = 20.0f;
    auto run = [&](double speed, MultiHazard & m)
    {
        MHSettings S;
        S.wind = true; S.trees = true;
        S.wind_speed = {speed}; S.wind_dir = {270.0};
        S.wind_coarsen = 3; S.wind_iterations = 1500;
        S.duration = 1.0;
        S.material = "water";
        ASSERT_TRUE(m.Setup(dem.get(),canopy.get(),nullptr,nullptr,S)) << m.error;
        ASSERT_TRUE(m.Run()) << m.error;
    };
    MultiHazard calm, storm;
    run(10.0,calm);
    double fallen_calm = 0;
    for(double f : calm.trees.fallen) fallen_calm += f;
    EXPECT_EQ(fallen_calm,0.0) << "a breeze of 10 m/s throws no trees";
    run(20.0,storm);
    //the high and the low tenth of the block
    std::vector<float> z;
    for(int r = 0; r < 75; r++) for(int c = 0; c < 75; c++) z.push_back(dem->data[r][c]);
    std::sort(z.begin(),z.end());
    float lo = z[z.size() / 10], hi = z[z.size() * 9 / 10];
    double f_hi = 0, f_lo = 0; int n_hi = 0, n_lo = 0;
    for(int r = 3; r < 72; r++) for(int c = 3; c < 72; c++)
    {
        size_t i = storm.flow.Id(r,c);
        if(dem->data[r][c] >= hi) { f_hi += storm.trees.fallen[i]; n_hi++; }
        if(dem->data[r][c] <= lo) { f_lo += storm.trees.fallen[i]; n_lo++; }
    }
    ASSERT_GT(n_hi,10); ASSERT_GT(n_lo,10);
    std::cout << "trees thrown: ridges " << f_hi / n_hi << ", valleys " << f_lo / n_lo << std::endl;
    EXPECT_GT(f_hi / n_hi,0.05) << "a storm of 20 m/s (gusts of 30 m/s and more on the ridges) throws trees there";
    EXPECT_GT(f_hi / n_hi,f_lo / n_lo + 0.05) << "ridges " << f_hi / n_hi << ", valleys " << f_lo / n_lo;
    ASSERT_FALSE(storm.events.empty());
    bool thrown = false;
    for(const MHEvent & e : storm.events) if(e.kind == "windthrow") thrown = true;
    EXPECT_TRUE(thrown);
}

// a storm as text: its rows, the rain of it, and the errors in words
TEST(ExperimentalMultiHazardSuite, StormAsText)
{
    Storm storm;
    std::string err;
    ASSERT_TRUE(Storm::Parse("60, 45, 28, 435; 0,10,12,60\n180,0,15,180",storm,err)) << err;
    ASSERT_EQ(storm.steps.size(),3u);
    EXPECT_EQ(storm.steps[0].rain,10.0);                          // in the order of the time
    EXPECT_EQ(storm.steps[1].direction,75.0);
    EXPECT_NEAR(storm.RainTotal(),10.0 + 90.0,1e-9);              // an hour of 10, two of 45 mm/h
    EXPECT_EQ(storm.Minutes(),180.0);
    Storm again;
    ASSERT_TRUE(Storm::Parse(storm.Text(),again,err)) << err;
    EXPECT_EQ(again.Text(),storm.Text());
    for(const char * wrong : {"","0,10,12,60","0,10,12;60,0,0","0,10,x,60;60,0,0,0","0,-1,5,60;60,0,0,0"}) EXPECT_FALSE(Storm::Parse(wrong,again,err)) << wrong;
    for(const Storm & s : {Storm::Shower(),Storm::WinterStorm(),Storm::Hurricane()}) { EXPECT_GT(s.RainTotal(),30.0); EXPECT_GT(s.Minutes(),30.0); }
}

// the rain of a storm falls in its steps: what fell is what the timeline says
TEST(ExperimentalMultiHazardSuite, RainFollowsTheStorm)
{
    std::unique_ptr<GeoMapf> dem = IslandBlock(180,100,40);
    ASSERT_TRUE(dem);
    Storm storm;
    std::string err;
    ASSERT_TRUE(Storm::Parse("0,0,5,270; 5,120,20,270; 10,30,10,0; 20,0,5,90",storm,err)) << err;
    MHSettings S = StormSettings(0.0,1.0);
    S.landslides = false;
    S.SetStorm(storm);
    EXPECT_EQ(S.duration,1200.0);
    MultiHazard m;
    ASSERT_TRUE(m.Setup(dem.get(),nullptr,nullptr,nullptr,S)) << m.error;
    double dir;
    EXPECT_NEAR(m.WindAt(150.0,dir),12.5,1e-9);
    EXPECT_NEAR(m.WindAt(450.0,dir),15.0,1e-9);
    EXPECT_NEAR(dir,315.0,1e-9);                                  // from the west to the north by the short way
    ASSERT_TRUE(m.Run()) << m.error;
    double mm = 1000.0 * m.rain_volume / (40.0 * 40.0 * 400.0);
    EXPECT_NEAR(mm,storm.RainTotal(),0.03 * storm.RainTotal());
}

TEST(ExperimentalMultiHazardSuite, AMapGivesTheDepthOfTheSoil)
{
    // a shallow soil fills up: less of the rain goes into the ground than in a deep one; a map of another size is refused
    std::unique_ptr<GeoMapf> dem = IslandBlock(180,100,50), soil(dem->GetCopy0());
    auto taken = [&](float depth)
    {
        soil->setAllValue(depth);
        MultiHazard m;
        EXPECT_TRUE(m.Setup(dem.get(),nullptr,nullptr,nullptr,StormSettings(60.0,1800.0),soil.get())) << m.error;
        EXPECT_TRUE(m.Run()) << m.error;
        return m.infiltrated_volume;
    };
    EXPECT_LT(taken(0.02f),0.7 * taken(1.0f));
    GeoMapf other(MaskedRaster<float>(5,5,0.0,0.0,1.0,-1.0),FHTestWKT(),"");
    MultiHazard m;
    EXPECT_FALSE(m.Setup(dem.get(),nullptr,nullptr,nullptr,StormSettings(60.0,1800.0),&other));
}
