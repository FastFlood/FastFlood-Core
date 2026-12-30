// The fire spread (algorithms/fire/firespread.h, model/fastwildfire/firespreadrun.h): Rothermel with the fuel models of
// Scott and Burgan (2005), the crosswalk of land cover and climate to them, the moisture and curing, the ellipse,
// barriers, a turning wind, and a run with the wind of FastWind
#include <gtest/gtest.h>
#include "algorithms/fire/firespread.h"
#include "model/fastwildfire/firespreadrun.h"
#include "test_helpers.h"

using namespace fhalg;

namespace
{
FireMoisture Aids() { FireMoisture m; m.m1 = 0.08; m.m10 = 0.09; m.m100 = 0.10; m.herb = m.wood = 1.0; return m; }
double ChainsPerHour(double m_per_min) { return m_per_min * 60.0 / 20.1168; }
int Reach(const Grid & a, int r, int c, int dr, int dc)
{
    int n = 0;
    for(int k = 1; a.in(r + k * dr,c + k * dc) && std::isfinite(a.at(r + k * dr,c + k * dc)); k++) n = k;
    return n;
}
}

TEST(FireSuite, RothermelScottBurgan)
{
    // Scott and Burgan 2005, moisture scenario D2L2: dead 6, 7, 8 %, live herbs 60 %, woody 90 %, mid flame wind
    // 5 mi/h, no slope; rates and flame lengths of Behave (US Forest Service) for the same input
    FireMoisture d2l2;
    d2l2.m1 = 0.06; d2l2.m10 = 0.07; d2l2.m100 = 0.08; d2l2.herb = 0.60; d2l2.wood = 0.90;
    double w = 5.0 * 0.44704;
    auto head = [&](const char * id) { return HeadOf(Rothermel(ScottBurgan(id),d2l2),w,0,0,0); };
    EXPECT_NEAR(ChainsPerHour(head("GR2").rate),34.8,0.5);
    EXPECT_NEAR(ChainsPerHour(head("GR7").rate),105.0,1.0);
    EXPECT_NEAR(ChainsPerHour(head("SH5").rate),57.3,1.0);
    EXPECT_NEAR(head("SH5").flame / 0.3048,13.6,0.3);
    EXPECT_NEAR(ChainsPerHour(head("TU5").rate),9.3,0.3);
    EXPECT_NEAR(ChainsPerHour(head("TL8").rate),6.1,0.3);
    EXPECT_NEAR(head("TL3").flame / 0.3048,1.0,0.1);
    // the order of the families: grass and chaparral run, timber litter creeps
    EXPECT_GT(head("GR4").rate,head("GR2").rate);
    EXPECT_GT(head("GR2").rate,head("TL3").rate * 5);
    // dynamic models: cured herbs spread faster than green ones
    FireMoisture green = d2l2, cured = d2l2;
    green.herb = HerbMoistureOfCuring(0.1);
    cured.herb = HerbMoistureOfCuring(0.95);
    EXPECT_GT(HeadOf(Rothermel(ScottBurgan("GR2"),cured),w,0,0,0).rate,2.0 * HeadOf(Rothermel(ScottBurgan("GR2"),green),w,0,0,0).rate);
    // no fuel, wetter fuels, above the moisture of extinction, an upslope
    EXPECT_FALSE(Rothermel(FuelOfLandCover(80),d2l2).burns);
    FireMoisture wet = d2l2;
    wet.m1 = wet.m10 = wet.m100 = 0.12;
    EXPECT_LT(HeadOf(Rothermel(ScottBurgan("GR2"),wet),w,0,0,0).rate,head("GR2").rate);
    wet.m1 = wet.m10 = wet.m100 = 0.16;
    wet.herb = 1.2;                                               // green: no cured herbs
    EXPECT_FALSE(Rothermel(ScottBurgan("GR2"),wet).burns);
    HeadFire up = HeadOf(Rothermel(ScottBurgan("GR2"),d2l2),0.0,0,std::tan(30 * 3.14159265 / 180),0.0);
    EXPECT_GT(up.rate,2.0 * HeadOf(Rothermel(ScottBurgan("GR2"),d2l2),0,0,0,0).rate);
    // the equilibrium moisture: dry and hot is lower than humid and cool; rain wets
    EXPECT_LT(EquilibriumMoisture(35,15),EquilibriumMoisture(15,80));
    EXPECT_GT(MoistureOf(25,30,10,100).m1,MoistureOf(25,30,0,100).m1);
}

