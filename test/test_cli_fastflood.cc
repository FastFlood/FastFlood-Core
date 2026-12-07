#include <gtest/gtest.h>
#include "test_helpers.h"
#include "test_fastflood_cli.h"

// the FastFlood command line program (MainCLIFunc, the same function as fastflood.exe), run in the test offline on
// synthetic data: the options, the steady state and dynamic model, outputs, and the licence check

namespace
{
int FastFlood(const std::vector<std::string> & args)
{
    FHTestInit();
    std::vector<std::string> a = {"fastflood"};
    a.insert(a.end(),args.begin(),args.end());
    return FHTestRunCLI(MainCLIFunc,a);
}

// the inputs of a run: a valley with a channel (60 x 80 cells of 10 m)
std::string ValleyDEM(const std::string & dir)
{
    std::unique_ptr<GeoMapf> dem(FHTestValley(60,80,10.0,true));
    return FHTestWrite(dem.get(),dir,"dem.tif");
}

struct Offline
{
    Offline() { FHTestOffline() = true; }
    ~Offline() { FHTestOffline() = false; }
};
}

TEST(FastFloodCLISuite, Help)
{
    EXPECT_EQ(FastFlood({"-help"}),0);
    EXPECT_EQ(FastFlood({"-helpfull"}),0);
}

TEST(FastFloodCLISuite, UnknownOptionFails)
{
    EXPECT_LT(FastFlood({"-this_option_does_not_exist"}),0);
}

TEST(FastFloodCLISuite, MissingArgumentValuesFail)
{
    EXPECT_LT(FastFlood({"-dem"}),0);
}

TEST(FastFloodCLISuite, LicenceIsRequired)
{
    std::string dir = FHTestDir("ffcli_licence");
    std::string dem = ValleyDEM(dir);
    EXPECT_EQ(FastFlood({"-sim","-dem",dem,"-rain","50","-dur","1","-whout",dir + "/wh.tif"}),-1);
    EXPECT_FALSE(std::filesystem::exists(dir + "/wh.tif"));
}

TEST(FastFloodCLISuite, SteadyStateFlood)
{
    Offline off;
    std::string dir = FHTestDir("ffcli_steady");
    std::string dem = ValleyDEM(dir);
    int r = FastFlood({"-sim","-dem",dem,"-man","0.05","-inf","0","-rain","50","-dur","1","-nobathest",
                       "-whout",dir + "/wh.tif","-qout",dir + "/q.tif","-vout",dir + "/v.tif","-dout",dir + "/dem_out.tif"});
    ASSERT_EQ(r,0);
    FHTestStats wh = FHTestStatsOfFile(dir + "/wh.tif");
    ASSERT_GT(wh.n,(size_t)(0));
    EXPECT_GE(wh.mn,0.0);
    EXPECT_GT(wh.mx,0.01);
    EXPECT_LT(wh.mx,20.0);
    EXPECT_GT(FHTestStatsOfFile(dir + "/q.tif").mx,0.0);
    EXPECT_GE(FHTestStatsOfFile(dir + "/v.tif").mn,0.0);
    EXPECT_GT(FHTestStatsOfFile(dir + "/dem_out.tif").n,(size_t)(0));
    //the water gathers in the channel (rows 29 to 31), not on the slopes
    std::unique_ptr<GeoMapf> h(readRaster(dir + "/wh.tif"));
    ASSERT_TRUE(h != nullptr);
    EXPECT_GT(h->data[30][60],h->data[5][60]);
}

TEST(FastFloodCLISuite, MoreRainMoreWater)
{
    Offline off;
    std::string dir = FHTestDir("ffcli_rain");
    std::string dem = ValleyDEM(dir);
    ASSERT_EQ(FastFlood({"-sim","-dem",dem,"-man","0.05","-inf","0","-rain","20","-dur","1","-nobathest","-whout",dir + "/wh20.tif"}),0);
    ASSERT_EQ(FastFlood({"-sim","-dem",dem,"-man","0.05","-inf","0","-rain","100","-dur","1","-nobathest","-whout",dir + "/wh100.tif"}),0);
    FHTestStats a = FHTestStatsOfFile(dir + "/wh20.tif"), b = FHTestStatsOfFile(dir + "/wh100.tif");
    EXPECT_GT(b.sum,a.sum);
    EXPECT_GT(b.mx,a.mx);
}

TEST(FastFloodCLISuite, InfiltrationReducesTheFlood)
{
    Offline off;
    std::string dir = FHTestDir("ffcli_inf");
    std::string dem = ValleyDEM(dir);
    ASSERT_EQ(FastFlood({"-sim","-dem",dem,"-man","0.05","-inf","0","-rain","50","-dur","1","-nobathest","-whout",dir + "/wh0.tif"}),0);
    ASSERT_EQ(FastFlood({"-sim","-dem",dem,"-man","0.05","-inf","40","-rain","50","-dur","1","-nobathest","-whout",dir + "/wh40.tif"}),0);
    EXPECT_LT(FHTestStatsOfFile(dir + "/wh40.tif").sum,FHTestStatsOfFile(dir + "/wh0.tif").sum);
}

TEST(FastFloodCLISuite, MapInputs)
{
    Offline off;
    std::string dir = FHTestDir("ffcli_maps");
    std::unique_ptr<GeoMapf> dem(FHTestValley(60,80,10.0,true));
    std::string demf = FHTestWrite(dem.get(),dir,"dem.tif");
    std::unique_ptr<GeoMapf> man(FHTestConstant(dem.get(),0.08f));
    std::unique_ptr<GeoMapf> rain(FHTestConstant(dem.get(),60.0f));
    std::string manf = FHTestWrite(man.get(),dir,"man.tif"), rainf = FHTestWrite(rain.get(),dir,"rain.tif");
    ASSERT_EQ(FastFlood({"-sim","-dem",demf,"-man",manf,"-inf","0","-rain",rainf,"-dur","1","-nobathest","-whout",dir + "/wh.tif","-manout",dir + "/manout.tif"}),0);
    EXPECT_GT(FHTestStatsOfFile(dir + "/wh.tif").mx,0.0);
    FHTestStats m = FHTestStatsOfFile(dir + "/manout.tif");
    if(m.n > 0)
    {
        EXPECT_NEAR(m.mean(),0.08,0.03);
    }
}

TEST(FastFloodCLISuite, DynamicSimulation)
{
    Offline off;
    std::string dir = FHTestDir("ffcli_dynamic");
    std::string dem = ValleyDEM(dir);
    int r = FastFlood({"-sim","-dem",dem,"-man","0.05","-inf","0","-rain","50","-dur","0.25","-nobathest","-dynamic","0.5","2","0.01",
                       "-whout",dir + "/wh.tif","-vout",dir + "/v.tif"});
    ASSERT_EQ(r,0);
    FHTestStats wh = FHTestStatsOfFile(dir + "/wh.tif");
    ASSERT_GT(wh.n,(size_t)(0));
    EXPECT_GT(wh.mx,0.0);
    EXPECT_LT(wh.mx,20.0);
}

TEST(FastFloodCLISuite, BathymetryEstimateOffline)
{
    //without the internet the bathymetry estimate finds no rivers: the run must still work
    Offline off;
    std::string dir = FHTestDir("ffcli_bath");
    std::string dem = ValleyDEM(dir);
    ASSERT_EQ(FastFlood({"-sim","-dem",dem,"-man","0.05","-inf","0","-rain","50","-dur","1","-mult_bath","1.0","-whout",dir + "/wh.tif"}),0);
    EXPECT_GT(FHTestStatsOfFile(dir + "/wh.tif").n,(size_t)(0));
}
