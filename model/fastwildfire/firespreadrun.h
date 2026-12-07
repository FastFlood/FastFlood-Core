#ifndef FIRESPREADRUN_H
#define FIRESPREADRUN_H

/*
 * A run of the fire spread (algorithms/fire/firespread.h) on the maps of the models, for the tool FireSpread and the
 * command line of FastWildfire:
 *  - the fuels of FastWildfire: the land cover (ESA WorldCover) and its flammability map
 *  - the weather of every frame (every frame_step minutes): constant, or an ECMWF forecast from an hour of a run (the
 *    10 m wind, the 2 m temperature and the rain of the 24 hours before; model/fastmodeldata/fastmodelforecast.h)
 *  - optionally the wind of every frame downscaled over the terrain and the buildings by FastWind (the forecast wind as
 *    its boundary condition at 10 m, its wind at 2 m to the fire): valleys, ridges and lee sides steer the fire
 */

#include <memory>
#include <vector>
#include <string>
#include <functional>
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
    //(the fuel models: the climate of the cells (annual rain mm, mean temperature C, dry summer 0/1) or the Scott and
    // Burgan codes directly; the curing of the herbs 0..1 (FastWildfire: from the drought factor of the soil moisture))
    std::shared_ptr<GeoMapf> PRECIP, TMEAN, DRYSUMMER, FUELCODES, CURING;
    double curing = NAN;
    std::vector<std::pair<int,int>> ignitions;          // rows and columns
    double duration_min = 360.0, frame_step_min = 60.0;
    double live_moisture = 100.0;
    //(constant weather)
    double wind_speed = 5.0, wind_from_deg = 270.0, temp = 25.0, rh = 30.0, rain24 = 0.0;
    //(the forecast)
    bool use_forecast = false;
    FFForecast::Run run;
    double start_hour = 0.0;                            // hours after the run of the ignition
    FFForecast::RegionReader reader;
    //(FastWind)
    bool fastwind = false;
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

// a roughness (Manning) of the land cover when there is none, for FastWind
inline std::shared_ptr<GeoMapf> RoughnessOfLandCover(GeoMapf * lu)
{
    std::shared_ptr<GeoMapf> m(lu->GetCopy0());
    for(int r = 0; r < m->nrRows(); r++) for(int c = 0; c < m->nrCols(); c++)
    {
        float v = lu->data[r][c];
        int cls = pcr::isMV(v)? 0 : (int)(std::lround(v));
        float n = 0.05f;
        switch(cls) { case 10: n = 0.12f; break; case 20: n = 0.08f; break; case 30: n = 0.05f; break; case 40: n = 0.06f; break; case 50: n = 0.10f; break; case 60: n = 0.03f; break; case 80: n = 0.02f; break; case 95: n = 0.10f; break; default: break; }
        m->data[r][c] = n;
    }
    return m;
}

