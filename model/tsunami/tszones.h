#ifndef TSZONES_H
#define TSZONES_H

/*
 * Earthquake tsunamis for a return period, anywhere: a screening-level probabilistic source model.
 *
 *  - The subduction zones of the world (the large tsunamigenic earthquakes): their trench as a line, the general
 *    direction they dip to, dip, depth of the centroid of large events, the rate of convergence, the share of it that
 *    is released in earthquakes (seismic coupling) and the largest magnitude. Rounded values from the literature
 *    (Bird 2003, Berryman et al. 2015 GEM, Scholz and Campos 2012, Davies et al. 2018 PTHA18), meant for screening.
 *  - The rate of earthquakes of a zone: a Gutenberg-Richter law (b = 1) truncated at the largest magnitude, whose
 *    total moment rate equals the moment the plates accumulate: mu L W v c (W from 5 km to the bottom of the
 *    interface at the dip). N(>= m) = a (10^(-b m) - 10^(-b Mmax)), a = Mdot (1.5 - b) / (b 10^(9.05 + (1.5 - b) Mmax)).
 *  - An event of magnitude m somewhere on a zone reaches a place when its rupture is within L(m)/2 plus the distance
 *    of the place to the zone along the trench of the place's nearest point: the share (L(m) + 2 D) / Lzone of the
 *    events of the zone (at most 1).
 *  - The height of the tsunami at the coast of the place from an event of magnitude m at a distance R (km): Abe's
 *    relation log10 H = m - log10 R - 5.55 (R at least 100 km). The rate of exceeding a height is the sum over the
 *    zones; the height of a return period is where that rate is 1/T, and its scenario is the zone that contributes
 *    most, with the magnitude that gives that height, at the nearest point of the zone, on the strike of the trench
 *    there. That scenario is then simulated (tsmodel.h): the height here only chooses it.
 *
 * Zones further than max_km (1500 km by default) are left out: a far-field tsunami (from across an ocean) needs a
 * model of the whole ocean, and the distance on the sphere does not know about land in between (a zone across a
 * continent would count otherwise).
 */

#include "tssource.h"
#include <vector>
#include <string>
#include <cmath>
#include <algorithm>
#include <cstdio>

