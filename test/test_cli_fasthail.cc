#include <gtest/gtest.h>
#include "test_helpers.h"
#include "app/fha_cli/fha_mainclifunc.h"

// the fasthail command line program (fhamainclifunc, the same function as fasthail.exe): the options, the token
// without a key, and a run offline on synthetic data (hailstones of 4 cm)

namespace
{
int RunProgram(const std::vector<std::string> & args)
{
    FHTestInit();
    std::vector<std::string> a = {"fasthail"};
    a.insert(a.end(),args.begin(),args.end());
    return FHTestRunCLI(fhamainclifunc,a);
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
    std::vector<std::string> a = {"-sim","-dem","{dem}","-hail","4","-sizeout","{dir}/size.tif"};
    for(std::string & s : a)
    {
        size_t p;
        while((p = s.find("{dir}")) != std::string::npos) s.replace(p,5,dir);
        while((p = s.find("{dem}")) != std::string::npos) s.replace(p,5,dem);
    }
    return a;
}
}

TEST(FasthailCLISuite, Help)
{
    EXPECT_EQ(RunProgram({"-help"}),0);
}

// an option the program does not know is reported and skipped (as the programs always did with a key: scripts that
// pass an option of another program keep working)
TEST(FasthailCLISuite, UnknownOptionIsSkipped)
{
    EXPECT_EQ(RunProgram({"-this_option_does_not_exist","-help"}),0);
}

// no key is needed: without one the token is empty (local data only), a token given with -token is used as it is
TEST(FasthailCLISuite, KeyIsOptional)
{
    FHTestOffline() = false;
    ArgParser none;
    none.AddOption("key","key",1,{"string"},{"key"},false);
    none.AddOption("token","token",1,{"string"},{"token"},false);
    const char * a0[] = {"fasthail"};
    none.Parse(1,a0);
    EXPECT_EQ(CLICheckAuth(none,""),"");

    ArgParser given;
    given.AddOption("key","key",1,{"string"},{"key"},false);
    given.AddOption("token","token",1,{"string"},{"token"},false);
    const char * a1[] = {"fasthail","-token","abc123"};
    given.Parse(3,a1);
    EXPECT_EQ(CLICheckAuth(given,""),"abc123");
}

TEST(FasthailCLISuite, OfflineRun)
{
    std::string dir = FHTestDir("fasthail_run");
    std::string dem = Inputs(dir);
    FHTestOffline() = true;
    int r = RunProgram(Args(dir,dem));
    FHTestOffline() = false;
    ASSERT_EQ(r,0);
    {
        std::string f = dir + "/size.tif";
        FHTestStats s = FHTestStatsOfFile(f);
        ASSERT_GT(s.n,(size_t)(0)) << f;
        EXPECT_GE(s.mn,0.0);
        EXPECT_LE(s.mx,20.0);
    }
}

// a run as on the command line: the automatic setup with the downloads of the data (FF_CLI_KEY; skipped without it)
TEST(FasthailCLISuite, OnlineAutoHazard)
{
    FH_TEST_NEEDS_CLI_KEY(key);
    std::string dir = FHTestDir("fasthail_online");
    std::vector<std::string> a = {"-sim","-key",key,"-autohazard"};
    for(const std::string & c : FHTestOnlineArea()) a.push_back(c);
    std::vector<std::string> rest = {"hail","50","low","-sizeout",dir + "/size.tif"};
    a.insert(a.end(),rest.begin(),rest.end());
    ASSERT_EQ(RunProgram(a),0) << FFLastError();
    EXPECT_TRUE(FHTestOutputOk(dir + "/size.tif"));
}

// inside FastHazard, two runs at the same time (common/ffrun.h): the same outputs as a run alone, each in its own folder,
// and all their output in their own logs
TEST(FasthailCLISuite, InAppParallelRuns)
{
    FHTestOffline() = true;
    ::testing::AssertionResult r = FHTestInAppParallel(fhamainclifunc,"fasthail",[](const std::string & dir)
    {
        return Args(dir,Inputs(dir));
    });
    FHTestOffline() = false;
    EXPECT_TRUE(r);
}
