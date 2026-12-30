// (MinGW in strict C++ mode has no M_PI in <cmath>)
#include <cmath>
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
// the dynamic multiphase flow solver (model/multiphase): exact solutions and the properties the scheme must keep
#include <gtest/gtest.h>
#include <cmath>
#include <numeric>
#include "multiphase/mpsolver.h"
#include "multiphase/mpflowdebris.h"
#include "test_helpers.h"

using mp::MPSolver;
using mp::MP_G;

namespace
{
// a grid with a bed z(x, y) (x along the columns, y along the rows, cell centres)
template<class F> void Bed(MPSolver & s, F f)
{
    for(int r = 0; r < s.nr; r++) for(int c = 0; c < s.nc; c++) s.z[s.Id(r,c)] = f((c + 0.5) * s.dx,(r + 0.5) * s.dy);
}
double MaxSpeed(const MPSolver & s)
{
    double m = 0;
    for(size_t i = 0; i < s.h.size(); i++) if(s.h[i] > s.p.h_dry) m = std::max(m,std::hypot(s.hu[i],s.hv[i]) / s.h[i]);
    return m;
}
// dry granular material: the pore fluid is air, no water friction, Coulomb only
void DryGranular(MPSolver & s, double mu)
{
    s.p.rho_f = 1.2;
    s.p.manning = 0.0;
    s.p.mu_s = mu;
    s.p.use_mu_I = false;
    s.p.grain_drag = false;
}
}

// a lake at rest over a bumpy bed with islands stays at rest (well-balanced, also at the wet-dry edges)
TEST(MultiphaseSuite, LakeAtRestStaysAtRest)
{
    MPSolver s;
    s.Init(40,60,2.0,2.0);
    s.p.open_boundaries = false;
    Bed(s,[](double x, double y) { return 0.6 + 0.5 * std::sin(x * 0.15) * std::cos(y * 0.2); });
    for(size_t i = 0; i < s.h.size(); i++) s.SetMaterial((int)(i / s.nc),(int)(i % s.nc),std::max(0.0,1.0 - s.z[i]),0.0);
    std::vector<double> h0 = s.h;
    s.RunTo(60.0);
    double dh = 0;
    for(size_t i = 0; i < s.h.size(); i++) dh = std::max(dh,std::fabs(s.h[i] - h0[i]));
    EXPECT_LT(dh,1e-10);
    EXPECT_LT(MaxSpeed(s),1e-10);
}

// the dam break on a dry bed against the exact solution of Ritter (1892)
TEST(MultiphaseSuite, DamBreakMatchesRitter)
{
    MPSolver s;
    const double L = 200.0, dx = 0.5, h0 = 1.0, t = 8.0;
    s.Init(3,(int)(L / dx),dx,dx);
    s.p.open_boundaries = false;
    s.p.manning = 0.0;
    for(int r = 0; r < s.nr; r++) for(int c = 0; c < s.nc; c++) if((c + 0.5) * dx < L / 2) s.SetMaterial(r,c,h0,0.0);
    s.RunTo(t);
    double c0 = std::sqrt(MP_G * h0), err = 0, norm = 0, front = 0;
    for(int c = 0; c < s.nc; c++)
    {
        double x = (c + 0.5) * dx - L / 2;
        double he = x <= -c0 * t? h0 : (x >= 2 * c0 * t? 0.0 : std::pow(2 * c0 - x / t,2) / (9 * MP_G));
        double hn = s.h[s.Id(1,c)];
        err += std::fabs(hn - he) * dx; norm += he * dx;
        if(hn > 0.01 * h0) front = x;
    }
    EXPECT_LT(err / norm,0.02) << "front " << front << " of " << 2 * c0 * t;
    // the thin tip of a dry dam break is where every finite-volume scheme lags: the place where the depth is 1 % of h0,
    // at 2 c0 t - sqrt(9 g 0.01 h0) t exactly, within 10 % at this grid
    double tip = (2 * c0 - std::sqrt(9 * MP_G * 0.01 * h0)) * t;
    EXPECT_NEAR(front,tip,0.1 * tip);
}

// mass of the mixture and of the solids is kept exactly in a closed basin
TEST(MultiphaseSuite, MassAndSolidsAreConserved)
{
    MPSolver s;
    s.Init(50,50,2.0,2.0);
    s.p.open_boundaries = false;
    Bed(s,[](double x, double y) { return 0.3 * x + 0.1 * std::sin(y * 0.3); });
    for(int r = 15; r < 30; r++) for(int c = 35; c < 45; c++) s.SetMaterial(r,c,2.0,0.5,1.3);
    double v0 = s.Volume(), s0 = s.Solids();
    s.RunTo(40.0);
    EXPECT_NEAR(s.Volume(),v0,1e-9 * v0);
    EXPECT_NEAR(s.Solids(),s0,1e-9 * s0);
}

// a granular layer on a uniform slope steeper than its friction angle accelerates along the horizontal at
// g cos^2(theta) (tan(theta) - mu), which is g (sin(theta) - mu cos(theta)) along the slope
TEST(MultiphaseSuite, SlidingLayerAcceleratesAsCoulombPredicts)
{
    MPSolver s;
    const double tanb = 0.8, mu = 0.5;
    s.Init(5,200,1.0,1.0);
    DryGranular(s,mu);
    Bed(s,[&](double x, double) { return -tanb * x; });
    for(int r = 0; r < s.nr; r++) for(int c = 0; c < s.nc; c++) s.SetMaterial(r,c,1.0,0.6,0.0);
    s.RunTo(2.0);
    double cosb = 1.0 / std::sqrt(1.0 + tanb * tanb);
    double expected = MP_G * cosb * cosb * (tanb - mu) * 2.0;
    // the middle of the layer: no pressure gradient reaches it within two seconds
    size_t i = s.Id(2,100);
    EXPECT_NEAR(s.hu[i] / s.h[i],expected,0.01 * expected);
}

