#ifndef FWRANS_H
#define FWRANS_H

/**
 * A steady RANS wind solver (the dynamic mode of FastWind): the Reynolds-averaged incompressible flow over terrain and
 * around buildings, with the k-epsilon model of turbulence and log-law wall functions on the rough ground.
 *
 * The grid follows the terrain (Gal-Chen and Somerville 1975): every column has the same layers, from the ground to a
 * flat top, thin at the ground and thicker upwards, so the first layer is the same height above the ground everywhere
 * and the ground has no steps. Buildings stand on the terrain as blocked cells (their walls are no-slip).
 *
 * Numerics, chosen so the same steps can run on the CPU and later in compute kernels:
 *   - staggered (u, v on the vertical faces of the columns, w on the layer faces, pressure, k and epsilon in the cells)
 *   - the volume flux through a layer face is Omega = w - u dz/dx - v dz/dy (the face slopes with the terrain); the
 *     pressure gradient at constant height is dp/dx at constant layer minus dz/dx dp/dz
 *   - artificial compressibility (Chorin 1967): dp/dtau + beta div(u) = 0 next to the momentum equations, marched in
 *     pseudo-time to the steady state with a local time step per cell; the velocities first, the pressure from them
 *     (forward-backward, stable); no global pressure solve
 *   - advection first-order upwind, diffusion with the eddy viscosity at the faces, the sinks of k and epsilon implicit
 *   - the ground: the shear stress of the log law u* = kappa U / ln((z + z0) / z0) at the first layer, k and epsilon of
 *     the equilibrium surface layer there
 *   - the boundaries: the neutral surface layer flows in where the wind enters (U = u* / kappa ln((z + z0) / z0), k =
 *     u*^2 / sqrt(C_mu), epsilon = u*^3 / (kappa (z + z0)), Richards and Hoxey 1993), it leaves with the pressure 0
 *     where it leaves, and the top keeps the inflow profile (the momentum the ground takes comes from above)
 */

