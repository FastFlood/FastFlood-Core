#ifndef MPGRAINS_H
#define MPGRAINS_H

/**
 * What the grains do to a flow of water and solids, from their size, how many there are and how many of them are fine.
 *
 * The flow has two phases, water and solids. A part of the solids (fines: clay and silt) is too small to settle. It moves with
 * the solids phase, but it makes the water between the larger grains heavier and thicker, a slurry. From that follow, per solid
 * fraction:
 *   - the pressure of the slurry at rest (hydrostatic), which carries the larger grains in part
 *   - the share of the larger grains that rest on each other (contact): only those give Coulomb friction. Between 20 and 40% of
 *     volume they find each other. Grains in a dense slurry float, so mud runs on over slopes far below its friction angle
 *   - viscosity: Krieger and Dougherty (1959), with the flocs of the fines; and the yield stress of the fines: Flatt and Bowen
 *     (2006), which grows with one over their size squared. The larger grains raise both (Chateau, Ovarlez and Trung 2008)
 *   - the speed at which the larger grains fall through the slurry (0: its yield stress holds them), for the drag between the phases:
 *     Ferguson and Church (2004), Richardson and Zaki (1954) and packed Ergun (1952), in between by the solid fraction (Pudasaini 2012)
 *   - how fast excess pore pressure leaks away: the permeability of Kozeny and Carman over the viscosity of the muddy water, times the
 *     stiffness of the soil, which is soft while it is liquefied (George and Iverson 2014)
 *   - a drag on the solids with the square of their speed: they scrape over a bed that is as rough as they are
 */

#include <algorithm>
#include <cmath>
#include <vector>

namespace mp
{

constexpr double MP_PACKED = 0.65;           // the solid fraction of the densest packing
constexpr double MP_WATER_VISCOSITY = 1e-3;  // Pa s
constexpr double MP_AIR_VISCOSITY = 1.8e-5;

// the grains of a material
struct MPGrains
{
    double size = 0.01;          // m, the mean of the larger grains
    double fines = 0.0;          // the share of the solids that is clay and silt (0 to 1)
    double fine_size = 1e-5;     // m, their mean size
    double density = 2650.0;     // kg/m3
};

// what the user sets by hand (negative: from the grains)
struct MPMixtureGiven
{
    double viscosity = -1.0, yield = -1.0, diffusivity = -1.0;
};

// the mixture at one solid fraction
struct MPMixture
{
    double hydrostatic = 1.0;    // pressure at the bed over the weight, at rest
    double contact = 1.0;        // 0 to 1: the larger grains that rest on each other whatever the speed
    double viscosity = 0.0;      // Pa s
    double yield = 0.0;          // Pa
    double leak = 0.0;           // m2 / (Pa s): permeability over viscosity, times the stiffness the diffusivity of the excess pore pressure
    double fall = 1e-6;          // m/s, of the solids through the water by their own weight