// the same layer on a slope gentler than its friction angle never moves (no creep, no jitter)
TEST(MultiphaseSuite, LayerBelowFrictionAngleStaysAtRest)
{
    MPSolver s;
    const double tanb = 0.4, mu = 0.5;
    s.Init(5,100,1.0,1.0);
    DryGranular(s,mu);
    s.p.open_boundaries = false;
    Bed(s,[&](double x, double) { return -tanb * x; });
    // the whole length, between walls: the ends of a layer, a step of its full depth, would slump
    for(int r = 0; r < s.nr; r++) for(int c = 0; c < s.nc; c++) s.SetMaterial(r,c,1.0,0.6,0.0);
    std::vector<double> h0 = s.h;
    s.RunTo(30.0);
    EXPECT_EQ(MaxSpeed(s),0.0);
    double dh = 0;
    for(size_t i = 0; i < s.h.size(); i++) dh = std::max(dh,std::fabs(s.h[i] - h0[i]));
    EXPECT_LT(dh,1e-12);
}

// a steep granular pile slumps and comes to rest with slopes near its angle of repose
TEST(MultiphaseSuite, PileSlumpsToItsAngleOfRepose)
{
    MPSolver s;
    const double mu = std::tan(30.0 * M_PI / 180.0);
    s.Init(3,160,0.25,0.25);
    DryGranular(s,mu);
    s.p.open_boundaries = false;
    for(int r = 0; r < s.nr; r++) for(int c = 70; c < 90; c++) s.SetMaterial(r,c,4.0,0.6,0.0);
    double v0 = s.Volume();
    s.RunTo(20.0);
    EXPECT_EQ(MaxSpeed(s),0.0);
    EXPECT_NEAR(s.Volume(),v0,1e-9 * v0);
    double steep = 0;
    for(int c = 1; c < s.nc; c++)
    {
        double a = s.h[s.Id(1,c)], b = s.h[s.Id(1,c - 1)];
        if(a > 0.05 && b > 0.05) steep = std::max(steep,std::fabs(a - b) / s.dx);
    }
    // the surface of the deposit at rest is not steeper than the friction allows, give or take one cell
    EXPECT_LE(steep,mu * 1.25);
    // and it spread: the deposit is wider than the column was
    int wet = 0;
    for(int c = 0; c < s.nc; c++) if(s.h[s.Id(1,c)] > 0.01) wet++;
    EXPECT_GT(wet,30);
}

// a column of sand that falls over spreads 1.2 times its height (Lube et al. 2005, columns up to 2.3 times as high as wide);
// without the earth pressure of the grains it runs twice as far
TEST(MultiphaseSuite, SandColumnSpreadsAsInTheLaboratory)
{
    auto spread = [](double ratio, bool earth_pressure)
    {
        MPSolver s;
        const double cell = 0.25, width = 10.0;
        s.Init(3,240,cell,cell);
        DryGranular(s,std::tan(31.0 * M_PI / 180.0));
        s.p.open_boundaries = false;
        s.p.earth_pressure = earth_pressure;
        for(int r = 0; r < s.nr; r++) for(int c = 0; c < 40; c++) s.SetMaterial(r,c,ratio * width,0.6,0.0);
        s.RunTo(20.0);
        int front = 0;
        for(int c = 0; c < s.nc; c++) if(s.h[s.Id(1,c)] > 0.01 * ratio * width) front = c;
        return ((front + 1) * cell - width) / (ratio * width);
    };
    for(double ratio : {0.5,1.0,1.5}) EXPECT_NEAR(spread(ratio,true),1.2,0.15);
    EXPECT_GT(spread(1.0,false),2.0);
}

// debris in a channel does not feel the walls beside it as a slope
TEST(MultiphaseSuite, AWallBesideTheFlowIsNoSlope)
{
    auto speed = [](double wall)
    {
        MPSolver s;
        s.Init(12,300,0.5,0.5);
        DryGranular(s,0.3);
        for(int r = 0; r < s.nr; r++) for(int c = 0; c < s.nc; c++) s.z[s.Id(r,c)] = -0.6 * c * s.dx + (r < 4 || r >= 8? wall : 0.0);
        for(int r = 4; r < 8; r++) for(int c = 0; c < s.nc; c++) s.SetMaterial(r,c,0.5,0.6,0.0);
        s.RunTo(3.0);
        return s.hu[s.Id(4,150)] / s.h[s.Id(4,150)];
    };
    double cosb = 1.0 / std::sqrt(1.36), exact = MP_G * cosb * cosb * 0.3 * 3.0;
    EXPECT_NEAR(speed(3.0),exact,0.02 * exact);
    EXPECT_NEAR(speed(30.0),speed(3.0),1e-6);
}