// all 40 fuel models against Behave (firelab/behave), the weather of the test above: rate (ch/h) and flame length (ft).
// Without GR1, SH1 and TL1, whose fires are so weak that Rothermel's limit on the wind counts, which Behave leaves out
TEST(FireSuite, AllFuelModelsAsBehave)
{
    struct Row { int code; double rate, flame; };
    static const Row rows[] = {
        {102,34.78,4.57},{103,47.62,6.85},{104,70.68,8.60},{105,57.72,10.81},{106,72.01,13.17},
        {107,105.05,18.38},{108,103.84,23.09},{109,169.07,31.79},{121,15.28,3.26},{122,22.89,5.06},
        {123,32.56,7.73},{124,29.73,14.86},{142,3.06,2.15},{143,3.96,2.34},{144,27.96,6.60},
        {145,57.28,13.62},{146,23.62,9.18},{147,37.45,12.87},{148,22.71,10.34},{149,41.84,17.16},
        {161,3.04,1.87},{162,12.28,3.59},{163,26.48,7.19},{164,12.42,5.68},{165,9.26,7.37},
        {182,1.39,0.82},{183,1.74,1.05},{184,2.49,1.35},{185,4.51,2.11},{186,5.98,2.68},
        {187,2.89,2.03},{188,6.12,3.36},{189,9.12,4.83},{201,6.36,3.10},{202,15.34,6.03},
        {203,27.69,9.06},{204,53.31,12.63}};
    FireMoisture d2l2;
    d2l2.m1 = 0.06; d2l2.m10 = 0.07; d2l2.m100 = 0.08; d2l2.herb = 0.60; d2l2.wood = 0.90;
    EXPECT_EQ(ScottBurganModels().size(),40u);
    for(const Row & r : rows)
    {
        HeadFire h = HeadOf(Rothermel(ScottBurgan(r.code),d2l2),5.0 * 0.44704,0,0,0);
        EXPECT_NEAR(ChainsPerHour(h.rate),r.rate,0.002 * r.rate + 0.01) << ScottBurgan(r.code).name;
        EXPECT_NEAR(h.flame / 0.3048,r.flame,0.002 * r.flame + 0.01) << ScottBurgan(r.code).name;
    }
}

TEST(FireSuite, FuelCrosswalk)
{
    // grass loads with the rain, chaparral in a dry summer, heavy understory in the boreal forest
    FuelClimate arid{200,20,false}, humid{1400,15,false}, med{550,16,true}, boreal{500,-2,false}, tropic{2200,26,false};
    EXPECT_EQ(FuelIdOf(30,arid),"GR1");
    EXPECT_EQ(FuelIdOf(30,humid),"GR7");
    EXPECT_EQ(FuelIdOf(20,med),"SH5");
    EXPECT_EQ(FuelIdOf(20,arid),"GS1");
    EXPECT_EQ(FuelIdOf(10,boreal),"TU5");
    EXPECT_EQ(FuelIdOf(10,med),"TL8");
    EXPECT_EQ(FuelIdOf(10,tropic),"TL2");
    EXPECT_EQ(FuelIdOf(50,humid),"NB");
    EXPECT_EQ(FuelIdOf(30,FuelClimate()),"GR2");                 // climate not known: the middle
    // the climate of monthly normals: a Mediterranean year
    double prec[12] = {80,70,60,40,25,8,2,4,25,70,90,95}, tavg[12] = {10,11,13,15,19,23,26,26,22,18,14,11};
    FuelClimate k = FuelClimateOf(prec,tavg);
    EXPECT_NEAR(k.precip,569.0,1e-9);
    EXPECT_TRUE(k.dry_summer);
    double wet[12] = {60,50,55,50,60,70,80,80,60,70,70,65};
    EXPECT_FALSE(FuelClimateOf(wet,tavg).dry_summer);
    EXPECT_EQ(ScottBurgan("SH7").code,147);
    EXPECT_EQ(ScottBurgan(188).name,"TL8");
    EXPECT_FALSE(ScottBurgan(91).Burns());                        // (LANDFIRE: urban)
    EXPECT_FALSE(ScottBurgan(-9999).Burns());
}

