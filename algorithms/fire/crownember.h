#ifndef FHALG_CROWNEMBER_H
#define FHALG_CROWNEMBER_H

/*
 * How a fire leaves the ground (used by firespread.h):
 *  - the crowns of trees burn where the fire on the ground is intense enough to reach the canopy (Van Wagner 1977). A
 *    canopy that is dense enough carries the fire from crown to crown (active), at the rate of Cruz, Alexander and
 *    Wakimoto (2005); a thinner one only burns with the fire below it (passive, single trees)
 *  - embers fly ahead with the wind and start new fires. Where they land: the lognormal distances of Sardoy et al. (2008)
 *    from the intensity of the fire and the wind; whether they start a fire: the moisture and the temperature of what they
 *    land on (Schroeder 1969)
 * Units: SI (m, m/s, kW/m, kg/m3), rates in m/min, moisture as a fraction.
 */

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace fhalg
{

// the crowns over a cell: the height of their base (m), their mass in the volume they fill (kg/m3) and their depth (m)
struct Canopy
{
    double base = 0.0, density = 0.0, depth = 0.0;
    bool Burns() const { return base > 0.0 && density > 0.0 && depth > 0.0; }
};

// the intensity of the fire on the ground that sets the crowns on fire (kW/m); foliar: the moisture of the needles or leaves
inline double CrownIgnitionIntensity(double base, double foliar) { return std::pow(0.010 * base * (460.0 + 25.9 * 100.0 * foliar),1.5); }

// the rate of a crown fire (m/min) in the wind at 10 m over the trees, and which part of the crowns burns
struct CrownFire { double rate = 0.0, part = 0.0; bool active = false; };

inline CrownFire CrownFireOf(const Canopy & c, double wind10, double m1)
{
    CrownFire f;
    if(!c.Burns()) return f;
    double full = 11.02 * std::pow(3.6 * std::max(0.0,wind10),0.9) * std::pow(c.density,0.19) * std::exp(-0.17 * 100.0 * m1);
    double carries = full * c.density / 3.0;               // over the least flow of crown fuel that carries a fire, 3 kg/m2/min
    f.active = carries >= 1.0;
    f.rate = f.active? full : full * std::exp(-carries);
    f.part = std::min(1.0,carries);
    return f;
}

constexpr double CROWN_HEAT = 18000.0;                    // kJ/kg

// where embers land: the distance along the wind is lognormal (of metres), the distance across it normal
struct EmberFlight { double mean_log = 0.0, sd_log = 0.0, sd_across = 0.0; };

constexpr double EMBER_LIMIT = 50000.0;                   // kW/m: the relations are not stretched beyond this

inline EmberFlight EmberFlightOf(double intensity, double wind)
{
    EmberFlight e;
    const double g = 9.81, air = 1.1 * 1.0 * 300.0;        // density, heat capacity and temperature of the air (kJ/m3)
    intensity = std::clamp(intensity,1.0,EMBER_LIMIT);
    double mw = intensity / 1000.0, u = std::max(0.1,wind);
    double plume = std::pow(intensity / (air * std::sqrt(g)),2.0 / 3.0);
    if(u / std::sqrt(g * plume) <= 1.0)                    // the plume rises: embers go up first
    {
        e.mean_log = 1.47 * std::pow(mw,0.54) * std::pow(u,-0.55) + 1.14;
        e.sd_log = 0.86 * std::pow(mw,-0.21) * std::pow(u,0.44) + 0.19;
    }else                                                  // the wind bends it over
    {
        e.mean_log = 1.32 * std::pow(mw,0.26) * std::pow(u,0.11) - 0.02;
        e.sd_log = 4.95 * std::pow(mw,-0.01) * std::pow(u,-0.02) - 3.48;
    }
    e.sd_across = 0.92 * plume;
    return e;
}

// the chance that an ember on dead fuel of a moisture and temperature (C) starts a fire
inline double EmberIgnition(double m1, double temp)
{
    double heat = 144.5 - 0.266 * temp - 0.00058 * temp * temp - temp * m1 + 18.54 * (1.0 - std::exp(-15.1 * m1)) + 640.0 * m1;
    double x = 0.1 * (400.0 - heat);
    return x > 0.0? std::clamp(0.000048 * std::pow(x,4.3) / 50.0,0.0,1.0) : 0.0;
}

// random numbers that depend only on a seed: the same run gives the same fire on every computer
class EmberDice
{
public:
    EmberDice(uint64_t seed, uint64_t cell) : s_(seed * 0x9E3779B97F4A7C15ull ^ (cell + 1) * 0xD1B54A32D192ED03ull) {}
    double Uniform()                                       // over 0, up to 1
    {
        uint64_t z = (s_ += 0x9E3779B97F4A7C15ull);
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
        return (double)(((z ^ (z >> 31)) >> 11) + 1) / 9007199254740992.0;
    }
    double Normal() { return std::sqrt(-2.0 * std::log(Uniform())) * std::cos(6.283185307179586 * Uniform()); }
    int Poisson(double mean)
    {
        if(mean > 50.0) return std::max(0,(int)(std::lround(mean + std::sqrt(mean) * Normal())));
        double limit = std::exp(-mean), p = Uniform();
        int n = 0;
        while(p > limit) { p *= Uniform(); n++; }
        return n;
    }

private:
    uint64_t s_;
};

}

#endif