inline bool Run(Inputs & in, Outputs & out, std::string & err)
{
    if(!in.DEM || !in.LU) { err = "The fire spread needs an elevation model and a land cover map"; return false; }
    GeoMapf * dem = in.DEM.get();
    int R = dem->nrRows(), C = dem->nrCols();
    if(in.LU->nrRows() != R || in.LU->nrCols() != C || (in.FUEL && (in.FUEL->nrRows() != R || in.FUEL->nrCols() != C))) { err = "The land cover and fuel maps need the rows and columns of the elevation model"; return false; }
    if(in.ignitions.empty()) { err = "No ignitions in the area"; return false; }
    fhalg::Grid g_dem = GridOf(dem), g_lu = GridOf(in.LU.get()), g_fuel, g_p, g_t, g_d, g_c, g_cur;
    if(in.FUEL) g_fuel = GridOf(in.FUEL.get());
    fhalg::FireFuels fuels;
    auto same = [&](const std::shared_ptr<GeoMapf> & m) { return m && m->nrRows() == R && m->nrCols() == C; };
    if(same(in.PRECIP)) { g_p = GridOf(in.PRECIP.get()); fuels.precip = &g_p; }
    if(same(in.TMEAN)) { g_t = GridOf(in.TMEAN.get()); fuels.temp = &g_t; }
    if(same(in.DRYSUMMER)) { g_d = GridOf(in.DRYSUMMER.get()); fuels.dry_summer = &g_d; }
    if(same(in.FUELCODES)) { g_c = GridOf(in.FUELCODES.get()); fuels.codes = &g_c; }
    if(same(in.CURING)) { g_cur = GridOf(in.CURING.get()); fuels.curing = &g_cur; }
    int frames = std::max(1,(int)(std::ceil(in.duration_min / std::max(1.0,in.frame_step_min))) + 1);
    out.wind_height = in.fastwind? 2.0 : 10.0;
    std::vector<fhalg::Grid> gu, gv, gt, gr;
    gu.reserve((size_t)(frames)); gv.reserve((size_t)(frames)); gt.reserve((size_t)(frames)); gr.reserve((size_t)(frames));
    std::shared_ptr<GeoMapf> man = in.MAN? in.MAN : RoughnessOfLandCover(in.LU.get());
    std::shared_ptr<GeoMapf> bh = in.BH? in.BH : std::shared_ptr<GeoMapf>(dem->GetCopy0());
    for(int k = 0; k < frames; k++)
    {
        double tmin = k * in.frame_step_min;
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
        }else
        {
            double a = in.wind_from_deg * 3.14159265358979 / 180.0;
            u = std::shared_ptr<GeoMapf>(dem->GetCopy0()); u->setAllValue((float)(-in.wind_speed * std::sin(a)));
            v = std::shared_ptr<GeoMapf>(dem->GetCopy0()); v->setAllValue((float)(-in.wind_speed * std::cos(a)));
        }
        if(in.fastwind)
        {
            if(in.progress) in.progress((double)(k) / frames,"FastWind for frame " + std::to_string(k + 1) + " of " + std::to_string(frames));
            std::vector<std::shared_ptr<GeoMapf>> ox, oy, oz, op, og;
            std::vector<float> lz = {2,6,12,20,50,100,200,500};
            std::vector<int> ls = {1,1,1,3,3,9,27,81};
            int ret = FastWind(dem,bh.get(),man.get(),lz,ls,u.get(),v.get(),ox,oy,oz,op,og,false,6,10.0f,250,3,0.4f,1.0f,0.25f,0.1f,0.25f,0.41f,0,0.5f,1.0f,1.0f,100.0f,nullptr,3,0);
            if(ret < 0 || ox.empty() || oy.empty()) { err = "FastWind failed for frame " + std::to_string(k + 1); return false; }
            u = ox[0]; v = oy[0];
        }else if(in.progress) in.progress((double)(k) / frames,"Weather of frame " + std::to_string(k + 1));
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
        w.temp0 = in.temp; w.rh0 = in.rh; w.rain0 = in.rain24;
        ws.push_back(w);
    }
    fhalg::FireOptions opt;
    opt.duration = in.duration_min;
    opt.wind_height = out.wind_height;
    opt.live_moisture = in.live_moisture;
    opt.curing = in.curing;
    if(in.progress) in.progress(0.95,"Spreading the fire");
    out.result = fhalg::FireSpread(g_dem,g_lu,in.FUEL? &g_fuel : nullptr,ws,in.ignitions,opt,fuels);
    char b[160];
    std::snprintf(b,sizeof(b),"%zu cells burned (%.1f ha) in %.1f hours, %d weather frames%s",out.result.burned,out.result.burned * g_dem.dx * g_dem.dy / 10000.0,in.duration_min / 60.0,frames,in.fastwind? " (wind by FastWind)" : "");
    out.log = b;
    return true;
}

}

#endif
