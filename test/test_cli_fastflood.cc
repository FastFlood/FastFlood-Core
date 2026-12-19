#include <gtest/gtest.h>
#include "test_helpers.h"
#include "test_fastflood_cli.h"

// the FastFlood command line program (MainCLIFunc, the same function as fastflood.exe), run in the test offline on
// synthetic data: the options, the steady state and dynamic model, outputs, and runs without a key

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

// an option the program does not know is reported and skipped (as the programs always did with a key: scripts that
// pass an option of another program keep working)
TEST(FastFloodCLISuite, UnknownOptionIsSkipped)
{
    EXPECT_EQ(FastFlood({"-this_option_does_not_exist","-help"}),0);
}

TEST(FastFloodCLISuite, MissingArgumentValuesFail)
{
    EXPECT_LT(FastFlood({"-dem"}),0);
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

// --- runs as on the command line, with the downloads of the data (FF_CLI_KEY; skipped without it) ---------------------

// the command of the website for a small area: flash and river floods of 100 years, medium detail, with the 24 hour
// national rainfall, the streets of OpenStreetMap and the pre-calibration. (It stopped with "cell size 0" when PROJ had
// no proj.db: the area came out as 0 km2 and the cells as 0 m.)
TEST(FastFloodCLISuite, OnlineAutoHazardFlashAndRiver)
{
    FH_TEST_NEEDS_CLI_KEY(key);
    std::string dir = FHTestDir("fastflood_online_hazard");
    std::vector<std::string> a = {"-key",key,"-sim","-autohazard"};
    for(const std::string & c : FHTestOnlineArea()) a.push_back(c);
    std::vector<std::string> rest = {"flashfloodfluvialflood","100","medium","-p24h","-osmchanshape","-precalib",
                                     "-whout",dir + "/flooddepth.tif","-qout",dir + "/discharge.tif"};
    a.insert(a.end(),rest.begin(),rest.end());
    ASSERT_EQ(FastFlood(a),0) << FFLastError();
    EXPECT_TRUE(FHTestOutputOk(dir + "/flooddepth.tif"));
    EXPECT_TRUE(FHTestOutputOk(dir + "/discharge.tif"));
    // medium detail for 3.5 km: cells of metres to tens of metres, not of zero or of kilometres
    GDALDataset * ds = (GDALDataset *)(GDALOpen((dir + "/flooddepth.tif").c_str(),GA_ReadOnly));
    ASSERT_NE(ds,nullptr);
    double gt[6] = {0,0,0,0,0,0};
    ds->GetGeoTransform(gt);
    GDALClose(ds);
    double cell = std::fabs(gt[1]);
    if(cell > 0.1)
    {
        EXPECT_GT(cell,1.0);
        EXPECT_LT(cell,200.0);
    }
}

// the smallest run: a flash flood of 10 years with low detail
TEST(FastFloodCLISuite, OnlineAutoHazardLowDetail)
{
    FH_TEST_NEEDS_CLI_KEY(key);
    std::string dir = FHTestDir("fastflood_online_low");
    std::vector<std::string> a = {"-key",key,"-sim","-autohazard"};
    for(const std::string & c : FHTestOnlineArea()) a.push_back(c);
    std::vector<std::string> rest = {"flashflood","10","low","-whout",dir + "/wh.tif"};
    a.insert(a.end(),rest.begin(),rest.end());
    ASSERT_EQ(FastFlood(a),0) << FFLastError();
    EXPECT_TRUE(FHTestOutputOk(dir + "/wh.tif"));
}

// the inputs alone (-prepareonly): the elevation (downloaded, filtered, resampled), land use and infiltration
TEST(FastFloodCLISuite, OnlinePreparedInputs)
{
    FH_TEST_NEEDS_CLI_KEY(key);
    std::string dir = FHTestDir("fastflood_online_inputs");
    std::vector<std::string> a = {"-key",key,"-sim","-autohazard"};
    for(const std::string & c : FHTestOnlineArea()) a.push_back(c);
    std::vector<std::string> rest = {"flashflood","100","medium","-prepareonly","-dout",dir + "/dem.tif","-manout",dir + "/man.tif"};
    a.insert(a.end(),rest.begin(),rest.end());
    ASSERT_EQ(FastFlood(a),0) << FFLastError();
    EXPECT_TRUE(FHTestOutputOk(dir + "/dem.tif"));
    EXPECT_TRUE(FHTestOutputOk(dir + "/man.tif"));
}

// the same flood on any number of cores, to the last bit: the parallel loops add in the order of one thread (the volume
// the cross sections spread to the cells around them, flowwidthq.h)
TEST(FastFloodCLISuite, SameResultOnAnyNumberOfCores)
{
    Offline off;
    std::vector<std::string> dirs;
    for(const char * cores : {"1","3"})
    {
        std::string dir = FHTestDir(std::string("ffcli_cores_") + cores);
        std::string dem = ValleyDEM(dir);
        ASSERT_EQ(FastFlood({"-cores",cores,"-sim","-dem",dem,"-man","0.05","-inf","0","-rain","50","-dur","1","-nobathest",
                             "-whout",dir + "/wh.tif","-vout",dir + "/v.tif"}),0);
        dirs.push_back(dir);
    }
    EXPECT_TRUE(FHTestSameRaster(dirs[0] + "/wh.tif",dirs[1] + "/wh.tif"));
    EXPECT_TRUE(FHTestSameRaster(dirs[0] + "/v.tif",dirs[1] + "/v.tif"));
}

// inside FastHazard, two runs at the same time (common/ffrun.h): the same outputs as a run alone, each in its own folder,
// and all their output in their own logs
TEST(FastFloodCLISuite, InAppParallelRuns)
{
    FHTestOffline() = true;
    ::testing::AssertionResult r = FHTestInAppParallel(MainCLIFunc,"fastflood",[](const std::string & dir)
    {
        std::string dem = ValleyDEM(dir);
        return std::vector<std::string>{"-sim","-dem",dem,"-man","0.05","-inf","0","-rain","50","-dur","1","-nobathest",
                                        "-whout",dir + "/wh.tif","-qout",dir + "/q.tif","-vout",dir + "/v.tif"};
    });
    FHTestOffline() = false;
    EXPECT_TRUE(r);
}

// the dynamic model too (its state, the solver and the caches of a run are its own: FF_FULLFLOODT)
TEST(FastFloodCLISuite, InAppParallelDynamicRuns)
{
    FHTestOffline() = true;
    ::testing::AssertionResult r = FHTestInAppParallel(MainCLIFunc,"fastflood_dynamic",[](const std::string & dir)
    {
        std::string dem = ValleyDEM(dir);
        return std::vector<std::string>{"-sim","-dem",dem,"-man","0.05","-inf","0","-rain","50","-dur","0.25","-nobathest",
                                        "-dynamic","0.5","2","0.01","-whout",dir + "/wh.tif","-vout",dir + "/v.tif"};
    });
    FHTestOffline() = false;
    EXPECT_TRUE(r);
}

// FastWave (the coastal options of fastflood): the waves of a wind set by hand, without downloads; the sea at the coast is
// reported as the series "Sea", and the waves flood more of the coast than the still sea level alone
TEST(FastFloodCLISuite, WindWavesByHand)
{
    Offline off;
    std::string dir = FHTestDir("ffcli_wave");
    std::unique_ptr<GeoMapf> coast(FHTestCoast(40,80,10.0));
    // the sea has no elevation (as in the global elevation): the sea enters from there
    for(int r = 0; r < coast->nrRows(); r++) for(int c = 0; c < coast->nrCols(); c++) if(coast->data[r][c] < 0.0f) pcr::setMV(coast->data[r][c]);
    std::string dem = FHTestWrite(coast.get(),dir,"coast.tif");
    std::vector<std::string> base = {"-sim","-dem",dem,"-man","0.03","-inf","0","-rain","0","-dur","1","-nobathest","-ocean","0.5"};
    std::vector<std::string> still = base, waves = base;
    still.insert(still.end(),{"-whout",dir + "/wh_still.tif"});
    waves.insert(waves.end(),{"-wavewind","25","-wavefetch","80","-wavedepth","15","-whout",dir + "/wh_waves.tif"});
    FHTestInAppRun a = FHTestRunInApp(MainCLIFunc,[&]{ std::vector<std::string> v = {"fastflood"}; v.insert(v.end(),still.begin(),still.end()); return v; }(),dir);
    FHTestInAppRun b = FHTestRunInApp(MainCLIFunc,[&]{ std::vector<std::string> v = {"fastflood"}; v.insert(v.end(),waves.begin(),waves.end()); return v; }(),dir);
    ASSERT_EQ(a.code,0);
    ASSERT_EQ(b.code,0);
    std::string sea;
    for(const std::string & l : b.lines) if(l.rfind("[series] Sea",0) == 0) sea = l;
    ASSERT_FALSE(sea.empty());
    EXPECT_NE(sea.find("Waves at the coast (m)="),std::string::npos);
    EXPECT_NE(sea.find("Wave setup (m)="),std::string::npos);
    EXPECT_NE(sea.find("Fetch (km)=80"),std::string::npos);
    FHTestStats s = FHTestStatsOfFile(dir + "/wh_still.tif"), w = FHTestStatsOfFile(dir + "/wh_waves.tif");
    ASSERT_GT(s.n,(size_t)(0));
    ASSERT_GT(w.n,(size_t)(0));
    EXPECT_GT(w.mx,s.mx);
}

// a discharge boundary condition: the steady model takes it (as rain in its cell), the exported rain map holds the rain
// alone and the exported points the discharge, so the dynamic model of FastHazard, which takes both, gets it once
TEST(FastFloodCLISuite, RainOutWithoutBoundaryDischarge)
{
    Offline off;
    std::string dir = FHTestDir("ffcli_bcond");
    std::string dem = ValleyDEM(dir);
    // the point: the upstream end of the channel (row 30, column 2) in longitude and latitude
    std::unique_ptr<GeoMapf> d(readRaster(dem));
    ASSERT_TRUE(d != nullptr);
    std::shared_ptr<GeoCoordTransformer> t = GeoCoordTransformer::GetCoordTransformerSP(GeoProjection::FromString(FHTestWKT()),GeoProjection::GetFromEPSG(4326));
    ASSERT_TRUE(t != nullptr);
    LSMVector2 p = t->Transform(LSMVector2(d->west() + 2.5 * d->cellSizeX(),d->north() + 30.5 * d->cellSizeY()));
    char json[512];
    std::snprintf(json,sizeof(json),"{\"type\":\"FeatureCollection\",\"features\":[{\"type\":\"Feature\",\"properties\":{\"discharge\":40,\"area\":100},"
                                    "\"geometry\":{\"type\":\"Point\",\"coordinates\":[%.9f,%.9f]}}]}",p.x,p.y);
    std::string bc = dir + "/bc_in.geojson";
    {
        std::ofstream f(bc);
        f << json;
    }
    int r = FastFlood({"-sim","-dem",dem,"-man","0.05","-inf","0","-rain","10","-dur","1","-nobathest","-noautoblock","-bcond",bc,
                       "-rainout",dir + "/rain.tif","-bcondout",dir + "/bc_out.geojson","-qout",dir + "/q.tif"});
    ASSERT_EQ(r,0);
    // the rain alone: 10 mm/h everywhere, no cell of 40 m3/s (14 400 000 mm/h in a cell of 10 m)
    FHTestStats rain = FHTestStatsOfFile(dir + "/rain.tif");
    ASSERT_GT(rain.n,(size_t)(0));
    EXPECT_LT(rain.mx,11.0);
    // the steady model did take the discharge: far more than the rain on the valley gives (about 0.5 m3/s)
    EXPECT_GT(FHTestStatsOfFile(dir + "/q.tif").mx,20.0);
    // the exported point with its discharge
    std::unique_ptr<ShapeFile> out(LoadVector(dir + "/bc_out.geojson"));
    ASSERT_TRUE(out != nullptr);
    ASSERT_GT(out->GetLayerCount(),0);
    ShapeLayer * l = out->GetLayer(0);
    ASSERT_EQ(l->GetFeatureCount(),1);
    EXPECT_NEAR(std::stod(l->GetAttributeValue(l->GetAttributeIndex("discharge"),0)),40.0,1e-6);
}
