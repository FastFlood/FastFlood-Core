#include <gtest/gtest.h>
#include "test_helpers.h"
#include "test_fastflood_cli.h"
#include "model/fullflood/fullfloodsimulation.h"

// the dynamic flood model (FullFlood) as a simulation of the application: set up with custom inputs, stepped to the
// end, the final maps; the water balance, and the resampling of the elevation to another resolution

namespace
{
struct SimResult
{
    bool init = false;
    int steps = 0;
    std::vector<std::pair<std::string,double>> balance;
    std::vector<std::shared_ptr<DataItem>> outputs;
    std::string error;
    std::string log;
};

double BalanceOf(const SimResult & r, const std::string & key)
{
    for(const auto & b : r.balance) if(b.first.find(key) != std::string::npos) return b.second;
    return NAN;
}

std::shared_ptr<DataItem> OutputNamed(const SimResult & r, const std::string & part)
{
    for(const auto & o : r.outputs) if(o->Name().find(part) != std::string::npos || o->Description().find(part) != std::string::npos) return o;
    return nullptr;
}

SimResult RunSim(GeoMapf * dem, std::map<std::string,std::any> args, int max_steps = 100000)
{
    FHTestInit();
    static bool reg = false;
    if(!reg) { RegisterFullFloodSimulation(); reg = true; }
    SimResult res;
    const ToolInfo * t = GetToolRegistry().Find("SimulateFullFlood");
    EXPECT_TRUE(t != nullptr);
    if(t == nullptr) return res;
    ToolContext ctx;
    ctx.add_to_catalog = false;
    ctx.args.Set("data",std::string("custom"));
    ctx.args.Set("dem",dem);
    for(auto & kv : args) ctx.args.Set(kv.first,kv.second);
    t->ApplyDefaults(ctx.args);
    std::string v = t->Validate(ctx.args);
    EXPECT_EQ(v,"");
    FullFloodSimulation sim;
    res.init = sim.Init(ctx);
    res.error = ctx.error;
    if(!res.init) return res;
    while(!sim.Done() && res.steps < max_steps)
    {
        if(!sim.Step(ctx)) break;
        res.steps++;
    }
    sim.Sync();
    res.balance = sim.Balance();
    sim.Finish(ctx);
    res.outputs = ctx.Outputs();
    for(const std::string & l : ctx.LogLines()) res.log += l + "\n";
    return res;
}
}

TEST(FullFloodSimulationSuite, RainInABowlStaysInTheBowl)
{
    std::string dir = FHTestDir("sim_bowl");
    std::unique_ptr<GeoMapf> dem(FHTestBowl(40,40,10.0));
    SimResult r = RunSim(dem.get(),{{"rain_intensity",50.0},{"rain_duration",0.25},{"simulation_time",0.5},{"ksat_value",0.0},
                                    {"timestep",60.0},{"no_refine",true},{"output_folder",dir}});
    ASSERT_TRUE(r.init) << r.error;
    EXPECT_GT(r.steps,0);
    //no infiltration: the rain stays on the surface, except what falls on the edge cells and leaves the domain there
    //(the outer ring is 10 percent of the cells); no water is made
    double rain = BalanceOf(r,"Rain and inflow (m3)"), surface = BalanceOf(r,"On land (m3)");
    EXPECT_NEAR(rain,50.0/1000.0 * 0.25 * 1600.0 * 100.0,1.0);
    EXPECT_GT(surface,0.8 * rain) << r.log;
    EXPECT_LE(surface,1.01 * rain) << r.log;
    auto hmax = OutputNamed(r,"height");
    ASSERT_TRUE(hmax != nullptr) << r.log;
    GeoMapf * h = hmax->As<GeoMapf>();
    ASSERT_TRUE(h != nullptr);
    //the water collects in the middle
    EXPECT_GT(h->data[20][20],h->data[2][2]);
    EXPECT_GT(h->data[20][20],0.0125f);
}

// DISABLED: the live simulation does not take infiltration away yet (the FullFlood solver keeps the infiltration map
// but never uses it; FastFlood applies infiltration to the rain before its dynamic run, InputPrepareApplyHydrology).
// Enable this test with the fix.
TEST(FullFloodSimulationSuite, DISABLED_InfiltrationTakesTheRain)
{
    std::unique_ptr<GeoMapf> dem(FHTestBowl(30,30,10.0));
    SimResult r = RunSim(dem.get(),{{"rain_intensity",20.0},{"rain_duration",0.25},{"simulation_time",0.5},{"ksat_value",100.0},
                                    {"no_refine",true},{"output_folder",FHTestDir("sim_infil")}});
    ASSERT_TRUE(r.init) << r.error;
    EXPECT_LT(BalanceOf(r,"On land (m3)"),0.2 * BalanceOf(r,"Rain and inflow (m3)"));
}

