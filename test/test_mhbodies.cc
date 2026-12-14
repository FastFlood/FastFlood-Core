// (MinGW in strict C++ mode has no M_PI in <cmath>)
#include <cmath>
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
// EXPERIMENTAL: the rigid bodies of the multi-hazard system (experimental/multihazard/mhbodies.h, Jolt Physics) against
// what physics says: a ball rolls down an incline at 5/7 g sin(slope), a log in a river drifts at the speed of the water,
// a parked car stays in shallow slow water, floats in still water of about half a metre and is carried off by a fast
// flood, and the momentum a body takes from the flow is what the flow loses.

#include <gtest/gtest.h>
#include <cmath>
#include "experimental/multihazard/mhbodies.h"

using namespace fhexp::multihazard;

namespace
{
struct Water
{
    int nr, nc;
    double dx;
    std::vector<double> z, h, hu, hv;
    Water(int r, int c, double cell) : nr(r), nc(c), dx(cell), z((size_t)(r) * c,0.0), h(z), hu(z), hv(z) {}
    void Set(double depth, double u, double v = 0.0) { for(size_t i = 0; i < h.size(); i++) { h[i] = depth; hu[i] = depth * u; hv[i] = depth * v; } }
    FluidView View() const
    {
        FluidView f;
        f.nr = nr; f.nc = nc; f.dx = f.dy = dx;
        f.z = z.data(); f.h = h.data(); f.hu = hu.data(); f.hv = hv.data();
        return f;
    }
};
}

TEST(ExperimentalBodiesSuite, BallRollsDownAnInclineAsPhysicsSays)
{
    //an incline of 20 degrees falling to the east (x)
    int n = 200;
    double dx = 1.0, slope = std::tan(20.0 * M_PI / 180.0);
    std::vector<double> z((size_t)(n) * n);
    for(int r = 0; r < n; r++) for(int c = 0; c < n; c++) z[(size_t)(r) * n + c] = 100.0 - slope * c * dx;
    Bodies b;
    ASSERT_TRUE(b.Init(n,n,dx,dx,z,{})) << b.error;
    int id = b.AddBoulder(20.0,100.0,1.0);
    ASSERT_GE(id,0);
    b.Step(0.5,nullptr);   // (settles on the slope)
    BodyState s0 = b.State(id);
    double t = 3.0;
    b.Step(t,nullptr);
    BodyState s1 = b.State(id);
    //along the slope: s = v0 t + a t^2 / 2 with a = 5/7 g sin(theta) (a solid ball rolling without slipping)
    double a = 5.0 / 7.0 * 9.81 * std::sin(20.0 * M_PI / 180.0);
    double v0 = std::hypot(s0.vx,s0.vy);
    double along = (s1.x - s0.x) / std::cos(20.0 * M_PI / 180.0);
    double expect = v0 * t + 0.5 * a * t * t;
    EXPECT_NEAR(along,expect,0.08 * expect) << "rolled " << along << " m, physics " << expect << " m";
    EXPECT_NEAR(s1.z,s0.z,0.2);       // (straight down the slope)
}

TEST(ExperimentalBodiesSuite, LogDriftsWithTheRiver)
{
    Water w(40,400,1.0);
    w.Set(1.5,2.0);
    Bodies b;
    ASSERT_TRUE(b.Init(w.nr,w.nc,1.0,1.0,w.z,{})) << b.error;
    int id = b.AddLog(20.0,20.0,6.0,0.4,0.0);    // across the flow? direction 0 = along the rows: across x
    ASSERT_GE(id,0);
    FluidView f = w.View();
    for(int k = 0; k < 40; k++) b.Step(0.5,&f);
    BodyState s = b.State(id);
    EXPECT_TRUE(s.in_flow);
    EXPECT_NEAR(s.vx,2.0,0.25) << "the log drifts at " << s.vx << " m/s in water of 2 m/s";
    EXPECT_NEAR(s.vz,0.0,0.2);
    // it floats: its top above the surface, wood being lighter than water
    EXPECT_GT(s.y,1.5 - 0.2);
}

TEST(ExperimentalBodiesSuite, CarStaysFloatsOrIsCarriedOff)
{
    auto run = [](double depth, double speed, double & moved, double & lift)
    {
        Water w(40,200,0.5);
        w.Set(depth,speed);
        Bodies b;
        b.Init(w.nr,w.nc,0.5,0.5,w.z,{});
        int id = b.AddCar(30.0,10.0,90.0);     // facing east: the flow hits its back
        b.Step(1.0,nullptr);
        BodyState s0 = b.State(id);
        FluidView f = w.View();
        for(int k = 0; k < 20; k++) b.Step(0.25,&f);
        BodyState s1 = b.State(id);
        moved = s1.x - s0.x;
        lift = s1.y - s0.y;
    };
    double moved, lift;
    run(0.15,0.5,moved,lift);
    EXPECT_LT(std::fabs(moved),0.2) << "a car in 15 cm of slow water stays";
    EXPECT_LT(lift,0.05);
    run(0.8,0.0,moved,lift);
    EXPECT_GT(lift,0.15) << "a car floats in 80 cm of still water";
    run(0.4,3.0,moved,lift);
    EXPECT_GT(moved,2.0) << "a car in 40 cm of water at 3 m/s is carried off";
}

TEST(ExperimentalBodiesSuite, MomentumTakenFromTheFlowIsWhatTheBodyGets)
{
    Water w(20,100,1.0);
    w.Set(2.0,3.0);
    Bodies b;
    ASSERT_TRUE(b.Init(w.nr,w.nc,1.0,1.0,w.z,{})) << b.error;
    int id = b.AddLog(10.0,10.0,4.0,0.5,0.0);
    std::vector<double> dmx(w.h.size(),0.0), dmz(w.h.size(),0.0);
    FluidView f = w.View();
    b.Step(0.5,&f);    // (into the water)
    BodyState s0 = b.State(id);
    std::fill(dmx.begin(),dmx.end(),0.0);
    b.Step(1.0,&f,&dmx,&dmz);
    BodyState s1 = b.State(id);
    double taken = 0;
    for(double x : dmx) taken += x;
    double gained = s1.mass * (s1.vx - s0.vx);
    EXPECT_GT(taken,0.0);
    EXPECT_NEAR(taken,gained,0.15 * std::fabs(gained) + 1.0) << "the flow gave " << taken << " kg m/s, the log gained " << gained;
}

TEST(ExperimentalBodiesSuite, BuildingsStopABoulder)
{
    int n = 100;
    double slope = std::tan(25.0 * M_PI / 180.0);
    std::vector<double> z((size_t)(n) * n), bh((size_t)(n) * n,0.0);
    for(int r = 0; r < n; r++) for(int c = 0; c < n; c++) z[(size_t)(r) * n + c] = 100.0 - slope * c;
    for(int r = 40; r < 60; r++) for(int c = 60; c < 66; c++) bh[(size_t)(r) * n + c] = 8.0;
    Bodies b;
    ASSERT_TRUE(b.Init(n,n,1.0,1.0,z,bh)) << b.error;
    int id = b.AddBoulder(20.0,50.0,1.5);
    for(int k = 0; k < 40; k++) b.Step(0.25,nullptr);
    BodyState s = b.State(id);
    EXPECT_LT(s.x,60.0) << "the boulder passed the wall at x = 59.5";
    EXPECT_GT(s.peak_force,s.mass * 9.81) << "the impact is more than its weight";
}
