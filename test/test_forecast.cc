// The ECMWF forecasts as boundary conditions (model/fastmodeldata/fastmodelforecast.h): runs, hours, and the fields
// of a local copy of the forecast bucket (written here with known values) on the grid of a map
#include <gtest/gtest.h>
#include <functional>
#include <filesystem>
#include "test_helpers.h"
#include "gdal_priv.h"
#include "ogr_spatialref.h"
#include "model/fastmodeldata/fastmodelforecast.h"
#include "geospatial/map/map.h"
#include "visualization/fhweather.h"

namespace
{
// a band file of 1 degree cells over the earth
void WriteBands(const std::string & file, int bands, const std::function<float(int,double,double)> & f)
{
    std::filesystem::create_directories(std::filesystem::path(file).parent_path());
    GDALAllRegister();
    GDALDataset * ds = GetGDALDriverManager()->GetDriverByName("GTiff")->Create(file.c_str(),360,180,bands,GDT_Float32,nullptr);
    ASSERT_NE(ds,nullptr);
    double gt[6] = {-180,1,0,90,0,-1};
    ds->SetGeoTransform(gt);
    OGRSpatialReference s;
    s.importFromEPSG(4326);
    char * w = nullptr;
    s.exportToWkt(&w);
    ds->SetProjection(w);
    CPLFree(w);
    std::vector<float> buf(360 * 180);
    for(int b = 0; b < bands; b++)
    {
        for(int r = 0; r < 180; r++) for(int c = 0; c < 360; c++) buf[(size_t)(r) * 360 + c] = f(b,-179.5 + c,89.5 - r);
        EXPECT_EQ(ds->GetRasterBand(b + 1)->RasterIO(GF_Write,0,0,360,180,buf.data(),360,180,GDT_Float32,0,0),CE_None);
    }
    GDALClose(ds);
}

// a folder of its own for every test: ctest runs the tests at the same time, each in a process of its own, and
// FHTestDir empties the folder it is given (a shared folder was emptied and written again under the other test)
std::string Bucket()
{
    static std::string dir;
    if(!dir.empty()) return dir;
    dir = FHTestDir(std::string("forecast_bucket_") + ::testing::UnitTest::GetInstance()->current_test_info()->name());
    std::string run = "/2026_11_23/1/";
    WriteBands(dir + "/wind" + run + "ecmwf_wind_10u_cog.tif",13,[](int b, double lon, double){ return (float)(b + 0.01 * lon); });
    WriteBands(dir + "/wind" + run + "ecmwf_wind_10v_cog.tif",13,[](int, double, double){ return -2.0f; });
    WriteBands(dir + "/temp" + run + "ecmwf_temp_2m_cog.tif",13,[](int b, double, double lat){ return (float)(10 + b - 0.1 * lat); });
    const std::vector<double> & hs = FFForecast::BandHours("rain");
    WriteBands(dir + "/ensq" + run + "ecmwf_ensq_cog.tif",189,[&hs](int b, double, double){ int i = b / 3, q = b % 3; double acc = hs[(size_t)(i)] * 0.001; return (float)(q == 0? acc * 0.5 : (q == 1? acc : acc * 2.0)); });
    return dir;
}

// a grid of 100 m cells in UTM 31N near 4.3 E, 51 N
std::unique_ptr<GeoMapf> Grid()
{
    OGRSpatialReference s;
    s.importFromEPSG(32631);
    char * w = nullptr;
    s.exportToWkt(&w);
    std::string wkt = w;
    CPLFree(w);
    std::unique_ptr<GeoMapf> m(new GeoMapf(MaskedRaster<float>(20,20,5652000.0,580000.0,100.0,-100.0),wkt,""));
    for(int r = 0; r < 20; r++) for(int c = 0; c < 20; c++) m->data[r][c] = 1.0f;
    return m;
}

double Mean(const std::shared_ptr<GeoMapf> & m)
{
    if(!m) return NAN;      // (no field: the check fails, with the error, instead of the test crashing)
    double s = 0;
    int n = 0;
    for(int r = 0; r < m->nrRows(); r++) for(int c = 0; c < m->nrCols(); c++) if(!pcr::isMV(m->data[r][c])) { s += m->data[r][c]; n++; }
    return n? s / n : NAN;
}
}

