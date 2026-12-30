#ifndef FIRESPREADRUN_H
#define FIRESPREADRUN_H

/*
 * A run of the fire spread (algorithms/fire/firespread.h) on the maps of the models, for the tool FireSpread and the
 * command line of FastWildfire:
 *  - the fuels of FastWildfire: the land cover (ESA WorldCover) and its flammability map
 *  - the weather of every frame (every frame_step minutes): constant, a table over time, or an ECMWF forecast from an hour of a run (the
 *    10 m wind, the 2 m temperature and the rain of the 24 hours before; model/fastmodeldata/fastmodelforecast.h)
 *  - optionally the wind of every frame downscaled over the terrain and the buildings by FastWind (the forecast wind as
 *    its boundary condition at 10 m, its wind at 6 m, the height that the fuels expect, to the fire): valleys, ridges and lee sides steer the fire
 *  - or wind maps that exist already, of FastWind or another model, for all frames
 */

#include <memory>
#include <vector>
#include <string>
#include <functional>
#include <map>
#include <sstream>
#include <cctype>
#include <cmath>
#include "../../algorithms/fire/firespread.h"
#include "../fastmodeldata/fastmodelforecast.h"
#include "../../algorithms/rasteralgorithms/derivatives.h"
#include "../../algorithms/rasteralgorithms/gridresample.h"
#include "../../io/iogdal.h"
#include "../fastwind/fastwind.h"
#include "../../geospatial/map/map.h"

