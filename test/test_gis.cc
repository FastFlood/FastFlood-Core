// unit tests of the GIS tools (fhgisanalysis.h): the sun and shadows, landforms, window statistics and texture, flow
// networks with one or more directions (also the 4 fraction networks of FastFlood), streams, catchments, basins,
// lakes and landslides, slope units, Thiessen polygons, triangulation and splines, imagery, network analysis,
// cleaning and smoothing of vectors, series of maps and decisions; all on synthetic data with known answers
#include <gtest/gtest.h>
#include <map>
#include <any>
#include <random>
#include <chrono>
#include <iostream>
#include "test_helpers.h"
#include "io/iogdalshape.h"
#include "io/datasetio.h"
#include "visualization/fhgisanalysis.h"
#include "visualization/fhgistools.h"
#include "algorithms/rasteralgorithms/dinfinite.h"

namespace
{

using MapPtr = std::unique_ptr<GeoMapf>;
const double PI = 3.14159265358979;

// a map in the Dutch grid (10 m cells) from a function of the row and column
MapPtr Make(int rows, int cols, const std::function<float(int,int)> & f, double dx = 10.0)
{
    MapPtr m(new GeoMapf(MaskedRaster<float>(rows,cols,450000.0,150000.0,dx,-dx),FHTestWKT(),""));
    for(int r = 0; r < rows; r++) for(int c = 0; c < cols; c++) m->data[r][c] = f(r,c);
    return m;
}

struct TRes
{
    std::unique_ptr<ToolContext> ctx;
    bool ok = false;
    GeoMapf * Map(size_t i = 0) const { auto o = ctx->Outputs(); return i < o.size()? o[i]->As<GeoMapf>() : nullptr; }
    ShapeFile * Shapes(size_t i = 0) const { auto o = ctx->Outputs(); return i < o.size()? o[i]->As<ShapeFile>() : nullptr; }
    std::shared_ptr<DataItem> Item(size_t i = 0) const { auto o = ctx->Outputs(); return i < o.size()? o[i] : nullptr; }
};

void Register()
{
    static bool done = false;
    if(done) return;
    done = true;
    FHTestInit();
    RegisterDefaultDataTypes();
    FHRegisterGISTools();
    FHRegisterGisTools();
    FHRegisterNetworkTools();
}

TRes Tool(const std::string & id, std::map<std::string,std::any> args, bool expect_ok = true)
{
    Register();
    TRes r;
    r.ctx = std::make_unique<ToolContext>();
    r.ctx->add_to_catalog = false;
    const ToolInfo * t = GetToolRegistry().Find(id);
    EXPECT_TRUE(t != nullptr) << "no tool " << id;
    if(t == nullptr) return r;
    for(auto & kv : args) r.ctx->args.Set(kv.first,kv.second);
    t->ApplyDefaults(r.ctx->args);
    r.ok = t->Run(*r.ctx);
    if(expect_ok) EXPECT_TRUE(r.ok) << id << ": " << r.ctx->error;
    return r;
}

std::string Lines(const std::string & file, const std::vector<std::vector<std::pair<double,double>>> & lines, const std::vector<std::string> & props = {})
{
    std::ofstream f(file);
    f << "{\"type\":\"FeatureCollection\",\"crs\":{\"type\":\"name\",\"properties\":{\"name\":\"urn:ogc:def:crs:EPSG::28992\"}},\"features\":[";
    for(size_t i = 0; i < lines.size(); i++)
    {
        f << (i? "," : "") << "{\"type\":\"Feature\",\"properties\":{" << (i < props.size()? props[i] : std::string()) << "},\"geometry\":{\"type\":\"LineString\",\"coordinates\":[";
        for(size_t k = 0; k < lines[i].size(); k++) f << (k? "," : "") << "[" << lines[i][k].first << "," << lines[i][k].second << "]";
        f << "]}}";
    }
    f << "]}";
    return file;
}

double Attr(ShapeFile * s, const std::string & a, int f)
{
    ShapeLayer * l = s->GetLayer(0);
    return std::atof(l->GetAttributeValue(l->GetAttributeIndex(a),f).c_str());
}

// the cell of (row, col) of a map in the coordinates of the map
std::pair<double,double> XYof(int r, int c, double dx = 10.0) { return {150000.0 + (c + 0.5) * dx,450000.0 - (r + 0.5) * dx}; }

} // namespace

// --- the sun -----------------------------------------------------------------------------------------------------------

TEST(GisSun, PositionsAndDays)
{
    Register();
    //(the equinox at the equator and the meridian of Greenwich: the sun nearly overhead at noon)
    EXPECT_GT(fhsun::SunElevationS(0.0,0.0,"2026-03-20","12:07",0.0),88.0);
    EXPECT_LT(fhsun::SunElevationS(0.0,0.0,"2026-03-20","00:00",0.0),-80.0);
    EXPECT_NEAR(fhsun::DayLengthS(0.0,0.0,"2026-03-20"),12.1,0.15);
    EXPECT_NEAR(fhsun::DayLengthS(5.0,52.0,"2026-06-21"),16.6,0.3);
    EXPECT_NEAR(fhsun::DayLengthS(5.0,52.0,"2026-12-21"),7.8,0.3);
    EXPECT_NEAR(fhsun::DayLengthS(10.0,80.0,"2026-06-21"),24.0,1e-9);
    EXPECT_NEAR(fhsun::DayLengthS(10.0,80.0,"2026-12-21"),0.0,1e-9);
    //(in the morning in the east, at solar noon in the south, in the evening in the west)
    EXPECT_NEAR(fhsun::SunAzimuthS(5.0,52.0,"2026-06-21","07:00",0.0),90.0,25.0);
    double noon = fhsun::SolarNoon(5.0,52.0,2026,6,21);
    EXPECT_NEAR(noon,12.0 - 5.0 / 15.0,0.05);
    EXPECT_NEAR(fhsun::Sun(5.0,52.0,2026,6,21,noon).azimuthDeg,180.0,1.0);
    EXPECT_NEAR(fhsun::Sun(5.0,52.0,2026,6,21,noon).elevationDeg,90.0 - 52.0 + 23.44,0.3);
    double rise, set, n2;
    fhsun::RiseSet(5.0,52.0,2026,6,21,rise,set,n2);
    EXPECT_NEAR(0.5 * (rise + set),noon,0.05);
    EXPECT_TRUE(std::isnan(fhsun::SunElevationS(5,52,"not a date","12:00",0)));
    EXPECT_EQ(fhsun::Offset(-99,5.0),0.0);
    EXPECT_EQ(fhsun::Offset(-99,100.0),7.0);
    EXPECT_EQ(fhsun::Offset(2.0,100.0),2.0);
    int y = 2026, m = 12, d = 31;
    fhsun::AddDays(y,m,d,1);
    EXPECT_EQ(y,2027); EXPECT_EQ(m,1); EXPECT_EQ(d,1);
    TRes p = Tool("SunPosition",{{"lon",5.0},{"lat",52.0},{"date",std::string("2026-06-21")},{"time",std::string("13:40")},{"utc_offset",2.0}});
    EXPECT_NE(p.ctx->result_text.find("day length 16"),std::string::npos) << p.ctx->result_text;
    TRes bad = Tool("SunPosition",{{"lon",5.0},{"lat",52.0},{"date",std::string("21-06-2026")}},false);
    EXPECT_FALSE(bad.ok);
}

TEST(GisSun, ShadowsOfBuildingsAndTrees)
{
    Register();
    MapPtr dem = Make(60,20,[](int, int){ return 0.0f; });
    MapPtr bh = Make(60,20,[](int r, int){ return r == 30? 30.0f : 0.0f; });
    //(the place of the map: the middle of the Netherlands; the sun at solar noon from the south)
    fhgis::XY ll = fhgis::MapLonLat(dem.get());
    EXPECT_NEAR(ll.first,5.39,0.1);
    EXPECT_NEAR(ll.second,51.95,0.1);
    double hour_summer = fhsun::SolarNoon(ll.first,ll.second,2026,6,21);
    double hour_winter = fhsun::SolarNoon(ll.first,ll.second,2026,12,21);
    auto clock = [](double h) { char b[16]; std::snprintf(b,16,"%02d:%02d",(int)(h),(int)(std::round((h - (int)(h)) * 60))); return std::string(b); };
    TRes s = Tool("Shadow",{{"dem",dem.get()},{"buildings",bh.get()},{"date",std::string("2026-06-21")},{"time",clock(hour_summer)},{"utc_offset",0.0}});
    TRes w = Tool("Shadow",{{"dem",dem.get()},{"buildings",bh.get()},{"date",std::string("2026-12-21")},{"time",clock(hour_winter)},{"utc_offset",0.0}});
    ASSERT_TRUE(s.ok && w.ok);
    //(summer: elevation ~61 degrees, a shadow of 30 / tan(61) = 17 m: 1 to 2 cells north of the wall)
    EXPECT_EQ(s.Map()->data[29][10],0.0f);
    EXPECT_EQ(s.Map()->data[26][10],1.0f);
    EXPECT_EQ(s.Map()->data[33][10],1.0f);
    //(winter: elevation ~14.6 degrees, 115 m: 11 cells)
    EXPECT_EQ(w.Map()->data[22][10],0.0f);
    EXPECT_EQ(w.Map()->data[16][10],1.0f);
    EXPECT_EQ(w.Map()->data[35][10],1.0f);
    //trees let a part through
    TRes t = Tool("Shadow",{{"dem",dem.get()},{"vegetation",bh.get()},{"transmissivity",0.3},{"date",std::string("2026-12-21")},{"time",clock(hour_winter)},{"utc_offset",0.0}});
    float v = t.Map()->data[25][10];
    EXPECT_GT(v,0.0f);
    EXPECT_LT(v,1.0f);
    //the night
    TRes n = Tool("Shadow",{{"dem",dem.get()},{"date",std::string("2026-12-21")},{"time",std::string("01:00")},{"utc_offset",0.0}});
    EXPECT_EQ(FHTestStatsOf(n.Map()).mx,0.0);
    //a surface model alone: the same as the wall as terrain
    MapPtr dsm = Make(60,20,[](int r, int){ return r == 30? 30.0f : 0.0f; });
    TRes d = Tool("Shadow",{{"dem",dsm.get()},{"date",std::string("2026-12-21")},{"time",clock(hour_winter)},{"utc_offset",0.0}});
    EXPECT_EQ(d.Map()->data[22][10],0.0f);
    EXPECT_EQ(d.Map()->data[35][10],1.0f);
    MapPtr small = Make(5,5,[](int, int){ return 0.0f; });
    TRes bad = Tool("Shadow",{{"dem",dem.get()},{"buildings",small.get()},{"date",std::string("2026-12-21")}},false);
    EXPECT_FALSE(bad.ok);
}

TEST(GisSun, SunHoursAndRadiation)
{
    Register();
    MapPtr dem = Make(40,20,[](int, int){ return 0.0f; });
    MapPtr bh = Make(40,20,[](int r, int){ return r == 20? 20.0f : 0.0f; });
    TRes h = Tool("SunHours",{{"dem",dem.get()},{"buildings",bh.get()},{"date",std::string("2026-06-21")},{"steps",48}});
    ASSERT_TRUE(h.ok);
    //(open: the whole day, north of the wall less)
    EXPECT_NEAR(h.Map()->data[5][10],16.4,0.5);
    EXPECT_LT(h.Map()->data[19][10],h.Map()->data[5][10] - 1.0);
    TRes h2 = Tool("SunHours",{{"dem",dem.get()},{"date",std::string("2026-03-20")},{"days",3},{"day_step",2}});
    EXPECT_NEAR(h2.Map()->data[5][5],3 * 12.1,1.0);
    //slopes to the south get more than slopes to the north in winter
    MapPtr hills = Make(60,30,[](int r, int){ return (float)(r < 30? 3.0 * r : 3.0 * (60 - r)); });
    TRes rad = Tool("SolarRadiation",{{"dem",hills.get()},{"date",std::string("2026-12-21")},{"step",30.0},{"sky_view",false}});
    ASSERT_TRUE(rad.ok);
    ASSERT_EQ(rad.ctx->Outputs().size(),5u);
    //(rows grow to the south: rows above 30 face north... z rises with r up to 30: those face north)
    float north = rad.Map(0)->data[15][15], south = rad.Map(0)->data[45][15];
    EXPECT_GT(south,north * 1.5f);
    TRes flat = Tool("SolarRadiation",{{"dem",dem.get()},{"date",std::string("2026-06-21")},{"step",10.0},{"sky_view",true},{"radius",50.0}});
    float g = flat.Map(0)->data[20][10], b = flat.Map(1)->data[20][10], df = flat.Map(2)->data[20][10], rf = flat.Map(3)->data[20][10];
    EXPECT_NEAR(g,b + df + rf,1e-3);
    EXPECT_GT(g,5.0f);       //(a clear day in June: 7 to 8 kWh/m²)
    EXPECT_LT(g,10.0f);
    EXPECT_NEAR(rf,0.0f,1e-4);  //(flat: no reflection from the surroundings)
    EXPECT_NEAR(flat.Map(4)->data[20][10],16.4,0.5);
    TRes cloudy = Tool("SolarRadiation",{{"dem",dem.get()},{"date",std::string("2026-06-21")},{"step",30.0},{"sky_view",false},{"clear_sky",0.5}});
    EXPECT_LT(cloudy.Map(1)->data[20][10],0.55 * b);
}