TEST(FireSuite, EllipseAndArrival)
{
    // flat grass, wind 5 m/s from the west: the head runs east, the back and flanks slowly
    Grid dem(101,101,30.0,0.0f), lc(101,101,30.0,30.0f);
    FireWeather w;
    w.u0 = 5.0; w.temp0 = 30; w.rh0 = 20;
    FireOptions o;
    o.duration = 60;
    o.curing = 0.9;                                               // summer: cured grass
    FireResult r = FireSpread(dem,lc,nullptr,{w},{{50,50}},o);
    EXPECT_EQ(r.fuel.at(50,50),102.0f);                           // GR2 (the climate not known)
    double head = r.rate.at(50,50);
    int east = Reach(r.arrival,50,50,0,1), west = Reach(r.arrival,50,50,0,-1), north = Reach(r.arrival,50,50,-1,0);
    EXPECT_NEAR(east * 30.0,head * 60.0,60.0);                    // the head: rate times time
    EXPECT_LT(west,6);
    EXPECT_LT(north,east / 2);
    EXPECT_NEAR(r.direction.at(50,50),90.0,1.0);
    // the shape: length over width as Behave gives it for SH5 (Anderson 1983, the wind in miles per hour)
    auto shape = [](double wind) { FireMoisture m; m.wood = 1.0; HeadFire h = HeadOf(Rothermel(ScottBurgan("SH5"),m),wind,0,0,0); return 1.0 / std::sqrt(1.0 - h.ecc * h.ecc); };
    EXPECT_NEAR(shape(0.55 * 0.8927 * 3.0),1.33,0.03);
    EXPECT_NEAR(shape(0.55 * 0.8927 * 10.0),3.09,0.06);
    EXPECT_GT(r.intensity.at(50,50),100.0);
    // a river across the head stops it; the fuel map takes the flammability of FastWildfire
    Grid wall = lc;
    for(int rr = 0; rr < 101; rr++) wall.at(rr,60) = 80.0f;
    FireResult b = FireSpread(dem,wall,nullptr,{w},{{50,50}},o);
    EXPECT_TRUE(std::isfinite(b.arrival.at(50,59)));
    EXPECT_FALSE(std::isfinite(b.arrival.at(50,61)));
    Grid low(101,101,30.0,0.1f);
    FireResult f = FireSpread(dem,lc,&low,{w},{{50,50}},o);
    EXPECT_LT(f.burned,r.burned);
    // a wind that turns after 30 minutes to come from the south: the fire turns north
    FireWeather w2 = w;
    w2.time = 30; w2.u0 = 0.0; w2.v0 = 5.0;
    FireResult t = FireSpread(dem,lc,nullptr,{w,w2},{{50,50}},o);
    int north2 = Reach(t.arrival,50,50,-1,0);
    EXPECT_GT(north2,north + 3);
    EXPECT_LT(Reach(t.arrival,50,50,0,1),east);
}

TEST(FireSuite, CrownsBurn)
{
    // Scott and Reinhardt 2001 (RMRS-RP-29): a base at 3 m and leaves of 100 % moisture need about 875 kW/m
    EXPECT_NEAR(CrownIgnitionIntensity(3.0,1.0),875.0,1.0);
    // a dense canopy carries the fire by itself, a thin one only with the fire below it; more wind is faster, wet fuel slower
    CrownFire dense = CrownFireOf({3.0,0.2,10.0},10.0,0.05), thin = CrownFireOf({3.0,0.02,10.0},10.0,0.05);
    EXPECT_TRUE(dense.active);
    EXPECT_FALSE(thin.active);
    EXPECT_DOUBLE_EQ(dense.part,1.0);
    EXPECT_LT(thin.part,1.0);
    EXPECT_GT(CrownFireOf({3.0,0.2,10.0},15.0,0.05).rate,dense.rate);
    EXPECT_LT(CrownFireOf({3.0,0.2,10.0},10.0,0.10).rate,dense.rate);
    EXPECT_FALSE(Canopy().Burns());
    // over a landscape: shrubs below a low canopy set it on fire, the same shrubs below a high one do not
    Grid dem(41,41,30.0,100.0f), fuel(41,41,30.0,145.0f), base = dem.like(2.0f), density = dem.like(0.15f), height = dem.like(12.0f);
    FireWeather w;
    w.u0 = 8.0; w.temp0 = 30.0; w.rh0 = 20.0;
    FireOptions o;
    o.duration = 30.0;
    FireFuels f;
    f.codes = &fuel; f.canopy_base = &base; f.canopy_density = &density; f.canopy_height = &height;
    FireResult ground = FireSpread(dem,dem.like(30.0f),nullptr,{w},{{20,5}},o,f);
    o.crowns = true;
    FireResult crown = FireSpread(dem,dem.like(30.0f),nullptr,{w},{{20,5}},o,f);
    EXPECT_EQ(ground.crown.at(20,8),0.0f);
    EXPECT_EQ(crown.crown.at(20,8),2.0f);
    EXPECT_GT(crown.intensity.at(20,8),ground.intensity.at(20,8));
    EXPECT_GE(crown.burned,ground.burned);
    base = dem.like(60.0f); height = dem.like(70.0f);
    FireResult high = FireSpread(dem,dem.like(30.0f),nullptr,{w},{{20,5}},o,f);
    EXPECT_EQ(high.crown.at(20,8),0.0f);
    EXPECT_EQ(high.burned,ground.burned);
}

