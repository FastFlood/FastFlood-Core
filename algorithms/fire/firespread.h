#ifndef FHALG_FIRESPREAD_H
#define FHALG_FIRESPREAD_H

/*
 * The spread of a surface fire over a landscape (in the spirit of r.ros and r.spread, written anew):
 *  - fuels: a standard fuel model of Scott and Burgan (2005) for every cell, from its land cover (ESA WorldCover, as
 *    FastWildfire: grass, crop, shrub, tree, wetland, mangrove; built-up, bare, snow and water do not burn) and its
 *    climate (annual rain, mean temperature, a dry summer; WorldClim): a crosswalk as LANDFIRE and the global fuel maps;
 *    the loads scaled by the flammability of the cell (the fuel map of FastWildfire) relative to that of its class; the
 *    herbs of the dynamic models cure into dead fuel (from the curing, as FastWildfire derives it from the soil
 *    moisture)
 *  - moisture: the dead fuels from the temperature and humidity (the equilibrium moisture of Simard 1968) plus the
 *    rain of the day before, the live fuels a constant
 *  - rate of spread: Rothermel (1972) with the weighting of Albini (1976) for dead and live fuels in size classes:
 *    reaction intensity, propagating flux, the heat of preignition, and the wind and slope factors; the wind and the
 *    slope combined as vectors into the direction and rate of the head fire, and an effective wind speed
 *  - shape: an ellipse (the length to breadth ratio of Anderson 1983 from the effective wind), so the rate in any
 *    direction follows from the head rate and the angle to the head (rate = head (1 - e) / (1 - e cos angle))
 *  - arrival: the earliest arrival time from the ignitions over a 16 neighbour stencil (also knight moves, so the shape
 *    is not an octagon), solved as shortest paths in time; the weather is a sequence of frames (wind east and north at
 *    a height, temperature, humidity, rain) and a step from a cell uses the frame of the moment the fire leaves it, so
 *    a wind that turns over the day turns the fire (a forecast, or winds from FastWind for every frame)
 *  - crowns and embers (crownember.h), when asked for: trees that burn from the ground up, and new fires ahead of the
 *    front. Where embers land is chance, so a run can be repeated: the arrival is then the middle one of the runs, with the
 *    share of the runs in which a cell burns
 *  - fire behaviour: the head rate of spread, the intensity of the fire front (Byram, kW/m) and the flame length
 *    (Byram 1959) where and when the fire arrives
 * Units: SI outside (m, m/s, deg C, %, mm, minutes), the empirical relations of Rothermel inside in their own units.
 */

#include <vector>
#include <queue>
#include <cmath>
#include <algorithm>
#include <limits>
#include <string>
#include "../grid.h"
#include "crownember.h"