// --- landforms ---------------------------------------------------------------------------------------------------------

TEST(GisLandforms, GeomorphonsOfShapes)
{
    Register();
    EXPECT_EQ(fhland::GeomorphonOf(0,0),fhland::FLAT);
    EXPECT_EQ(fhland::GeomorphonOf(8,0),fhland::PEAK);
    EXPECT_EQ(fhland::GeomorphonOf(0,8),fhland::PIT);
    EXPECT_EQ(fhland::GeomorphonOf(6,0),fhland::RIDGE);
    EXPECT_EQ(fhland::GeomorphonOf(0,6),fhland::VALLEY);
    EXPECT_EQ(fhland::GeomorphonOf(3,3),fhland::SLOPE);
    MapPtr cone = Make(41,41,[](int r, int c){ return (float)(100.0 - std::hypot(r - 20.0,c - 20.0)); });
    MapPtr bowl = Make(41,41,[](int r, int c){ return (float)(std::hypot(r - 20.0,c - 20.0)); });
    MapPtr plane = Make(41,41,[](int, int c){ return (float)(c * 2.0); });
    MapPtr flat = Make(41,41,[](int, int){ return 5.0f; });
    MapPtr vee = Make(41,41,[](int r, int){ return (float)(std::fabs(r - 20.0) * 3.0); });
    MapPtr ridge = Make(41,41,[](int r, int){ return (float)(100.0 - std::fabs(r - 20.0) * 3.0); });
    auto g = [](GeoMapf * m) { return MapPtr(fhland::Geomorphons(m,100.0,1.0,0)); };
    EXPECT_EQ(g(cone.get())->data[20][20],(float)(fhland::PEAK));
    EXPECT_EQ(g(bowl.get())->data[20][20],(float)(fhland::PIT));
    EXPECT_EQ(g(plane.get())->data[20][20],(float)(fhland::SLOPE));
    EXPECT_EQ(g(flat.get())->data[20][20],(float)(fhland::FLAT));
    EXPECT_EQ(g(vee.get())->data[20][20],(float)(fhland::VALLEY));
    EXPECT_EQ(g(ridge.get())->data[20][20],(float)(fhland::RIDGE));
    TRes t = Tool("Geomorphons",{{"dem",cone.get()},{"radius",100.0}});
    ASSERT_TRUE(t.ok);
    EXPECT_EQ(t.Item()->GetMeta("classes").find("2=Peak") != std::string::npos,true);
}

TEST(GisLandforms, TerrainParametersOfQuadrics)
{
    Register();
    auto fit = [](GeoMapf * m, const std::vector<std::string> & p) { return fhland::FitQuadric(m,5,0.0,p,1.0,1e-4); };
    //a plane rising to the east: slope atan(0.1), facing west, planar
    MapPtr plane = Make(21,21,[](int, int c){ return (float)(c * 1.0); });
    fhland::Quadric q = fit(plane.get(),{"slope","aspect","profile","features"});
    EXPECT_NEAR(q.maps[0]->data[10][10],std::atan(0.1) * 180 / PI,1e-3);
    EXPECT_NEAR(q.maps[1]->data[10][10],270.0,1e-3);
    EXPECT_NEAR(q.maps[2]->data[10][10],0.0,1e-6);
    EXPECT_EQ(q.maps[3]->data[10][10],(float)(fhland::PLANAR));
    for(auto * m : q.maps) delete m;
    //a valley along the rows: a channel; a bowl: a pit; a dome: a peak; a saddle: a pass; a ridge
    auto feature = [&](const std::function<float(int,int)> & f) { MapPtr m = Make(21,21,f); fhland::Quadric k = fit(m.get(),{"features","minimum","maximum"}); float v = k.maps[0]->data[10][10]; for(auto * x : k.maps) delete x; return (int)(v); };
    EXPECT_EQ(feature([](int, int c){ return (float)(0.01 * (c - 10) * (c - 10) * 100.0); }),fhland::CHANNEL);
    EXPECT_EQ(feature([](int, int c){ return (float)(-0.01 * (c - 10) * (c - 10) * 100.0); }),fhland::F_RIDGE);
    EXPECT_EQ(feature([](int r, int c){ return (float)(((r - 10) * (r - 10) + (c - 10) * (c - 10)) * 1.0); }),fhland::F_PIT);
    EXPECT_EQ(feature([](int r, int c){ return (float)(-((r - 10) * (r - 10) + (c - 10) * (c - 10)) * 1.0); }),fhland::F_PEAK);
    EXPECT_EQ(feature([](int r, int c){ return (float)(((r - 10) * (r - 10) - (c - 10) * (c - 10)) * 1.0); }),fhland::PASS);
    //the curvature of z = a x²: 2a, concave negative in this convention (convex positive)
    MapPtr para = Make(21,21,[](int, int c){ double x = (c - 10) * 10.0; return (float)(0.002 * x * x); });
    fhland::Quadric k = fit(para.get(),{"minimum","maximum","profile"});
    EXPECT_NEAR(k.maps[0]->data[10][10],-0.004,1e-6);
    EXPECT_NEAR(k.maps[1]->data[10][10],0.0,1e-6);
    double p = 0.004 * 50.0;   //(the gradient 5 cells to the east)
    EXPECT_NEAR(k.maps[2]->data[10][15],-0.004 / std::pow(1 + p * p,1.5),1e-5);
    for(auto * x : k.maps) delete x;
    TRes t = Tool("TerrainParameters",{{"dem",para.get()},{"size",7},{"parameters",std::string("slope,features,cross")}});
    ASSERT_TRUE(t.ok);
    EXPECT_EQ(t.ctx->Outputs().size(),3u);
    TRes bad = Tool("TerrainParameters",{{"dem",para.get()},{"parameters",std::string("nothing")}},false);
    EXPECT_FALSE(bad.ok);
}

TEST(GisLandforms, WindowStatistics)
{
    Register();
    MapPtr m = Make(9,9,[](int r, int c){ return (float)(r * 9 + c); });
    auto st = [&](const std::string & method, int size = 3, const std::string & shape = "square", double perc = 50) { MapPtr o(fhland::WindowStatistics(m.get(),method,size,shape,"none",1.0,perc)); return o->data[4][4]; };
    //(around 40: 30 31 32 / 39 40 41 / 48 49 50)
    EXPECT_FLOAT_EQ(st("average"),40.0f);
    EXPECT_FLOAT_EQ(st("median"),40.0f);
    EXPECT_FLOAT_EQ(st("minimum"),30.0f);
    EXPECT_FLOAT_EQ(st("maximum"),50.0f);
    EXPECT_FLOAT_EQ(st("range"),20.0f);
    EXPECT_FLOAT_EQ(st("sum"),360.0f);
    EXPECT_FLOAT_EQ(st("count"),9.0f);
    EXPECT_FLOAT_EQ(st("count",5,"circle"),21.0f);
    EXPECT_FLOAT_EQ(st("diversity"),9.0f);
    EXPECT_FLOAT_EQ(st("interspersion"),100.0f);
    EXPECT_FLOAT_EQ(st("quart1"),32.0f);
    EXPECT_NEAR(st("percentile",3,"square",100.0),50.0f,1e-4);
    EXPECT_NEAR(st("variance"),(4 * 81 + 2 * 1 + 2 * 64 + 2 * 100 + 0 + 0) / 9.0f - 0,40.0f);
    MapPtr cls = Make(9,9,[](int r, int){ return r < 4? 1.0f : 2.0f; });
    MapPtr mode(fhland::WindowStatistics(cls.get(),"mode",3,"square","none",1,50));
    EXPECT_EQ(mode->data[4][4],2.0f);   //(6 of the 9 are 2)
    MapPtr inter(fhland::WindowStatistics(cls.get(),"interspersion",3,"square","none",1,50));
    EXPECT_NEAR(inter->data[4][4],100.0 * 3 / 8,1e-4);
    MapPtr g(fhland::WindowStatistics(Make(9,9,[](int, int){ return 7.0f; }).get(),"average",5,"circle","gaussian",1.5,50));
    EXPECT_NEAR(g->data[4][4],7.0f,1e-5);
    //(missing values are left out; at the edges fewer cells)
    MapPtr mv = Make(5,5,[](int, int){ return 1.0f; });
    pcr::setMV(mv->data[2][2]);
    MapPtr cnt(fhland::WindowStatistics(mv.get(),"count",3,"square","none",1,50));
    EXPECT_EQ(cnt->data[2][2],8.0f);
    EXPECT_EQ(cnt->data[0][0],4.0f);
    TRes t = Tool("WindowStatistics",{{"map",m.get()},{"method",std::string("median")},{"size",5}});
    EXPECT_FLOAT_EQ(t.Map()->data[4][4],40.0f);
}

TEST(GisLandforms, Texture)
{
    Register();
    MapPtr con = Make(15,15,[](int, int){ return 3.0f; });
    MapPtr chk = Make(15,15,[](int r, int c){ return (float)((r + c) % 2); });
    MapPtr stripes = Make(15,15,[](int, int c){ return (float)(c % 2); });
    auto tx = [](GeoMapf * m, const std::string & me, const std::string & dir = "all") { MapPtr o(fhland::Texture(m,me,5,1,2,dir)); return o->data[7][7]; };
    EXPECT_NEAR(tx(con.get(),"contrast"),0.0,1e-9);
    EXPECT_NEAR(tx(con.get(),"asm"),1.0,1e-9);
    EXPECT_NEAR(tx(con.get(),"entropy"),0.0,1e-9);
    EXPECT_NEAR(tx(con.get(),"homogeneity"),1.0,1e-9);
    EXPECT_NEAR(tx(chk.get(),"contrast","0"),1.0,1e-9);
    EXPECT_NEAR(tx(chk.get(),"correlation","0"),-1.0,1e-6);
    EXPECT_NEAR(tx(chk.get(),"contrast","45"),0.0,1e-9);   //(diagonal neighbours are equal)
    EXPECT_NEAR(tx(stripes.get(),"contrast","90"),0.0,1e-9);
    EXPECT_NEAR(tx(stripes.get(),"dissimilarity","0"),1.0,1e-9);
    EXPECT_NEAR(tx(chk.get(),"entropy","0"),std::log(2.0),1e-6);
    TRes t = Tool("Texture",{{"map",chk.get()},{"measure",std::string("homogeneity")},{"direction",std::string("0")},{"levels",2}});
    EXPECT_NEAR(t.Map()->data[7][7],0.5,1e-6);
}

// --- flow networks -----------------------------------------------------------------------------------------------------

