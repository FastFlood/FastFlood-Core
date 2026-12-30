#ifndef MPSOLVER_H
#define MPSOLVER_H

/**
 * The dynamic multiphase flow solver: water, debris flows, mudflows and landslide runout in one depth-averaged model, in
 * the way of the two-phase model of Pudasaini (2012): water and grains with their own velocity, and a drag between them.
 * Without grains it is a solver of the shallow water equations.
 *
 * Per cell:
 *   h        the flow depth (m), water and solids together
 *   hu, hv   h times the velocity of the mixture (m2/s), which is the mean of the two phases by mass
 *   hdu, hdv h times the velocity of the solids minus that of the water (m2/s)
 *   hs       the solid volume per unit area (m): the solid fraction is a = hs / h
 *   hr       h times the basal pore pressure ratio r = p_b / (rho g h cos): 0 dry and fully grain-supported, rho_f / rho
 *            hydrostatic (saturated, at rest), 1 liquefied (no effective stress)
 *   z        the bed elevation (m), lowered by entrainment
 *
 * The two momentum equations are solved as one for the mixture and one for the difference between the phases. That is the
 * same system, but the drag drops out of the first equation: the mixture has the waves of shallow water at any drag, and
 * its momentum is kept exactly.
 *   - fluxes of the mixture: HLLC with the hydrostatic reconstruction of Audusse et al. (2004), second order (MUSCL and
 *     two-stage Runge-Kutta): a lake at rest stays at rest, depths stay >= 0. The momentum is counted by mass, so it is
 *     kept where heavy debris meets water. The solids and the pore pressure go with the contact wave
 *   - wave speeds from the pressure of the mixture, c^2 = g h K cos^4 (Einfeldt's bounds). K is the pressure sideways over
 *     the weight: 1 for water, r + (1 - r)(1 - sin(friction angle)) for grains (Jaky 1944). The cosines hold for depth and
 *     momentum along the horizontal (Hergarten and Robl 2015)
 *   - the solids move through the water with the difference in velocity: a flux of equal and opposite mass
 *   - friction and drag, solved together and implicitly: Manning on the water, Coulomb friction mu(I) on the effective
 *     stress of the solids plus a cohesion, and the drag between them. When the friction can stop the solids within the step they
 *     stop: no jitter, no creep, no dependence on the time step
 *   - interfaces between cells at rest whose driving force is below their friction carry no flux: a pile at its angle of
 *     repose stays as it is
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
#include "mpgrains.h"
#include <array>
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
    double rho_f = 1000.0;          // kg/m3, of the water (below 100 a gas: a dry flow)
    // the solids: density, sizes and the share of fines. From them follow viscosity, yield stress, the drag between the phases, the
    // rough drag and how fast excess pore pressure leaks away (mpgrains.h), unless they are given
    MPGrains grains;
    MPMixtureGiven given;
    // granular friction: mu(I) = mu_s + (mu_2 - mu_s) / (I0 / I + 1); mu_s = tan(basal friction angle)
    double mu_s = 0.55;             // tan(28.8 degrees)
    double mu_2 = 0.75;
    double I0 = 0.3;
    double cohesion = 0.0;          // Pa, on top of the yield stress of the fines
    bool use_mu_I = true;           // false: Coulomb with mu_s only
    // the water: Manning's n (s/m^(1/3)), weighted with the fluid fraction
    double manning = 0.03;
    // drag on the solids with the square of their speed: over a bed as rough as the grains, and one as of Voellmy (m/s2; 0: off)
    bool grain_drag = true;
    double voellmy_xi = 0.0;
    // the viscous stresses along the flow (Pudasaini 2012), with this factor on the part of the gradient of the solids
    bool viscous = true;
    double viscous_enhanced = 1.0;
    // material that is not broken up yet (Pudasaini and Mergili 2024): its strength takes away from the push sideways. 1: broken, it
    // spreads freely; 0: it slides as a block. It breaks where the ground bends it upwards with more than its strength (Pa; 0: never)
    double broken = 1.0;
    double rock_strength = 0.0;
    double dilatancy = 0.0;         // 0: off; with it, loose material (a < a_crit) that shears raises the pore pressure
    double alpha_crit = 0.56;       // critical-state solid fraction
    double alpha_max = 0.65;        // the highest solid fraction of a flow
    double alpha_contact = 0.4;     // from this solid fraction the grains rest on each other
    // erosion: the stress of the flow above the strength of the bed, over the momentum that the soil has to get (Iverson 2012,
    // Pudasaini and Fischer 2020), times this share (0: off, 1: all of it). A fast flow has less time to erode, so it does not run away
    double erosion = 0.0;
    double erosion_depth = 1e-4;    // m per Pa: how deep a stress above the strength of the bed reaches (0.1 m per kPa: Illgraben)
    // or a growth of E * h * |u| (1/m; McDougall and Hungr 2005; 0: off), which grows without end on a deep bed
    double entrainment = 0.0;
    double entrain_min_speed = 0.5; // m/s: below this nothing is entrained
    double bed_alpha = 0.6;         // solid fraction of entrained material
    double bed_r = 1.0;             // its pore pressure ratio relative to hydrostatic (1: saturated at hydrostatic)
    // the grains hold each other: at rest the pressure sideways is 1 - sin(friction angle) of the weight (Jaky 1944), on
    // the part of the weight that the pore pressure does not carry. false: as in a fluid
    bool earth_pressure = true;
    // water and solids with their own velocity, with a drag between them from the grain size (times this factor). false:
    // one velocity, as also when the pore fluid is a gas
    bool two_phase = true;
    double drag = 1.0;
    bool virtual_mass = false;      // the water that has to speed up with the solids (Pudasaini 2012); it changes little
    // numerics
    double cfl = 0.45;
    double dt_max = 1.0;
    double h_dry = 1e-5;            // m: below this a cell is dry
    bool second_order = true;
    // the edges of the grid: true lets flow out (transmissive), false is a wall
    bool open_boundaries = true;
    // an open edge in the sea keeps the sea at still_level: the crest of a wave that leaves flows out, and its trough
    // flows back in (else water only leaves, and the sea sinks behind every wave).
    bool open_sea = false;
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

// the properties of the solids that can differ from place to place. They move with the solids
enum MPProperty { MP_MU, MP_COHESION, MP_SIZE, MP_FINES, MP_DENSITY, MP_BROKEN, MP_PROPERTIES };

// what moves, per cell (row-major, index r * nc + c)
struct MPFields
{
    std::vector<double> h, hu, hv, hs, hr;
    std::vector<double> hdu, hdv;    // empty until there are solids in water
    // the properties times hs, where they differ from place to place (else empty: the value of MPParams everywhere). The solids carry
    // them along from the cell they come from (SetProperty)
    std::array<std::vector<double>,MP_PROPERTIES> carried;
    void CopyCell(const MPFields & o, size_t i)
    {
        h[i] = o.h[i]; hu[i] = o.hu[i]; hv[i] = o.hv[i]; hs[i] = o.hs[i]; hr[i] = o.hr[i];
        if(!hdu.empty()) { hdu[i] = o.hdu[i]; hdv[i] = o.hdv[i]; }
        for(int k = 0; k < MP_PROPERTIES; k++) if(!carried[k].empty()) carried[k][i] = o.carried[k][i];
    }
    bool SameSizes(const MPFields & o) const
    {
        for(int k = 0; k < MP_PROPERTIES; k++) if(carried[k].size() != o.carried[k].size()) return false;
        return h.size() == o.h.size() && hdu.size() == o.hdu.size();
    }
};

// the state and the solver
class MPSolver : public MPFields
{
public:
    int nr = 0, nc = 0;
    double dx = 1.0, dy = 1.0;
    MPParams p;

    std::vector<double> z;           // the bed (row-major, index r * nc + c)
    std::vector<double> rough;       // Manning's n per cell (empty: p.manning everywhere)
    std::vector<uint8_t> active;     // 0: outside the model (a wall)
    std::vector<double> erodible;    // m of bed that can be entrained
    std::vector<MPInflow> inflows;
    std::vector<MPWaveMaker> wavemakers;
    std::vector<double> hw, hq;      // dispersive waves: depth times the mean vertical velocity and the pressure at the bed
    std::vector<uint8_t> breaking;
    std::vector<double> eta_prev;
    double still_level = 0.0;        // the still-water level of the wave makers before their series
    std::array<double,MP_PROPERTIES> lowest{}, highest{};     // of the properties that differ

    // results
    std::vector<double> h_max, v_max, eroded, t_arrival;
    std::vector<double> a_peak;      // the solid fraction at the moment of the largest depth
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
        for(std::vector<double> & v : carried) v.clear();
        hdu.clear(); hdv.clear(); rough.clear();
        h_max.assign(n,0.0); v_max.assign(n,0.0); eroded.assign(n,0.0); t_arrival.assign(n,-1.0); a_peak.assign(n,0.0);
        time = 0.0; steps = 0;
        volume_in = solids_in = volume_out = solids_out = 0.0;
        tiles_dirty = true;
        stage_dirty = true;
        tile_on.clear();
    }
    size_t Id(int r, int c) const { return (size_t)(r) * nc + c; }

    // the value of MPParams for a property
    double Uniform(int k) const
    {
        const double v[MP_PROPERTIES] = {p.mu_s,p.cohesion,p.grains.size,p.grains.fines,p.grains.density,p.broken};
        return v[k];
    }
    // a property of the solids of a cell (after SetMaterial): MP_MU is the tangent of the basal friction angle
    void SetProperty(int k, int r, int c, double value)
    {
        std::vector<double> & v = carried[k];
        if(v.size() != h.size())
        {
            lowest[k] = highest[k] = Uniform(k);
            v.resize(h.size());
            for(size_t i = 0; i < h.size(); i++) v[i] = hs[i] * lowest[k];
        }
        const size_t i = Id(r,c);
        v[i] = hs[i] * value;
        lowest[k] = std::min(lowest[k],value); highest[k] = std::max(highest[k],value);
        stage_dirty = true;
    }
    double PropertyAt(int k, const MPFields & U, size_t i) const
    {
        const std::vector<double> & v = U.carried[k];
        return v.empty() || U.hs[i] <= 1e-12? Uniform(k) : std::clamp(v[i] / U.hs[i],lowest[k],highest[k]);
    }
    MPGrains GrainsAt(const MPFields & U, size_t i) const
    {
        return {PropertyAt(MP_SIZE,U,i),PropertyAt(MP_FINES,U,i),p.grains.fine_size,PropertyAt(MP_DENSITY,U,i)};
    }
    // the mixture of a cell at a solid fraction
    MPMixture MixtureAt(const MPFields & U, size_t i, double a) const
    {
        const bool same = U.carried[MP_SIZE].empty() && U.carried[MP_FINES].empty() && U.carried[MP_DENSITY].empty();
        return same? table_.At(a) : MPMixtureOf(GrainsAt(U,i),a,p.rho_f,p.given);
    }
    // the density of the solids over that of the water
    double SolidDensityAt(const MPFields & U, size_t i) const { return PropertyAt(MP_DENSITY,U,i) / p.rho_f; }
    // the density of the mixture over that of the water, for a solid fraction and the density of the solids over that of the water
    static double Density(double a, double s) { return a <= 0.0? 1.0 : 1.0 + (s - 1.0) * a; }
    double DensityAt(const MPFields & U, size_t i) const { return U.hs[i] > 0.0 && U.h[i] > 0.0? Density(std::clamp(U.hs[i] / U.h[i],0.0,1.0),SolidDensityAt(U,i)) : 1.0; }
    // the sine of an angle from its tangent
    static double SinOf(double t) { return t / std::sqrt(1.0 + t * t); }
    // the pressure sideways over the weight, for a solid fraction, a pore pressure ratio, a friction, the share of the grains that rest
    // on each other and how far the material is broken up
    double PressureRatio(double a, double r, double mu, double contact, double broken) const
    {
        return a <= 0.0? 1.0 : broken * (p.earth_pressure? 1.0 - (1.0 - r) * contact * SinOf(mu) : 1.0);
    }
    // depth and momentum are along the horizontal, so on a slope the bed pulls with g cos^2 and the depth pushes with
    // g cos^4 (Hergarten and Robl 2015). Water, whose surface is level, keeps g for both, and it goes over into the
    // other with the solid fraction, up to where the grains rest on each other
    double SlopeFactor(double a, double cosn) const { return 1.0 - std::min(1.0,a / p.alpha_contact) * (1.0 - cosn); }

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
        for(int k = 0; k < MP_PROPERTIES; k++) if(!carried[k].empty()) carried[k][i] = hs[i] * Uniform(k);
        if(!hdu.empty()) hdu[i] = hdv[i] = 0.0;
        hu[i] = hv[i] = 0.0;
        tiles_dirty = true;
        stage_dirty = true;
    }

    // the pore pressure ratio of the water with its fines at rest in the material of MPParams, at a solid fraction
    double Hydrostatic(double a) const { return MPHydrostatic(a,p.grains.density / p.rho_f,p.rho_f < 100.0? 0.0 : p.grains.fines); }
    double Volume() const { double s = 0; for(size_t i = 0; i < h.size(); i++) s += h[i]; return s * dx * dy; }
    double Solids() const { double s = 0; for(size_t i = 0; i < hs.size(); i++) s += hs[i]; return s * dx * dy; }

    // the largest stable time step
    double StableDt()
    {
        UpdateTiles();
        std::vector<double> rates(tile_list.size(),0.0);
        std::vector<uint8_t> with_solids(tile_list.size(),0);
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
                double u = std::fabs(hu[i]) / h[i], v = std::fabs(hv[i]) / h[i];
                if(hs[i] > 0.0) with_solids[(size_t)(k)] = 1;
                if(!hdu.empty()) { u += std::fabs(hdu[i]) / h[i]; v += std::fabs(hdv[i]) / h[i]; }
                rate = std::max(rate,(u + cw) / dx + (v + cw) / dy);
            }
            rates[(size_t)(k)] = rate;
        }
        double rate = 0.0;
        for(double x : rates) rate = std::max(rate,x);
        solids_ = std::find(with_solids.begin(),with_solids.end(),1) != with_solids.end();
        for(const MPInflow & in : inflows) solids_ = solids_ || in.alpha > 0.0;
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
        if(solids_) table_ = MPMixtureTable(p.grains,p.rho_f,p.given);
        RestFaces();
        if(solids_) Slopes();
        if(solids_ && p.two_phase && p.rho_f > 100.0 && hdu.empty()) { hdu.assign(h.size(),0.0); hdv.assign(h.size(),0.0); }
        // the stage copies hold the state everywhere: outside the active tiles it does not change
        if(stage_dirty || !stage1_.SameSizes(*this)) { stage_dirty = false; stage1_ = stage2_ = *this; }
        if(!p.second_order)
        {
            Advance(dt,*this,stage1_,1.0);
            ForActive([&](int r, int c) { CopyCell(stage1_,Id(r,c)); });
        }else
        {
            //two-stage Runge-Kutta (Heun, strong stability preserving): U1 = U + dt L(U); U = (U + U1 + dt L(U1)) / 2
            Advance(dt,*this,stage1_,0.5);
            Advance(dt,stage1_,stage2_,0.5);
            const MPFields & U = stage2_;
            ForActive([&](int r, int c)
            {
                size_t k = Id(r,c);
                const double d0 = solids_? DensityAt(*this,k) : 1.0, d2 = solids_? DensityAt(U,k) : 1.0;     // the mean of the momentum, not of the velocity
                h[k] = 0.5 * (h[k] + U.h[k]); hs[k] = 0.5 * (hs[k] + U.hs[k]); hr[k] = 0.5 * (hr[k] + U.hr[k]);
                const double half = solids_? 0.5 / DensityAt(*this,k) : 0.5;
                hu[k] = half * (d0 * hu[k] + d2 * U.hu[k]); hv[k] = half * (d0 * hv[k] + d2 * U.hv[k]);
                if(!hdu.empty()) { hdu[k] = 0.5 * (hdu[k] + U.hdu[k]); hdv[k] = 0.5 * (hdv[k] + U.hdv[k]); }
                for(int q = 0; q < MP_PROPERTIES; q++) if(!carried[q].empty()) carried[q][k] = 0.5 * (carried[q][k] + U.carried[q][k]);
            });
        }
        if(p.dispersive) Dispersive(dt);
        if(!wavemakers.empty()) WaveMakers(dt);
        if(solids_ && p.viscous) Viscous(dt);
        Sources(dt);
        time += dt;
        last_dt = dt;
        steps++;
        Record();
        {
            // the stage copies of the active tiles to the state at the end of the step, so they are right wherever
            // a later step reads them
            ForActive([&](int r, int c) { size_t k = Id(r,c); stage1_.CopyCell(*this,k); stage2_.CopyCell(*this,k); });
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

    MPFields stage1_, stage2_;       // the stages of a step
    bool solids_ = false;            // solids anywhere in the flow
    MPMixtureTable table_;           // the mixture of the grains of MPParams, per solid fraction
    std::vector<double> cos2_;       // cos^2 of the slope of the bed, where there are solids

    // the slope of the bed below a cell and of the depth on it, from the neighbours on both sides. One outside the model does
    // not count, nor a bank (a dry cell with its bed above the surface of this one): the material leans on it, it does
    // not stand on it
    struct Slope { double zx, zy, hx, hy; };
    Slope SlopeAt(int r, int c, const std::vector<double> & H) const
    {
        const size_t i = Id(r,c);
        auto side = [&](int dr, int dc)
        {
            int a, b;
            if(!Neighbour(r,c,dr,dc,a,b)) return i;
            const size_t k = Id(a,b);
            return H[k] <= p.h_dry && z[k] >= z[i] + H[i]? i : k;
        };
        const size_t e = side(0,1), w = side(0,-1), n = side(1,0), s = side(-1,0);
        const double wx = dx * std::max(1,(e != i) + (w != i)), wy = dy * std::max(1,(n != i) + (s != i));
        return {(z[e] - z[w]) / wx,(z[n] - z[s]) / wy,(H[e] - H[w]) / wx,(H[n] - H[s]) / wy};
    }
    void Slopes()
    {
        if(cos2_.size() != h.size()) cos2_.assign(h.size(),1.0);
        ForActive([&](int r, int c)
        {
            const Slope g = SlopeAt(r,c,h);
            cos2_[Id(r,c)] = 1.0 / (1.0 + g.zx * g.zx + g.zy * g.zy);
        });
    }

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
    void FaceValues(const MPFields & U, int r, int c, int dir, Face & lo, Face & hi) const
    {
        const std::vector<double> & H = U.h, & HU = U.hu, & HV = U.hv, & HS = U.hs, & HR = U.hr;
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
        // a neighbour whose bed is above the surface here (a film of rain on the side of a valley) is not the same water: towards the
        // lower side the surface is then at most as steep as the bed, else the flow would lean on that side and not run on
        if(z[ip] > ec && blo < zc) de = std::min(de,2.0 * (zc - blo));
        if(z[im] > ec && bhi < zc) de = std::max(de,2.0 * (bhi - zc));
        double hl = ec - 0.5 * de - blo, hh = ec + 0.5 * de - bhi;
        // between two banks the floor is flat. With one, the flow is on the other side, and the bank presses on it as far as it is under
        // water, or for a layer on a slope as steep as the other side
        if(hl < 0.0 && hh < 0.0) { hl = hh = hc; lo.z = hi.z = zc; }
        else if(hl < 0.0) { hl = 0.0; hh = 2.0 * hc; lo.z = std::min(blo,ec + std::max(0.0,zc - bhi)); }
        else if(hh < 0.0) { hh = 0.0; hl = 2.0 * hc; hi.z = std::min(bhi,ec + std::max(0.0,zc - blo)); }
        // a thin layer on a crest: the bed falls away from its face, but the layer is not deeper there than twice its mean. Down to a
        // lower neighbour the surface goes along, half of the way to it; else the bed goes up, so a lake at rest stays at rest
        auto thin = [&](double & hf, Face & f, size_t n)
        {
            const double more = hf - 2.0 * hc;
            if(more <= 0.0) return;
            if(f.z < zc) f.z += std::max(0.0,more - 0.5 * std::max(0.0,ec - z[n] - H[n]));
            hf = 2.0 * hc;
        };
        thin(hl,lo,im);
        thin(hh,hi,ip);
        lo.h = hl; hi.h = hh;
        lo.u = uc - 0.5 * du; hi.u = uc + 0.5 * du;
        lo.v = vc - 0.5 * dv; hi.v = vc + 0.5 * dv;
        lo.a = std::clamp(ac - 0.5 * da,0.0,1.0); hi.a = std::clamp(ac + 0.5 * da,0.0,1.0);
        lo.rr = std::clamp(rc - 0.5 * drr,0.0,1.0); hi.rr = std::clamp(rc + 0.5 * drr,0.0,1.0);
    }

    // one side of a face: the velocities along its normal and along itself, b: the factor of g in the pressure
    struct Side { double h, un, ut, a, rr, rho, b, dn, dt, s; };         // s: the density of the solids over that of the water
    enum { F_H, F_MN, F_MT, F_HS, F_HR, F_COUNT };   // depth, momentum (normal, along), solids, pore pressure

    // the HLLC flux of the mixture across a face (L to R); returns the side that the contact wave comes from
    static const Side & HLLC(const Side & L, const Side & R, double hdry, double F[F_COUNT])
    {
        for(int k = 0; k < F_COUNT; k++) F[k] = 0.0;
        if(L.h <= hdry && R.h <= hdry) return L;
        const double hL = L.h, uL = L.un, hR = R.h, uR = R.un;
        const double cL = std::sqrt(MP_G * L.b * std::max(hL,0.0)), cR = std::sqrt(MP_G * R.b * std::max(hR,0.0));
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
            double sq = std::sqrt(hL) + std::sqrt(hR);
            double ur = (std::sqrt(hL) * uL + std::sqrt(hR) * uR) / sq;
            double cr = std::sqrt(MP_G * 0.5 * (L.b * hL + R.b * hR));
            sL = std::min(uL - cL,ur - cr); sR = std::max(uR + cR,ur + cr);
        }
        // a dry side takes the density of the other
        const double dL = hL <= hdry? R.rho : L.rho, dR = hR <= hdry? L.rho : R.rho;
        const double qL = hL * uL, qR = hR * uR, mL = dL * qL, mR = dR * qR;
        const double fL = mL * uL + 0.5 * MP_G * L.b * dL * hL * hL, fR = mR * uR + 0.5 * MP_G * R.b * dR * hR * hR;
        auto hll = [&](double fl, double fr, double jump)
        {
            return sL >= 0.0? fl : sR <= 0.0? fr : (sR * fl - sL * fr + sL * sR * jump) / (sR - sL);
        };
        const double fh = hll(qL,qR,hR - hL);
        double fm = hll(fL,fR,mR - mL);
        //the contact wave: the velocity along the face and what the flow carries come from the upwind side
        const double den = hR * (uR - sR) - hL * (uL - sL);
        const double sm = std::fabs(den) > 1e-12? (sL * hR * (uR - sR) - sR * hL * (uL - sL)) / den : 0.5 * (uL + uR);
        const Side & up = sm >= 0.0? L : R;
        const double mass = fh * (sm >= 0.0? dL : dR);
        // the mass goes with the contact wave too, so its momentum does (an even velocity stays even across a change of density)
        if(dL != dR) fm += sm * (mass - hll(mL,mR,dR * hR - dL * hL));
        F[F_H] = fh; F[F_MN] = fm; F[F_MT] = mass * up.ut; F[F_HS] = fh * up.a; F[F_HR] = fh * up.rr;
        return up;
    }

    // the solids that cross a face through the water, with the difference in velocity (m2/s): the volume of the solids. Water of the
    // same mass goes the other way, so the mass of the mixture stays (hto: the depths of the cells, rate: dt / dx)
    double SlipFlux(const Side & L, const Side & R, double hto_L, double hto_R, double rate) const
    {
        const double w = 0.5 * (L.dn + R.dn);
        const Side & from = w > 0.0? L : R, & to = w > 0.0? R : L;
        if(w == 0.0 || from.a <= 0.0 || L.h <= p.h_dry || R.h <= p.h_dry) return 0.0;
        // each of the four faces of a cell brings at most a quarter of what packs its grains in the step
        const double s = from.s, h_to = w > 0.0? hto_R : hto_L;
        const double room = 0.25 * std::max(0.0,p.alpha_max - to.a) * h_to / (1.0 + p.alpha_max * (s - 1.0)) / rate;
        return std::clamp(std::min(from.h,to.h) * from.a * (1.0 - from.a) / from.rho * w,-room,room);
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
            rest_x[(size_t)(r) * (nc + 1) + c + 1] = c + 1 < nc && active[i] && active[Id(r,c + 1)] && AtRestFace(i,Id(r,c + 1),dx);
            rest_y[(size_t)(r + 1) * nc + c] = r + 1 < nr && active[i] && active[Id(r + 1,c)] && AtRestFace(i,Id(r + 1,c),dy);
            if(c == 0 || !TileOn(r,c - 1)) rest_x[(size_t)(r) * (nc + 1) + c] = c > 0 && active[i] && active[Id(r,c - 1)] && AtRestFace(Id(r,c - 1),i,dx);
            if(r == 0 || !TileOn(r - 1,c)) rest_y[(size_t)(r) * nc + c] = r > 0 && active[i] && active[Id(r - 1,c)] && AtRestFace(Id(r - 1,c),i,dy);
        });
    }

    // a friction-limited face: both cells at rest and the driving force across the face below the resistance of the
    // material (Coulomb on the effective stress plus cohesion): no flux. This keeps deposits at rest exactly at rest.
    bool AtRestFace(size_t a, size_t b, double dist) const
    {
        const std::vector<double> & H = h, & HU = hu, & HV = hv, & HS = hs, & HR = hr;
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
        double alpha = std::clamp(HS[up] / hu_,0.0,1.0);
        double rr = std::clamp(HR[up] / hu_,0.0,1.0);
        if(alpha <= 0.0) return false;
        //driving acceleration: g times the surface slope; resistance: the friction of the grains that rest on each other and the strength
        const MPMixture m = MixtureAt(*this,up,alpha);
        double drive = MP_G * std::fabs(ea - eb) / dist;
        double resist = PropertyAt(MP_MU,*this,up) * (1.0 - rr) * ContactAt(m,0.0) * MP_G + (PropertyAt(MP_COHESION,*this,up) + m.yield) / (DensityAt(*this,up) * p.rho_f * hu_);
        return drive <= resist;
    }

    // per stage: the reconstructed face values of every cell, and the fluxes of every face
    struct FaceFlux { double f[F_COUNT]; double pa, pb; };
    std::vector<Face> rec_lo_x, rec_hi_x, rec_lo_y, rec_hi_y;
    std::vector<FaceFlux> flux_x, flux_y;
    // with two velocities: what the flux carries of their difference, the solids that cross through the water and the
    // difference at the face (normal, along)
    struct FaceSlip { double dn, dt, solids, wn, wt; };
    std::vector<FaceSlip> slip_x, slip_y;
    std::vector<double> theta_;

    // the flux across one face from the face values of the cells on both sides (a cell of an inactive tile is dry:
    // its face values are made here, they are not in the arrays of the step)
    void FaceFluxOf(const MPFields & U, double dt, int dir, int fr, int fc, FaceFlux & out, FaceSlip * sl) const
    {
        const std::vector<double> & H = U.h;
        out = FaceFlux{};
        if(sl) *sl = FaceSlip{};
        int ra = dir == 0? fr : fr - 1, ca = dir == 0? fc - 1 : fc;
        int rb = fr, cb = fc;
        bool ina = ra >= 0 && ca >= 0 && ra < nr && ca < nc && active[Id(ra,ca)];
        bool inb = rb >= 0 && cb >= 0 && rb < nr && cb < nc && active[Id(rb,cb)];
        if(!ina && !inb) return;
        if((!ina || H[Id(ra,ca)] <= p.h_dry) && (!inb || H[Id(rb,cb)] <= p.h_dry)) return;   // dry on both sides
        const std::vector<Face> & HI = dir == 0? rec_hi_x : rec_hi_y;
        const std::vector<Face> & LO = dir == 0? rec_lo_x : rec_lo_y;
        Face fa, fb, tmp;
        if(ina) { if(TileOn(ra,ca)) fa = HI[Id(ra,ca)]; else FaceValues(U,ra,ca,dir,tmp,fa); }
        if(inb) { if(TileOn(rb,cb)) fb = LO[Id(rb,cb)]; else FaceValues(U,rb,cb,dir,fb,tmp); }
        bool open_edge = false;
        if(!ina || !inb)
        {
            bool edge = dir == 0? (fc == 0 || fc == nc) : (fr == 0 || fr == nr);
            open_edge = p.open_boundaries && edge;
            // a wall: the mirror state; an open edge: the same state, but nothing flows in through it, except into a
            // sea below its level, from which nothing flows out
            Face & inside = ina? fa : fb, & outside = ina? fb : fa;
            outside = inside;
            double & un = dir == 0? outside.u : outside.v;
            if(!open_edge) un *= -1.0;
            else
            {
                const bool low_sea = p.open_sea && inside.z < still_level && inside.z + inside.h < still_level;
                const bool outward_positive = ina;
                un = outward_positive != low_sea? std::max(0.0,un) : std::min(0.0,un);
                (dir == 0? inside.u : inside.v) = un;
            }
        }
        // what the solids change: the density over that of the water, the pressure sideways over the weight and the factor of g on
        // a slope (1 for water)
        struct Solids { double rho = 1.0, K = 1.0, push = 1.0, s = 1.0; };
        const size_t ia = ina? Id(ra,ca) : Id(rb,cb), ib = inb? Id(rb,cb) : ia;
        auto solids_of = [&](const Face & f, size_t i) -> Solids
        {
            if(f.a <= 0.0) return {};
            const double s = SolidDensityAt(U,i);
            return {Density(f.a,s),PressureRatio(f.a,f.rr,PropertyAt(MP_MU,U,i),MixtureAt(U,i,f.a).contact,PropertyAt(MP_BROKEN,U,i)),
                    SlopeFactor(std::clamp(U.hs[i] / U.h[i],0.0,1.0),cos2_[i] * cos2_[i]),s};
        };
        const Solids sa = solids_of(fa,ia), sb = solids_of(fb,ib);
        bool rest = ina && inb && (dir == 0? rest_x[(size_t)(fr) * (nc + 1) + fc] != 0 : rest_y[(size_t)(fr) * nc + fc] != 0);
        if(rest)
        {
            // a face held by friction: a wall for both cells, each feels the pressure of its own side
            out.pa = 0.5 * MP_G * sa.push * sa.K * sa.rho * fa.h * fa.h;
            out.pb = 0.5 * MP_G * sb.push * sb.K * sb.rho * fb.h * fb.h;
            return;
        }
        //hydrostatic reconstruction: the bed of the face is the higher of the two
        double zf = std::max(fa.z,fb.z);
        double hA = std::max(0.0,fa.h + fa.z - zf), hB = std::max(0.0,fb.h + fb.z - zf);
        // one factor for the slope at the face; each cell then gets the difference with its own
        const double push = fa.h <= p.h_dry? sb.push : fb.h <= p.h_dry? sa.push : 0.5 * (sa.push + sb.push);
        Side A{hA,fa.u,fa.v,fa.a,fa.rr,sa.rho,push * sa.K,0.0,0.0,sa.s}, B{hB,fb.u,fb.v,fb.a,fb.rr,sb.rho,push * sb.K,0.0,0.0,sb.s};
        if(sl)
        {
            if(U.h[ia] > p.h_dry) { A.dn = U.hdu[ia] / U.h[ia]; A.dt = U.hdv[ia] / U.h[ia]; }
            if(U.h[ib] > p.h_dry) { B.dn = U.hdu[ib] / U.h[ib]; B.dt = U.hdv[ib] / U.h[ib]; }
        }
        if(dir == 1) for(Side * x : {&A,&B}) { std::swap(x->un,x->ut); std::swap(x->dn,x->dt); }
        if(sl && !(ina && inb) && !open_edge) (ina? B : A).dn *= -1.0;       // a wall
        const Side & up = HLLC(A,B,p.h_dry,out.f);
        if(sl) *sl = {out.f[F_H] * up.dn,out.f[F_H] * up.dt,SlipFlux(A,B,fa.h,fb.h,dt / (dir == 0? dx : dy)),0.5 * (A.dn + B.dn),0.5 * (A.dt + B.dt)};
        // the momentum of the faces gets the pressure of the reconstructed depth: the bed source terms
        out.pa = 0.5 * MP_G * sa.K * sa.rho * (sa.push * fa.h * fa.h - push * hA * hA);
        out.pb = 0.5 * MP_G * sb.K * sb.rho * (sb.push * fb.h * fb.h - push * hB * hB);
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

    FaceFlux & FluxAt(int dir, int fr, int fc) { return dir == 0? flux_x[(size_t)(fr) * (nc + 1) + fc] : flux_y[(size_t)(fr) * nc + fc]; }
    FaceSlip & SlipAt(int dir, int fr, int fc) { return dir == 0? slip_x[(size_t)(fr) * (nc + 1) + fc] : slip_y[(size_t)(fr) * nc + fc]; }

    // water and solids apart: no cell gives more of either than it has. With the mean solid fraction of the donor the fluxes of the
    // mixture never do. What differs from that, the slope of the fraction inside the cell and the slip, is scaled down where it would
    void SplitPhases(double dt, const MPFields & U)
    {
        // of a face: the flux of the mixture and of the solids with the mean fraction of the donor, and what differs from it for
        // solids and for water (s: the density of the solids that slip over that of the water)
        struct Parts { double all, base, solids, water, slip, s; };
        auto parts = [&](int dir, int fr, int fc) -> Parts
        {
            const FaceFlux & f = FluxAt(dir,fr,fc);
            const bool from_a = f.f[F_H] >= 0.0;
            const int rd = from_a && dir == 1? fr - 1 : fr, cd = from_a && dir == 0? fc - 1 : fc;
            double base = f.f[F_HS];
            if(rd >= 0 && cd >= 0 && rd < nr && cd < nc) { const size_t k = Id(rd,cd); base = U.h[k] > 0.0? f.f[F_H] * std::min(1.0,U.hs[k] / U.h[k]) : 0.0; }
            const double more = f.f[F_HS] - base, slip = U.hdu.empty()? 0.0 : SlipAt(dir,fr,fc).solids;
            const int rs = slip > 0.0 && dir == 1? fr - 1 : fr, cs = slip > 0.0 && dir == 0? fc - 1 : fc;
            const double s = slip != 0.0 && rs >= 0 && cs >= 0 && rs < nr && cs < nc? SolidDensityAt(U,Id(rs,cs)) : p.grains.density / p.rho_f;
            return {f.f[F_H],base,more + slip,-more - s * slip,slip,s};
        };
        share_.resize(U.h.size());
        ForActive([&](int r, int c)
        {
            const size_t k = Id(r,c);
            share_[k] = 1.0;
            if(!active[k] || U.h[k] <= 0.0) return;
            double solids = U.hs[k], water = U.h[k] - U.hs[k], more_s = 0.0, more_w = 0.0;
            auto leaves = [&](int dir, int fr, int fc, double rate)         // rate: positive for a flux outwards
            {
                const Parts P = parts(dir,fr,fc);
                solids -= std::max(0.0,rate * P.base); water -= std::max(0.0,rate * (P.all - P.base));
                more_s += std::max(0.0,rate * P.solids); more_w += std::max(0.0,rate * P.water);
            };
            leaves(0,r,c,-dt / dx); leaves(0,r,c + 1,dt / dx); leaves(1,r,c,-dt / dy); leaves(1,r + 1,c,dt / dy);
            solids = std::max(0.0,solids); water = std::max(0.0,water);
            if(more_s > solids) share_[k] = solids / more_s;
            if(more_w > water) share_[k] = std::min(share_[k],water / more_w);
        });
        ForActiveFaces([&](int dir, int fr, int fc)
        {
            const Parts P = parts(dir,fr,fc);
            if(P.solids == 0.0 && P.water == 0.0) return;
            FaceFlux & f = FluxAt(dir,fr,fc);
            const int ra = dir == 0? fr : fr - 1, ca = dir == 0? fc - 1 : fc;
            auto share_of = [&](int r, int c) { return r < 0 || c < 0 || r >= nr || c >= nc || !TileOn(r,c)? 1.0 : share_[Id(r,c)]; };
            const double q = std::min(share_of(ra,ca),share_of(fr,fc)), volume = q * P.slip * (1.0 - P.s);
            f.f[F_HS] = P.base + q * P.solids;
            if(P.slip == 0.0) return;
            const double more = P.all != 0.0? volume / P.all : 0.0;         // the pore pressure and the friction go with the volume
            f.f[F_H] += volume; f.f[F_HR] *= 1.0 + more;
            const FaceSlip & g = SlipAt(dir,fr,fc);
            f.f[F_MN] += q * P.slip * P.s * g.wn;
            f.f[F_MT] += q * P.slip * P.s * g.wt;
        });
    }
    std::vector<double> share_;

    // no cell gets faster in a step than what can reach it: the flow around it before the step, with the front of a dam break of its
    // depth (u + 2 c), and the fall along the bed. Only films much thinner than the steps of the terrain ever ask for more
    void HoldSpeed(const MPFields & U, MPFields & out, int r, int c, double dt) const
    {
        const size_t k = Id(r,c);
        const double speed = std::hypot(out.hu[k],out.hv[k]) / out.h[k];
        double fastest = 0.0, steepest = 0.0;
        auto reach = [&](size_t i) { if(U.h[i] > p.h_dry) fastest = std::max(fastest,std::hypot(U.hu[i],U.hv[i]) / U.h[i] + 2.0 * std::sqrt(MP_G * U.h[i])); };
        reach(k);
        if(speed <= fastest) return;
        for(int side = 0; side < 4; side++)
        {
            const int dr = side < 2? 0 : 2 * side - 5, dc = side < 2? 2 * side - 1 : 0;
            int rn, cn;
            if(!Neighbour(r,c,dr,dc,rn,cn)) continue;
            reach(Id(rn,cn));
            steepest = std::max(steepest,std::fabs(z[Id(rn,cn)] - z[k]) / (dr == 0? dx : dy));
        }
        const double most = fastest + dt * MP_G * steepest;
        if(speed > most) { out.hu[k] *= most / speed; out.hv[k] *= most / speed; }
    }

    // U_out = U + dt L(U) with L from the fluxes of U (wout: the share of this stage in the outflow of the step: 1 for
    // a first-order step, 0.5 for each of the two stages of Heun's method, whose results the caller averages). Only
    // the active tiles are computed: outside them nothing changes.
    void Advance(double dt, const MPFields & U, MPFields & out, double wout)
    {
        const std::vector<double> & H = U.h;
        const bool slip = !U.hdu.empty();
        size_t n = H.size();
        if(rec_lo_x.size() != n) { rec_lo_x.resize(n); rec_hi_x.resize(n); rec_lo_y.resize(n); rec_hi_y.resize(n); theta_.assign(n,1.0); }
        flux_x.resize((size_t)(nr) * (nc + 1));
        flux_y.resize((size_t)(nr + 1) * nc);
        if(slip) { slip_x.resize(flux_x.size()); slip_y.resize(flux_y.size()); }
        //1. the face values of every cell, once
        ForActive([&](int r, int c)
        {
            size_t i = Id(r,c);
            if(!active[i]) return;
            FaceValues(U,r,c,0,rec_lo_x[i],rec_hi_x[i]);
            FaceValues(U,r,c,1,rec_lo_y[i],rec_hi_y[i]);
        });
        //2. the fluxes of every face
        auto fx = [&](int fr, int fc) -> FaceFlux & { return flux_x[(size_t)(fr) * (nc + 1) + fc]; };
        auto fy = [&](int fr, int fc) -> FaceFlux & { return flux_y[(size_t)(fr) * nc + fc]; };
        ForActiveFaces([&](int dir, int fr, int fc) { FaceFluxOf(U,dt,dir,fr,fc,dir == 0? fx(fr,fc) : fy(fr,fc),slip? &SlipAt(dir,fr,fc) : nullptr); });
        // positivity: a cell can not give more than it has; where the outflow of a step would exceed its content, its
        // outgoing fluxes are scaled down; with the depths of the faces, which can reach twice the mean on steep beds,
        // the time step alone does not ensure it
        std::vector<double> & theta = theta_;
        ForActive([&](int r, int c)
        {
            size_t k = Id(r,c);
            theta[k] = 1.0;
            if(!active[k]) return;
            double o = std::max(0.0,fx(r,c + 1).f[F_H]) * dt / dx + std::max(0.0,-fx(r,c).f[F_H]) * dt / dx
                     + std::max(0.0,fy(r + 1,c).f[F_H]) * dt / dy + std::max(0.0,-fy(r,c).f[F_H]) * dt / dy;
            if(o > H[k]) theta[k] = H[k] / o;
        });
        ForActiveFaces([&](int dir, int fr, int fc)
        {
            FaceFlux & f = dir == 0? fx(fr,fc) : fy(fr,fc);
            int ra = dir == 0? fr : fr - 1, ca = dir == 0? fc - 1 : fc;
            // the donor is the cell the mass leaves; a cell of an inactive tile is dry and gives nothing
            int rd = f.f[F_H] >= 0.0? ra : fr, cd = f.f[F_H] >= 0.0? ca : fc;
            if(rd < 0 || cd < 0 || rd >= nr || cd >= nc) return;
            double t = TileOn(rd,cd)? theta[Id(rd,cd)] : 0.0;
            if(t < 1.0)
            {
                for(double & x : f.f) x *= t;
                if(slip) { FaceSlip & g = SlipAt(dir,fr,fc); g.dn *= t; g.dt *= t; }
            }
        });
        if(solids_) SplitPhases(dt,U);
        // what left through the open edges, after the scaling
        if(p.open_boundaries)
        {
            double out_sum = 0.0;
            for(int r = 0; r < nr; r++)
            {
                if(active[Id(r,0)] && TileOn(r,0)) out_sum -= fx(r,0).f[F_H] * dy;
                if(active[Id(r,nc - 1)] && TileOn(r,nc - 1)) out_sum += fx(r,nc).f[F_H] * dy;
            }
            for(int c = 0; c < nc; c++)
            {
                if(active[Id(0,c)] && TileOn(0,c)) out_sum -= fy(0,c).f[F_H] * dx;
                if(active[Id(nr - 1,c)] && TileOn(nr - 1,c)) out_sum += fy(nr,c).f[F_H] * dx;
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
            // the normal of the x faces is along x, that of the y faces along y
            double dH = -kx * (E.f[F_H] - W.f[F_H]) - ky * (N.f[F_H] - S.f[F_H]);
            double dMU = -kx * ((E.f[F_MN] + E.pa) - (W.f[F_MN] + W.pb)) - ky * (N.f[F_MT] - S.f[F_MT]);
            double dMV = -kx * (E.f[F_MT] - W.f[F_MT]) - ky * ((N.f[F_MN] + N.pa) - (S.f[F_MN] + S.pb));
            double dHS = -kx * (E.f[F_HS] - W.f[F_HS]) - ky * (N.f[F_HS] - S.f[F_HS]);
            double dHR = -kx * (E.f[F_HR] - W.f[F_HR]) - ky * (N.f[F_HR] - S.f[F_HR]);
            if(H[k] > p.h_dry)
            {
                // the bed between the faces of the cell: -g h_mean (b_hi - b_lo); well-balanced with the pressure of
                // the faces, and the whole slope with a continuous bed
                const Face & lx = rec_lo_x[k], & hx = rec_hi_x[k], & ly = rec_lo_y[k], & hy = rec_hi_y[k];
                const double pull = U.hs[k] > 0.0? SlopeFactor(U.hs[k] / H[k],cos2_[k]) : 1.0, s = solids_? SolidDensityAt(U,k) : 1.0;
                dMU += -0.5 * MP_G * pull * (Density(lx.a,s) * lx.h + Density(hx.a,s) * hx.h) * (hx.z - lx.z) * kx;
                dMV += -0.5 * MP_G * pull * (Density(ly.a,s) * ly.h + Density(hy.a,s) * hy.h) * (hy.z - ly.z) * ky;
            }
            double hn = H[k] + dH;
            const double d0 = DensityAt(U,k);
            const bool dry = hn <= p.h_dry;        // a cell that runs dry keeps its tiny remainder of mass, without momentum
            if(slip)
            {
                const FaceSlip & w = SlipAt(0,r,c), & e = SlipAt(0,r,c + 1), & s_ = SlipAt(1,r,c), & n_ = SlipAt(1,r + 1,c);
                out.hdu[k] = dry? 0.0 : U.hdu[k] - kx * (e.dn - w.dn) - ky * (n_.dt - s_.dt);
                out.hdv[k] = dry? 0.0 : U.hdv[k] - kx * (e.dt - w.dt) - ky * (n_.dn - s_.dn);
            }
            const double hu0 = U.hu[k], hv0 = U.hv[k];
            hn = std::max(0.0,hn);
            out.h[k] = hn;
            out.hs[k] = std::clamp(U.hs[k] + dHS,0.0,hn);
            out.hr[k] = std::clamp(U.hr[k] + dHR,0.0,hn);
            for(int q = 0; q < MP_PROPERTIES; q++)
            {
                if(U.carried[q].empty()) continue;
                // the solids bring the value of the cell they come from
                auto from = [&](const FaceFlux & f, int ra, int ca, int rb, int cb)
                {
                    const bool lower = f.f[F_HS] > 0.0;
                    const int rd = lower? ra : rb, cd = lower? ca : cb;
                    return f.f[F_HS] * (rd < 0 || cd < 0 || rd >= nr || cd >= nc? PropertyAt(q,U,k) : PropertyAt(q,U,Id(rd,cd)));
                };
                const double v = U.carried[q][k] - kx * (from(E,r,c,r,c + 1) - from(W,r,c - 1,r,c)) - ky * (from(N,r,c,r + 1,c) - from(S,r - 1,c,r,c));
                out.carried[q][k] = std::clamp(v,lowest[q] * out.hs[k],highest[q] * out.hs[k]);
            }
            const double d1 = DensityAt(out,k);
            out.hu[k] = dry? 0.0 : (d0 * hu0 + dMU) / d1;
            out.hv[k] = dry? 0.0 : (d0 * hv0 + dMV) / d1;
            if(!dry) HoldSpeed(U,out,r,c,dt);
        });
    }

    // solids that come in with the properties of MPParams (the solids of a cell have grown by this)
    void AddProperties(size_t i, double solids) { for(int k = 0; k < MP_PROPERTIES; k++) if(!carried[k].empty()) carried[k][i] += solids * Uniform(k); }

    // the share of the solids that rest on each other: those that always touch, and of the rest what falls faster than the eddies of the
    // flow (its shear velocity) lift it
    static double ContactAt(const MPMixture & m, double shear_velocity)
    {
        return m.contact + (1.0 - m.contact) * m.fall / (m.fall + 0.4 * shear_velocity + 1e-4);
    }

    // how much the bed bends upwards along a direction (1/m)
    double Bend(int r, int c, double ex, double ey) const
    {
        auto at = [&](int dr, int dc) { int rn, cn; return Neighbour(r,c,dr,dc,rn,cn)? z[Id(rn,cn)] : z[Id(r,c)]; };
        const double z0 = z[Id(r,c)];
        const double xx = (at(0,1) - 2.0 * z0 + at(0,-1)) / (dx * dx), yy = (at(1,0) - 2.0 * z0 + at(-1,0)) / (dy * dy);
        const double xy = (at(1,1) - at(1,-1) - at(-1,1) + at(-1,-1)) / (4.0 * dx * dy);
        return ex * ex * xx + 2.0 * ex * ey * xy + ey * ey * yy;
    }

    // the viscous stresses along the flow (Pudasaini 2012), on the water with its fines: from the gradients of its velocity, and from the
    // gradient of the solid fraction times the difference between the velocities. A yield stress acts as a viscosity that is large
    // where the flow hardly shears. Momentum goes from cell to cell and none is lost
    std::vector<double> thick_, fluid_u_, fluid_v_;        // viscosity times depth over the density of the water (m3/s), the velocity of the water
    void Viscous(double dt)
    {
        const bool slip = !hdu.empty();
        const size_t n = h.size();
        if(thick_.size() != n) { thick_.assign(n,0.0); fluid_u_.assign(n,0.0); fluid_v_.assign(n,0.0); force_u_.assign(n,0.0); force_v_.assign(n,0.0); }
        const double most = 0.125 * std::min(dx * dx,dy * dy) / dt;                          // m2/s: what a step can spread
        auto prepare = [&](int r, int c)
        {
            const size_t i = Id(r,c);
            thick_[i] = fluid_u_[i] = fluid_v_[i] = 0.0;
            if(!active[i] || h[i] <= p.h_dry || hs[i] <= 0.0) return;
            const double hc = h[i], a = std::clamp(hs[i] / hc,0.0,0.999), d = DensityAt(*this,i), Xs = a * SolidDensityAt(*this,i) / d;
            const MPMixture m = MixtureAt(*this,i,a);
            const double u = hu[i] / hc, v = hv[i] / hc, shear = 2.5 * std::hypot(u,v) / hc;
            thick_[i] = hc * std::min((m.viscosity + m.yield / (shear + 0.1)) / p.rho_f,most * d);
            fluid_u_[i] = u - (slip? Xs * hdu[i] / hc : 0.0); fluid_v_[i] = v - (slip? Xs * hdv[i] / hc : 0.0);
        };
        ForActive(prepare);
        // the stress on the face between two cells: its normal along x (dir 0) or y (dir 1)
        auto face = [&](int r, int c, int dir, double & fu, double & fv)
        {
            fu = fv = 0.0;
            int rn, cn;
            if(!Neighbour(r,c,dir == 1,dir == 0,rn,cn)) return;
            const size_t i = Id(r,c), j = Id(rn,cn);
            const double T = std::min(thick_[i],thick_[j]);
            if(T <= 0.0) return;
            const double cell = dir == 0? dx : dy, side = dir == 0? dy : dx;
            // the gradient along the face, from the cells beside both that flow
            auto along = [&](auto value)
            {
                double sum = 0.0;
                for(const auto & [q,w] : {std::pair<int,int>(r,c),std::pair<int,int>(rn,cn)})
                {
                    int r1, c1, r2, c2;
                    const bool lo = Neighbour(q,w,-(dir == 0),-(dir == 1),r1,c1) && thick_[Id(r1,c1)] > 0.0, hi = Neighbour(q,w,dir == 0,dir == 1,r2,c2) && thick_[Id(r2,c2)] > 0.0;
                    const double mid = value(Id(q,w)), a = lo? value(Id(r1,c1)) : mid, b = hi? value(Id(r2,c2)) : mid;
                    sum += (b - a) / (side * std::max(1,(int)(lo) + (int)(hi)));
                }
                return 0.5 * sum;
            };
            auto U = [&](size_t k) { return fluid_u_[k]; };
            auto V = [&](size_t k) { return fluid_v_[k]; };
            const double du = (fluid_u_[j] - fluid_u_[i]) / cell, dv = (fluid_v_[j] - fluid_v_[i]) / cell;
            if(dir == 0) { fu = T * 2.0 * du; fv = T * (dv + along(U)); }
            else { fv = T * 2.0 * dv; fu = T * (du + along(V)); }
            if(!slip || p.viscous_enhanced <= 0.0) return;
            auto A = [&](size_t k) { return h[k] > p.h_dry? hs[k] / h[k] : 0.0; };
            const double across = (A(j) - A(i)) / cell, beside = along(A), k = T * p.viscous_enhanced / std::max(0.05,1.0 - 0.5 * (A(i) + A(j)));
            const double wx = 0.5 * (hdu[i] / h[i] + hdu[j] / h[j]), wy = 0.5 * (hdv[i] / h[i] + hdv[j] / h[j]);      // solids minus water
            if(dir == 0) { fu += k * 2.0 * across * wx; fv += k * (across * wy + beside * wx); }
            else { fv += k * 2.0 * across * wy; fu += k * (across * wx + beside * wy); }
        };
        ForActive([&](int r, int c)
        {
            const size_t i = Id(r,c);
            if(thick_[i] <= 0.0) return;
            double eu, ev, wu = 0.0, wv = 0.0, nu, nv, su = 0.0, sv = 0.0;
            face(r,c,0,eu,ev); face(r,c,1,nu,nv);
            int rn, cn;
            if(Neighbour(r,c,0,-1,rn,cn)) face(rn,cn,0,wu,wv);
            if(Neighbour(r,c,-1,0,rn,cn)) face(rn,cn,1,su,sv);
            const double d = DensityAt(*this,i), fx = dt * ((eu - wu) / dx + (nu - su) / dy) / d, fy = dt * ((ev - wv) / dx + (nv - sv) / dy) / d;
            force_u_[i] = fx; force_v_[i] = fy;
        });
        ForActive([&](int r, int c)
        {
            const size_t i = Id(r,c);
            if(thick_[i] <= 0.0) return;
            hu[i] += force_u_[i]; hv[i] += force_v_[i];
            if(!slip) return;
            const double Xf = (1.0 - std::clamp(hs[i] / h[i],0.0,0.999)) / DensityAt(*this,i);
            hdu[i] -= force_u_[i] / Xf; hdv[i] -= force_v_[i] / Xf;
        });
    }
    std::vector<double> force_u_, force_v_;

    // the sources of a step: inflows, erosion, the pore pressure and the friction (implicit)
    std::vector<double> bed_drop, h_before;
    void Sources(double dt)
    {
        const bool erodes = p.entrainment > 0.0 || p.erosion > 0.0;
        if(erodes && bed_drop.size() != h.size()) bed_drop.assign(h.size(),0.0);
        //inflows
        for(const MPInflow & in : inflows)
        {
            if(in.r < 0 || in.c < 0 || in.r >= nr || in.c >= nc) continue;
            size_t i = Id(in.r,in.c);
            double dv = in.QAt(time) * dt;
            if(dv <= 0.0) continue;
            double dh = dv / (dx * dy);
            const double d0 = DensityAt(*this,i);
            h[i] += dh;
            hs[i] += dh * std::clamp(in.alpha,0.0,p.alpha_max);
            hr[i] += dh * Hydrostatic(in.alpha);
            AddProperties(i,dh * std::clamp(in.alpha,0.0,p.alpha_max));
            volume_in += dv;
            solids_in += dv * in.alpha;
            const double kept = d0 / DensityAt(*this,i);      // what flows in is at rest: the momentum stays
            hu[i] *= kept; hv[i] *= kept;
        }
        const bool slip = !hdu.empty();
        // the depth before the bed grows it: the cells read their neighbours
        if(slip && erodes) h_before = h;
        const std::vector<double> & H = slip && erodes? h_before : h;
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
                if(!active[i]) continue;
                if(h[i] <= p.h_dry) { hu[i] = hv[i] = 0.0; if(slip) hdu[i] = hdv[i] = 0.0; continue; }
                double hc = h[i];
                double u = hu[i] / hc, v = hv[i] / hc;
                double speed = std::sqrt(u * u + v * v);
                double alpha = std::clamp(hs[i] / hc,0.0,1.0);
                double rr = std::clamp(hr[i] / hc,0.0,1.0);
                double grain_fraction = 0.0;                          // of the solids that rest on each other, and the terms of the friction
                MPMixture mix;
                double density = 1.0, mus = 0.0, strength = 0.0, sigma_eff = 0.0, kf = 0.0;
                auto properties = [&]()
                {
                    if(alpha > 0.0) mix = MixtureAt(*this,i,alpha);
                    density = DensityAt(*this,i);
                    // Manning on the water, weighted with its share, and the viscosity: 3 nu u / h of a layer that flows evenly
                    const double n_ = rough.empty()? p.manning : rough[i];
                    kf = (1.0 - alpha) * MP_G * n_ * n_ * speed / std::pow(hc,4.0 / 3.0);
                    if(alpha <= 0.0) return;
                    kf += 3.0 * mix.viscosity / (density * p.rho_f * hc * hc);
                    mus = PropertyAt(MP_MU,*this,i);
                    strength = PropertyAt(MP_COHESION,*this,i) + mix.yield;
                    grain_fraction = ContactAt(mix,std::sqrt(MP_G) * n_ * speed / std::pow(hc,1.0 / 6.0));
                    sigma_eff = std::max(0.0,(1.0 - rr) * grain_fraction * density * p.rho_f * MP_G * hc * SlopeFactor(alpha,cos2_[i]));      // Pa, along the horizontal
                };
                // Coulomb mu(I) on the effective stress of the solids at a speed, plus the strength (Pa)
                auto coulomb = [&](double at_speed)
                {
                    if(alpha <= 0.0) return 0.0;
                    double mu = mus;
                    if(p.use_mu_I && sigma_eff > 0.0)
                    {
                        const double I = 2.5 * at_speed / hc * PropertyAt(MP_SIZE,*this,i) / std::sqrt(sigma_eff / PropertyAt(MP_DENSITY,*this,i));
                        mu += (p.mu_2 - p.mu_s) / (p.I0 / std::max(I,1e-12) + 1.0);
                    }
                    return mu * sigma_eff + strength;
                };
                properties();

                //erosion: the bed grows the flow, the new material starts at rest (the momentum is shared)
                if(erodes && erodible[i] > 0.0 && alpha > 0.0 && speed > p.entrain_min_speed)
                {
                    double rate = p.entrainment * hc * speed;
                    if(p.erosion > 0.0)
                    {
                        // the bed under the load of the flow: its own friction and strength, with the pressure of its water
                        const double bed = std::clamp(p.bed_r * Hydrostatic(p.bed_alpha),0.0,1.0), weight = density * p.rho_f * MP_G * hc * SlopeFactor(1.0,cos2_[i]);
                        const double holds = p.mu_s * (1.0 - bed) * weight + p.cohesion + table_.At(p.bed_alpha).yield;
                        const double pulls = coulomb(speed) + kf * speed * density * p.rho_f * hc;
                        // a bed is firmer further down: a stress reaches to a depth and no further (Schuerch et al. 2011, Frank et al. 2015)
                        if(eroded[i] < p.erosion_depth * (pulls - holds)) rate += p.erosion * (pulls - holds) / (Density(p.bed_alpha,p.grains.density / p.rho_f) * p.rho_f * speed);
                    }
                    const double dz = std::min(erodible[i],rate * dt), d0 = density;
                    erodible[i] -= dz;
                    bed_drop[i] = dz;      // (the bed is lowered after the loop: the slopes of the neighbours read it)
                    eroded[i] += dz;
                    h[i] += dz;
                    hs[i] += dz * p.bed_alpha;
                    hr[i] += dz * std::clamp(p.bed_r * Hydrostatic(p.bed_alpha),0.0,1.0);
                    AddProperties(i,dz * p.bed_alpha);
                    vin_t[(size_t)(kt)] += dz * dx * dy;
                    sin_t[(size_t)(kt)] += dz * p.bed_alpha * dx * dy;
                    hc = h[i];
                    const double kept = d0 / DensityAt(*this,i);
                    hu[i] *= kept; hv[i] *= kept;
                    if(slip) { hdu[i] *= (hc - dz) / hc; hdv[i] *= (hc - dz) / hc; }
                    u = hu[i] / hc; v = hv[i] / hc;
                    speed = std::sqrt(u * u + v * v);
                    alpha = std::clamp(hs[i] / hc,0.0,1.0);
                    rr = std::clamp(hr[i] / hc,0.0,1.0);
                    properties();
                }

                //pore pressure: dilatancy (shearing loose material contracts: r up), then the relaxation to hydrostatic
                const double r_h = alpha > 0.0? mix.hydrostatic : 1.0;
                if(p.dilatancy > 0.0 && alpha > 0.0)
                {
                    double shear = 2.5 * speed / hc;
                    rr += dt * p.dilatancy * (p.alpha_crit - alpha) * shear;
                }
                rr = r_h + (rr - r_h) * std::exp(-dt * MPDiffusivity(mix,alpha,sigma_eff,p.given) / (hc * hc));
                rr = std::clamp(rr,0.0,1.0);
                hr[i] = rr * hc;
                sigma_eff = alpha > 0.0? std::max(0.0,(1.0 - rr) * grain_fraction * density * p.rho_f * MP_G * hc * SlopeFactor(alpha,cos2_[i])) : 0.0;

                // rock that is not broken up yet breaks where the ground bends it upwards with more than its strength
                if(alpha > 0.0 && p.rock_strength > 0.0 && !carried[MP_BROKEN].empty() && speed > 0.0)
                {
                    const double bend = Bend(r,c,u / speed,v / speed);
                    if(density * p.rho_f * hc * bend * speed * speed > p.rock_strength) carried[MP_BROKEN][i] = hs[i];
                }

                // what grows with the square of the speed of the solids, per metre of the way
                const double rub = alpha <= 0.0? 0.0 : ((p.grain_drag? MPRoughDrag(hc,PropertyAt(MP_SIZE,*this,i)) : 0.0) + (p.voellmy_xi > 0.0? MP_G / p.voellmy_xi : 0.0)) / hc;
                const double mass = density * p.rho_f * hc;             // kg/m2
                if(!slip || alpha < 1e-4 || alpha > 0.999 || hc < std::max(PropertyAt(MP_SIZE,*this,i),1e-3))
                {
                    // one velocity (also of a layer thinner than its grains): slow down along it, or stop
                    const double solid = density > 0.0? alpha * SolidDensityAt(*this,i) / density : 0.0;
                    const double s1 = speed / (1.0 + dt * (kf + solid * rub * speed)), s2 = s1 - coulomb(s1) / mass * dt;
                    const double f = s2 <= 0.0? 0.0 : s2 / speed;
                    hu[i] *= f; hv[i] *= f;
                    if(slip) hdu[i] = hdv[i] = 0.0;
                    continue;
                }
                // two velocities: what the depth pushes is not the same for both (the water takes its pore pressure, the solids their
                // part of it and the pressure between the grains), the friction holds the solids and Manning the water
                const double s = SolidDensityAt(*this,i), d = density, Xs = alpha * s / d, Xf = 1.0 - Xs;
                const Slope g = SlopeAt(r,c,H);
                const double c4 = SlopeFactor(alpha,cos2_[i] * cos2_[i]), K = PressureRatio(alpha,rr,mus,mix.contact,PropertyAt(MP_BROKEN,*this,i));
                const double apart = dt * MP_G * c4 * ((K - rr) * d / (s * alpha) - rr * d * (1.0 - 1.0 / s));
                // the virtual mass takes part of every change of the difference: the water that has to speed up with the solids
                const double extra = p.virtual_mass? 0.5 * (1.0 + 2.0 * alpha) / (1.0 - alpha) * (1.0 / s + alpha / (1.0 - alpha)) : 0.0;
                const double wx = hdu[i] / hc - apart / (1.0 + extra) * g.hx, wy = hdv[i] / hc - apart / (1.0 + extra) * g.hy;
                double usx = u + Xf * wx, usy = v + Xf * wy, ufx = u - Xs * wx, ufy = v - Xs * wy;
                const double rubbed = 1.0 / (1.0 + dt * rub * std::hypot(usx,usy));
                usx *= rubbed; usy *= rubbed;
                // implicit: us' (1 + S) - S uf' = us, uf' (1 + F + M) - F us' = uf, and then the friction along us'. The drag: at
                // the speed that the grains fall through the water it carries their weight, and above it grows with the square,
                // which gives the difference w at the end of the step from the one without drag
                const double fall = mix.fall, linear = dt * p.drag * MP_G * (s - 1.0) / fall / (1.0 + extra), M = dt * kf / Xf;
                const double B = linear * ((1.0 - alpha) / s + alpha / (1.0 + M)), w = std::hypot(usx - ufx / (1.0 + M),usy - ufy / (1.0 + M));
                const double exchange = w > (1.0 + B) * fall? linear * 2.0 * w / fall / (1.0 + std::sqrt(1.0 + 4.0 * B * w / fall)) : linear;
                const double S = exchange * (1.0 - alpha) / s, F = exchange * alpha;
                const double det = 1.0 + S + F + M + S * M;
                const double ax = ((1.0 + F + M) * usx + S * ufx) / det, ay = ((1.0 + F + M) * usy + S * ufy) / det;
                const double bx = ((1.0 + S) * ufx + F * usx) / det, by = ((1.0 + S) * ufy + F * usy) / det;
                const double us = std::sqrt(ax * ax + ay * ay), hold = dt * coulomb(us) / mass / Xs / det;
                if((1.0 + F + M) * hold < us)
                {
                    const double f = hold / us;
                    usx = ax * (1.0 - (1.0 + F + M) * f); usy = ay * (1.0 - (1.0 + F + M) * f);
                    ufx = bx - F * f * ax; ufy = by - F * f * ay;
                }else
                {
                    // the solids stop, and the water goes on through them, except where the grains rest on each other
                    const double f = alpha >= p.alpha_contact? 0.0 : 1.0 / (1.0 + F + M);
                    usx = usy = 0.0;
                    ufx *= f; ufy *= f;
                }
                hu[i] = hc * (Xs * usx + Xf * ufx); hv[i] = hc * (Xs * usy + Xf * ufy);
                hdu[i] = hc * (usx - ufx); hdv[i] = hc * (usy - ufy);
            }
        }
        for(size_t k = 0; k < vin_t.size(); k++) { volume_in += vin_t[k]; solids_in += sin_t[k]; }
        if(erodes)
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
                    const double part = h[i] > 0? hn / h[i] : 0.0;
                    hs[i] *= part;
                    for(std::vector<double> & v : carried) if(!v.empty()) v[i] *= part;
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
            if(hc > h_max[k]) { h_max[k] = hc; a_peak[k] = hs[k] / hc; }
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