// water on a uniform slope reaches the velocity of Manning's formula (uniform flow)
TEST(MultiphaseSuite, WaterReachesManningVelocity)
{
    MPSolver s;
    const double S = 0.01, n = 0.03, depth = 0.5;
    s.Init(5,600,2.0,2.0);
    s.p.manning = n;
    Bed(s,[&](double x, double) { return -S * x; });
    for(int r = 0; r < s.nr; r++) for(int c = 0; c < s.nc; c++) s.SetMaterial(r,c,depth,0.0);
    // the middle, 600 m from the ends: the waves from the ends have not reached it after 80 s
    s.RunTo(80.0);
    size_t i = s.Id(2,300);
    double u = s.hu[i] / s.h[i];
    double expected = std::pow(s.h[i],2.0 / 3.0) * std::sqrt(S) / n;
    EXPECT_NEAR(u,expected,0.01 * expected);
}

// pore pressure: liquefied debris runs on a slope where the same material, drained, stops; as the pore pressure
// dissipates it comes to rest
TEST(MultiphaseSuite, LiquefiedDebrisRunsThenStopsAsPorePressureDissipates)
{
    const double tanb = 0.3;
    auto run = [&](double r_rel, double diffusivity, double t_end, double & speed_at_1s)
    {
        MPSolver s;
        s.Init(5,300,1.0,1.0);
        // drained at hydrostatic pressure the friction mu (1 - r) cos = 0.7 * 0.50 * 0.96 = 0.33 exceeds the slope 0.3
        s.p.mu_s = 0.7; s.p.use_mu_I = false; s.p.manning = 0.03;
        s.p.given.diffusivity = diffusivity;
        s.p.open_boundaries = false;
        Bed(s,[&](double x, double) { return -tanb * x; });
        // the whole length between walls: see LayerBelowFrictionAngleStaysAtRest
        for(int r = 0; r < s.nr; r++) for(int c = 0; c < s.nc; c++) s.SetMaterial(r,c,1.0,0.6,r_rel);
        speed_at_1s = -1;
        s.RunTo(t_end,[&](MPSolver & m) { if(speed_at_1s < 0 && m.time >= 1.0) speed_at_1s = MaxSpeed(m); return true; });
        double moving = 0;                                // the mean speed of the material
        for(size_t i = 0; i < s.h.size(); i++) moving += std::hypot(s.hu[i],s.hv[i]) * s.dx * s.dy;
        return moving / s.Volume();
    };
    double v1;
    // saturated at hydrostatic pressure: the buoyant friction holds it
    EXPECT_EQ(run(1.0,1e-3,20.0,v1),0.0);
    EXPECT_EQ(v1,0.0);
    // liquefied: r = 1, no effective stress; it moves, then stops as r decays to hydrostatic
    double end = run(2.0,0.02,400.0,v1);   // (r_rel 2: r = 1, clamped)
    EXPECT_GT(v1,0.5);
    EXPECT_LT(end,1e-3);                                  // (the deep end at the wall still settles)
}

// entrainment grows the flow by exactly the bed it takes
TEST(MultiphaseSuite, EntrainmentAddsWhatTheBedLoses)
{
    MPSolver s;
    s.Init(5,300,1.0,1.0);
    s.p.mu_s = 0.3; s.p.use_mu_I = false;
    s.p.entrainment = 0.01;
    s.p.open_boundaries = false;
    Bed(s,[&](double x, double) { return -0.5 * x; });
    for(int r = 0; r < s.nr; r++) for(int c = 10; c < 30; c++) s.SetMaterial(r,c,1.0,0.6,1.5);
    for(int r = 0; r < s.nr; r++) for(int c = 30; c < 250; c++) s.erodible[s.Id(r,c)] = 0.5;
    double v0 = s.Volume();
    s.RunTo(15.0);
    double eroded = std::accumulate(s.eroded.begin(),s.eroded.end(),0.0) * s.dx * s.dy;
    EXPECT_GT(eroded,1.0);
    EXPECT_NEAR(s.Volume(),v0 + eroded,1e-9 * (v0 + eroded));
    EXPECT_NEAR(s.volume_in,eroded,1e-9 * eroded);
}

// an inflow hydrograph adds its volume, and what leaves through the open edge is counted
TEST(MultiphaseSuite, InflowAndOutflowBalance)
{
    MPSolver s;
    s.Init(5,100,2.0,2.0);
    Bed(s,[&](double x, double) { return -0.02 * x; });
    mp::MPInflow in;
    in.r = 2; in.c = 2; in.t = {0,30,60}; in.q = {0,4,0}; in.alpha = 0.3;
    s.inflows.push_back(in);
    s.RunTo(200.0);
    EXPECT_NEAR(s.volume_in,120.0,0.5);
    EXPECT_NEAR(s.Volume() + s.volume_out,s.volume_in,1e-6 * s.volume_in);
}

// a round column of debris collapses the same in every direction (no preference of the grid axes beyond its cells)
TEST(MultiphaseSuite, RoundCollapseIsSymmetric)
{
    MPSolver s;
    const int n = 61;
    s.Init(n,n,0.5,0.5);
    s.p.mu_s = 0.4; s.p.use_mu_I = true; s.p.open_boundaries = false;
    for(int r = 0; r < n; r++) for(int c = 0; c < n; c++)
    {
        double d = std::hypot(r - 30,c - 30) * 0.5;
        if(d < 4.0) s.SetMaterial(r,c,3.0,0.55,1.4);
    }
    s.RunTo(6.0);
    double asym = 0, peak = 0;
    for(int r = 0; r < n; r++) for(int c = 0; c < n; c++)
    {
        peak = std::max(peak,s.h[s.Id(r,c)]);
        asym = std::max(asym,std::fabs(s.h[s.Id(r,c)] - s.h[s.Id(c,r)]));                 // the diagonal mirror
        asym = std::max(asym,std::fabs(s.h[s.Id(r,c)] - s.h[s.Id(n - 1 - r,c)]));         // up and down
        asym = std::max(asym,std::fabs(s.h[s.Id(r,c)] - s.h[s.Id(r,n - 1 - c)]));         // left and right
    }
    EXPECT_LT(asym,1e-9 * peak);
}

