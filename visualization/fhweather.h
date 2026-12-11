#ifndef FHWEATHER_H
#define FHWEATHER_H

/*
 * The data of the weather view (ui/fhweatherui.cpp): our forecasts (the ECMWF runs of FastDataProcessing,
 * model/fastmodeldata/fastmodelforecast.h) of a region as frames on a regular longitude/latitude grid, for the colors of
 * the map, the animated wind and the forecast of a place:
 *  - wind: east and north (u, v; m/s) at 0 to 72 hours after the run, every 6 hours
 *  - temperature at 2 m (C), the same hours
 *  - rain: the rate (mm/h) of the median of the ensemble over each step (every 3 hours to 144 h, then 6 to 240 h), at
 *    the middle of the step
 *  - a value at any place and hour: bilinear between the cells (cells without data left out), linear between frames
 *  - the grid: the cells of the files (0.25 degrees), larger when the region would have more than max_cells
 * The frames are read in order on a thread of their own; Ready() tells how many are there, and those do not change
 * any more, so the view can use them while the rest is read. Reading is a function (BandReader), so tests and a local
 * copy of the bucket (ForecastSource) stand in for the network.
 */

#include <string>
#include <vector>
#include <memory>
#include <map>
#include <mutex>
#include <atomic>
#include <cmath>
#include <algorithm>
#include <functional>
#include <limits>
#include <cstdlib>
#include <cstdio>
#include <cctype>
#include "../model/fastmodeldata/fastmodelforecast.h"
#include "../model/fastmodeldata/fastmodelclimate.h"
#include "../geospatial/map/map.h"
#include "../web/cogtif/cogtif.h"
#include "../common/globalffdataconstants.h"

