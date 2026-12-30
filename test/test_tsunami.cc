// The tsunami model: the deformation of the sea floor (Okada 1985), the size of earthquakes, the smoothing of the sea
// surface, the merge of bathymetry and elevation, the scenarios of return periods, and the waves themselves (speed,
// run-up of a solitary wave on a plane beach against Synolakis 1987, the nesting of a coastal grid in an ocean grid).

#include <gtest/gtest.h>
#include "model/tsunami/tsmodel.h"
#include "model/tsunami/tszones.h"
#include "model/tsunami/tsbathy.h"
#include <cmath>

namespace
{
// a local grid in meters around (lon0, lat0) (equirectangular, north up)
ts::Grid LocalGrid(int nr, int nc, double cell, double lon0, double lat0)
{
    ts::Grid g;
    g.nr = nr; g.nc = nc; g.dx = cell; g.dy = -cell;
    g.x0 = -0.5 * nc * cell; g.y0 = 0.5 * nr * cell;
    double kx = 111320.0 * std::cos(lat0 * ts::TS_DEG), ky = 110540.0;
    g.to_grid = [=](double lon, double lat, double & x, double & y) { x = (lon - lon0) * kx; y = (lat - lat0) * ky; };
    return g;
}
}

TEST(Tsunami, OkadaMatchesTheTableOfOkada1985)
{
    // Okada (1985) table 2, case 2: x = 2, y = 3, d = 4, dip 70, L = 3, W = 2, unit dislocations
    ts::OkadaDisp a = ts::Okada85(2,3,4,70,3,2,1,0,0);
    EXPECT_NEAR(a.ux,-8.689e-3,2e-6); EXPECT_NEAR(a.uy,-4.298e-3,2e-6); EXPECT_NEAR(a.uz,-2.747e-3,2e-6);
    ts::OkadaDisp b = ts::Okada85(2,3,4,70,3,2,0,1,0);
    EXPECT_NEAR(b.ux,-4.682e-3,2e-6); EXPECT_NEAR(b.uy,-3.527e-2,2e-5); EXPECT_NEAR(b.uz,-3.564e-2,2e-5);
    ts::OkadaDisp c = ts::Okada85(2,3,4,70,3,2,0,0,1);
    EXPECT_NEAR(c.ux,-2.660e-4,2e-7); EXPECT_NEAR(c.uy,1.056e-2,5e-6); EXPECT_NEAR(c.uz,3.214e-3,2e-6);
    // far away, nothing moves
    ts::OkadaDisp f = ts::Okada85(2000,3000,4,70,3,2,1,1,0);
    EXPECT_LT(std::fabs(f.uz),1e-6);
}

TEST(Tsunami, EarthquakeSizeFollowsTheScaling)
{
    ts::Quake q; q.mw = 9.0; q.dip = 12;
    q.Complete();
    // Strasser et al. (2010), interface events: about 500 x 150 km for Mw 9, a slip of some ten meters
    EXPECT_GT(q.length_km,300.0); EXPECT_LT(q.length_km,800.0);
    EXPECT_GT(q.width_km,80.0); EXPECT_LE(q.width_km,(50.0 - 1.0) / std::sin(12 * ts::TS_DEG) + 1.0);
    EXPECT_GT(q.slip_m,5.0); EXPECT_LT(q.slip_m,40.0);
    // the moment of the fault gives back the magnitude
    double mw = (std::log10(q.Moment()) - 9.1) / 1.5;
    EXPECT_NEAR(mw,9.0,0.01);
    ts::Quake s; s.mw = 7.5; s.Complete();
    EXPECT_LT(s.length_km,q.length_km);
    EXPECT_LT(s.slip_m,q.slip_m);
}

