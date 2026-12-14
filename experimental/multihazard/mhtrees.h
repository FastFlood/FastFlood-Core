#ifndef MHTREES_H
#define MHTREES_H

/**
 * EXPERIMENTAL (fhexp::multihazard): trees as a field on the grid, not as bodies. Every cell has a stem density, a tree
 * height and a stem diameter (from a canopy height map); standing trees add root cohesion to the slope, and trees fall
 * where the turning moment of the wind (the gust at the crown) or of a flow (drag on the stems) passes the resistance of
 * the root plate. What falls is a share of the trees of the cell; where it falls into a flow it becomes logs.
 *
 *   resistance  M_crit = C_reg m_stem (1 - 0.3 wetness), m_stem = rho_wood pi/4 D^2 H / 2: the critical turning moment
 *               is proportional to the stem mass (tree-pulling tests: Nicoll et al. 2006, Peltola et al. 1999), and a
 *               wet soil anchors less
 *   wind        M = 1/2 rho_air Cd A_crown G^2 * 0.7 H, A_crown = H^2 / 8 (the frontal area of the crown), G the gust
 *   flow        M = 1/2 rho Cd D h u^2 * h / 2 (drag on the stem up to the flow depth h, acting at h / 2)
 *   share       the stand varies: none falls below 0.9 M_crit, all above 1.3 M_crit, linear in between
 */

#include <vector>
#include <cmath>
#include <algorithm>

// (M_PI is not in standard C++: strict compilers, MinGW with -std=c++20, leave it out of <cmath>)
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace fhexp
{
namespace multihazard
{

struct TreeParams
{
    double density = 400.0;       // stems per hectare where there is forest
    double min_height = 3.0;      // m: lower canopy is not forest
    double dbh_per_height = 0.015;// stem diameter (m) per m of height
    double wood_density = 800.0;  // kg/m3, green wood
    double creg = 140.0;          // N m per kg of stem: the anchorage
    double crown_cd = 0.3;
    double stem_cd = 1.2;
    double root_cohesion = 5000.0;// Pa of a closed stand (on the slope)
};

struct TreeField
{
    int nr = 0, nc = 0;
    std::vector<double> height, density, dbh;   // m, stems/ha, m
    std::vector<double> fallen;                 // share of the trees fallen (0..1)
    TreeParams p;

    void Init(int rows, int cols, const std::vector<double> & canopy_height, const TreeParams & params)
    {
        nr = rows; nc = cols; p = params;
        size_t n = (size_t)(nr) * nc;
        height.assign(n,0.0); density.assign(n,0.0); dbh.assign(n,0.0); fallen.assign(n,0.0);
        for(size_t i = 0; i < n && i < canopy_height.size(); i++)
        {
            double h = canopy_height[i];
            if(!(h >= p.min_height)) continue;
            height[i] = h;
            density[i] = p.density;
            dbh[i] = p.dbh_per_height * h;
        }
    }
    bool Any() const { for(double d : density) if(d > 0.0) return true; return false; }
    // the share of a closed stand that still stands (0..1)
    double Cover(size_t i) const { return density[i] <= 0.0? 0.0 : std::min(1.0,density[i] / p.density) * (1.0 - fallen[i]); }
    double RootCohesion(size_t i) const { return p.root_cohesion * Cover(i); }
    // the roughness length the wind sees (m)
    double Z0(size_t i, double z0_open) const { return std::max(z0_open,0.1 * height[i] * Cover(i)); }

    double CriticalMoment(size_t i, double wetness) const
    {
        double m = p.wood_density * 0.25 * M_PI * dbh[i] * dbh[i] * height[i] * 0.5;
        return p.creg * m * (1.0 - 0.3 * std::clamp(wetness,0.0,1.0));
    }
    static double Share(double moment, double crit)
    {
        if(crit <= 0.0) return 0.0;
        return std::clamp((moment / crit - 0.9) / 0.4,0.0,1.0);
    }
    // the trees of a cell in a gust (m/s at the crown); returns the share that falls now (0..1 of the cell's trees)
    double Wind(size_t i, double gust, double wetness, double rho_air = 1.225)
    {
        if(density[i] <= 0.0 || fallen[i] >= 1.0) return 0.0;
        double H = height[i];
        double M = 0.5 * rho_air * p.crown_cd * (H * H / 8.0) * gust * gust * 0.7 * H;
        return Fall(i,Share(M,CriticalMoment(i,wetness)));
    }
    // the trees of a cell in a flow of depth h (m), speed u (m/s) and density rho (kg/m3)
    double Flow(size_t i, double h, double u, double rho, double wetness)
    {
        if(density[i] <= 0.0 || fallen[i] >= 1.0 || h <= 0.05) return 0.0;
        double F = 0.5 * rho * p.stem_cd * dbh[i] * std::min(h,height[i]) * u * u;
        double M = F * 0.5 * std::min(h,height[i]);
        return Fall(i,Share(M,CriticalMoment(i,wetness)));
    }
    // the number of trees in a cell for a share of it (cell area in m2)
    double Trees(size_t i, double share, double area) const { return share * density[i] * area / 10000.0; }

private:
    double Fall(size_t i, double share)
    {
        double now = std::max(0.0,share - fallen[i]);
        fallen[i] = std::max(fallen[i],share);
        return now;
    }
};

}
}

#endif // MHTREES_H