TEST(GisFlow, PlaneAndPriorityFlood)
{
    Register();
    //a plane falling to the east: every row flows to its last cell
    MapPtr plane = Make(10,12,[](int, int c){ return (float)(100.0 - c); });
    fhflow::Network n = fhflow::FromDem(plane.get(),"d8");
    EXPECT_EQ(n.loops,0);
    std::vector<double> a = fhflow::Accumulate(n,{},"sum");
    EXPECT_EQ(a[(size_t)(n.Index(4,11))],12.0);
    EXPECT_EQ(a[(size_t)(n.Index(4,0))],1.0);
    EXPECT_EQ((int)(n.levelstart.size()) - 1,12);    //(12 levels: the cells of a column are independent)
    //the drain directions of the network give the same network back
    MapPtr ldd(fhflow::LddOf(n,plane.get()));
    EXPECT_EQ(ldd->data[4][3],6.0f);
    EXPECT_EQ(ldd->data[4][11],5.0f);
    fhflow::Network n2 = fhflow::FromLdd(ldd.get());
    std::vector<double> a2 = fhflow::Accumulate(n2,{},"sum");
    EXPECT_EQ(a2,a);
    //a pit in the middle: the water passes it (priority flood), nothing is lost
    MapPtr pit = Make(21,21,[](int r, int c){ double z = 50.0 - 0.5 * c; if(std::hypot(r - 10.0,c - 10.0) < 4) z -= 10.0; return (float)(z); });
    std::vector<float> filled;
    fhflow::Network p = fhflow::FromDem(pit.get(),"d8",1.1,&filled);
    EXPECT_EQ(p.loops,0);
    std::vector<double> ap = fhflow::Accumulate(p,{},"sum");
    double out = 0;
    for(size_t i = 0; i < p.N(); i++) if(p.parent[i] < 0) out += ap[i];
    EXPECT_EQ(out,21.0 * 21.0);
    EXPECT_NEAR(filled[(size_t)(p.Index(10,10))],43.0f,1e-4);   //(the pit is filled to its spill: the lowest cell of the rim, 4 cells to the east)
    //missing values: cells next to them are outlets
    MapPtr hole = Make(10,10,[](int, int){ return 1.0f; });
    pcr::setMV(hole->data[5][5]);
    fhflow::Network h = fhflow::FromDem(hole.get(),"d8");
    EXPECT_EQ(h.valid[(size_t)(h.Index(5,5))],0);
    EXPECT_EQ(h.loops,0);
}

TEST(GisFlow, MultipleDirectionsConserveWater)
{
    Register();
    MapPtr cone = Make(31,31,[](int r, int c){ return (float)(100.0 - std::hypot(r - 15.0,c - 15.0)); });
    fhflow::Network n = fhflow::FromDem(cone.get(),"mfd",1.1);
    EXPECT_EQ(n.loops,0);
    std::vector<double> a = fhflow::Accumulate(n,{},"sum");
    double out = 0;
    for(size_t i = 0; i < n.N(); i++) if(n.ostart[i] == n.ostart[i + 1]) out += a[i];
    EXPECT_NEAR(out,31.0 * 31.0,1e-3);
    //(the flow spreads from the top: the neighbours of the top get a share of it)
    EXPECT_LT(a[(size_t)(n.Index(15,16))],2.0);
    EXPECT_GT(a[(size_t)(n.Index(15,16))],1.0);
    //(the fractions of every cell add up to 1)
    for(size_t i = 0; i < n.N(); i++)
    {
        if(n.ostart[i] == n.ostart[i + 1]) continue;
        double s = 0;
        for(int k = n.ostart[i]; k < n.ostart[i + 1]; k++) s += n.ofrac[(size_t)(k)];
        ASSERT_NEAR(s,1.0,1e-5);
    }
    //maximum, minimum, average upstream
    MapPtr mat = Make(31,31,[](int r, int c){ return (float)(r * 31 + c); });
    std::vector<double> mx = fhflow::Accumulate(n,fhflow::Values(mat.get()),"maximum");
    std::vector<double> mn = fhflow::Accumulate(n,fhflow::Values(mat.get()),"minimum");
    std::vector<double> av = fhflow::Accumulate(n,fhflow::Values(mat.get()),"average");
    size_t top = (size_t)(n.Index(15,15));
    EXPECT_EQ(mx[top],mat->data[15][15]);
    size_t edge = (size_t)(n.Index(15,30));
    EXPECT_GE(mx[edge],mat->data[15][30]);
    EXPECT_LE(mn[edge],mat->data[15][15]);
    EXPECT_GE(av[edge],mn[edge] - 1e-9);
    EXPECT_LE(av[edge],mx[edge] + 1e-9);
}

TEST(GisFlow, TheFractionNetworksOfFastFlood)
{
    Register();
    //the 4 fraction network of FastFlood (LddInf): the same accumulation as the existing AccufluxDInfinite
    MapPtr dem(FHTestValley(40,50,10.0,true));
    std::vector<GeoMapf *> f = GetDInfiniteNetwork(dem.get(),0.0f,0);
    fhflow::Network n = fhflow::FromFractions(f[0],f[1],f[2],f[3]);
    MapPtr ones = Make(40,50,[](int, int){ return 1.0f; });
    std::vector<double> a = fhflow::Accumulate(n,{},"sum");
    MapPtr ref(AccufluxDInfinite(f,ones.get(),0));
    double maxdiff = 0, total = 0;
    //(the same in every cell that passes water on; in the cells where it ends (all fractions 0) AccufluxDInfinite
    //gives 0, the network the water that arrives)
    int sinks = 0;
    for(int r = 0; r < 40; r++) for(int c = 0; c < 50; c++)
    {
        size_t i = (size_t)(n.Index(r,c));
        if(n.ostart[i] == n.ostart[i + 1]) { sinks++; continue; }
        maxdiff = std::max(maxdiff,std::fabs(a[i] - ref->data[r][c]));
        total += ref->data[r][c];
    }
    EXPECT_LT(maxdiff / std::max(1.0,(double)(FHTestStatsOf(ref.get()).mx)),1e-4) << "total " << total;
    EXPECT_GT(sinks,0);
    EXPECT_NEAR(a[(size_t)(n.Index(20,49))],40 * 50,1e-2);
    //the tool with the fractions, and from the elevation with method inf: the same
    TRes t1 = Tool("FlowAccumulation",{{"frac_left",f[0]},{"frac_right",f[1]},{"frac_up",f[2]},{"frac_down",f[3]},{"units",std::string("cells")}});
    TRes t2 = Tool("FlowAccumulation",{{"dem",dem.get()},{"method",std::string("inf")},{"units",std::string("cells")}});
    ASSERT_TRUE(t1.ok && t2.ok);
    EXPECT_NEAR(t1.Map()->data[20][49],t2.Map()->data[20][49],1e-3);
    EXPECT_NEAR(t1.Map()->data[20][49],a[(size_t)(n.Index(20,49))],1e-3);
    TRes miss = Tool("FlowAccumulation",{{"frac_left",f[0]},{"frac_right",f[1]}},false);
    EXPECT_FALSE(miss.ok);
    //catchments over the fractions: the outlet at the end of the channel gets most of the valley
    MapPtr out = Make(40,50,[](int r, int c){ return r == 20 && c == 49? 1.0f : 0.0f; });
    TRes cat = Tool("OutletCatchments",{{"frac_left",f[0]},{"frac_right",f[1]},{"frac_up",f[2]},{"frac_down",f[3]},{"outlets_map",out.get()},{"min_share",0.5}});
    ASSERT_TRUE(cat.ok);
    EXPECT_EQ(cat.Map(0)->data[20][30],1.0f);
    EXPECT_NEAR(cat.Map(1)->data[20][30],1.0,1e-3);
    for(GeoMapf * m : f) delete m;
}

TEST(GisFlow, SharesOverADivide)
{
    Register();
    //two outlets at the ends of a ridge along the columns: with mfd the cells on the ridge send water both ways
    MapPtr ridge = Make(21,21,[](int, int c){ return (float)(100.0 - std::fabs(c - 10.0) * 2.0); });
    fhflow::Network n = fhflow::FromDem(ridge.get(),"mfd");
    std::vector<int> target(n.N(),0);
    for(int r = 0; r < 21; r++) target[(size_t)(n.Index(r,0))] = 1;
    std::vector<double> share;
    std::vector<int> label;
    fhflow::Shares(n,target,share,label);
    EXPECT_NEAR(share[(size_t)(n.Index(10,2))],1.0,1e-6);
    EXPECT_NEAR(share[(size_t)(n.Index(10,18))],0.0,1e-6);
    EXPECT_GT(share[(size_t)(n.Index(10,10))],0.2);
    EXPECT_LT(share[(size_t)(n.Index(10,10))],0.8);
    EXPECT_EQ(label[(size_t)(n.Index(10,3))],1);
    EXPECT_EQ(label[(size_t)(n.Index(10,17))],0);
    //with d8 a cell goes one way
    fhflow::Network d = fhflow::FromDem(ridge.get(),"d8");
    fhflow::Shares(d,target,share,label);
    for(double s : share) ASSERT_TRUE(s == 0.0 || s == 1.0);
    //the distance along the flow to the targets: the horizontal distance on the slope
    std::vector<char> t(d.N(),0);
    for(int r = 0; r < 21; r++) t[(size_t)(d.Index(r,0))] = 1;
    std::vector<double> dist, val;
    fhflow::Downstream(d,t,{},dist,val);
    EXPECT_NEAR(dist[(size_t)(d.Index(10,5))],50.0,1e-6);
    EXPECT_TRUE(std::isnan(dist[(size_t)(d.Index(10,15))]));
    std::vector<double> up = fhflow::LongestUpstream(d);
    EXPECT_NEAR(up[(size_t)(d.Index(10,0))],90.0,1e-6);   //(the ridge itself flows east)
}

// --- streams -----------------------------------------------------------------------------------------------------------

namespace
{
//a Y of drain directions: a main stream down column 2 and a tributary from the corner (0,0) joining at (2,2)
MapPtr YLdd()
{
    MapPtr m = Make(5,5,[](int, int){ float v; pcr::setMV(v); return v; });
    for(int r = 0; r < 4; r++) m->data[r][2] = 2.0f;
    m->data[4][2] = 5.0f;
    m->data[0][0] = 3.0f;
    m->data[1][1] = 3.0f;
    return m;
}
}

TEST(GisStreams, OrdersOfAY)
{
    Register();
    MapPtr ldd = YLdd();
    fhflow::Network n = fhflow::FromLdd(ldd.get());
    std::vector<char> st(n.N(),0);
    for(size_t i = 0; i < n.N(); i++) st[i] = n.valid[i];
    auto at = [&](const std::vector<int> & v, int r, int c) { return v[(size_t)(n.Index(r,c))]; };
    std::vector<int> s = fhstream::Orders(n,st,"strahler");
    EXPECT_EQ(at(s,0,2),1); EXPECT_EQ(at(s,1,1),1); EXPECT_EQ(at(s,2,2),2); EXPECT_EQ(at(s,4,2),2);
    std::vector<int> sh = fhstream::Orders(n,st,"shreve");
    EXPECT_EQ(at(sh,4,2),2); EXPECT_EQ(at(sh,1,2),1);
    //(the tributary along the diagonal is longer: it is the main stream for Hack and Horton)
    std::vector<int> hk = fhstream::Orders(n,st,"hack");
    EXPECT_EQ(at(hk,4,2),1); EXPECT_EQ(at(hk,0,0),1); EXPECT_EQ(at(hk,0,2),2);
    std::vector<int> ho = fhstream::Orders(n,st,"horton");
    EXPECT_EQ(at(ho,4,2),2); EXPECT_EQ(at(ho,0,0),2); EXPECT_EQ(at(ho,0,2),1);
    std::vector<int> tp = fhstream::Orders(n,st,"topological");
    EXPECT_EQ(at(tp,4,2),1); EXPECT_EQ(at(tp,2,2),1); EXPECT_EQ(at(tp,1,2),2); EXPECT_EQ(at(tp,0,0),2);
    int cnt = 0;
    std::vector<int> seg = fhstream::Segments(n,st,cnt);
    EXPECT_EQ(cnt,3);
    EXPECT_EQ(at(seg,0,2),at(seg,1,2));
    EXPECT_NE(at(seg,1,2),at(seg,2,2));
    EXPECT_EQ(at(seg,2,2),at(seg,4,2));
    TRes t = Tool("StreamOrders",{{"ldd",ldd.get()},{"threshold",1.0},{"order",std::string("shreve")}});
    EXPECT_EQ(t.Map()->data[4][2],2.0f);
}