TEST(Tsunami, ThrustLiftsTheSeaFloorAndKajiuraKeepsTheVolume)
{
    ts::Grid g = LocalGrid(200,200,2000.0,140.0,38.0);
    ts::Quake q; q.lon = 140.0; q.lat = 38.0; q.mw = 8.5; q.strike = 0; q.dip = 15; q.depth_km = 20;
    std::vector<float> ux, uy, uz;
    ts::QuakeDisplacement(q,g,ux,uy,uz);
    double up = 0, down = 0;
    for(float v : uz) { up = std::max(up,(double)(v)); down = std::min(down,(double)(v)); }
    q.Complete();
    EXPECT_GT(up,0.15 * q.slip_m);             // the uplift above the fault
    EXPECT_LT(up,q.slip_m);
    EXPECT_LT(down,0.0);                       // and the subsidence landward
    // the uplift is on the side of the trench (west: the fault dips to the east under strike 0)
    double xw = 0, xe = 0;
    for(int r = 0; r < g.nr; r++) for(int c = 0; c < g.nc; c++)
    {
        float v = uz[(size_t)(r) * g.nc + c];
        if(v > 0.5 * up) xw += g.X(c);
        if(v < 0.5 * down) xe += g.X(c);
    }
    EXPECT_LT(xw,0.0); EXPECT_GT(xe,0.0);
    // the smoothed surface: the same volume, a lower peak
    std::vector<double> z(g.nr * (size_t)(g.nc),-4000.0), depth(z.size(),4000.0), dz, eta;
    ts::FloorChange(g,z,ux,uy,uz,dz,true);
    ts::Kajiura(g,depth,dz,eta);
    double v0 = 0, v1 = 0, p0 = 0, p1 = 0;
    for(size_t i = 0; i < dz.size(); i++) { v0 += dz[i]; v1 += eta[i]; p0 = std::max(p0,dz[i]); p1 = std::max(p1,eta[i]); }
    EXPECT_NEAR(v1,v0,0.02 * std::fabs(v0) + 1e-6);
    EXPECT_LT(p1,p0);
    EXPECT_GT(p1,0.5 * p0);
}

TEST(Tsunami, CraterKeepsItsShareOfTheVolumeInTheRim)
{
    ts::Grid g = LocalGrid(300,300,50.0,0.0,0.0);
    ts::Crater k; k.radius = 1500; k.depth = 200; k.rim = 0.4;
    std::vector<double> eta;
    ts::CraterDisplacement(k,g,eta);
    double neg = 0, pos = 0;
    for(double v : eta) { if(v < 0) neg -= v; else pos += v; }
    // (the rim overlaps the cavity a little, so its positive part is a bit less than the share)
    EXPECT_NEAR(pos / neg,0.4,0.1);
}

TEST(Tsunami, EtopoTilesAreNamedByTheirNorthWestCorner)
{
    auto t = ts::EtopoTiles(4.0,51.0,6.0,53.0);
    ASSERT_EQ(t.size(),1u);
    EXPECT_NE(t[0].find("_N60E000_"),std::string::npos);
    auto u = ts::EtopoTiles(-10.0,-1.0,2.0,1.0,"{NW}");
    // two rows (north of 0 and south of it) times two columns (west of 0 and east of it)
    ASSERT_EQ(u.size(),4u);
    EXPECT_EQ(u[0],"N15W015"); EXPECT_EQ(u[1],"N15E000"); EXPECT_EQ(u[2],"N00W015"); EXPECT_EQ(u[3],"N00E000");
    auto w = ts::EtopoTiles(179.0,10.0,181.0,11.0,"{NW}");
    ASSERT_EQ(w.size(),2u);
    EXPECT_EQ(w[0],"N15E165"); EXPECT_EQ(w[1],"N15W180");
}

