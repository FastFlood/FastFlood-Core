// EXPERIMENTAL: the gust mode (experimental/multihazard/mhgusts.h, lattice Boltzmann LES): the lattice gives the exact
// laminar profile of a flow driven by a body force over a wall (half Poiseuille), and the LES gives gusts as the codes
// know them: over rough flat ground a gust factor of 1.3 to 1.8 at 10 m, and in the wake of a block of buildings a
// lower mean wind with more turbulence than in the open.

#include <gtest/gtest.h>
#include "experimental/multihazard/mhgusts.h"

using namespace fhexp::multihazard;

TEST(ExperimentalGustsSuite, LaminarProfileOverAWall)
{
    //a film driven by a body force over a no-slip bed, slip at the top: u(z) = g / nu (H z - z^2 / 2)
    GustParams p;
    p.nx = 4; p.ny = 4; p.nz = 20;
    p.cs = 0.0; p.tau0 = 0.8;
    p.wall_model = false;
    p.spinup = 1e9;
    GustLBM L;
    L.Setup(p,{});
    L.periodic_x = true;
    // at rest, then the force
    for(size_t c = 0; c < L.N; c++) for(int q = 0; q < GustLBM::Q; q++) L.f[(size_t)(q) * L.N + c] = (float)(GustLBM::W(q));
    double g = 1e-6;
    L.fx_body = {(float)(g)};
    for(int s = 0; s < 20000; s++) L.Step();
    double nu = (p.tau0 - 0.5) / 3.0;
    double H = p.nz - 1.0;          // the wall half-way under layer 1, the slip plane half-way over the top layer
    double worst = 0, umax = g / nu * H * H / 2.0;
    for(int k = 1; k < p.nz; k++)
    {
        double rho = 0, u = 0;
        size_t c = L.Id(1,1,k);
        for(int q = 0; q < GustLBM::Q; q++) { double x = L.f[(size_t)(q) * L.N + c]; rho += x; u += x * GustLBM::CX()[q]; }
        u = (u + 0.5 * g) / rho;
        double z = k - 0.5;
        double ex = g / nu * (H * z - 0.5 * z * z);
        worst = std::max(worst,std::fabs(u - ex) / umax);
    }
    EXPECT_LT(worst,0.02) << "the largest error of the profile, relative to its top speed";
}

TEST(ExperimentalGustsSuite, GustFactorOverRoughGround)
{
    GustParams p;
    p.nx = 64; p.ny = 32; p.nz = 24; p.dl = 10.0;
    p.speed = 20.0; p.z0 = 0.1;
    p.spinup = 120.0; p.sample = 300.0;
    GustLBM L;
    L.Setup(p,{});
    ASSERT_TRUE(L.Run());
    // the middle of the box, away from the inflow and the outflow
    double m = 0, s = 0, gu = 0; int n = 0;
    for(int j = 0; j < p.ny; j++) for(int i = 20; i < 50; i++)
    {
        double a, b, c;
        L.Stats(i,j,a,b,c);
        m += a; s += b; gu += c; n++;
    }
    m /= n; s /= n; gu /= n;
    std::cout << "mean " << m << " m/s, sd " << s << ", turbulence " << s / m << ", gust " << gu << ", gust factor " << gu / m << std::endl;
    EXPECT_GT(m,0.6 * p.speed); EXPECT_LT(m,1.4 * p.speed);
    EXPECT_GT(gu / m,1.2);
    EXPECT_LT(gu / m,1.9);
    EXPECT_GT(s / m,0.08);
    EXPECT_LT(s / m,0.4);
}

TEST(ExperimentalGustsSuite, WakeOfABlockOfBuildings)
{
    GustParams p;
    p.nx = 80; p.ny = 40; p.nz = 20; p.dl = 5.0;
    p.speed = 15.0; p.z0 = 0.1;
    p.spinup = 60.0; p.sample = 180.0;
    std::vector<double> b((size_t)(p.nx) * p.ny,0.0);
    for(int j = 15; j < 25; j++) for(int i = 25; i < 32; i++) b[(size_t)(j) * p.nx + i] = 25.0;
    GustLBM L;
    L.Setup(p,{},{},{},b);
    ASSERT_TRUE(L.Run());
    auto at = [&](int i0, int i1, double & m, double & ti)
    {
        double a = 0, b = 0; int n = 0;
        for(int j = 17; j < 23; j++) for(int i = i0; i < i1; i++) { double x, y, z; L.Stats(i,j,x,y,z); a += x; b += y; n++; }
        m = a / n; ti = b / std::max(1e-9,a);
    };
    double m_up, t_up, m_wake, t_wake;
    at(12,20,m_up,t_up);
    at(34,42,m_wake,t_wake);
    std::cout << "upwind " << m_up << " m/s (turbulence " << t_up << "), wake " << m_wake << " m/s (" << t_wake << ")" << std::endl;
    EXPECT_LT(m_wake,0.7 * m_up);
    EXPECT_GT(t_wake,t_up);
}
