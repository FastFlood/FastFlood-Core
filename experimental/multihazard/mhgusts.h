#ifndef MHGUSTS_H
#define MHGUSTS_H

/**
 * EXPERIMENTAL (fhexp::multihazard, option FH_EXPERIMENTAL): gusts with a lattice Boltzmann large-eddy simulation
 * (LBM-LES) in a box nested in the RANS wind field. The RANS field (model/fastwind/rans) gives the mean wind; the box
 * resolves the gusts: the turbulence that comes in with the wind, and the eddies shed by ridges and buildings.
 *
 *   lattice    D3Q19, BGK collision with the Smagorinsky model (Hou et al. 1996: the relaxation time from the local
 *              non-equilibrium stress), pull streaming, half-way bounce-back on the walls of buildings and terrain steps
 *   ground     a wall model: the ground reflects (slips) and the first layer above it feels the stress of the log law,
 *              u*^2 with u* = kappa U / ln(z / z0) (the grid of metres to tens of metres can not resolve the layer
 *              where the wind loses its speed; a no-slip wall there would slow the whole box down)
 *   box        aligned with the wind: the wind enters at the face i = 0 (the inflow profile of the RANS field, or the
 *              log law, with synthetic turbulence of random Fourier modes of the intensity of the RANS k), leaves at
 *              i = nx - 1 (zero gradient); the sides are periodic, the top slips
 *   units      lattice speed 0.1 for the reference wind (Mach 0.17): dt = dl 0.1 / U
 *   gusts      at a height above the ground (10 m): the mean speed, the standard deviation, and the largest moving
 *              average over 3 s (the gust of the codes, WMO), per column; the gust factor is gust / mean
 *
 * CPU with OpenMP (the GPU version would use the same kernels as the RANS solver; not yet).
 */

#include <vector>
#include <cmath>
#include <algorithm>
#include <random>
#include <functional>
#include <cstdint>