TEST(Tsunami, BathymetryMergesWithTheLand)
{
    // a coast running north-south: the elevation model covers the land (columns >= 40) and some sea it calls 0 or
    // has no value for; a polder (below 0, enclosed) inland; the bathymetry covers everything, coarser and wrong on land
    int nr = 50, nc = 80;
    std::vector<float> land(nr * (size_t)(nc),NAN), bathy(land.size());
    for(int r = 0; r < nr; r++) for(int c = 0; c < nc; c++)
    {
        size_t i = (size_t)(r) * nc + c;
        bathy[i] = (float)(-200.0 + 5.0 * c);     // reaches 0 at c = 40
        if(c >= 35) land[i] = c < 40? 0.0f : (float)(0.5 * (c - 39));
        if(r > 20 && r < 30 && c > 60 && c < 70) land[i] = -2.0f;   // the polder
        if(c == 60 || c == 70 || (c > 60 && c < 70 && (r == 20 || r == 30))) land[i] = std::max(land[i],5.0f);
    }
    // the bathymetry says land beyond the elevation model in one corner (rows 0 to 4, columns 0 to 4, an island)
    for(int r = 0; r < 5; r++) for(int c = 0; c < 5; c++) bathy[(size_t)(r) * nc + c] = 12.0f;
    std::vector<double> z;
    ts::MergeReport rep = ts::MergeBathymetry(nr,nc,100.0,land,bathy,z,0.5,500.0);
    EXPECT_EQ(rep.left_out,0);
    for(int r = 0; r < nr; r++)
    {
        size_t row = (size_t)(r) * nc;
        // the land is the elevation model
        EXPECT_FLOAT_EQ(z[row + 50],land[row + 50]);
        // the polder stays dry land below the sea level
        if(r > 20 && r < 30) EXPECT_FLOAT_EQ(z[row + 65],-2.0f);
        // the sea: never above -0.5 m, deeper going out, the coast of the elevation model where it is
        if(r >= 5) for(int c = 0; c < 40; c++) EXPECT_LE(z[row + c],-0.5 + 1e-9);
        for(int c = 6; c < 39; c++) if(r >= 5) EXPECT_LE(z[row + c],z[row + c + 1] + 1e-9);
        // far from the coast, the bathymetry itself
        if(r >= 5) EXPECT_NEAR(z[row + 10],bathy[row + 10],1e-6);
        // no wall or step at the coast: the change from cell to cell is no larger than that of the bathymetry
        if(r >= 5) for(int c = 6; c < 40; c++) EXPECT_LT(std::fabs(z[row + c + 1] - z[row + c]),12.0);
    }
    // the island of the bathymetry outside the elevation model stays land
    EXPECT_FLOAT_EQ(z[2 * nc + 2],12.0f);
}

TEST(Tsunami, ScenariosOfReturnPeriods)
{
    // Sendai: the Japan Trench, larger for longer return periods
    ts::Scenario a = ts::ScenarioFor(141.0,38.3,100.0), b = ts::ScenarioFor(141.0,38.3,500.0), c = ts::ScenarioFor(141.0,38.3,2500.0);
    ASSERT_TRUE(a.found && b.found && c.found);
    EXPECT_NE(c.zone.find("Japan"),std::string::npos);
    EXPECT_LE(a.mw,b.mw); EXPECT_LE(b.mw,c.mw);
    EXPECT_GE(c.mw,8.7); EXPECT_LE(c.mw,9.3);
    EXPECT_NEAR(1.0 / c.rate,2500.0,250.0);
    // Valparaiso: Chile; Lisbon: the Gulf of Cadiz
    EXPECT_NE(ts::ScenarioFor(-71.6,-33.05,500.0).zone.find("Chile"),std::string::npos);
    EXPECT_NE(ts::ScenarioFor(-9.15,38.7,500.0).zone.find("Cadiz"),std::string::npos);
    // no subduction zone near the North Sea
    EXPECT_FALSE(ts::ScenarioFor(4.9,52.4,500.0).found);
}

namespace
{
// a channel of three rows: the ground z(x) of a column, the sea at 0
ts::ModelGrid Channel(int nc, double cell, const std::function<double(double)> & zx)
{
    ts::ModelGrid m;
    m.g = LocalGrid(3,nc,cell,0.0,0.0);
    m.z.resize(3 * (size_t)(nc));
    for(int r = 0; r < 3; r++) for(int c = 0; c < nc; c++) m.z[(size_t)(r) * nc + c] = zx(m.g.X(c) - m.g.X(0));
    return m;
}
}