namespace ts
{

struct Zone
{
    std::string name;
    std::vector<std::pair<double,double>> trace;   // lon, lat along the trench
    double dip_dir = 0.0;       // the general direction the interface dips to (degrees from north)
    double dip = 15.0;          // degrees
    double depth_km = 20.0;     // the centroid of large events
    double conv_mm = 50.0;      // convergence rate, mm/yr
    double coupling = 0.5;      // the share of it released in earthquakes
    double mmax = 9.0;
    double rake = 90.0;
};

inline const std::vector<Zone> & Zones()
{
    static const std::vector<Zone> z = {
        {"Japan Trench",{{144.0,41.0},{143.9,39.5},{144.2,38.0},{143.5,36.5},{142.0,35.0}},270,15,20,83,0.7,9.1},
        {"Kuril-Kamchatka",{{163.5,56.0},{161.5,53.0},{157.5,50.0},{152.0,46.0},{147.5,42.5},{145.5,41.5}},315,18,20,80,0.6,9.0},
        {"Nankai Trough",{{138.5,34.3},{136.5,33.3},{135.0,32.8},{133.0,32.3},{132.0,31.5}},330,12,15,45,0.8,9.0},
        {"Ryukyu Trench",{{131.5,30.5},{129.5,28.0},{127.5,25.5},{125.0,24.0},{122.5,23.5}},315,15,20,60,0.2,8.5},
        {"Izu-Bonin Trench",{{142.0,34.0},{142.5,31.0},{143.0,28.0},{142.8,25.0}},270,15,20,50,0.2,8.5},
        {"Mariana Trench",{{142.8,24.0},{146.5,20.0},{147.5,16.0},{146.0,12.5},{143.0,11.0}},270,15,20,30,0.1,8.3},
        {"Manila Trench",{{120.0,21.5},{119.6,19.5},{119.5,17.0},{119.8,15.0}},90,15,20,60,0.5,8.8},
        {"Philippine Trench",{{127.0,13.0},{126.9,10.0},{126.8,7.0},{126.5,5.0}},270,20,20,70,0.3,8.5},
        {"Sunda (Sumatra-Andaman)",{{92.5,14.0},{92.0,10.0},{93.5,6.0},{95.5,3.0},{97.5,0.5},{99.5,-2.5},{101.5,-4.5},{103.5,-6.5}},45,12,20,50,0.6,9.2},
        {"Sunda (Java)",{{104.5,-7.0},{107.0,-8.8},{110.0,-9.8},{113.0,-10.3},{116.0,-10.8},{119.0,-11.0}},0,15,20,65,0.3,8.8},
        {"Makran",{{57.0,24.5},{60.0,24.8},{63.0,24.8},{66.0,24.8}},0,8,20,20,0.4,8.8},
        {"Hellenic Arc",{{20.5,38.0},{21.0,36.5},{23.0,35.0},{25.5,34.2},{28.0,35.0}},10,15,20,35,0.1,8.5},
        {"Calabrian Arc",{{16.5,39.0},{17.5,38.0},{16.5,36.8},{15.5,36.6}},300,15,15,5,0.5,8.0},
        {"Gulf of Cadiz (1755 type)",{{-12.0,37.0},{-10.5,36.0},{-9.0,35.5}},0,30,15,5,1.0,8.7},
        {"Alaska-Aleutian",{{-150.0,57.5},{-155.0,55.5},{-160.0,54.0},{-165.0,52.5},{-170.0,51.5},{-175.0,51.0},{180.0,50.8},{175.0,51.5},{170.0,53.0}},340,12,20,55,0.6,9.2},
        {"Cascadia",{{-124.5,48.5},{-125.0,46.5},{-124.8,44.0},{-124.7,42.0},{-124.5,40.5}},80,12,15,40,0.7,9.0},
        {"Mexico",{{-105.5,19.5},{-103.0,17.8},{-100.0,16.5},{-97.0,15.5},{-94.5,14.8}},30,15,20,60,0.5,8.6},
        {"Central America",{{-93.0,14.0},{-90.5,13.0},{-88.0,12.0},{-86.0,10.5},{-85.0,9.0},{-83.5,7.5}},40,20,20,75,0.3,8.4},
        {"Colombia-Ecuador",{{-78.5,5.5},{-79.0,3.0},{-80.5,0.5},{-81.2,-2.0}},100,15,20,55,0.6,8.8},
        {"Peru",{{-81.5,-4.0},{-81.0,-7.0},{-79.5,-10.0},{-77.5,-12.5},{-75.5,-15.0},{-72.5,-17.0},{-71.5,-18.3}},60,15,20,65,0.6,9.0},
        {"Chile",{{-71.5,-19.0},{-71.3,-23.0},{-71.8,-27.0},{-72.3,-31.0},{-73.0,-35.0},{-74.0,-38.5},{-75.0,-42.0},{-76.0,-46.0}},90,15,20,66,0.7,9.5},
        {"Lesser Antilles",{{-58.5,18.0},{-59.0,16.0},{-59.0,14.0},{-59.5,12.5},{-60.5,11.5}},250,15,20,20,0.3,8.5},
        {"Puerto Rico Trench",{{-70.0,20.0},{-67.0,19.8},{-64.5,19.5},{-62.5,19.0}},190,15,20,20,0.3,8.4},
        {"Hikurangi",{{179.0,-37.0},{178.5,-39.0},{177.5,-41.0},{175.5,-42.5}},290,10,15,40,0.6,8.8},
        {"Tonga-Kermadec",{{-173.0,-15.0},{-173.0,-18.0},{-174.0,-21.0},{-175.0,-24.0},{-176.0,-27.0},{-177.0,-30.0},{-178.0,-33.0},{-179.0,-35.5}},270,20,20,100,0.2,8.7},
        {"Vanuatu (New Hebrides)",{{166.0,-11.0},{166.5,-14.0},{167.5,-17.0},{168.5,-20.5},{169.5,-22.5}},70,20,20,90,0.3,8.4},
        {"Solomon Islands",{{154.5,-6.5},{156.0,-7.5},{158.0,-9.0},{160.5,-10.5},{162.5,-11.0}},30,20,20,90,0.3,8.5},
        {"New Britain",{{148.0,-6.5},{150.0,-6.8},{152.0,-6.5},{153.5,-5.5}},0,20,20,100,0.3,8.4},
        {"South Sandwich",{{-27.0,-55.5},{-25.5,-57.5},{-26.0,-60.0}},270,15,20,70,0.1,8.3},
    };
    return z;
}

// the distance (km) between two places on the sphere
inline double GreatCircleKm(double lon1, double lat1, double lon2, double lat2)
{
    double p1 = lat1 * TS_DEG, p2 = lat2 * TS_DEG, dl = (lon2 - lon1) * TS_DEG;
    double a = std::sin((p2 - p1) / 2) * std::sin((p2 - p1) / 2) + std::cos(p1) * std::cos(p2) * std::sin(dl / 2) * std::sin(dl / 2);
    return 6371.0 * 2.0 * std::atan2(std::sqrt(a),std::sqrt(std::max(0.0,1.0 - a)));
}

// the nearest point of a zone to a place: its distance (km), place, the strike there (degrees, the interface dipping
// to its right) and the length of the zone (km)
struct ZonePoint { double km = 1e30, lon = 0, lat = 0, strike = 0, zone_km = 0; };
inline ZonePoint Nearest(const Zone & z, double lon, double lat)
{
    ZonePoint best;
    for(size_t i = 0; i + 1 < z.trace.size(); i++)
    {
        double ax = z.trace[i].first, ay = z.trace[i].second, bx = z.trace[i + 1].first, by = z.trace[i + 1].second;
        // the antimeridian: the segment and the place in the same 360 degrees
        auto wrap = [](double v, double ref) { while(v - ref > 180.0) v -= 360.0; while(v - ref < -180.0) v += 360.0; return v; };
        bx = wrap(bx,ax);
        double px = wrap(lon,ax);
        double cl = std::cos(0.5 * (ay + by) * TS_DEG);
        double sx = (bx - ax) * cl, sy = by - ay;
        double tx = (px - ax) * cl, ty = lat - ay;
        double len2 = sx * sx + sy * sy;
        double t = len2 > 0? std::clamp((tx * sx + ty * sy) / len2,0.0,1.0) : 0.0;
        double qx = ax + t * (bx - ax), qy = ay + t * (by - ay);
        double km = GreatCircleKm(lon,lat,qx,qy);
        best.zone_km += GreatCircleKm(ax,ay,bx,by);
        if(km < best.km)
        {
            best.km = km;
            best.lon = qx > 180.0? qx - 360.0 : (qx < -180.0? qx + 360.0 : qx);
            best.lat = qy;
            // the strike along the segment, or against it, so the interface dips to the right: towards dip_dir
            double s = std::atan2(sx,sy) / TS_DEG;
            double right = s + 90.0;
            double diff = std::remainder(right - z.dip_dir,360.0);
            best.strike = std::fabs(diff) <= 90.0? s : s + 180.0;
            best.strike = std::fmod(best.strike + 360.0,360.0);
        }
    }
    return best;
}

// the rate (per year) of earthquakes of magnitude m or more on a zone
inline double ZoneRate(const Zone & z, double m, double mu = 3.0e10, double max_depth_km = 50.0)
{
    if(m > z.mmax) return 0.0;
    double L = 0.0;
    for(size_t i = 0; i + 1 < z.trace.size(); i++) L += GreatCircleKm(z.trace[i].first,z.trace[i].second,z.trace[i + 1].first,z.trace[i + 1].second);
    double W = (max_depth_km - 5.0) / std::max(0.05,std::sin(z.dip * TS_DEG));
    double mdot = mu * L * 1e3 * W * 1e3 * z.conv_mm * 1e-3 * z.coupling;
    const double b = 1.0;
    double a = mdot * (1.5 - b) / (b * std::pow(10.0,9.05 + (1.5 - b) * z.mmax));
    return a * (std::pow(10.0,-b * m) - std::pow(10.0,-b * z.mmax));
}

// the length of a rupture of magnitude m (km, Strasser 2010)
inline double RuptureKm(double m) { return std::pow(10.0,-2.477 + 0.585 * m); }

// a scenario for a return period at a place
struct Scenario
{
    bool found = false;
    std::string zone;
    double height = 0.0;        // the height at the coast it was chosen by (Abe), m
    double mw = 0.0;
    double lon = 0, lat = 0, strike = 0, dip = 0, rake = 90, depth_km = 20;
    double distance_km = 0;
    double rate = 0;            // per year, of a height of this or more (all zones)
    std::string report;
};

// the scenario of a return period (years) for a place
inline Scenario ScenarioFor(double lon, double lat, double years, double max_km = 1500.0)
{
    Scenario out;
    struct Near { const Zone * z; ZonePoint p; };
    std::vector<Near> nearby;
    for(const Zone & z : Zones())
    {
        ZonePoint p = Nearest(z,lon,lat);
        if(p.km <= max_km) nearby.push_back({&z,p});
    }
    if(nearby.empty())
    {
        out.report = "No subduction zone within " + std::to_string((int)(max_km)) + " km: no regional earthquake tsunami (a far-field one needs a model of the ocean)";
        return out;
    }
    //the magnitude of a zone for a height H at the place, and the rate of the height
    auto m_for = [](double H, double R) { return std::log10(std::max(1e-6,H)) + std::log10(std::max(100.0,R)) + 5.55; };
    auto rate = [&](double H, std::vector<double> * parts)
    {
        double s = 0.0;
        if(parts) parts->assign(nearby.size(),0.0);
        for(size_t i = 0; i < nearby.size(); i++)
        {
            double m = m_for(H,nearby[i].p.km);
            double n = ZoneRate(*nearby[i].z,m);
            double share = std::min(1.0,(RuptureKm(m) + 2.0 * nearby[i].p.km) / std::max(1.0,nearby[i].p.zone_km));
            s += n * share;
            if(parts) (*parts)[i] = n * share;
        }
        return s;
    };
    double target = 1.0 / std::max(1.0,years);
    // the rate falls with the height: bisection on log H between 1 cm and 100 m
    double lo = std::log(0.01), hi = std::log(100.0);
    if(rate(std::exp(lo),nullptr) < target)
    {
        out.report = "The zones within reach (nearest: " + nearby[0].z->name + ") give no tsunami of 1 cm or more as often as every " + std::to_string((int)(years)) + " years";
    }
    for(int k = 0; k < 60; k++)
    {
        double mid = 0.5 * (lo + hi);
        if(rate(std::exp(mid),nullptr) > target) lo = mid; else hi = mid;
    }
    double H = std::exp(lo);
    std::vector<double> parts;
    out.rate = rate(H,&parts);
    size_t best = 0;
    for(size_t i = 1; i < parts.size(); i++) if(parts[i] > parts[best]) best = i;
    // longer than the zones can give: the largest event of the nearest zone
    if(out.rate <= 0.0)
    {
        best = 0;
        for(size_t i = 1; i < nearby.size(); i++) if(nearby[i].p.km < nearby[best].p.km) best = i;
    }
    const Near & nb = nearby[best];
    out.found = true;
    out.zone = nb.z->name;
    out.height = H;
    out.mw = std::min(nb.z->mmax,std::max(7.0,m_for(H,nb.p.km)));
    out.lon = nb.p.lon; out.lat = nb.p.lat;
    out.strike = nb.p.strike; out.dip = nb.z->dip; out.rake = nb.z->rake; out.depth_km = nb.z->depth_km;
    out.distance_km = nb.p.km;
    char b[400];
    std::snprintf(b,sizeof(b),"%g-year tsunami: Mw %.1f on the %s, %.0f km away (strike %.0f, dip %.0f); about %.1f m at the coast by Abe's relation",
                  years,out.mw,out.zone.c_str(),out.distance_km,out.strike,out.dip,H);
    out.report = b;
    return out;
}

}

#endif
