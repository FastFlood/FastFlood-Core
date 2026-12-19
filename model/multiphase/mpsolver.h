#ifndef MPSOLVER_H
#define MPSOLVER_H

/**
 * The dynamic multiphase flow solver: water, debris flows, mudflows and landslide runout in one depth-averaged model.
 *
 * A mixture of water and a granular solid moves with one velocity (the mixture shallow water equations). Per cell:
 *   h      the flow depth (m), water and solids together
 *   hu, hv the momentum per unit mass (m2/s)
 *   hs     the solid volume per unit area (m): the solid fraction is a = hs / h
 *   hr     h times the basal pore pressure ratio r = p_b / (rho g h cos): 0 dry and fully grain-supported, rho_f / rho
 *          hydrostatic (saturated, at rest), 1 liquefied (no effective stress)
 *   z      the bed elevation (m), lowered by entrainment
 *
 * The numerics are made stable for every mix of water and solids, which a solver per phase with blended fluxes is not:
 *   - fluxes: HLLC on the mixture with the hydrostatic reconstruction of Audusse et al. (2004), second order (MUSCL with
 *     the minmod limiter and two-stage Runge-Kutta): a lake at rest stays at rest, depths stay >= 0; the solids and the
 *     pore pressure are carried by the contact wave of the same flux (so they never smear across a front)
 *   - basal friction, solved implicitly at the end of the step from the trial velocity: the turbulent friction of the
 *     water (Manning, weighted with the fluid fraction as in LISEM), then the Coulomb friction mu(I) on the effective
 *     normal stress (1 - r) rho g h cos(theta) plus a cohesion. When the friction can stop the cell within the step the
 *     velocity is set to zero, else it is reduced in the direction of the trial velocity: no jitter, no creep, no
 *     dependence on the time step. For water (no solids, r hydrostatic) the Coulomb part is zero by itself.
 *   - interfaces between cells at rest whose driving force is below their friction carry no flux (well-balanced for
 *     deposits at rest: a pile at its angle of repose stays as it is)
 *   - the pore pressure ratio relaxes to hydrostatic over a diffusion time h^2 / D (exactly integrated), and changes
 *     with dilatancy: loose material that shears contracts and raises it (liquefaction, D-Claw style), dense material
 *     dilates and lowers it
 *   - entrainment of the bed (McDougall and Hungr 2005): a growth rate E * h * |u| where the bed is erodible
 *
 * mu(I) is the rheology of dense granular flows (Jop, Forterre and Pouliquen 2006), with the shear rate of a Bagnold
 * profile (5/2 |u| / h).
 *
 * The solver is independent of the flood solver (model/fullflood): it has its own state and kernels, so the flood model
 * is not changed by it.
 */

#include <vector>
#include "../../common/ffrun.h"
#include <cmath>
#include <algorithm>
#include <functional>
#include <limits>
#include <string>
#include <cstdint>