// a thin layer on a coarse grid of a steep slope (each cell 8 m lower than the last, the layer 0.5 m deep) still
// feels the whole slope: its mean velocity grows at g cos^2(theta) (tan(theta) - mu) (a bed of steps would hold it), and
// the distance its centre of mass travels converges to the exact one as the cells get smaller
TEST(MultiphaseSuite, ThinLayerOnSteepCoarseGridFeelsTheWholeSlope)
{
    const double tanb = 0.8, mu = 0.4, t = 4.0;
    const double cosb = 1.0 / std::sqrt(1.0 + tanb * tanb);
    const double a = MP_G * cosb * cosb * (tanb - mu);
    double last_err = 1e9;
    for(double dx : {10.0,5.0,2.5})
    {
        MPSolver s;
        int n = (int)(2000.0 / dx);
        s.Init(3,n,dx,dx);
        DryGranular(s,mu);
        s.p.open_boundaries = false;
        Bed(s,[&](double x, double) { return -tanb * x; });
        for(int r = 0; r < s.nr; r++) for(int c = 0; c < n; c++) { double x = (c + 0.5) * dx; if(x > 200.0 && x < 300.0) s.SetMaterial(r,c,0.5,0.6,0.0); }
        auto mean = [&](double & u) { double m = 0, mx = 0, p = 0; for(int c = 0; c < n; c++) { size_t i = s.Id(1,c); m += s.h[i]; mx += s.h[i] * (c + 0.5) * dx; p += s.hu[i]; } u = p / m; return mx / m; };
        double u0, u;
        double x0 = mean(u0);
        s.RunTo(t);
        double moved = mean(u) - x0;
        EXPECT_NEAR(u,a * t,0.03 * a * t) << "cells of " << dx << " m";
        double err = std::fabs(moved - 0.5 * a * t * t);
        EXPECT_LT(err,last_err) << "cells of " << dx << " m";
        last_err = err;
    }
    // at 2.5 m cells within 10 %
    EXPECT_LT(last_err,0.1 * 0.5 * a * t * t);
}

namespace
{
// the times the surface at a cell crosses its mean upwards (between t0 and t1)
struct Gauge { int c; std::vector<double> t, eta; };
double MeanCrossingLag(const Gauge & a, const Gauge & b, double t0, double t1, double level)
{
    auto ups = [&](const Gauge & g)
    {
        std::vector<double> x;
        for(size_t i = 1; i < g.t.size(); i++)
            if(g.t[i] >= t0 && g.t[i] <= t1 && g.eta[i - 1] < level && g.eta[i] >= level)
                x.push_back(g.t[i - 1] + (level - g.eta[i - 1]) / (g.eta[i] - g.eta[i - 1]) * (g.t[i] - g.t[i - 1]));
        return x;
    };
    std::vector<double> xa = ups(a), xb = ups(b);
    // pair every crossing of a with the first crossing of b after it
    double s = 0; int n = 0;
    for(double t : xa) for(double u : xb) if(u > t) { s += u - t; n++; break; }
    return n > 0? s / n : -1.0;
}

// the phase speed of regular waves made at the west end of a flat channel, measured between two gauges
double PhaseSpeed(bool dispersive, double depth, double period, double & airy)
{
    MPSolver s;
    const double dx = 0.2;
    s.Init(3,500,dx,dx);
    s.p.manning = 0.0;
    s.p.open_boundaries = false;
    s.p.dispersive = dispersive;
    for(int r = 0; r < s.nr; r++) for(int c = 0; c < s.nc; c++) s.SetMaterial(r,c,depth,0.0);
    mp::MPWaveMaker wm;
    wm.edge = 0; wm.width = 6.0;
    wm.waves.push_back({0.005,period,0.0,0.0});
    s.wavemakers.push_back(wm);
    s.still_level = depth;
    Gauge g1{100,{},{}}, g2{120,{},{}};   // (4 m apart: less than a wavelength, so the crossings pair up)
    s.RunTo(45.0,[&](MPSolver & m)
    {
        for(Gauge * g : {&g1,&g2}) { g->t.push_back(m.time); g->eta.push_back(m.z[m.Id(1,g->c)] + m.h[m.Id(1,g->c)]); }
        return true;
    });
    double k = mp::MPWaveNumber(period,depth);
    airy = 2.0 * M_PI / period / k;
    double lag = MeanCrossingLag(g1,g2,15.0,40.0,depth);
    return lag > 0? 20 * dx / lag : -1.0;
}
}

// waves of kh = 1 travel at the speed of linear wave theory with the dispersive terms (within 4 %; the one-layer
// model is 2.6 % fast at kh = 1), and at the shallow-water speed sqrt(g h), 15 % too fast, without them
TEST(MultiphaseSuite, DispersiveWavesTravelAtTheirPhaseSpeed)
{
    const double depth = 1.0;
    const double period = 2.0 * M_PI / std::sqrt(MP_G * 1.0 * std::tanh(1.0));   // kh = 1
    double airy;
    double cd = PhaseSpeed(true,depth,period,airy);
    double cs = PhaseSpeed(false,depth,period,airy);
    EXPECT_NEAR(cd,airy,0.04 * airy) << "dispersive " << cd << ", shallow water " << cs << ", linear theory " << airy;
    EXPECT_GT(cs,1.08 * airy);
    EXPECT_LT(std::fabs(cd - airy),std::fabs(cs - airy));
}