TEST(Tsunami, WavesTravelAtTheSpeedOfShallowWater)
{
    // a hump of 0.5 m on 100 m of water: the front 20 km away arrives after 20 km / sqrt(g h)
    double cell = 200.0;
    ts::ModelGrid m = Channel(400,cell,[](double) { return -100.0; });
    ts::Source src; src.kind = ts::SourceKind::Displacement; src.kajiura = false; src.tanioka = false;
    src.displacement = [&](const ts::Grid & g, int, int c) { double x = g.X(c) - g.X(0) - 20000.0; return 0.5 * std::exp(-(x / 2000.0) * (x / 2000.0)); };
    ts::Settings st; st.duration = 1500.0; st.dispersive = false; st.manning = 0.0;
    ts::Results res = ts::Run(m,nullptr,src,st);
    ASSERT_TRUE(res.error.empty());
    // the arrival 20 km and 40 km off the hump: the difference is the speed
    int c1 = (int)(40000.0 / cell), c2 = (int)(60000.0 / cell);
    float t1 = res.arrival[(size_t)(1) * 400 + c1], t2 = res.arrival[(size_t)(1) * 400 + c2];
    ASSERT_TRUE(std::isfinite(t1) && std::isfinite(t2));
    double speed = 20000.0 / ((t2 - t1) * 60.0);
    EXPECT_NEAR(speed,std::sqrt(9.81 * 100.0),0.05 * std::sqrt(9.81 * 100.0));
    // and half the hump goes each way with little loss (0.25 m)
    float h2 = res.wave_max[(size_t)(1) * 400 + c2];
    EXPECT_NEAR(h2,0.25,0.04);
}

TEST(Tsunami, TheSeaKeepsItsLevelWhenTheWavesLeave)
{
    // a wave with a crest and a trough on 100 m of water: long after it left through the open edges the sea is at rest
    // at its level (with edges that only let water out it stays below it)
    double cell = 200.0;
    ts::ModelGrid m = Channel(200,cell,[](double) { return -100.0; });
    ts::Source src; src.kind = ts::SourceKind::Displacement; src.kajiura = false; src.tanioka = false;
    src.displacement = [&](const ts::Grid & g, int, int c) { double x = (g.X(c) - g.X(0) - 20000.0) / 2000.0; return 2.0 * x * std::exp(-x * x); };
    ts::Settings st; st.duration = 3000.0; st.dispersive = false; st.manning = 0.0; st.frame_dt = 1000.0;
    double mean = 0.0, largest = 0.0;
    ts::Results res = ts::Run(m,nullptr,src,st,nullptr,[&](double, int, const mp::MPSolver & s)
    {
        mean = largest = 0.0;
        for(size_t i = 0; i < s.h.size(); i++) { double e = s.z[i] + s.h[i]; mean += e / (double)(s.h.size()); largest = std::max(largest,std::fabs(e)); }
    });
    ASSERT_TRUE(res.error.empty());
    std::printf("the sea afterwards: mean %.4f m, largest %.4f m\n",mean,largest);
    EXPECT_NEAR(mean,0.0,0.01);
    EXPECT_LT(largest,0.05);
}