TEST(ForecastSuite, RunsAndHours)
{
    FFForecast::Run r;
    ASSERT_TRUE(FFForecast::ParseRun("2026_11_23/2",r));
    EXPECT_EQ(r.Day(),"2026_11_23");
    EXPECT_EQ(r.Hour(),12);
    ASSERT_TRUE(FFForecast::ParseRun("2026-11-23T00",r));
    EXPECT_EQ(r.run,1);
    ASSERT_TRUE(FFForecast::ParseRun("20261123/12",r));
    EXPECT_EQ(r.run,2);
    EXPECT_FALSE(FFForecast::ParseRun("latest",r));
    EXPECT_FALSE(FFForecast::ParseRun("2026_11_23/6",r));
    // the runs before 2026-11-23 10:00 UTC: 00 UTC of that day first, then the day before
    FFForecast::Run t;
    FFForecast::ParseRun("2026_11_23/1",t);
    std::vector<FFForecast::Run> runs = FFForecast::RunsBefore(t.BaseUtc() + 10 * 3600,3);
    ASSERT_EQ(runs.size(),3u);
    EXPECT_EQ(runs[0].Day() + "/" + std::to_string(runs[0].run),"2026_11_23/1");
    EXPECT_EQ(runs[1].Day() + "/" + std::to_string(runs[1].run),"2026_11_22/2");
    EXPECT_EQ(runs[2].Day() + "/" + std::to_string(runs[2].run),"2026_11_22/1");
    // the turn of a year
    FFForecast::ParseRun("2027_01_01/1",t);
    EXPECT_EQ(FFForecast::RunsBefore(t.BaseUtc() + 3600,2)[1].Day(),"2026_12_31");
    EXPECT_EQ(FFForecast::ParseHours("0-12:6").size(),3u);
    EXPECT_EQ(FFForecast::ParseHours("3, 9;27").size(),3u);
    EXPECT_EQ(FFForecast::BandHours("t2m").size(),13u);
    EXPECT_EQ(FFForecast::BandHours("rain").size(),63u);
    EXPECT_EQ(FFForecast::Band("rain",2),8);                    // the median of step 2
    EXPECT_EQ(FFForecast::RelPath(runs[0],"u10"),"forecast/wind/2026_11_23/1/ecmwf_wind_10u_cog.tif");
}

TEST(ForecastSuite, FieldsOfALocalBucket)
{
    FFForecast::RegionReader reader = FFForecast::FolderReader(Bucket());
    FFForecast::Run run;
    ASSERT_TRUE(FFForecast::ParseRun("2026_11_23/1",run));
    std::unique_ptr<GeoMapf> g = Grid();
    std::string err;
    LSMVector2 mid = g->GetPixelLngLat(10,10);
    // wind: linear between the steps of 6 hours
    std::shared_ptr<GeoMapf> u = FFForecast::Field(g.get(),run,"u10",9.0,reader,err);
    ASSERT_TRUE(u) << err;
    EXPECT_NEAR(Mean(u),1.5 + 0.01 * mid.x,0.02);
    std::shared_ptr<GeoMapf> d = FFForecast::Field(g.get(),run,"direction",0.0,reader,err);
    ASSERT_TRUE(d) << err;
    double u0 = 0.01 * mid.x;
    EXPECT_NEAR(Mean(d),360.0 - std::atan2(u0,2.0) * 180.0 / 3.14159265358979,0.5);    // from the north (a bit west)
    std::shared_ptr<GeoMapf> sp = FFForecast::Field(g.get(),run,"speed",72.0,reader,err);
    EXPECT_NEAR(Mean(sp),std::hypot(12.0 + u0,2.0),0.05) << err;
    std::shared_ptr<GeoMapf> t = FFForecast::Field(g.get(),run,"t2m",100.0,reader,err);       // after the last step: the last
    EXPECT_NEAR(Mean(t),22.0 - 0.1 * mid.y,0.2) << err;
    // the rain: the median accumulates 1 mm per hour
    EXPECT_NEAR(Mean(FFForecast::Field(g.get(),run,"rain",10.0,reader,err)),1.0,1e-3) << err;
    EXPECT_NEAR(Mean(FFForecast::Field(g.get(),run,"rain_24h",30.0,reader,err)),24.0,1e-3) << err;
    EXPECT_NEAR(Mean(FFForecast::Field(g.get(),run,"rain_acc",150.0,reader,err)),150.0,1e-2) << err;
    // the newest run of the copy, from a day later; a run that is not there
    FFForecast::Run latest;
    ASSERT_TRUE(FFForecast::LatestRun(reader,latest,err,run.BaseUtc() + 30 * 3600,mid.x,mid.y)) << err;
    EXPECT_EQ(latest.Day(),"2026_11_23");
    FFForecast::Run other;
    FFForecast::ParseRun("2026_11_20/2",other);
    EXPECT_FALSE(FFForecast::Field(g.get(),other,"u10",0.0,reader,err));
    EXPECT_NE(err.find("2026_11_20"),std::string::npos) << err;
    EXPECT_FALSE(FFForecast::Field(g.get(),run,"humidity",0.0,reader,err));
}