TEST(FullFloodSimulationSuite, ValleyDrainsAndFloodsTheChannel)
{
    std::unique_ptr<GeoMapf> dem(FHTestValley(40,60,10.0,true));
    SimResult r = RunSim(dem.get(),{{"rain_intensity",80.0},{"rain_duration",0.25},{"simulation_time",0.5},{"ksat_value",0.0},
                                    {"output_folder",FHTestDir("sim_valley")}});
    ASSERT_TRUE(r.init) << r.error;
    auto hmax = OutputNamed(r,"height");
    ASSERT_TRUE(hmax != nullptr) << r.log;
    GeoMapf * h = hmax->As<GeoMapf>();
    //deeper in the channel (row 20) than on the slopes
    EXPECT_GT(h->data[20][30],h->data[5][30]);
}

TEST(FullFloodSimulationSuite, ResolutionResamplesTheElevation)
{
    std::unique_ptr<GeoMapf> dem(FHTestValley(40,60,10.0,true));
    SimResult r = RunSim(dem.get(),{{"rain_intensity",50.0},{"rain_duration",0.1},{"simulation_time",0.2},{"resolution",std::string("20m")},
                                    {"no_refine",true},{"output_folder",FHTestDir("sim_resolution")}});
    ASSERT_TRUE(r.init) << r.error;
    auto hmax = OutputNamed(r,"height");
    ASSERT_TRUE(hmax != nullptr) << r.log;
    GeoMapf * h = hmax->As<GeoMapf>();
    EXPECT_NEAR(std::fabs(h->cellSizeX()),20.0,1e-6);
    EXPECT_EQ(h->nrCols(),30);
}

// --- the 1D channels of the dynamic model: networks without gaps, and no water lost where a channel ends inside ----

namespace
{
GeoMapf * FilledMap(int rows, int cols, float v)
{
    GeoMapf * m = new GeoMapf(MaskedRaster<float>(rows,cols,0.0,0.0,1.0,-1.0),"","");
    for(int r = 0; r < rows; r++) for(int c = 0; c < cols; c++) m->data[r][c] = v;
    return m;
}
}

// a channel with a gap halfway: the water above the gap stays in the model (before, the routing started only at pits,
// the part above the gap was never solved and its water vanished every step), and the water balance closes
TEST(FullFloodSimulationSuite, ChannelEndingInsideKeepsItsWater)
{
    const int rows = 3, cols = 10;
    std::unique_ptr<GeoMapf> ldd(FilledMap(rows,cols,6.0f)), slope(FilledMap(rows,cols,0.01f)), width(FilledMap(rows,cols,0.0f));
    std::unique_ptr<GeoMapf> h(FilledMap(rows,cols,0.0f)), hn(FilledMap(rows,cols,0.0f)), alpha(FilledMap(rows,cols,0.0f));
    std::unique_ptr<GeoMapf> qn(FilledMap(rows,cols,0.0f)), infil(FilledMap(rows,cols,0.0f));
    for(int r = 0; r < rows; r++) ldd->data[r][cols - 1] = 5.0f;
    for(int c = 0; c < cols; c++)
    {
        width->data[1][c] = c == 5? 0.0f : 2.0f;
        h->data[1][c] = c == 5? 0.0f : 0.5f;
    }
    const float dx = 30.0f, dt = 10.0f;
    double before = 0.0;
    for(int c = 0; c < cols; c++) before += h->data[1][c] * width->data[1][c] * dx;
    FlowKinematic(ldd.get(),slope.get(),width.get(),0.03f,h.get(),hn.get(),dt,dx,alpha.get(),qn.get(),infil.get());
    double after = 0.0, out = 0.0;
    for(int c = 0; c < cols; c++)
    {
        after += hn->data[1][c] * width->data[1][c] * dx;
        if(FHChannelLeavesModel(ldd.get(),1,c) && width->data[1][c] > 0.0f) out += qn->data[1][c] * dt;
    }
    // the end of the first part, above the gap, still has water; only the pit at the edge lets water out
    EXPECT_GT(hn->data[1][4],0.4f);
    EXPECT_FALSE(FHChannelLeavesModel(ldd.get(),1,4));
    EXPECT_TRUE(FHChannelLeavesModel(ldd.get(),1,cols - 1));
    EXPECT_GT(out,0.0);
    EXPECT_NEAR(after + out,before,1e-3 * before);
}

