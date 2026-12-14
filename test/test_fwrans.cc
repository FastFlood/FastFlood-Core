// the steady RANS wind solver (model/fastwind/rans): the atmospheric surface layer over flat ground, speed-up over a hill,
// the lee of a building, conservation of mass
#include <gtest/gtest.h>
#include <cmath>
#include "fastwind/rans/fwrans.h"

using fwrans::RansSolver;
using fwrans::RansParams;

namespace
{
// a grid of nx by ny cells of dx with the ground of f(x, y) (x east, y along the rows)
template<class F> void Grid(RansSolver & s, int nx, int ny, double dx, F f, RansParams p, std::vector<double> buildings = {})
{
    std::vector<double> t((size_t)(nx) * ny);
    for(int j = 0; j < ny; j++) for(int i = 0; i < nx; i++) t[(size_t)(j) * nx + i] = f((i + 0.5) * dx,(j + 0.5) * dx);
    s.Setup(nx,ny,dx,dx,t,buildings,{},p);
}
double Speed(const RansSolver & s, int i, int j, double height)
{
    std::vector<double> x, y, z;
    s.At(height,x,y,z);
    size_t c = (size_t)(j) * s.nx + i;
    return std::hypot(x[c],y[c]);
}
}

// over flat ground the solver keeps the inflow profile of the neutral surface layer (Richards and Hoxey 1993): the
// speed at 10 m and 50 m near the outflow is that of the inflow, the flow has no divergence and it converged
TEST(RansSuite, FlatGroundKeepsTheSurfaceLayer)
{
    RansSolver s;
    RansParams p;
    p.speed = 10.0; p.direction = 270.0; p.z0 = 0.03; p.top = 150.0; p.max_iterations = 3000;
    Grid(s,40,12,25.0,[](double, double) { return 0.0; },p);
    bool ok = s.Solve();
    EXPECT_TRUE(ok) << "residual " << s.residual << " after " << s.iterations;
    double u10 = Speed(s,34,6,10.0), u50 = Speed(s,34,6,50.0);
    EXPECT_NEAR(u10,10.0,0.5);
    EXPECT_NEAR(u50,s.Profile(50.0),0.05 * s.Profile(50.0));
    EXPECT_LT(s.MaxDivergence(),0.01);
}

// a round hill speeds the wind up over its top and slows it in its lee (as the measurements on Askervein hill and the
// linear theory of Jackson and Hunt (1975): a fractional speed-up of the order of the slope H / L)
TEST(RansSuite, HillSpeedsTheWindUp)
{
    RansSolver s;
    RansParams p;
    p.speed = 10.0; p.direction = 270.0; p.z0 = 0.03; p.top = 250.0; p.max_iterations = 4000;
    const double H = 40.0, L = 120.0, xc = 500.0, yc = 300.0;
    Grid(s,50,30,20.0,[&](double x, double y) { return H * std::exp(-(std::pow(x - xc,2) + std::pow(y - yc,2)) / (2 * L * L)); },p);
    s.Solve();
    double up = Speed(s,5,15,10.0), top = Speed(s,24,15,10.0), lee = Speed(s,31,15,10.0);
    double speedup = top / up - 1.0;
    EXPECT_GT(speedup,0.3) << "upstream " << up << " top " << top << " lee " << lee;
    EXPECT_LT(speedup,1.5);
    EXPECT_LT(lee,top);
    EXPECT_LT(s.MaxDivergence(),0.05);
}

// a building blocks the wind: slow in its lee, not slower beside it; the wind direction is followed (from the south the
// flow goes to the north, the lee is on the north side)
TEST(RansSuite, BuildingLeeAndDirection)
{
    for(double dir : {270.0,180.0})
    {
        RansSolver s;
        RansParams p;
        p.speed = 10.0; p.direction = dir; p.z0 = 0.05; p.top = 120.0; p.dz0 = 2.0; p.max_iterations = 3000;
        const int n = 40;
        std::vector<double> b((size_t)(n) * n,0.0);
        for(int j = 18; j < 22; j++) for(int i = 18; i < 22; i++) b[(size_t)(j) * n + i] = 20.0;
        Grid(s,n,n,5.0,[](double, double) { return 0.0; },p,b);
        s.Solve();
        // the lee: behind the building as seen from the wind; rows go south, so from the south the lee is at lower rows
        int li = dir == 270.0? 25 : 20, lj = dir == 270.0? 20 : 15;
        int si = dir == 270.0? 20 : 27, sj = dir == 270.0? 27 : 20;
        int ui = dir == 270.0? 5 : 20, uj = dir == 270.0? 20 : 35;
        double lee = Speed(s,li,lj,5.0), side = Speed(s,si,sj,5.0), up = Speed(s,ui,uj,5.0);
        EXPECT_LT(lee,0.6 * up) << "direction " << dir << ": lee " << lee << " side " << side << " upstream " << up;
        EXPECT_GT(side,0.8 * up) << "direction " << dir;
        std::vector<double> x, y, z;
        s.At(30.0,x,y,z);
        size_t c = (size_t)(5) * n + 5;
        if(dir == 270.0) { EXPECT_GT(x[c],5.0); EXPECT_NEAR(y[c],0.0,0.5); }
        else { EXPECT_LT(y[c],-5.0); EXPECT_NEAR(x[c],0.0,0.5); }
    }
}
