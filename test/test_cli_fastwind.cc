#include <gtest/gtest.h>
#include "test_helpers.h"
#include "app/fw_cli/fw_mainclifunc.h"

// the fastwind command line program (fwmainclifunc, the same function as fastwind.exe): the options, runs without a key,
// and a run offline on synthetic data (wind over a valley from the west)

namespace
{
int RunProgram(const std::vector<std::string> & args)
{
    FHTestInit();
    std::vector<std::string> a = {"fastwind"};
    a.insert(a.end(),args.begin(),args.end());
    return FHTestRunCLI(fwmainclifunc,a);
}

// the inputs: a valley with a channel, a road along it, buildings and a flood
std::string Inputs(const std::string & dir)
{
    std::unique_ptr<GeoMapf> dem(FHTestValley(40,80,10.0,true));
    std::unique_ptr<GeoMapf> wh(FHTestConstant(dem.get(),0.5f));
    FHTestWrite(wh.get(),dir,"wh.tif");
    std::ofstream road(dir + "/road.geojson");
    road << "{\"type\":\"FeatureCollection\",\"crs\":{\"type\":\"name\",\"properties\":{\"name\":\"urn:ogc:def:crs:EPSG::28992\"}},\"features\":[{\"type\":\"Feature\","
            "\"properties\":{\"traffic\":2000,\"speed\":80,\"type\":\"road\"},\"geometry\":{\"type\":\"LineString\",\"coordinates\":[[150000,449700],[150800,449700]]}}]}";
    road.close();
    FHTestPolygons(dir + "/buildings.geojson",{{{150200.0,449720.0},{150220.0,449720.0},{150220.0,449700.0},{150200.0,449700.0}},
                                              {{150400.0,449560.0},{150430.0,449560.0},{150430.0,449540.0},{150400.0,449540.0}}},{5.0,10.0});
    return FHTestWrite(dem.get(),dir,"dem.tif");
}

std::vector<std::string> Args(const std::string & dir, const std::string & dem)
{
    std::vector<std::string> a = {"-sim","-dem","{dem}","-man","0.05","-vxbcond","10","-vybcond","0","-vtotout","{dir}/v.tif"};
    for(std::string & s : a)
    {
        size_t p;
        while((p = s.find("{dir}")) != std::string::npos) s.replace(p,5,dir);
        while((p = s.find("{dem}")) != std::string::npos) s.replace(p,5,dem);
    }
    return a;
}
}

TEST(FastwindCLISuite, Help)
{
    EXPECT_EQ(RunProgram({"-help"}),0);
}

// an option the program does not know is reported and skipped (as the programs always did with a key: scripts that
// pass an option of another program keep working)
TEST(FastwindCLISuite, UnknownOptionIsSkipped)
{
    EXPECT_EQ(RunProgram({"-this_option_does_not_exist","-help"}),0);
}

TEST(FastwindCLISuite, OfflineRun)
{
    std::string dir = FHTestDir("fastwind_run");
    std::string dem = Inputs(dir);
    FHTestOffline() = true;
    int r = RunProgram(Args(dir,dem));
    FHTestOffline() = false;
    ASSERT_EQ(r,0);
    {
        std::string f = dir + "/v_2m.tif";
        if(!std::filesystem::exists(f)) f = dir + "/v.tif";
        FHTestStats s = FHTestStatsOfFile(f);
        ASSERT_GT(s.n,(size_t)(0)) << f;
        EXPECT_GE(s.mn,0.0);
        EXPECT_LE(s.mx,100.0);
    }
}

// a run as on the command line: the automatic setup with the downloads of the data (FF_CLI_KEY; skipped without it)
TEST(FastwindCLISuite, OnlineAutoHazard)
{
    FH_TEST_NEEDS_CLI_KEY(key);
    std::string dir = FHTestDir("fastwind_online");
    std::vector<std::string> a = {"-sim","-key",key,"-autohazard"};
    for(const std::string & c : FHTestOnlineArea()) a.push_back(c);
    std::vector<std::string> rest = {"wind","50","low","-vtotout",dir + "/v.tif"};
    a.insert(a.end(),rest.begin(),rest.end());
    ASSERT_EQ(RunProgram(a),0) << FFLastError();
    EXPECT_TRUE(FHTestOutputOk(dir + "/v.tif"));
}

// the dynamic mode (-dynamic): the RANS solver for the same wind writes the same outputs; the wind over the valley is
// of the speed of the boundary condition, slower near the ground than higher up
TEST(FastwindCLISuite, OfflineDynamicRun)
{
    std::string dir = FHTestDir("fastwind_dynamic");
    std::string dem = Inputs(dir);
    std::vector<std::string> a = Args(dir,dem);
    a.insert(a.end(),{"-dynamic","-dynamic_grid","1","1500"});
    FHTestOffline() = true;
    int r = RunProgram(a);
    FHTestOffline() = false;
    ASSERT_EQ(r,0);
    std::string f2 = dir + "/v_2m.tif", f20 = dir + "/v_20m.tif";
    ASSERT_TRUE(std::filesystem::exists(f2));
    ASSERT_TRUE(std::filesystem::exists(f20));
    FHTestStats s2 = FHTestStatsOfFile(f2), s20 = FHTestStatsOfFile(f20);
    ASSERT_GT(s20.n,(size_t)(0));
    EXPECT_GT(s20.mean(),6.0);
    EXPECT_LT(s20.mean(),20.0);
    EXPECT_LT(s2.mean(),s20.mean());
}

// inside FastHazard, two runs at the same time (common/ffrun.h): the same outputs as a run alone, each in its own folder,
// and all their output in their own logs
TEST(FastwindCLISuite, InAppParallelRuns)
{
    FHTestOffline() = true;
    ::testing::AssertionResult r = FHTestInAppParallel(fwmainclifunc,"fastwind",[](const std::string & dir)
    {
        return Args(dir,Inputs(dir));
    });
    FHTestOffline() = false;
    EXPECT_TRUE(r);
}