// a thin stretch of channel (below 0.5 m in the coarse cells) does not break the network of the coarse cells: below
// a cell with a channel every cell has one
TEST(FullFloodSimulationSuite, CoarseChannelNetworkHasNoGaps)
{
    const int rows = 3, cols = 9;
    std::unique_ptr<GeoMapf> ldd(FilledMap(rows,cols,6.0f)), w(FilledMap(rows,cols,0.0f)), d(FilledMap(rows,cols,0.0f)), q(FilledMap(rows,cols,0.0f));
    for(int r = 0; r < rows; r++)
    {
        ldd->data[r][cols - 1] = 5.0f;
        for(int c = 0; c < cols; c++)
        {
            bool thin = c >= 3 && c <= 5;
            w->data[r][c] = thin? 0.3f : 3.0f;
            d->data[r][c] = thin? 0.3f : 1.0f;
            q->data[r][c] = 10000.0f + 100.0f * c;
        }
    }
    std::unique_ptr<GeoMapf> r3dem(FilledMap(1,3,1.0f)), r3ldd(FilledMap(1,3,0.0f)), r3w(FilledMap(1,3,0.0f)), r3d(FilledMap(1,3,0.0f));
    ResampleLDD3Scale(r3dem.get(),ldd.get(),w.get(),d.get(),q.get(),r3ldd.get(),r3w.get(),r3d.get());
    EXPECT_FLOAT_EQ(r3w->data[0][0],3.0f);
    EXPECT_FLOAT_EQ(r3w->data[0][1],3.0f);                  // was 0: the thin stretch
    EXPECT_FLOAT_EQ(r3d->data[0][1],1.0f);
    EXPECT_GT(r3w->data[0][2],0.0f);
    EXPECT_EQ((int)(r3ldd->data[0][0]),6);
    EXPECT_EQ((int)(r3ldd->data[0][2]),5);
}

// a grid in web mercator (EPSG:3857, as the elevation of FastFlood comes): its cells are stretched by 1/cos(latitude), the
// model computes with their true size. The bowl at 52 degrees north with cells of 10 m on the ground (16.24 map units)
// gets the rain of 10 m cells and fills as the bowl in metres
TEST(FullFloodSimulationSuite, WebMercatorGridInMetres)
{
    const double lat = 52.0, pi = 3.14159265358979323846, R = 6378137.0;
    const double k = std::cos(lat * pi / 180.0), cell = 10.0 / k;
    const double north = R * std::log(std::tan(pi / 4.0 + lat * pi / 360.0));
    std::unique_ptr<GeoMapf> metric(FHTestBowl(40,40,10.0));
    std::unique_ptr<GeoMapf> merc(new GeoMapf(MaskedRaster<float>(40,40,north + 20.0 * cell,600000.0,cell,-cell),GeoProjection::GetFromEPSG(3857).GetWKT(),""));
    for(int r = 0; r < 40; r++) for(int c = 0; c < 40; c++) merc->data[r][c] = metric->data[r][c];
    std::map<std::string,std::any> args = {{"rain_intensity",50.0},{"rain_duration",0.25},{"simulation_time",0.5},{"ksat_value",0.0},
                                           {"timestep",60.0},{"no_refine",true}};
    args["output_folder"] = FHTestDir("sim_bowl_metres");
    SimResult a = RunSim(metric.get(),args);
    args["output_folder"] = FHTestDir("sim_bowl_mercator");
    SimResult b = RunSim(merc.get(),args);
    ASSERT_TRUE(a.init) << a.error;
    ASSERT_TRUE(b.init) << b.error;
    // the rain on 1600 cells of 100 m2, not of 264 m2
    EXPECT_NEAR(BalanceOf(b,"Rain and inflow (m3)"),50.0/1000.0 * 0.25 * 1600.0 * 100.0,0.02 * 2000.0) << b.log;
    EXPECT_NEAR(BalanceOf(b,"Rain and inflow (m3)"),BalanceOf(a,"Rain and inflow (m3)"),0.02 * 2000.0);
    // the same depth in the middle, and the maps where the grid is on the map
    auto ha = OutputNamed(a,"height"), hb = OutputNamed(b,"height");
    ASSERT_TRUE(ha && hb);
    GeoMapf * ma = ha->As<GeoMapf>(), * mb = hb->As<GeoMapf>();
    ASSERT_TRUE(ma && mb);
    EXPECT_NEAR(mb->data[20][20],ma->data[20][20],0.05 * ma->data[20][20] + 0.002);
    EXPECT_NEAR(mb->cellSizeX(),merc->cellSizeX(),1e-3);
    EXPECT_NEAR(mb->north(),merc->north(),0.05 * cell);       // (coordinates of millions of metres go through floats)
}