namespace fhalg
{

// a fuel model: loads (lb/ft2) of the dead 1, 10 and 100 hour classes and the live herbaceous and woody fuels, the
// surface to volume ratios (1/ft) of the 1 hour and live classes, the depth of the bed (ft), the moisture of extinction
// of the dead fuels (fraction) and the heat content (BTU/lb)
struct FuelModel
{
    std::string name;
    int code = 0;              // Scott and Burgan number (101 GR1 ... 204 SB4), 0: none
    double w1 = 0, w10 = 0, w100 = 0, wherb = 0, wwood = 0;
    double s1 = 2000, sherb = 1500, swood = 1500;
    double depth = 1.0, mx = 0.25, heat = 8000.0;
    double waf = 0.4;          // wind adjustment factor: the wind at mid flame height over the wind at 6.1 m
    bool dynamic = false;      // the herbaceous load cures into dead fuel (Scott and Burgan dynamic models)
    bool Burns() const { return w1 + w10 + w100 + wherb + wwood > 0.0 && depth > 0.0; }
};

// the 40 standard fuel models of Scott and Burgan (2005), loads in tons per acre as in their table (converted below): grass,
// grass and shrub, shrub, timber with an understory, timber litter, and slash and blowdown. waf: the wind at mid flame
// height of a bed in the open (Albini and Baughman 1979), less for TU1 and TU5 under their trees
inline const std::vector<FuelModel> & ScottBurganModels()
{
    // id, code, 1h, 10h, 100h, herb, woody t/ac, SAV 1h, herb, woody 1/ft, depth ft, Mx %, dynamic, WAF, heat BTU/lb
    struct Row { const char * id; int code; double w1, w10, w100, wh, ww, s1, sh, sw, depth, mx; bool dyn; double waf; double heat = 8000.0; };
    static const Row rows[] = {
        {"GR1",101,0.1,0,0,0.3,0,2200,2000,1500,0.4,15,true,0.31},
        {"GR2",102,0.1,0,0,1,0,2000,1800,1500,1,15,true,0.36},
        {"GR3",103,0.1,0.4,0,1.5,0,1500,1300,1500,2,30,true,0.42},
        {"GR4",104,0.25,0,0,1.9,0,2000,1800,1500,2,15,true,0.42},
        {"GR5",105,0.4,0,0,2.5,0,1800,1600,1500,1.5,40,true,0.39},
        {"GR6",106,0.1,0,0,3.4,0,2200,2000,1500,1.5,40,true,0.39,9000},
        {"GR7",107,1,0,0,5.4,0,2000,1800,1500,3,15,true,0.46},
        {"GR8",108,0.5,1,0,7.3,0,1500,1300,1500,4,30,true,0.49},
        {"GR9",109,1,1,0,9,0,1800,1600,1500,5,40,true,0.52},
        {"GS1",121,0.2,0,0,0.5,0.65,2000,1800,1800,0.9,15,true,0.35},
        {"GS2",122,0.5,0.5,0,0.6,1,2000,1800,1800,1.5,15,true,0.39},
        {"GS3",123,0.3,0.25,0,1.45,1.25,1800,1600,1600,1.8,40,true,0.41},
        {"GS4",124,1.9,0.3,0.1,3.4,7.1,1800,1600,1600,2.1,40,true,0.42},
        {"SH1",141,0.25,0.25,0,0.15,1.3,2000,1800,1600,1,15,true,0.36},
        {"SH2",142,1.35,2.4,0.75,0,3.85,2000,1800,1600,1,15,false,0.36},
        {"SH3",143,0.45,3,0,0,6.2,1600,1800,1400,2.4,40,false,0.44},
        {"SH4",144,0.85,1.15,0.2,0,2.55,2000,1800,1600,3,30,false,0.46},
        {"SH5",145,3.6,2.1,0,0,2.9,750,1800,1600,6,15,false,0.55},
        {"SH6",146,2.9,1.45,0,0,1.4,750,1800,1600,2,30,false,0.42},
        {"SH7",147,3.5,5.3,2.2,0,3.4,750,1800,1600,6,15,false,0.55},
        {"SH8",148,2.05,3.4,0.85,0,4.35,750,1800,1600,3,40,false,0.46},
        {"SH9",149,4.5,2.45,0,1.55,7,750,1800,1500,4.4,40,true,0.50},
        {"TU1",161,0.2,0.9,1.5,0.2,0.9,2000,1800,1600,0.6,20,true,0.20},
        {"TU2",162,0.95,1.8,1.25,0,0.2,2000,1800,1600,1,30,false,0.36},
        {"TU3",163,1.1,0.15,0.25,0.65,1.1,1800,1600,1400,1.3,30,true,0.38},
        {"TU4",164,4.5,0,0,0,2,2300,1800,2000,0.5,12,false,0.32},
        {"TU5",165,4,4,3,0,3,1500,1800,750,1,25,false,0.33},
        {"TL1",181,1,2.2,3.6,0,0,2000,1800,1600,0.2,30,false,0.28},
        {"TL2",182,1.4,2.3,2.2,0,0,2000,1800,1600,0.2,25,false,0.28},
        {"TL3",183,0.5,2.2,2.8,0,0,2000,1800,1600,0.3,20,false,0.29},
        {"TL4",184,0.5,1.5,4.2,0,0,2000,1800,1600,0.4,25,false,0.31},
        {"TL5",185,1.15,2.5,4.4,0,0,2000,1800,1600,0.6,25,false,0.33},
        {"TL6",186,2.4,1.2,1.2,0,0,2000,1800,1600,0.3,25,false,0.29},
        {"TL7",187,0.3,1.4,8.1,0,0,2000,1800,1600,0.4,25,false,0.31},
        {"TL8",188,5.8,1.4,1.1,0,0,1800,1800,1600,0.3,35,false,0.29},
        {"TL9",189,6.65,3.3,4.15,0,0,1800,1800,1600,0.6,35,false,0.33},
        {"SB1",201,1.5,3,11,0,0,2000,1800,1600,1,25,false,0.36},
        {"SB2",202,4.5,4.25,4,0,0,2000,1800,1600,1,25,false,0.36},
        {"SB3",203,5.5,2.75,3,0,0,2000,1800,1600,1.2,25,false,0.38},
        {"SB4",204,5.25,3.5,5.25,0,0,2000,1800,1600,2.7,25,false,0.45}};
    static const std::vector<FuelModel> models = []()
    {
        const double k = 2000.0 / 43560.0;                // t/ac to lb/ft2
        std::vector<FuelModel> v;
        for(const Row & r : rows)
        {
            FuelModel f;
            f.name = r.id;
            f.code = r.code;
            f.w1 = r.w1 * k; f.w10 = r.w10 * k; f.w100 = r.w100 * k; f.wherb = r.wh * k; f.wwood = r.ww * k;
            f.s1 = r.s1; f.sherb = r.sh; f.swood = r.sw; f.depth = r.depth; f.mx = r.mx / 100.0; f.dynamic = r.dyn; f.waf = r.waf; f.heat = r.heat;
            v.push_back(f);
        }
        return v;
    }();
    return models;
}

// ground that does not burn
inline const FuelModel & NoFuel()
{
    static const FuelModel none = []() { FuelModel f; f.name = "NB"; return f; }();
    return none;
}

// a fuel model by its name (GR2) or its code (102); no fuel for others
inline const FuelModel & ScottBurgan(const std::string & id)
{
    for(const FuelModel & f : ScottBurganModels()) if(f.name == id) return f;
    return NoFuel();
}

inline const FuelModel & ScottBurgan(int code)
{
    static const std::vector<const FuelModel *> by_code = []()
    {
        std::vector<const FuelModel *> v(256,&NoFuel());
        for(const FuelModel & f : ScottBurganModels()) v[(size_t)(f.code)] = &f;
        return v;
    }();
    return code >= 0 && code < (int)(by_code.size())? *by_code[(size_t)(code)] : NoFuel();
}

// the climate of a place for the choice of a fuel model: annual precipitation (mm), mean temperature (C), and whether
// the summer is dry (the 3 driest months together below 10 % of the year while it is warm: a Mediterranean climate);
// NaN: not known (the middle choice)
struct FuelClimate { double precip = NAN, temp = NAN; bool dry_summer = false; };

inline FuelClimate FuelClimateOf(const double prec[12], const double tavg[12])
{
    FuelClimate c;
    double p = 0, t = 0;
    int n = 0;
    for(int m = 0; m < 12; m++) if(std::isfinite(prec[m]) && std::isfinite(tavg[m])) { p += prec[m]; t += tavg[m]; n++; }
    if(n < 12) return c;
    c.precip = p;
    c.temp = t / 12.0;
    // the 3 warmest months: little of the rain of the year falls in them
    int idx[12];
    for(int m = 0; m < 12; m++) idx[m] = m;
    std::sort(idx,idx + 12,[&](int a, int b) { return tavg[a] > tavg[b]; });
    double warm = prec[idx[0]] + prec[idx[1]] + prec[idx[2]];
    c.dry_summer = p > 200.0 && warm < 0.1 * p && tavg[idx[0]] > 18.0;
    return c;
}

// the fuel model of a land cover class (ESA WorldCover) in a climate: a crosswalk in the way of LANDFIRE and the global
// fuel maps (Pettinari and Chuvieco 2016): grass loads grow with the rain, Mediterranean shrubland is chaparral, boreal
// forest has a heavy understory, warm and dry forests a needle litter, wet forests a light broadleaf litter
inline std::string FuelIdOf(int cls, const FuelClimate & k)
{
    double p = k.precip, t = k.temp;
    bool known = std::isfinite(p) && std::isfinite(t);
    switch(cls)
    {
        case 30:                                         // grassland
            if(!known) return "GR2";
            return p < 350? "GR1" : (p < 700? "GR2" : (p < 1200? "GR4" : "GR7"));
        case 40: return known && p > 700? "GR2" : "GR1"; //(cropland: stubble)
        case 20:                                         // shrubland
            if(!known) return "SH2";
            if(k.dry_summer) return "SH5";
            return p < 300? "GS1" : (p < 500? "SH1" : (p < 1000? "SH2" : "SH7"));
        case 10:                                         // tree cover
            if(!known) return "TU1";
            if(t < 3.0) return "TU5";
            if(k.dry_summer) return "TL8";
            if(t > 20.0) return p > 1500? "TL2" : "TU1";
            return p < 700? "TU1" : "TL3";
        case 95: return "TL2";                           // mangroves: wet broadleaf litter
        case 90: return "GR4";                           // herbaceous wetland: tall grass, often wet
        default: return "NB";
    }
}

inline const FuelModel & FuelOfLandCover(int cls, const FuelClimate & k = FuelClimate()) { return ScottBurgan(FuelIdOf(cls,k)); }

// the default flammability of the classes (FastWildfire), to scale the loads by a flammability map
inline double DefaultFlammability(int cls)
{
    switch(cls) { case 10: return 0.80; case 95: return 0.30; case 20: return 0.70; case 30: return 0.60; case 40: return 0.20; case 90: return 0.05; default: return 0.0; }
}

// the equilibrium moisture content of dead fine fuels (%) from the temperature (C) and relative humidity (%)
inline double EquilibriumMoisture(double tc, double rh)
{
    double tf = tc * 9.0 / 5.0 + 32.0;
    rh = std::clamp(rh,1.0,100.0);
    double m;
    if(rh < 10.0) m = 0.03229 + 0.281073 * rh - 0.000578 * rh * tf;
    else if(rh < 50.0) m = 2.22749 + 0.160107 * rh - 0.01478 * tf;
    else m = 21.0606 + 0.005565 * rh * rh - 0.00035 * rh * tf - 0.483199 * rh;
    return std::max(1.0,m);
}

struct FireMoisture { double m1 = 0.06, m10 = 0.07, m100 = 0.08, herb = 1.0, wood = 1.0; };     // fractions

// the moisture of the live herbaceous fuel of a curing (0 green .. 1 cured; Scott and Burgan: 120 % green, 30 % cured)
inline double HerbMoistureOfCuring(double curing) { return 1.2 - 0.9 * std::clamp(curing,0.0,1.0); }

// the moisture of the dead fuels from the weather: equilibrium moisture, the rain of the day before (mm) adds to it
inline FireMoisture MoistureOf(double tc, double rh, double rain24, double live, double curing = NAN)
{
    FireMoisture m;
    double e = EquilibriumMoisture(tc,rh) / 100.0;
    double wet = std::min(0.30,0.03 * std::max(0.0,rain24));
    m.m1 = std::min(0.60,e + wet);
    m.m10 = std::min(0.60,e + 0.01 + wet * 0.8);
    m.m100 = std::min(0.60,e + 0.02 + wet * 0.5);
    m.herb = m.wood = std::max(0.3,live / 100.0);
    if(std::isfinite(curing)) m.herb = HerbMoistureOfCuring(curing);
    return m;
}

// the behaviour of a fuel: the rate of the head fire without wind and slope (ft/min), the factors of the wind and the
// slope, and what the intensity needs
struct FuelBehaviour
{
    bool burns = false;
    double r0 = 0.0;             // ft/min, no wind, no slope
    double ir = 0.0;             // reaction intensity BTU/ft2/min
    double sigma = 0.0, beta_ratio = 0.0, beta = 0.0;
    double C = 0, B = 0, E = 0;  // wind factor phi_w = C U^B (beta/beta_op)^-E, U in ft/min
    double tr = 0.0;             // residence time (min)
};

inline FuelBehaviour Rothermel(const FuelModel & f, const FireMoisture & mo, double load_scale = 1.0)
{
    FuelBehaviour b;
    if(!f.Burns() || load_scale <= 0.0) return b;
    const double rho_p = 32.0, st = 0.0555, se = 0.010;
    struct P { double w, s, m; bool live; };
    // dynamic models: the cured part of the herbs is dead fuel, with the moisture of the 1 hour class; the curing
    // follows from the herb moisture, 120 % green to 30 % cured
    double cured = f.dynamic? std::clamp((1.2 - mo.herb) / 0.9,0.0,1.0) : 0.0;
    std::vector<P> p = {{f.w1 * load_scale,f.s1,mo.m1,false},{f.w10 * load_scale,109.0,mo.m10,false},{f.w100 * load_scale,30.0,mo.m100,false},
                        {f.wherb * load_scale * (1.0 - cured),f.sherb,mo.herb,true},{f.wwood * load_scale,f.swood,mo.wood,true},
                        {f.wherb * load_scale * cured,f.sherb,mo.m1,false}};
    double A[2] = {0,0}, sig[2] = {0,0}, wn[2] = {0,0}, mf[2] = {0,0}, qsum[2] = {0,0}, wsum = 0;
    for(const P & q : p) if(q.w > 0) { A[q.live] += q.s * q.w / rho_p; wsum += q.w; }
    if(A[0] + A[1] <= 0) return b;
    // the net load of a particle counts with the surface of all particles of its size class (Albini 1976), so cured herbs and
    // twigs of one class add up
    auto size_class = [](double s) { return s >= 1200? 0 : s >= 192? 1 : s >= 96? 2 : s >= 48? 3 : s >= 16? 4 : 5; };
    double class_area[2][6] = {};
    for(const P & q : p) if(q.w > 0) class_area[q.live][size_class(q.s)] += q.s * q.w / rho_p;
    for(const P & q : p)
    {
        if(q.w <= 0) continue;
        int i = q.live;
        double fij = q.s * q.w / rho_p / A[i];
        sig[i] += fij * q.s;
        wn[i] += class_area[i][size_class(q.s)] / A[i] * q.w * (1.0 - st);
        mf[i] += fij * q.m;
        qsum[i] += fij * std::exp(-138.0 / q.s) * (250.0 + 1116.0 * q.m);
    }
    double fi[2] = {A[0] / (A[0] + A[1]),A[1] / (A[0] + A[1])};
    double sigma = fi[0] * sig[0] + fi[1] * sig[1];
    double rho_b = wsum / f.depth, beta = rho_b / rho_p, beta_op = 3.348 * std::pow(sigma,-0.8189), ratio = beta / beta_op;
    double gmax = std::pow(sigma,1.5) / (495.0 + 0.0594 * std::pow(sigma,1.5)), aa = 133.0 * std::pow(sigma,-0.7913);
    double gamma = gmax * std::pow(ratio,aa) * std::exp(aa * (1.0 - ratio));
    // the moisture of extinction of the live fuels from the dead and live fine fuels
    double mx_live = f.mx;
    if(A[1] > 0)
    {
        double dead = 0, live = 0, dm = 0, dw = 0;
        for(const P & q : p) if(q.w > 0) { if(q.live) live += q.w * std::exp(-500.0 / q.s); else { double e = q.w * std::exp(-138.0 / q.s); dead += e; dm += e * q.m; dw += e; } }
        double mfd = dw > 0? dm / dw : 0.0;
        if(live > 0) mx_live = std::max(f.mx,2.9 * dead / live * (1.0 - mfd / f.mx) - 0.226);
    }
    auto damp = [](double m, double mx) { if(m >= mx) return 0.0; double r = m / std::max(1e-6,mx); return std::max(0.0,1.0 - 2.59 * r + 5.11 * r * r - 3.52 * r * r * r); };
    double eta_s = std::min(1.0,0.174 * std::pow(se,-0.19));
    double ir = gamma * f.heat * eta_s * (wn[0] * damp(mf[0],f.mx) + (A[1] > 0? wn[1] * damp(mf[1],mx_live) : 0.0));
    double xi = std::exp((0.792 + 0.681 * std::sqrt(sigma)) * (beta + 0.1)) / (192.0 + 0.2595 * sigma);
    double heat_sink = rho_b * (fi[0] * qsum[0] + fi[1] * qsum[1]);
    if(!(ir > 1e-9) || heat_sink <= 0) return b;
    b.burns = true;
    b.r0 = ir * xi / heat_sink;
    b.ir = ir;
    b.sigma = sigma;
    b.beta = beta;
    b.beta_ratio = ratio;
    b.C = 7.47 * std::exp(-0.133 * std::pow(sigma,0.55));
    b.B = 0.02526 * std::pow(sigma,0.54);
    b.E = 0.715 * std::exp(-3.59e-4 * sigma);
    b.tr = 384.0 / sigma;
    return b;
}

// the head fire of a fuel with a mid flame wind (m/s) towards a direction (radians clockwise from the north) on a
// slope (tangent) that rises towards a direction: rate (m/min), direction of the head, eccentricity of the ellipse
struct HeadFire { double rate = 0.0, dir = 0.0, ecc = 0.0, intensity = 0.0, flame = 0.0; int crown = 0; };

// the eccentricity of an ellipse of a length over its width (1 .. 8)
inline double EccentricityOf(double length_to_width)
{
    double lw = std::clamp(length_to_width,1.0,8.0);
    return std::sqrt(lw * lw - 1.0) / lw;
}

constexpr double WIND_6M = 0.893;                          // the wind at 20 ft over the wind at 10 m (log profile, z0 0.1 m)

// the crowns over a fire on the ground: the fire becomes faster and more intense where they burn. The flames of a crown
// fire: Thomas (1963)
inline void BurnCrowns(HeadFire & h, const Canopy & c, double foliar, double wind10, double wind_to, double m1)
{
    if(!c.Burns() || h.rate <= 0.0 || h.intensity < CrownIgnitionIntensity(c.base,foliar)) return;
    CrownFire f = CrownFireOf(c,wind10,m1);
    double heat = 60.0 * h.intensity / h.rate;                              // kJ/m2 of the fuel on the ground
    if(f.rate > h.rate)
    {
        h.rate = f.rate;
        h.dir = wind_to;
        h.ecc = EccentricityOf(1.0 + 0.125 * WIND_6M * wind10 * 2.236936);   // Rothermel 1991: the wind at 20 ft in miles per hour
    }
    h.intensity = (heat + CROWN_HEAT * c.density * c.depth * f.part) * h.rate / 60.0;
    h.flame = std::max(h.flame,0.0266 * std::pow(h.intensity,2.0 / 3.0));
    h.crown = f.active? 2 : 1;
}

inline HeadFire HeadOf(const FuelBehaviour & b, double wind_ms, double wind_to, double tan_slope, double upslope_to)
{
    HeadFire h;
    if(!b.burns || b.r0 <= 0) return h;
    double U = std::max(0.0,wind_ms) * 196.85;                              // ft/min
    U = std::min(U,0.9 * b.ir);                                             // the wind limit of Rothermel
    double pw = U > 0? b.C * std::pow(U,b.B) * std::pow(b.beta_ratio,-b.E) : 0.0;
    double ps = 5.275 * std::pow(b.beta,-0.3) * tan_slope * tan_slope;
    // the wind and slope factors as vectors
    double x = pw * std::sin(wind_to) + ps * std::sin(upslope_to), y = pw * std::cos(wind_to) + ps * std::cos(upslope_to);
    double phi = std::hypot(x,y);
    h.dir = phi > 0? std::atan2(x,y) : wind_to;
    double r = b.r0 * (1.0 + phi);                                          // ft/min
    // the effective wind speed: the wind that alone would give phi
    double ue = phi > 0 && b.C > 0? std::pow(phi * std::pow(b.beta_ratio,b.E) / b.C,1.0 / b.B) : 0.0;  // ft/min
    double mph = ue / 88.0;
    // Anderson's coefficients for miles per hour, as in Behave (0.2566 and 0.1548 are those for metres per second)
    h.ecc = EccentricityOf(0.936 * std::exp(0.1147 * mph) + 0.461 * std::exp(-0.0692 * mph) - 0.397);
    h.rate = r * 0.3048;                                                    // m/min
    double ib = b.ir * b.tr * r / 60.0;                                     // BTU/ft/s
    h.intensity = ib * 3.4613;                                              // kW/m
    h.flame = 0.45 * std::pow(std::max(0.0,ib),0.46) * 0.3048;             // m
    return h;
}

// the rate (m/min) towards a direction, of a head fire
inline double RateTowards(const HeadFire & h, double dir)
{
    if(h.rate <= 0) return 0.0;
    double c = std::cos(dir - h.dir);
    return h.rate * (1.0 - h.ecc) / (1.0 - h.ecc * c);
}

// a moment of the weather: the wind east and north (m/s at the height of the inputs), temperature (C), humidity (%),
// rain of the day before (mm); null grids take the defaults
struct FireWeather
{
    double time = 0.0;                    // minutes from the start
    const Grid * u = nullptr, * v = nullptr, * temp = nullptr, * rh = nullptr, * rain24 = nullptr;
    double u0 = 0.0, v0 = 0.0, temp0 = 25.0, rh0 = 30.0, rain0 = 0.0;
};

struct FireOptions
{
    double duration = 360.0;              // minutes
    double wind_height = 10.0;            // m, of the wind of the weather (to 6.1 m by the log profile, then the WAF)
    double live_moisture = 100.0;         // % (woody; and herbs when the curing is not known)
    double curing = NAN;                  // 0..1 of the herbs (NaN: from live_moisture)
    bool knight_moves = true;
    // crowns and embers (crownember.h)
    bool crowns = false;                  // trees may burn as well
    double foliar_moisture = 100.0;       // % of their needles and leaves
    Canopy trees = {2.0,0.1,10.0};        // of the tree cover, where there are no maps of the canopy
    double embers = 0.0;                  // per hectare that burns, those that still glow when they land (0: none)
    double ember_intensity = 1000.0;      // kW/m: a weaker fire does not lift embers
    double ember_delay = 5.0;             // minutes until a landed ember is a spreading fire
    int runs = 1;                         // with embers: how often the fire is repeated
    unsigned seed = 1;
};

struct FireResult
{
    Grid arrival;                         // minutes (NaN: not reached)
    Grid rate, intensity, flame, direction, fuel;   // m/min, kW/m, m, degrees the head goes to, Scott and Burgan code
    Grid crown;                           // 0 the ground, 1 single trees, 2 from crown to crown
    Grid share;                           // the share of the runs in which a cell burns (0..1)
    size_t burned = 0, spots = 0;         // cells; new fires by embers (the first run)
};

// the fuels of the cells: the climate of every cell (optional grids of the annual precipitation, mean temperature and
// dry summer 0/1) picks the fuel model of its land cover; fuel: a grid of Scott and Burgan codes instead (101 .. 204)
struct FireFuels { const Grid * precip = nullptr, * temp = nullptr, * dry_summer = nullptr, * codes = nullptr, * curing = nullptr;
    // maps of the canopy: the height of its base (m), its density (kg/m3) and the height of the trees (m)
    const Grid * canopy_base = nullptr, * canopy_density = nullptr, * canopy_height = nullptr;
};

// the spread from ignition cells; landcover: WorldCover codes; flammability (optional): 0..1 per cell
inline FireResult FireSpread(const Grid & dem, const Grid & landcover, const Grid * flammability, const std::vector<FireWeather> & weather,
                             const std::vector<std::pair<int,int>> & ignitions, const FireOptions & opt, const FireFuels & fuels = FireFuels())
{
    int R = dem.rows, C = dem.cols;
    size_t N = (size_t)(R) * C;
    FireResult out;
    out.arrival = dem.like(); out.rate = dem.like(); out.intensity = dem.like(); out.flame = dem.like(); out.direction = dem.like(); out.fuel = dem.like(0.0f);
    out.crown = dem.like(); out.share = dem.like(0.0f);
    // the fuel of every cell, and its scale
    std::vector<FuelModel> fm(N);
    std::vector<double> scale(N,0.0);
    for(size_t i = 0; i < N; i++)
    {
        float lc = landcover.v[i];
        if(!std::isfinite(lc) || !std::isfinite(dem.v[i])) continue;
        int cls = (int)(std::lround(lc));
        auto at = [&](const Grid * g) { return g && i < g->v.size()? (double)(g->v[i]) : NAN; };
        if(fuels.codes && std::isfinite(at(fuels.codes))) fm[i] = ScottBurgan((int)(std::lround(at(fuels.codes))));
        else
        {
            FuelClimate k;
            k.precip = at(fuels.precip); k.temp = at(fuels.temp); k.dry_summer = at(fuels.dry_summer) > 0.5;
            fm[i] = FuelOfLandCover(cls,k);
        }
        if(!fm[i].Burns()) continue;
        double s = 1.0;
        if(flammability && std::isfinite(flammability->v[i]))
        {
            double d = DefaultFlammability(cls);
            s = d > 0? std::clamp((double)(flammability->v[i]) / d,0.0,3.0) : 0.0;
        }
        scale[i] = s;
        out.fuel.v[i] = s > 0? (float)(fm[i].code) : 0.0f;
    }
    // the crowns over every cell
    std::vector<Canopy> trees(opt.crowns? N : 0);
    for(size_t i = 0; i < trees.size(); i++)
    {
        auto at = [&](const Grid * g) { return g && i < g->v.size() && std::isfinite(g->v[i])? std::max(0.0,(double)(g->v[i])) : 0.0; };
        if(fuels.canopy_density) trees[i] = {at(fuels.canopy_base),at(fuels.canopy_density),fuels.canopy_height? std::max(0.0,at(fuels.canopy_height) - at(fuels.canopy_base)) : opt.trees.depth};
        else if(landcover.v[i] == 10.0f || landcover.v[i] == 95.0f) trees[i] = opt.trees;
    }
    // slope and upslope direction
    std::vector<float> tans(N,0.0f), up(N,0.0f);
    for(int r = 0; r < R; r++) for(int c = 0; c < C; c++)
    {
        double gx, gy;
        if(!Gradient(dem,r,c,gx,gy)) continue;
        size_t i = (size_t)(r) * C + c;
        tans[i] = (float)(std::hypot(gx,gy));
        up[i] = (float)(std::atan2(gx,gy));            // the direction the terrain rises to (clockwise from the north)
    }
    // the head fire of every cell for every weather frame, computed when first needed
    std::vector<FireWeather> ws = weather;
    if(ws.empty()) ws.push_back(FireWeather());
    std::sort(ws.begin(),ws.end(),[](const FireWeather & a, const FireWeather & b) { return a.time < b.time; });
    std::vector<std::vector<HeadFire>> heads(ws.size());
    std::vector<char> done(ws.size(),0);
    const double log_height = std::log(std::max(0.2,opt.wind_height) / 0.1);   // log profile, z0 0.1 m
    const double to6 = std::log(6.1 / 0.1) / log_height, to10 = std::log(10.0 / 0.1) / log_height;
    auto value = [](const Grid * g, size_t i, double d) { if(g == nullptr) return d; float x = g->v[i]; return std::isfinite(x)? (double)(x) : d; };
    auto frame_heads = [&](size_t k) -> const std::vector<HeadFire> &
    {
        if(done[k]) return heads[k];
        const FireWeather & w = ws[k];
        std::vector<HeadFire> & hv = heads[k];
        hv.assign(N,HeadFire());
        #pragma omp parallel for schedule(monotonic:dynamic,16)
        for(long long ii = 0; ii < (long long)(N); ii++)
        {
            size_t i = (size_t)(ii);
            if(scale[i] <= 0) continue;
            auto val = [&](const Grid * g, double d) { return value(g,i,d); };
            double u = val(w.u,w.u0), v = val(w.v,w.v0);
            double cur = fuels.curing && i < fuels.curing->v.size()? (double)(fuels.curing->v[i]) : opt.curing;
            FireMoisture mo = MoistureOf(val(w.temp,w.temp0),val(w.rh,w.rh0),val(w.rain24,w.rain0),opt.live_moisture,cur);
            FuelBehaviour b = Rothermel(fm[i],mo,scale[i]);
            double speed = std::hypot(u,v) * to6 * fm[i].waf;
            double to = std::atan2(u,v);                 // the direction the wind blows to
            hv[i] = HeadOf(b,speed,to,tans[i],up[i]);
            if(!trees.empty()) BurnCrowns(hv[i],trees[i],opt.foliar_moisture / 100.0,std::hypot(u,v) * to10,to,mo.m1);
        }
        done[k] = 1;
        return hv;
    };
    auto frame_at = [&](double t) { size_t k = 0; while(k + 1 < ws.size() && ws[k + 1].time <= t) k++; return k; };
    // shortest paths in time
    static const int DR[16] = {-1,-1,-1,0,0,1,1,1,-2,-2,-1,-1,1,1,2,2};
    static const int DC[16] = {-1,0,1,-1,1,-1,0,1,-1,1,-2,2,-2,2,-1,1};
    int nn = opt.knight_moves? 16 : 8;
    // the neighbours in the order of their direction: NEXT[k] are the two beside k
    int NEXT[16][2];
    {
        std::vector<int> o(nn);
        for(int k = 0; k < nn; k++) o[k] = k;
        std::sort(o.begin(),o.end(),[&](int a, int b) { return std::atan2(DR[a],DC[a]) < std::atan2(DR[b],DC[b]); });
        for(int k = 0; k < nn; k++) { NEXT[o[k]][0] = o[(k + 1) % nn]; NEXT[o[k]][1] = o[(k + nn - 1) % nn]; }
    }
    // the arrival at every cell, for one throw of the embers
    auto spread = [&](unsigned seed, size_t & spots)
    {
        std::vector<double> T(N,std::numeric_limits<double>::infinity());
        std::vector<char> by_ember(N,0);
        typedef std::pair<double,size_t> QE;
        std::priority_queue<QE,std::vector<QE>,std::greater<QE>> q;
        // the embers of a cell that burns: each lands somewhere ahead, and may start a fire there
        auto throw_embers = [&](size_t i, double t, const HeadFire & h)
        {
            const FireWeather & w = ws[frame_at(t)];
            double u = value(w.u,i,w.u0) * to10, v = value(w.v,i,w.v0) * to10, wind = std::hypot(u,v);
            if(wind < 0.5) return;
            EmberFlight f = EmberFlightOf(h.intensity,wind);
            EmberDice dice(seed,i);
            for(int n = dice.Poisson(opt.embers * dem.dx * dem.dy / 10000.0); n > 0; n--)
            {
                double along = std::exp(f.mean_log + f.sd_log * dice.Normal()), across = f.sd_across * dice.Normal(), luck = dice.Uniform();
                double east = (u * along + v * across) / wind, north = (v * along - u * across) / wind;
                int r = (int)(i / C) - (int)(std::lround(north / dem.dy)), c = (int)(i % C) + (int)(std::lround(east / dem.dx));
                if(!dem.in(r,c)) continue;
                size_t j = (size_t)(r) * C + c;
                double lands = t + along / wind / 60.0 + opt.ember_delay;
                if(j == i || scale[j] <= 0 || lands >= T[j]) continue;
                FireMoisture mo = MoistureOf(value(w.temp,j,w.temp0),value(w.rh,j,w.rh0),value(w.rain24,j,w.rain0),opt.live_moisture);
                if(luck > EmberIgnition(mo.m1,value(w.temp,j,w.temp0))) continue;
                T[j] = lands;
                by_ember[j] = 1;
                q.push({lands,j});
            }
        };
        for(auto & ig : ignitions)
        {
            if(!dem.in(ig.first,ig.second)) continue;
            size_t i = (size_t)(ig.first) * C + ig.second;
            if(scale[i] <= 0) continue;
            T[i] = 0.0;
            q.push({0.0,i});
        }
        while(!q.empty())
        {
            QE e = q.top();
            q.pop();
            size_t i = e.second;
            if(e.first > T[i]) continue;
            if(e.first > opt.duration) break;
            spots += by_ember[i];
            const std::vector<HeadFire> & hv = frame_heads(frame_at(e.first));
            const HeadFire & ha = hv[i];
            if(ha.rate <= 0) continue;
            int r = (int)(i / C), c = (int)(i % C);
            for(int k = 0; k < nn; k++)
            {
                int rr = r + DR[k], cc = c + DC[k];
                if(!dem.in(rr,cc)) continue;
                size_t j = (size_t)(rr) * C + cc;
                if(scale[j] <= 0) continue;
                // a knight move needs the two cells it passes to burn
                if(k >= 8)
                {
                    int ar = r + (std::abs(DR[k]) == 2? DR[k] / 2 : 0), ac = c + (std::abs(DC[k]) == 2? DC[k] / 2 : 0);
                    int br = r + (std::abs(DR[k]) == 2? DR[k] / 2 : DR[k]), bc = c + (std::abs(DC[k]) == 2? DC[k] / 2 : DC[k]);
                    if(scale[(size_t)(ar) * C + ac] <= 0 || scale[(size_t)(br) * C + bc] <= 0) continue;
                }
                double dx = DC[k] * dem.dx, dy = -DR[k] * dem.dy;
                double dist = std::hypot(dx,dy);
                double dir = std::atan2(dx,dy);
                // the slope along the step lengthens the path
                double dz = std::isfinite(dem.v[j]) && std::isfinite(dem.v[i])? dem.v[j] - dem.v[i] : 0.0;
                double len = std::hypot(dist,dz);
                double ra = RateTowards(ha,dir), rb = RateTowards(hv[j],dir);
                if(ra <= 0 || rb <= 0) continue;
                double t = e.first + 0.5 * len * (1.0 / ra + 1.0 / rb);
                // the front between this cell and the next one on the stencil of j: the fire may come from any point between them
                for(int side = 0; side < 2; side++)
                {
                    int m = NEXT[k][side];
                    if(m >= nn) continue;
                    int r2 = rr - DR[m], c2 = cc - DC[m];
                    if(!dem.in(r2,c2)) continue;
                    size_t i2 = (size_t)(r2) * C + c2;
                    if(!(T[i2] <= opt.duration) || scale[i2] <= 0 || T[i2] > e.first + 1e-9) continue;
                    for(int s = 1; s < 8; s++)
                    {
                        double l = s / 8.0;
                        double vx = (1.0 - l) * dx + l * DC[m] * dem.dx, vy = (1.0 - l) * dy - l * DR[m] * dem.dy;
                        double way = std::atan2(vx,vy), rate = RateTowards(hv[j],way);
                        if(rate <= 0) continue;
                        t = std::min(t,(1.0 - l) * e.first + l * T[i2] + std::hypot(vx,vy) / rate);
                    }
                }
                if(t < T[j]) { T[j] = t; by_ember[j] = 0; q.push({t,j}); }
            }
            if(opt.embers > 0.0 && ha.intensity >= opt.ember_intensity) throw_embers(i,e.first,ha);
        }
        return T;
    };
    const int runs = opt.embers > 0.0? std::max(1,opt.runs) : 1;
    std::vector<std::vector<double>> all;
    for(int k = 0; k < runs; k++)
    {
        size_t spots = 0;
        all.push_back(spread(opt.seed + (unsigned)(k),spots));
        if(k == 0) out.spots = spots;
    }
    std::vector<double> T(N), one(all.size());
    for(size_t i = 0; i < N; i++)
    {
        for(size_t k = 0; k < one.size(); k++) { one[k] = all[k][i]; if(one[k] <= opt.duration) out.share.v[i] += 1.0f / (float)(runs); }
        // the middle one of the runs: a cell that burns in fewer than half of them is not reached
        auto middle = one.begin() + (long)((one.size() - 1) / 2);
        std::nth_element(one.begin(),middle,one.end());
        T[i] = *middle;
    }
    // the behaviour where and when the fire arrives
    for(size_t i = 0; i < N; i++)
    {
        if(!(T[i] <= opt.duration)) continue;
        const HeadFire & h = frame_heads(frame_at(T[i]))[i];
        out.arrival.v[i] = (float)(T[i]);
        out.rate.v[i] = (float)(h.rate);
        out.intensity.v[i] = (float)(h.intensity);
        out.flame.v[i] = (float)(h.flame);
        out.crown.v[i] = (float)(h.crown);
        double d = h.dir * 180.0 / 3.14159265358979;
        out.direction.v[i] = (float)(d < 0? d + 360.0 : d);
        out.burned++;
    }
    return out;
}

}

#endif