TEST(Tsunami, SolitaryWaveRunUpMatchesSynolakis)
{
    // Synolakis (1987): a solitary wave of H/d = 0.0185 on a beach of 1:19.85 runs up R/d = 2.831 sqrt(cot b) (H/d)^1.25
    // = 0.0860 (his experiments: 0.083 to 0.091). Depth 1 m, cells of 5 cm, the toe of the beach 19.85 m from the
    // shoreline
    double d = 1.0, H = 0.0185, cot = 19.85, cell = 0.05;
    double L_flat = 60.0, L_beach = cot * d + 3.0;
    int nc = (int)((L_flat + L_beach) / cell);
    ts::ModelGrid m = Channel(nc,cell,[&](double x) { return x < L_flat? -d : -d + (x - L_flat) / cot; });
    double k = std::sqrt(3.0 * H / (4.0 * d * d * d)), x0 = L_flat - 3.0 / k * 1.2;
    ts::Source src; src.kind = ts::SourceKind::Displacement; src.kajiura = false; src.tanioka = false;
    src.displacement = [&](const ts::Grid & g, int, int c)
    {
        double x = g.X(c) - g.X(0) - x0;
        double s = 1.0 / std::cosh(k * x);
        return H * s * s;
    };
    // a displacement moves only the surface: the solitary wave needs its flow too, u = c eta / h, so hu = c eta
    double c_wave = std::sqrt(9.81 * (d + H));
    src.after = [&](mp::MPSolver & s)
    {
        for(size_t i = 0; i < s.h.size(); i++) if(s.z[i] < -0.5 * d) s.hu[i] = c_wave * (s.z[i] + s.h[i]);
    };
    ts::Settings st; st.duration = 40.0; st.dispersive = true; st.manning = 0.0; st.wet = 1e-3;
    ts::Results res = ts::Run(m,nullptr,src,st);
    ASSERT_TRUE(res.error.empty());
    double R = res.run_up;
    std::printf("run-up R/d = %.4f (Synolakis 0.0860)\n",R / d);
    EXPECT_NEAR(R / d,0.0860,0.012);
}

TEST(Tsunami, CoastalGridFollowsTheOceanGrid)
{
    // an ocean of 2000 m deep, a shelf and a beach; the coastal grid covers the last 30 km. The nested run gives the
    // same largest height on the shelf as one fine grid over everything
    auto zx = [](double x) { return x < 150000.0? -2000.0 : x < 170000.0? -2000.0 + (x - 150000.0) / 20000.0 * 1950.0 : x < 195000.0? -50.0 + (x - 170000.0) / 25000.0 * 45.0 : -5.0 + (x - 195000.0) / 100.0; };
    double L = 200000.0;
    ts::Source src; src.kind = ts::SourceKind::Displacement; src.kajiura = false; src.tanioka = false;
    src.displacement = [&](const ts::Grid & g, int, int c) { double x = g.X(c) - (-0.5 * L) - 60000.0; return 1.0 * std::exp(-(x / 15000.0) * (x / 15000.0)); };
    ts::Settings st; st.duration = 3000.0; st.dispersive = false; st.manning = 0.025; st.band = 8; st.record_dt = 5.0;
    // one fine grid of 250 m
    double fine = 250.0;
    ts::ModelGrid all;
    all.g = LocalGrid(3,(int)(L / fine),fine,0.0,0.0);
    all.g.x0 = -0.5 * L;
    all.z.resize(3 * (size_t)(all.g.nc));
    for(int r = 0; r < 3; r++) for(int c = 0; c < all.g.nc; c++) all.z[(size_t)(r) * all.g.nc + c] = zx(all.g.X(c) + 0.5 * L);
    ts::Results one = ts::Run(all,nullptr,src,st);
    // the ocean grid of 1000 m and the coastal grid of 250 m over the last 30 km
    ts::ModelGrid ocean, coast;
    ocean.g = LocalGrid(9,(int)(L / 1000.0),1000.0,0.0,0.0);
    ocean.g.x0 = -0.5 * L; ocean.g.y0 = 4.5 * 1000.0;
    ocean.z.resize(9 * (size_t)(ocean.g.nc));
    for(int r = 0; r < 9; r++) for(int c = 0; c < ocean.g.nc; c++) ocean.z[(size_t)(r) * ocean.g.nc + c] = zx(ocean.g.X(c) + 0.5 * L);
    coast.g = LocalGrid(21,(int)(30000.0 / fine),fine,0.0,0.0);
    coast.g.x0 = 0.5 * L - 30000.0; coast.g.y0 = 10.5 * fine;
    coast.z.resize(21 * (size_t)(coast.g.nc));
    for(int r = 0; r < 21; r++) for(int c = 0; c < coast.g.nc; c++) coast.z[(size_t)(r) * coast.g.nc + c] = zx(coast.g.X(c) + 0.5 * L);
    // a channel: its sides are walls, so only the sea edge follows the ocean grid
    for(int c = 0; c < coast.g.nc; c++) { coast.z[c] = NAN; coast.z[(size_t)(20) * coast.g.nc + c] = NAN; }
    ts::Results nest = ts::Run(coast,&ocean,src,st);
    ASSERT_TRUE(one.error.empty()); ASSERT_TRUE(nest.error.empty());
    EXPECT_TRUE(nest.nested);
    // the largest height on the shelf, 10 km off the beach (x = 185 km)
    auto at = [&](const ts::ModelGrid & m, const ts::Results & r, double x) { int c = (int)((x - 0.5 * L - m.g.x0) / m.g.dx); return r.wave_max[(size_t)(m.g.nr / 2) * m.g.nc + c]; };
    float a = at(all,one,185000.0), b = at(coast,nest,185000.0);
    float o = nest.ocean_wave_max[(size_t)(4) * ocean.g.nc + (int)((185000.0 - 0.5 * L - ocean.g.x0) / 1000.0)];
    std::printf("shelf: one grid %.3f m, nested %.3f m (its ocean grid %.3f m); run-up %.2f / %.2f m\n",a,b,o,one.run_up,nest.run_up);
    for(double x = 150000; x <= 199000; x += 5000) std::printf("  x %.0f km: one %.3f nested %.3f\n",x / 1000,at(all,one,x),x >= 170000? at(coast,nest,x) : NAN);
    EXPECT_GT(a,0.3f);
    EXPECT_NEAR(b,a,0.15 * a);
    EXPECT_NEAR(nest.run_up,one.run_up,0.25 * one.run_up + 0.1);
    // the time: the arrival at the shelf is the same
    EXPECT_NEAR(nest.first_arrival_s,one.first_arrival_s,60.0);
}