#include <vector>
#include "../../../common/ffrun.h"
#include <cmath>
#include <algorithm>
#include <functional>
#include <cstdint>
#include <string>
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace fwrans
{

constexpr double KAPPA = 0.41;
constexpr double CMU = 0.09, C1 = 1.44, C2 = 1.92, SIGK = 1.0, SIGE = 1.3;

struct RansParams
{
    double speed = 10.0;          // m/s at the reference height
    double ref_height = 10.0;     // m above the ground
    double direction = 270.0;     // degrees, where the wind comes from (meteorological: 270 = from the west)
    double z0 = 0.03;             // m: roughness length of the inflow (and the ground where no map is given)
    double top = 200.0;           // m above the highest ground: the top of the domain
    double dz0 = 2.0;             // m: the lowest layer (over the lowest ground)
    double stretch = 1.12;        // each layer this much thicker
    double dz_max = 40.0;
    double uniform_height = 0.0;  // m: layers of dz0 up to this height above the ground (at least the buildings)
    double cfl = 0.5;
    int max_iterations = 6000;
    double tolerance = 2e-2;      // converged: the largest acceleration and divergence below this (relative to speed^2 / cell size and speed / cell size)
    double beta_factor = 4.0;     // beta = (factor * speed)^2
    double nu = 1.5e-5;           // m2/s, air
    bool freeze_turbulence = false;   // keep k and epsilon of the start (for checks)
    // the terrain of the grid is smoothed where it is steeper than this (rise over run): layers that follow slopes much
    // steeper than this make the pseudo-time iteration unstable; 0: not smoothed
    double max_slope = 0.5;
};

class RansSolver
{
public:
    int nx = 0, ny = 0, nz = 0;
    double dx = 1, dy = 1;
    std::vector<double> zeta;     // nz + 1: the layer faces of the column of the lowest ground, from 0
    double ztop = 0, zmin = 0;
    std::vector<double> terrain;  // nx * ny
    std::vector<double> bheight;  // nx * ny: buildings above the terrain
    std::vector<double> z0;       // nx * ny
    std::vector<double> zfc;      // (nx * ny) * (nz + 1): the heights of the layer faces of every column
    std::vector<uint8_t> solid;   // nx * ny * nz: inside a building
    std::vector<double> dzc, hagc;  // nx * ny * nz: the thickness of every cell and its height above the ground
    std::vector<double> sxf, syf;   // nx * ny * (nz + 1): the slopes of the layer faces (index W)
    std::vector<double> u, v, w, p, k, e, nut;
    RansParams P;
    double ustar = 0.0;
    int iterations = 0;
    double residual = 1.0;
    bool rows_south = true;

    size_t C(int i, int j, int l) const { return ((size_t)(l) * ny + j) * nx + i; }
    size_t U(int i, int j, int l) const { return ((size_t)(l) * ny + j) * (nx + 1) + i; }   // i in 0..nx
    size_t V(int i, int j, int l) const { return ((size_t)(l) * (ny + 1) + j) * nx + i; }   // j in 0..ny
    size_t W(int i, int j, int l) const { return ((size_t)(l) * ny + j) * nx + i; }         // l in 0..nz
    size_t Col(int i, int j) const { return (size_t)(j) * nx + i; }
    int CI(int i) const { return std::clamp(i,0,nx - 1); }
    int CJ(int j) const { return std::clamp(j,0,ny - 1); }
    double Zf(int i, int j, int l) const { return zfc[Col(CI(i),CJ(j)) * (nz + 1) + l]; }
    double Zc(int i, int j, int l) const { return 0.5 * (Zf(i,j,l) + Zf(i,j,l + 1)); }
    double Dz(int i, int j, int l) const { return dzc[C(CI(i),CJ(j),l)]; }
    double Hag(int i, int j, int l) const { return hagc[C(CI(i),CJ(j),l)]; }   // height above the ground
    double SX(int i, int j, int l) const { return sxf[W(CI(i),CJ(j),l)]; }     // the slope of a layer face (l: 0..nz)
    double SY(int i, int j, int l) const { return syf[W(CI(i),CJ(j),l)]; }

    // the geometry of the cells and faces, from the heights of the layer faces (once, after them)
    void BuildMetrics()
    {
        dzc.assign((size_t)(nx) * ny * nz,0.0); hagc = dzc;
        sxf.assign((size_t)(nx) * ny * (nz + 1),0.0); syf = sxf;
        for(int l = 0; l <= nz; l++) for(int j = 0; j < ny; j++) for(int i = 0; i < nx; i++)
        {
            if(l < nz)
            {
                dzc[C(i,j,l)] = Zf(i,j,l + 1) - Zf(i,j,l);
                hagc[C(i,j,l)] = Zc(i,j,l) - terrain[Col(i,j)];
            }
            sxf[W(i,j,l)] = (Zf(i + 1,j,l) - Zf(i - 1,j,l)) / ((std::min(i + 1,nx - 1) - std::max(i - 1,0)) * dx);
            syf[W(i,j,l)] = (Zf(i,j + 1,l) - Zf(i,j - 1,l)) / ((std::min(j + 1,ny - 1) - std::max(j - 1,0)) * dy);
        }
    }
    bool Solid(int i, int j, int l) const
    {
        if(i < 0 || j < 0 || i >= nx || j >= ny || l < 0 || l >= nz) return false;
        return solid[C(i,j,l)] != 0;
    }

    //(components below 1e-9 are 0: the wind exactly along an axis has no inflow on the sides)
    double Ux() const { double x = -std::sin(P.direction * M_PI / 180.0); return std::fabs(x) < 1e-9? 0.0 : x; }
    double Uy() const { double n = -std::cos(P.direction * M_PI / 180.0); if(std::fabs(n) < 1e-9) n = 0.0; return rows_south? -n : n; }
    double Profile(double zag) const { zag = std::max(0.0,zag); return ustar / KAPPA * std::log((zag + P.z0) / P.z0); }

    // the grid: nx by ny columns of dx by dy over the terrain, buildings (heights above the terrain; empty: none), the
    // roughness (empty: z0 of the parameters)
    void Setup(int cols, int rows, double cell_x, double cell_y, const std::vector<double> & terrain_in, const std::vector<double> & buildings,
               const std::vector<double> & z0_in, const RansParams & params, bool rows_go_south = true)
    {
        nx = cols; ny = rows; dx = cell_x; dy = cell_y; P = params; rows_south = rows_go_south;
        terrain = terrain_in;
        //(steep terrain smoothed for the grid: averaged with its neighbours where the slope is above the limit, a few
        // passes, only there)
        if(P.max_slope > 0.0)
        {
            for(int pass = 0; pass < 200; pass++)
            {
                std::vector<double> t = terrain;
                int changed = 0;
                for(int j = 0; j < ny; j++) for(int i = 0; i < nx; i++)
                {
                    double gx = (terrain[Col(CI(i + 1),j)] - terrain[Col(CI(i - 1),j)]) / ((CI(i + 1) - CI(i - 1)) * dx);
                    double gy = (terrain[Col(i,CJ(j + 1))] - terrain[Col(i,CJ(j - 1))]) / ((CJ(j + 1) - CJ(j - 1)) * dy);
                    if(std::hypot(gx,gy) <= P.max_slope) continue;
                    double s = 0; int n = 0;
                    for(int b = -1; b <= 1; b++) for(int a = -1; a <= 1; a++) { s += terrain[Col(CI(i + a),CJ(j + b))]; n++; }
                    t[Col(i,j)] = 0.5 * terrain[Col(i,j)] + 0.5 * s / n;
                    changed++;
                }
                terrain.swap(t);
                if(changed == 0) break;
            }
        }
        bheight = buildings.empty()? std::vector<double>((size_t)(nx) * ny,0.0) : buildings;
        z0 = z0_in.empty()? std::vector<double>((size_t)(nx) * ny,P.z0) : z0_in;
        zmin = 1e30; double zmax = -1e30, bmax = 0;
        for(size_t c = 0; c < terrain.size(); c++) { zmin = std::min(zmin,terrain[c]); zmax = std::max(zmax,terrain[c]); bmax = std::max(bmax,bheight[c]); }
        ztop = zmax + P.top;
        //the layers of the lowest column, then every column squeezed between its ground and the top
        double uni = std::max(P.uniform_height,bmax > 0.0? bmax + 2.0 * P.dz0 : 0.0);
        zeta.assign(1,0.0);
        double zz = 0.0, dz = P.dz0;
        while(zz < ztop - zmin)
        {
            zz += dz;
            zeta.push_back(zz);
            if(zz >= uni) dz = std::min(P.dz_max,dz * P.stretch);
        }
        nz = (int)(zeta.size()) - 1;
        double H = zeta.back();
        zfc.assign((size_t)(nx) * ny * (nz + 1),0.0);
        for(int j = 0; j < ny; j++) for(int i = 0; i < nx; i++)
        {
            double zs = terrain[Col(i,j)];
            double g = (zmin + H - zs) / H;
            for(int l = 0; l <= nz; l++) zfc[Col(i,j) * (nz + 1) + l] = zs + zeta[(size_t)(l)] * g;
        }
        BuildMetrics();
        solid.assign((size_t)(nx) * ny * nz,0);
        for(int j = 0; j < ny; j++) for(int i = 0; i < nx; i++) for(int l = 0; l < nz; l++)
            if(bheight[Col(i,j)] > 0.0 && Hag(i,j,l) < bheight[Col(i,j)]) solid[C(i,j,l)] = 1;
        ustar = KAPPA * P.speed / std::log((P.ref_height + P.z0) / P.z0);
        u.assign((size_t)(nx + 1) * ny * nz,0.0);
        v.assign((size_t)(nx) * (ny + 1) * nz,0.0);
        w.assign((size_t)(nx) * ny * (nz + 1),0.0);
        p.assign((size_t)(nx) * ny * nz,0.0);
        k.assign(p.size(),0.0); e.assign(p.size(),0.0); nut.assign(p.size(),0.0);
        double ux = Ux(), uy = Uy();
        for(int l = 0; l < nz; l++) for(int j = 0; j < ny; j++) for(int i = 0; i <= nx; i++)
        {
            if(Solid(i - 1,j,l) || Solid(i,j,l)) continue;
            double zag = 0.5 * (Hag(i - 1,j,l) + Hag(i,j,l));
            u[U(i,j,l)] = ux * Profile(zag);
        }
        for(int l = 0; l < nz; l++) for(int j = 0; j <= ny; j++) for(int i = 0; i < nx; i++)
        {
            if(Solid(i,j - 1,l) || Solid(i,j,l)) continue;
            double zag = 0.5 * (Hag(i,j - 1,l) + Hag(i,j,l));
            v[V(i,j,l)] = uy * Profile(zag);
        }
        for(int l = 0; l < nz; l++) for(int j = 0; j < ny; j++) for(int i = 0; i < nx; i++)
        {
            size_t c = C(i,j,l);
            double zag = std::max(0.5 * Dz(i,j,l),Hag(i,j,l));
            k[c] = ustar * ustar / std::sqrt(CMU);
            e[c] = ustar * ustar * ustar / (KAPPA * (zag + P.z0));
            nut[c] = CMU * k[c] * k[c] / e[c];
        }
        iterations = 0; residual = 1.0;
    }

    // the start from the solution of a coarser grid over the same area (coarse-to-fine: the fine grid then needs far
    // fewer iterations): every cell takes the values of the coarse cell under it at the same height above the ground.
    // ox, oy: the position of the first column of this grid in the coarse one's coordinates (m)
    void StartFrom(const RansSolver & c, double ox, double oy)
    {
        auto col = [&](double x, double y, int & ic, int & jc)
        {
            ic = std::clamp((int)(std::floor((x - ox) / c.dx)),0,c.nx - 1);
            jc = std::clamp((int)(std::floor((y - oy) / c.dy)),0,c.ny - 1);
        };
        auto layer = [&](int ic, int jc, double hag)
        {
            int lc = 0;
            while(lc + 1 < c.nz && c.Hag(ic,jc,lc + 1) <= hag) lc++;
            return lc;
        };
        for(int l = 0; l < nz; l++) for(int j = 0; j < ny; j++) for(int i = 0; i < nx; i++)
        {
            int ic, jc;
            col((i + 0.5) * dx,(j + 0.5) * dy,ic,jc);
            int lc = layer(ic,jc,Hag(i,j,l));
            size_t a = C(i,j,l), b = c.C(ic,jc,lc);
            if(solid[a] || c.solid[b]) continue;
            p[a] = c.p[b]; k[a] = c.k[b]; e[a] = c.e[b]; nut[a] = c.nut[b];
        }
        for(int l = 0; l < nz; l++) for(int j = 0; j < ny; j++) for(int i = 0; i <= nx; i++)
        {
            if(Solid(i - 1,j,l) || Solid(i,j,l)) continue;
            int ic, jc;
            col(i * dx,(j + 0.5) * dy,ic,jc);
            int lc = layer(ic,jc,0.5 * (Hag(i - 1,j,l) + Hag(i,j,l)));
            if(c.Solid(ic,jc,lc)) continue;
            u[U(i,j,l)] = 0.5 * (c.u[c.U(ic,jc,lc)] + c.u[c.U(ic + 1,jc,lc)]);
        }
        for(int l = 0; l < nz; l++) for(int j = 0; j <= ny; j++) for(int i = 0; i < nx; i++)
        {
            if(Solid(i,j - 1,l) || Solid(i,j,l)) continue;
            int ic, jc;
            col((i + 0.5) * dx,j * dy,ic,jc);
            int lc = layer(ic,jc,0.5 * (Hag(i,j - 1,l) + Hag(i,j,l)));
            if(c.Solid(ic,jc,lc)) continue;
            v[V(i,j,l)] = 0.5 * (c.v[c.V(ic,jc,lc)] + c.v[c.V(ic,jc + 1,lc)]);
        }
        for(int l = 1; l < nz; l++) for(int j = 0; j < ny; j++) for(int i = 0; i < nx; i++)
        {
            if(Solid(i,j,l - 1) || Solid(i,j,l)) continue;
            int ic, jc;
            col((i + 0.5) * dx,(j + 0.5) * dy,ic,jc);
            int lc = layer(ic,jc,Zf(i,j,l) - terrain[Col(i,j)]);
            if(c.Solid(ic,jc,lc)) continue;
            w[W(i,j,l)] = 0.5 * (c.w[c.W(ic,jc,lc)] + c.w[c.W(ic,jc,lc + 1)]);
        }
    }

    // iterates to the steady state; progress(fraction) may return false to stop. True when converged.
    bool Solve(const std::function<bool(double)> & progress = nullptr)
    {
        for(int it = 0; it < P.max_iterations; it++)
        {
            if(FFRunStopped()) return false;
            residual = Iterate();
            iterations = it + 1;
            if(progress && it % 10 == 0 && !progress((double)(it) / P.max_iterations)) return false;
            if(it > 50 && residual < P.tolerance && MaxDivergence() < P.tolerance) return true;
        }
        return false;
    }

    // --- one pseudo-time iteration; returns the residual (the largest acceleration, relative) --------------------------
    std::vector<double> un, vn, wn, pn, kn, en, dtc, om_, cc_;
    double Iterate()
    {
        double beta = std::pow(P.beta_factor * P.speed,2.0);
        double cs = std::sqrt(beta);
        double ux_in = Ux(), uy_in = Uy();
        un = u; vn = v; wn = w; pn = p; kn = k; en = e;
        auto nu_c = [&](int i, int j, int l) { l = std::clamp(l,0,nz - 1); return P.nu + nut[C(CI(i),CJ(j),l)]; };
        auto uc = [&](int i, int j, int l) { return 0.5 * (u[U(i,j,l)] + u[U(i + 1,j,l)]); };
        auto vc = [&](int i, int j, int l) { return 0.5 * (v[V(i,j,l)] + v[V(i,j + 1,l)]); };
        auto wc = [&](int i, int j, int l) { return 0.5 * (w[W(i,j,l)] + w[W(i,j,l + 1)]); };
        //the slope of a layer face (l: 0..nz) of a column
        auto sx = [&](int i, int j, int l) { return SX(i,j,l); };
        auto sy = [&](int i, int j, int l) { return SY(i,j,l); };
        //the local pseudo-time step of every cell
        dtc.resize(p.size());
        #pragma omp parallel for collapse(2)
        for(int l = 0; l < nz; l++) for(int j = 0; j < ny; j++) for(int i = 0; i < nx; i++)
        {
            double dz = Dz(i,j,l);
            //(over a slope the acoustic waves of the scheme cross the thin layers faster: sqrt(1 + slope^2) times)
            double zx = sx(i,j,l), zy = sy(i,j,l);
            double a = (std::fabs(uc(i,j,l)) + cs) / dx + (std::fabs(vc(i,j,l)) + cs) / dy
                     + (std::fabs(wc(i,j,l)) + std::fabs(uc(i,j,l) * zx) + std::fabs(vc(i,j,l) * zy) + cs * std::sqrt(1.0 + zx * zx + zy * zy)) / dz;
            a += 2.0 * nu_c(i,j,l) * (1.0 / (dx * dx) + 1.0 / (dy * dy) + 1.0 / (dz * dz));
            dtc[C(i,j,l)] = P.cfl / a;
        }
        //the volume flux per area through the layer faces: Omega = w - u dz/dx - v dz/dy (0 at the ground and the top)
        std::vector<double> & Om = om_;
        Om.assign(w.size(),0.0);
        #pragma omp parallel for collapse(2)
        for(int l = 1; l < nz; l++) for(int j = 0; j < ny; j++) for(int i = 0; i < nx; i++)
        {
            double uu = 0.25 * (u[U(i,j,l - 1)] + u[U(i + 1,j,l - 1)] + u[U(i,j,l)] + u[U(i + 1,j,l)]);
            double vv = 0.25 * (v[V(i,j,l - 1)] + v[V(i,j + 1,l - 1)] + v[V(i,j,l)] + v[V(i,j + 1,l)]);
            Om[W(i,j,l)] = w[W(i,j,l)] - uu * sx(i,j,l) - vv * sy(i,j,l);
        }
        //the pressure force on a velocity: the transpose of the divergence (Divergence below) for that velocity, over
        // the volume of its control volume. Gradient and divergence are then exact adjoints, also where the layers
        // slope, which the pseudo-time iteration needs to be stable on steep terrain (a gradient of its own, such as
        // dp/dx along the layer minus the slope times dp/dz, is not)
        auto press_u = [&](int i, int j, int l) -> double
        {
            double a = 0.5 * (Dz(i - 1,j,l) + Dz(i,j,l));
            double f = (p[C(i - 1,j,l)] - p[C(i,j,l)]) * a * dy;
            for(int ic = i - 1; ic <= i; ic++) for(int L = l; L <= l + 1; L++)
            {
                if(L < 1 || L > nz - 1) continue;
                f += -0.25 * sx(ic,j,L) * dx * dy * (p[C(ic,j,L - 1)] - p[C(ic,j,L)]);
            }
            return f / (a * dx * dy);
        };
        auto press_v = [&](int i, int j, int l) -> double
        {
            double a = 0.5 * (Dz(i,j - 1,l) + Dz(i,j,l));
            double f = (p[C(i,j - 1,l)] - p[C(i,j,l)]) * a * dx;
            for(int jc = j - 1; jc <= j; jc++) for(int L = l; L <= l + 1; L++)
            {
                if(L < 1 || L > nz - 1) continue;
                f += -0.25 * sy(i,jc,L) * dx * dy * (p[C(i,jc,L - 1)] - p[C(i,jc,L)]);
            }
            return f / (a * dx * dy);
        };
        //the wall shear of the ground on the horizontal velocity of the first layer (log law), as a sink per volume
        auto ground_sink = [&](int i, int j, double uu, double vv, bool xcomp) -> double
        {
            i = CI(i); j = CJ(j);
            double zp = 0.5 * Dz(i,j,0);
            double zr = z0[Col(i,j)];
            double sp = std::hypot(uu,vv);
            if(sp <= 1e-9) return 0.0;
            double us = KAPPA * sp / std::log((zp + zr) / zr);
            return us * us * (xcomp? uu : vv) / sp / Dz(i,j,0);
        };
        //1. u at the faces of the columns in x
        #pragma omp parallel for collapse(2)
        for(int l = 0; l < nz; l++) for(int j = 0; j < ny; j++)
        {
            for(int i = 0; i <= nx; i++)
            {
                size_t f = U(i,j,l);
                int ia = i - 1, ib = i;
                if(Solid(ia,j,l) || Solid(ib,j,l)) { un[f] = 0.0; continue; }
                if(i == 0 || i == nx)
                {
                    int ic = i == 0? 0 : nx - 1;
                    bool inflow = (i == 0 && ux_in > 0.0) || (i == nx && ux_in < 0.0);
                    if(inflow) { un[f] = ux_in * Profile(Hag(ic,j,l)); continue; }
                    //(where the wind leaves: the velocity of the inside, scaled below so that what leaves is what comes in)
                    un[f] = u[U(i == 0? 1 : nx - 1,j,l)];
                    continue;
                }
                double uf = u[f];
                double vf = 0.25 * (v[V(ia,j,l)] + v[V(ib,j,l)] + v[V(ia,j + 1,l)] + v[V(ib,j + 1,l)]);
                double omf = 0.25 * (Om[W(ia,j,l)] + Om[W(ib,j,l)] + Om[W(ia,j,l + 1)] + Om[W(ib,j,l + 1)]);
                auto Ug = [&](int ii, int jj, int ll) -> double
                {
                    if(ii < 0 || ii > nx || jj < 0 || jj >= ny) return uf;
                    if(ll >= nz) return 2.0 * ux_in * Profile(0.5 * (Hag(ii - 1,jj,nz - 1) + Hag(ii,jj,nz - 1)) + 0.5 * Dz(ii,jj,nz - 1)) - uf;
                    if(ll < 0) return uf;
                    if(Solid(ii - 1,jj,ll) || Solid(ii,jj,ll)) return -uf;
                    return u[U(ii,jj,ll)];
                };
                double ue = Ug(i + 1,j,l), uw = Ug(i - 1,j,l), un_ = Ug(i,j + 1,l), us_ = Ug(i,j - 1,l), ut = Ug(i,j,l + 1), ub = Ug(i,j,l - 1);
                double dzl = 0.5 * (Dz(ia,j,l) + Dz(ib,j,l));
                double dzt = l + 1 < nz? 0.5 * (dzl + 0.5 * (Dz(ia,j,l + 1) + Dz(ib,j,l + 1))) : dzl;
                double dzb = l > 0? 0.5 * (dzl + 0.5 * (Dz(ia,j,l - 1) + Dz(ib,j,l - 1))) : dzl;
                double adv = (uf > 0? (uf - uw) / dx : (ue - uf) / dx) * uf
                           + (vf > 0? (uf - us_) / dy : (un_ - uf) / dy) * vf
                           + (omf > 0? (uf - ub) / dzb : (ut - uf) / dzt) * omf;
                double nE = nu_c(ib,j,l), nW = nu_c(ia,j,l);
                double nN = 0.25 * (nu_c(ia,j,l) + nu_c(ib,j,l) + nu_c(ia,j + 1,l) + nu_c(ib,j + 1,l));
                double nS = 0.25 * (nu_c(ia,j,l) + nu_c(ib,j,l) + nu_c(ia,j - 1,l) + nu_c(ib,j - 1,l));
                double nT = 0.25 * (nu_c(ia,j,l) + nu_c(ib,j,l) + nu_c(ia,j,l + 1) + nu_c(ib,j,l + 1));
                double nB = 0.25 * (nu_c(ia,j,l) + nu_c(ib,j,l) + nu_c(ia,j,l - 1) + nu_c(ib,j,l - 1));
                double dif = (nE * (ue - uf) - nW * (uf - uw)) / (dx * dx) + (nN * (un_ - uf) - nS * (uf - us_)) / (dy * dy) + (nT * (ut - uf) / dzt) / dzl;
                double sink = 0.0;
                if(l == 0) sink = 0.5 * (ground_sink(ia,j,uf,vf,true) + ground_sink(ib,j,uf,vf,true));
                else dif -= (nB * (uf - ub) / dzb) / dzl;
                double dt = std::min(dtc[C(ia,j,l)],dtc[C(ib,j,l)]);
                un[f] = uf + dt * (-adv + dif + press_u(i,j,l) - sink);
            }
        }
        //2. v at the faces of the columns in y
        #pragma omp parallel for collapse(2)
        for(int l = 0; l < nz; l++) for(int j = 0; j <= ny; j++)
        {
            for(int i = 0; i < nx; i++)
            {
                size_t f = V(i,j,l);
                int ja = j - 1, jb = j;
                if(Solid(i,ja,l) || Solid(i,jb,l)) { vn[f] = 0.0; continue; }
                if(j == 0 || j == ny)
                {
                    int jc = j == 0? 0 : ny - 1;
                    bool inflow = (j == 0 && uy_in > 0.0) || (j == ny && uy_in < 0.0);
                    if(inflow) { vn[f] = uy_in * Profile(Hag(i,jc,l)); continue; }
                    vn[f] = v[V(i,j == 0? 1 : ny - 1,l)];
                    continue;
                }
                double vf = v[f];
                double uf = 0.25 * (u[U(i,ja,l)] + u[U(i + 1,ja,l)] + u[U(i,jb,l)] + u[U(i + 1,jb,l)]);
                double omf = 0.25 * (Om[W(i,ja,l)] + Om[W(i,jb,l)] + Om[W(i,ja,l + 1)] + Om[W(i,jb,l + 1)]);
                auto Vg = [&](int ii, int jj, int ll) -> double
                {
                    if(jj < 0 || jj > ny || ii < 0 || ii >= nx) return vf;
                    if(ll >= nz) return 2.0 * uy_in * Profile(0.5 * (Hag(ii,jj - 1,nz - 1) + Hag(ii,jj,nz - 1)) + 0.5 * Dz(ii,jj,nz - 1)) - vf;
                    if(ll < 0) return vf;
                    if(Solid(ii,jj - 1,ll) || Solid(ii,jj,ll)) return -vf;
                    return v[V(ii,jj,ll)];
                };
                double vn_ = Vg(i,j + 1,l), vs = Vg(i,j - 1,l), ve = Vg(i + 1,j,l), vw = Vg(i - 1,j,l), vt = Vg(i,j,l + 1), vb = Vg(i,j,l - 1);
                double dzl = 0.5 * (Dz(i,ja,l) + Dz(i,jb,l));
                double dzt = l + 1 < nz? 0.5 * (dzl + 0.5 * (Dz(i,ja,l + 1) + Dz(i,jb,l + 1))) : dzl;
                double dzb = l > 0? 0.5 * (dzl + 0.5 * (Dz(i,ja,l - 1) + Dz(i,jb,l - 1))) : dzl;
                double adv = (uf > 0? (vf - vw) / dx : (ve - vf) / dx) * uf
                           + (vf > 0? (vf - vs) / dy : (vn_ - vf) / dy) * vf
                           + (omf > 0? (vf - vb) / dzb : (vt - vf) / dzt) * omf;
                double nN = nu_c(i,jb,l), nS = nu_c(i,ja,l);
                double nE = 0.25 * (nu_c(i,ja,l) + nu_c(i,jb,l) + nu_c(i + 1,ja,l) + nu_c(i + 1,jb,l));
                double nW = 0.25 * (nu_c(i,ja,l) + nu_c(i,jb,l) + nu_c(i - 1,ja,l) + nu_c(i - 1,jb,l));
                double nT = 0.25 * (nu_c(i,ja,l) + nu_c(i,jb,l) + nu_c(i,ja,l + 1) + nu_c(i,jb,l + 1));
                double nB = 0.25 * (nu_c(i,ja,l) + nu_c(i,jb,l) + nu_c(i,ja,l - 1) + nu_c(i,jb,l - 1));
                double dif = (nE * (ve - vf) - nW * (vf - vw)) / (dx * dx) + (nN * (vn_ - vf) - nS * (vf - vs)) / (dy * dy) + (nT * (vt - vf) / dzt) / dzl;
                double sink = 0.0;
                if(l == 0) sink = 0.5 * (ground_sink(i,ja,uf,vf,false) + ground_sink(i,jb,uf,vf,false));
                else dif -= (nB * (vf - vb) / dzb) / dzl;
                double dt = std::min(dtc[C(i,ja,l)],dtc[C(i,jb,l)]);
                vn[f] = vf + dt * (-adv + dif + press_v(i,j,l) - sink);
            }
        }
        //(the outflow balanced: the faces where the wind leaves carry exactly the volume that enters (the inflow faces
        // and the open sides), a robust outflow that needs no pressure there)
        {
            double fin = 0.0, fout = 0.0;
            auto face_x = [&](int i, int j, int l) { return 0.5 * (Dz(i - 1,j,l) + Dz(i,j,l)) * dy; };
            auto face_y = [&](int i, int j, int l) { return 0.5 * (Dz(i,j - 1,l) + Dz(i,j,l)) * dx; };
            for(int l = 0; l < nz; l++)
            {
                for(int j = 0; j < ny; j++)
                {
                    double a0 = un[U(0,j,l)] * face_x(0,j,l), a1 = un[U(nx,j,l)] * face_x(nx,j,l);
                    bool out0 = ux_in < 0.0, out1 = ux_in > 0.0;
                    if(out0) fout -= a0; else fin += a0;
                    if(out1) fout += a1; else fin -= a1;
                }
                for(int i = 0; i < nx; i++)
                {
                    double a0 = vn[V(i,0,l)] * face_y(i,0,l), a1 = vn[V(i,ny,l)] * face_y(i,ny,l);
                    bool out0 = uy_in < 0.0, out1 = uy_in > 0.0;
                    if(out0) fout -= a0; else fin += a0;
                    if(out1) fout += a1; else fin -= a1;
                }
            }
            if(fout > 1e-9 && fin > 0.0)
            {
                double sc = fin / fout;
                for(int l = 0; l < nz; l++)
                {
                    for(int j = 0; j < ny; j++) { if(ux_in < 0.0) un[U(0,j,l)] *= sc; if(ux_in > 0.0) un[U(nx,j,l)] *= sc; }
                    for(int i = 0; i < nx; i++) { if(uy_in < 0.0) vn[V(i,0,l)] *= sc; if(uy_in > 0.0) vn[V(i,ny,l)] *= sc; }
                }
            }
        }
        //3. w at the layer faces: at the ground it follows the terrain (no flow through it), at the top 0
        #pragma omp parallel for collapse(2)
        for(int l = 0; l <= nz; l++) for(int j = 0; j < ny; j++)
        {
            for(int i = 0; i < nx; i++)
            {
                size_t f = W(i,j,l);
                if(l == nz) { wn[f] = 0.0; continue; }
                if(l == 0)
                {
                    wn[f] = 0.5 * (un[U(i,j,0)] + un[U(i + 1,j,0)]) * sx(i,j,0) + 0.5 * (vn[V(i,j,0)] + vn[V(i,j + 1,0)]) * sy(i,j,0);
                    continue;
                }
                if(Solid(i,j,l - 1) || Solid(i,j,l)) { wn[f] = 0.0; continue; }
                double wf = w[f];
                double uf = 0.25 * (u[U(i,j,l - 1)] + u[U(i + 1,j,l - 1)] + u[U(i,j,l)] + u[U(i + 1,j,l)]);
                double vf = 0.25 * (v[V(i,j,l - 1)] + v[V(i,j + 1,l - 1)] + v[V(i,j,l)] + v[V(i,j + 1,l)]);
                double omf = Om[f];
                auto Wg = [&](int ii, int jj, int ll) -> double
                {
                    if(ii < 0 || ii >= nx || jj < 0 || jj >= ny) return wf;
                    if(ll <= 0) return w[W(ii,jj,0)];
                    if(ll >= nz) return 0.0;
                    if(Solid(ii,jj,ll - 1) || Solid(ii,jj,ll)) return -wf;
                    return w[W(ii,jj,ll)];
                };
                double we = Wg(i + 1,j,l), ww = Wg(i - 1,j,l), wn_ = Wg(i,j + 1,l), ws = Wg(i,j - 1,l), wt = Wg(i,j,l + 1), wb = Wg(i,j,l - 1);
                double dzb = Dz(i,j,l - 1), dzt = Dz(i,j,l), dzf = 0.5 * (dzb + dzt);
                double adv = (uf > 0? (wf - ww) / dx : (we - wf) / dx) * uf
                           + (vf > 0? (wf - ws) / dy : (wn_ - wf) / dy) * vf
                           + (omf > 0? (wf - wb) / dzb : (wt - wf) / dzt) * omf;
                double nT = nu_c(i,j,l), nB = nu_c(i,j,l - 1);
                double nE = 0.25 * (nT + nB + nu_c(i + 1,j,l) + nu_c(i + 1,j,l - 1)), nW = 0.25 * (nT + nB + nu_c(i - 1,j,l) + nu_c(i - 1,j,l - 1));
                double nN = 0.25 * (nT + nB + nu_c(i,j + 1,l) + nu_c(i,j + 1,l - 1)), nS = 0.25 * (nT + nB + nu_c(i,j - 1,l) + nu_c(i,j - 1,l - 1));
                double dif = (nE * (we - wf) - nW * (wf - ww)) / (dx * dx) + (nN * (wn_ - wf) - nS * (wf - ws)) / (dy * dy) + (nT * (wt - wf) / dzt - nB * (wf - wb) / dzb) / dzf;
                //(the transpose of the divergence for w: the pressure difference over the layers' half thicknesses)
                double dpz = (p[C(i,j,l)] - p[C(i,j,l - 1)]) / dzf;
                double dt = std::min(dtc[C(i,j,l - 1)],dtc[C(i,j,l)]);
                wn[f] = wf + dt * (-adv + dif - dpz);
            }
        }
        //4. the pressure from the divergence of the new velocities (forward-backward: stable)
        #pragma omp parallel for collapse(2)
        for(int l = 0; l < nz; l++) for(int j = 0; j < ny; j++)
        {
            for(int i = 0; i < nx; i++)
            {
                size_t c = C(i,j,l);
                if(solid[c]) { pn[c] = 0.0; continue; }
                pn[c] = p[c] - dtc[c] * beta * Divergence(un,vn,wn,i,j,l);
            }
        }
        //5. k and epsilon (equilibrium values in the first layer above the ground and on top of buildings)
        if(!P.freeze_turbulence)
        {
            //(the velocities at the cell centres, once: the gradients of the production read them)
            cc_.resize(3 * p.size());
            #pragma omp parallel for
            for(int c = 0; c < (int)(p.size()); c++)
            {
                int i = c % nx, j = (c / nx) % ny, l = c / (nx * ny);
                bool s0 = solid[(size_t)(c)] != 0;
                cc_[3 * (size_t)(c)] = s0? 0.0 : uc(i,j,l);
                cc_[3 * (size_t)(c) + 1] = s0? 0.0 : vc(i,j,l);
                cc_[3 * (size_t)(c) + 2] = s0? 0.0 : wc(i,j,l);
            }
            #pragma omp parallel for collapse(2)
            for(int l = 0; l < nz; l++) for(int j = 0; j < ny; j++)
            {
                for(int i = 0; i < nx; i++)
                {
                    size_t c = C(i,j,l);
                    if(solid[c]) continue;
                    double uu = uc(i,j,l), vv = vc(i,j,l);
                    bool boundary_in = (i == 0 && ux_in > 0) || (i == nx - 1 && ux_in < 0) || (j == 0 && uy_in > 0) || (j == ny - 1 && uy_in < 0);
                    if(boundary_in || l == nz - 1)
                    {
                        double zag = std::max(Hag(i,j,l),0.5 * Dz(i,j,l));
                        kn[c] = ustar * ustar / std::sqrt(CMU);
                        en[c] = ustar * ustar * ustar / (KAPPA * (zag + P.z0));
                        continue;
                    }
                    if(l == 0 || Solid(i,j,l - 1))
                    {
                        double zp = 0.5 * Dz(i,j,l);
                        double zr = z0[Col(i,j)];
                        double sp = std::hypot(uu,vv);
                        double us = KAPPA * sp / std::log((zp + zr) / zr);
                        kn[c] = std::max(1e-6,us * us / std::sqrt(CMU));
                        en[c] = std::max(1e-9,us * us * us / (KAPPA * (zp + zr)));
                        continue;
                    }
                    double dzk = Dz(i,j,l);
                    auto cv = [&](int ii, int jj, int ll, int comp) -> double
                    {
                        ii = CI(ii); jj = CJ(jj); ll = std::clamp(ll,0,nz - 1);
                        return cc_[3 * C(ii,jj,ll) + (size_t)(comp)];
                    };
                    double g[3][3];
                    for(int q = 0; q < 3; q++)
                    {
                        g[q][0] = (cv(i + 1,j,l,q) - cv(i - 1,j,l,q)) / (2 * dx);
                        g[q][1] = (cv(i,j + 1,l,q) - cv(i,j - 1,l,q)) / (2 * dy);
                        g[q][2] = (cv(i,j,l + 1,q) - cv(i,j,l - 1,q)) / (Zc(i,j,std::min(l + 1,nz - 1)) - Zc(i,j,std::max(l - 1,0)));
                    }
                    double S2 = 0;
                    for(int a = 0; a < 3; a++) for(int b = 0; b < 3; b++) { double s = 0.5 * (g[a][b] + g[b][a]); S2 += 2 * s * s; }
                    double prod = nut[c] * S2;
                    double omc = 0.5 * (Om[W(i,j,l)] + Om[W(i,j,l + 1)]);
                    auto adv_diff = [&](const std::vector<double> & F, double sig) -> double
                    {
                        auto Fg = [&](int ii, int jj, int ll) -> double
                        {
                            if(ii < 0 || jj < 0 || ii >= nx || jj >= ny || ll < 0 || ll >= nz) return F[c];
                            if(solid[C(ii,jj,ll)]) return F[c];
                            return F[C(ii,jj,ll)];
                        };
                        auto nf = [&](int ii, int jj, int ll) -> double
                        {
                            if(ii < 0 || jj < 0 || ii >= nx || jj >= ny || ll < 0 || ll >= nz || solid[C(ii,jj,ll)]) return P.nu + nut[c] / sig;
                            return P.nu + 0.5 * (nut[c] + nut[C(ii,jj,ll)]) / sig;
                        };
                        double f = F[c];
                        double fe = Fg(i + 1,j,l), fw = Fg(i - 1,j,l), fn = Fg(i,j + 1,l), fs = Fg(i,j - 1,l), ft = Fg(i,j,l + 1), fb = Fg(i,j,l - 1);
                        double dzt = l + 1 < nz? Zc(i,j,l + 1) - Zc(i,j,l) : dzk, dzb = l > 0? Zc(i,j,l) - Zc(i,j,l - 1) : dzk;
                        double adv = (uu > 0? (f - fw) / dx : (fe - f) / dx) * uu + (vv > 0? (f - fs) / dy : (fn - f) / dy) * vv
                                   + (omc > 0? (f - fb) / dzb : (ft - f) / dzt) * omc;
                        double dif = (nf(i + 1,j,l) * (fe - f) - nf(i - 1,j,l) * (f - fw)) / (dx * dx) + (nf(i,j + 1,l) * (fn - f) - nf(i,j - 1,l) * (f - fs)) / (dy * dy)
                                   + (nf(i,j,l + 1) * (ft - f) / dzt - nf(i,j,l - 1) * (f - fb) / dzb) / dzk;
                        return -adv + dif;
                    };
                    double dt = dtc[c];
                    double kk = k[c], ee = e[c];
                    double knew = (kk + dt * (adv_diff(k,SIGK) + prod)) / (1.0 + dt * ee / kk);
                    double enew = (ee + dt * (adv_diff(e,SIGE) + C1 * ee / kk * prod)) / (1.0 + dt * C2 * ee / kk);
                    kn[c] = std::max(1e-8,knew);
                    en[c] = std::max(1e-10,enew);
                }
            }
        }
        //the residual: the largest acceleration in pseudo-time of a horizontal velocity (the change over its local step)
        double acc = 0.0;
        #pragma omp parallel for collapse(2) reduction(max:acc)
        for(int l = 0; l < nz; l++) for(int j = 0; j < ny; j++)
        {
            for(int i = 1; i < nx; i++)
            {
                double d = std::fabs(un[U(i,j,l)] - u[U(i,j,l)]);
                if(d > 0.0) acc = std::max(acc,d / std::min(dtc[C(i - 1,j,l)],dtc[C(i,j,l)]));
            }
            if(j > 0) for(int i = 0; i < nx; i++)
            {
                double d = std::fabs(vn[V(i,j,l)] - v[V(i,j,l)]);
                if(d > 0.0) acc = std::max(acc,d / std::min(dtc[C(i,j - 1,l)],dtc[C(i,j,l)]));
            }
        }
        u.swap(un); v.swap(vn); w.swap(wn); p.swap(pn); k.swap(kn); e.swap(en);
        #pragma omp parallel for
        for(int c = 0; c < (int)(nut.size()); c++) nut[(size_t)(c)] = std::min(CMU * k[(size_t)(c)] * k[(size_t)(c)] / e[(size_t)(c)],1e4);
        return acc * std::min(dx,dy) / (P.speed * P.speed);
    }

    // the divergence of a cell: the volume fluxes through its six faces over its volume (the layer faces slope)
    double Divergence(const std::vector<double> & uu, const std::vector<double> & vv, const std::vector<double> & ww, int i, int j, int l) const
    {
        double dz = Dz(i,j,l);
        double aE = i == nx - 1? dz : 0.5 * (dz + Dz(i + 1,j,l)), aW = i == 0? dz : 0.5 * (dz + Dz(i - 1,j,l));
        double aN = j == ny - 1? dz : 0.5 * (dz + Dz(i,j + 1,l)), aS = j == 0? dz : 0.5 * (dz + Dz(i,j - 1,l));
        auto omega = [&](int ll) -> double
        {
            if(ll <= 0 || ll >= nz) return 0.0;
            double ua = 0.25 * (uu[U(i,j,ll - 1)] + uu[U(i + 1,j,ll - 1)] + uu[U(i,j,ll)] + uu[U(i + 1,j,ll)]);
            double va = 0.25 * (vv[V(i,j,ll - 1)] + vv[V(i,j + 1,ll - 1)] + vv[V(i,j,ll)] + vv[V(i,j + 1,ll)]);
            return ww[W(i,j,ll)] - ua * SX(i,j,ll) - va * SY(i,j,ll);
        };
        double flux = (uu[U(i + 1,j,l)] * aE - uu[U(i,j,l)] * aW) * dy + (vv[V(i,j + 1,l)] * aN - vv[V(i,j,l)] * aS) * dx
                    + (omega(l + 1) - omega(l)) * dx * dy;
        return flux / (dx * dy * dz);
    }

    // --- results --------------------------------------------------------------------------------------------------

    // the wind at a height above the terrain of every column (linear between the layers): east, along the rows, up;
    // optionally k
    void At(double height, std::vector<double> & ox, std::vector<double> & oy, std::vector<double> & oz, std::vector<double> * ok = nullptr) const
    {
        ox.assign((size_t)(nx) * ny,0.0); oy = ox; oz = ox;
        if(ok) ok->assign(ox.size(),0.0);
        for(int j = 0; j < ny; j++) for(int i = 0; i < nx; i++)
        {
            int l0 = 0;
            while(l0 + 1 < nz && Hag(i,j,l0 + 1) < height) l0++;
            int l1 = std::min(nz - 1,l0 + 1);
            double f = l1 == l0? 0.0 : std::clamp((height - Hag(i,j,l0)) / (Hag(i,j,l1) - Hag(i,j,l0)),0.0,1.0);
            auto val = [&](int l, int q) -> double
            {
                if(solid[C(i,j,l)]) return 0.0;
                if(q == 0) return 0.5 * (u[U(i,j,l)] + u[U(i + 1,j,l)]);
                if(q == 1) return 0.5 * (v[V(i,j,l)] + v[V(i,j + 1,l)]);
                if(q == 2) return 0.5 * (w[W(i,j,l)] + w[W(i,j,l + 1)]);
                return k[C(i,j,l)];
            };
            size_t c = Col(i,j);
            ox[c] = (1 - f) * val(l0,0) + f * val(l1,0);
            oy[c] = (1 - f) * val(l0,1) + f * val(l1,1);
            oz[c] = (1 - f) * val(l0,2) + f * val(l1,2);
            if(ok) (*ok)[c] = (1 - f) * val(l0,3) + f * val(l1,3);
        }
    }

    // the largest absolute divergence of the cells, relative to speed / cell size
    double MaxDivergence() const
    {
        double m = 0;
        for(int l = 0; l < nz; l++) for(int j = 0; j < ny; j++) for(int i = 0; i < nx; i++)
        {
            if(solid[C(i,j,l)]) continue;
            m = std::max(m,std::fabs(Divergence(u,v,w,i,j,l)));
        }
        return m * std::min(dx,dy) / P.speed;
    }
};

}

#endif // FWRANS_H
