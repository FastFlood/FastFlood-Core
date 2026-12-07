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
    //(Scott and Burgan 2005, moisture scenario D2L2: dead 6, 7, 8 %, live herbs 60 %, woody 90 %, mid flame wind
    // 5 mi/h, no slope; rates and flame lengths of their figures, within the accuracy they can be read)
    FireMoisture d2l2;
    d2l2.m1 = 0.06; d2l2.m10 = 0.07; d2l2.m100 = 0.08; d2l2.herb = 0.60; d2l2.wood = 0.90;
    double w = 5.0 * 0.44704;
    auto head = [&](const char * id) { return HeadOf(Rothermel(ScottBurgan(id),d2l2),w,0,0,0); };
    EXPECT_NEAR(ChainsPerHour(head("GR2").rate),25.0,7.0);
    EXPECT_NEAR(ChainsPerHour(head("GR7").rate),85.0,15.0);
    EXPECT_NEAR(ChainsPerHour(head("SH5").rate),60.0,10.0);
    EXPECT_NEAR(head("SH5").flame / 0.3048,15.0,3.0);
    EXPECT_NEAR(ChainsPerHour(head("TU5").rate),9.0,2.5);
    EXPECT_NEAR(ChainsPerHour(head("TL8").rate),6.0,1.5);
    EXPECT_NEAR(head("TL3").flame / 0.3048,1.0,0.5);
    //(the order of the families: grass and chaparral run, timber litter creeps)
    EXPECT_GT(head("GR4").rate,head("GR2").rate);
    EXPECT_GT(head("GR2").rate,head("TL3").rate * 5);
    //(dynamic models: cured herbs spread faster than green ones)
    FireMoisture green = d2l2, cured = d2l2;
    green.herb = HerbMoistureOfCuring(0.1);
    cured.herb = HerbMoistureOfCuring(0.95);
    EXPECT_GT(HeadOf(Rothermel(ScottBurgan("GR2"),cured),w,0,0,0).rate,2.0 * HeadOf(Rothermel(ScottBurgan("GR2"),green),w,0,0,0).rate);
    //(no fuel, wetter fuels, above the moisture of extinction, an upslope)
    EXPECT_FALSE(Rothermel(FuelOfLandCover(80),d2l2).burns);
    FireMoisture wet = d2l2;
    wet.m1 = wet.m10 = wet.m100 = 0.12;
    EXPECT_LT(HeadOf(Rothermel(ScottBurgan("GR2"),wet),w,0,0,0).rate,head("GR2").rate);
    wet.m1 = wet.m10 = wet.m100 = 0.16;
    wet.herb = 1.2;                                               // green: no cured herbs
    EXPECT_FALSE(Rothermel(ScottBurgan("GR2"),wet).burns);
    HeadFire up = HeadOf(Rothermel(ScottBurgan("GR2"),d2l2),0.0,0,std::tan(30 * 3.14159265 / 180),0.0);
    EXPECT_GT(up.rate,2.0 * HeadOf(Rothermel(ScottBurgan("GR2"),d2l2),0,0,0,0).rate);
    //(the equilibrium moisture: dry and hot is lower than humid and cool; rain wets)
    EXPECT_LT(EquilibriumMoisture(35,15),EquilibriumMoisture(15,80));
    EXPECT_GT(MoistureOf(25,30,10,100).m1,MoistureOf(25,30,0,100).m1);
}

TEST(FireSuite, FuelCrosswalk)
{
    //(grass loads with the rain, chaparral in a dry summer, heavy understory in the boreal forest)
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
    //(the climate of monthly normals: a Mediterranean year)
    double prec[12] = {80,70,60,40,25,8,2,4,25,70,90,95}, tavg[12] = {10,11,13,15,19,23,26,26,22,18,14,11};
    FuelClimate k = FuelClimateOf(prec,tavg);
    EXPECT_NEAR(k.precip,569.0,1e-9);
    EXPECT_TRUE(k.dry_summer);
    double wet[12] = {60,50,55,50,60,70,80,80,60,70,70,65};
    EXPECT_FALSE(FuelClimateOf(wet,tavg).dry_summer);
    EXPECT_EQ(ScottBurgan("SH7").code,147);
    EXPECT_EQ(FuelIdOfCode(188),"TL8");
}

TEST(FireSuite, EllipseAndArrival)
{
    //(flat grass, wind 5 m/s from the west: the head runs east, the back and flanks slowly)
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
    EXPECT_LT(west,3);
    EXPECT_LT(north,east / 4);
    EXPECT_NEAR(r.direction.at(50,50),90.0,1.0);
    EXPECT_GT(r.intensity.at(50,50),100.0);
    //(a river across the head stops it; the fuel map takes the flammability of FastWildfire)
    Grid wall = lc;
    for(int rr = 0; rr < 101; rr++) wall.at(rr,60) = 80.0f;
    FireResult b = FireSpread(dem,wall,nullptr,{w},{{50,50}},o);
    EXPECT_TRUE(std::isfinite(b.arrival.at(50,59)));
    EXPECT_FALSE(std::isfinite(b.arrival.at(50,61)));
    Grid low(101,101,30.0,0.1f);
    FireResult f = FireSpread(dem,lc,&low,{w},{{50,50}},o);
    EXPECT_LT(f.burned,r.burned);
    //(a wind that turns after 30 minutes to come from the south: the fire turns north)
    FireWeather w2 = w;
    w2.time = 30; w2.u0 = 0.0; w2.v0 = 5.0;
    FireResult t = FireSpread(dem,lc,nullptr,{w,w2},{{50,50}},o);
    int north2 = Reach(t.arrival,50,50,-1,0);
    EXPECT_GT(north2,north + 3);
    EXPECT_LT(Reach(t.arrival,50,50,0,1),east);
}

TEST(FireSuite, RunWithFastWind)
{
    //(a ridge across the wind on a small grid: the wind of FastWind steers the fire; constant weather)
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
    in.curing = 0.9;                                              //(cured summer grass)
    FireSpreadRun::Outputs plain, fw;
    std::string err;
    ASSERT_TRUE(FireSpreadRun::Run(in,plain,err)) << err;
    EXPECT_GT(plain.result.burned,20u);
    EXPECT_EQ(plain.frame_minutes.size(),3u);
    in.fastwind = true;
    ASSERT_TRUE(FireSpreadRun::Run(in,fw,err)) << err;
    EXPECT_EQ(fw.wind_height,2.0);
    ASSERT_EQ(fw.wind_u.size(),3u);
    //(the wind near the ground at 2 m is weaker than the 10 m wind, and differs over the ridge)
    float u_flat = fw.wind_u[0]->data[20][5], u_ridge = fw.wind_u[0]->data[20][25];
    EXPECT_GT(u_flat,0.5f);
    EXPECT_LT(u_flat,6.0f);
    EXPECT_NE(u_flat,u_ridge);
    EXPECT_GT(fw.result.burned,10u);
    EXPECT_NE(fw.result.burned,plain.result.burned);
}