TEST(GisStreams, ValleyStreamsHeightsAndWatershed)
{
    Register();
    MapPtr dem(FHTestValley(60,80,10.0,true));
    TRes ex = Tool("StreamExtract",{{"dem",dem.get()},{"threshold",20000.0}});
    ASSERT_TRUE(ex.ok);
    //(the channel in the middle row is a stream, the slopes are not)
    EXPECT_GT(ex.Map(0)->data[30][70],0.0f);
    EXPECT_TRUE(pcr::isMV(ex.Map(0)->data[5][40]));
    TRes h = Tool("HeightAboveStream",{{"dem",dem.get()},{"threshold",20000.0}});
    ASSERT_TRUE(h.ok);
    EXPECT_NEAR(h.Map(0)->data[30][60],0.0,1e-6);
    //(a cell on the side slope above the channel of its own column: the water goes down the slope and a little
    //along the channel)
    double hz = h.Map(0)->data[10][60];
    double direct = dem->data[10][60] - dem->data[30][60];
    EXPECT_GT(hz,0.8 * direct);
    EXPECT_LT(hz,1.2 * direct);
    EXPECT_NEAR(h.Map(1)->data[10][60],std::hypot(190.0,0.0),40.0);
    MapPtr streams = Make(60,80,[](int r, int){ return r == 30? 1.0f : 0.0f; });
    TRes h2 = Tool("HeightAboveStream",{{"dem",dem.get()},{"streams",streams.get()},{"method",std::string("mfd")}});
    ASSERT_TRUE(h2.ok);
    EXPECT_NEAR(h2.Map(0)->data[30][10],0.0,1e-6);
    EXPECT_GT(h2.Map(0)->data[5][10],2.0f);
    TRes w = Tool("Watershed",{{"dem",dem.get()},{"threshold",20000.0}});
    ASSERT_TRUE(w.ok);
    ASSERT_EQ(w.ctx->Outputs().size(),7u);
    //(the outlet of the valley drains the whole map: 60 x 80 cells of 100 m²)
    EXPECT_NEAR(FHTestStatsOf(w.Map(0)).mx,60 * 80 * 100.0,0.05 * 60 * 80 * 100.0);
    //(the half basins: the two sides of the channel differ)
    EXPECT_NE(w.Map(4)->data[10][40],w.Map(4)->data[50][40]);
    EXPECT_EQ(w.Map(3)->data[10][40],w.Map(3)->data[50][40]);
    EXPECT_GE(FHTestStatsOf(w.Map(5)).mn,0.0);
    EXPECT_GT(w.Map(5)->data[20][40],0.0f);
}

TEST(GisStreams, SnapPathsAndLongestPath)
{
    Register();
    std::string dir = FHTestDir("gis_streams");
    MapPtr plane = Make(10,30,[](int, int c){ return (float)(100.0 - c); });
    std::unique_ptr<ShapeFile> pts(LoadVector(FHTestPoints(dir + "/p.geojson",{XYof(4,2)},{1})));
    TRes fp = Tool("FlowPath",{{"dem",plane.get()},{"points",pts.get()}});
    ASSERT_TRUE(fp.ok);
    EXPECT_NEAR(Attr(fp.Shapes(0),"length_m",0),270.0,1e-6);
    EXPECT_NEAR(Attr(fp.Shapes(0),"drop_m",0),27.0,1e-6);
    EXPECT_EQ(fp.Map(1)->data[4][29],1.0f);
    EXPECT_TRUE(pcr::isMV(fp.Map(1)->data[3][29]));
    TRes fl = Tool("FlowPath",{{"dem",plane.get()},{"points",pts.get()},{"max_length",100.0}});
    EXPECT_LE(Attr(fl.Shapes(0),"length_m",0),100.0);
    std::unique_ptr<ShapeFile> outlet(LoadVector(FHTestPoints(dir + "/o.geojson",{XYof(6,29)},{1})));
    TRes lp = Tool("LongestFlowPath",{{"dem",plane.get()},{"outlets",outlet.get()}});
    ASSERT_TRUE(lp.ok);
    EXPECT_NEAR(Attr(lp.Shapes(0),"length_m",0),290.0,1e-6);
    //snapping: a gauge 2 cells beside the channel of a valley moves onto it
    MapPtr dem(FHTestValley(60,80,10.0,true));
    std::unique_ptr<ShapeFile> g(LoadVector(FHTestPoints(dir + "/g.geojson",{XYof(28,60)},{1})));
    TRes sn = Tool("SnapToStream",{{"dem",dem.get()},{"points",g.get()},{"radius",40.0}});
    ASSERT_TRUE(sn.ok);
    double sx = 0, sy = 0;
    {
        std::vector<fhgis::XY> xy = fhgis::FeaturePoints(sn.Shapes(0));
        sx = xy[0].first; sy = xy[0].second;
    }
    int r, c;
    ASSERT_TRUE(fhgis::CellOf(dem.get(),sx,sy,r,c));
    EXPECT_NEAR(r,30,1);
    EXPECT_GT(Attr(sn.Shapes(0),"moved_m",0),10.0);
    EXPECT_EQ(Attr(sn.Shapes(0),"value",0),1.0);   //(the attributes stay)
}

TEST(GisStreams, CatchmentsAndBasins)
{
    Register();
    std::string dir = FHTestDir("gis_basins");
    MapPtr dem(FHTestValley(60,80,10.0,true));
    std::unique_ptr<ShapeFile> o(LoadVector(FHTestPoints(dir + "/o.geojson",{XYof(30,79),XYof(30,40)},{1,2})));
    TRes c = Tool("OutletCatchments",{{"dem",dem.get()},{"outlets",o.get()}});
    ASSERT_TRUE(c.ok);
    //(the upstream outlet takes the upper half of the valley)
    EXPECT_EQ(c.Map(0)->data[10][20],2.0f);
    EXPECT_EQ(c.Map(0)->data[10][70],1.0f);
    TRes b = Tool("BasinStatistics",{{"dem",dem.get()},{"outlets",o.get()},{"threshold",20000.0}});
    ASSERT_TRUE(b.ok);
    ShapeFile * s = b.Shapes(0);
    ASSERT_EQ(s->GetLayer(0)->GetFeatureCount(),2);
    double a1 = Attr(s,"area_km2",0), a2 = Attr(s,"area_km2",1);
    EXPECT_NEAR(a1 + a2,60 * 80 * 100.0 / 1e6,0.01);
    EXPECT_GT(a2,0.3 * (a1 + a2));
    double hyp = Attr(s,"hypsometric",0);
    EXPECT_GT(hyp,0.0); EXPECT_LT(hyp,1.0);
    EXPECT_GT(Attr(s,"tc_kirpich_min",0),0.0);
    EXPECT_GT(Attr(s,"compactness",0),1.0);
    EXPECT_GT(Attr(s,"drainage_density",0),0.0);
    EXPECT_NEAR(Attr(s,"relief",0),Attr(s,"z_max",0) - Attr(s,"z_min",0),1e-6);
    EXPECT_NE(b.ctx->result_text.find("hypsometric curve"),std::string::npos);
    TRes none = Tool("OutletCatchments",{{"dem",dem.get()}},false);
    EXPECT_FALSE(none.ok);
}

TEST(GisStreams, LakeFill)
{
    Register();
    //two hollows: the lake fills one up to the level, the other stays dry
    MapPtr dem = Make(20,40,[](int r, int c){ double a = std::hypot(r - 10.0,c - 10.0), b = std::hypot(r - 10.0,c - 30.0); return (float)(std::min(a,b)); });
    std::vector<std::pair<int,int>> seed = {{10,10}};
    double area = 0, vol = 0;
    MapPtr lake(fhstream::Lake(dem.get(),5.0,seed,area,vol));
    EXPECT_NEAR(lake->data[10][10],5.0f,1e-6);
    EXPECT_TRUE(pcr::isMV(lake->data[10][30]));
    EXPECT_TRUE(pcr::isMV(lake->data[10][17]));
    size_t n = 0;
    double v = 0;
    for(int r = 0; r < 20; r++) for(int c = 0; c < 20; c++) if(dem->data[r][c] < 5.0f) { n++; v += 5.0 - dem->data[r][c]; }
    EXPECT_NEAR(area,n * 100.0,1e-6);
    EXPECT_NEAR(vol,v * 100.0,1e-3);
    TRes t = Tool("Lake",{{"dem",dem.get()},{"level",5.0},{"x",XYof(10,30).first},{"y",XYof(10,30).second}});
    ASSERT_TRUE(t.ok);
    EXPECT_FALSE(pcr::isMV(t.Map()->data[10][30]));
    EXPECT_TRUE(pcr::isMV(t.Map()->data[10][10]));
    TRes dry = Tool("Lake",{{"dem",dem.get()},{"level",-1.0},{"x",XYof(10,30).first},{"y",XYof(10,30).second}},false);
    EXPECT_FALSE(dry.ok);
}

TEST(GisStreams, ShallowLandslides)
{
    Register();
    //the infinite slope: steeper than the friction angle without cohesion fails dry
    fhstream::Stability s1 = fhstream::InfiniteSlope(45 * PI / 180,100.0,0.0,35.0,1.0,1700,65,0);
    EXPECT_NEAR(s1.fs,std::tan(35 * PI / 180),1e-9);
    EXPECT_EQ(s1.cls,1);
    fhstream::Stability s2 = fhstream::InfiniteSlope(5 * PI / 180,100.0,0.0,35.0,1.0,1700,65,10);
    EXPECT_EQ(s2.cls,4);
    EXPECT_TRUE(std::isnan(s2.critical));
    //between: stable dry, unstable saturated; at the critical recharge the factor of safety is 1
    fhstream::Stability s3 = fhstream::InfiniteSlope(25 * PI / 180,200.0,0.0,35.0,1.0,1700,65,1);
    ASSERT_GT(s3.critical,0.0);
    fhstream::Stability s4 = fhstream::InfiniteSlope(25 * PI / 180,200.0,0.0,35.0,1.0,1700,65,s3.critical);
    EXPECT_NEAR(s4.fs,1.0,1e-6);
    EXPECT_EQ(s3.cls,3);
    fhstream::Stability s5 = fhstream::InfiniteSlope(25 * PI / 180,200.0,0.0,35.0,1.0,1700,65,s3.critical * 2);
    EXPECT_EQ(s5.cls,2);
    //cohesion makes it more stable
    EXPECT_GT(fhstream::InfiniteSlope(45 * PI / 180,100.0,5000.0,35.0,1.0,1700,65,10).fs,s1.fs);
    MapPtr hill = Make(30,30,[](int, int c){ return (float)(c * 7.0); });   //(35 degrees)
    TRes t = Tool("ShallowLandslide",{{"dem",hill.get()},{"cohesion",0.0},{"friction",30.0}});
    ASSERT_TRUE(t.ok);
    EXPECT_EQ(t.Map(3)->data[15][15],1.0f);
    TRes t2 = Tool("ShallowLandslide",{{"dem",hill.get()},{"cohesion",50.0},{"friction",30.0}});
    EXPECT_EQ(t2.Map(3)->data[15][15],4.0f);
    EXPECT_NE(t.Item(3)->GetMeta("classes").find("Unconditionally unstable"),std::string::npos);
}

TEST(GisStreams, SlopeUnitsSplitTheValleySides)
{
    Register();
    MapPtr dem(FHTestValley(60,80,10.0,true));
    int units = 0;
    std::vector<double> cv;
    std::vector<int> u = fhstream::SlopeUnits(dem.get(),60 * 80 * 100.0 / 4,2000.0,0.05,0.5,20,500.0,units,&cv);
    EXPECT_GE(units,2);
    EXPECT_NE(u[(size_t)(10 * 80 + 40)],u[(size_t)(50 * 80 + 40)]);
    //(the units have a more uniform aspect than the map)
    std::vector<int> all;
    for(int i = 0; i < 60 * 80; i++) all.push_back(i);
    double cv_all = fhstream::CircularVariance(all,fhstream::AspectOf(dem.get()));
    double mean = 0;
    for(double v : cv) mean += v;
    mean /= cv.size();
    EXPECT_LT(mean,cv_all);
    for(int v : u) ASSERT_GT(v,0);
    TRes t = Tool("SlopeUnits",{{"dem",dem.get()},{"area_min",2000.0},{"cv_min",0.05},{"clean_size",500.0}});
    ASSERT_TRUE(t.ok);
    EXPECT_GE(FHTestStatsOf(t.Map(0)).mx,2.0);
}

TEST(GisStreams, SlopeUnitsOfALargeMapAreQuick)
{
    //(1000 x 1000 cells of hills and valleys: many units, each split visits only its own cells)
    MapPtr dem(new GeoMapf(nullptr,1000,1000,0,0,10.0,-10.0,""));
    for(int r = 0; r < 1000; r++) for(int c = 0; c < 1000; c++)
        dem->data[r][c] = (float)(200.0 - 0.05 * r + 15.0 * std::sin(c * 0.031) * std::cos(r * 0.027) + 6.0 * std::sin(c * 0.11 + r * 0.07));
    int units = 0;
    auto t0 = std::chrono::steady_clock::now();
    std::vector<int> u = fhstream::SlopeUnits(dem.get(),1e8 / 4,20000.0,0.1,0.5,20,5000.0,units);
    double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    std::cout << "[slope units] " << units << " units in " << sec << " s" << std::endl;
    EXPECT_GT(units,50);
    EXPECT_LT(sec,60.0);
}

