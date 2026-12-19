#include <gtest/gtest.h>
#include "test_helpers.h"
#include "app/ft_cli/ft_mainclifunc.h"

// the fasttsunami command line program (ftmainclifunc, the same function as fasttsunami.exe): the options, the
// scenarios of a place, runs offline on an island (a crater in the sea, a displacement map) with the frames
// of the run, and with a key a run of a scenario with the elevation and the bathymetry downloaded

namespace
{
int RunProgram(const std::vector<std::string> & args)
{
    FHTestInit();
    std::vector<std::string> a = {"fasttsunami"};
    a.insert(a.end(),args.begin(),args.end());
    return FHTestRunCLI(ftmainclifunc,a);
}

// an island of 3 km across (20 m high) in a sea of 0 m in the elevation model (the depth comes from -bathy), 120 x 120
// cells of 50 m in the Dutch grid
const double X0 = 150000.0, Y0 = 450000.0, CELL = 50.0;
const int N = 120;
std::string Island(const std::string & dir)
{
    std::unique_ptr<GeoMapf> m(new GeoMapf(MaskedRaster<float>(N,N,Y0,X0,CELL,-CELL),FHTestWKT(),""));
    for(int r = 0; r < N; r++) for(int c = 0; c < N; c++)
    {
        double d = std::hypot((c - N / 2) * CELL,(r - N / 2) * CELL);
        m->data[r][c] = (float)(d < 1500.0? 20.0 * (1.0 - d / 1500.0) + 0.5 : 0.0);
    }
    return FHTestWrite(m.get(),dir,"island.tif");
}
// longitude and latitude of a place of the grid (its cell r, c)
void LonLat(double r, double c, double & lon, double & lat)
{
    std::shared_ptr<GeoCoordTransformer> t = GeoCoordTransformer::GetCoordTransformerSP(GeoProjection::GetFromEPSG(28992),GeoProjection::GetFromEPSG(4326));
    lon = X0 + (c + 0.5) * CELL; lat = Y0 - (r + 0.5) * CELL;
    t->Transform(1,&lon,&lat);
}
std::string D(double v) { char b[64]; std::snprintf(b,sizeof(b),"%.8f",v); return b; }
}

TEST(FasttsunamiCLISuite, Help)
{
    EXPECT_EQ(RunProgram({"-help"}),0);
}

// an option the program does not know is reported and skipped (as the programs always did with a key: scripts that
// pass an option of another program keep working)
TEST(FasttsunamiCLISuite, UnknownOptionIsSkipped)
{
    EXPECT_EQ(RunProgram({"-this_option_does_not_exist","-help"}),0);
}

TEST(FasttsunamiCLISuite, ScenariosOfAPlaceNeedNoKey)
{
    EXPECT_EQ(RunProgram({"-scenarioinfo","141.0","38.3"}),0);
}

TEST(FasttsunamiCLISuite, OfflineCraterRunWithFrames)
{
    std::string dir = FHTestDir("fasttsunami_crater");
    std::string dem = Island(dir);
    double lon, lat;
    LonLat(60,20,lon,lat);      // 2 km west of the island
    FHTestOffline() = true;
    int r = RunProgram({"-sim","-dem",dem,"-bathy","100","-crater",D(lon),D(lat),"400","30","-duration","8","-nodispersive",
                        "-waveout",dir + "/wave.tif","-inunout",dir + "/inun.tif","-arrivalout",dir + "/arr.tif","-initout",dir + "/init.tif",
                        "-dout",dir + "/z.tif","-historyout",dir + "/frames","-framedt","60","-reportout",dir + "/report.json"});
    FHTestOffline() = false;
    ASSERT_EQ(r,0) << FFLastError();
    FHTestStats w = FHTestStatsOfFile(dir + "/wave.tif"), i = FHTestStatsOfFile(dir + "/inun.tif"), z = FHTestStatsOfFile(dir + "/z.tif");
    ASSERT_GT(w.n,(size_t)(0));
    EXPECT_GT(w.mx,0.5);
    EXPECT_GT(i.n,(size_t)(0));                     // the west coast of the island is flooded
    EXPECT_NEAR(z.mn,-100.0,1.0);                    // the sea of -bathy
    EXPECT_NEAR(z.mx,20.5,0.6);
    EXPECT_TRUE(std::filesystem::exists(dir + "/frames/history.json"));
    EXPECT_TRUE(std::filesystem::exists(dir + "/frames/terrain.tif"));
    std::ifstream h(dir + "/frames/history.json");
    nlohmann::json j = nlohmann::json::parse(h);
    EXPECT_GE(j["times"].size(),(size_t)(8));
    std::ifstream rp(dir + "/report.json");
    nlohmann::json rj = nlohmann::json::parse(rp);
    EXPECT_GT(rj["inundated_km2"].get<double>(),0.0);
}

