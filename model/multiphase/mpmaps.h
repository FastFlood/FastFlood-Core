#ifndef MPMAPS_H
#define MPMAPS_H

/**
 * The multiphase solver (mpsolver.h) on maps: a run from an elevation model and maps of the released material, the
 * erodible bed and inflows, with the results as maps and frames during the run.
 *
 * Used by the tools SimulateDebrisFlow and SimulateLandslideDynamic (visualization/fhmultiphase.cpp) and the tests.
 */

#include "mpsolver.h"
#include "mpcoast.h"
#include "mpsolver_gpu.h"
#include "map/map.h"
#include <memory>
#include <string>
#include <functional>

// (M_PI is not in standard C++: strict compilers, MinGW with -std=c++20, leave it out of <cmath>)
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace mp
{

// a material: the parameters of the solver for a kind of flow (the rest of MPParams stays as given)
struct MPMaterial
{
    std::string name;
    double alpha;          // solid fraction of the released material
    double friction_deg;   // basal friction angle
    double grain_size;     // m, the mean of the larger grains
    double fines;          // the share of the solids that is clay and silt
    double fine_size;      // m, their mean size
    double manning;        // of the water
    double rho_f;          // the pore fluid (1.2: air, a dry avalanche)
    double r_rel;          // pore pressure of the released material relative to that at rest
    double cohesion;       // Pa, on top of the yield stress of the fines
    MPMixtureGiven given = {};             // what does not follow from the grains
};

inline std::vector<MPMaterial> MPMaterials()
{
    // typical values from the literature. Viscosity, yield stress, the drag between the phases and the time that the pore pressure needs
    // to leak away follow from the grains (mpgrains.h). Mud runs far because its clay and silt keep the larger grains afloat; the debris
    // flow also starts nearly liquefied, as measured in the flume of the USGS (Iverson 1997, George and Iverson 2014)
    return {
        {"debris flow",0.60,30.0,0.01,0.10,2e-5,0.04,1000.0,1.48,0.0},
        {"mudflow",0.45,22.0,0.0005,0.60,5e-6,0.05,1000.0,1.0,0.0},
        {"granular (dry)",0.60,32.0,0.05,0.0,1e-5,0.0,1.2,0.0,0.0},
        {"rock avalanche",0.62,25.0,0.3,0.0,1e-5,0.0,1.2,0.0,0.0},
        {"landslide (saturated soil)",0.58,28.0,0.002,0.20,1e-5,0.04,1000.0,1.0,2000.0},
        {"water",0.0,0.0,0.001,0.0,1e-5,0.035,1000.0,1.0,0.0},
    };
}

inline bool MPMaterialByName(const std::string & name, MPMaterial & m)
{
    for(const MPMaterial & x : MPMaterials()) if(x.name == name) { m = x; return true; }
    return false;
}

inline void MPApplyMaterial(const MPMaterial & m, MPParams & p)
{
    p.mu_s = std::tan(m.friction_deg * M_PI / 180.0);
    p.mu_2 = std::tan(std::min(80.0,m.friction_deg + 12.0) * M_PI / 180.0);
    p.grains.size = m.grain_size;
    p.grains.fines = m.fines;
    p.grains.fine_size = m.fine_size;
    p.given = m.given;
    p.manning = m.manning;
    p.rho_f = m.rho_f;
    p.cohesion = m.cohesion;
}

// the inputs of a run on maps (all maps on the grid of the elevation; nullptr: none)
struct MPMapInputs
{
    const GeoMapf * dem = nullptr;
    const GeoMapf * release = nullptr;     // depth of the released material (m)
    const GeoMapf * release_alpha = nullptr;     // its solid fraction per cell (missing values: alpha)
    std::array<const GeoMapf *,MP_PROPERTIES> properties{};       // of the released solids per cell (missing: of the material); MP_MU as an angle, degrees
    const GeoMapf * erodible = nullptr;    // depth of the bed that can be entrained (m)
    double erodible_value = 0.0;           // a uniform depth instead of the map
    MPParams params;
    double alpha = 0.6;                    // solid fraction of the released material
    double r_rel = 1.0;                    // its pore pressure relative to hydrostatic
    std::vector<MPInflow> inflows;
    double duration = 600.0;               // s
    int frames = 0;                        // frames written during the run (0: none)
    std::function<bool(MPSolver &, std::string &)> prepare;   // changes the solver after the setup (the sea, wave makers)
    // the GPU: a function that runs work on a device (gpu(f, err), as FHWithGpu); empty: the CPU. gpu_required: an
    // error when the GPU cannot, else the CPU then (MPMapResults::gpu_note says why). Runs with dispersive waves or wave
    // makers stay on the CPU.
    std::function<bool(const std::function<bool(fhcompute::Device &, std::string &)> &, std::string &)> gpu;
    bool gpu_required = false;
};

// the results: maps on the grid of the elevation
struct MPMapResults
{
    std::unique_ptr<GeoMapf> h_max, v_max, a_peak, deposit, eroded, arrival, final_velocity, level_max;
    double volume_start = 0, volume_end = 0, volume_in = 0, volume_out = 0;
    long long steps = 0;
    double time = 0;
    std::string device = "CPU";
    std::string gpu_note;
    std::string error;
};

// a map of a field of the solver (a copy of the grid of the elevation, MV outside the model)
inline std::unique_ptr<GeoMapf> MPFieldMap(const MPSolver & s, const GeoMapf * dem, const std::vector<double> & v, bool mv_dry = false, const std::vector<double> * h = nullptr)
{
    std::unique_ptr<GeoMapf> m(dem->GetCopy0());
    for(int r = 0; r < s.nr; r++) for(int c = 0; c < s.nc; c++)
    {
        size_t i = s.Id(r,c);
        if(!s.active[i] || (mv_dry && h != nullptr && (*h)[i] <= 0.001)) { pcr::setMV(m->data[r][c]); continue; }
        m->data[r][c] = (float)(v[i]);
    }
    return m;
}

// the speed of every cell (m/s)
inline std::vector<double> MPSpeed(const MPSolver & s)
{
    std::vector<double> v(s.h.size(),0.0);
    for(size_t i = 0; i < v.size(); i++) if(s.h[i] > s.p.h_dry) v[i] = std::hypot(s.hu[i],s.hv[i]) / s.h[i];
    return v;
}

// sets up a solver from the maps (false with err when an input does not fit)
inline bool MPSetup(const MPMapInputs & in, MPSolver & s, std::string & err)
{
    const GeoMapf * dem = in.dem;
    if(dem == nullptr) { err = "No elevation model"; return false; }
    int R = dem->nrRows(), C = dem->nrCols();
    for(const GeoMapf * m : {in.release,in.erodible,in.release_alpha,in.properties[0],in.properties[1],in.properties[2],in.properties[3],in.properties[4],in.properties[5]})
    {
        if(m != nullptr && (m->nrRows() != R || m->nrCols() != C)) { err = "A map is not on the grid of the elevation model (" + std::to_string(m->nrRows()) + " x " + std::to_string(m->nrCols()) + ")"; return false; }
    }
    // cells in meters, also for a DEM in degrees
    double dx = std::fabs(dem->cellSizeX()), dy = std::fabs(dem->cellSizeY());
    if(dx < 0.01)
    {
        GeoMapf * d = const_cast<GeoMapf *>(dem);
        dx = d->CellSizeXApproximateMeters(); dy = d->CellSizeYApproximateMeters();
    }
    s.p = in.params;
    s.Init(R,C,dx,dy);
    s.inflows = in.inflows;
    for(int r = 0; r < R; r++) for(int c = 0; c < C; c++)
    {
        size_t i = s.Id(r,c);
        float z = dem->data[r][c];
        if(pcr::isMV(z) || !std::isfinite(z)) { s.active[i] = 0; s.z[i] = 0.0; continue; }
        s.z[i] = z;
        if(in.release != nullptr)
        {
            float d = in.release->data[r][c];
            if(!pcr::isMV(d) && std::isfinite(d) && d > 0.0f)
            {
                double a = in.alpha;
                if(in.release_alpha != nullptr) { float v = in.release_alpha->data[r][c]; if(!pcr::isMV(v) && std::isfinite(v)) a = v; }
                s.SetMaterial(r,c,d,a,in.r_rel);
            }
        }
        double e = in.erodible_value;
        if(in.erodible != nullptr)
        {
            float d = in.erodible->data[r][c];
            e = (!pcr::isMV(d) && std::isfinite(d))? std::max(0.0f,d) : 0.0;
        }
        s.erodible[i] = e;
    }
    for(const MPInflow & f : s.inflows)
    {
        if(f.r < 0 || f.c < 0 || f.r >= R || f.c >= C || !s.active[s.Id(f.r,f.c)]) { err = "An inflow is outside the model"; return false; }
    }
    // the properties of the released solids (after the depths: they are kept times the depth of the solids)
    for(int k = 0; k < MP_PROPERTIES; k++)
    {
        const GeoMapf * m = in.properties[k];
        if(m == nullptr) continue;
        for(int r = 0; r < R; r++) for(int c = 0; c < C; c++)
        {
            const float v = m->data[r][c];
            const size_t i = s.Id(r,c);
            if(!s.active[i] || s.hs[i] <= 0.0 || pcr::isMV(v) || !std::isfinite(v)) continue;
            s.SetProperty(k,r,c,k == MP_MU? std::tan(std::clamp((double)(v),0.0,80.0) * M_PI / 180.0) : std::max(0.0,(double)(v)));
        }
    }
    // a block that can break needs to know per cell whether it has
    if(s.p.rock_strength > 0.0 && s.p.broken < 1.0 && s.carried[MP_BROKEN].empty())
        for(int r = 0; r < R; r++) for(int c = 0; c < C; c++) if(s.hs[s.Id(r,c)] > 0.0) s.SetProperty(MP_BROKEN,r,c,s.p.broken);
    if(!s.carried[MP_BROKEN].empty()) s.highest[MP_BROKEN] = 1.0;
    return true;
}

// the result maps and totals of the state of a solver (at the end of a run, or of a live run when it stops)
inline void MPResultsOf(const MPSolver & s, const GeoMapf * dem, MPMapResults & res)
{
    std::vector<double> speed = MPSpeed(s);
    res.h_max = MPFieldMap(s,dem,s.h_max,true,&s.h_max);
    res.v_max = MPFieldMap(s,dem,s.v_max,true,&s.h_max);
    res.a_peak = MPFieldMap(s,dem,s.a_peak,true,&s.h_max);
    res.deposit = MPFieldMap(s,dem,s.h,true,&s.h);
    res.eroded = MPFieldMap(s,dem,s.eroded);
    res.arrival = MPFieldMap(s,dem,s.t_arrival,true,&s.h_max);
    res.final_velocity = MPFieldMap(s,dem,speed,true,&s.h);
    std::vector<double> lev(s.h.size(),0.0);
    for(size_t i = 0; i < lev.size(); i++) lev[i] = s.z[i] + s.h_max[i];
    res.level_max = MPFieldMap(s,dem,lev,true,&s.h_max);
    // arrival: no data where the flow never came
    for(int r = 0; r < s.nr; r++) for(int c = 0; c < s.nc; c++) if(s.t_arrival[s.Id(r,c)] < 0.0) pcr::setMV(res.arrival->data[r][c]);
    res.volume_end = s.Volume();
    res.volume_in = s.volume_in;
    res.volume_out = s.volume_out;
    res.steps = s.steps;
    res.time = s.time;
}

// a run; frame(t, solver) is called at the frame times (and at the end); progress(fraction) after every step, return
// false from it to stop
inline MPMapResults MPRun(const MPMapInputs & in, const std::function<void(double, const MPSolver &)> & frame = nullptr,
                          const std::function<bool(double)> & progress = nullptr, MPSolver * keep = nullptr)
{
    MPMapResults res;
    MPSolver local;
    MPSolver & s = keep != nullptr? *keep : local;
    if(!MPSetup(in,s,res.error)) return res;
    if(in.prepare && !in.prepare(s,res.error)) return res;
    res.volume_start = s.Volume();
    double next_frame = 0.0, frame_dt = in.frames > 1? in.duration / (in.frames - 1) : 0.0;
    if(frame && in.frames > 0) { frame(0.0,s); next_frame = frame_dt; }
    bool stopped = false;
    //on the GPU: the whole run there, the state back for every frame and at the end
    bool on_gpu = false;
    if(in.gpu)
    {
        std::string why;
        if(!MPGpu::Supports(s,why))
        {
            if(in.gpu_required) { res.error = "The GPU can not run this: " + why; return res; }
            res.gpu_note = why;
        }else
        {
            std::string err, run_err;
            bool ran = in.gpu([&](fhcompute::Device & d, std::string & e)
            {
                MPGpu g;
                if(!g.Init(s,d,e)) return false;
                on_gpu = true;
                while(g.Time() < in.duration - 1e-9 && !stopped)
                {
                    double target = in.frames > 1? std::min(next_frame,in.duration) : in.duration;
                    if(!g.RunTo(target,[&](double t) { if(progress && !progress(t / in.duration)) { stopped = true; return false; } return true; },run_err)) return true;
                    if(stopped) break;
                    if(frame && in.frames > 1) { g.Download(s); frame(s.time,s); next_frame += frame_dt; }
                }
                g.Download(s);
                return true;
            },err);
            if(!run_err.empty()) { res.error = "The GPU: " + run_err; return res; }
            if(ran && on_gpu) res.device = "GPU";
            else
            {
                if(in.gpu_required) { res.error = "The GPU could not run the model: " + err; return res; }
                res.gpu_note = "the GPU could not: " + err;
                on_gpu = false;
            }
        }
    }
    while(!on_gpu && s.time < in.duration - 1e-9 && !stopped)
    {
        double target = in.frames > 1? std::min(next_frame,in.duration) : in.duration;
        while(s.time < target - 1e-9)
        {
            s.Step(std::min(s.StableDt(),target - s.time));
            if(progress && !progress(s.time / in.duration)) { stopped = true; break; }
        }
        if(stopped) break;
        if(frame && in.frames > 1) { frame(s.time,s); next_frame += frame_dt; }
    }
    if(frame && in.frames == 1) frame(s.time,s);
    MPResultsOf(s,in.dem,res);
    if(stopped) res.error = "Cancelled";
    return res;
}

}

#endif // MPMAPS_H