// a solitary wave runs up a plane beach of 1:19.85 to the height of Synolakis (1987), R / d = 2.831 sqrt(cot beta)
// (H / d)^(5/4) for a wave that does not break (H / d = 0.0185, the laboratory case of that paper)
TEST(MultiphaseSuite, SolitaryWaveRunsUpAsSynolakis)
{
    const double d = 1.0, H = 0.0185, cotb = 19.85, dx = 0.1;
    const double x_toe = 60.0;
    MPSolver s;
    s.Init(3,(int)(110.0 / dx),dx,dx);
    s.p.manning = 0.0;
    s.p.open_boundaries = false;
    s.p.dispersive = true;
    s.p.h_dry = 1e-6;
    double gam = std::sqrt(3.0 * H / (4.0 * d * d * d)), c = std::sqrt(MP_G * (d + H));
    double xc = x_toe - std::acosh(std::sqrt(20.0)) / gam;
    for(int r = 0; r < s.nr; r++) for(int k = 0; k < s.nc; k++)
    {
        double x = (k + 0.5) * dx;
        double zb = x < x_toe? -d : -d + (x - x_toe) / cotb;
        s.z[s.Id(r,k)] = zb;
        double eta = H / std::pow(std::cosh(gam * (x - xc)),2.0);
        double depth = eta - zb;
        if(depth > 0.0)
        {
            s.SetMaterial(r,k,depth,0.0);
            s.hu[s.Id(r,k)] = depth * c * eta / (d + eta);
        }
    }
    double runup = -1e9;
    s.RunTo(40.0,[&](MPSolver & m)
    {
        for(int k = 0; k < m.nc; k++) if(m.h[m.Id(1,k)] > 1e-4) runup = std::max(runup,m.z[m.Id(1,k)]);
        return true;
    });
    double R = d * 2.831 * std::sqrt(cotb) * std::pow(H / d,1.25);
    EXPECT_NEAR(runup,R,0.12 * R) << "run-up " << runup << " m, Synolakis " << R << " m";
}

// a lake at rest stays at rest with the dispersive terms on
TEST(MultiphaseSuite, LakeAtRestStaysAtRestWithDispersion)
{
    MPSolver s;
    s.Init(30,40,2.0,2.0);
    s.p.open_boundaries = false;
    s.p.dispersive = true;
    Bed(s,[](double x, double y) { return 0.6 + 0.5 * std::sin(x * 0.15) * std::cos(y * 0.2); });
    for(size_t i = 0; i < s.h.size(); i++) s.SetMaterial((int)(i / s.nc),(int)(i % s.nc),std::max(0.0,1.0 - s.z[i]),0.0);
    s.RunTo(30.0);
    EXPECT_LT(MaxSpeed(s),1e-10);
    double q = 0;
    for(double x : s.hq) q = std::max(q,std::fabs(x));
    EXPECT_LT(q,1e-10);
}

// --- water and solids with their own velocity -------------------------------------------------------------------

// the drag gives the water what it takes from the solids: both end at one velocity, and the momentum stays
TEST(MultiphaseSuite, DragKeepsTheMomentum)
{
    MPSolver s;
    s.Init(5,40,1.0,1.0);
    s.p.manning = 0.0; s.p.mu_s = 0.0; s.p.use_mu_I = false; s.p.grain_drag = false; s.p.given = {0.0,0.0,-1.0}; s.p.open_boundaries = true;
    for(int r = 0; r < s.nr; r++) for(int c = 0; c < s.nc; c++) s.SetMaterial(r,c,2.0,0.5);
    const double Xs = 2.65 / 3.65;
    s.hdu.assign(s.h.size(),-4.0); s.hdv.assign(s.h.size(),0.0);          // water at 2 m/s, solids at rest
    for(double & x : s.hu) x = 2.0 * (1.0 - Xs) * 2.0;
    const size_t i = s.Id(2,20);
    s.RunTo(1.0);
    EXPECT_NEAR(s.hu[i] / s.h[i],2.0 * (1.0 - Xs),1e-9);
    EXPECT_NEAR(s.hdu[i],0.0,1e-6);
}

// on a slope the solids, held by their friction, stay behind the water by the friction over the drag
TEST(MultiphaseSuite, SolidsStayBehindTheWaterByFrictionOverDrag)
{
    MPSolver s;
    s.Init(5,200,1.0,1.0);
    s.p.manning = 0.0; s.p.mu_s = 0.3; s.p.use_mu_I = false; s.p.grain_drag = false; s.p.given = {0.0,0.0,-1.0}; s.p.grains.size = 0.05;
    Bed(s,[](double x, double) { return -0.4 * x; });
    for(int r = 0; r < s.nr; r++) for(int c = 0; c < s.nc; c++) s.SetMaterial(r,c,2.0,0.5);
    s.RunTo(2.0);
    const size_t i = s.Id(2,120);
    const double cos2 = 1.0 / 1.16, rel = 2.65, d = 0.5 * rel + 0.5, Xs = 0.5 * rel / d, r = s.hr[i] / s.h[i];
    const double friction = 0.3 * (1.0 - r) * MP_G * cos2;                 // of the mixture
    const double drag = MP_G * (rel - 1.0) / mp::MPMixtureOf(s.p.grains,0.5,1000.0,{}).fall * (0.5 / rel + 0.5);
    EXPECT_NEAR(-s.hdu[i] / s.h[i],friction / Xs / drag,0.02 * friction / Xs / drag);
    // the mixture as a whole goes as with one velocity
    EXPECT_NEAR(s.hu[i] / s.h[i],2.0 * (MP_G * cos2 * 0.4 - friction),0.01 * s.hu[i] / s.h[i]);
}

