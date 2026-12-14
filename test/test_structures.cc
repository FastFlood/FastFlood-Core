// Structures in the hazard models (model/structures/structures.h): their meshes, what blocks the flow, and the loads of
// water and wind against known values (hydrostatic and hydrodynamic forces, uplift of a submerged deck, the wind on a
// closed building).

#include <gtest/gtest.h>
#include "model/structures/structures.h"

using namespace fhstruct;

namespace
{
const Ground flat = [](double, double) { return 0.0; };
Structure Box10(double h)
{
    Structure s;
    s.name = "house";
    s.kind = Kind::Building;
    s.pts = {{0,0},{10,0},{10,10},{0,10}};
    s.height = h;
    return s;
}
double Volume(const Mesh & m)
{
    double v = 0;
    for(size_t i = 0; i < m.t.size(); i++)
    {
        P3 a = m.v[(size_t)(m.t[i][0])], b = m.v[(size_t)(m.t[i][1])], c = m.v[(size_t)(m.t[i][2])];
        v += Dot(a,Cross(b,c)) / 6.0;
    }
    return v;
}
}

TEST(Structures, MeshesAreClosedAndFaceOutwards)
{
    // a closed mesh with outward normals has the positive volume of the solid
    EXPECT_NEAR(Volume(Build(Box10(6),flat)),600.0,1e-6);
    Structure w; w.kind = Kind::Wall; w.pts = {{0,0},{20,0}}; w.height = 2; w.width = 0.5;
    EXPECT_NEAR(Volume(Build(w,flat)),20.0,1e-6);
    Structure l; l.kind = Kind::Levee; l.pts = {{0,0},{50,0}}; l.height = 3; l.crest = 4; l.slope = 2;
    EXPECT_NEAR(Volume(Build(l,flat)),50.0 * (4.0 + 3.0 * 2.0) * 3.0,1e-6);   // a trapezoid of crest 4, base 16
    // a building of any orientation of its outline (clockwise too)
    Structure cw = Box10(6);
    std::reverse(cw.pts.begin(),cw.pts.end());
    EXPECT_NEAR(Volume(Build(cw,flat)),600.0,1e-6);
    // an L-shaped building
    Structure L = Box10(3);
    L.pts = {{0,0},{10,0},{10,4},{4,4},{4,10},{0,10}};
    EXPECT_NEAR(Volume(Build(L,flat)),(100.0 - 36.0) * 3.0,1e-6);
}

TEST(Structures, BridgesBlockWithTheirPiersOnly)
{
    Structure b;
    b.name = "bridge";
    b.kind = Kind::Bridge;
    b.pts = {{0,0},{100,0}};
    b.deck_bottom = 6; b.pier_spacing = 30; b.pier_size = 1.5;
    // a valley: the river 4 m below the banks
    Ground valley = [](double x, double) { return x > 20 && x < 80? -4.0 : 0.0; };
    auto bars = Barriers(b,valley);
    ASSERT_EQ(bars.size(),3u);                 // piers at 20, 50 and 80 m: (100 - 2 x 30) / 2 = 20 from the ends
    for(const Barrier & r : bars) { EXPECT_FALSE(r.polygon); EXPECT_NEAR(std::hypot(r.pts[1].first - r.pts[0].first,r.pts[1].second - r.pts[0].second),1.5,1e-9); }
    EXPECT_NEAR(bars[1].height,10.0,1e-9);     // from the river bed (-4) to the deck (6 above the banks)
    // the mesh: a deck and three piers, faces named
    Mesh m = Build(b,valley);
    int piers = 0;
    for(const Face & f : m.faces) if(f.name.find("pier") != std::string::npos) piers++;
    EXPECT_EQ(piers,3);
    // an imported bridge: its parts on the ground block, the deck in the air does not
    Structure o;
    o.kind = Kind::Object;
    Mesh pier = Build(Box10(8),flat);          // a block from 0 to 8 m
    Structure deck = Box10(1);
    Mesh dm = Build(deck,flat);
    for(P3 & p : dm.v) { p.z += 8.0; p.x += 30.0; }
    o.object = pier;
    o.object.Append(dm);
    auto ob = Barriers(o,flat);
    ASSERT_EQ(ob.size(),1u);
    EXPECT_TRUE(ob[0].polygon);
    EXPECT_NEAR(ob[0].height,8.0,1e-9);
}