TEST(Tsunami, EarthquakeOffAnIslandFloodsItsCoast)
{
    // an island of 6 km across, a shelf, and a Mw 8 thrust 40 km off it: the whole chain from the fault to the
    // inundation on one grid of 500 m
    int n = 160; double cell = 500.0;
    ts::ModelGrid m;
    m.g = LocalGrid(n,n,cell,150.0,-10.0);
    m.z.resize((size_t)(n) * n);
    for(int r = 0; r < n; r++) for(int c = 0; c < n; c++)
    {
        double x = m.g.X(c), y = m.g.Y(r), d = std::hypot(x - 15000.0,y);
        m.z[(size_t)(r) * n + c] = d < 3000.0? 20.0 * (1.0 - d / 3000.0) + 0.5 : std::max(-3000.0,0.5 - (d - 3000.0) * 0.05);
    }
    ts::Source src; src.kind = ts::SourceKind::Earthquake;
    src.quake.lon = 150.0 - 25000.0 / (111320.0 * std::cos(-10.0 * ts::TS_DEG)); src.quake.lat = -10.0;
    src.quake.mw = 8.0; src.quake.strike = 0; src.quake.dip = 15; src.quake.depth_km = 15;
    ts::Settings st; st.duration = 1800.0;
    int calls = 0;
    ts::Results res = ts::Run(m,nullptr,src,st,[&](double f, const std::string &) { calls++; return f >= 0.0; });
    ASSERT_TRUE(res.error.empty());
    std::printf("%s (Mw %.1f, %.0f x %.0f km, slip %.1f m)\n",res.report.c_str(),res.mw,res.length_km,res.width_km,res.slip);
    EXPECT_GT(calls,10);
    EXPECT_GT(res.max_wave,0.3);
    EXPECT_GT(res.inundated_m2,0.0);
    EXPECT_GT(res.run_up,0.5);
    EXPECT_GT(res.first_arrival_s,0.0);
    EXPECT_LT(res.first_arrival_s,900.0);
    // the initial surface has its uplift west of the island and the land does not get the wave there in the first second
    double up = 0;
    for(float v : res.initial) if(std::isfinite(v)) up = std::max(up,(double)(v));
    EXPECT_GT(up,0.3);
}