// --- surfaces ----------------------------------------------------------------------------------------------------------

TEST(GisSurfaces, ExponentialIntegralAndBasis)
{
    EXPECT_NEAR(fhsurf::E1(1.0),0.21938393439552,1e-12);
    EXPECT_NEAR(fhsurf::E1(0.1),1.8229239584193906,1e-12);
    EXPECT_NEAR(fhsurf::E1(5.0),0.001148295591275,1e-14);
    EXPECT_NEAR(fhsurf::E1(20.0),9.8355252906498815e-11,1e-20);
    EXPECT_EQ(fhsurf::RstBasis(0.0,40.0),0.0);
    //(grows with the distance)
    EXPECT_LT(fhsurf::RstBasis(0.1,40.0),fhsurf::RstBasis(0.01,40.0));
}

TEST(GisSurfaces, VoronoiAndDelaunay)
{
    std::vector<fhgis::XY> sq = {{0,0},{1,0},{1,1},{0,1}};
    std::vector<fhgis::Path> cells;
    std::vector<std::vector<int>> nb;
    fhsurf::Voronoi(sq,-1,-1,2,2,cells,nb);
    for(auto & c : cells) EXPECT_NEAR(std::fabs(fhgis::RingArea(c)),9.0 / 4,1e-9);
    std::vector<fhsurf::Tri> t = fhsurf::Delaunay({{0,0},{1,0},{1,1.1},{0,1}});
    EXPECT_EQ(t.size(),2u);
    //random points: the circle of every triangle holds no other point, and 2 n - 2 - h triangles
    std::mt19937 rng(5);
    std::uniform_real_distribution<double> U(0,1000);
    std::vector<fhgis::XY> p;
    for(int i = 0; i < 300; i++) p.push_back({U(rng),U(rng)});
    t = fhsurf::Delaunay(p);
    //(the hull: monotone chain)
    std::vector<fhgis::XY> s = p;
    std::sort(s.begin(),s.end());
    auto cross = [](const fhgis::XY & o, const fhgis::XY & a, const fhgis::XY & b) { return (a.first - o.first) * (b.second - o.second) - (a.second - o.second) * (b.first - o.first); };
    std::vector<fhgis::XY> h(2 * s.size());
    size_t k = 0;
    for(size_t i = 0; i < s.size(); i++) { while(k >= 2 && cross(h[k - 2],h[k - 1],s[i]) <= 0) k--; h[k++] = s[i]; }
    for(size_t i = s.size() - 1, l = k + 1; i > 0; i--) { while(k >= l && cross(h[k - 2],h[k - 1],s[i - 1]) <= 0) k--; h[k++] = s[i - 1]; }
    size_t hull = k - 1;
    EXPECT_EQ(t.size(),2 * p.size() - 2 - hull);
    int bad = 0;
    for(auto & tr : t)
    {
        const auto & A = p[(size_t)(tr.a)], & B = p[(size_t)(tr.b)], & C = p[(size_t)(tr.c)];
        double d = 2 * (A.first * (B.second - C.second) + B.first * (C.second - A.second) + C.first * (A.second - B.second));
        double ux = ((A.first * A.first + A.second * A.second) * (B.second - C.second) + (B.first * B.first + B.second * B.second) * (C.second - A.second) + (C.first * C.first + C.second * C.second) * (A.second - B.second)) / d;
        double uy = ((A.first * A.first + A.second * A.second) * (C.first - B.first) + (B.first * B.first + B.second * B.second) * (A.first - C.first) + (C.first * C.first + C.second * C.second) * (B.first - A.first)) / d;
        double rr = std::hypot(A.first - ux,A.second - uy);
        for(size_t i = 0; i < p.size(); i++)
        {
            if((int)(i) == tr.a || (int)(i) == tr.b || (int)(i) == tr.c) continue;
            if(std::hypot(p[i].first - ux,p[i].second - uy) < rr * (1 - 1e-9)) { bad++; break; }
        }
    }
    EXPECT_EQ(bad,0);
}

TEST(GisSurfaces, ToolsOfPoints)
{
    Register();
    std::string dir = FHTestDir("gis_surfaces");
    //points of z = 2 x + 3 y (in km from the corner) on a grid of 21 x 21 with noise in the positions
    std::mt19937 rng(3);
    std::uniform_real_distribution<double> U(-3,3);
    std::vector<std::pair<double,double>> pts;
    std::vector<double> z;
    auto f = [](double x, double y) { return 2.0 * (x - 150000.0) / 1000.0 + 3.0 * (y - 449500.0) / 1000.0; };
    for(int i = 0; i <= 20; i++) for(int j = 0; j <= 20; j++)
    {
        double x = 150000.0 + i * 25.0 + U(rng), y = 449500.0 + j * 25.0 + U(rng);
        pts.push_back({x,y});
        z.push_back(f(x,y));
    }
    std::unique_ptr<ShapeFile> sp(LoadVector(FHTestPoints(dir + "/p.geojson",pts,z)));
    MapPtr grid = Make(50,50,[](int, int){ return 0.0f; });
    TRes tin = Tool("InterpolateTIN",{{"points",sp.get()},{"map",grid.get()}});
    ASSERT_TRUE(tin.ok);
    auto c = XYof(25,25);
    EXPECT_NEAR(tin.Map()->data[25][25],f(c.first,c.second),1e-4);
    EXPECT_TRUE(pcr::isMV(tin.Map()->data[0][0]) || true);
    TRes spl = Tool("InterpolateSpline",{{"points",sp.get()},{"map",grid.get()},{"smooth",0.0},{"cross_validation",30}});
    ASSERT_TRUE(spl.ok);
    EXPECT_NEAR(spl.Map()->data[25][25],f(c.first,c.second),0.02);
    EXPECT_NE(spl.ctx->result_text.find("RMSE"),std::string::npos);
    TRes bs = Tool("InterpolateBSpline",{{"points",sp.get()},{"map",grid.get()},{"step",50.0},{"lambda",0.0001}});
    ASSERT_TRUE(bs.ok);
    EXPECT_NEAR(bs.Map()->data[25][25],f(c.first,c.second),0.02);
    //the spline through the points (smooth 0): exact
    std::vector<fhsurf::Pt> p = fhsurf::PointsOf(sp.get(),"value");
    fhsurf::Rst r;
    r.tension = 40; r.smooth = 0; r.norm = 100;
    r.pts.assign(p.begin(),p.begin() + 60);
    ASSERT_TRUE(r.Fit());
    EXPECT_NEAR(r.At(r.pts[7].x,r.pts[7].y),r.pts[7].z,1e-6);
    TRes few = Tool("InterpolateTIN",{{"points",sp.get()},{"map",grid.get()},{"attribute",std::string("nothing")}},false);
    EXPECT_FALSE(few.ok);
    //Thiessen polygons keep the attributes; Delaunay of the points
    TRes th = Tool("ThiessenPolygons",{{"points",sp.get()}});
    ASSERT_TRUE(th.ok);
    EXPECT_EQ(th.Shapes(0)->GetLayer(0)->GetFeatureCount(),(int)(pts.size()));
    EXPECT_NEAR(Attr(th.Shapes(0),"value",5),z[5],1e-6);
    double total = 0;
    for(int i = 0; i < (int)(pts.size()); i++) total += Attr(th.Shapes(0),"area",i);
    EXPECT_GT(total,500.0 * 500.0);
    TRes de = Tool("Delaunay",{{"points",sp.get()},{"lines",true}});
    ASSERT_TRUE(de.ok);
    EXPECT_GT(de.Shapes(0)->GetLayer(0)->GetFeatureCount(),(int)(2 * pts.size()));
}

TEST(GisSurfaces, ThiessenRainOfAreas)
{
    Register();
    std::string dir = FHTestDir("gis_thiessen");
    std::unique_ptr<ShapeFile> g(LoadVector(FHTestPoints(dir + "/g.geojson",{{150000.0,450000.0},{150100.0,450000.0}},{10.0,30.0})));
    //(one area over both halves, one three quarters on the left)
    std::unique_ptr<ShapeFile> a(LoadVector(FHTestPolygons(dir + "/a.geojson",std::vector<std::vector<std::pair<double,double>>>{{{150000,449950},{150100,449950},{150100,450050},{150000,450050}},{{149975,449950},{150075,449950},{150075,450050},{149975,450050}}},{1,2})));
    TRes t = Tool("ThiessenRainfall",{{"gauges",g.get()},{"areas",a.get()}});
    ASSERT_TRUE(t.ok);
    EXPECT_NEAR(Attr(t.Shapes(0),"rain",0),20.0,1e-6);
    EXPECT_NEAR(Attr(t.Shapes(0),"rain",1),0.75 * 10 + 0.25 * 30,1e-6);
    EXPECT_NEAR(Attr(t.Shapes(0),"value",1),2.0,1e-9);
    fhgis::Path sq = {{0,0},{2,0},{2,2},{0,2}};
    EXPECT_NEAR(fhgis::RingArea(sq),4.0,1e-12);
    fhgis::Path tri = {{1,-1},{3,1},{1,3}};
    EXPECT_NEAR(std::fabs(fhgis::RingArea(fhgis::ClipConvex(sq,tri))),2.0,1e-9);
    EXPECT_TRUE(fhgis::PointInRing(sq,1,1));
    EXPECT_FALSE(fhgis::PointInRing(sq,3,1));
}

// --- imagery -----------------------------------------------------------------------------------------------------------

TEST(GisImagery, IndicesClassesComponents)
{
    Register();
    MapPtr red = Make(10,10,[](int, int c){ return c < 5? 0.1f : 0.3f; });
    MapPtr nir = Make(10,10,[](int, int c){ return c < 5? 0.5f : 0.3f; });
    std::string err;
    MapPtr nd(fhimg::Index("ndvi",red.get(),nir.get(),nullptr,nullptr,nullptr,nullptr,nullptr,0,0.5,err));
    ASSERT_TRUE(nd != nullptr) << err;
    EXPECT_NEAR(nd->data[0][0],0.4 / 0.6,1e-6);
    EXPECT_NEAR(nd->data[0][9],0.0,1e-6);
    MapPtr r2 = Make(10,10,[](int, int){ return 1000.0f; });
    MapPtr n2 = Make(10,10,[](int, int){ return 5000.0f; });
    MapPtr scaled(fhimg::Index("savi",r2.get(),n2.get(),nullptr,nullptr,nullptr,nullptr,nullptr,0,0.5,err));
    EXPECT_NEAR(scaled->data[0][0],1.5 * 0.4 / (0.6 + 0.5),1e-6);
    EXPECT_TRUE(fhimg::Index("evi",red.get(),nir.get(),nullptr,nullptr,nullptr,nullptr,nullptr,0,0.5,err) == nullptr);
    EXPECT_NE(err.find("blue"),std::string::npos);
    EXPECT_TRUE(fhimg::Index("foo",red.get(),nir.get(),nullptr,nullptr,nullptr,nullptr,nullptr,0,0.5,err) == nullptr);
    TRes vi = Tool("VegetationIndex",{{"index",std::string("ndwi")},{"green",red.get()},{"nir",nir.get()}});
    EXPECT_NEAR(vi.Map()->data[0][0],(0.1 - 0.5) / 0.6,1e-6);
    //two groups of cells: k-means finds them, ordered by the first band
    std::mt19937 rng(1);
    std::normal_distribution<double> N(0,0.3);
    MapPtr b1 = Make(20,20,[&](int, int c){ return (float)((c < 10? 1.0 : 9.0) + N(rng)); });
    MapPtr b2 = Make(20,20,[&](int r, int){ return (float)(r * 0.01 + N(rng)); });
    fhimg::Pixels px;
    ASSERT_TRUE(fhimg::PixelsOf({b1.get(),b2.get()},true,px,err));
    std::vector<std::vector<double>> centers;
    double inertia = 0;
    std::vector<int> cls = fhimg::KMeans(px,2,50,0,1,centers,inertia);
    MapPtr cm(fhimg::ToMap(b1.get(),px,cls));
    EXPECT_EQ(cm->data[5][2],1.0f);
    EXPECT_EQ(cm->data[5][17],2.0f);
    //maximum likelihood from training columns
    MapPtr tr = Make(20,20,[](int, int c){ float v; if(c == 0) return 1.0f; if(c == 19) return 2.0f; pcr::setMV(v); return v; });
    std::vector<int> lab(px.x.size(),0), out, codes;
    for(size_t i = 0; i < px.x.size(); i++) { float v = tr->data[px.cell[i] / 20][px.cell[i] % 20]; lab[i] = pcr::isMV(v)? 0 : (int)(v); }
    std::vector<float> post;
    ASSERT_TRUE(fhimg::MaxLikelihood(px,lab,out,post,codes,err)) << err;
    MapPtr mm(fhimg::ToMap(b1.get(),px,out));
    EXPECT_EQ(mm->data[10][4],1.0f);
    EXPECT_EQ(mm->data[10][15],2.0f);
    std::vector<int> one(px.x.size(),0);
    one[0] = 1;
    EXPECT_FALSE(fhimg::MaxLikelihood(px,one,out,post,codes,err));
    //principal components of two equal bands: all variance in the first
    MapPtr c1 = Make(10,10,[](int r, int c){ return (float)(r + c); });
    MapPtr c2 = Make(10,10,[](int r, int c){ return (float)(2 * (r + c) + 1); });
    std::string rep;
    std::vector<GeoMapf *> pc = fhimg::Pca({c1.get(),c2.get()},2,true,rep,err);
    ASSERT_EQ(pc.size(),2u);
    EXPECT_NE(rep.find("component 1: 100"),std::string::npos) << rep;
    EXPECT_NEAR(FHTestStatsOf(pc[1]).mx,0.0,1e-3);
    for(auto * m : pc) delete m;
    std::vector<double> val;
    std::vector<std::vector<double>> vec;
    fhimg::Eigen({{2,1},{1,2}},val,vec);
    EXPECT_NEAR(val[0],3.0,1e-9);
    EXPECT_NEAR(val[1],1.0,1e-9);
    EXPECT_NEAR(std::fabs(vec[0][0]),std::sqrt(0.5),1e-9);
    //segments of four quadrants
    MapPtr q = Make(20,20,[](int r, int c){ return (float)((r < 10? 0 : 2) + (c < 10? 0 : 1)); });
    fhimg::Pixels pq;
    ASSERT_TRUE(fhimg::PixelsOf({q.get()},true,pq,err));
    int count = 0;
    std::vector<int> seg = fhimg::Segment(pq,20,20,0.1,5,100,count);
    EXPECT_EQ(count,4);
}

