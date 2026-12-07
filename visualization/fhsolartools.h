#ifndef FHSOLARTOOLS_H
#define FHSOLARTOOLS_H

/*
 * The sun over the terrain (the shadow sweeps of FastHeat, algorithms/rasteralgorithms/shadowmaps.h):
 *  - Shadow:          sun or shadow at a date and time, on a surface model, or a terrain model with buildings (shade
 *                     fully) and vegetation (lets a part of the sun through)
 *  - SunHours:        the hours of direct sun on a date (or summed over days)
 *  - SolarRadiation:  the clear sky radiation on the sloping surface (beam, diffuse, reflected) over a day or days, as
 *                     r.sun: with shadows, the slope and aspect of the cells, and the sky view for the diffuse light
 *  - SunPosition:     the position of the sun, sunrise, sunset and the length of the day at a place
 * Times are local times with an offset from UTC (auto: the longitude / 15, without daylight saving).
 */

#include "fhgisutil.h"
#include "fhvisibility.h"
#include "../algorithms/rasteralgorithms/shadowmaps.h"

namespace fhsun
{

// the position of the sun (azimuth clockwise from the north, elevation above the horizon, degrees)
inline SolarShadow::SolarPosition Sun(double lon, double lat, int y, int m, int d, double hour_utc)
{
    return SolarShadow::solarPosition(lat,lon,y,m,d,hour_utc);
}

// the hour (UTC) of the highest sun, and sunrise and sunset (UTC; nan: the sun does not rise or set that day)
inline double SolarNoon(double lon, double lat, int y, int m, int d)
{
    double best = 12.0 - lon / 15.0, be = -1e9;
    for(double h = best - 1.0; h <= best + 1.0; h += 1.0 / 120.0)
    {
        double e = Sun(lon,lat,y,m,d,h).elevationDeg;
        if(e > be) { be = e; best = h; }
    }
    return best;
}
inline double Crossing(double lon, double lat, int y, int m, int d, double a, double b)
{
    //(the elevation of -0.833 degrees: the upper edge of the sun with refraction)
    auto f = [&](double h) { return Sun(lon,lat,y,m,d,h).elevationDeg + 0.833; };
    double fa = f(a), fb = f(b);
    if((fa > 0) == (fb > 0)) return std::nan("");
    for(int i = 0; i < 50; i++)
    {
        double c = 0.5 * (a + b), fc = f(c);
        if((fc > 0) == (fa > 0)) { a = c; fa = fc; } else { b = c; }
    }
    return 0.5 * (a + b);
}
inline void RiseSet(double lon, double lat, int y, int m, int d, double & rise, double & set, double & noon)
{
    noon = SolarNoon(lon,lat,y,m,d);
    rise = Crossing(lon,lat,y,m,d,noon - 12.0,noon);
    set = Crossing(lon,lat,y,m,d,noon,noon + 12.0);
    if(std::isnan(rise) || std::isnan(set))
    {
        //(polar day: from noon - 12 to noon + 12; polar night: nothing)
        if(Sun(lon,lat,y,m,d,noon).elevationDeg > -0.833) { rise = noon - 12.0; set = noon + 12.0; }
        else { rise = set = std::nan(""); }
    }
}

inline double Offset(double utc_offset, double lon)
{
    return utc_offset < -24.0 || utc_offset > 24.0? std::round(lon / 15.0) : utc_offset;
}

// the days from a date on (yyyy-mm-dd), step days apart
inline void AddDays(int & y, int & m, int & d, int n)
{
    std::tm t = {};
    t.tm_year = y - 1900; t.tm_mon = m - 1; t.tm_mday = d + n; t.tm_hour = 12;
    std::mktime(&t);
    y = t.tm_year + 1900; m = t.tm_mon + 1; d = t.tm_mday;
}

// the surface: the elevation in meters (a copy with the cells in meters), buildings and vegetation (heights above it)
struct Surface
{
    std::shared_ptr<GeoMapf> dem, bh, ch;
    bool canopy = false;
    float tau = 0.1f;
};

inline bool MakeSurface(const GeoMapf * dem, const GeoMapf * buildings, const GeoMapf * vegetation, double tau, Surface & s, std::string & err)
{
    if((buildings && !fhgis::SameGrid(dem,buildings)) || (vegetation && !fhgis::SameGrid(dem,vegetation)))
    {
        err = "The buildings and the vegetation need the rows and columns of the elevation model";
        return false;
    }
    s.dem.reset(fhgis::MetricCopy(dem));
    if(buildings) s.bh.reset(fhgis::MetricCopy(buildings));
    if(vegetation) s.ch.reset(fhgis::MetricCopy(vegetation));
    s.canopy = buildings || vegetation;
    s.tau = (float)(std::clamp(tau,0.0,1.0));
    return true;
}

// the direct sun (1: sun, 0: shadow, between: under or behind vegetation) for a position of the sun, on the grid
inline std::shared_ptr<GeoMapf> BeamAt(const Surface & s, double az, double el)
{
    if(el <= 0.0)
    {
        std::shared_ptr<GeoMapf> z(s.dem->GetCopy0());
        for(int r = 0; r < z->nrRows(); r++) for(int c = 0; c < z->nrCols(); c++) if(fhgis::IsMV(s.dem->data[r][c])) pcr::setMV(z->data[r][c]);
        return z;
    }
    if(s.canopy) return SolarShadow::shadowSweepCanopy(s.dem,s.bh,s.ch,az,el,s.tau);
    return SolarShadow::shadowMap(s.dem,az,el);
}

// a result with the georeference of the input
inline GeoMapf * Back(const GeoMapf * like, const GeoMapf * metric)
{
    GeoMapf * o = like->GetCopy0();
    for(int r = 0; r < o->nrRows(); r++) for(int c = 0; c < o->nrCols(); c++) o->data[r][c] = metric->data[r][c];
    return o;
}

// the hours of direct sun of a day (steps between sunrise and sunset)
inline void AddSunHours(const Surface & s, double lon, double lat, int y, int m, int d, int steps, GeoMapf * hours)
{
    double rise, set, noon;
    RiseSet(lon,lat,y,m,d,rise,set,noon);
    if(std::isnan(rise)) return;
    double dt = (set - rise) / steps;
    for(int k = 0; k < steps; k++)
    {
        double h = rise + (k + 0.5) * dt;
        SolarShadow::SolarPosition p = Sun(lon,lat,y,m,d,h);
        if(p.elevationDeg <= 0.0) continue;
        std::shared_ptr<GeoMapf> b = BeamAt(s,p.azimuthDeg,p.elevationDeg);
        for(int r = 0; r < hours->nrRows(); r++) for(int c = 0; c < hours->nrCols(); c++)
        {
            float v = b->data[r][c];
            if(!fhgis::IsMV(v) && !fhgis::IsMV(hours->data[r][c])) hours->data[r][c] += (float)(v * dt);
        }
    }
}

// slope and aspect (radians; aspect clockwise from the north, the direction the slope faces) with the kernel of Horn
inline void SlopeAspect(const GeoMapf * m, std::vector<float> & slope, std::vector<float> & aspect)
{
    int R = m->nrRows(), C = m->nrCols();
    double dx, dy;
    fhgis::CellMeters(m,dx,dy);
    slope.assign((size_t)(R) * C,0.0f);
    aspect.assign((size_t)(R) * C,0.0f);
    auto z = [&](int r, int c, float self) { r = std::clamp(r,0,R - 1); c = std::clamp(c,0,C - 1); float v = m->data[r][c]; return fhgis::IsMV(v)? self : v; };
    fhgis::ParallelRows(R,[&](int r)
    {
        for(int c = 0; c < C; c++)
        {
            float s = m->data[r][c];
            if(fhgis::IsMV(s)) continue;
            //(x to the east, y to the north)
            double gx = ((z(r - 1,c + 1,s) + 2 * z(r,c + 1,s) + z(r + 1,c + 1,s)) - (z(r - 1,c - 1,s) + 2 * z(r,c - 1,s) + z(r + 1,c - 1,s))) / (8 * dx);
            double gy = ((z(r - 1,c - 1,s) + 2 * z(r - 1,c,s) + z(r - 1,c + 1,s)) - (z(r + 1,c - 1,s) + 2 * z(r + 1,c,s) + z(r + 1,c + 1,s))) / (8 * dy);
            size_t i = (size_t)(r) * C + c;
            slope[i] = (float)(std::atan(std::hypot(gx,gy)));
            //(the downslope direction: -gradient)
            double a = std::atan2(-gx,-gy);
            if(a < 0) a += 2 * 3.14159265358979;
            aspect[i] = (float)(a);
        }
    });
}

struct Radiation { GeoMapf * global = nullptr, * beam = nullptr, * diffuse = nullptr, * reflected = nullptr, * hours = nullptr; };

// the clear sky radiation (kWh/m²) on the sloping surface over a day, steps of step_min minutes
inline void AddRadiation(const Surface & s, const std::vector<float> & slope, const std::vector<float> & aspect, const std::vector<float> & svf,
                         double lon, double lat, double elevation, int y, int m, int d, double step_min, double albedo, double clear, Radiation & out)
{
    double rise, set, noon;
    RiseSet(lon,lat,y,m,d,rise,set,noon);
    if(std::isnan(rise)) return;
    double dt = std::max(1.0,step_min) / 60.0;
    int C = s.dem->nrCols(), R = s.dem->nrRows();
    for(double h = rise + 0.5 * dt; h < set; h += dt)
    {
        double w = std::min(dt,set - (h - 0.5 * dt));
        SolarShadow::ClearSkyRadiation cs = SolarShadow::clearSkySolarRadiation(lat,lon,y,m,d,h,elevation);
        if(cs.elevationDeg <= 0.0) continue;
        std::shared_ptr<GeoMapf> b = BeamAt(s,cs.azimuthDeg,cs.elevationDeg);
        double el = cs.elevationDeg * 3.14159265358979 / 180.0, az = cs.azimuthDeg * 3.14159265358979 / 180.0;
        for(int r = 0; r < R; r++) for(int c = 0; c < C; c++)
        {
            if(fhgis::IsMV(s.dem->data[r][c])) continue;
            size_t i = (size_t)(r) * C + c;
            double cosi = std::sin(el) * std::cos(slope[i]) + std::cos(el) * std::sin(slope[i]) * std::cos(az - aspect[i]);
            float bf = fhgis::IsMV(b->data[r][c])? 0.0f : b->data[r][c];
            double beam = clear * cs.dni * std::max(0.0,cosi) * bf;
            double sky = svf.empty()? 0.5 * (1.0 + std::cos(slope[i])) : svf[i];
            double diff = cs.dhi * sky * (clear < 1.0? 1.0 + 0.5 * (1.0 - clear) : 1.0);
            double refl = albedo * clear * cs.ghi * 0.5 * (1.0 - std::cos(slope[i]));
            //(Wh/m² to kWh/m²)
            out.beam->data[r][c] += (float)(beam * w / 1000.0);
            out.diffuse->data[r][c] += (float)(diff * w / 1000.0);
            out.reflected->data[r][c] += (float)(refl * w / 1000.0);
            out.global->data[r][c] += (float)((beam + diff + refl) * w / 1000.0);
            if(out.hours && bf > 0.0f && cosi > 0.0) out.hours->data[r][c] += (float)(w * bf);
        }
    }
}

inline std::string Clock(double h)
{
    if(std::isnan(h)) return "-";
    h = std::fmod(h + 48.0,24.0);
    int hh = (int)(h), mm = (int)(std::round((h - hh) * 60.0));
    if(mm == 60) { hh = (hh + 1) % 24; mm = 0; }
    char b[16];
    std::snprintf(b,sizeof(b),"%02d:%02d",hh,mm);
    return b;
}

// the place of a tool: lon/lat, else the middle of the map
inline bool Place(ToolContext & ctx, const GeoMapf * map, double & lon, double & lat)
{
    lon = ctx.args.GetNumber("lon",-999.0);
    lat = ctx.args.GetNumber("lat",-999.0);
    if(lon >= -180.0 && lon <= 360.0 && lat >= -90.0 && lat <= 90.0) return true;
    if(map == nullptr) { ctx.error = "Give a longitude and latitude, or a map"; return false; }
    fhgis::XY ll = fhgis::MapLonLat(map);
    lon = ll.first; lat = ll.second;
    if(std::fabs(lat) > 90.0) { ctx.error = "The place of the map is not known (no coordinate system); give lon and lat"; return false; }
    return true;
}

inline bool DateOf(ToolContext & ctx, int & y, int & m, int & d)
{
    std::string s = ctx.args.GetText("date","");
    if(!fhgis::ParseDate(s,y,m,d)) { ctx.error = "The date as yyyy-mm-dd (not " + s + ")"; return false; }
    return true;
}

// script functions
inline double SunElevationS(double lon, double lat, const std::string & date, const std::string & time, double utc)
{
    int y, m, d;
    if(!fhgis::ParseDate(date,y,m,d)) return std::nan("");
    return Sun(lon,lat,y,m,d,fhgis::ParseHour(time) - Offset(utc,lon)).elevationDeg;
}
inline double SunAzimuthS(double lon, double lat, const std::string & date, const std::string & time, double utc)
{
    int y, m, d;
    if(!fhgis::ParseDate(date,y,m,d)) return std::nan("");
    return Sun(lon,lat,y,m,d,fhgis::ParseHour(time) - Offset(utc,lon)).azimuthDeg;
}
inline double DayLengthS(double lon, double lat, const std::string & date)
{
    int y, m, d;
    if(!fhgis::ParseDate(date,y,m,d)) return std::nan("");
    double rise, set, noon;
    RiseSet(lon,lat,y,m,d,rise,set,noon);
    return std::isnan(rise)? 0.0 : set - rise;
}

} // namespace fhsun

// (defined in fhsolartools.cpp: the tools are registered in one file, not compiled in every file that includes
// this one)
void FHRegisterSolarTools();

#endif // FHSOLARTOOLS_H