namespace fhweather
{

enum class Kind { Wind = 0, Temperature = 1, Rain = 2 };

inline const char * KindName(Kind k) { return k == Kind::Wind? "wind" : (k == Kind::Temperature? "temperature" : "rain"); }
// wind, temperature (temp, t2m), rain (precipitation); false: none of these
inline bool KindOf(const std::string & text, Kind & k)
{
    std::string t;
    for(char ch : text) if(!std::isspace((unsigned char)(ch))) t.push_back((char)(std::tolower((unsigned char)(ch))));
    if(t == "wind" || t == "speed") { k = Kind::Wind; return true; }
    if(t == "temperature" || t == "temp" || t == "t2m") { k = Kind::Temperature; return true; }
    if(t == "rain" || t == "precipitation" || t == "precip") { k = Kind::Rain; return true; }
    return false;
}

inline float NaN() { return std::numeric_limits<float>::quiet_NaN(); }

// a regular grid of longitude and latitude, rows from the north
struct Grid
{
    double west = 0.0, north = 0.0, dx = 0.25, dy = 0.25;
    int w = 0, h = 0;
    bool Valid() const { return w > 1 && h > 1 && dx > 0.0 && dy > 0.0; }
    double East() const { return west + w * dx; }
    double South() const { return north - h * dy; }
    bool Contains(double lon, double lat) const { return lon >= west && lon <= East() && lat >= South() && lat <= north; }
    bool Same(const Grid & o) const { return w == o.w && h == o.h && std::fabs(west - o.west) < 1e-9 && std::fabs(north - o.north) < 1e-9 && std::fabs(dx - o.dx) < 1e-12 && std::fabs(dy - o.dy) < 1e-12; }
    // bilinear between the centres of the cells; cells without data are left out (NaN: outside, or none near)
    float Sample(const std::vector<float> & f, double lon, double lat) const
    {
        if(!Valid() || f.size() < (size_t)(w) * h) return NaN();
        double x = (lon - west) / dx - 0.5, y = (north - lat) / dy - 0.5;
        if(!(x >= -0.5 && y >= -0.5 && x <= w - 0.5 && y <= h - 0.5)) return NaN();
        x = std::clamp(x,0.0,(double)(w - 1));
        y = std::clamp(y,0.0,(double)(h - 1));
        int c0 = std::min((int)(x),w - 1), r0 = std::min((int)(y),h - 1);
        int c1 = std::min(c0 + 1,w - 1), r1 = std::min(r0 + 1,h - 1);
        double fx = x - c0, fy = y - r0;
        const float v[4] = {f[(size_t)(r0) * w + c0],f[(size_t)(r0) * w + c1],f[(size_t)(r1) * w + c0],f[(size_t)(r1) * w + c1]};
        const double k[4] = {(1 - fx) * (1 - fy),fx * (1 - fy),(1 - fx) * fy,fx * fy};
        double s = 0.0, ws = 0.0;
        for(int i = 0; i < 4; i++) if(std::isfinite(v[i])) { s += k[i] * v[i]; ws += k[i]; }
        return ws > 1e-9? (float)(s / ws) : NaN();
    }
};

// the grid of a region (longitude/latitude box): cells of the files (0.25 degrees) aligned with theirs, a whole number
// of them larger when there would be more than max_cells; latitudes within 85 degrees (the map in web mercator)
inline Grid GridFor(double x0, double y0, double x1, double y1, size_t max_cells = 300000, double native = 0.25)
{
    Grid g;
    x0 = std::clamp(x0,-180.0,180.0);
    x1 = std::clamp(x1,-180.0,180.0);
    y0 = std::clamp(y0,-85.0,85.0);
    y1 = std::clamp(y1,-85.0,85.0);
    if(!(x1 > x0) || !(y1 > y0)) return g;
    int k = 1;
    while(((x1 - x0) / (native * k)) * ((y1 - y0) / (native * k)) > (double)(max_cells)) k++;
    double d = native * k;
    double w0 = std::floor((x0 + 180.0) / d) * d - 180.0, e0 = std::ceil((x1 + 180.0) / d) * d - 180.0;
    double n0 = 90.0 - std::floor((90.0 - y1) / d) * d, s0 = 90.0 - std::ceil((90.0 - y0) / d) * d;
    g.west = std::max(-180.0,w0);
    g.north = std::min(90.0,n0);
    g.dx = g.dy = d;
    g.w = std::max(2,(int)(std::lround((std::min(180.0,e0) - g.west) / d)));
    g.h = std::max(2,(int)(std::lround((g.north - std::max(-90.0,s0)) / d)));
    return g;
}

// frames of one variable: their hours (after the run) and the values (rows from the north; NaN: no data)
struct Frames
{
    std::vector<double> hours;
    std::vector<std::vector<float>> data;
};

// a variable of a run on a grid, read frame by frame on another thread
struct Field
{
    Kind kind = Kind::Wind;
    FFForecast::Run run;
    Grid grid;
    Frames a, b;                          // wind: u and v; temperature and rain: a
    std::atomic<size_t> ready{0};         // frames that are there (in order; they do not change any more)
    std::atomic<bool> failed{false};
    std::string error;                    // when failed (set before failed)

    size_t Count() const { return a.hours.size(); }
    size_t Ready() const { return std::min(ready.load(std::memory_order_acquire),Count()); }
    bool Done() const { return Ready() >= Count() && Count() > 0; }
    double FirstHour() const { return a.hours.empty()? 0.0 : a.hours.front(); }
    double LastHour() const { return a.hours.empty()? 0.0 : a.hours.back(); }
    // the hours that can be shown now (the frames that are there)
    double LastReadyHour() const { size_t n = Ready(); return n == 0? FirstHour() : a.hours[n - 1]; }