// heavy debris that runs into water: solids, volume and momentum are kept on a flat bed without friction
TEST(MultiphaseSuite, DebrisIntoWaterKeepsTheMomentum)
{
    MPSolver s;
    s.Init(3,400,1.0,1.0);
    s.p.manning = 0.0; s.p.mu_s = 0.0; s.p.use_mu_I = false; s.p.grain_drag = false; s.p.given = {0.0,0.0,-1.0};
    for(int r = 0; r < s.nr; r++) for(int c = 0; c < s.nc; c++)
    {
        const bool debris = c >= 150 && c < 200;
        s.SetMaterial(r,c,debris? 2.0 : 1.0,debris? 0.6 : 0.0);
        if(debris) s.hu[s.Id(r,c)] = 2.0 * 5.0;
    }
    auto momentum = [&]() { double m = 0; for(size_t i = 0; i < s.h.size(); i++) m += s.hu[i] * s.DensityAt(s,i); return m; };
    const double v0 = s.Volume(), s0 = s.Solids();
    s.Step();                                 // (in the first step a face between cells at rest is still a wall)
    const double m0 = momentum();
    s.RunTo(8.0);
    EXPECT_NEAR(momentum(),m0,1e-6 * m0);
    EXPECT_NEAR(s.Volume(),v0,1e-9 * v0);
    EXPECT_NEAR(s.Solids(),s0,1e-9 * s0);
}

// the script function: water alone as the solver, a dry layer with the exact acceleration in every direction, and an
// answer that does not depend on the threads or on the number of calls
TEST(MultiphaseSuite, FlowDebrisMovesWaterAndSolids)
{
    const int n = 41;
    auto map = [&](double v)
    {
        std::unique_ptr<GeoMapf> m(new GeoMapf(MaskedRaster<float>(n,n,0.0,0.0,2.0,-2.0),FHTestWKT(),""));
        for(int r = 0; r < n; r++) for(int c = 0; c < n; c++) m->data[r][c] = (float)(v);
        return m;
    };
    auto run = [&](double slope, double direction, double water, double solids, double friction, int calls)
    {
        auto dem = map(0), man = map(0), h = map(water), zero = map(0), hs = map(solids), ifa = map(friction), rs = map(0.01), d = map(2650);
        for(int r = 0; r < n; r++) for(int c = 0; c < n; c++) dem->data[r][c] = (float)(-slope * 2.0 * (c * std::cos(direction) + r * std::sin(direction)));
        std::vector<std::unique_ptr<GeoMapf>> x;
        for(const auto * m : {&h,&zero,&zero,&hs,&zero,&zero,&ifa,&rs,&d}) x.emplace_back((*m)->GetCopy());
        for(int k = 0; k < calls; k++)
        {
            auto y = mp::FlowDebris(dem.get(),man.get(),x[0].get(),x[1].get(),x[2].get(),x[3].get(),x[4].get(),x[5].get(),x[6].get(),x[7].get(),x[8].get(),1.0f,(float)(1.0 / calls),0.4f);
            for(size_t i = 0; i < y.size(); i++) x[i].reset(y[i]);
        }
        const int m = n / 2, k = solids > 0.0? 4 : 1;
        return std::hypot(x[k]->data[m][m],x[k + 1]->data[m][m]);
    };
    const double friction = 10.0 * M_PI / 180.0;
    for(double angle : {15.0,30.0,40.0}) for(double direction : {0.0,0.5,M_PI / 4.0,M_PI / 2.0})
    {
        const double t = std::tan(angle * M_PI / 180.0), exact = MP_G / (1.0 + t * t) * (t - std::tan(friction));
        EXPECT_NEAR(run(t,direction,0.0,2.0,friction,1),exact,0.01 * exact) << angle << " degrees";
    }
    EXPECT_NEAR(run(0.1,0.0,1.0,0.0,friction,1),MP_G * 0.1,0.01);
    EXPECT_NEAR(run(0.4,0.3,1.0,1.0,friction,20),run(0.4,0.3,1.0,1.0,friction,1),0.02);
}

// a dry avalanche without turbulence over a steep bed full of crests and pits: a thin layer on a crest gets no push of a deep one,
// so nothing goes faster than the fall and the pressure of the release can give. The solids at the peak are those of the release
TEST(MultiphaseSuite, ThinLayersOnCrestsStayWithinTheEnergyOfTheFall)
{
    const int n = 60;
    MPSolver s;
    s.Init(n,n,10.0,10.0);
    DryGranular(s,0.45);
    Bed(s,[](double x, double y) { return -0.7 * x + 9.0 * std::sin(x * 0.17) * std::cos(y * 0.13) + 5.0 * std::sin(y * 0.29 + x * 0.05); });
    for(int r = 20; r < 40; r++) for(int c = 5; c < 20; c++) s.SetMaterial(r,c,1.0 + 2.0 * ((r * 7 + c * 3) % 9),0.6,0.0);
    s.RunTo(10.0);
    const double fall = 0.7 * 10.0 * n + 28.0, most = std::sqrt(2.0 * MP_G * fall) + 2.0 * std::sqrt(MP_G * 17.0);
    double fastest = 0.0;
    for(size_t i = 0; i < s.h.size(); i++)
    {
        fastest = std::max(fastest,s.v_max[i]);
        if(s.h_max[i] > 0.01) { EXPECT_NEAR(s.a_peak[i],0.6,1e-6); }
    }
    EXPECT_LT(fastest,most);
}