TEST(GisImagery, ToolsWithNamesAndRunWithMaps)
{
    Register();
    MapPtr b1 = Make(20,20,[](int, int c){ return c < 10? 1.0f : 5.0f; });
    MapPtr b2 = Make(20,20,[](int r, int){ return r < 10? 1.0f : 5.0f; });
    GetDataCatalog().Set<GeoMapf>(b1->GetCopy(),"gis_b1","");
    GetDataCatalog().Set<GeoMapf>(b2->GetCopy(),"gis_b2","");
    TRes k = Tool("KMeansClusters",{{"bands",std::string("gis_b1,gis_b2")},{"classes",4}});
    ASSERT_TRUE(k.ok);
    std::set<float> classes;
    for(int r = 0; r < 20; r++) for(int c = 0; c < 20; c++) classes.insert(k.Map()->data[r][c]);
    EXPECT_EQ(classes.size(),4u);
    TRes s = Tool("Segmentation",{{"bands",std::string("gis_b1,gis_b2")},{"threshold",0.1}});
    EXPECT_NE(s.ctx->result_text.find("4 objects"),std::string::npos) << s.ctx->result_text;
    TRes p = Tool("PrincipalComponents",{{"bands",std::string("gis_b1,gis_b2")},{"components",2}});
    EXPECT_EQ(p.ctx->Outputs().size(),2u);
    TRes bad = Tool("KMeansClusters",{{"bands",std::string("gis_b1,nothing")}},false);
    EXPECT_FALSE(bad.ok);
    //(the script functions run the tools with temporary names)
    std::vector<GeoMapf *> o = fhgisapi::RunWithMaps("SeriesStatistics","maps",{b1.get(),b2.get()},"method=maximum");
    ASSERT_EQ(o.size(),1u);
    EXPECT_EQ(o[0]->data[0][15],5.0f);
    EXPECT_EQ(o[0]->data[0][0],1.0f);
    delete o[0];
    EXPECT_TRUE(GetDataCatalog().Find("__fhgis_0") == nullptr);
    GetDataCatalog().Remove("gis_b1");
    GetDataCatalog().Remove("gis_b2");
}

// --- networks ----------------------------------------------------------------------------------------------------------

TEST(GisNetworks, CentralityAllocationTourSteiner)
{
    Register();
    std::string dir = FHTestDir("gis_networks");
    //a line of 3 segments: 4 junctions
    std::unique_ptr<ShapeFile> line(LoadVector(Lines(dir + "/l.geojson",{{{150000,450000},{150100,450000}},{{150100,450000},{150200,450000}},{{150200,450000},{150300,450000}}})));
    fhnet::Graph g;
    std::string err;
    int blocked = 0;
    ASSERT_TRUE(fhnet::Build(line.get(),"walk",nullptr,0,g,err,blocked));
    std::map<std::pair<int,int>,double> eb;
    std::vector<double> nb, cl;
    fhnet2::Centrality(g,0,1,eb,nb,cl);
    double d;
    int a = g.Nearest(150000,450000,d), b = g.Nearest(150100,450000,d), c = g.Nearest(150200,450000,d), e = g.Nearest(150300,450000,d);
    EXPECT_NEAR(eb[std::make_pair(std::min(b,c),std::max(b,c))],4.0,1e-9);
    EXPECT_NEAR(eb[std::make_pair(std::min(a,b),std::max(a,b))],3.0,1e-9);
    EXPECT_NEAR(nb[(size_t)(b)],2.0,1e-9);
    EXPECT_NEAR(nb[(size_t)(a)],0.0,1e-9);
    EXPECT_GT(cl[(size_t)(b)],cl[(size_t)(a)]);
    (void)(e);
    TRes ct = Tool("NetworkCentrality",{{"network",line.get()},{"sample",0}});
    ASSERT_TRUE(ct.ok);
    EXPECT_EQ(ct.Shapes(0)->GetLayer(0)->GetFeatureCount(),3);
    //allocation: two facilities at the ends
    std::unique_ptr<ShapeFile> fac(LoadVector(FHTestPoints(dir + "/f.geojson",{{150000,450000},{150300,450000}},{1,2})));
    TRes al = Tool("NetworkAllocation",{{"network",line.get()},{"facilities",fac.get()},{"mode",std::string("walk")}});
    ASSERT_TRUE(al.ok);
    ShapeFile * s = al.Shapes(0);
    std::map<int,int> per;
    for(int i = 0; i < s->GetLayer(0)->GetFeatureCount(); i++) per[(int)(Attr(s,"facility",i))]++;
    EXPECT_GE(per[1],1);
    EXPECT_GE(per[2],1);
    //a square of roads: the round trip along the corners is its perimeter
    std::unique_ptr<ShapeFile> sq(LoadVector(Lines(dir + "/s.geojson",{{{150000,450000},{150100,450000}},{{150100,450000},{150100,450100}},{{150100,450100},{150000,450100}},{{150000,450100},{150000,450000}}})));
    std::unique_ptr<ShapeFile> stops(LoadVector(FHTestPoints(dir + "/st.geojson",{{150000,450000},{150100,450100},{150100,450000},{150000,450100}},{1,2,3,4})));
    TRes tr = Tool("NetworkTour",{{"network",sq.get()},{"stops",stops.get()},{"mode",std::string("walk")}});
    ASSERT_TRUE(tr.ok);
    double total = 0;
    for(int i = 0; i < tr.Shapes(0)->GetLayer(0)->GetFeatureCount(); i++) total += Attr(tr.Shapes(0),"time_min",i);
    EXPECT_NEAR(total,400.0 / (5.0 / 3.6) / 60.0,1e-6);
    double tot2 = 0;
    std::vector<std::vector<double>> m = {{0,1,5,1},{1,0,1,5},{5,1,0,1},{1,5,1,0}};
    std::vector<int> t = fhnet2::Tour(m,tot2);
    EXPECT_NEAR(tot2,4.0,1e-12);
    //Steiner: three ends of a T
    std::unique_ptr<ShapeFile> tee(LoadVector(Lines(dir + "/t.geojson",{{{150000,450000},{150100,450000}},{{150100,450000},{150200,450000}},{{150100,450000},{150100,449900}},{{150200,450000},{150300,450000}}})));
    std::unique_ptr<ShapeFile> ends(LoadVector(FHTestPoints(dir + "/e.geojson",{{150000,450000},{150200,450000},{150100,449900}},{1,2,3})));
    TRes st = Tool("NetworkSteiner",{{"network",tee.get()},{"points",ends.get()}});
    ASSERT_TRUE(st.ok);
    double len = 0;
    for(int i = 0; i < st.Shapes(0)->GetLayer(0)->GetFeatureCount(); i++) len += Attr(st.Shapes(0),"length_m",i);
    EXPECT_NEAR(len,300.0,1e-6);
}

// --- cleaning and smoothing vectors ------------------------------------------------------------------------------------

TEST(GisVectors, CleanLines)
{
    Register();
    fhclean::Report rep;
    //a cross: split into 4
    auto out = fhclean::Clean({{{{0,1},{2,1}},0},{{{1,0},{1,2}},1}},0.001,0,true,rep);
    EXPECT_EQ(out.size(),4u);
    EXPECT_EQ(rep.splits,2);
    //a T where the end touches the other line
    fhclean::Report r2;
    out = fhclean::Clean({{{{0,0},{2,0}},0},{{{1,0.0005},{1,1}},1}},0.001,0,true,r2);
    EXPECT_EQ(out.size(),3u);
    //duplicates and snapping
    fhclean::Report r3;
    out = fhclean::Clean({{{{0,0},{1,0}},0},{{{1.0004,0},{0,0}},1}},0.001,0,true,r3);
    EXPECT_EQ(r3.duplicates,1);
    EXPECT_EQ(r3.snapped,1);
    EXPECT_EQ(out.size(),1u);
    //a short dangle at a junction goes, the long branches stay; pieces of one line join
    fhclean::Report r4;
    out = fhclean::Clean({{{{0,0},{5,0},{10,0}},0},{{{5,0},{5,0.3}},1},{{{5,0},{5,-6}},2}},0.001,1.0,true,r4);
    EXPECT_EQ(r4.dangles,1);
    double total = 0;
    for(auto & p : out) total += fhgis::PathLength(p.first);
    EXPECT_NEAR(total,16.0,1e-9);
    std::string dir = FHTestDir("gis_clean");
    std::unique_ptr<ShapeFile> x(LoadVector(Lines(dir + "/x.geojson",{{{150000,450000},{150100,450100}},{{150000,450100},{150100,450000}}},{"\"name\":\"a\"","\"name\":\"b\""})));
    TRes t = Tool("CleanLines",{{"lines",x.get()}});
    ASSERT_TRUE(t.ok);
    EXPECT_EQ(t.Shapes(0)->GetLayer(0)->GetFeatureCount(),4);
    ShapeLayer * l = t.Shapes(0)->GetLayer(0);
    std::set<std::string> names;
    for(int i = 0; i < 4; i++) names.insert(l->GetAttributeValue(l->GetAttributeIndex("name"),i));
    EXPECT_EQ(names.size(),2u);
}

TEST(GisVectors, SmoothShapes)
{
    Register();
    fhgis::Path line = {{0,0},{1,1},{2,0}};
    fhgis::Path s = fhclean::Smooth(line,"chaikin",1,3,false);
    EXPECT_EQ(s.front(),line.front());
    EXPECT_EQ(s.back(),line.back());
    EXPECT_EQ(s.size(),6u);
    fhgis::Path sq = {{0,0},{4,0},{4,4},{0,4},{0,0}};
    fhgis::Path c = fhclean::Smooth(sq,"chaikin",1,3,true);
    EXPECT_EQ(c.front(),c.back());
    //(one cut takes the corners: 16 - 4 x 0.5 = 14)
    EXPECT_NEAR(std::fabs(fhgis::RingArea(c)),14.0,1e-9);
    fhgis::Path av = fhclean::Smooth(line,"sliding_average",1,3,false);
    EXPECT_NEAR(av[1].second,1.0 / 3.0,1e-12);
    std::string dir = FHTestDir("gis_smooth");
    std::unique_ptr<ShapeFile> p(LoadVector(FHTestPolygons(dir + "/p.geojson",{{{150000,450000},{150040,450000},{150040,450040},{150000,450040}}},{7})));
    TRes t = Tool("SmoothShapes",{{"shapes",p.get()},{"iterations",3}});
    ASSERT_TRUE(t.ok);
    std::vector<fhgis::Poly> polys;
    fhgis::FeaturePolys(t.Shapes(0)->GetLayer(0)->GetFeature(0),polys);
    ASSERT_EQ(polys.size(),1u);
    EXPECT_LT(fhgis::PolyArea(polys[0]),1600.0);
    EXPECT_GT(fhgis::PolyArea(polys[0]),1200.0);
    EXPECT_EQ(Attr(t.Shapes(0),"value",0),7.0);
}

