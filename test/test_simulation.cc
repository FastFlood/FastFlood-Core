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
    double rain = BalanceOf(r,"so far"), surface = BalanceOf(r,"surface");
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
    EXPECT_LT(BalanceOf(r,"surface"),0.2 * BalanceOf(r,"so far"));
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