    static constexpr int COUNT = 6;
    double * Values() { return &hydrostatic; }
    const double * Values() const { return &hydrostatic; }
};

// the pressure at the bed over the weight, at rest, for a solid fraction, the density of the solids over that of the water and the
// share of fines. Above the densest packing the water does not fill the pores
inline double MPHydrostatic(double a, double s, double fines)
{
    if(a <= 0.0) return 1.0;
    const double filled = a > MP_PACKED? (1.0 - a) / a * MP_PACKED / (1.0 - MP_PACKED) : 1.0;
    const double slurry = fines * a / std::max(1e-9,fines * a + 1.0 - a);
    return filled * (1.0 + (s - 1.0) * slurry) / (1.0 + (s - 1.0) * a);
}

inline MPMixture MPMixtureOf(const MPGrains & g, double a, double rho_f, const MPMixtureGiven & given)
{
    MPMixture m;
    const double G = 9.81;
    a = std::clamp(a,1e-6,0.999);
    const bool gas = rho_f < 100.0;                          // the pores hold air: no slurry, the grains carry everything
    const double water = gas? MP_AIR_VISCOSITY : MP_WATER_VISCOSITY, fines = gas? 0.0 : std::clamp(g.fines,0.0,1.0);
    const double d = std::max(1e-6,g.size), df = std::clamp(g.fine_size,1e-7,1e-3), coarse = (1.0 - fines) * a;
    const double slurry = std::min(0.5,fines * a / (fines * a + 1.0 - a));      // the fines in the slurry
    const double rho_l = rho_f + (g.density - rho_f) * slurry;
    m.hydrostatic = MPHydrostatic(a,g.density / rho_f,fines);

    // the slurry and the larger grains in it
    auto thicker = [](double x, double most) { return std::pow(1.0 - std::min(x,0.95 * most) / most,-2.5 * most); };
    const double floc = std::max(0.0,slurry - 0.03);
    const double base_yield = 100.0 * std::pow(5e-6 / df,2.0) * slurry * floc * floc / (0.55 * (0.55 - slurry));      // 25 Pa for silt of 5 um at a third of the volume
    const double more = thicker(coarse,MP_PACKED);
    m.yield = given.yield >= 0.0? given.yield : base_yield * std::sqrt((1.0 - coarse) * more);
    // flocs hold water: the viscosity of muds is about 0.03 s times their yield stress (the data of O'Brien and Julien 1988)
    m.viscosity = given.viscosity >= 0.0? given.viscosity : (water * thicker(slurry,0.55) + 0.03 * base_yield) * more;

    const double x = gas? 1.0 : std::clamp((coarse - 0.2) / 0.2,0.0,1.0);
    m.contact = x * x * (3.0 - 2.0 * x);

    // the fall of the larger grains through the slurry
    const double weight = std::max(1.0,g.density - rho_l) * G, R = weight / rho_l, nu = water * thicker(slurry,0.55) / rho_l;
    const double held = gas? 0.0 : std::min(1.0,6.0 * base_yield / (weight * d));                                      // Johnson (1970)
    const double settling = R * d * d / (18.0 * nu + std::sqrt(0.75 * R * d * d * d)), Re = settling * d / nu;
    const double power = Re < 0.2? 4.65 : Re < 1.0? 4.35 * std::pow(Re,-0.03) : Re < 500.0? 4.45 * std::pow(Re,-0.1) : 2.39;
    const double b = 1.0 - a, P = std::min(1.0,a / MP_PACKED);
    const double A = 1.75 * a * rho_l / d, B = 150.0 * a * a * nu * rho_l / (b * d * d), C = a * b * weight;
    const double packed = 2.0 * C / (B + std::sqrt(B * B + 4.0 * A * C));
    m.fall = std::max(1e-6,(1.0 - fines) * (1.0 - held) * (P * packed + (1.0 - P) * settling * std::pow(b,power - 1.0)));

    // the smallest pores set the permeability: the size with the same surface per volume as all grains together
    const double pore = 1.0 / (fines / df + (1.0 - fines) / d);
    m.leak = pore * pore * b * b * b / (180.0 * a * a) / (water * thicker(slurry,0.55) + 0.03 * base_yield);
    return m;
}

// the diffusivity (m2/s) of the excess pore pressure, for the stress that the grains carry (Pa): soil gets stiffer under it
inline double MPDiffusivity(const MPMixture & m, double a, double stress, const MPMixtureGiven & given)
{
    return given.diffusivity >= 0.0? given.diffusivity : m.leak * a * (std::max(0.0,stress) + 1000.0) / 0.03;
}

// the drag of a flow with a depth over a bed as rough as its grains: it slows down by this times u^2 / h. The law of the wall for a
// rough bed; collisions between the grains themselves are in the friction mu(I)
inline double MPRoughDrag(double depth, double grain)
{
    const double c = 0.4 / std::log(11.0 * std::max(1.0,depth / std::max(1e-6,grain)));
    return c * c;
}

// the same for all solid fractions, for a flow with one kind of grains
class MPMixtureTable
{
public:
    static constexpr int N = 256;
    MPMixtureTable() = default;
    MPMixtureTable(const MPGrains & g, double rho_f, const MPMixtureGiven & given) : rows_(N + 1)
    {
        for(int k = 0; k <= N; k++) rows_[(size_t)(k)] = MPMixtureOf(g,(double)(k) / N,rho_f,given);
    }
    MPMixture At(double a) const
    {
        const double x = std::clamp(a,0.0,1.0) * N;
        const int k = std::min(N - 1,(int)(x));
        const double * lo = rows_[(size_t)(k)].Values(), * hi = rows_[(size_t)(k) + 1].Values();
        MPMixture m;
        double * v = m.Values();
        for(int q = 0; q < MPMixture::COUNT; q++) v[q] = lo[q] + (x - k) * (hi[q] - lo[q]);
        return m;
    }
    const std::vector<MPMixture> & Rows() const { return rows_; }
private:
    std::vector<MPMixture> rows_;
};

}

#endif // MPGRAINS_H
