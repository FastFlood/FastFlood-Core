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

// a granular layer on a uniform slope steeper than its friction angle accelerates at g (tan(theta) - mu cos(theta))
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
    double expected = MP_G * (tanb - mu * cosb) * 2.0;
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
        s.p.pore_diffusivity = diffusivity;
        s.p.open_boundaries = false;
        Bed(s,[&](double x, double) { return -tanb * x; });
        // the whole length between walls: see LayerBelowFrictionAngleStaysAtRest
        for(int r = 0; r < s.nr; r++) for(int c = 0; c < s.nc; c++) s.SetMaterial(r,c,1.0,0.6,r_rel);
        speed_at_1s = -1;
        s.RunTo(t_end,[&](MPSolver & m) { if(speed_at_1s < 0 && m.time >= 1.0) speed_at_1s = MaxSpeed(m); return true; });
        return MaxSpeed(s);
    };
    double v1;
    // saturated at hydrostatic pressure: the buoyant friction holds it
    EXPECT_EQ(run(1.0,1e-3,20.0,v1),0.0);
    EXPECT_EQ(v1,0.0);
    // liquefied: r = 1, no effective stress; it moves, then stops as r decays to hydrostatic
    double end = run(2.0,0.02,400.0,v1);   // (r_rel 2: r = 1, clamped)
    EXPECT_GT(v1,0.5);
    EXPECT_EQ(end,0.0);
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
// feels the whole slope: its mean velocity grows at g (tan(theta) - mu cos(theta)) (a bed of steps would hold it), and
// the distance its centre of mass travels converges to the exact one as the cells get smaller
TEST(MultiphaseSuite, ThinLayerOnSteepCoarseGridFeelsTheWholeSlope)
{
    const double tanb = 0.8, mu = 0.4, t = 4.0;
    const double cosb = 1.0 / std::sqrt(1.0 + tanb * tanb);
    const double a = MP_G * (tanb - mu * cosb);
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
    // at 2.5 m cells within 5 %
    EXPECT_LT(last_err,0.05 * 0.5 * a * t * t);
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