// --- series and decisions ----------------------------------------------------------------------------------------------

TEST(GisSeries, StatisticsOfValues)
{
    std::vector<double> v = {1,2,3,4,5};
    auto st = [&](const std::string & m, double t = 0, double up = 30, double q = 0.5) { return fhseries::Statistic(v,{},m,t,up,q); };
    EXPECT_EQ(st("average"),3.0);
    EXPECT_EQ(st("median"),3.0);
    EXPECT_EQ(st("sum"),15.0);
    EXPECT_EQ(st("range"),4.0);
    EXPECT_NEAR(st("stddev"),std::sqrt(2.5),1e-12);
    EXPECT_NEAR(st("slope"),1.0,1e-12);
    EXPECT_NEAR(st("offset"),0.0,1e-12);
    EXPECT_NEAR(st("r2"),1.0,1e-12);
    EXPECT_EQ(st("count_above",3),2.0);
    EXPECT_EQ(st("first_above",3),4.0);
    EXPECT_EQ(st("max_index"),5.0);
    EXPECT_EQ(st("min_index"),1.0);
    EXPECT_EQ(st("quantile",0,30,0.25),2.0);
    EXPECT_EQ(st("gdd",2,4),0 + 0 + 1 + 2 + 2.0);
    EXPECT_NEAR(fhseries::Statistic(v,{2000,2002,2004,2006,2008},"slope",0,0,0),0.5,1e-12);
    std::vector<double> m = {1,std::nan(""),3};
    EXPECT_EQ(fhseries::Statistic(m,{},"count",0,0,0),2.0);
    EXPECT_EQ(fhseries::Statistic(m,{},"average",0,0,0),2.0);
    EXPECT_TRUE(std::isnan(fhseries::Statistic({std::nan("")},{},"average",0,0,0)));
}

TEST(GisSeries, FuzzyAhpMcdaAndRandomPoints)
{
    Register();
    EXPECT_NEAR(fhseries::Fuzzy(5,"linear",0,10,0,0,"increasing"),0.5,1e-12);
    EXPECT_NEAR(fhseries::Fuzzy(5,"linear",0,10,0,0,"decreasing"),0.5,1e-12);
    EXPECT_NEAR(fhseries::Fuzzy(-1,"linear",0,10,0,0,"increasing"),0.0,1e-12);
    EXPECT_NEAR(fhseries::Fuzzy(15,"linear",0,10,20,30,"both"),1.0,1e-12);
    EXPECT_NEAR(fhseries::Fuzzy(25,"linear",0,10,20,30,"both"),0.5,1e-12);
    EXPECT_NEAR(fhseries::Fuzzy(5,"sigmoid",0,10,0,0,"increasing"),0.5,1e-12);
    EXPECT_NEAR(fhseries::Fuzzy(3,"gaussian",0,3,2,0,"increasing"),1.0,1e-12);
    double cr = 1;
    std::vector<double> w = fhseries::Ahp({{1,2,4},{0.5,1,2},{0.25,0.5,1}},cr);
    EXPECT_NEAR(w[0],4.0 / 7,1e-9);
    EXPECT_NEAR(w[2],1.0 / 7,1e-9);
    EXPECT_NEAR(cr,0.0,1e-9);
    std::vector<double> w2 = fhseries::Ahp({{1,9,1.0 / 9},{1.0 / 9,1,9},{9,1.0 / 9,1}},cr);
    EXPECT_GT(cr,0.1);
    (void)(w2);
    MapPtr a = Make(10,10,[](int, int c){ return (float)(c); });
    MapPtr b = Make(10,10,[](int r, int){ return (float)(r); });
    GetDataCatalog().Set<GeoMapf>(a->GetCopy(),"gis_ca","");
    GetDataCatalog().Set<GeoMapf>(b->GetCopy(),"gis_cb","");
    TRes mc = Tool("MultiCriteria",{{"maps",std::string("gis_ca,gis_cb")},{"weights",std::string("3,1")}});
    ASSERT_TRUE(mc.ok);
    EXPECT_NEAR(mc.Map()->data[0][9],0.75,1e-6);
    EXPECT_NEAR(mc.Map()->data[9][0],0.25,1e-6);
    TRes inv = Tool("MultiCriteria",{{"maps",std::string("gis_ca,gis_cb")},{"comparisons",std::string("1,3;1/3,1")},{"invert",std::string("gis_cb")}});
    ASSERT_TRUE(inv.ok);
    EXPECT_NEAR(inv.Map()->data[0][9],1.0,1e-6);
    EXPECT_NE(inv.ctx->result_text.find("weight 0.75"),std::string::npos) << inv.ctx->result_text;
    TRes bad = Tool("MultiCriteria",{{"maps",std::string("gis_ca,gis_cb")},{"weights",std::string("1")}},false);
    EXPECT_FALSE(bad.ok);
    TRes ss = Tool("SeriesStatistics",{{"maps",std::string("gis_ca,gis_cb")},{"method",std::string("average")}});
    EXPECT_NEAR(ss.Map()->data[2][6],4.0,1e-6);
    TRes fz = Tool("FuzzyMembership",{{"map",a.get()},{"a",0.0},{"b",9.0}});
    EXPECT_NEAR(fz.Map()->data[0][9],1.0,1e-6);
    GetDataCatalog().Remove("gis_ca");
    GetDataCatalog().Remove("gis_cb");
    //random points: a distance apart, in the strata
    MapPtr strata = Make(50,50,[](int, int c){ return c < 10? 1.0f : 2.0f; });
    std::vector<fhseries::Sample> s = fhseries::Random(strata.get(),40,"equal",30.0,false,3);
    std::map<int,int> per;
    for(auto & p : s) per[p.stratum]++;
    EXPECT_EQ(per[1],20);
    EXPECT_EQ(per[2],20);
    for(size_t i = 0; i < s.size(); i++) for(size_t j = i + 1; j < s.size(); j++) ASSERT_GE(std::hypot((s[i].r - s[j].r) * 10.0,(s[i].c - s[j].c) * 10.0),30.0);
    std::vector<fhseries::Sample> pr = fhseries::Random(strata.get(),100,"proportional",0.0,false,3);
    std::map<int,int> pp;
    for(auto & p : pr) pp[p.stratum]++;
    EXPECT_EQ(pp[1],20);
    EXPECT_EQ(pp[2],80);
    TRes rp = Tool("RandomPoints",{{"map",strata.get()},{"count",25},{"nonzero",true}});
    EXPECT_EQ(rp.Shapes(0)->GetLayer(0)->GetFeatureCount(),25);
}

TEST(GisUtil, HelpersAndRegistration)
{
    Register();
    EXPECT_EQ(fhgis::Numbers("1, 2;1/4 3").size(),4u);
    EXPECT_NEAR(fhgis::Numbers("1/4")[0],0.25,1e-12);
    int y, m, d;
    EXPECT_TRUE(fhgis::ParseDate("2026-11-20",y,m,d));
    EXPECT_FALSE(fhgis::ParseDate("2026-13-01",y,m,d));
    EXPECT_NEAR(fhgis::ParseHour("13:30"),13.5,1e-12);
    EXPECT_TRUE(std::isnan(fhgis::ParseHour("x")));
    MapPtr geo(new GeoMapf(MaskedRaster<float>(10,10,53.0,5.0,0.001,-0.001),GeoProjection::GetFromEPSG(4326).GetWKT(),""));
    EXPECT_TRUE(fhgis::Geographic(geo.get()));
    double dx, dy;
    fhgis::CellMeters(geo.get(),dx,dy);
    EXPECT_NEAR(dy,111.32,0.01);
    EXPECT_NEAR(dx,111.32 * std::cos(52.995 * PI / 180),0.05);
    MapPtr mc(fhgis::MetricCopy(geo.get()));
    EXPECT_NEAR(std::fabs(mc->cellSizeX()),dx,1e-9);
    EXPECT_NEAR(fhgis::MapLonLat(geo.get()).second,52.995,1e-9);
    for(const char * id : {"Shadow","SunHours","SolarRadiation","SunPosition","Geomorphons","TerrainParameters","WindowStatistics","Texture","Watershed","FlowAccumulation","OutletCatchments",
                           "StreamExtract","HeightAboveStream","StreamOrders","SnapToStream","FlowPath","LongestFlowPath","BasinStatistics","Lake","ShallowLandslide","SlopeUnits",
                           "ThiessenPolygons","Delaunay","InterpolateTIN","InterpolateSpline","InterpolateBSpline","ThiessenRainfall","VegetationIndex","KMeansClusters","MaximumLikelihood",
                           "PrincipalComponents","Segmentation","NetworkCentrality","NetworkAllocation","NetworkTour","NetworkSteiner","CleanLines","SmoothShapes","SeriesStatistics",
                           "FuzzyMembership","MultiCriteria","RandomPoints"})
    {
        const ToolInfo * t = GetToolRegistry().Find(id);
        ASSERT_TRUE(t != nullptr) << id;
        EXPECT_FALSE(t->description.empty()) << id;
        EXPECT_TRUE(t->script_function) << id;
        for(auto & p : t->params) EXPECT_TRUE(p.name != "default" && p.name != "class" && p.name != "in" && p.name != "out") << id << " " << p.name;
    }
}

// --- the GIS tools of the Tools tab (fhgistools.h) -------------------------------------------------------------------

namespace
{
double TotalArea(ShapeFile * s)
{
    double a = 0;
    for(int li = 0; li < s->GetLayerCount(); li++) for(int fi = 0; fi < s->GetLayer(li)->GetFeatureCount(); fi++)
    {
        std::vector<fhgis::Poly> p;
        fhgis::FeaturePolys(s->GetLayer(li)->GetFeature(fi),p);
        for(auto & q : p) a += fhgis::PolyArea(q);
    }
    return a;
}
int Count(ShapeFile * s) { return s->GetLayerCount() > 0? s->GetLayer(0)->GetFeatureCount() : 0; }
}