TEST(Structures, HydrostaticAndHydrodynamicForces)
{
    Mesh m = Refine(Build(Box10(6),flat),0.25);
    // still water 2 m deep all around: every wall gets 0.5 rho g h^2 B = 196 kN, they cancel
    Loads still = WaterLoads(m,flat,[](double, double) { return WaterSample{2.0,0.0,0.0,true}; });
    EXPECT_LT(still.Horizontal(),1e-6 * 196200.0 + 1.0);
    for(const FaceLoad & f : still.faces)
    {
        if(f.name.find("wall") == std::string::npos) continue;
        EXPECT_NEAR(f.Horizontal(),196200.0,0.02 * 196200.0) << f.name;
        EXPECT_NEAR(f.p_max,1000.0 * 9.81 * 2.0,0.03 * 19620.0);
        EXPECT_NEAR(f.wetted,20.0,0.5);
    }
    // a flow of 2 m/s to the east, 1 m deep: the drag 0.5 rho Cd u^2 h B = 40 kN on the west wall pushes east
    Loads flow = WaterLoads(m,flat,[](double, double) { return WaterSample{1.0,2.0,0.0,true}; });
    EXPECT_NEAR(flow.fx,40000.0,0.03 * 40000.0);
    EXPECT_NEAR(flow.fy,0.0,100.0);
    EXPECT_GT(flow.moment,0.0);
    bool west_impact = false;
    for(const FaceLoad & f : flow.faces) if(f.name.find("(west)") != std::string::npos) west_impact = f.impact > 4e4 && f.impact < 5e4;
    EXPECT_TRUE(west_impact);                   // pi W u / (2 g dt): 47.5 kN for 1000 lb at 2 m/s
}

TEST(Structures, ASubmergedDeckIsLifted)
{
    Structure b;
    b.kind = Kind::Bridge;
    b.pts = {{0,0},{40,0}};
    b.deck_bottom = 3; b.deck_thickness = 1; b.deck_width = 8; b.pier_spacing = 0;
    Mesh m = Refine(Build(b,flat),0.5);
    // water to 5 m: the deck (3 to 4 m) is under water; the buoyancy is its volume times rho g
    Loads L = WaterLoads(m,flat,[](double, double) { return WaterSample{5.0,0.0,0.0,true}; });
    EXPECT_NEAR(L.fz,40.0 * 8.0 * 1.0 * 1000.0 * 9.81,0.03 * 3139200.0);
    // water to 3.5 m: half of the deck
    Loads H = WaterLoads(m,flat,[](double, double) { return WaterSample{3.5,0.0,0.0,true}; });
    EXPECT_NEAR(H.fz,0.5 * 3139200.0,0.03 * 3139200.0);
}

TEST(Structures, WindOnABuilding)
{
    Mesh m = Refine(Build(Box10(10),flat),0.5);
    // 20 m/s from the west at every height: windward +0.8 and leeward -0.5 of q = 245 Pa over 100 m2: 31.9 kN to the east,
    // the roof lifted by 0.7 q over 100 m2: 17.2 kN
    Loads L = WindLoads(m,flat,[](double, double, double) { return WindSample{20.0,0.0,0.0,true}; });
    double q = 0.5 * 1.225 * 400.0;
    EXPECT_NEAR(L.fx,(0.8 + 0.5) * q * 100.0,0.02 * 1.3 * q * 100.0);
    EXPECT_NEAR(L.fy,0.0,1.0);
    EXPECT_NEAR(L.fz,0.7 * q * 100.0,0.02 * 0.7 * q * 100.0);
    // a profile: less load near the ground
    Loads P = WindLoads(m,flat,PowerLawWind(20.0,270.0,0.22));
    EXPECT_LT(P.fx,L.fx);
    EXPECT_GT(P.fx,0.3 * L.fx);
}

TEST(Structures, PeakOfASeries)
{
    Mesh m = Refine(Build(Box10(4),flat),0.5);
    Series s;
    for(double d : {0.5,1.5,1.0})
    {
        s.t.push_back(d);
        s.loads.push_back(WaterLoads(m,flat,[d](double x, double) { return WaterSample{x < 5? d : 0.0,0.0,0.0,true}; }));
    }
    Loads p = s.Peak();
    EXPECT_NEAR(p.Horizontal(),s.loads[1].Horizontal(),1e-6);
    EXPECT_NEAR(p.Horizontal(),0.5 * 1000.0 * 9.81 * 1.5 * 1.5 * 10.0,0.03 * 110362.0);
}