TEST(FasttsunamiCLISuite, OfflineDisplacementMap)
{
    std::string dir = FHTestDir("fasttsunami_disp");
    std::string dem = Island(dir);
    // an uplift of 2 m, 2 km wide, along the west edge
    std::unique_ptr<GeoMapf> d(new GeoMapf(MaskedRaster<float>(N,N,Y0,X0,CELL,-CELL),FHTestWKT(),""));
    for(int r = 0; r < N; r++) for(int c = 0; c < N; c++) d->data[r][c] = (float)(2.0 * std::exp(-std::pow((c - 15) * CELL / 1000.0,2.0)));
    std::string disp = FHTestWrite(d.get(),dir,"disp.tif");
    FHTestOffline() = true;
    int r = RunProgram({"-sim","-dem",dem,"-bathy","50","-displacement",disp,"-duration","10","-nodispersive",
                        "-waveout",dir + "/wave.tif","-inunout",dir + "/inun.tif","-initout",dir + "/init.tif"});
    FHTestOffline() = false;
    ASSERT_EQ(r,0) << FFLastError();
    FHTestStats init = FHTestStatsOfFile(dir + "/init.tif"), inun = FHTestStatsOfFile(dir + "/inun.tif");
    EXPECT_GT(init.mx,1.0);                          // (smoothed by the water column)
    EXPECT_LT(init.mx,2.01);
    EXPECT_GT(inun.n,(size_t)(10));
    EXPECT_GT(inun.mx,0.5);
}

TEST(FasttsunamiCLISuite, NoSourceFails)
{
    std::string dir = FHTestDir("fasttsunami_nosource");
    FHTestOffline() = true;
    int r = RunProgram({"-sim","-dem",Island(dir),"-bathy","100"});
    FHTestOffline() = false;
    EXPECT_LT(r,0);
}

// with a key: an earthquake of Mw 8 on the Japan Trench off a stretch of the coast of Sendai, the elevation model and the
// bathymetry of ETOPO downloaded (the ocean grid around the fault and the coast)
TEST(FasttsunamiCLISuite, OnlineScenario)
{
    FH_TEST_NEEDS_CLI_KEY(key);
    std::string dir = FHTestDir("fasttsunami_online");
    int r = RunProgram({"-sim","-key",key,"-autoscenario","140.90","38.30","141.05","38.15","8.0","low","-duration","60",
                        "-waveout",dir + "/wave.tif","-inunout",dir + "/inun.tif","-oceanwaveout",dir + "/ocean.tif"});
    ASSERT_EQ(r,0) << FFLastError();
    EXPECT_TRUE(FHTestOutputOk(dir + "/wave.tif"));
    EXPECT_TRUE(FHTestOutputOk(dir + "/ocean.tif"));
}

// inside FastHazard, two runs at the same time (common/ffrun.h): the same outputs as a run alone, each in its own folder,
// and all their output in their own logs
TEST(FasttsunamiCLISuite, InAppParallelRuns)
{
    FHTestOffline() = true;
    ::testing::AssertionResult r = FHTestInAppParallel(ftmainclifunc,"fasttsunami",[](const std::string & dir)
    {
        std::string dem = Island(dir);
        double lon, lat;
        LonLat(60,20,lon,lat);
        return std::vector<std::string>{"-sim","-dem",dem,"-bathy","100","-crater",D(lon),D(lat),"400","30","-duration","8",
                                        "-nodispersive","-waveout",dir + "/wave.tif","-inunout",dir + "/inun.tif"};
    });
    FHTestOffline() = false;
    EXPECT_TRUE(r);
}