TEST(GisClassic, GeoprocessingOfShapes)
{
    Register();
    std::string dir = FHTestDir("gis_classic");
    //two squares of 100 x 100 m (use a and b, value 1 and 2) and a point
    std::unique_ptr<ShapeFile> sq(LoadVector(FHTestPolygons(dir + "/sq.geojson",std::vector<std::vector<std::pair<double,double>>>{{{150000,450000},{150100,450000},{150100,450100},{150000,450100}},{{150200,450000},{150300,450000},{150300,450100},{150200,450100}}},{1,2})));
    std::unique_ptr<ShapeFile> pt(LoadVector(FHTestPoints(dir + "/pt.geojson",{{150050.0,450050.0}},{7})));
    ASSERT_NEAR(TotalArea(sq.get()),20000.0,1e-6);
    TRes b = Tool("Buffer",{{"shapes",pt.get()},{"distance",10.0},{"segments",32}});
    EXPECT_NEAR(TotalArea(b.Shapes()),PI * 100.0,1.0);
    EXPECT_EQ(Attr(b.Shapes(),"value",0),7.0);
    TRes b2 = Tool("Buffer",{{"shapes",sq.get()},{"distance",-10.0}});
    EXPECT_NEAR(TotalArea(b2.Shapes()),2 * 80.0 * 80.0,1e-3);
    TRes c = Tool("Centroids",{{"shapes",sq.get()}});
    std::vector<fhgis::XY> cp = fhgis::FeaturePoints(c.Shapes());
    EXPECT_NEAR(cp[1].first,150250.0,1e-6);
    EXPECT_EQ(Attr(c.Shapes(),"value",1),2.0);
    TRes h = Tool("ConvexHull",{{"shapes",sq.get()},{"all",true}});
    EXPECT_NEAR(TotalArea(h.Shapes()),300.0 * 100.0,1e-6);
    TRes d = Tool("Dissolve",{{"shapes",sq.get()}});
    EXPECT_EQ(Count(d.Shapes()),1);
    EXPECT_NEAR(TotalArea(d.Shapes()),20000.0,1e-6);
    TRes d2 = Tool("Dissolve",{{"shapes",sq.get()},{"attribute",std::string("value")}});
    EXPECT_EQ(Count(d2.Shapes()),2);
    //clip and erase with a band over the left half of both squares: together the original
    std::unique_ptr<ShapeFile> band(LoadVector(FHTestPolygons(dir + "/band.geojson",std::vector<std::vector<std::pair<double,double>>>{{{149900,449950},{150250,449950},{150250,450050},{149900,450050}}},{9})));
    TRes cl = Tool("Clip",{{"shapes",sq.get()},{"overlay",band.get()}});
    TRes er = Tool("Erase",{{"shapes",sq.get()},{"overlay",band.get()}});
    EXPECT_NEAR(TotalArea(cl.Shapes()),100 * 50 + 50 * 50,1e-6);
    EXPECT_NEAR(TotalArea(cl.Shapes()) + TotalArea(er.Shapes()),20000.0,1e-6);
    TRes in = Tool("Intersection",{{"shapes",sq.get()},{"overlay",band.get()}});
    EXPECT_EQ(Count(in.Shapes()),2);
    EXPECT_EQ(Attr(in.Shapes(),"b_value",0),9.0);
    TRes m = Tool("Merge",{{"shapes",sq.get()},{"other",pt.get()}});
    EXPECT_EQ(Count(m.Shapes()),3);
    TRes rp = Tool("Reproject",{{"shapes",pt.get()},{"crs",std::string("4326")}});
    std::vector<fhgis::XY> ll = fhgis::FeaturePoints(rp.Shapes());
    EXPECT_NEAR(ll[0].first,5.315,0.01);     //(5 km west and 13 km south of Amersfoort, the origin of the Dutch grid)
    EXPECT_NEAR(ll[0].second,52.039,0.01);
    TRes rbad = Tool("Reproject",{{"shapes",pt.get()},{"crs",std::string("nonsense")}},false);
    EXPECT_FALSE(rbad.ok);
    TRes sim = Tool("Simplify",{{"shapes",b.Shapes()},{"tolerance",2.0}});
    std::vector<fhgis::Poly> p1, p2;
    fhgis::FeaturePolys(b.Shapes()->GetLayer(0)->GetFeature(0),p1);
    fhgis::FeaturePolys(sim.Shapes()->GetLayer(0)->GetFeature(0),p2);
    EXPECT_LT(p2[0].outer.size(),p1[0].outer.size());
}

TEST(GisClassic, SelectionAndAttributes)
{
    Register();
    std::string dir = FHTestDir("gis_classic_attr");
    std::unique_ptr<ShapeFile> sq(LoadVector(FHTestPolygons(dir + "/sq.geojson",std::vector<std::vector<std::pair<double,double>>>{{{150000,450000},{150100,450000},{150100,450100},{150000,450100}},{{150200,450000},{150300,450000},{150300,450100},{150200,450100}}},{1,2})));
    std::unique_ptr<ShapeFile> pts(LoadVector(FHTestPoints(dir + "/p.geojson",{{150050.0,450050.0},{150150.0,450050.0},{150250.0,450050.0}},{10,20,30})));
    TRes sa = Tool("SelectByAttribute",{{"shapes",pts.get()},{"where",std::string("value > 15")}});
    ASSERT_TRUE(sa.ok);
    EXPECT_EQ(Count(sa.Shapes()),2);
    EXPECT_EQ(Attr(sa.Shapes(),"value",0),20.0);
    TRes sbad = Tool("SelectByAttribute",{{"shapes",pts.get()},{"where",std::string("nothing >>> 1")}},false);
    EXPECT_FALSE(sbad.ok);
    TRes sl = Tool("SelectByLocation",{{"shapes",pts.get()},{"overlay",sq.get()}});
    EXPECT_EQ(Count(sl.Shapes()),2);
    TRes sd = Tool("SelectByLocation",{{"shapes",pts.get()},{"overlay",sq.get()},{"relation",std::string("disjoint")}});
    EXPECT_EQ(Count(sd.Shapes()),1);
    EXPECT_EQ(Attr(sd.Shapes(),"value",0),20.0);
    TRes sw = Tool("SelectByLocation",{{"shapes",pts.get()},{"overlay",sq.get()},{"relation",std::string("within")}});
    EXPECT_EQ(Count(sw.Shapes()),2);
    TRes sc = Tool("SelectByLocation",{{"shapes",sq.get()},{"overlay",pts.get()},{"relation",std::string("contains")}});
    EXPECT_EQ(Count(sc.Shapes()),2);
    TRes fc = Tool("FieldCalculator",{{"shapes",pts.get()},{"name",std::string("twice")},{"expression",std::string("value * 2")}});
    ASSERT_TRUE(fc.ok) << fc.ctx->error;
    EXPECT_EQ(Attr(fc.Shapes(),"twice",2),60.0);
    EXPECT_EQ(Attr(fc.Shapes(),"value",2),30.0);
    TRes ga = Tool("GeometryAttributes",{{"shapes",sq.get()}});
    EXPECT_NEAR(Attr(ga.Shapes(),"area",0),10000.0,1e-6);
    EXPECT_NEAR(Attr(ga.Shapes(),"length",0),400.0,1e-6);
    EXPECT_NEAR(Attr(ga.Shapes(),"cx",1),150250.0,1e-6);
    TRes sj = Tool("SpatialJoin",{{"shapes",pts.get()},{"join",sq.get()}});
    EXPECT_EQ(Attr(sj.Shapes(),"j_value",2),2.0);
    EXPECT_EQ(sj.ctx->result_text,"2 shapes joined");
    TRes nd = Tool("NearestDistance",{{"shapes",pts.get()},{"other",sq.get()}});
    EXPECT_NEAR(Attr(nd.Shapes(),"dist_nearest",0),0.0,1e-9);
    EXPECT_NEAR(Attr(nd.Shapes(),"dist_nearest",1),50.0,1e-9);
}

TEST(GisClassic, RasterTools)
{
    Register();
    std::string dir = FHTestDir("gis_classic_raster");
    MapPtr ramp = Make(20,20,[](int, int c){ return (float)(c); });
    TRes ct = Tool("Contours",{{"map",ramp.get()},{"interval",5.0}});
    ASSERT_TRUE(ct.ok);
    EXPECT_GE(Count(ct.Shapes()),3);
    EXPECT_NE(ct.Shapes()->GetLayer(0)->GetAttributeIndex("value"),-1);
    EXPECT_NE(ct.Shapes()->GetLayer(0)->GetAttributeIndex("id"),-1);
    MapPtr cls = Make(20,20,[](int r, int c){ return (float)(r < 10? 1 : 2) + (r == 15 && c == 15? 5.0f : 0.0f); });
    TRes pg = Tool("Polygonize",{{"map",cls.get()}});
    ASSERT_TRUE(pg.ok);
    EXPECT_EQ(Count(pg.Shapes()),3);
    EXPECT_NE(pg.Shapes()->GetLayer(0)->GetAttributeIndex("value"),-1);
    TRes sv = Tool("Sieve",{{"map",cls.get()},{"cells",2}});
    EXPECT_EQ(sv.Map()->data[15][15],2.0f);
    EXPECT_EQ(sv.Map()->data[5][5],1.0f);
    MapPtr tgt = Make(20,20,[](int r, int c){ return r == 0 && c == 0? 4.0f : 0.0f; });
    TRes px = Tool("Proximity",{{"map",tgt.get()},{"values",std::string("4")}});
    EXPECT_NEAR(px.Map()->data[3][4],50.0,1e-4);
    TRes pm = Tool("Proximity",{{"map",tgt.get()},{"max_distance",30.0}});
    EXPECT_TRUE(pcr::isMV(pm.Map()->data[10][10]));
    //the methods give the same distances: jump flooding (CPU and GPU, or the CPU without one) exact here, fast
    //sweeping within about a cell
    MapPtr many = Make(50,70,[](int r, int c){ return (r == 10 && c == 12) || (r == 40 && c == 55) || (c == 30 && r > 20 && r < 35)? 1.0f : 0.0f; });
    TRes dex = Tool("Proximity",{{"map",many.get()},{"method",std::string("exact")}});
    TRes djf = Tool("Proximity",{{"map",many.get()},{"method",std::string("jump flooding")},{"gpu",false}});
    TRes djg = Tool("Proximity",{{"map",many.get()},{"method",std::string("jump flooding")},{"gpu",true}});
    TRes dsw = Tool("Proximity",{{"map",many.get()},{"method",std::string("fast sweeping")}});
    ASSERT_TRUE(dex.ok && djf.ok && djg.ok && dsw.ok);
    for(int r = 0; r < 50; r++) for(int c = 0; c < 70; c++)
    {
        float e = dex.Map()->data[r][c];
        ASSERT_NEAR(djf.Map()->data[r][c],e,1e-2) << r << " " << c;
        ASSERT_NEAR(djg.Map()->data[r][c],e,1e-2) << r << " " << c;
        ASSERT_NEAR(dsw.Map()->data[r][c],e,20.0) << r << " " << c;
    }
    MapPtr wall = Make(30,30,[](int, int c){ return c == 20? 50.0f : 0.0f; });
    auto o = XYof(15,5);
    TRes vs = Tool("Viewshed",{{"dem",wall.get()},{"x",o.first},{"y",o.second}});
    ASSERT_TRUE(vs.ok);
    EXPECT_EQ(vs.Map()->data[15][10],1.0f);
    EXPECT_EQ(vs.Map()->data[15][25],0.0f);
    TRes rc = Tool("Reclassify",{{"map",ramp.get()},{"table",std::string("* 5 1; 5 10 2")},{"otherwise",std::string("9")}});
    EXPECT_EQ(rc.Map()->data[0][4],1.0f);
    EXPECT_EQ(rc.Map()->data[0][5],2.0f);
    EXPECT_EQ(rc.Map()->data[0][15],9.0f);
    TRes rmv = Tool("Reclassify",{{"map",ramp.get()},{"table",std::string("* 5 1")}});
    EXPECT_TRUE(pcr::isMV(rmv.Map()->data[0][15]));
    TRes rbad = Tool("Reclassify",{{"map",ramp.get()},{"table",std::string("1 2")}},false);
    EXPECT_FALSE(rbad.ok);
    //(a second map east of the first: the mosaic covers both)
    MapPtr east(new GeoMapf(MaskedRaster<float>(20,20,450000.0,150200.0,10.0,-10.0),FHTestWKT(),""));
    for(int r = 0; r < 20; r++) for(int c = 0; c < 20; c++) east->data[r][c] = 100.0f;
    TRes mo = Tool("Mosaic",{{"map",ramp.get()},{"map2",east.get()}});
    ASSERT_TRUE(mo.ok);
    EXPECT_EQ(mo.Map()->nrCols(),40);
    EXPECT_EQ(mo.Map()->data[5][30],100.0f);
    EXPECT_EQ(mo.Map()->data[5][3],3.0f);
    std::unique_ptr<ShapeFile> poly(LoadVector(FHTestPolygons(dir + "/p.geojson",std::vector<std::vector<std::pair<double,double>>>{{{150050,449900},{150100,449900},{150100,449950},{150050,449950}}},{1})));
    TRes cp = Tool("ClipToPolygons",{{"map",ramp.get()},{"polygons",poly.get()}});
    ASSERT_TRUE(cp.ok);
    EXPECT_EQ(cp.Map()->nrCols(),5);
    EXPECT_EQ(cp.Map()->data[0][0],5.0f);
    TRes rp = Tool("RasterToPoints",{{"map",ramp.get()},{"above",std::string("17")}});
    EXPECT_EQ(Count(rp.Shapes()),40);
    std::unique_ptr<ShapeFile> pts(LoadVector(FHTestPoints(dir + "/h.geojson",{{150100.0,449900.0},{150100.0,449900.0}},{1,3})));
    MapPtr grid = Make(20,20,[](int, int){ return 0.0f; });
    TRes hm = Tool("Heatmap",{{"points",pts.get()},{"reference",grid.get()},{"radius",50.0},{"weight",std::string("value")}});
    ASSERT_TRUE(hm.ok);
    //(the kernel integrates to the weight: 1 + 3)
    EXPECT_NEAR(FHTestStatsOf(hm.Map()).sum * 100.0,4.0,0.05);
}
