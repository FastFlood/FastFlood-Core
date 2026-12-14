#ifndef MHTRIGGER_H
#define MHTRIGGER_H

/**
 * EXPERIMENTAL (fhexp::multihazard): slopes that fail during the run. The soil of every cell has a depth and a
 * wetness (the share of its pores filled with water, from the rain and the ponded water that infiltrate); the infinite
 * slope gives its factor of safety (as FastSlide)
 *
 *   FS = (c + c_root + (gamma_s - m gamma_w) d cos^2(b) tan(phi)) / (gamma_s d sin(b) cos(b))
 *
 * and a cell under 1 fails: its soil becomes material of the flow (the bed lowered by the failure depth). Only cells
 * whose wetness or roots changed since the last check and that were near failure are checked again.
 */

#include <vector>
#include <cmath>
#include <algorithm>
#include <cstdint>
#include <random>

// (M_PI is not in standard C++: strict compilers, MinGW with -std=c++20, leave it out of <cmath>)
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace fhexp
{
namespace multihazard
{

struct SlopeParams
{
    double soil_depth = 1.5;      // m
    double friction_deg = 32.0;
    double cohesion = 2000.0;     // Pa
    double gamma_s = 19000.0;     // N/m3: the soil, saturated
    double gamma_w = 9810.0;
    double porosity = 0.4;
    double wetness0 = 0.3;        // at the start
    double ks = 10.0 / 3600000.0; // m/s: the infiltration capacity (10 mm/h)
    double drain = 0.0;           // 1/s: the soil water draining away (0: none)
    // the soil thins on steep slopes (to rock): the full depth up to slope_full degrees, min_depth from slope_rock
    double slope_full = 25.0, slope_rock = 50.0, min_depth = 0.2;
    // the cohesion varies from cell to cell (a stand of soil is not uniform): its standard deviation relative to it
    double cohesion_spread = 0.3;
    unsigned seed = 7;
};

struct SlopeField
{
    int nr = 0, nc = 0;
    double dx = 1, dy = 1;
    SlopeParams p;
    std::vector<double> depth, wetness, fos, fos_min, cohesion;
    std::vector<uint8_t> failed, dirty;

    void Init(int rows, int cols, double cell_x, double cell_y, const SlopeParams & params)
    {
        nr = rows; nc = cols; dx = cell_x; dy = cell_y; p = params;
        size_t n = (size_t)(nr) * nc;
        depth.assign(n,p.soil_depth); wetness.assign(n,p.wetness0); fos.assign(n,99.0); fos_min.assign(n,99.0);
        failed.assign(n,0); dirty.assign(n,1);
        cohesion.assign(n,p.cohesion);
        std::mt19937 g(p.seed);
        std::normal_distribution<double> N(0.0,1.0);
        if(p.cohesion_spread > 0.0) for(double & c : cohesion) c = std::max(0.0,p.cohesion * (1.0 + p.cohesion_spread * N(g)));
    }
    // the depth of the soil from the slopes, and the cells that stand at the start only as rock: where the soil would
    // fail before anything happened, there is none (a slope that stands now is stable in its present state); returns
    // their number
    template<class RootCohesion> int Prepare(const std::vector<double> & z, const std::vector<uint8_t> & active, RootCohesion roots)
    {
        int rock = 0;
        for(int r = 0; r < nr; r++) for(int c = 0; c < nc; c++)
        {
            size_t i = (size_t)(r) * nc + c;
            if(!active[i]) continue;
            double b = SlopeAngle(z,r,c) * 180.0 / M_PI;
            double f = std::clamp((b - p.slope_full) / std::max(1e-6,p.slope_rock - p.slope_full),0.0,1.0);
            depth[i] = p.soil_depth + f * (std::min(p.min_depth,p.soil_depth) - p.soil_depth);
            if(Factor(i,b * M_PI / 180.0,roots(i)) < 1.0) { depth[i] = 0.0; failed[i] = 1; rock++; }
            dirty[i] = 1;
        }
        return rock;
    }
    // the water a cell takes in over dt from what is on it (m of water available); returns what it took (m)
    double Infiltrate(size_t i, double available, double dt)
    {
        if(failed[i] || available <= 0.0 || depth[i] <= 0.0) return 0.0;
        double room = std::max(0.0,(1.0 - wetness[i]) * p.porosity * depth[i]);
        double take = std::min({available,p.ks * dt,room});
        if(take > 0.0) { wetness[i] += take / (p.porosity * depth[i]); dirty[i] = 1; }
        return take;
    }
    double SlopeAngle(const std::vector<double> & z, int r, int c) const
    {
        auto Z = [&](int rr, int cc) { rr = std::clamp(rr,0,nr - 1); cc = std::clamp(cc,0,nc - 1); return z[(size_t)(rr) * nc + cc]; };
        int c0 = std::max(0,c - 1), c1 = std::min(nc - 1,c + 1), r0 = std::max(0,r - 1), r1 = std::min(nr - 1,r + 1);
        double gx = (Z(r,c1) - Z(r,c0)) / std::max(1,c1 - c0) / dx, gy = (Z(r1,c) - Z(r0,c)) / std::max(1,r1 - r0) / dy;
        return std::atan(std::hypot(gx,gy));
    }
    double Factor(size_t i, double beta, double root_cohesion) const
    {
        double d = depth[i];
        if(d <= 0.0 || beta < 1e-3) return 99.0;
        double cb = std::cos(beta), sb = std::sin(beta);
        double res = cohesion[i] + root_cohesion + std::max(0.0,(p.gamma_s - std::clamp(wetness[i],0.0,1.0) * p.gamma_w)) * d * cb * cb * std::tan(p.friction_deg * M_PI / 180.0);
        return std::min(99.0,res / (p.gamma_s * d * sb * cb));
    }
    // checks the changed cells (all with all = true); the cells that fail now (not before) in failing
    template<class RootCohesion> void Check(const std::vector<double> & z, const std::vector<uint8_t> & active, RootCohesion roots, std::vector<size_t> & failing, bool all = false)
    {
        failing.clear();
        for(int r = 0; r < nr; r++) for(int c = 0; c < nc; c++)
        {
            size_t i = (size_t)(r) * nc + c;
            if(failed[i] || !active[i]) continue;
            if(!all && !dirty[i]) continue;
            dirty[i] = 0;
            double f = Factor(i,SlopeAngle(z,r,c),roots(i));
            fos[i] = f;
            fos_min[i] = std::min(fos_min[i],f);
            if(f < 1.0) failing.push_back(i);
        }
    }
};

}
}

#endif // MHTRIGGER_H