// (M_PI is not in standard C++: strict compilers, MinGW with -std=c++20, leave it out of <cmath>)
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace mp
{

constexpr double MP_G = 9.81;

// the material and the numerics of a run
struct MPParams
{
    // densities (kg/m3)
    double rho_f = 1000.0;
    double rho_s = 2650.0;
    // granular friction: mu(I) = mu_s + (mu_2 - mu_s) / (I0 / I + 1); mu_s = tan(basal friction angle)
    double mu_s = 0.55;             // tan(28.8 degrees)
    double mu_2 = 0.75;
    double I0 = 0.3;
    double grain_size = 0.01;       // m (the d of the inertial number)
    double cohesion = 0.0;          // Pa
    bool use_mu_I = true;           // false: Coulomb with mu_s only
    // the water: Manning's n (s/m^(1/3)), weighted with the fluid fraction
    double manning = 0.03;
    // a Voellmy turbulence term for dry avalanches (m/s2); 0: off
    double voellmy_xi = 0.0;
    // pore pressure: diffusivity (m2/s) of the relaxation to hydrostatic, and the dilatancy coefficient
    double pore_diffusivity = 1e-3;
    double dilatancy = 0.0;         // 0: off; with it, loose material (a < a_crit) that shears raises r
    double alpha_crit = 0.56;       // critical-state solid fraction
    double alpha_max = 0.65;        // the densest packing
    // entrainment (McDougall and Hungr): the bed grows the flow by E * h * |u| (1/m); 0: off
    double entrainment = 0.0;
    double entrain_min_speed = 0.5; // m/s: below this nothing is entrained
    double bed_alpha = 0.6;         // solid fraction of entrained material
    double bed_r = 1.0;             // its pore pressure ratio relative to hydrostatic (1: saturated at hydrostatic)
    // numerics
    double cfl = 0.45;
    double dt_max = 1.0;
    double h_dry = 1e-5;            // m: below this a cell is dry
    bool second_order = true;
    // the edges of the grid: true lets flow out (transmissive), false is a wall
    bool open_boundaries = true;
    // only the blocks of cells with material are computed (false: every cell, for checks)
    bool active_tiles = true;
    // dispersive waves: the non-hydrostatic pressure of a one-layer model in hyperbolic (relaxed) form (Escalante,
    // Dumbser and Castro 2019), solved in sub-steps where the water is deep enough and the waves do not break
    bool dispersive = false;
    double nh_alpha = 3.0;          // the relaxation speed c = alpha sqrt(g h): 3 to 5
    double nh_min_depth = 0.05;     // m: shallower water is plain shallow water (the swash)
    double breaking_start = 0.6;    // a cell breaks when its surface rises faster than this times sqrt(g h) (Kennedy et al. 2000)
    double breaking_stop = 0.3;     // and stops breaking below this
};

// incoming waves and a water level at an edge of the grid, in a relaxation zone (the waves that come back are absorbed
// in it): a regular wave or the sum of components, on a still-water level that changes in time (tide and surge)
struct MPWaveMaker
{
    int edge = 0;                   // 0 west, 1 east, 2 south (row 0), 3 north (last row)
    double width = 50.0;            // m: the relaxation zone
    struct Component { double amplitude, period, direction_deg, phase; };
    std::vector<Component> waves;   // direction: of travel, degrees from the inward normal of the edge
    std::vector<double> level_t, level;   // still-water level (m) at times (s); empty: the level at the start
    double ramp = 0.0;              // s: the waves grow in this time (0: two periods)
    double LevelAt(double t, double def) const
    {
        if(level_t.empty()) return def;
        if(t <= level_t.front()) return level.front();
        if(t >= level_t.back()) return level.back();
        size_t i = (size_t)(std::upper_bound(level_t.begin(),level_t.end(),t) - level_t.begin());
        double f = (t - level_t[i - 1]) / std::max(1e-12,level_t[i] - level_t[i - 1]);
        return level[i - 1] + f * (level[i] - level[i - 1]);
    }
};

// the wave number of a period at a depth (linear waves: omega^2 = g k tanh(k h))
inline double MPWaveNumber(double period, double depth)
{
    double om = 2.0 * M_PI / period;
    double k = om / std::sqrt(MP_G * std::max(depth,1e-3));
    for(int i = 0; i < 50; i++)
    {
        double t = std::tanh(k * depth);
        double f = MP_G * k * t - om * om;
        double df = MP_G * t + MP_G * k * depth * (1.0 - t * t);
        double kn = k - f / df;
        if(std::fabs(kn - k) < 1e-12 * k) { k = kn; break; }
        k = std::max(1e-9,kn);
    }
    return k;
}

// one cell of an inflow: a hydrograph of the volume rate (m3/s) and its solid fraction at times (s)
struct MPInflow
{
    int r = 0, c = 0;
    std::vector<double> t, q;
    double alpha = 0.0;
    double QAt(double time) const
    {
        if(t.empty()) return 0.0;
        if(time <= t.front()) return q.front();
        if(time >= t.back()) return q.back();
        size_t i = (size_t)(std::upper_bound(t.begin(),t.end(),time) - t.begin());
        double f = (time - t[i - 1]) / std::max(1e-12,t[i] - t[i - 1]);
        return q[i - 1] + f * (q[i] - q[i - 1]);
    }
};

// the state and the solver
class MPSolver
{
public:
    int nr = 0, nc = 0;
    double dx = 1.0, dy = 1.0;
    MPParams p;

    // state (row-major, index r * nc + c)
    std::vector<double> z, h, hu, hv, hs, hr;
    std::vector<uint8_t> active;     // 0: outside the model (a wall)
    std::vector<double> erodible;    // m of bed that can be entrained
    std::vector<MPInflow> inflows;
    std::vector<MPWaveMaker> wavemakers;
    std::vector<double> hw, hq;      // dispersive waves: depth times the mean vertical velocity and the pressure at the bed
    std::vector<uint8_t> breaking;
    std::vector<double> eta_prev;
    double still_level = 0.0;        // the still-water level of the wave makers before their series
    // friction that moves with the material: the depth times tan of its basal friction angle (empty: p.mu_s
    // everywhere). Sources of their own friction set it (SetFriction); it is carried by the mass fluxes from the cell
    // the material comes from, and the friction of a cell is hmu / h (within the frictions given)
    std::vector<double> hmu;
    double mu_lo = 0.0, mu_hi = 0.0;

    // results
    std::vector<double> h_max, v_max, eroded, t_arrival;
    double time = 0.0;
    double last_dt = 0.0;
    long long steps = 0;
    double volume_in = 0.0, solids_in = 0.0;      // added by inflows and entrainment
    double volume_out = 0.0, solids_out = 0.0;    // left through the open edges

    void Init(int rows, int cols, double cell_x, double cell_y)
    {
        nr = rows; nc = cols; dx = cell_x; dy = cell_y;
        size_t n = (size_t)(nr) * nc;
        z.assign(n,0.0); h.assign(n,0.0); hu.assign(n,0.0); hv.assign(n,0.0); hs.assign(n,0.0); hr.assign(n,0.0);
        active.assign(n,1);
        erodible.assign(n,0.0);
        hw.assign(n,0.0); hq.assign(n,0.0); breaking.assign(n,0); eta_prev.clear();
        hmu.clear(); hmu1.clear(); hmu2.clear();
        h_max.assign(n,0.0); v_max.assign(n,0.0); eroded.assign(n,0.0); t_arrival.assign(n,-1.0);
        time = 0.0; steps = 0;
        volume_in = solids_in = volume_out = solids_out = 0.0;
        tiles_dirty = true;
        stage_dirty = true;
        tile_on.clear();
    }
    size_t Id(int r, int c) const { return (size_t)(r) * nc + c; }

    // the friction of a cell's material: tan of a basal friction angle (after SetMaterial, which sets its depth)
    void SetFriction(int r, int c, double mu)
    {
        if(hmu.size() != h.size())
        {
            hmu.resize(h.size());
            for(size_t i = 0; i < h.size(); i++) hmu[i] = h[i] * p.mu_s;
            mu_lo = mu_hi = p.mu_s;
        }
        size_t i = Id(r,c);
        hmu[i] = h[i] * mu;
        mu_lo = std::min(mu_lo,mu); mu_hi = std::max(mu_hi,mu);
        stage_dirty = true;
    }
    // tan of the basal friction angle of the material of a cell
    double MuAt(const std::vector<double> & H, const std::vector<double> & M, size_t i) const
    {
        if(M.empty() || H[i] <= p.h_dry) return p.mu_s;
        return std::clamp(M[i] / H[i],mu_lo,mu_hi);
    }

    // --- active tiles: only blocks of 16 x 16 cells with material (and a ring of blocks around them) are computed;
    // every cell outside them is dry. A change of the state from outside the solver (SetMaterial does it) calls
    // Touch, so the next step looks at the whole grid again.
    static constexpr int TILE = 16;
    int ntr = 0, ntc = 0;
    std::vector<uint8_t> tile_on;
    std::vector<int> tile_list;
    bool tiles_dirty = true;
    bool stage_dirty = true;
    void Touch() { tiles_dirty = true; stage_dirty = true; }
    bool TileOn(int r, int c) const { return tile_on[(size_t)(r / TILE) * ntc + c / TILE] != 0; }
    void UpdateTiles()
    {
        ntr = (nr + TILE - 1) / TILE; ntc = (nc + TILE - 1) / TILE;
        size_t nt = (size_t)(ntr) * ntc;
        bool full = tiles_dirty || tile_on.size() != nt;
        std::vector<uint8_t> wet(nt,0);
        #pragma omp parallel for schedule(monotonic:dynamic,4)
        for(int t = 0; t < (int)(nt); t++)
        {
            if(!full && !tile_on[(size_t)(t)]) continue;
            int r0 = (t / ntc) * TILE, c0 = (t % ntc) * TILE;
            int r1 = std::min(nr,r0 + TILE), c1 = std::min(nc,c0 + TILE);
            bool w = false;
            for(int r = r0; r < r1 && !w; r++) for(int c = c0; c < c1; c++) if(h[Id(r,c)] > p.h_dry) { w = true; break; }
            wet[(size_t)(t)] = w;
        }
        for(const MPInflow & in : inflows) if(in.r >= 0 && in.c >= 0 && in.r < nr && in.c < nc) wet[(size_t)(in.r / TILE) * ntc + in.c / TILE] = 1;
        for(const MPWaveMaker & wm : wavemakers)
        {
            // the relaxation zone is always computed
            int nw = std::max(1,(int)(std::ceil(wm.width / (wm.edge < 2? dx : dy))));
            for(int t = 0; t < (int)(nt); t++)
            {
                int r0 = (t / ntc) * TILE, c0 = (t % ntc) * TILE;
                bool in = wm.edge == 0? c0 < nw : wm.edge == 1? c0 + TILE > nc - nw : wm.edge == 2? r0 < nw : r0 + TILE > nr - nw;
                if(in) wet[(size_t)(t)] = 1;
            }
        }
        tile_on.assign(nt,0);
        tile_list.clear();
        for(int tr = 0; tr < ntr; tr++) for(int tc = 0; tc < ntc; tc++)
        {
            bool on = false;
            for(int a = -1; a <= 1 && !on; a++) for(int b = -1; b <= 1; b++)
            {
                int rr = tr + a, cc = tc + b;
                if(rr >= 0 && cc >= 0 && rr < ntr && cc < ntc && wet[(size_t)(rr) * ntc + cc]) { on = true; break; }
            }
            if(on || !p.active_tiles) { tile_on[(size_t)(tr) * ntc + tc] = 1; tile_list.push_back(tr * ntc + tc); }
        }
        tiles_dirty = false;
    }
    // f(r, c) for every cell of the active tiles (in parallel)
    template<class F> void ForActive(F f) const
    {
        #pragma omp parallel for schedule(monotonic:dynamic,2)
        for(int k = 0; k < (int)(tile_list.size()); k++)
        {
            int t = tile_list[(size_t)(k)];
            int r0 = (t / ntc) * TILE, c0 = (t % ntc) * TILE;
            int r1 = std::min(nr,r0 + TILE), c1 = std::min(nc,c0 + TILE);
            for(int r = r0; r < r1; r++) for(int c = c0; c < c1; c++) f(r,c);
        }
    }

    // material released in a cell: depth, solid fraction, pore pressure ratio relative to hydrostatic (1: hydrostatic)
    void SetMaterial(int r, int c, double depth, double alpha, double r_rel = 1.0)
    {
        size_t i = Id(r,c);
        alpha = std::clamp(alpha,0.0,p.alpha_max);
        h[i] = std::max(0.0,depth);
        hs[i] = alpha * h[i];
        hr[i] = h[i] * std::clamp(r_rel * Hydrostatic(alpha),0.0,1.0);
        if(!hmu.empty()) hmu[i] = h[i] * p.mu_s;
        hu[i] = hv[i] = 0.0;
        tiles_dirty = true;
        stage_dirty = true;
    }

    // the pore pressure ratio of water at rest in a mixture of solid fraction a
    double Hydrostatic(double a) const
    {
        double rho = a * p.rho_s + (1.0 - a) * p.rho_f;
        return p.rho_f / rho;
    }
    double Volume() const { double s = 0; for(size_t i = 0; i < h.size(); i++) s += h[i]; return s * dx * dy; }
    double Solids() const { double s = 0; for(size_t i = 0; i < hs.size(); i++) s += hs[i]; return s * dx * dy; }

    // the largest stable time step
    double StableDt()
    {
        UpdateTiles();
        std::vector<double> rates(tile_list.size(),0.0);
        #pragma omp parallel for schedule(monotonic:dynamic,2)
        for(int k = 0; k < (int)(tile_list.size()); k++)
        {
            int t = tile_list[(size_t)(k)];
            int r0 = (t / ntc) * TILE, c0 = (t % ntc) * TILE;
            int r1 = std::min(nr,r0 + TILE), c1 = std::min(nc,c0 + TILE);
            double rate = 0.0;
            for(int r = r0; r < r1; r++) for(int c = c0; c < c1; c++)
            {
                size_t i = Id(r,c);
                if(!active[i] || h[i] <= p.h_dry) continue;
                double cw = std::sqrt(MP_G * h[i]);
                double u = hu[i] / h[i], v = hv[i] / h[i];
                rate = std::max(rate,(std::fabs(u) + cw) / dx + (std::fabs(v) + cw) / dy);
            }
            rates[(size_t)(k)] = rate;
        }
        double rate = 0.0;
        for(double x : rates) rate = std::max(rate,x);
        if(rate <= 0.0) return p.dt_max;
        return std::min(p.dt_max,p.cfl / rate);
    }

    // one step (dt <= 0: the stable step); returns the step taken
    double Step(double dt = -1.0)
    {
        double dts = StableDt();
        if(dt <= 0.0 || dt > dts) dt = dts;
        // the faces held by friction, from the state at the start of the step: the same for both stages, whose
        // intermediate velocities have not had their friction yet
        RestFaces();
        bool fr = !hmu.empty();
        if(!p.second_order)
        {
            Advance(dt,h,hu,hv,hs,hr,h,hu,hv,hs,hr,1.0,fr? &hmu : nullptr,fr? &hmu : nullptr);
        }else
        {
            //two-stage Runge-Kutta (Heun, strong stability preserving): U1 = U + dt L(U); U = (U + U1 + dt L(U1)) / 2
            // the stage copies hold the state everywhere: outside the active tiles it does not change
            size_t n = h.size();
            if(h1.size() != n || stage_dirty || (fr && hmu1.size() != n))
            {
                stage_dirty = false;
                h1 = h; hu1 = hu; hv1 = hv; hs1 = hs; hr1 = hr;
                h2 = h; hu2 = hu; hv2 = hv; hs2 = hs; hr2 = hr;
                if(fr) { hmu1 = hmu; hmu2 = hmu; }
            }
            Advance(dt,h,hu,hv,hs,hr,h1,hu1,hv1,hs1,hr1,0.5,fr? &hmu : nullptr,fr? &hmu1 : nullptr);
            Advance(dt,h1,hu1,hv1,hs1,hr1,h2,hu2,hv2,hs2,hr2,0.5,fr? &hmu1 : nullptr,fr? &hmu2 : nullptr);
            ForActive([&](int r, int c)
            {
                size_t k = Id(r,c);
                h[k] = 0.5 * (h[k] + h2[k]); hu[k] = 0.5 * (hu[k] + hu2[k]); hv[k] = 0.5 * (hv[k] + hv2[k]);
                hs[k] = 0.5 * (hs[k] + hs2[k]); hr[k] = 0.5 * (hr[k] + hr2[k]);
                if(fr) hmu[k] = 0.5 * (hmu[k] + hmu2[k]);
            });
        }
        if(p.dispersive) Dispersive(dt);
        if(!wavemakers.empty()) WaveMakers(dt);
        Sources(dt);
        time += dt;
        last_dt = dt;
        steps++;
        Record();
        if(p.second_order)
        {
            // the stage copies of the active tiles to the state at the end of the step, so they are right wherever
            // a later step reads them
            ForActive([&](int r, int c)
            {
                size_t k = Id(r,c);
                h1[k] = h2[k] = h[k]; hu1[k] = hu2[k] = hu[k]; hv1[k] = hv2[k] = hv[k];
                hs1[k] = hs2[k] = hs[k]; hr1[k] = hr2[k] = hr[k];
                if(!hmu.empty()) hmu1[k] = hmu2[k] = hmu[k];
            });
        }
        return dt;
    }

    // run to a time (callback after every step; return false from it to stop)
    void RunTo(double t_end, const std::function<bool(MPSolver &)> & each = nullptr)
    {
        while(time < t_end - 1e-9)
        {
            if(FFRunStopped()) break;
            double dt = std::min(StableDt(),t_end - time);
            Step(dt);
            if(each && !each(*this)) break;
        }
    }

    // --- internals ---------------------------------------------------------------------------------------------

    std::vector<double> h1, hu1, hv1, hs1, hr1, h2, hu2, hv2, hs2, hr2;   // the stages of a step
    std::vector<double> hmu1, hmu2;

    static double Minmod(double a, double b)
    {
        if(a * b <= 0.0) return 0.0;
        return std::fabs(a) < std::fabs(b)? a : b;
    }
    // the monotonized central limiter (van Leer 1977): as minmod at extrema and steep changes, central elsewhere; far
    // less damping of waves of ten to twenty cells than minmod
    static double MC(double a, double b)
    {
        if(a * b <= 0.0) return 0.0;
        double c = 0.5 * (a + b);
        double m = std::min(std::fabs(c),2.0 * std::min(std::fabs(a),std::fabs(b)));
        return a > 0.0? m : -m;
    }

    // the values at the faces of a cell along one direction (MUSCL on the surface, the velocities and the fractions)
    struct Face { double h, u, v, a, rr, z; };

    // the state of a neighbour (walls: the cell itself, mirrored velocity; open edges: a copy)
    bool Neighbour(int r, int c, int dr, int dc, int & rn, int & cn) const
    {
        rn = r + dr; cn = c + dc;
        return rn >= 0 && cn >= 0 && rn < nr && cn < nc && active[Id(rn,cn)];
    }

    // the reconstructed values of cell (r,c) at its two faces along x (dir 0) or y (dir 1). The bed is continuous
    // between cells (the face bed is the mean of the two cells, as Kurganov and Petrova 2007), so a flow on a slope
    // steeper than its depth per cell feels the whole slope (a bed of steps would hold it); the depths at the faces
    // come from the surface, and when one would be negative the other takes twice the mean (the mass is kept).
    // Towards a dry neighbour whose bed is above the surface of the cell (a bank) the face keeps the bed of the cell:
    // the hydrostatic reconstruction of the flux then makes it a wall, and a lake at rest stays at rest.
    void FaceValues(const std::vector<double> & H, const std::vector<double> & HU, const std::vector<double> & HV,
                    const std::vector<double> & HS, const std::vector<double> & HR, int r, int c, int dir, Face & lo, Face & hi) const
    {
        size_t i = Id(r,c);
        double hc = H[i];
        bool wet = hc > p.h_dry;
        double uc = wet? HU[i] / hc : 0.0, vc = wet? HV[i] / hc : 0.0;
        double ac = wet? HS[i] / hc : 0.0, rc = wet? HR[i] / hc : 0.0;
        double zc = z[i], ec = zc + hc;
        int dr = dir == 1? 1 : 0, dc = dir == 0? 1 : 0;
        int rm, cm, rp, cp;
        bool okm = Neighbour(r,c,-dr,-dc,rm,cm), okp = Neighbour(r,c,dr,dc,rp,cp);
        size_t im = okm? Id(rm,cm) : i, ip = okp? Id(rp,cp) : i;
        auto face_bed = [&](bool ok, size_t n) -> double
        {
            if(!ok) return zc;
            if(H[n] <= p.h_dry && z[n] >= ec) return zc;      // a dry bank above the surface
            return 0.5 * (zc + z[n]);
        };
        double blo = face_bed(okm,im), bhi = face_bed(okp,ip);
        lo = {0.0,uc,vc,ac,rc,blo};
        hi = {0.0,uc,vc,ac,rc,bhi};
        if(!wet) return;
        //the surface and the other values: limited slopes (second order) where both neighbours are wet
        double de = 0, du = 0, dv = 0, da = 0, drr = 0;
        if(p.second_order && okm && okp && H[im] > p.h_dry && H[ip] > p.h_dry)
        {
            double em = z[im] + H[im], ep = z[ip] + H[ip];
            de = MC(ec - em,ep - ec);
            du = MC(uc - HU[im] / H[im],HU[ip] / H[ip] - uc);
            dv = MC(vc - HV[im] / H[im],HV[ip] / H[ip] - vc);
            da = Minmod(ac - HS[im] / H[im],HS[ip] / H[ip] - ac);
            drr = Minmod(rc - HR[im] / H[im],HR[ip] / H[ip] - rc);
        }
        double hl = ec - 0.5 * de - blo, hh = ec + 0.5 * de - bhi;
        if(hl < 0.0) { hl = 0.0; hh = 2.0 * hc; }
        else if(hh < 0.0) { hh = 0.0; hl = 2.0 * hc; }
        lo.h = hl; hi.h = hh;
        lo.u = uc - 0.5 * du; hi.u = uc + 0.5 * du;
        lo.v = vc - 0.5 * dv; hi.v = vc + 0.5 * dv;
        lo.a = std::clamp(ac - 0.5 * da,0.0,p.alpha_max); hi.a = std::clamp(ac + 0.5 * da,0.0,p.alpha_max);
        lo.rr = std::clamp(rc - 0.5 * drr,0.0,1.0); hi.rr = std::clamp(rc + 0.5 * drr,0.0,1.0);
    }

    // HLLC flux of (h, h un, h ut, h a, h r) across a face with normal velocity un (L to R)
    static void HLLC(double hL, double uL, double vL, double aL, double rL, double hR, double uR, double vR, double aR, double rR,
                     double hdry, double F[5])
    {
        F[0] = F[1] = F[2] = F[3] = F[4] = 0.0;
        if(hL <= hdry && hR <= hdry) return;
        double cL = std::sqrt(MP_G * std::max(hL,0.0)), cR = std::sqrt(MP_G * std::max(hR,0.0));
        double sL, sR;
        if(hL <= hdry)
        {
            sL = uR - 2.0 * cR; sR = uR + cR;
        }else if(hR <= hdry)
        {
            sL = uL - cL; sR = uL + 2.0 * cL;
        }else
        {
            // Einfeldt: the Roe averages
            double hs = 0.5 * (hL + hR);
            double sq = std::sqrt(hL) + std::sqrt(hR);
            double ur = (std::sqrt(hL) * uL + std::sqrt(hR) * uR) / sq;
            double cr = std::sqrt(MP_G * hs);
            sL = std::min(uL - cL,ur - cr); sR = std::max(uR + cR,ur + cr);
        }
        double qL = hL * uL, qR = hR * uR;
        double fL0 = qL, fL1 = qL * uL + 0.5 * MP_G * hL * hL;
        double fR0 = qR, fR1 = qR * uR + 0.5 * MP_G * hR * hR;
        double fh, fq;
        if(sL >= 0.0) { fh = fL0; fq = fL1; }
        else if(sR <= 0.0) { fh = fR0; fq = fR1; }
        else
        {
            fh = (sR * fL0 - sL * fR0 + sL * sR * (hR - hL)) / (sR - sL);
            fq = (sR * fL1 - sL * fR1 + sL * sR * (qR - qL)) / (sR - sL);
        }
        //the contact wave: the transverse velocity and the scalars from the upwind side
        double den = hR * (uR - sR) - hL * (uL - sL);
        double sm = std::fabs(den) > 1e-12? (sL * hR * (uR - sR) - sR * hL * (uL - sL)) / den : 0.5 * (uL + uR);
        double vt, at, rt;
        if(sm >= 0.0) { vt = vL; at = aL; rt = rL; } else { vt = vR; at = aR; rt = rR; }
        F[0] = fh; F[1] = fq; F[2] = fh * vt; F[3] = fh * at; F[4] = fh * rt;
    }

    std::vector<uint8_t> rest_x, rest_y;   // faces held by friction (x: nr by nc + 1, y: nr + 1 by nc)
    void RestFaces()
    {
        if(rest_x.size() != (size_t)(nr) * (nc + 1)) rest_x.assign((size_t)(nr) * (nc + 1),0);
        if(rest_y.size() != (size_t)(nr + 1) * nc) rest_y.assign((size_t)(nr + 1) * nc,0);
        // the faces of the active tiles, both towards higher and lower indices: the faces between an active and an
        // inactive tile are set by the active one
        ForActive([&](int r, int c)
        {
            size_t i = Id(r,c);
            rest_x[(size_t)(r) * (nc + 1) + c + 1] = c + 1 < nc && active[i] && active[Id(r,c + 1)] && AtRestFace(h,hu,hv,hs,hr,i,Id(r,c + 1),dx);
            rest_y[(size_t)(r + 1) * nc + c] = r + 1 < nr && active[i] && active[Id(r + 1,c)] && AtRestFace(h,hu,hv,hs,hr,i,Id(r + 1,c),dy);
            if(c == 0 || !TileOn(r,c - 1)) rest_x[(size_t)(r) * (nc + 1) + c] = c > 0 && active[i] && active[Id(r,c - 1)] && AtRestFace(h,hu,hv,hs,hr,Id(r,c - 1),i,dx);
            if(r == 0 || !TileOn(r - 1,c)) rest_y[(size_t)(r) * nc + c] = r > 0 && active[i] && active[Id(r - 1,c)] && AtRestFace(h,hu,hv,hs,hr,Id(r - 1,c),i,dy);
        });
    }

    // a friction-limited face: both cells at rest and the driving force across the face below the resistance of the
    // material (Coulomb on the effective stress plus cohesion): no flux. This keeps deposits at rest exactly at rest.
    bool AtRestFace(const std::vector<double> & H, const std::vector<double> & HU, const std::vector<double> & HV,
                    const std::vector<double> & HS, const std::vector<double> & HR, size_t a, size_t b, double dist) const
    {
        const double vrest = 1e-9;
        for(size_t k : {a,b})
        {
            if(H[k] <= p.h_dry) continue;
            if(std::fabs(HU[k]) > vrest * H[k] || std::fabs(HV[k]) > vrest * H[k]) return false;
        }
        double ha = H[a] > p.h_dry? H[a] : 0.0, hb = H[b] > p.h_dry? H[b] : 0.0;
        if(ha <= 0.0 && hb <= 0.0) return true;
        //the material that would move: the higher surface
        double ea = z[a] + ha, eb = z[b] + hb;
        size_t up = ea >= eb? a : b;
        double hu_ = H[up];
        if(hu_ <= p.h_dry) return true;
        double alpha = std::clamp(HS[up] / hu_,0.0,p.alpha_max);
        double rr = std::clamp(HR[up] / hu_,0.0,1.0);
        double rho = alpha * p.rho_s + (1.0 - alpha) * p.rho_f;
        //driving acceleration: g times the surface slope; resistance: mu_s (1 - r) g + c / (rho h)
        double drive = MP_G * std::fabs(ea - eb) / dist;
        double mus = hmu.empty()? p.mu_s : std::clamp(hmu[up] / hu_,mu_lo,mu_hi);
        double resist = mus * (1.0 - rr) * MP_G + p.cohesion / (rho * hu_);
        return drive <= resist;
    }

    // per stage: the reconstructed face values of every cell, and the fluxes of every face
    struct FaceFlux { double f[5]; double pa, pb; double m; };   // m: the flux of hmu (friction moving with the mass)
    std::vector<Face> rec_lo_x, rec_hi_x, rec_lo_y, rec_hi_y;
    std::vector<FaceFlux> flux_x, flux_y;
    std::vector<double> theta_;

    // the flux across one face from the face values of the cells on both sides (a cell of an inactive tile is dry:
    // its face values are made here, they are not in the arrays of the step)
    void FaceFluxOf(const std::vector<double> & H, const std::vector<double> & HU, const std::vector<double> & HV,
                    const std::vector<double> & HS, const std::vector<double> & HR, int dir, int fr, int fc, FaceFlux & out) const
    {
        out = FaceFlux{{0,0,0,0,0},0,0,0};
        int ra = dir == 0? fr : fr - 1, ca = dir == 0? fc - 1 : fc;
        int rb = fr, cb = fc;
        bool ina = ra >= 0 && ca >= 0 && ra < nr && ca < nc && active[Id(ra,ca)];
        bool inb = rb >= 0 && cb >= 0 && rb < nr && cb < nc && active[Id(rb,cb)];
        if(!ina && !inb) return;
        if((!ina || H[Id(ra,ca)] <= p.h_dry) && (!inb || H[Id(rb,cb)] <= p.h_dry)) return;   // dry on both sides
        const std::vector<Face> & HI = dir == 0? rec_hi_x : rec_hi_y;
        const std::vector<Face> & LO = dir == 0? rec_lo_x : rec_lo_y;
        Face fa, fb, tmp;
        if(ina) { if(TileOn(ra,ca)) fa = HI[Id(ra,ca)]; else FaceValues(H,HU,HV,HS,HR,ra,ca,dir,tmp,fa); }
        if(inb) { if(TileOn(rb,cb)) fb = LO[Id(rb,cb)]; else FaceValues(H,HU,HV,HS,HR,rb,cb,dir,fb,tmp); }
        bool open_edge = false;
        if(!ina || !inb)
        {
            bool edge = dir == 0? (fc == 0 || fc == nc) : (fr == 0 || fr == nr);
            open_edge = p.open_boundaries && edge;
            // a wall: the mirror state; an open edge: the same state, but nothing flows in through it
            if(!ina) { fa = fb; double & un = dir == 0? fa.u : fa.v; if(!open_edge) un *= -1.0; else un = std::min(0.0,un); if(open_edge) (dir == 0? fb.u : fb.v) = un; }
            if(!inb) { fb = fa; double & un = dir == 0? fb.u : fb.v; if(!open_edge) un *= -1.0; else un = std::max(0.0,un); if(open_edge) (dir == 0? fa.u : fa.v) = un; }
        }
        bool rest = ina && inb && (dir == 0? rest_x[(size_t)(fr) * (nc + 1) + fc] != 0 : rest_y[(size_t)(fr) * nc + fc] != 0);
        if(rest)
        {
            // a face held by friction: a wall for both cells, each feels the pressure of its own side
            out.pa = 0.5 * MP_G * fa.h * fa.h;
            out.pb = 0.5 * MP_G * fb.h * fb.h;
            return;
        }
        //hydrostatic reconstruction: the bed of the face is the higher of the two
        double zf = std::max(fa.z,fb.z);
        double hA = std::max(0.0,fa.h + fa.z - zf), hB = std::max(0.0,fb.h + fb.z - zf);
        double unA = dir == 0? fa.u : fa.v, utA = dir == 0? fa.v : fa.u;
        double unB = dir == 0? fb.u : fb.v, utB = dir == 0? fb.v : fb.u;
        HLLC(hA,unA,utA,fa.a,fa.rr,hB,unB,utB,fb.a,fb.rr,p.h_dry,out.f);
        // the momentum of the faces gets the pressure of the reconstructed depth: the bed source terms
        out.pa = 0.5 * MP_G * (fa.h * fa.h - hA * hA);
        out.pb = 0.5 * MP_G * (fb.h * fb.h - hB * hB);
    }

    // g(dir, fr, fc) for every face of the active tiles, each face once: a cell owns its faces towards lower
    // indices, and towards higher ones where the next cell is in an inactive tile or outside the grid
    template<class G> void ForActiveFaces(G g) const
    {
        ForActive([&](int r, int c)
        {
            g(0,r,c);
            if(c + 1 == nc || !TileOn(r,c + 1)) g(0,r,c + 1);
            g(1,r,c);
            if(r + 1 == nr || !TileOn(r + 1,c)) g(1,r + 1,c);
        });
    }

    // U_out = U + dt L(U) with L from the fluxes of U (wout: the share of this stage in the outflow of the step: 1 for
    // a first-order step, 0.5 for each of the two stages of Heun's method, whose results the caller averages). Only
    // the active tiles are computed: outside them nothing changes.
    void Advance(double dt, const std::vector<double> & H, const std::vector<double> & HU, const std::vector<double> & HV,
                 const std::vector<double> & HS, const std::vector<double> & HR,
                 std::vector<double> & Ho, std::vector<double> & HUo, std::vector<double> & HVo,
                 std::vector<double> & HSo, std::vector<double> & HRo, double wout,
                 const std::vector<double> * MU = nullptr, std::vector<double> * MUo = nullptr)
    {
        size_t n = H.size();
        if(rec_lo_x.size() != n) { rec_lo_x.resize(n); rec_hi_x.resize(n); rec_lo_y.resize(n); rec_hi_y.resize(n); theta_.assign(n,1.0); }
        flux_x.resize((size_t)(nr) * (nc + 1));
        flux_y.resize((size_t)(nr + 1) * nc);
        //1. the face values of every cell, once
        ForActive([&](int r, int c)
        {
            size_t i = Id(r,c);
            if(!active[i]) return;
            FaceValues(H,HU,HV,HS,HR,r,c,0,rec_lo_x[i],rec_hi_x[i]);
            FaceValues(H,HU,HV,HS,HR,r,c,1,rec_lo_y[i],rec_hi_y[i]);
        });
        //2. the fluxes of every face
        auto fx = [&](int fr, int fc) -> FaceFlux & { return flux_x[(size_t)(fr) * (nc + 1) + fc]; };
        auto fy = [&](int fr, int fc) -> FaceFlux & { return flux_y[(size_t)(fr) * nc + fc]; };
        ForActiveFaces([&](int dir, int fr, int fc) { FaceFluxOf(H,HU,HV,HS,HR,dir,fr,fc,dir == 0? fx(fr,fc) : fy(fr,fc)); });
        // positivity: a cell can not give more than it has; where the outflow of a step would exceed its content, its
        // outgoing fluxes are scaled down; with the depths of the faces, which can reach twice the mean on steep beds,
        // the time step alone does not ensure it
        std::vector<double> & theta = theta_;
        ForActive([&](int r, int c)
        {
            size_t k = Id(r,c);
            theta[k] = 1.0;
            if(!active[k]) return;
            double o = std::max(0.0,fx(r,c + 1).f[0]) * dt / dx + std::max(0.0,-fx(r,c).f[0]) * dt / dx
                     + std::max(0.0,fy(r + 1,c).f[0]) * dt / dy + std::max(0.0,-fy(r,c).f[0]) * dt / dy;
            if(o > H[k]) theta[k] = H[k] / o;
        });
        ForActiveFaces([&](int dir, int fr, int fc)
        {
            FaceFlux & f = dir == 0? fx(fr,fc) : fy(fr,fc);
            int ra = dir == 0? fr : fr - 1, ca = dir == 0? fc - 1 : fc;
            // the donor is the cell the mass leaves; a cell of an inactive tile is dry and gives nothing
            int rd = f.f[0] >= 0.0? ra : fr, cd = f.f[0] >= 0.0? ca : fc;
            if(rd < 0 || cd < 0 || rd >= nr || cd >= nc) { f.m = MU? f.f[0] * p.mu_s : 0.0; return; }
            double t = TileOn(rd,cd)? theta[Id(rd,cd)] : 0.0;
            if(t < 1.0) for(double & x : f.f) x *= t;
            // the friction moves with the mass, from the donor (read here, before any cell changes: the first-order
            // step writes in place)
            f.m = MU? f.f[0] * MuAt(H,*MU,Id(rd,cd)) : 0.0;
        });
        // what left through the open edges, after the scaling
        if(p.open_boundaries)
        {
            double out_sum = 0.0;
            for(int r = 0; r < nr; r++)
            {
                if(active[Id(r,0)] && TileOn(r,0)) out_sum -= fx(r,0).f[0] * dy;
                if(active[Id(r,nc - 1)] && TileOn(r,nc - 1)) out_sum += fx(r,nc).f[0] * dy;
            }
            for(int c = 0; c < nc; c++)
            {
                if(active[Id(0,c)] && TileOn(0,c)) out_sum -= fy(0,c).f[0] * dx;
                if(active[Id(nr - 1,c)] && TileOn(nr - 1,c)) out_sum += fy(nr,c).f[0] * dx;
            }
            volume_out += out_sum * dt * wout;
        }
        //3. every cell from the fluxes of its four faces (no atomics) and the bed slope inside it
        double kx = dt / dx, ky = dt / dy;
        ForActive([&](int r, int c)
        {
            size_t k = Id(r,c);
            if(!active[k]) return;
            const FaceFlux & W = fx(r,c), & E = fx(r,c + 1), & S = fy(r,c), & N = fy(r + 1,c);
            // x faces: f = mass, x momentum (normal), y momentum (transverse); y faces: mass, y momentum, x momentum
            double dH = -kx * (E.f[0] - W.f[0]) - ky * (N.f[0] - S.f[0]);
            double dHU = -kx * ((E.f[1] + E.pa) - (W.f[1] + W.pb)) - ky * (N.f[2] - S.f[2]);
            double dHV = -kx * (E.f[2] - W.f[2]) - ky * ((N.f[1] + N.pa) - (S.f[1] + S.pb));
            double dHS = -kx * (E.f[3] - W.f[3]) - ky * (N.f[3] - S.f[3]);
            double dHR = -kx * (E.f[4] - W.f[4]) - ky * (N.f[4] - S.f[4]);
            if(H[k] > p.h_dry)
            {
                // the bed between the faces of the cell: -g h_mean (b_hi - b_lo); well-balanced with the pressure of
                // the faces, and the whole slope with a continuous bed
                const Face & lx = rec_lo_x[k], & hx = rec_hi_x[k], & ly = rec_lo_y[k], & hy = rec_hi_y[k];
                dHU += -0.5 * MP_G * (lx.h + hx.h) * (hx.z - lx.z) * kx;
                dHV += -0.5 * MP_G * (ly.h + hy.h) * (hy.z - ly.z) * ky;
            }
            double hn = H[k] + dH;
            if(MU) (*MUo)[k] = std::clamp((*MU)[k] - kx * (E.m - W.m) - ky * (N.m - S.m),mu_lo * std::max(0.0,hn),mu_hi * std::max(0.0,hn));
            if(hn <= p.h_dry)
            {
                // a cell that runs dry keeps its tiny remainder of mass, without momentum
                Ho[k] = std::max(0.0,hn); HUo[k] = HVo[k] = 0.0;
                HSo[k] = std::clamp(HS[k] + dHS,0.0,Ho[k] * p.alpha_max);
                HRo[k] = std::clamp(HR[k] + dHR,0.0,Ho[k]);
                return;
            }
            Ho[k] = hn;
            HUo[k] = HU[k] + dHU;
            HVo[k] = HV[k] + dHV;
            HSo[k] = std::clamp(HS[k] + dHS,0.0,hn * p.alpha_max);
            HRo[k] = std::clamp(HR[k] + dHR,0.0,hn);
        });
    }

    // the sources of a step: inflows, entrainment, the pore pressure and the friction (implicit)
    std::vector<double> bed_drop;
    void Sources(double dt)
    {
        if(p.entrainment > 0.0 && bed_drop.size() != h.size()) bed_drop.assign(h.size(),0.0);
        //inflows
        for(const MPInflow & in : inflows)
        {
            if(in.r < 0 || in.c < 0 || in.r >= nr || in.c >= nc) continue;
            size_t i = Id(in.r,in.c);
            double dv = in.QAt(time) * dt;
            if(dv <= 0.0) continue;
            double dh = dv / (dx * dy);
            h[i] += dh;
            hs[i] += dh * std::clamp(in.alpha,0.0,p.alpha_max);
            hr[i] += dh * Hydrostatic(in.alpha);
            if(!hmu.empty()) hmu[i] += dh * p.mu_s;
            volume_in += dv;
            solids_in += dv * in.alpha;
        }
        std::vector<double> vin_t(tile_list.size(),0.0), sin_t(tile_list.size(),0.0);
        #pragma omp parallel for schedule(monotonic:dynamic,2)
        for(int kt = 0; kt < (int)(tile_list.size()); kt++)
        {
            int t = tile_list[(size_t)(kt)];
            int tr0 = (t / ntc) * TILE, tc0 = (t % ntc) * TILE;
            int tr1 = std::min(nr,tr0 + TILE), tc1 = std::min(nc,tc0 + TILE);
            for(int r = tr0; r < tr1; r++) for(int c = tc0; c < tc1; c++)
            {
                size_t i = Id(r,c);
                if(!active[i] || h[i] <= p.h_dry) { if(active[i]) { hu[i] = hv[i] = 0.0; } continue; }
                double hc = h[i];
                double u = hu[i] / hc, v = hv[i] / hc;
                double speed = std::sqrt(u * u + v * v);
                double alpha = std::clamp(hs[i] / hc,0.0,p.alpha_max);
                double rr = std::clamp(hr[i] / hc,0.0,1.0);
                //the bed slope (central differences, the edges one-sided)
                auto zat = [&](int rr_, int cc_) { rr_ = std::clamp(rr_,0,nr - 1); cc_ = std::clamp(cc_,0,nc - 1); size_t k = Id(rr_,cc_); return active[k]? z[k] : z[i]; };
                double gx = (zat(r,c + 1) - zat(r,c - 1)) / (2.0 * dx), gy = (zat(r + 1,c) - zat(r - 1,c)) / (2.0 * dy);
                double cosb = 1.0 / std::sqrt(1.0 + gx * gx + gy * gy);

                //entrainment: the bed grows the flow, the new material starts at rest (the momentum is shared)
                if(p.entrainment > 0.0 && erodible[i] > 0.0 && alpha > 0.0 && speed > p.entrain_min_speed)
                {
                    double dz = std::min(erodible[i],p.entrainment * hc * speed * dt);
                    erodible[i] -= dz;
                    bed_drop[i] = dz;      // (the bed is lowered after the loop: the slopes of the neighbours read it)
                    eroded[i] += dz;
                    h[i] += dz;
                    hs[i] += dz * p.bed_alpha;
                    hr[i] += dz * std::clamp(p.bed_r * Hydrostatic(p.bed_alpha),0.0,1.0);
                    if(!hmu.empty()) hmu[i] += dz * p.mu_s;
                    vin_t[(size_t)(kt)] += dz * dx * dy;
                    sin_t[(size_t)(kt)] += dz * p.bed_alpha * dx * dy;
                    hc = h[i];
                    u = hu[i] / hc; v = hv[i] / hc;
                    speed = std::sqrt(u * u + v * v);
                    alpha = std::clamp(hs[i] / hc,0.0,p.alpha_max);
                    rr = std::clamp(hr[i] / hc,0.0,1.0);
                }

                //pore pressure: dilatancy (shearing loose material contracts: r up), then the relaxation to hydrostatic
                double r_h = alpha > 0.0? Hydrostatic(alpha) : 1.0;
                if(p.dilatancy > 0.0 && alpha > 0.0)
                {
                    double shear = 2.5 * speed / hc;
                    rr += dt * p.dilatancy * (p.alpha_crit - alpha) * shear;
                }
                double Tp = hc * hc / std::max(1e-12,p.pore_diffusivity);
                rr = r_h + (rr - r_h) * std::exp(-dt / Tp);
                rr = std::clamp(rr,0.0,1.0);
                hr[i] = rr * hc;

                if(speed <= 0.0) { hu[i] = hv[i] = 0.0; continue; }
                //the water: Manning, weighted with the fluid fraction, implicit
                double wf = 1.0 - alpha;
                double kf = wf * MP_G * p.manning * p.manning * speed / std::pow(hc,4.0 / 3.0);
                if(p.voellmy_xi > 0.0) kf += MP_G * speed / (p.voellmy_xi * hc);
                double s1 = speed / (1.0 + dt * kf);
                //the solids: Coulomb mu(I) on the effective stress, plus cohesion: stop or slow down
                double rho = alpha * p.rho_s + (1.0 - alpha) * p.rho_f;
                double sigma_eff = std::max(0.0,(1.0 - rr) * rho * MP_G * hc * cosb);     // Pa
                double mus = MuAt(h,hmu,i), mu = mus;
                if(p.use_mu_I && sigma_eff > 0.0 && alpha > 0.0)
                {
                    double I = 2.5 * s1 / hc * p.grain_size / std::sqrt(sigma_eff / p.rho_s);
                    mu = mus + (p.mu_2 - p.mu_s) / (p.I0 / std::max(I,1e-12) + 1.0);
                }
                double decel = (alpha > 0.0? mu * sigma_eff : 0.0) / (rho * hc) + (alpha > 0.0? p.cohesion / (rho * hc) : 0.0);
                double s2 = s1 - decel * dt;
                double f = s2 <= 0.0? 0.0 : s2 / speed;
                hu[i] *= f;
                hv[i] *= f;
            }
        }
        for(size_t k = 0; k < vin_t.size(); k++) { volume_in += vin_t[k]; solids_in += sin_t[k]; }
        if(p.entrainment > 0.0)
        {
            ForActive([&](int r, int c) { size_t i = Id(r,c); if(bed_drop[i] > 0.0) { z[i] -= bed_drop[i]; bed_drop[i] = 0.0; } });
        }
    }

    // the non-hydrostatic part of a step (after the hydrostatic fluxes): the relaxed system
    //   d(hw)/dt = q,   d(hq)/dt = -c^2 (h div u + 2 (w - w_b)),   d(hu)/dt = -d(h q / 2)/dx - q dz/dx
    // (w: the mean vertical velocity, w_b = u . grad z the one at the bed, q the non-hydrostatic pressure at the bed)
    // in sub-steps of the speed c, only in the wet cells that do not break; w and q move with the flow (upwind)
    void Dispersive(double dt)
    {
        size_t n = h.size();
        if(eta_prev.size() != n) { eta_prev.resize(n); for(size_t i = 0; i < n; i++) eta_prev[i] = z[i] + h[i]; }
        //which cells take part: wet, deep enough, not breaking
        std::vector<uint8_t> & band = nh_band_;
        band.assign(n,0);
        double hmax = 0.0;
        std::vector<double> hm_t(tile_list.size(),0.0);
        #pragma omp parallel for schedule(monotonic:dynamic,2)
        for(int kt = 0; kt < (int)(tile_list.size()); kt++)
        {
            int t = tile_list[(size_t)(kt)];
            int r0 = (t / ntc) * TILE, c0 = (t % ntc) * TILE;
            for(int r = r0; r < std::min(nr,r0 + TILE); r++) for(int c = c0; c < std::min(nc,c0 + TILE); c++)
            {
                size_t i = Id(r,c);
                if(!active[i]) continue;
                double eta = z[i] + h[i];
                double rise = (eta - eta_prev[i]) / dt;
                eta_prev[i] = eta;
                double cs = std::sqrt(MP_G * std::max(h[i],1e-6));
                if(!breaking[i] && rise > p.breaking_start * cs) breaking[i] = 1;
                else if(breaking[i] && rise < p.breaking_stop * cs) breaking[i] = 0;
                bool solids = h[i] > p.h_dry && hs[i] > 0.01 * h[i];
                if(h[i] > p.nh_min_depth && !breaking[i] && !solids) { band[i] = 1; hm_t[(size_t)(kt)] = std::max(hm_t[(size_t)(kt)],h[i]); }
                else { hw[i] = 0.0; hq[i] = 0.0; }
            }
        }
        for(double x : hm_t) hmax = std::max(hmax,x);
        if(hmax <= 0.0) return;
        double cr = p.nh_alpha * std::sqrt(MP_G * hmax);
        int m = std::max(1,(int)(std::ceil(dt * cr * (1.0 / dx + 1.0 / dy) / 0.5)));
        double ds = dt / m, c2 = cr * cr;
        std::vector<double> & qn = nh_q_;
        qn.assign(n,0.0);
        auto in = [&](int r, int c) { return r >= 0 && c >= 0 && r < nr && c < nc && band[Id(r,c)]; };
        for(int sub = 0; sub < m; sub++)
        {
            // the pressure first, from the velocities and w of now
            ForActive([&](int r, int c)
            {
                size_t i = Id(r,c);
                if(!band[i]) return;
                double hc = h[i], u = hu[i] / hc, v = hv[i] / hc, w = hw[i] / hc;
                // a wall or the edge of the grid mirrors the normal velocity; a shallow or dry neighbour gives its own
                auto U = [&](int rr, int cc, bool x)
                {
                    bool inside = rr >= 0 && cc >= 0 && rr < nr && cc < nc && active[Id(rr,cc)];
                    bool normal = x? (rr == r) : (cc == c);
                    if(!inside) return normal? -(x? u : v) : (x? u : v);
                    size_t k = Id(rr,cc);
                    return h[k] > p.h_dry? (x? hu[k] : hv[k]) / h[k] : 0.0;
                };
                double div = (U(r,c + 1,true) - U(r,c - 1,true)) / (2.0 * dx) + (U(r + 1,c,false) - U(r - 1,c,false)) / (2.0 * dy);
                auto Z = [&](int rr, int cc) { return (rr >= 0 && cc >= 0 && rr < nr && cc < nc && active[Id(rr,cc)])? z[Id(rr,cc)] : z[i]; };
                double wb = u * (Z(r,c + 1) - Z(r,c - 1)) / (2.0 * dx) + v * (Z(r + 1,c) - Z(r - 1,c)) / (2.0 * dy);
                // implicit in w and q, the local oscillation of frequency c sqrt(2) / h, fast in shallow cells:
                // q' = q - ds c^2 (div + 2 (w' - w_b) / h) with w' = w + ds q' / h
                double q = hq[i] / hc;
                double k2 = 2.0 * ds * c2 / hc;
                q = (q - ds * c2 * div - k2 * (w - wb)) / (1.0 + k2 * ds / hc);
                qn[i] = q;
            });
            // then w and the velocities from the new pressure
            ForActive([&](int r, int c)
            {
                size_t i = Id(r,c);
                if(!band[i]) return;
                double hc = h[i], q = qn[i];
                hq[i] = q * hc;
                hw[i] += ds * q;
                // the pressure of a neighbour: a wall or the edge mirrors it, a cell out of the band (swash, dry) has none
                auto P = [&](int rr, int cc)
                {
                    bool inside = rr >= 0 && cc >= 0 && rr < nr && cc < nc && active[Id(rr,cc)];
                    if(!inside) return 0.5 * hc * q;
                    return in(rr,cc)? 0.5 * h[Id(rr,cc)] * qn[Id(rr,cc)] : 0.0;
                };
                auto Z = [&](int rr, int cc) { return (rr >= 0 && cc >= 0 && rr < nr && cc < nc && active[Id(rr,cc)])? z[Id(rr,cc)] : z[i]; };
                double fx = (P(r,c + 1) - P(r,c - 1)) / (2.0 * dx) + q * (Z(r,c + 1) - Z(r,c - 1)) / (2.0 * dx);
                double fy = (P(r + 1,c) - P(r - 1,c)) / (2.0 * dy) + q * (Z(r + 1,c) - Z(r - 1,c)) / (2.0 * dy);
                hu[i] -= ds * fx;
                hv[i] -= ds * fy;
            });
        }
        // w and q move with the flow: first-order upwind, slow next to the waves
        std::vector<double> & wn = nh_w_;
        wn.assign(n,0.0);
        std::vector<double> & qq = qn;
        ForActive([&](int r, int c)
        {
            size_t i = Id(r,c);
            if(!band[i]) return;
            double hc = h[i], u = hu[i] / hc, v = hv[i] / hc;
            auto adv = [&](const std::vector<double> & F) -> double
            {
                double f = F[i] / hc, gx = 0, gy = 0;
                int cu = u > 0? c - 1 : c + 1, ru = v > 0? r - 1 : r + 1;
                if(in(r,cu)) gx = (f - F[Id(r,cu)] / h[Id(r,cu)]) / dx * (u > 0? 1.0 : -1.0);
                if(in(ru,c)) gy = (f - F[Id(ru,c)] / h[Id(ru,c)]) / dy * (v > 0? 1.0 : -1.0);
                return f - dt * (u * gx + v * gy);
            };
            wn[i] = adv(hw) * hc;
            qq[i] = adv(hq) * hc;
        });
        ForActive([&](int r, int c) { size_t i = Id(r,c); if(band[i]) { hw[i] = wn[i]; hq[i] = qq[i]; } });
    }
    std::vector<uint8_t> nh_band_;
    std::vector<double> nh_q_, nh_w_;

    // the relaxation zones of the wave makers: the state is pulled to the incoming waves on the still-water level,
    // most strongly at the edge (what comes back is absorbed)
    void WaveMakers(double dt)
    {
        for(const MPWaveMaker & wm : wavemakers)
        {
            double level = wm.LevelAt(time + dt,still_level);
            double tp = 1e9;
            for(const auto & cmp : wm.waves) tp = std::min(tp,cmp.period);
            double ramp = wm.ramp > 0.0? wm.ramp : (tp < 1e8? 2.0 * tp : 0.0);
            double grow = ramp > 0.0? std::min(1.0,(time + dt) / ramp) : 1.0;
            bool alongx = wm.edge < 2;
            double dl = alongx? dx : dy;
            int nw = std::max(1,(int)(std::ceil(wm.width / dl)));
            int nlines = alongx? nr : nc;
            #pragma omp parallel for
            for(int line = 0; line < nlines; line++)
            {
                for(int k = 0; k < nw; k++)
                {
                    int r = alongx? line : (wm.edge == 2? k : nr - 1 - k);
                    int c = alongx? (wm.edge == 0? k : nc - 1 - k) : line;
                    if(r < 0 || c < 0 || r >= nr || c >= nc) continue;
                    size_t i = Id(r,c);
                    if(!active[i]) continue;
                    double depth = level - z[i];
                    if(depth <= p.h_dry) continue;
                    // the inward distance from the edge, and the position along it
                    double xin = (k + 0.5) * dl, xs = (line + 0.5) * (alongx? dy : dx);
                    double eta = 0.0, un = 0.0, ut = 0.0;
                    for(const auto & cmp : wm.waves)
                    {
                        double kk = MPWaveNumber(cmp.period,depth), om = 2.0 * M_PI / cmp.period;
                        double th = cmp.direction_deg * M_PI / 180.0;
                        double ph = kk * (xin * std::cos(th) + xs * std::sin(th)) - om * (time + dt) + cmp.phase;
                        double e = grow * cmp.amplitude * std::cos(ph);
                        double sp = om / (kk * depth) * e;     // the depth-mean velocity of a linear wave
                        eta += e; un += sp * std::cos(th); ut += sp * std::sin(th);
                    }
                    double ht = std::max(0.0,depth + eta);
                    // the inward direction of the edge in x and y
                    double ux, uy;
                    if(alongx) { double sgn = wm.edge == 0? 1.0 : -1.0; ux = sgn * un; uy = ut; }
                    else { double sgn = wm.edge == 2? 1.0 : -1.0; uy = sgn * un; ux = ut; }
                    double wgt = std::pow(1.0 - xin / (nw * dl),2.0);
                    double hn = h[i] + wgt * (ht - h[i]);
                    hu[i] += wgt * (ht * ux - hu[i]);
                    hv[i] += wgt * (ht * uy - hv[i]);
                    hs[i] *= h[i] > 0? hn / h[i] : 0.0;
                    if(!hmu.empty()) hmu[i] *= h[i] > 0? hn / h[i] : 0.0;
                    hr[i] += wgt * (ht - hr[i]);
                    hw[i] *= 1.0 - wgt; hq[i] *= 1.0 - wgt;
                    #pragma omp atomic
                    volume_in += (hn - h[i]) * dx * dy;
                    h[i] = hn;
                }
            }
        }
    }

    // the maxima and the arrival
    void Record()
    {
        ForActive([&](int r, int c)
        {
            size_t k = Id(r,c);
            if(!active[k]) return;
            double hc = h[k];
            if(hc > h_max[k]) h_max[k] = hc;
            if(hc > 0.01)
            {
                double s = std::sqrt(hu[k] * hu[k] + hv[k] * hv[k]) / hc;
                if(s > v_max[k]) v_max[k] = s;
                if(t_arrival[k] < 0.0) t_arrival[k] = time;
            }
        });
    }
};

}

#endif // MPSOLVER_H