    // the frames around an hour (i <= j < Ready) and the weight of j; false: no frame yet
    bool Bracket(double hour, size_t & i, size_t & j, double & t) const
    {
        size_t n = Ready();
        if(n == 0) return false;
        const std::vector<double> & hs = a.hours;
        double h = std::clamp(hour,hs.front(),hs[n - 1]);
        i = 0;
        while(i + 1 < n && hs[i + 1] <= h) i++;
        j = std::min(i + 1,n - 1);
        t = j == i || hs[j] <= hs[i]? 0.0 : (h - hs[i]) / (hs[j] - hs[i]);
        return true;
    }
    static float Lerp(float x, float y, double t)
    {
        if(!std::isfinite(x)) return t > 0.5? y : x;
        if(!std::isfinite(y)) return t < 0.5? x : y;
        return (float)(x + (y - x) * t);
    }
    // a value at a place and hour (wind: u in a, v in b)
    bool At(double lon, double lat, double hour, float & va, float & vb) const
    {
        size_t i, j;
        double t;
        va = vb = NaN();
        if(!Bracket(hour,i,j,t)) return false;
        va = Lerp(grid.Sample(a.data[i],lon,lat),grid.Sample(a.data[j],lon,lat),t);
        if(kind == Kind::Wind) vb = Lerp(grid.Sample(b.data[i],lon,lat),grid.Sample(b.data[j],lon,lat),t);
        return std::isfinite(va) && (kind != Kind::Wind || std::isfinite(vb));
    }
    // the values of all cells at an hour (wind: the speed; the direction is not needed for the colors)
    bool Values(double hour, std::vector<float> & out) const
    {
        size_t i, j;
        double t;
        if(!Bracket(hour,i,j,t)) return false;
        size_t n = (size_t)(grid.w) * grid.h;
        out.resize(n);
        for(size_t k = 0; k < n; k++)
        {
            float x = Lerp(a.data[i][k],a.data[j][k],t);
            if(kind == Kind::Wind)
            {
                float y = Lerp(b.data[i][k],b.data[j][k],t);
                x = std::isfinite(x) && std::isfinite(y)? std::sqrt(x * x + y * y) : NaN();
            }
            out[k] = x;
        }
        return true;
    }
};

// the hours of the frames of a kind
inline std::vector<double> FrameHours(Kind k)
{
    if(k != Kind::Rain) return FFForecast::BandHours("u10");
    const std::vector<double> & hs = FFForecast::BandHours("rain");
    std::vector<double> m;
    for(size_t i = 0; i + 1 < hs.size(); i++) m.push_back(0.5 * (hs[i] + hs[i + 1]));
    return m;
}

inline std::shared_ptr<Field> NewField(Kind k, const FFForecast::Run & run, const Grid & g)
{
    std::shared_ptr<Field> f = std::make_shared<Field>();
    f->kind = k;
    f->run = run;
    f->grid = g;
    f->a.hours = FrameHours(k);
    f->a.data.assign(f->a.hours.size(),std::vector<float>((size_t)(g.w) * g.h,NaN()));
    if(k == Kind::Wind)
    {
        f->b.hours = f->a.hours;
        f->b.data = f->a.data;
    }
    return f;
}

// reads a band (1 based) of a file of the bucket (forecast/...) over a region (longitude/latitude), about w by h cells
using BandReader = std::function<std::shared_ptr<GeoMapf>(const std::string & path, int band, double x0, double y0, double x1, double y1, int w, int h, std::string & err)>;

// the cloud: the cogdata worker with the data token (the rain also from the public copy of the website); the files are
// opened once per reader (their headers and blocks are kept)
inline BandReader CloudReader(const std::string & token)
{
    struct Cache { std::mutex m; std::map<std::string,std::shared_ptr<COG::COGTiff>> cogs; };
    std::shared_ptr<Cache> cache = std::make_shared<Cache>();
    return [cache,token](const std::string & path, int band, double x0, double y0, double x1, double y1, int w, int h, std::string & err) -> std::shared_ptr<GeoMapf>
    {
        auto open = [&](const std::string & url, const std::string & tok) -> std::shared_ptr<COG::COGTiff>
        {
            std::lock_guard<std::mutex> l(cache->m);
            auto it = cache->cogs.find(url);
            if(it != cache->cogs.end()) return it->second;
            std::shared_ptr<COG::COGTiff> c = std::make_shared<COG::COGTiff>(url,tok);
            if(!c->Initialize()) c.reset();
            cache->cogs[url] = c;
            return c;
        };
        std::shared_ptr<GeoMapf> m;
        try
        {
            std::shared_ptr<COG::COGTiff> c = path.rfind("http",0) == 0? open(path,"") : open(FFCogUrl(g_cog_base_url,"",path,token),token);
            if(!c && path.rfind("forecast/ensq/",0) == 0)
            {
                int y = 0, mo = 0, d = 0, r = 0;
                if(std::sscanf(path.c_str(),"forecast/ensq/%d_%d_%d/%d/",&y,&mo,&d,&r) == 4)
                {
                    char u[160];
                    std::snprintf(u,sizeof(u),"https://ensq-cogtif.fastflood.org/%02d_%02d_%04d_%02d.tif",d,mo,y,r);
                    c = open(u,"");
                }
            }
            if(c) m = c->GetRegion(x0,y1,x1,y0,std::max(2,w),std::max(2,h),-1,band);
        }catch(...)
        {
            m = nullptr;
        }
        if(!m) err = "Could not read " + path + " (band " + std::to_string(band) + "): not there yet, no connection, or no access (sign in for the data token)";
        return m;
    };
}

// a local copy of the bucket (wind/, temp/ and ensq/ as on R2)
inline BandReader FolderBandReader(const std::string & folder)
{
    FFForecast::RegionReader r = FFForecast::FolderReader(folder);
    return [r](const std::string & path, int band, double x0, double y0, double x1, double y1, int, int, std::string & err)
    {
        return r(path,band,x0,y0,x1,y1,err);
    };
}

// a map (any cells of longitude/latitude) sampled on the grid (bilinear; no data: NaN)
inline void Resample(const GeoMapf & m, const Grid & g, std::vector<float> & out, float scale = 1.0f)
{
    int R = m.nrRows(), C = m.nrCols();
    double cx = m.cellSizeX(), cy = m.cellSizeY();
    out.assign((size_t)(g.w) * g.h,NaN());
    if(R < 1 || C < 1 || cx == 0.0 || cy == 0.0) return;
    auto val = [&](int r, int c) -> float
    {
        float v = m.data[r][c];
        if(pcr::isMV(v) || !std::isfinite(v) || std::fabs(v) > 1e20f) return NaN();
        return v * scale;
    };
    for(int r = 0; r < g.h; r++)
    {
        double lat = g.north - (r + 0.5) * g.dy;
        double y = (lat - m.north()) / cy - 0.5;
        if(y < -0.5 || y > R - 0.5) continue;
        y = std::clamp(y,0.0,(double)(R - 1));
        int r0 = std::min((int)(y),R - 1), r1 = std::min(r0 + 1,R - 1);
        double fy = y - r0;
        for(int c = 0; c < g.w; c++)
        {
            double lon = g.west + (c + 0.5) * g.dx;
            double x = (lon - m.west()) / cx - 0.5;
            if(x < -0.5 || x > C - 0.5) continue;
            x = std::clamp(x,0.0,(double)(C - 1));
            int c0 = std::min((int)(x),C - 1), c1 = std::min(c0 + 1,C - 1);
            double fx = x - c0;
            const float v[4] = {val(r0,c0),val(r0,c1),val(r1,c0),val(r1,c1)};
            const double k[4] = {(1 - fx) * (1 - fy),fx * (1 - fy),(1 - fx) * fy,fx * fy};
            double s = 0.0, ws = 0.0;
            for(int i = 0; i < 4; i++) if(std::isfinite(v[i])) { s += k[i] * v[i]; ws += k[i]; }
            if(ws > 1e-9) out[(size_t)(r) * g.w + c] = (float)(s / ws);
        }
    }
}

// reads the frames of a field in order (Ready grows); cancelled is asked between the frames. false with f.error
inline bool Load(Field & f, const BandReader & read, const std::function<bool()> & cancelled = nullptr)
{
    const Grid & g = f.grid;
    //(a margin of a cell of the files, so the edges are bilinear too)
    double x0 = std::max(-180.0,g.west - 0.5), x1 = std::min(180.0,g.East() + 0.5);
    double y0 = std::max(-90.0,g.South() - 0.5), y1 = std::min(90.0,g.north + 0.5);
    int w = (int)(std::ceil((x1 - x0) / g.dx)) + 1, h = (int)(std::ceil((y1 - y0) / g.dy)) + 1;
    auto fail = [&](const std::string & e) { f.error = e; f.failed.store(true,std::memory_order_release); return false; };
    auto band = [&](const std::string & var, int b, std::vector<float> & out, float scale) -> bool
    {
        std::string err;
        std::shared_ptr<GeoMapf> m = read(FFForecast::RelPath(f.run,var),b,x0,y0,x1,y1,w,h,err);
        if(!m) return false;
        Resample(*m,g,out,scale);
        return true;
    };
    std::string err;
    if(f.kind == Kind::Rain)
    {
        //(the median of the accumulation in m, to mm; the rate over each step, never below 0)
        const std::vector<double> & hs = FFForecast::BandHours("rain");
        std::vector<float> prev, cur;
        if(!band("rain",FFForecast::Band("rain",0),prev,1000.0f)) return fail("Could not read the rain of the run " + f.run.Label() + " (no connection, or not there yet)");
        for(size_t i = 0; i + 1 < hs.size(); i++)
        {
            if(cancelled && cancelled()) return fail("cancelled");
            if(!band("rain",FFForecast::Band("rain",i + 1),cur,1000.0f)) return fail("Could not read the rain of the run " + f.run.Label() + " at +" + std::to_string((int)(hs[i + 1])) + " h");
            double len = std::max(1e-6,hs[i + 1] - hs[i]);
            std::vector<float> & o = f.a.data[i];
            for(size_t k = 0; k < o.size(); k++)
            {
                float p = prev[k], q = cur[k];
                o[k] = std::isfinite(p) && std::isfinite(q)? (float)(std::max(0.0,(double)(q) - p) / len) : NaN();
            }
            prev.swap(cur);
            f.ready.store(i + 1,std::memory_order_release);
        }
        return true;
    }
    for(size_t i = 0; i < f.a.hours.size(); i++)
    {
        if(cancelled && cancelled()) return fail("cancelled");
        int b = FFForecast::Band("u10",i);
        if(f.kind == Kind::Wind)
        {
            if(!band("u10",b,f.a.data[i],1.0f) || !band("v10",b,f.b.data[i],1.0f))
            {
                return fail("Could not read the wind of the run " + f.run.Label() + " at +" + std::to_string((int)(f.a.hours[i])) + " h (sign in for the data token, or check the connection)");
            }
        }else if(!band("t2m",b,f.a.data[i],1.0f))
        {
            return fail("Could not read the temperature of the run " + f.run.Label() + " at +" + std::to_string((int)(f.a.hours[i])) + " h (sign in for the data token, or check the connection)");
        }
        f.ready.store(i + 1,std::memory_order_release);
    }
    return true;
}

// the forecast of a place: every frame of the three kinds
struct PlaceSeries
{
    double lon = 0.0, lat = 0.0;
    FFForecast::Run run;
    std::vector<double> hours;                 // wind and temperature
    std::vector<float> temp, speed, from;      // C, m/s, degrees the wind comes from
    std::vector<double> rain_hours;            // the middle of the steps
    std::vector<float> rain;                   // mm/h
    std::vector<double> rain_from, rain_to;    // the steps
};

// the forecast of a place (a small region around it); false with err (what could be read is kept)
inline bool LoadPlace(PlaceSeries & p, const BandReader & read, std::string & err, const std::function<bool()> & cancelled = nullptr)
{
    Grid g = GridFor(p.lon - 0.375,p.lat - 0.375,p.lon + 0.375,p.lat + 0.375,1000);
    bool ok = true;
    for(Kind k : {Kind::Temperature,Kind::Wind,Kind::Rain})
    {
        std::shared_ptr<Field> f = NewField(k,p.run,g);
        if(!Load(*f,read,cancelled))
        {
            if(err.empty()) err = f->error;
            ok = false;
            continue;
        }
        if(k == Kind::Rain)
        {
            const std::vector<double> & hs = FFForecast::BandHours("rain");
            p.rain_hours = f->a.hours;
            p.rain.clear();
            p.rain_from.clear();
            p.rain_to.clear();
            for(size_t i = 0; i < f->Count(); i++)
            {
                p.rain.push_back(g.Sample(f->a.data[i],p.lon,p.lat));
                p.rain_from.push_back(hs[i]);
                p.rain_to.push_back(hs[i + 1]);
            }
            continue;
        }
        p.hours = f->a.hours;
        if(k == Kind::Temperature)
        {
            p.temp.clear();
            for(size_t i = 0; i < f->Count(); i++) p.temp.push_back(g.Sample(f->a.data[i],p.lon,p.lat));
        }else
        {
            p.speed.clear();
            p.from.clear();
            for(size_t i = 0; i < f->Count(); i++)
            {
                float u = g.Sample(f->a.data[i],p.lon,p.lat), v = g.Sample(f->b.data[i],p.lon,p.lat);
                p.speed.push_back(std::isfinite(u) && std::isfinite(v)? std::sqrt(u * u + v * v) : NaN());
                double d = std::atan2(-(double)(u),-(double)(v)) * 180.0 / 3.14159265358979323846;
                p.from.push_back(std::isfinite(u) && std::isfinite(v)? (float)(d < 0.0? d + 360.0 : d) : NaN());
            }
        }
    }
    return ok;
}

// --- colors -----------------------------------------------------------------------------------------------------------

struct Stop { float v; unsigned char r, g, b, a; };

// the colors of a kind, from the lowest value (as the weather sites: wind from blue over green and yellow to purple,
// temperature from purple over blue, green and yellow to red, rain from clear over blue, green and yellow to magenta)
inline const std::vector<Stop> & Scale(Kind k)
{
    static const std::vector<Stop> wind = {{0,98,113,183,255},{3,57,97,159,255},{6,74,148,169,255},{9,77,141,123,255},{12,83,165,83,255},{15,53,159,53,255},
                                           {18,167,157,81,255},{21,159,127,58,255},{24,161,108,92,255},{27,129,58,78,255},{30,175,80,136,255},{35,117,74,147,255},{45,109,97,163,255}};
    static const std::vector<Stop> temp = {{-40,115,70,105,255},{-30,202,172,195,255},{-20,162,70,145,255},{-10,143,89,169,255},{-5,157,219,217,255},{0,106,191,181,255},
                                           {5,100,166,189,255},{10,93,133,198,255},{15,68,125,99,255},{20,128,147,24,255},{25,243,183,4,255},{30,232,83,25,255},{40,71,14,0,255}};
    static const std::vector<Stop> rain = {{0.0f,0,0,0,0},{0.1f,60,116,160,90},{0.5f,59,124,179,170},{1,63,161,191,200},{2,64,186,140,210},{4,86,182,79,215},
                                           {6,200,200,60,220},{10,230,150,40,225},{15,220,60,50,230},{25,190,40,150,235},{50,230,200,240,240}};
    return k == Kind::Wind? wind : (k == Kind::Temperature? temp : rain);
}

// the color of a value (rgba; no data: clear)
inline void Color(Kind k, float v, unsigned char * px)
{
    if(!std::isfinite(v)) { px[0] = px[1] = px[2] = px[3] = 0; return; }
    const std::vector<Stop> & s = Scale(k);
    if(v <= s.front().v) { px[0] = s.front().r; px[1] = s.front().g; px[2] = s.front().b; px[3] = s.front().a; return; }
    if(v >= s.back().v) { px[0] = s.back().r; px[1] = s.back().g; px[2] = s.back().b; px[3] = s.back().a; return; }
    size_t i = 0;
    while(i + 2 < s.size() && s[i + 1].v <= v) i++;
    float t = (v - s[i].v) / std::max(1e-6f,s[i + 1].v - s[i].v);
    auto mix = [t](unsigned char x, unsigned char y) { return (unsigned char)(std::lround(x + (y - x) * t)); };
    px[0] = mix(s[i].r,s[i + 1].r);
    px[1] = mix(s[i].g,s[i + 1].g);
    px[2] = mix(s[i].b,s[i + 1].b);
    px[3] = mix(s[i].a,s[i + 1].a);
}

// an image (rgba, rows from the north) of the values of a grid, `up` times as many pixels each way (bilinear between
// the cells, so the map is smooth); allocated with malloc (for Image)
inline unsigned char * Picture(Kind k, const Grid & g, const std::vector<float> & values, int up, int & W, int & H)
{
    up = std::max(1,up);
    W = g.w * up;
    H = g.h * up;
    unsigned char * px = (unsigned char *)(std::malloc((size_t)(W) * H * 4));
    if(px == nullptr) return nullptr;
    for(int r = 0; r < H; r++)
    {
        double lat = g.north - (r + 0.5) * g.dy / up;
        for(int c = 0; c < W; c++)
        {
            double lon = g.west + (c + 0.5) * g.dx / up;
            Color(k,g.Sample(values,lon,lat),px + ((size_t)(r) * W + c) * 4);
        }
    }
    return px;
}

// the direction a wind comes from as a word (N, NE, ...)
inline const char * Compass(double from)
{
    static const char * n[] = {"N","NE","E","SE","S","SW","W","NW"};
    if(!std::isfinite(from)) return "";
    int i = (int)(std::floor(std::fmod(from + 22.5 + 360.0,360.0) / 45.0)) % 8;
    return n[i];
}

}

#endif // FHWEATHER_H