namespace FireSpreadRun
{

struct Inputs
{
    std::shared_ptr<GeoMapf> DEM, LU, FUEL, BH, MAN;   // FUEL: flammability 0..1 (optional), BH and MAN for FastWind
    // the fuel models: the climate of the cells (annual rain mm, mean temperature C, dry summer 0/1) or the Scott and
    // Burgan codes directly; the curing of the herbs 0..1 (FastWildfire: from the drought factor of the soil moisture)
    std::shared_ptr<GeoMapf> PRECIP, TMEAN, DRYSUMMER, FUELCODES, CURING;
    // the canopy: the height of its base (m), its density (kg/m3) and the height of the trees (m); without a density the
    // tree cover has the canopy of the options
    std::shared_ptr<GeoMapf> CANOPYBASE, CANOPYDENSITY, CANOPYHEIGHT;
    fhalg::FireOptions options;                         // for the crowns and the embers; the run sets the others
    double curing = NAN;
    std::vector<std::pair<int,int>> ignitions;          // rows and columns
    double duration_min = 360.0, frame_step_min = 60.0;
    double live_moisture = 100.0;
    // constant weather
    double wind_speed = 5.0, wind_from_deg = 270.0, temp = 25.0, rh = 30.0, rain24 = 0.0;
    // weather that changes: rows over time in place of the constant wind, temperature and humidity
    struct WeatherRow { double minutes = 0.0, wind_speed = 0.0, wind_from_deg = 0.0, temp = 25.0, rh = 30.0; };
    std::vector<WeatherRow> table;
    // the forecast
    bool use_forecast = false;
    FFForecast::Run run;
    double start_hour = 0.0;                            // hours after the run of the ignition
    FFForecast::RegionReader reader;
    // FastWind
    bool fastwind = false;
    // wind maps instead (m/s towards the east and the north, at a height above the ground), as FastWind writes them
    std::shared_ptr<GeoMapf> WINDEAST, WINDNORTH;
    double wind_map_height = 6.0;
    std::function<void(double,const std::string &)> progress;
};

struct Outputs
{
    fhalg::FireResult result;
    std::vector<double> frame_minutes;
    std::vector<std::shared_ptr<GeoMapf>> wind_u, wind_v;    // the wind of every frame (m/s, at wind_height)
    double wind_height = 10.0;
    std::string log;
};

inline void CellMetres(GeoMapf * m, double & dx, double & dy)
{
    dx = std::fabs(m->cellSizeX());
    dy = std::fabs(m->cellSizeY());
    if(dx < 0.1 && std::fabs(m->north()) <= 90.0)
    {
        double lat = m->north() + 0.5 * m->nrRows() * m->cellSizeY();
        dy *= 111320.0;
        dx *= 111320.0 * std::cos(lat * 3.14159265358979 / 180.0);
    }
}

inline fhalg::Grid GridOf(GeoMapf * m)
{
    fhalg::Grid g;
    g.rows = m->nrRows(); g.cols = m->nrCols();
    CellMetres(m,g.dx,g.dy);
    g.v.resize((size_t)(g.rows) * g.cols);
    for(int r = 0; r < g.rows; r++) for(int c = 0; c < g.cols; c++) { float v = m->data[r][c]; g.v[(size_t)(r) * g.cols + c] = pcr::isMV(v) || !std::isfinite(v)? fhalg::NaNf() : v; }
    return g;
}

inline std::shared_ptr<GeoMapf> MapOf(const fhalg::Grid & g, GeoMapf * like)
{
    std::shared_ptr<GeoMapf> m(like->GetCopy0());
    for(int r = 0; r < g.rows; r++) for(int c = 0; c < g.cols; c++) { float v = g.at(r,c); if(std::isfinite(v)) m->data[r][c] = v; else pcr::setMV(m->data[r][c]); }
    return m;
}

// the rows of a table "hours, wind speed, direction it comes from, temperature, humidity" with ; or new lines between
// them; a line that does not start with a number is a header
inline bool ReadWeather(const std::string & text, std::vector<Inputs::WeatherRow> & rows, std::string & err)
{
    std::string line;
    rows.clear();
    for(char ch : text + "\n")
    {
        if(ch != ';' && ch != '\n') { line += (ch == ',' || ch == '\t' || ch == '\r')? ' ' : ch; continue; }
        std::istringstream in(line);
        Inputs::WeatherRow w;
        double hours;
        bool header = line.find_first_not_of(' ') == std::string::npos || std::isalpha((unsigned char)(line[line.find_first_not_of(' ')]));
        if(!header)
        {
            if(!(in >> hours >> w.wind_speed >> w.wind_from_deg >> w.temp >> w.rh)) { err = "The weather needs rows of hours, wind speed, direction, temperature and humidity, not: " + line; return false; }
            w.minutes = hours * 60.0;
            if(!rows.empty() && w.minutes <= rows.back().minutes) { err = "The hours of the weather have to go up"; return false; }
            rows.push_back(w);
        }
        line.clear();
    }
    if(rows.empty()) err = "The weather table has no rows";
    return !rows.empty();
}

inline bool Run(Inputs & in, Outputs & out, std::string & err)
{
    if(!in.DEM || !in.LU) { err = "The fire spread needs an elevation model and a land cover map"; return false; }
    GeoMapf * dem = in.DEM.get();
    int R = dem->nrRows(), C = dem->nrCols();
    if(in.LU->nrRows() != R || in.LU->nrCols() != C || (in.FUEL && (in.FUEL->nrRows() != R || in.FUEL->nrCols() != C))) { err = "The land cover and fuel maps need the rows and columns of the elevation model"; return false; }
    const bool wind_maps = in.WINDEAST && in.WINDNORTH;
    if(wind_maps && (in.WINDEAST->nrRows() != R || in.WINDEAST->nrCols() != C || in.WINDNORTH->nrRows() != R || in.WINDNORTH->nrCols() != C)) { err = "The wind maps need the rows and columns of the elevation model"; return false; }
    if(wind_maps && in.fastwind) { err = "The wind comes from the wind maps or from FastWind, not from both"; return false; }
    if(in.ignitions.empty()) { err = "No ignitions in the area"; return false; }
    fhalg::Grid g_dem = GridOf(dem), g_lu = GridOf(in.LU.get()), g_fuel, g_p, g_t, g_d, g_c, g_cur, g_base, g_density, g_height;
    if(in.FUEL) g_fuel = GridOf(in.FUEL.get());
    fhalg::FireFuels fuels;
    auto same = [&](const std::shared_ptr<GeoMapf> & m) { return m && m->nrRows() == R && m->nrCols() == C; };
    if(same(in.PRECIP)) { g_p = GridOf(in.PRECIP.get()); fuels.precip = &g_p; }
    if(same(in.TMEAN)) { g_t = GridOf(in.TMEAN.get()); fuels.temp = &g_t; }
    if(same(in.DRYSUMMER)) { g_d = GridOf(in.DRYSUMMER.get()); fuels.dry_summer = &g_d; }
    if(same(in.FUELCODES)) { g_c = GridOf(in.FUELCODES.get()); fuels.codes = &g_c; }
    if(same(in.CURING)) { g_cur = GridOf(in.CURING.get()); fuels.curing = &g_cur; }
    if(same(in.CANOPYBASE) && same(in.CANOPYDENSITY))
    {
        g_base = GridOf(in.CANOPYBASE.get()); fuels.canopy_base = &g_base;
        g_density = GridOf(in.CANOPYDENSITY.get()); fuels.canopy_density = &g_density;
        if(same(in.CANOPYHEIGHT)) { g_height = GridOf(in.CANOPYHEIGHT.get()); fuels.canopy_height = &g_height; }
    }
    const int frames = !in.table.empty()? (int)(in.table.size()) : std::max(1,(int)(std::ceil(in.duration_min / std::max(1.0,in.frame_step_min))) + 1);
    out.wind_height = in.fastwind? 6.0 : wind_maps? in.wind_map_height : 10.0;
    std::vector<fhalg::Grid> gu, gv, gt, gr;
    gu.reserve((size_t)(frames)); gv.reserve((size_t)(frames)); gt.reserve((size_t)(frames)); gr.reserve((size_t)(frames));
    // the roughness for FastWind: open land everywhere, because the fire takes the drag of the plants off the wind itself
    // (the wind adjustment factor of the fuel)
    std::shared_ptr<GeoMapf> man = in.MAN;
    if(!man) { man = std::shared_ptr<GeoMapf>(dem->GetCopy0()); man->setAllValue(0.042f); }
    std::shared_ptr<GeoMapf> bh = in.BH? in.BH : std::shared_ptr<GeoMapf>(dem->GetCopy0());
    std::vector<Inputs::WeatherRow> weather;
    std::map<double,std::pair<std::shared_ptr<GeoMapf>,std::shared_ptr<GeoMapf>>> fields;   // the wind of FastWind by direction
    // a field times a factor and turned clockwise by an angle (degrees)
    auto turned = [&](const std::pair<std::shared_ptr<GeoMapf>,std::shared_ptr<GeoMapf>> & field, double factor, double angle)
    {
        const float a = (float)(factor * std::cos(angle * 3.14159265358979 / 180.0)), b = (float)(factor * std::sin(angle * 3.14159265358979 / 180.0));
        std::shared_ptr<GeoMapf> u(field.first->GetCopy()), v(field.second->GetCopy());
        for(int r = 0; r < R; r++) for(int c = 0; c < C; c++)
        {
            float x = field.first->data[r][c], y = field.second->data[r][c];
            if(!pcr::isMV(x) && !pcr::isMV(y)) { u->data[r][c] = a * x + b * y; v->data[r][c] = a * y - b * x; }
        }
        return std::make_pair(u,v);
    };
    // the same wind everywhere: towards the east and the north
    auto even = [&](double speed, double from)
    {
        double a = from * 3.14159265358979 / 180.0;
        std::shared_ptr<GeoMapf> u(dem->GetCopy0()), v(dem->GetCopy0());
        u->setAllValue((float)(-speed * std::sin(a)));
        v->setAllValue((float)(-speed * std::cos(a)));
        return std::make_pair(u,v);
    };
    // the wind of FastWind over the terrain, for the wind that comes in
    auto downscale = [&](int k, std::shared_ptr<GeoMapf> & u, std::shared_ptr<GeoMapf> & v)
    {
        if(in.progress) in.progress((double)(k) / frames,"FastWind for frame " + std::to_string(k + 1) + " of " + std::to_string(frames));
        std::vector<std::shared_ptr<GeoMapf>> ox, oy, oz, op, og;
        std::vector<float> lz = {2,6,12,20,50,100,200,500};
        std::vector<int> ls = {1,1,1,3,3,9,27,81};
        int ret = FastWind(dem,bh.get(),man.get(),lz,ls,u.get(),v.get(),ox,oy,oz,op,og,false,6,10.0f,250,3,0.4f,1.0f,0.25f,0.1f,0.25f,0.41f,FW_MOMENTUM_ITERATIONS,0.5f,1.0f,1.0f,100.0f,nullptr,3,0);
        if(ret < 0 || ox.size() < 2 || oy.size() < 2) { err = "FastWind failed for frame " + std::to_string(k + 1); return false; }
        u = ox[1]; v = oy[1];                                                 // the layer at 6 m
        return true;
    };
    for(int k = 0; k < frames; k++)
    {
        const Inputs::WeatherRow now = !in.table.empty()? in.table[(size_t)(k)] : Inputs::WeatherRow{k * in.frame_step_min,in.wind_speed,in.wind_from_deg,in.temp,in.rh};
        double tmin = now.minutes;
        weather.push_back(now);
        out.frame_minutes.push_back(tmin);
        std::shared_ptr<GeoMapf> u, v, t, rain;
        if(in.use_forecast)
        {
            double h = in.start_hour + tmin / 60.0;
            u = FFForecast::Field(dem,in.run,"u10",h,in.reader,err);
            v = u? FFForecast::Field(dem,in.run,"v10",h,in.reader,err) : nullptr;
            t = v? FFForecast::Field(dem,in.run,"t2m",h,in.reader,err) : nullptr;
            rain = t? FFForecast::Field(dem,in.run,"rain_24h",h,in.reader,err) : nullptr;
            if(!rain) return false;
            if(in.fastwind && !downscale(k,u,v)) return false;
        }else if(wind_maps) { u = in.WINDEAST; v = in.WINDNORTH; }
        else if(in.fastwind)
        {
            // the wind over the terrain grows with the wind that comes in, so one field serves all winds within 2.5 degrees
            const double from = 5.0 * std::round(now.wind_from_deg / 5.0), unit = 10.0;
            auto & field = fields[from];
            if(!field.first)
            {
                std::tie(u,v) = even(unit,from);
                if(!downscale(k,u,v)) return false;
                field = {u,v};
            }
            std::tie(u,v) = turned(field,now.wind_speed / unit,now.wind_from_deg - from);
        }else std::tie(u,v) = even(now.wind_speed,now.wind_from_deg);
        if(!in.fastwind && in.progress) in.progress((double)(k) / frames,"Weather of frame " + std::to_string(k + 1));
        out.wind_u.push_back(u);
        out.wind_v.push_back(v);
        gu.push_back(GridOf(u.get()));
        gv.push_back(GridOf(v.get()));
        gt.push_back(t? GridOf(t.get()) : fhalg::Grid());
        gr.push_back(rain? GridOf(rain.get()) : fhalg::Grid());
    }
    std::vector<fhalg::FireWeather> ws;
    for(size_t k = 0; k < gu.size(); k++)
    {
        fhalg::FireWeather w;
        w.time = out.frame_minutes[k];
        w.u = &gu[k]; w.v = &gv[k];
        w.temp = gt[k].v.empty()? nullptr : &gt[k];
        w.rain24 = gr[k].v.empty()? nullptr : &gr[k];
        w.temp0 = weather[k].temp; w.rh0 = weather[k].rh; w.rain0 = in.rain24;
        ws.push_back(w);
    }
    fhalg::FireOptions opt = in.options;
    opt.duration = in.duration_min;
    opt.wind_height = out.wind_height;
    opt.live_moisture = in.live_moisture;
    opt.curing = in.curing;
    if(in.progress) in.progress(0.95,"Spreading the fire");
    out.result = fhalg::FireSpread(g_dem,g_lu,in.FUEL? &g_fuel : nullptr,ws,in.ignitions,opt,fuels);
    char b[160];
    std::snprintf(b,sizeof(b),"%zu cells burned (%.1f ha) in %.1f hours, %d weather frames%s",out.result.burned,out.result.burned * g_dem.dx * g_dem.dy / 10000.0,in.duration_min / 60.0,frames,in.fastwind? " (wind by FastWind)" : wind_maps? " (wind maps)" : "");
    out.log = b;
    if(opt.embers > 0.0) out.log += ", " + std::to_string(out.result.spots) + " fires started by embers" + (opt.runs > 1? " (the first of " + std::to_string(opt.runs) + " runs; the area is that of the middle one)" : "");
    return true;
}

}

#endif
