#ifndef TSMODEL_H
#define TSMODEL_H

/*
 * A tsunami from its source to the coast, with the multiphase solver of FastHazard (model/multiphase: shallow water,
 * dispersive waves in hyperbolic form where the water is deep enough and they do not break, wetting and drying, the
 * run-up over the land).
 *
 *  - one grid (the source is in or near the area), or two: an ocean grid (coarse, open edges) that carries the waves
 *    from the source, and the coastal grid inside it (fine, dispersive), whose edges follow the ocean grid: in a band
 *    along them the water level and the flow are relaxed towards those of the ocean grid, interpolated in space and in
 *    time (records every few seconds of the ocean grid over the area of the coastal grid). The coastal grid starts a
 *    while before the waves reach it
 *  - the source on every grid it covers: the sea floor moves (land subsides or rises with it), the sea surface takes
 *    its smoothed change (tssource.h), a crater changes the surface, a landslide is released as material
 *  - results: the largest height of the sea surface above the still level (where there is water), the largest depth
 *    on the land (inundation), the largest speed, the time of arrival (the surface 5 cm off the still level), the
 *    initial change of the surface, the sea floor after the event, and on the ocean grid the largest height
 *
 * Elevations relative to the still water level 0 of the grids; level: the sea level of the run (tide, sea level rise).
 */

#include "tssource.h"
#include "../multiphase/mpsolver.h"
#include "../multiphase/mpcoast.h"
#include <vector>
#include <string>
#include <functional>
#include <memory>
#include <cmath>
#include <algorithm>