// (M_PI is not in standard C++: strict compilers, MinGW with -std=c++20, leave it out of <cmath>)
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace fhexp
{
namespace multihazard
{

struct GustParams
{
    int nx = 96, ny = 64, nz = 32;   // the box in lattice cells (along the wind, across, up)
    double dl = 10.0;                // m, the lattice spacing
    double speed = 20.0;             // m/s at ref_height at the inflow (the RANS field, or the log law)
    double ref_height = 10.0;
    double z0 = 0.05;                // m, the log law of the inflow without a profile
    double intensity = -1.0;         // the turbulence intensity of the inflow (negative: from the log law, 1 / ln(z / z0))
    double length_scale = 300.0;     // m: the largest eddies of the inflow (the integral scale of the surface layer: 100 to 300 m)
    bool wall_model = true;          // the log law on the ground (false: no-slip, for checks)
    double spinup = 60.0;            // s before the statistics
    double sample = 300.0;           // s of statistics
    double gust_window = 3.0;        // s: the moving average of the gust
    double sample_height = 10.0;     // m above the ground
    double cs = 0.17;                // Smagorinsky
    double tau0 = 0.505;             // the molecular relaxation time (lattice): close to 0.5, the LES does the rest
    unsigned seed = 3;
};

class GustLBM
{
public:
    GustParams P;
    int nx = 0, ny = 0, nz = 0;
    size_t N = 0;
    double dt = 0;                   // s per step
    double ulat = 0.1;               // the lattice speed of P.speed
    std::vector<float> f, f2;        // 19 N
    std::vector<uint8_t> solid;      // N: 0 air, 1 ground, 2 building
    std::vector<float> ground;       // nx ny: the height of the ground in cells (for the sample height)
    std::vector<float> inflow_u;     // nz: the mean inflow speed (lattice) per layer
    std::vector<float> inflow_sigma; // nz: its standard deviation (lattice)
    std::vector<float> fx_body;      // (checks: a body force along x, lattice; empty: none)
    bool periodic_x = false;         // (checks: periodic along x instead of inflow and outflow)
    // statistics per column (nx ny)
    std::vector<double> mean, m2, gust;
    long long samples = 0;
    double time = 0;
    long long steps = 0;

    static constexpr int Q = 19;
    static const int * CX() { static const int c[Q] = {0,1,-1,0,0,0,0,1,-1,1,-1,1,-1,1,-1,0,0,0,0}; return c; }
    static const int * CY() { static const int c[Q] = {0,0,0,1,-1,0,0,1,-1,-1,1,0,0,0,0,1,-1,1,-1}; return c; }
    static const int * CZ() { static const int c[Q] = {0,0,0,0,0,1,-1,0,0,0,0,1,-1,-1,1,1,-1,-1,1}; return c; }
    static const int * OPP() { static const int o[Q] = {0,2,1,4,3,6,5,8,7,10,9,12,11,14,13,16,15,18,17}; return o; }
    static double W(int q) { return q == 0? 1.0 / 3.0 : q < 7? 1.0 / 18.0 : 1.0 / 36.0; }
    size_t Id(int i, int j, int k) const { return ((size_t)(k) * ny + j) * nx + i; }

    // the box: the height of the ground and of the buildings (m above the lowest ground of the box) of every column
    // (nx ny, row-major in j), the inflow profile (m/s per layer; empty: the log law) and its standard deviation
    void Setup(const GustParams & p, const std::vector<double> & ground_m, const std::vector<double> & profile = {}, const std::vector<double> & sigma = {},
               const std::vector<double> & buildings_m = {})
    {
        buildings_m_ = buildings_m;
        P = p; nx = p.nx; ny = p.ny; nz = p.nz; N = (size_t)(nx) * ny * nz;
        // the lattice speed of the wind: 0.1, less when the inflow is much faster somewhere, so the fastest air stays
        // at a lattice speed of 0.15: a Mach number the lattice keeps stable
        double umax = P.speed;
        for(double u : profile) if(std::isfinite(u)) umax = std::max(umax,std::min(u,2.5 * P.speed));
        ulat = 0.1 * std::min(1.0,1.5 * P.speed / umax);
        dt = P.dl * ulat / std::max(0.1,P.speed);
        solid.assign(N,0);
        ground.assign((size_t)(nx) * ny,0.0f);
        for(int j = 0; j < ny; j++) for(int i = 0; i < nx; i++)
        {
            double g = ground_m.size() == (size_t)(nx) * ny? ground_m[(size_t)(j) * nx + i] : 0.0;
            int kk = std::clamp((int)(std::floor(g / P.dl + 0.5)),0,nz - 2);
            ground[(size_t)(j) * nx + i] = (float)(kk);
            for(int k = 0; k < kk; k++) solid[Id(i,j,k)] = 1;
        }
        // buildings: their heights above the ground, as blocks of their own
        if(buildings_m_.size() == (size_t)(nx) * ny)
            for(int j = 0; j < ny; j++) for(int i = 0; i < nx; i++)
            {
                double b = buildings_m_[(size_t)(j) * nx + i];
                if(b <= 0.0) continue;
                int kg = (int)(ground[(size_t)(j) * nx + i]);
                int kb = std::clamp(kg + std::max(1,(int)(std::lround(b / P.dl))),0,nz - 2);
                for(int k = std::max(kg,1); k < kb; k++) solid[Id(i,j,k)] = 2;
            }
        // the ground itself: a layer of solid under the lowest column
        for(int j = 0; j < ny; j++) for(int i = 0; i < nx; i++) solid[Id(i,j,0)] = 1;
        //the inflow: the RANS profile, or the log law with its intensity
        inflow_u.assign(nz,0.0f); inflow_sigma.assign(nz,0.0f);
        double ustar = 0.41 * P.speed / std::log((P.ref_height + P.z0) / P.z0);
        for(int k = 0; k < nz; k++)
        {
            double zag = (k - 0.5) * P.dl;      // (above the ground layer)
            double U = profile.size() == (size_t)(nz)? profile[(size_t)(k)] : (zag > 0.0? ustar / 0.41 * std::log((zag + P.z0) / P.z0) : 0.0);
            double s = sigma.size() == (size_t)(nz)? sigma[(size_t)(k)] : (P.intensity >= 0.0? P.intensity * U : 2.5 * ustar);
            // a profile with gaps or spikes would make the lattice unstable: finite, at most 2.5 times the wind
            if(!std::isfinite(U)) U = 0.0;
            if(!std::isfinite(s)) s = 0.0;
            U = std::clamp(U,0.0,2.5 * P.speed);
            s = std::clamp(s,0.0,0.5 * std::max(U,P.speed));
            inflow_u[(size_t)(k)] = (float)(U / P.speed * ulat);
            inflow_sigma[(size_t)(k)] = (float)(s / P.speed * ulat);
        }
        //random Fourier modes of the inflow turbulence (wave numbers up to the largest eddies, frozen in the mean flow)
        std::mt19937 g(P.seed);
        std::uniform_real_distribution<double> U01(0.0,1.0);
        modes_.clear();
        int nm = 24;
        double kmin = 2.0 * M_PI / std::max(P.length_scale,2.0 * P.dl), kmax = 2.0 * M_PI / (6.0 * P.dl);
        for(int m = 0; m < nm; m++)
        {
            Mode md;
            double kk = kmin * std::pow(kmax / kmin,(m + 0.5) / nm);
            double th = 2.0 * M_PI * U01(g), ph = std::acos(2.0 * U01(g) - 1.0);
            md.kx = kk * std::sin(ph) * std::cos(th) * P.dl; md.ky = kk * std::sin(ph) * std::sin(th) * P.dl; md.kz = kk * std::cos(ph) * P.dl;
            md.phase = 2.0 * M_PI * U01(g);
            // the direction of the velocity of a mode across its wave vector: divergence free
            double ax = U01(g) - 0.5, ay = U01(g) - 0.5, az = U01(g) - 0.5;
            double kn = std::sqrt(md.kx * md.kx + md.ky * md.ky + md.kz * md.kz);
            double d = (ax * md.kx + ay * md.ky + az * md.kz) / (kn * kn);
            ax -= d * md.kx; ay -= d * md.ky; az -= d * md.kz;
            double an = std::sqrt(ax * ax + ay * ay + az * az) + 1e-12;
            // amplitudes of a von Karman-like spectrum, normalised below
            double e = std::pow(kk / kmin,-5.0 / 3.0) * kk;
            md.ax = ax / an * std::sqrt(e); md.ay = ay / an * std::sqrt(e); md.az = az / an * std::sqrt(e);
            modes_.push_back(md);
        }
        double s2 = 0;
        for(const Mode & md : modes_) s2 += 0.5 * (md.ax * md.ax + md.ay * md.ay + md.az * md.az) / 3.0;
        double norm = 1.0 / std::sqrt(std::max(1e-30,s2));
        for(Mode & md : modes_) { md.ax *= norm; md.ay *= norm; md.az *= norm; }
        //the start: the inflow profile everywhere, at equilibrium
        f.assign((size_t)(Q) * N,0.0f); f2 = f;
        for(int k = 0; k < nz; k++) for(int j = 0; j < ny; j++) for(int i = 0; i < nx; i++)
        {
            size_t c = Id(i,j,k);
            double u = solid[c]? 0.0 : inflow_u[(size_t)(k)];
            for(int q = 0; q < Q; q++) f[(size_t)(q) * N + c] = (float)(Feq(q,1.0,u,0.0,0.0));
        }
        z0lat_ = std::max(1e-4,P.z0 / P.dl);
        int nw = std::max(1,(int)(std::lround(P.gust_window / dt)));
        window_ = nw;
        ring_.assign((size_t)(nw) * nx * ny,0.0f);
        ring_sum_.assign((size_t)(nx) * ny,0.0);
        mean.assign((size_t)(nx) * ny,0.0); m2 = mean; gust = mean;
        samples = 0; time = 0; steps = 0;
    }

    static double Feq(int q, double rho, double ux, double uy, double uz)
    {
        double cu = 3.0 * (CX()[q] * ux + CY()[q] * uy + CZ()[q] * uz);
        double uu = 1.5 * (ux * ux + uy * uy + uz * uz);
        return W(q) * rho * (1.0 + cu + 0.5 * cu * cu - uu);
    }

    // one step: collide (BGK-Smagorinsky) then stream (pull), the boundaries, and the statistics after the spin-up
    void Step()
    {
        const int * cx = CX(), * cy = CY(), * cz = CZ(), * opp = OPP();
        const double cs2 = P.cs * P.cs;
        //collision in place
        #pragma omp parallel for collapse(2)
        for(int k = 0; k < nz; k++) for(int j = 0; j < ny; j++)
        {
            for(int i = 0; i < nx; i++)
            {
                size_t c = Id(i,j,k);
                if(solid[c]) continue;
                double fq[Q], rho = 0, ux = 0, uy = 0, uz = 0;
                for(int q = 0; q < Q; q++) { fq[q] = f[(size_t)(q) * N + c]; rho += fq[q]; ux += fq[q] * cx[q]; uy += fq[q] * cy[q]; uz += fq[q] * cz[q]; }
                ux /= rho; uy /= rho; uz /= rho;
                //the forces: a body force (checks) and the stress of the ground on the first layer above it
                double Fx = fx_body.empty()? 0.0 : fx_body[0], Fy = 0.0;
                if(P.wall_model && k > 0 && solid[Id(i,j,k - 1)] == 1)
                {
                    double uh = std::sqrt(ux * ux + uy * uy);
                    if(uh > 1e-9)
                    {
                        double us = 0.41 * uh / std::log(0.5 / z0lat_);
                        double a = std::min(us * us,0.5 * uh * rho);      // (at most half the speed in a step)
                        Fx -= a * ux / uh; Fy -= a * uy / uh;
                    }
                }
                ux += 0.5 * Fx / rho; uy += 0.5 * Fy / rho;
                double feq[Q];
                double pxx = 0, pyy = 0, pzz = 0, pxy = 0, pxz = 0, pyz = 0;
                for(int q = 0; q < Q; q++)
                {
                    feq[q] = Feq(q,rho,ux,uy,uz);
                    double d = fq[q] - feq[q];
                    pxx += cx[q] * cx[q] * d; pyy += cy[q] * cy[q] * d; pzz += cz[q] * cz[q] * d;
                    pxy += cx[q] * cy[q] * d; pxz += cx[q] * cz[q] * d; pyz += cy[q] * cz[q] * d;
                }
                double Pi = std::sqrt(pxx * pxx + pyy * pyy + pzz * pzz + 2.0 * (pxy * pxy + pxz * pxz + pyz * pyz));
                double tau = 0.5 * (P.tau0 + std::sqrt(P.tau0 * P.tau0 + 18.0 * std::sqrt(2.0) * cs2 * Pi / rho));
                double om = 1.0 / tau;
                for(int q = 0; q < Q; q++)
                {
                    double v = fq[q] - om * (fq[q] - feq[q]);
                    if(Fx != 0.0 || Fy != 0.0)
                    {
                        // Guo forcing
                        double cu = cx[q] * ux + cy[q] * uy + cz[q] * uz;
                        v += (1.0 - 0.5 * om) * W(q) * ((3.0 * (cx[q] - ux) + 9.0 * cu * cx[q]) * Fx + (3.0 * (cy[q] - uy) + 9.0 * cu * cy[q]) * Fy);
                    }
                    f[(size_t)(q) * N + c] = (float)(v);
                }
            }
        }
        //streaming (pull) with half-way bounce-back, periodic sides, slip top
        #pragma omp parallel for collapse(2)
        for(int k = 0; k < nz; k++) for(int j = 0; j < ny; j++)
        {
            for(int i = 0; i < nx; i++)
            {
                size_t c = Id(i,j,k);
                if(solid[c]) continue;
                for(int q = 0; q < Q; q++)
                {
                    int si = i - cx[q], sj = j - cy[q], sk = k - cz[q];
                    sj = (sj + ny) % ny;
                    if(periodic_x) si = (si + nx) % nx;
                    else si = std::clamp(si,0,nx - 1);
                    int qq = q;
                    if(sk >= nz)
                    {
                        // the top slips: the mirror of the population going up
                        sk = nz - 1;
                        static const int mirror_z[Q] = {0,1,2,3,4,6,5,7,8,9,10,13,14,11,12,17,18,15,16};
                        qq = mirror_z[q];
                        si = std::clamp(i - cx[q],0,nx - 1); if(periodic_x) si = (i - cx[q] + nx) % nx;
                        sj = (j - cy[q] + ny) % ny;
                    }
                    if(P.wall_model && sk >= 0 && cz[q] > 0 && solid[Id(i,j,sk)] == 1)
                    {
                        // from the ground below: it slips, the mirror of the population going down, as at the top
                        static const int mirror_g[Q] = {0,1,2,3,4,6,5,7,8,9,10,13,14,11,12,17,18,15,16};
                        int mi = periodic_x? (i - cx[q] + nx) % nx : std::clamp(i - cx[q],0,nx - 1);
                        int mj = (j - cy[q] + ny) % ny;
                        if(!solid[Id(mi,mj,k)]) { f2[(size_t)(q) * N + c] = f[(size_t)(mirror_g[q]) * N + Id(mi,mj,k)]; continue; }
                    }
                    if(sk < 0 || solid[Id(si,sj,sk)]) { f2[(size_t)(q) * N + c] = f[(size_t)(opp[q]) * N + c]; continue; }
                    f2[(size_t)(q) * N + c] = f[(size_t)(qq) * N + Id(si,sj,sk)];
                }
            }
        }
        f.swap(f2);
        if(!periodic_x)
        {
            //inflow (i = 0): the profile plus the turbulence of the modes, at equilibrium; outflow: zero gradient
            double t = time;
            #pragma omp parallel for
            for(int k = 0; k < nz; k++) for(int j = 0; j < ny; j++)
            {
                size_t c = Id(0,j,k);
                if(solid[c]) continue;
                double U = inflow_u[(size_t)(k)], s = inflow_sigma[(size_t)(k)];
                double u = 0, v = 0, w = 0;
                // frozen turbulence carried by the mean flow: x = -U t in lattice cells
                double xs = -U * (t / dt);
                for(const Mode & md : modes_)
                {
                    double a = std::cos(md.kx * xs + md.ky * j + md.kz * k + md.phase);
                    u += md.ax * a; v += md.ay * a; w += md.az * a;
                }
                double rho = 1.0;
                if(!solid[Id(1,j,k)])
                {
                    rho = 0.0;
                    for(int q = 0; q < Q; q++) rho += f[(size_t)(q) * N + Id(1,j,k)];
                }
                for(int q = 0; q < Q; q++) f[(size_t)(q) * N + c] = (float)(Feq(q,rho,U + s * u,s * v,s * w));
                size_t o = Id(nx - 1,j,k), o2 = Id(nx - 2,j,k);
                if(!solid[o] && !solid[o2]) for(int q = 0; q < Q; q++) f[(size_t)(q) * N + o] = f[(size_t)(q) * N + o2];
            }
        }
        time += dt;
        steps++;
        if(time > P.spinup) Sample();
    }

    // runs the spin-up and the sampling; progress(fraction) may return false to stop
    bool Run(const std::function<bool(double)> & progress = nullptr)
    {
        double total = P.spinup + P.sample;
        long long n = (long long)(std::ceil(total / dt));
        for(long long s = 0; s < n; s++)
        {
            Step();
            if(progress && s % 50 == 0 && !progress((double)(s) / n)) return false;
        }
        return true;
    }

    // the velocity of a cell (m/s): along the wind, across, up
    void Velocity(int i, int j, int k, double & u, double & v, double & w) const
    {
        size_t c = Id(i,j,k);
        u = v = w = 0;
        if(solid[c]) return;
        double rho = 0;
        for(int q = 0; q < Q; q++) { double x = f[(size_t)(q) * N + c]; rho += x; u += x * CX()[q]; v += x * CY()[q]; w += x * CZ()[q]; }
        double s = P.speed / ulat / rho;
        u *= s; v *= s; w *= s;
    }
    // the layer of the sample height above the ground of a column
    int SampleLayer(int i, int j) const
    {
        return std::clamp((int)(ground[(size_t)(j) * nx + i]) + std::max(1,(int)(std::lround(P.sample_height / P.dl))),1,nz - 1);
    }
    // the statistics of a column: mean speed, standard deviation, gust (m/s)
    void Stats(int i, int j, double & m, double & sd, double & g) const
    {
        size_t c = (size_t)(j) * nx + i;
        m = samples > 0? mean[c] : 0.0;
        sd = samples > 1? std::sqrt(std::max(0.0,m2[c] / (samples - 1))) : 0.0;
        g = gust[c];
    }

private:
    struct Mode { double kx, ky, kz, phase, ax, ay, az; };
    std::vector<Mode> modes_;
    int window_ = 1;
    double z0lat_ = 0.01;
    std::vector<double> buildings_m_;
    std::vector<float> ring_;
    std::vector<double> ring_sum_;

    void Sample()
    {
        samples++;
        size_t slot = (size_t)(samples % window_);
        #pragma omp parallel for
        for(int j = 0; j < ny; j++) for(int i = 0; i < nx; i++)
        {
            size_t c = (size_t)(j) * nx + i;
            double u, v, w;
            Velocity(i,j,SampleLayer(i,j),u,v,w);
            double sp = std::sqrt(u * u + v * v);
            // Welford for the mean and the variance; the moving average of the last window for the gust
            double d = sp - mean[c];
            mean[c] += d / samples;
            m2[c] += d * (sp - mean[c]);
            float & old = ring_[slot * nx * ny + c];
            ring_sum_[c] += sp - old;
            old = (float)(sp);
            if(samples >= window_) gust[c] = std::max(gust[c],ring_sum_[c] / window_);
        }
    }
};

}
}

#endif // MHGUSTS_H