TEST(FireSuite, EmbersCrossARiver)
{
    // dry fuel catches fire from embers, wet fuel hardly
    EXPECT_GT(EmberIgnition(0.03,30.0),0.6);
    EXPECT_LT(EmberIgnition(0.25,15.0),0.1);
    // stronger wind and fire carry them further; the dice are fair
    EXPECT_GT(EmberFlightOf(20000.0,20.0).mean_log,EmberFlightOf(5000.0,20.0).mean_log);
    EmberDice dice(1,7);
    double sum = 0.0, square = 0.0, count = 0.0;
    const int n = 20000;
    for(int k = 0; k < n; k++) { double x = dice.Normal(); sum += x; square += x * x; count += dice.Poisson(3.0); }
    EXPECT_NEAR(sum / n,0.0,0.03);
    EXPECT_NEAR(square / n,1.0,0.05);
    EXPECT_NEAR(count / n,3.0,0.06);
    // a river of 60 m stops a fire on the ground, not its embers; the same seed gives the same fire
    Grid dem(61,101,20.0,100.0f), cover(61,101,20.0,30.0f), fuel(61,101,20.0,145.0f);
    for(int r = 0; r < 61; r++) for(int c = 40; c < 43; c++) { cover.at(r,c) = 80.0f; fuel.at(r,c) = 98.0f; }
    FireWeather w;
    w.u0 = 12.0; w.temp0 = 35.0; w.rh0 = 10.0;
    FireOptions o;
    o.duration = 120.0;
    FireFuels f;
    f.codes = &fuel;
    auto over = [&](const FireResult & r) { int cells = 0; for(int i = 0; i < 61; i++) for(int c = 43; c < 101; c++) cells += std::isfinite(r.arrival.at(i,c)); return cells; };
    FireResult none = FireSpread(dem,cover,nullptr,{w},{{30,20}},o,f);
    EXPECT_EQ(over(none),0);
    EXPECT_EQ(none.spots,0u);
    o.embers = 20.0; o.runs = 5;
    FireResult some = FireSpread(dem,cover,nullptr,{w},{{30,20}},o,f), again = FireSpread(dem,cover,nullptr,{w},{{30,20}},o,f);
    EXPECT_GT(over(some),0);
    EXPECT_GT(some.spots,0u);
    EXPECT_EQ(some.burned,again.burned);
    EXPECT_FLOAT_EQ(some.share.at(30,20),1.0f);
}

TEST(FireSuite, WeatherOverTime)
{
    std::vector<FireSpreadRun::Inputs::WeatherRow> rows;
    std::string err;
    ASSERT_TRUE(FireSpreadRun::ReadWeather("hours,wind,from,temperature,humidity\n0,5,270,25,30\n1.5, 8, 180, 20, 40\r\n",rows,err)) << err;
    ASSERT_EQ(rows.size(),2u);
    EXPECT_DOUBLE_EQ(rows[1].minutes,90.0);
    EXPECT_DOUBLE_EQ(rows[1].wind_from_deg,180.0);
    EXPECT_TRUE(FireSpreadRun::ReadWeather("0,5,270,25,30; 1,5,0,25,30",rows,err));
    EXPECT_FALSE(FireSpreadRun::ReadWeather("",rows,err));
    EXPECT_FALSE(FireSpreadRun::ReadWeather("0,5,270",rows,err));
    EXPECT_FALSE(FireSpreadRun::ReadWeather("1,5,270,25,30; 1,5,0,25,30",rows,err));
    // the wind turns: first the fire goes east, then north; one row is the constant weather
    FireSpreadRun::Inputs in;
    in.DEM = std::make_shared<GeoMapf>(MaskedRaster<float>(60,60,450000.0,150000.0,25.0,-25.0),FHTestWKT(),"");
    in.LU = std::shared_ptr<GeoMapf>(in.DEM->GetCopy0());
    in.DEM->setAllValue(10.0f); in.LU->setAllValue(30.0f);
    in.ignitions = {{40,10}};
    in.duration_min = 60.0; in.curing = 0.9; in.wind_speed = 6.0;
    FireSpreadRun::Outputs constant, one, turning, fw;
    ASSERT_TRUE(FireSpreadRun::Run(in,constant,err)) << err;
    in.table = {{0.0,6.0,270.0,25.0,30.0}};
    ASSERT_TRUE(FireSpreadRun::Run(in,one,err)) << err;
    EXPECT_EQ(one.result.burned,constant.result.burned);
    in.table.push_back({30.0,6.0,180.0,25.0,30.0});
    ASSERT_TRUE(FireSpreadRun::Run(in,turning,err)) << err;
    EXPECT_GT(Reach(turning.result.arrival,40,10,-1,0),Reach(one.result.arrival,40,10,-1,0) + 2);
    // on flat land FastWind keeps the direction of every row
    in.fastwind = true;
    in.table[1].wind_from_deg = 182.0;
    ASSERT_TRUE(FireSpreadRun::Run(in,fw,err)) << err;
    float u = fw.wind_u[1]->data[30][30], v = fw.wind_v[1]->data[30][30];
    EXPECT_NEAR(std::atan2(u,v) * 180.0 / 3.14159265,2.0,0.3);
}