// what the grains do follows from their size and number: mud with much clay and silt has a yield stress and keeps its larger grains
// afloat, gravel in water does neither
TEST(MultiphaseSuite, TheGrainsSetTheMixture)
{
    using namespace mp;
    const MPGrains gravel{0.02,0.0,1e-5,2650.0}, mud{0.0005,0.6,5e-6,2650.0};
    const MPMixture g = MPMixtureOf(gravel,0.6,1000.0,{}), m = MPMixtureOf(mud,0.45,1000.0,{}), thin = MPMixtureOf(mud,0.2,1000.0,{});
    EXPECT_EQ(g.yield,0.0);
    EXPECT_EQ(g.contact,1.0);
    EXPECT_NEAR(g.hydrostatic,1.0 / (1.0 + 1.65 * 0.6),1e-9);
    EXPECT_GT(m.yield,10.0); EXPECT_LT(m.yield,100.0);           // natural muds at this density: O'Brien and Julien (1988)
    EXPECT_GT(m.viscosity,0.1); EXPECT_LT(m.viscosity,10.0);
    EXPECT_LT(m.contact,0.1);
    EXPECT_GT(m.hydrostatic,0.85);
    EXPECT_LT(thin.yield,0.1 * m.yield);
    EXPECT_LT(m.leak,1e-3 * g.leak);
    EXPECT_GT(MPDiffusivity(m,0.45,1e4,{}),5.0 * MPDiffusivity(m,0.45,0.0,{}));
    EXPECT_EQ(MPMixtureOf(mud,0.45,1000.0,{2.0,300.0,0.5}).yield,300.0);
}

// a layer of mud in a flume: friction of the yield stress and the viscosity balance gravity, u = h (rho g h S - tau) / (3 eta)
TEST(MultiphaseSuite, MudFlowsAtTheSpeedOfItsViscosity)
{
    MPSolver s;
    s.Init(3,400,1.0,1.0);
    s.p.manning = 0.0; s.p.mu_s = 0.0; s.p.use_mu_I = false; s.p.grain_drag = false;
    s.p.given = {200.0,500.0,-1.0};
    Bed(s,[](double x, double) { return -0.1 * x; });
    for(int r = 0; r < s.nr; r++) for(int c = 0; c < s.nc; c++) s.SetMaterial(r,c,1.0,0.45);
    s.RunTo(18.0);
    const size_t i = s.Id(1,120);
    const double cos2 = 1.0 / 1.01, h = s.h[i], weight = h * 1000.0 * (1.0 + 1.65 * 0.45) * MP_G * cos2 * 0.1;
    EXPECT_NEAR(s.hu[i] / h,h * (weight - 500.0) / (3.0 * 200.0),0.03) << "depth " << h;
}

// the viscous stress along the flow spreads a shear layer as a diffusion, and keeps the momentum
TEST(MultiphaseSuite, ViscosityEvensOutAShearLayer)
{
    MPSolver s;
    s.Init(80,60,0.5,0.5);
    s.p.open_boundaries = false; s.p.manning = 0.0; s.p.mu_s = 0.0; s.p.use_mu_I = false; s.p.grain_drag = false; s.p.two_phase = false;
    for(int r = 0; r < s.nr; r++) for(int c = 0; c < s.nc; c++) s.SetMaterial(r,c,1.0,0.4);
    // only the stress between the rows, without the friction at the bed
    s.p.given = {400.0,0.0,-1.0};
    s.StableDt(); s.table_ = mp::MPMixtureTable(s.p.grains,s.p.rho_f,s.p.given);
    for(int r = 0; r < s.nr; r++) for(int c = 0; c < s.nc; c++) s.hu[s.Id(r,c)] = r < 40? 1.0 : -1.0;
    const double nu = 400.0 / (1000.0 * (1.0 + 1.65 * 0.4)), dt = 0.05;
    for(int k = 0; k < 200; k++) s.Viscous(dt);
    double sum = 0.0;
    for(int r = 0; r < s.nr; r++)
    {
        const double y = (r + 0.5 - 40.0) * 0.5;
        sum += s.hu[s.Id(r,30)];
        EXPECT_NEAR(s.hu[s.Id(r,30)],-std::erf(y / std::sqrt(4.0 * nu * 10.0)),0.02) << "row " << r;
    }
    EXPECT_NEAR(sum,0.0,1e-6);
}

// rock that is not broken slides down as a block and keeps its shape; broken it spreads. At a sharp bend it breaks
TEST(MultiphaseSuite, ABlockKeepsItsShapeUntilItBreaks)
{
    auto run = [](double broken, double strength, bool bend)
    {
        auto s = std::make_unique<MPSolver>();
        s->Init(5,400,1.0,1.0);
        DryGranular(*s,0.3);
        s->p.grain_drag = false; s->p.rock_strength = strength;
        Bed(*s,[bend](double x, double) { return bend && x > 150.0? -90.0 - 0.32 * (x - 150.0) : -0.6 * x; });
        for(int r = 0; r < 5; r++) for(int c = 40; c < 60; c++) { s->SetMaterial(r,c,5.0,0.6,0.0); s->SetProperty(mp::MP_BROKEN,r,c,broken); }
        s->highest[mp::MP_BROKEN] = 1.0;
        s->RunTo(bend? 12.0 : 6.0);
        return s;
    };
    auto length = [](const MPSolver & s) { int n = 0; for(int c = 0; c < s.nc; c++) n += s.h[s.Id(2,c)] > 0.25; return n; };
    EXPECT_LE(length(*run(0.0,0.0,false)),30);               // 20 cells, and what the grid smears
    EXPECT_GT(length(*run(1.0,0.0,false)),40);
    auto whole = run(0.0,0.0,true), broke = run(0.0,1000.0,true);
    EXPECT_GT(length(*broke),1.5 * length(*whole));
}

