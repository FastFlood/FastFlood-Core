#include <gtest/gtest.h>
#include "test_helpers.h"
#include "app/fc_cli/fc_mainclifunc.h"

// the fastcoast command line program (fcmainclifunc, the same function as fastcoast.exe): the options, the licence check,
// and a run offline on synthetic data (a storm surge)

namespace
{
int RunProgram(const std::vector<std::string> & args)
{
    FHTestInit();
    std::vector<std::string> a = {"fastcoast"};
    a.insert(a.end(),args.begin(),args.end());
    return FHTestRunCLI(fcmainclifunc,a);
}

// the inputs: a valley with a channel, a road along it, buildings and a flood
std::string Inputs(const std::string & dir)
{
    std::unique_ptr<GeoMapf> dem(FHTestCoast(40,80,10.0));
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
    std::vector<std::string> a = {"-sim","-dem","{dem}","-surge","2","-tide","1"};
    for(std::string & s : a)
    {
        size_t p;
        while((p = s.find("{dir}")) != std::string::npos) s.replace(p,5,dir);
        while((p = s.find("{dem}")) != std::string::npos) s.replace(p,5,dem);
    }
    return a;
}
}

TEST(FastcoastCLISuite, Help)
{
    EXPECT_EQ(RunProgram({"-help"}),0);
}

TEST(FastcoastCLISuite, UnknownOptionFails)
{
    EXPECT_LT(RunProgram({"-this_option_does_not_exist"}),0);
}

TEST(FastcoastCLISuite, LicenceIsRequired)
{
    std::string dir = FHTestDir("fastcoast_licence");
    EXPECT_LT(RunProgram(Args(dir,Inputs(dir))),0);
}

TEST(FastcoastCLISuite, OfflineRun)
{
    std::string dir = FHTestDir("fastcoast_run");
    std::string dem = Inputs(dir);
    FHTestOffline() = true;
    int r = RunProgram(Args(dir,dem));
    FHTestOffline() = false;
    ASSERT_EQ(r,0);
}

// a run as on the command line: the automatic setup with the downloads of the data, at the coast of Den Helder (NL)
// (FF_CLI_KEY; skipped without it)
TEST(FastcoastCLISuite, OnlineAutoHazard)
{
    FH_TEST_NEEDS_CLI_KEY(key);
    std::string dir = FHTestDir("fastcoast_online");
    std::vector<std::string> a = {"-sim","-key",key,"-autohazard","4.72","52.97","4.78","52.93","50","low","-hmaxout",dir + "/hmax.tif"};
    ASSERT_EQ(RunProgram(a),0) << ff_error;
    EXPECT_TRUE(FHTestOutputOk(dir + "/hmax.tif"));
}