namespace ts
{

// a grid of the model: its elevation (NaN: outside), cells, and where places are on it
struct ModelGrid
{
    Grid g;                        // cells and coordinates (meters)
    std::vector<double> z;         // elevation relative to the still level of the run (NaN outside)
};

enum class SourceKind { Earthquake, Crater, Landslide, Displacement };

struct Landslide { double lon = 0, lat = 0, radius = 500.0, thickness = 20.0, alpha = 0.6; };

struct Source
{
    SourceKind kind = SourceKind::Earthquake;
    Quake quake;
    Crater crater;
    Landslide slide;
    // a displacement map (uz, m) given on a grid: a function of the place (x, y of the grid of the run) gives it
    std::function<double(const Grid &, int r, int c)> displacement;
    bool tanioka = true, kajiura = true;
    // after the source is on a grid: anything more on its state (a flow that goes with the initial wave, say)
    std::function<void(mp::MPSolver &)> after;
    // the place of the source (longitude, latitude)
    void Place(double & lon, double & lat) const
    {
        if(kind == SourceKind::Crater) { lon = crater.lon; lat = crater.lat; }
        else if(kind == SourceKind::Landslide) { lon = slide.lon; lat = slide.lat; }
        else { lon = quake.lon; lat = quake.lat; }
    }
};

struct Settings
{
    double level = 0.0;            // still water level of the run (m)
    double duration = 7200.0;      // s, from the event
    bool dispersive = true;        // on the coastal grid
    bool dispersive_ocean = false;
    double manning = 0.025;
    double arrival = 0.05;         // m off the still level: the wave has arrived
    double wet = 0.01;             // m of water on land: inundated
    int band = 12;                 // cells of the relaxation band of the coastal grid
    double record_dt = 10.0;       // s between the records of the ocean grid for the coastal grid
    double lead = 600.0;           // s before the waves reach the coastal grid that it starts
    double frame_dt = 0.0;         // s between frames (0: none)
};

struct Results
{
    std::vector<float> wave_max, inundation, speed_max, arrival, initial, floor;   // the coastal grid
    std::vector<float> ocean_wave_max, ocean_arrival;                             // the ocean grid (two grids)
    double max_wave = 0, max_inundation = 0, run_up = 0, inundated_m2 = 0, first_arrival_s = -1;
    double moment = 0, mw = 0, slip = 0, length_km = 0, width_km = 0;
    std::string report, error;
    bool nested = false;
};

namespace detail
{
// the source on a grid of the solver: the floor and the surface change; initial: the change of the surface
inline void ApplySource(const Source & src, const ModelGrid & mg, mp::MPSolver & s, double level, std::vector<double> & initial)
{
    const Grid & g = mg.g;
    size_t n = (size_t)(g.nr) * g.nc;
    initial.assign(n,0.0);
    std::vector<double> depth(n,0.0);
    for(size_t i = 0; i < n; i++) depth[i] = s.active[i]? std::max(0.0,level - s.z[i]) : 0.0;
    std::vector<double> dz, eta;
    if(src.kind == SourceKind::Earthquake || src.kind == SourceKind::Displacement)
    {
        std::vector<float> ux, uy, uz;
        if(src.kind == SourceKind::Earthquake) QuakeDisplacement(src.quake,g,ux,uy,uz);
        else
        {
            ux.assign(n,0.0f); uy.assign(n,0.0f); uz.assign(n,0.0f);
            for(int r = 0; r < g.nr; r++) for(int c = 0; c < g.nc; c++) uz[(size_t)(r) * g.nc + c] = (float)(src.displacement? src.displacement(g,r,c) : 0.0);
        }
        FloorChange(g,s.z,ux,uy,uz,dz,src.tanioka);
        if(src.kajiura) Kajiura(g,depth,dz,eta); else eta = dz;
        for(size_t i = 0; i < n; i++)
        {
            if(!s.active[i]) continue;
            double hold = s.h[i];
            s.z[i] += dz[i];
            // the water: its surface moves by the smoothed change, the floor by its own
            if(hold > s.p.h_dry)
            {
                double h = std::max(0.0,hold + eta[i] - dz[i]);
                s.h[i] = h; s.hs[i] = 0.0; s.hr[i] = h;
                initial[i] = eta[i];
            }
        }
    }else if(src.kind == SourceKind::Crater)
    {
        CraterDisplacement(src.crater,g,eta);
        for(size_t i = 0; i < n; i++)
        {
            if(!s.active[i] || s.h[i] <= s.p.h_dry) continue;
            double h = std::max(0.0,s.h[i] + eta[i]);
            s.h[i] = h; s.hs[i] = 0.0; s.hr[i] = h;
            initial[i] = eta[i];
        }
    }else
    {
        //a landslide: the ground within the radius is released (the floor lowered by the thickness, the material put
        //on it), in water as a mixture with the water above it
        double cx, cy;
        g.to_grid(src.slide.lon,src.slide.lat,cx,cy);
        double R = std::max(1.0,src.slide.radius);
        for(int r = 0; r < g.nr; r++) for(int c = 0; c < g.nc; c++)
        {
            size_t i = (size_t)(r) * g.nc + c;
            double d = std::hypot(g.X(c) - cx,g.Y(r) - cy);
            if(!s.active[i] || d > R) continue;
            double t = src.slide.thickness * (1.0 - (d / R) * (d / R));
            if(t <= 0.0) continue;
            double water = s.h[i];
            s.z[i] -= t;
            double h = water + t;
            double a = src.slide.alpha * t / h;
            s.SetMaterial(r,c,h,a);
        }
    }
    if(src.after) src.after(s);
    s.Touch();
}

// bilinear value of a field of a grid at x, y (NaN outside or where a corner is outside the model)
inline double Sample(const Grid & g, const std::vector<float> & f, double x, double y)
{
    double cf = (x - g.x0) / g.dx - 0.5, rf = (y - g.y0) / g.dy - 0.5;
    int c0 = (int)(std::floor(cf)), r0 = (int)(std::floor(rf));
    double fx = cf - c0, fy = rf - r0;
    double v = 0.0, w = 0.0;
    for(int a = 0; a < 2; a++) for(int b = 0; b < 2; b++)
    {
        int r = std::clamp(r0 + a,0,g.nr - 1), c = std::clamp(c0 + b,0,g.nc - 1);
        float x1 = f[(size_t)(r) * g.nc + c];
        if(!std::isfinite(x1)) continue;
        double wt = (a? fy : 1.0 - fy) * (b? fx : 1.0 - fx);
        v += wt * x1; w += wt;
    }
    return w > 1e-9? v / w : NAN;
}

inline void SetupSolver(const ModelGrid & mg, const Settings & st, bool dispersive, mp::MPSolver & s)
{
    s.p = mp::MPParams();
    s.p.manning = st.manning;
    s.p.dt_max = 60.0;             // the Courant number sets the step: seconds on a grid of kilometres
    s.p.dispersive = dispersive;
    s.p.open_boundaries = s.p.open_sea = true;
    s.p.entrainment = 0.0;
    s.Init(mg.g.nr,mg.g.nc,std::fabs(mg.g.dx),std::fabs(mg.g.dy));
    for(size_t i = 0; i < mg.z.size(); i++)
    {
        if(!std::isfinite(mg.z[i])) { s.active[i] = 0; s.z[i] = 0.0; continue; }
        s.z[i] = mg.z[i];
    }
    mp::MPFillSea(s,st.level,-1,true);
}
}

// a run. ocean: the ocean grid (nullptr: one grid); progress(fraction, text): false stops it; frame(t, which, solver):
// at the frame times (which 0 the coastal grid, 1 the ocean grid)
inline Results Run(const ModelGrid & coast, const ModelGrid * ocean, const Source & src, const Settings & st,
                   const std::function<bool(double, const std::string &)> & progress = nullptr,
                   const std::function<void(double, int, const mp::MPSolver &)> & frame = nullptr)
{
    Results res;
    res.nested = ocean != nullptr;
    if(src.kind == SourceKind::Earthquake)
    {
        Quake q = src.quake;
        q.Complete();
        res.moment = q.Moment(); res.mw = q.mw; res.slip = q.slip_m; res.length_km = q.length_km; res.width_km = q.width_km;
    }
    size_t nc_ = coast.z.size();
    auto prog = [&](double f, const std::string & t) { return progress? progress(f,t) : true; };
    //the coastal grid
    mp::MPSolver cs;
    detail::SetupSolver(coast,st,st.dispersive,cs);
    std::vector<double> initial;
    detail::ApplySource(src,coast,cs,st.level,initial);
    res.initial.assign(nc_,NAN);
    for(size_t i = 0; i < nc_; i++) if(cs.active[i]) res.initial[i] = (float)(initial[i]);
    std::vector<double> z0 = cs.z;      // the floor after the event (land that subsided stays lower)
    std::vector<float> eta_max(nc_,-1e30f), arrival(nc_,NAN);
    // the arrival: at sea the surface off the still level, on land the first water
    auto track = [&](mp::MPSolver & s, std::vector<float> & emax, std::vector<float> & arr, double t)
    {
        for(size_t i = 0; i < s.h.size(); i++)
        {
            if(!s.active[i] || s.h[i] <= 1e-4) continue;
            double e = s.z[i] + s.h[i] - st.level;
            if(e > emax[i]) emax[i] = (float)(e);
            if(std::isfinite(arr[i])) continue;
            if(s.z[i] < st.level - st.arrival? std::fabs(e) > st.arrival : (s.z[i] > st.level && s.h[i] > st.wet)) arr[i] = (float)(t);
        }
    };
    //the ocean grid: run to the end, with records over the coastal grid
    struct Record { double t; std::vector<float> eta, u, v; };
    std::vector<Record> recs;
    Grid rec_g;                         // the window of the ocean grid over the coastal grid
    double t_reach = 0.0;               // the waves reach the edge of the coastal grid
    if(ocean != nullptr)
    {
        mp::MPSolver os;
        detail::SetupSolver(*ocean,st,st.dispersive_ocean,os);
        std::vector<double> oinit;
        detail::ApplySource(src,*ocean,os,st.level,oinit);
        res.ocean_wave_max.assign(ocean->z.size(),-1e30f);
        res.ocean_arrival.assign(ocean->z.size(),NAN);
        // the window: the cells of the ocean grid over the coastal grid, with a margin of two cells
        const Grid & og = ocean->g;
        double xa = std::min(coast.g.x0,coast.g.x0 + coast.g.nc * coast.g.dx), xb = std::max(coast.g.x0,coast.g.x0 + coast.g.nc * coast.g.dx);
        double ya = std::min(coast.g.y0,coast.g.y0 + coast.g.nr * coast.g.dy), yb = std::max(coast.g.y0,coast.g.y0 + coast.g.nr * coast.g.dy);
        int c0 = std::clamp((int)(std::floor((xa - og.x0) / og.dx)) - 2,0,og.nc - 1), c1 = std::clamp((int)(std::ceil((xb - og.x0) / og.dx)) + 2,0,og.nc - 1);
        int r0 = (int)(std::floor((og.dy < 0? yb - og.y0 : ya - og.y0) / og.dy)) - 2, r1 = (int)(std::ceil((og.dy < 0? ya - og.y0 : yb - og.y0) / og.dy)) + 2;
        r0 = std::clamp(r0,0,og.nr - 1); r1 = std::clamp(r1,0,og.nr - 1);
        rec_g = og;
        rec_g.nr = r1 - r0 + 1; rec_g.nc = c1 - c0 + 1;
        rec_g.x0 = og.x0 + c0 * og.dx; rec_g.y0 = og.y0 + r0 * og.dy;
        auto record = [&](mp::MPSolver & s)
        {
            Record rc;
            rc.t = s.time;
            size_t m = (size_t)(rec_g.nr) * rec_g.nc;
            rc.eta.assign(m,NAN); rc.u.assign(m,NAN); rc.v.assign(m,NAN);
            bool moved = false;
            for(int r = 0; r < rec_g.nr; r++) for(int c = 0; c < rec_g.nc; c++)
            {
                size_t i = s.Id(r + r0,c + c0), k = (size_t)(r) * rec_g.nc + c;
                if(!s.active[i] || s.h[i] <= st.wet) continue;    // (dry: the coastal grid keeps its own state)
                double h = s.h[i];
                double e = s.z[i] + h - st.level;
                rc.eta[k] = (float)(e);
                rc.u[k] = (float)(h > 1e-3? s.hu[i] / h : 0.0);
                rc.v[k] = (float)(h > 1e-3? s.hv[i] / h : 0.0);
                if(std::fabs(e) > 0.5 * st.arrival && s.z[i] < st.level) moved = true;
            }
            if(moved && t_reach <= 0.0) t_reach = s.time;
            recs.push_back(std::move(rc));
        };
        record(os);
        double next_rec = st.record_dt, next_frame = st.frame_dt;
        if(frame && st.frame_dt > 0.0) frame(0.0,1,os);
        bool stop = false;
        os.RunTo(st.duration,[&](mp::MPSolver & s)
        {
            track(s,res.ocean_wave_max,res.ocean_arrival,s.time);
            if(s.time >= next_rec) { record(s); next_rec += st.record_dt; }
            if(frame && st.frame_dt > 0.0 && s.time >= next_frame) { frame(s.time,1,s); next_frame += st.frame_dt; }
            if(!prog(0.5 * s.time / st.duration,"the ocean")) { stop = true; return false; }
            return true;
        });
        if(stop) { res.error = "Stopped"; return res; }
        for(float & v : res.ocean_wave_max) if(v < -1e29f) v = NAN;
        if(t_reach <= 0.0)
        {
            res.report = "The waves of the ocean grid did not reach the coastal grid within the duration";
            t_reach = st.duration;
        }
    }
    //the coastal grid: from a while before the waves reach it (two grids), with its edges relaxed towards the ocean grid
    double t_start = ocean != nullptr? std::max(0.0,t_reach - st.lead) : 0.0;
    cs.time = t_start;
    std::vector<float> wsum;                 // the relaxation weight of the band cells (0: not in the band)
    std::vector<double> bx, by;              // and their places
    std::vector<size_t> band;
    if(ocean != nullptr)
    {
        // the band: the cells within nb cells of an open edge, an edge cell of the grid in the sea; edges on land or
        // outside the model are walls of the coastal grid and are not relaxed
        wsum.assign(nc_,0.0f);
        int nb = std::max(2,st.band);
        std::vector<int> dist(nc_,-1);
        std::vector<size_t> front;
        for(int r = 0; r < coast.g.nr; r++) for(int c = 0; c < coast.g.nc; c++)
        {
            if(r != 0 && c != 0 && r != coast.g.nr - 1 && c != coast.g.nc - 1) continue;
            size_t i = (size_t)(r) * coast.g.nc + c;
            if(cs.active[i] && cs.z[i] < st.level) { dist[i] = 0; front.push_back(i); }
        }
        for(int d = 1; d < nb && !front.empty(); d++)
        {
            std::vector<size_t> next;
            for(size_t i : front)
            {
                int r = (int)(i / coast.g.nc), c = (int)(i % coast.g.nc);
                const int dr[4] = {1,-1,0,0}, dc[4] = {0,0,1,-1};
                for(int k = 0; k < 4; k++)
                {
                    int rr = r + dr[k], cc = c + dc[k];
                    if(rr < 0 || cc < 0 || rr >= coast.g.nr || cc >= coast.g.nc) continue;
                    size_t j = (size_t)(rr) * coast.g.nc + cc;
                    if(dist[j] >= 0 || !cs.active[j]) continue;
                    dist[j] = d; next.push_back(j);
                }
            }
            front.swap(next);
        }
        for(int r = 0; r < coast.g.nr; r++) for(int c = 0; c < coast.g.nc; c++)
        {
            size_t i = (size_t)(r) * coast.g.nc + c;
            if(dist[i] < 0) continue;
            double f = 1.0 - (double)(dist[i]) / nb;
            wsum[i] = (float)(f * f);
            band.push_back(i);
            bx.push_back(coast.g.X(c)); by.push_back(coast.g.Y(r));
        }
    }
    size_t ri = 0;
    auto relax = [&](mp::MPSolver & s)
    {
        if(recs.size() < 2) return;
        while(ri + 2 < recs.size() && recs[ri + 1].t <= s.time) ri++;
        const Record & a = recs[ri];
        const Record & b = recs[std::min(ri + 1,recs.size() - 1)];
        double f = b.t > a.t? std::clamp((s.time - a.t) / (b.t - a.t),0.0,1.0) : 0.0;
        for(size_t k = 0; k < band.size(); k++)
        {
            size_t i = band[k];
            double ea = detail::Sample(rec_g,a.eta,bx[k],by[k]), eb = detail::Sample(rec_g,b.eta,bx[k],by[k]);
            if(!std::isfinite(ea) || !std::isfinite(eb)) continue;
            double e = (1.0 - f) * ea + f * eb;
            double u = (1.0 - f) * detail::Sample(rec_g,a.u,bx[k],by[k]) + f * detail::Sample(rec_g,b.u,bx[k],by[k]);
            double v = (1.0 - f) * detail::Sample(rec_g,a.v,bx[k],by[k]) + f * detail::Sample(rec_g,b.v,bx[k],by[k]);
            if(!std::isfinite(u)) u = 0.0;
            if(!std::isfinite(v)) v = 0.0;
            double ht = std::max(0.0,st.level + e - s.z[i]);
            double w = wsum[i];
            double h = s.h[i] + w * (ht - s.h[i]);
            double hu = s.hu[i] + w * (ht * u - s.hu[i]);
            double hv = s.hv[i] + w * (ht * v - s.hv[i]);
            s.h[i] = h; s.hr[i] = h; s.hs[i] = 0.0; s.hu[i] = hu; s.hv[i] = hv;
        }
        s.Touch();
    };
    if(ocean != nullptr) relax(cs);
    double next_frame = st.frame_dt > 0.0? std::ceil(t_start / st.frame_dt) * st.frame_dt : 0.0;
    if(frame && st.frame_dt > 0.0) { frame(t_start,0,cs); next_frame += st.frame_dt; }
    bool stop = false;
    cs.RunTo(st.duration,[&](mp::MPSolver & s)
    {
        if(ocean != nullptr) relax(s);
        track(s,eta_max,arrival,s.time);
        if(frame && st.frame_dt > 0.0 && s.time >= next_frame) { frame(s.time,0,s); next_frame += st.frame_dt; }
        double base = ocean != nullptr? 0.5 : 0.0, span = ocean != nullptr? 0.5 : 1.0;
        if(!prog(base + span * (s.time - t_start) / std::max(1.0,st.duration - t_start),"the coast")) { stop = true; return false; }
        return true;
    });
    if(stop) { res.error = "Stopped"; return res; }
    //the results of the coastal grid
    const Grid & g = coast.g;
    double cell = std::fabs(g.dx * g.dy);
    res.wave_max.assign(nc_,NAN); res.inundation.assign(nc_,NAN); res.speed_max.assign(nc_,NAN); res.arrival.assign(nc_,NAN); res.floor.assign(nc_,NAN);
    for(size_t i = 0; i < nc_; i++)
    {
        if(!cs.active[i]) continue;
        res.floor[i] = (float)(z0[i]);
        bool land = std::isfinite(coast.z[i]) && coast.z[i] > st.level;
        if(eta_max[i] > -1e29f) res.wave_max[i] = eta_max[i];
        if(std::isfinite(arrival[i])) res.arrival[i] = arrival[i] / 60.0f;
        if(cs.v_max[i] > 0.0) res.speed_max[i] = (float)(cs.v_max[i]);
        if(land && cs.h_max[i] > st.wet)
        {
            res.inundation[i] = (float)(cs.h_max[i]);
            res.max_inundation = std::max(res.max_inundation,cs.h_max[i]);
            res.inundated_m2 += cell;
            res.run_up = std::max(res.run_up,z0[i] - st.level);
        }
        if(!land && eta_max[i] > -1e29f) res.max_wave = std::max(res.max_wave,(double)(eta_max[i]));
        // the first arrival: on the land, else at sea next to the coast
        if(land && std::isfinite(arrival[i]) && (res.first_arrival_s < 0 || arrival[i] < res.first_arrival_s)) res.first_arrival_s = arrival[i];
    }
    if(res.first_arrival_s < 0)
    {
        for(int r = 0; r < g.nr; r++) for(int c = 0; c < g.nc; c++)
        {
            size_t i = (size_t)(r) * g.nc + c;
            if(!std::isfinite(arrival[i])) continue;
            bool coastal = false;
            for(int dr = -1; dr <= 1 && !coastal; dr++) for(int dc = -1; dc <= 1; dc++)
            {
                int rr = r + dr, cc = c + dc;
                if(rr < 0 || cc < 0 || rr >= g.nr || cc >= g.nc) continue;
                double zz = coast.z[(size_t)(rr) * g.nc + cc];
                if(std::isfinite(zz) && zz > st.level) { coastal = true; break; }
            }
            if(coastal && (res.first_arrival_s < 0 || arrival[i] < res.first_arrival_s)) res.first_arrival_s = arrival[i];
        }
    }
    char fa[32];
    std::snprintf(fa,sizeof(fa),"%.1f min",res.first_arrival_s / 60.0);
    std::string first = res.first_arrival_s < 0? std::string("none") : std::string(fa);
    char b[400];
    std::snprintf(b,sizeof(b),"largest wave %.2f m, %.3g km2 inundated, up to %.2f m deep and %.1f m above the sea; first arrival %s",
                  res.max_wave,res.inundated_m2 / 1e6,res.max_inundation,res.run_up,
                  first.c_str());
    res.report = (res.report.empty()? std::string() : res.report + "; ") + b;
    return res;
}

}

#endif