// the weather view (visualization/fhweather.h): the frames of a region on a longitude/latitude grid, values at any
// place and hour, the colors, and the forecast of a place
TEST(ForecastSuite, WeatherViewFramesAndPlaces)
{
    fhweather::BandReader reader = fhweather::FolderBandReader(Bucket());
    FFForecast::Run run;
    ASSERT_TRUE(FFForecast::ParseRun("2026_11_23/1",run));
    // the grid: cells of 0.25 degrees on theirs, larger for a large region; never past 85 degrees
    fhweather::Grid g = fhweather::GridFor(3.1,50.1,7.9,53.9);
    EXPECT_DOUBLE_EQ(g.dx,0.25);
    EXPECT_DOUBLE_EQ(g.west,3.0);
    EXPECT_DOUBLE_EQ(g.north,54.0);
    EXPECT_EQ(g.w,20);
    EXPECT_EQ(g.h,16);
    fhweather::Grid world = fhweather::GridFor(-180,-90,180,90,300000);
    EXPECT_GT(world.dx,0.25);
    EXPECT_LE((size_t)(world.w) * world.h,300000u);
    EXPECT_GE(world.South(),-85.0 - world.dy);
    //wind: u = step + 0.01 lon, v = -2
    std::shared_ptr<fhweather::Field> w = fhweather::NewField(fhweather::Kind::Wind,run,g);
    ASSERT_TRUE(fhweather::Load(*w,reader)) << w->error;
    EXPECT_TRUE(w->Done());
    EXPECT_EQ(w->Count(),13u);
    float u, v;
    ASSERT_TRUE(w->At(5.0,52.0,9.0,u,v));
    EXPECT_NEAR(u,1.5 + 0.05,0.02);
    EXPECT_NEAR(v,-2.0,1e-4);
    std::vector<float> speed;
    ASSERT_TRUE(w->Values(72.0,speed));
    EXPECT_NEAR(g.Sample(speed,5.0,52.0),std::hypot(12.05,2.0),0.05);
    //temperature: 10 + step - 0.1 lat
    std::shared_ptr<fhweather::Field> t = fhweather::NewField(fhweather::Kind::Temperature,run,g);
    ASSERT_TRUE(fhweather::Load(*t,reader)) << t->error;
    float a, b;
    ASSERT_TRUE(t->At(5.0,52.0,12.0,a,b));
    EXPECT_NEAR(a,12.0 - 5.2,0.1);
    //rain: the median accumulates 1 mm an hour, so 1 mm/h over every step, at the middle of the steps
    std::shared_ptr<fhweather::Field> r = fhweather::NewField(fhweather::Kind::Rain,run,g);
    ASSERT_TRUE(fhweather::Load(*r,reader)) << r->error;
    EXPECT_EQ(r->Count(),FFForecast::BandHours("rain").size() - 1);
    EXPECT_DOUBLE_EQ(r->FirstHour(),1.5);
    ASSERT_TRUE(r->At(5.0,52.0,200.0,a,b));
    EXPECT_NEAR(a,1.0,1e-3);
    // outside the grid: nothing
    EXPECT_FALSE(r->At(40.0,10.0,10.0,a,b));
    //the colors: a picture twice as large each way, clear where there is no rain
    int pw = 0, ph = 0;
    std::vector<float> vals;
    ASSERT_TRUE(r->Values(10.0,vals));
    unsigned char * px = fhweather::Picture(fhweather::Kind::Rain,g,vals,2,pw,ph);
    ASSERT_NE(px,nullptr);
    EXPECT_EQ(pw,40);
    EXPECT_EQ(ph,32);
    EXPECT_GT(px[3],0);
    std::free(px);
    unsigned char c[4];
    fhweather::Color(fhweather::Kind::Rain,0.0f,c);
    EXPECT_EQ(c[3],0);
    fhweather::Color(fhweather::Kind::Wind,fhweather::NaN(),c);
    EXPECT_EQ(c[3],0);
    //a run that is not there: an error, no frames
    FFForecast::Run other;
    FFForecast::ParseRun("2026_11_20/2",other);
    std::shared_ptr<fhweather::Field> none = fhweather::NewField(fhweather::Kind::Wind,other,g);
    EXPECT_FALSE(fhweather::Load(*none,reader));
    EXPECT_EQ(none->Ready(),0u);
    EXPECT_TRUE(none->failed.load());
    //the forecast of a place: every step of the three
    fhweather::PlaceSeries p;
    p.lon = 5.0;
    p.lat = 52.0;
    p.run = run;
    std::string err;
    ASSERT_TRUE(fhweather::LoadPlace(p,reader,err)) << err;
    ASSERT_EQ(p.hours.size(),13u);
    EXPECT_NEAR(p.temp[2],12.0 - 5.2,0.1);
    EXPECT_NEAR(p.speed[0],std::hypot(0.05,2.0),0.02);
    EXPECT_NEAR(p.from[0],360.0 - std::atan2(0.05,2.0) * 180.0 / 3.14159265358979,1.0);   // from the north
    EXPECT_STREQ(fhweather::Compass(p.from[0]),"N");
    ASSERT_EQ(p.rain.size(),p.rain_from.size());
    EXPECT_NEAR(p.rain.back(),1.0,1e-3);
    // the names of the kinds
    fhweather::Kind k;
    EXPECT_TRUE(fhweather::KindOf("Temperature",k));
    EXPECT_EQ(k,fhweather::Kind::Temperature);
    EXPECT_FALSE(fhweather::KindOf("humidity",k));
}
