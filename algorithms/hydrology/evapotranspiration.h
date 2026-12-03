#ifndef FHALG_EVAPOTRANSPIRATION_H
#define FHALG_EVAPOTRANSPIRATION_H

/*
 * The reference evapotranspiration of FAO-56 (Allen et al. 1998), Penman-Monteith for a short grass of 0.12 m:
 *   ET0 = (0.408 D (Rn - G) + g 900 / (T + 273) u2 (es - ea)) / (D + g (1 + 0.34 u2))      (mm/day)
 * with the slope of the saturation vapour pressure curve D, the psychrometric constant g from the air pressure of the
 * elevation, the saturation vapour pressure es from the daily minimum and maximum temperature, the actual vapour
 * pressure ea from the relative humidity (or the dew point), the wind at 2 m (from the wind at another height with the
 * logarithmic profile), and the net radiation Rn from the solar radiation, the albedo of 0.23, the clear sky radiation
 * of the latitude and the day, and the outgoing long wave radiation. G = 0 for a day.
 */

#include <cmath>
#include <algorithm>

namespace fhalg
{

inline double SatVap(double t) { return 0.6108 * std::exp(17.27 * t / (t + 237.3)); }     // kPa

// the extraterrestrial radiation (MJ/m2/day) of a latitude (degrees) and a day of the year
inline double ExtraterrestrialRadiation(double lat_deg, int doy)
{
    double phi = lat_deg * 3.14159265358979 / 180.0;
    double dr = 1.0 + 0.033 * std::cos(2.0 * 3.14159265358979 * doy / 365.0);
    double delta = 0.409 * std::sin(2.0 * 3.14159265358979 * doy / 365.0 - 1.39);
    double ws = std::acos(std::clamp(-std::tan(phi) * std::tan(delta),-1.0,1.0));
    return 24.0 * 60.0 / 3.14159265358979 * 0.0820 * dr * (ws * std::sin(phi) * std::sin(delta) + std::cos(phi) * std::cos(delta) * std::sin(ws));
}

struct ET0Input
{
    double tmin = NAN, tmax = NAN;          // degrees C (or tmean only)
    double tmean = NAN;
    double rh = NAN;                        // mean relative humidity (%)
    double tdew = NAN;                      // or the dew point (degrees C)
    double wind = 2.0;                      // m/s at wind_height
    double wind_height = 2.0;               // m
    double rs = NAN;                        // solar radiation (MJ/m2/day); NaN: from the clear sky times sunshine
    double rn = NAN;                        // or the net radiation directly (MJ/m2/day)
    double elevation = 0.0;                 // m
    double lat = 45.0;                      // degrees
    int doy = 180;
    double cloud_factor = 0.75;             // when rs is missing: the share of the clear sky radiation
};

inline double ET0PenmanMonteith(const ET0Input & in)
{
    double tmin = in.tmin, tmax = in.tmax, t = in.tmean;
    if(std::isnan(t)) t = 0.5 * (tmin + tmax);
    if(std::isnan(tmin) || std::isnan(tmax)) { tmin = tmax = t; }
    if(std::isnan(t)) return NAN;
    double es = 0.5 * (SatVap(tmax) + SatVap(tmin));
    double ea = !std::isnan(in.tdew)? SatVap(in.tdew) : (!std::isnan(in.rh)? std::clamp(in.rh,0.0,100.0) / 100.0 * es : SatVap(tmin));
    double D = 4098.0 * SatVap(t) / ((t + 237.3) * (t + 237.3));
    double P = 101.3 * std::pow((293.0 - 0.0065 * in.elevation) / 293.0,5.26);
    double g = 0.000665 * P;
    double u2 = in.wind_height == 2.0? in.wind : in.wind * 4.87 / std::log(67.8 * in.wind_height - 5.42);
    double rn = in.rn;
    if(std::isnan(rn))
    {
        double ra = ExtraterrestrialRadiation(in.lat,in.doy);
        double rso = (0.75 + 2e-5 * in.elevation) * ra;
        double rs = std::isnan(in.rs)? in.cloud_factor * rso : in.rs;
        double rns = (1.0 - 0.23) * rs;
        double sigma = 4.903e-9;
        double rnl = sigma * 0.5 * (std::pow(tmax + 273.16,4) + std::pow(tmin + 273.16,4)) * (0.34 - 0.14 * std::sqrt(std::max(0.0,ea))) * (1.35 * std::clamp(rso > 0? rs / rso : 0.0,0.0,1.0) - 0.35);
        rn = rns - rnl;
    }
    double et = (0.408 * D * rn + g * 900.0 / (t + 273.0) * u2 * (es - ea)) / (D + g * (1.0 + 0.34 * u2));
    return std::max(0.0,et);
}

}

#endif