// erosion by the stress of the flow above the strength of the bed does not run away on a deep bed, as a growth with the depth does
TEST(MultiphaseSuite, ErosionByStressDoesNotRunAway)
{
    auto depth = [](double erosion, double growth)
    {
        MPSolver s;
        s.Init(3,1500,2.0,2.0);
        s.p.grains.fines = 0.1; s.p.mu_s = 0.55; s.p.manning = 0.05; s.p.bed_r = 1.48;
        s.p.erosion = erosion; s.p.entrainment = growth;
        Bed(s,[](double x, double) { return -0.4 * x; });
        for(int r = 0; r < s.nr; r++) for(int c = 0; c < s.nc; c++) s.erodible[s.Id(r,c)] = 50.0;
        for(int r = 0; r < s.nr; r++) for(int c = 5; c < 30; c++) s.SetMaterial(r,c,2.0,0.6,1.48);
        s.RunTo(60.0);
        return *std::max_element(s.eroded.begin(),s.eroded.end());
    };
    const double by_stress = depth(1.0,0.0), by_growth = depth(0.0,0.02);
    EXPECT_GT(by_stress,0.05);
    EXPECT_LT(by_stress,10.0);
    EXPECT_GT(by_growth,3.0 * by_stress);
}

// grains of another density and a rough patch: the mass of each kind of solids stays, and the properties go with the solids
TEST(MultiphaseSuite, PropertiesMoveWithTheSolids)
{
    MPSolver s;
    s.Init(20,60,2.0,2.0);
    s.p.open_boundaries = false; s.p.mu_s = 0.2; s.p.manning = 0.02;
    Bed(s,[](double x, double) { return -0.1 * x; });
    for(int r = 5; r < 15; r++) for(int c = 5; c < 25; c++) s.SetMaterial(r,c,2.0,0.4);
    for(int r = 5; r < 15; r++) for(int c = 5; c < 15; c++) { s.SetProperty(mp::MP_DENSITY,r,c,3500.0); s.SetProperty(mp::MP_SIZE,r,c,0.05); }
    auto mass = [&]() { return std::accumulate(s.carried[mp::MP_DENSITY].begin(),s.carried[mp::MP_DENSITY].end(),0.0); };
    const double before = mass(), solids = s.Solids();
    s.RunTo(15.0);
    EXPECT_GT(MaxSpeed(s),0.1);
    EXPECT_NEAR(s.Solids(),solids,1e-6 * solids);
    EXPECT_NEAR(mass(),before,0.01 * before);
    for(size_t i = 0; i < s.h.size(); i++) if(s.hs[i] > 1e-6) { const double d = s.PropertyAt(mp::MP_DENSITY,s,i); EXPECT_GE(d,2650.0); EXPECT_LE(d,3500.0); }
}

// a river in a steep valley runs on when rain lies as a film on the slopes above it
TEST(MultiphaseSuite, AFilmOnTheValleySideDoesNotHoldTheRiver)
{
    auto left = [](double film)
    {
        MPSolver s;
        s.Init(3,7,40.0,40.0);
        s.p.manning = 0.08;
        const double bed[] = {300.0,325.0,339.0,357.0,377.0,458.0,490.0};
        for(int r = 0; r < 3; r++) for(int c = 0; c < 7; c++) { s.z[s.Id(r,c)] = bed[c]; if(film > 0.0) s.SetMaterial(r,c,film,0.0); }
        for(int r = 0; r < 3; r++) s.SetMaterial(r,4,6.0,0.0);
        s.RunTo(30.0);
        return s.h[s.Id(1,4)];
    };
    EXPECT_LT(left(0.0),0.5);
    EXPECT_LT(left(0.0001),0.5);
}

// a stream through a pit in a steep valley with wet sides: the pit fills, the stream runs on and nothing pushes the lake by itself
TEST(MultiphaseSuite, APitInAWetValleyFillsAndStaysCalm)
{
    MPSolver s;
    s.Init(30,7,40.0,40.0);
    s.p.manning = 0.08;
    const double side[] = {60.0,37.0,22.0,0.0,31.0,75.0,110.0};
    for(int r = 0; r < 30; r++) for(int c = 0; c < 7; c++)
    {
        const double floor = 300.0 - 8.0 * r - (r == 15? 12.0 : 0.0);
        s.z[s.Id(r,c)] = floor + side[c];
        s.SetMaterial(r,c,0.02,0.0);
    }
    mp::MPInflow in;
    in.r = 2; in.c = 3; in.t = {0.0,1e6}; in.q = {200.0,200.0};
    s.inflows.push_back(in);
    s.RunTo(600.0);
    const size_t pit = s.Id(15,3);
    EXPECT_GT(s.h[pit],1.0);
    EXPECT_LT(s.h[pit],14.0);
    EXPECT_LT(std::hypot(s.hu[pit],s.hv[pit]) / s.h[pit],6.0);
    EXPECT_LT(std::fabs(s.hu[pit]) / s.h[pit],0.5);
    EXPECT_LT(MaxSpeed(s),15.0);
}