TEST(FireSuite, RunWithFastWind)
{
    // a ridge across the wind on a small grid: the wind of FastWind steers the fire; constant weather
    std::unique_ptr<GeoMapf> dem(new GeoMapf(MaskedRaster<float>(40,40,450000.0,150000.0,25.0,-25.0),FHTestWKT(),""));
    std::unique_ptr<GeoMapf> lu(new GeoMapf(MaskedRaster<float>(40,40,450000.0,150000.0,25.0,-25.0),FHTestWKT(),""));
    for(int r = 0; r < 40; r++) for(int c = 0; c < 40; c++) { dem->data[r][c] = (float)(60.0 * std::exp(-std::pow((c - 25) / 4.0,2.0))); lu->data[r][c] = 30.0f; }
    FireSpreadRun::Inputs in;
    in.DEM = std::shared_ptr<GeoMapf>(dem->GetCopy());
    in.LU = std::shared_ptr<GeoMapf>(lu->GetCopy());
    in.ignitions = {{20,5}};
    in.duration_min = 60;
    in.frame_step_min = 30;
    in.wind_speed = 6.0;
    in.wind_from_deg = 270.0;
    in.curing = 0.9;                                              // cured summer grass
    FireSpreadRun::Outputs plain, fw;
    std::string err;
    ASSERT_TRUE(FireSpreadRun::Run(in,plain,err)) << err;
    EXPECT_GT(plain.result.burned,20u);
    EXPECT_EQ(plain.frame_minutes.size(),3u);
    in.fastwind = true;
    ASSERT_TRUE(FireSpreadRun::Run(in,fw,err)) << err;
    EXPECT_EQ(fw.wind_height,6.0);
    ASSERT_EQ(fw.wind_u.size(),3u);
    // the wind near the ground at 6 m is weaker than the 10 m wind, and differs over the ridge
    float u_flat = fw.wind_u[0]->data[20][5], u_ridge = fw.wind_u[0]->data[20][25];
    EXPECT_GT(u_flat,0.5f);
    EXPECT_LT(u_flat,6.0f);
    EXPECT_NE(u_flat,u_ridge);
    EXPECT_GT(fw.result.burned,10u);
    EXPECT_NE(fw.result.burned,plain.result.burned);
    // the same wind as maps gives the same fire; not both, and not on another grid
    FireSpreadRun::Outputs maps;
    in.WINDEAST = fw.wind_u[0]; in.WINDNORTH = fw.wind_v[0]; in.wind_map_height = fw.wind_height;
    EXPECT_FALSE(FireSpreadRun::Run(in,maps,err));
    in.fastwind = false;
    maps = FireSpreadRun::Outputs();
    ASSERT_TRUE(FireSpreadRun::Run(in,maps,err)) << err;
    EXPECT_EQ(maps.result.burned,fw.result.burned);
    EXPECT_EQ(maps.result.arrival.at(20,8),fw.result.arrival.at(20,8));
    in.WINDEAST = std::make_shared<GeoMapf>(MaskedRaster<float>(10,10,450000.0,150000.0,25.0,-25.0),FHTestWKT(),"");
    EXPECT_FALSE(FireSpreadRun::Run(in,maps,err));
}
