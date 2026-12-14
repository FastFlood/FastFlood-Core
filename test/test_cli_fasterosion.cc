#include <gtest/gtest.h>
#include "test_helpers.h"
#include "app/fe_cli/fe_mainclifunc.h"

// the fasterosion command line program (femainclifunc, the same function as fasterosion.exe): the options, runs without a key,
// and a run offline on synthetic data (an erosive rain)

namespace
{
int RunProgram(const std::vector<std::string> & args)
{
    FHTestInit();
    std::vector<std::string> a = {"fasterosion"};
    a.insert(a.end(),args.begin(),args.end());
    return FHTestRunCLI(femainclifunc,a);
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
    std::vector<std::string> a = {"-sim","-dem","{dem}","-rain","1000","-k_factor","0.03","-c_factor","0.1"};
    for(std::string & s : a)
    {
        size_t p;
        while((p = s.find("{dir}")) != std::string::npos) s.replace(p,5,dir);
        while((p = s.find("{dem}")) != std::string::npos) s.replace(p,5,dem);
    }
    return a;
}
}

TEST(FasterosionCLISuite, Help)
{
    EXPECT_EQ(RunProgram({"-help"}),0);
}

// an option the program does not know is reported and skipped (as the programs always did with a key: scripts that
// pass an option of another program keep working)
TEST(FasterosionCLISuite, UnknownOptionIsSkipped)
{
    EXPECT_EQ(RunProgram({"-this_option_does_not_exist","-help"}),0);
}

TEST(FasterosionCLISuite, OfflineRun)
{
    std::string dir = FHTestDir("fasterosion_run");
    std::string dem = Inputs(dir);
    FHTestOffline() = true;
    int r = RunProgram(Args(dir,dem));
    FHTestOffline() = false;
    ASSERT_EQ(r,0);
}
