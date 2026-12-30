#ifndef MHCOUPLER_H
#define MHCOUPLER_H

/**
 * EXPERIMENTAL (fhexp::multihazard, option FH_EXPERIMENTAL): the live multi-hazard model. One grid, one flow:
 *
 *   flow        the multiphase solver (model/multiphase): rain floods, rivers, debris flows and landslides as one
 *               mixture, every step, only where something moves (its active tiles)
 *   rain        on a clock of its own (hydrology, every few seconds of model time): the rain and the ponded water
 *               infiltrate (into the soil wetness of the slopes), the rest runs off as the flow
 *   slopes      on their clock (every couple of minutes): the cells whose wetness or roots changed are checked, and a
 *               cell under a factor of safety of 1 fails and its soil joins the flow (the bed lowered)
 *   wind        on its clock (every 10 minutes): the steady RANS field (model/fastwind/rans) for the wind of that time,
 *               over the terrain with the roughness of the standing trees (fewer trees: rougher wind no longer);
 *               the stress of the wind on the water acts every step
 *   trees       a field (mhtrees.h): they fall in the gusts of every wind update and in the flow (every slope check);
 *               where they fall into water they become logs
 *   bodies      boulders, logs and cars with Jolt (mhbodies.h), in sub-steps of every flow step, coupled both ways
 *               (buoyancy and drag from the flow, the momentum taken from the cells)
 *
 * The parts exchange fields on the grid (wetness, bed, tree cover, wind, momentum), never calls per cell. Events (a
 * slope failing, trees falling, a wind update) are recorded with their time and place.
 */

#include "mhbodies.h"
#include "mhstorm.h"
#include "mhtrees.h"
#include "mhtrigger.h"
#include "../../model/multiphase/mpmaps.h"
#include "../../model/fastwind/rans/fwransmaps.h"
#include <array>
#include <functional>
#include <map>
#include <memory>
#include <random>
#include <string>
#include <vector>
#ifdef _OPENMP
#include <omp.h>

// (M_PI is not in standard C++: strict compilers, MinGW with -std=c++20, leave it out of <cmath>)
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
#else
inline int omp_get_max_threads() { return 1; }
inline int omp_get_thread_num() { return 0; }
#endif

namespace fhexp
{
namespace multihazard
{

struct MHSettings
{
    bool landslides = false, wind = false, trees = false, bodies = false;
    std::string material = "landslide (saturated soil)";   // the parameters of the flow (water has none of the solids)
    double duration = 3600.0;      // s
    // rain: a series of (time s, mm/h), each until the next; one entry: constant
    std::vector<double> rain_t = {0.0}, rain = {0.0};
    double hydrology_every = 5.0;  // s
    // slopes
    SlopeParams slope;
    double slope_every = 120.0;    // s
    double release_alpha = -1.0;   // solid fraction of failed soil (negative: of the material)
    double manning = -1.0;         // of the bed, for the water and what it carries (negative: of the material)
    double release_pore = -1.0;    // its pore pressure relative to hydrostatic: above 1 it is liquefied (negative: of the material)
    // wind: a series of (time s, speed m/s at 10 m, direction degrees); one entry: constant
    std::vector<double> wind_t = {0.0}, wind_speed = {0.0}, wind_dir = {270.0};
    double wind_every = 600.0;     // s
    int wind_coarsen = 2;
    int wind_iterations = 1500;
    double wind_drag = 1.3e-3;     // of the wind on water (Garratt 1977 at storm speeds: about 1.3e-3 to 2.5e-3)
    double z0_open = 0.03;
    // trees
    TreeParams tree;
    double log_min_depth = 0.2;    // m: trees fall into a flow this deep as logs
    int max_logs = 2000;
    // bodies
    double body_substep = 1.0 / 60.0;
    // the blockage of the flow by the bodies and structures in it: the loss of a contraction of the section, K = Cd
    // phi / (1 - phi)^2 (phi the blocked share of a cell; for bodies only what their own drag does not already take)
    double block_cd = 1.5;
    int boulders_per_release = 0;  // boulders from every slope failure
    double boulder_size = 1.0;     // m
    // the GPU of the wind, and of the flow in a run without wind, bodies and structures (gpu(f, err), as FHWithGpu; empty: the CPU)
    std::function<bool(const std::function<bool(fhcompute::Device &, std::string &)> &, std::string &)> gpu;
    unsigned seed = 1;

    // rain (mm/h) from the start for a time (s; negative: the whole run)
    void SetRain(double mmh, double seconds = -1.0)
    {
        rain_t = {0.0}; rain = {mmh};
        if(seconds >= 0.0) { rain_t.push_back(seconds); rain.push_back(0.0); }
    }
    // the rain, the wind and the duration of a storm
    void SetStorm(const Storm & storm)
    {
        rain_t.clear(); rain.clear(); wind_t.clear(); wind_speed.clear(); wind_dir.clear();
        for(const StormStep & s : storm.steps)
        {
            rain_t.push_back(60.0 * s.minutes); rain.push_back(s.rain);
            wind_t.push_back(60.0 * s.minutes); wind_speed.push_back(s.wind); wind_dir.push_back(s.direction);
        }
        rain.back() = 0.0;
        duration = 60.0 * storm.Minutes();
    }
};

// a structure as the flow and the bodies see it: buildings (walls of the flow) and structures added with their boxes
// (bridge piers and decks, barriers: they block a share of the cells under them)
struct MHStructure
{
    std::string name;
    int body_structure = -1;       // its index among the structures of the bodies (-1: no bodies)
    bool building = false;
    std::vector<size_t> cells;     // the cells it covers (buildings: its wall cells)
    std::vector<double> share;     // the share of each cell it covers (plan area)
    std::vector<double> base, top; // its heights there (m)
    double flow_force = 0;         // N: the horizontal force of the flow on it now
    double peak_flow_force = 0;    // N: the largest during the run
    double max_blocked = 0;        // the largest blocked share of its cells and those next to them (bodies included)
};

struct MHEvent
{
    double t = 0;
    std::string kind;              // release, windthrow, flowbreak, wind, logs
    double x = 0, y = 0;           // m from the centre of the first cell (as the bodies), or the map with ToMap
    double value = 0;              // volume (m3), trees, speed
    std::string text;
};

class MultiHazard
{
public:
    mp::MPSolver flow;
    SlopeField slopes;
    TreeField trees;
    Bodies bodies;
    MHSettings S;
    std::vector<MHEvent> events;
    std::string error;
    std::function<void(const std::string &)> log;

    // fields of the run (on the grid)
    std::vector<double> wind_u, wind_v, gust;      // m/s at 10 m: along the columns, along the rows; the gust at the crowns
    std::vector<double> gust_max, released;        // m/s; m of soil that failed
    std::vector<double> blocked;                   // the blocked share of every cell now (bodies and structures)
    std::vector<MHStructure> structures;
    double released_volume = 0, rain_volume = 0, infiltrated_volume = 0;
    int logs_made = 0, wind_updates = 0;

    // the setup from maps on one grid: the elevation, the canopy height (nullptr: no trees), buildings (heights above
    // the terrain; nullptr: none) and released material (depth; nullptr: none)
    bool Setup(const GeoMapf * dem, const GeoMapf * canopy, const GeoMapf * buildings, const GeoMapf * release, const MHSettings & settings, const GeoMapf * soil_depth = nullptr)
    {
        S = settings;
        dem_ = dem;
        rng_.seed(S.seed);
        mp::MPMapInputs in;
        in.dem = dem;
        in.release = release;
        mp::MPMaterial m;
        if(!mp::MPMaterialByName(S.material,m)) { error = "Unknown material: " + S.material; return false; }
        if(S.release_alpha < 0.0) S.release_alpha = m.alpha;
        if(S.release_pore < 0.0) S.release_pore = m.r_rel;
        in.alpha = S.release_alpha;
        in.r_rel = S.release_pore;
        mp::MPApplyMaterial(m,in.params);
        if(S.manning >= 0.0) in.params.manning = S.manning;
        if(!mp::MPSetup(in,flow,error)) return false;
        int R = flow.nr, C = flow.nc;
        size_t n = (size_t)(R) * C;
        // buildings are walls of the flow and static boxes of the bodies
        std::vector<double> bh(n,0.0);
        if(buildings)
        {
            if(buildings->nrRows() != R || buildings->nrCols() != C) { error = "The buildings are not on the grid of the elevation"; return false; }
            for(int r = 0; r < R; r++) for(int c = 0; c < C; c++)
            {
                float b = buildings->data[r][c];
                if(!pcr::isMV(b) && std::isfinite(b) && b > 0.5f) { bh[(size_t)(r) * C + c] = b; flow.active[(size_t)(r) * C + c] = 0; }
            }
        }
        building_h_ = bh;
        // every building a structure: the connected building cells
        building_id_.assign(n,-1);
        int nb = 0;
        for(size_t i0 = 0; i0 < n; i0++)
        {
            if(bh[i0] <= 0.0 || building_id_[i0] >= 0) continue;
            MHStructure st;
            st.name = "building " + std::to_string(nb);
            st.building = true;
            std::vector<size_t> stack = {i0};
            building_id_[i0] = nb;
            while(!stack.empty())
            {
                size_t i = stack.back(); stack.pop_back();
                st.cells.push_back(i); st.share.push_back(1.0); st.base.push_back(flow.z[i]); st.top.push_back(flow.z[i] + bh[i]);
                int r = (int)(i / (size_t)(C)), c = (int)(i % (size_t)(C));
                for(int d = 0; d < 4; d++)
                {
                    int rr = r + (d == 0) - (d == 1), cc = c + (d == 2) - (d == 3);
                    if(rr < 0 || cc < 0 || rr >= R || cc >= C) continue;
                    size_t j = (size_t)(rr) * C + cc;
                    if(bh[j] > 0.0 && building_id_[j] < 0) { building_id_[j] = nb; stack.push_back(j); }
                }
            }
            structures.push_back(st);
            nb++;
        }
        static_block_.assign(n,0.0);
        slopes.Init(R,C,flow.dx,flow.dy,S.slope);
        if(soil_depth)
        {
            if(soil_depth->nrRows() != R || soil_depth->nrCols() != C) { error = "The soil depth is not on the grid of the elevation"; return false; }
            slopes.depth_given = true;
            for(int r = 0; r < R; r++) for(int c = 0; c < C; c++) { float d = soil_depth->data[r][c]; if(!pcr::isMV(d) && std::isfinite(d)) slopes.depth[(size_t)(r) * C + c] = std::max(0.0f,d); }
        }
        std::vector<double> ch(n,0.0);
        if(canopy && S.trees)
        {
            if(canopy->nrRows() != R || canopy->nrCols() != C) { error = "The canopy is not on the grid of the elevation"; return false; }
            for(int r = 0; r < R; r++) for(int c = 0; c < C; c++)
            {
                float h = canopy->data[r][c];
                ch[(size_t)(r) * C + c] = (!pcr::isMV(h) && std::isfinite(h))? h : 0.0;
            }
        }
        trees.Init(R,C,ch,S.tree);
        if(S.landslides)
        {
            int rock = slopes.Prepare(flow.z,flow.active,[&](size_t i) { return trees.RootCohesion(i); });
            if(rock > 0) Log(std::to_string(rock) + " cells too steep for soil at the start: rock");
            const size_t land = (size_t)(std::count(flow.active.begin(),flow.active.end(),(uint8_t)(1)));
            if(rock > land / 10) Log("the soil is too weak for this terrain: " + std::to_string(100 * (size_t)(rock) / land) + "% of it can not stand even before the storm, so the steepest slopes have no soil that can fail. A higher cohesion gives more realistic places");
        }
        wind_u.assign(n,0.0); wind_v.assign(n,0.0); gust.assign(n,0.0); gust_max.assign(n,0.0); released.assign(n,0.0); blocked.assign(n,0.0);
        if(S.bodies)
        {
            std::vector<double> zt(flow.z);
            // outside the model: the lowest ground, so bodies fall off rather than hang on a cliff of 0
            double zlo = 1e30;
            for(size_t i = 0; i < n; i++) if(flow.active[i] || bh[i] > 0.0) zlo = std::min(zlo,flow.z[i]);
            for(size_t i = 0; i < n; i++) if(!flow.active[i] && bh[i] <= 0.0) zt[i] = zlo - 50.0;
            if(!bodies.Init(R,C,flow.dx,flow.dy,zt,bh,65536,building_id_)) { error = bodies.error; return false; }
            // the structures of the bodies are the buildings in the order of their first cell along the rows
            std::vector<StructureState> bs = bodies.Structures();
            for(const StructureState & b : bs)
            {
                int id = std::atoi(b.name.substr(9).c_str());
                if(id >= 0 && id < (int)(structures.size())) structures[(size_t)(id)].body_structure = b.id;
            }
        }
        bed0_ = flow.z;
        // the slopes were checked at the start by Prepare: the next check after the first interval
        next_hydro_ = 0.0; next_slope_ = S.slope_every; next_wind_ = 0.0;
        return true;
    }

    // map coordinates (of the elevation) to the coordinates of the bodies and back
    void FromMap(double X, double Y, double & x, double & z) const
    {
        double cx = (X - dem_->west()) / dem_->cellSizeX() - 0.5;
        double cy = (Y - dem_->north()) / dem_->cellSizeY() - 0.5;
        x = cx * flow.dx; z = cy * flow.dy;
    }
    void ToMap(double x, double z, double & X, double & Y) const
    {
        X = dem_->west() + (x / flow.dx + 0.5) * dem_->cellSizeX();
        Y = dem_->north() + (z / flow.dy + 0.5) * dem_->cellSizeY();
    }

    // --- interventions on the running model ---------------------------------------------------------------------
    // releases a cell as a landslide of the given depth now (the bed lowered by it)
    void Release(int r, int c, double depth, double alpha)
    {
        size_t i = flow.Id(r,c);
        if(!flow.active[i] || depth <= 0.0) return;
        double a = std::clamp(alpha,0.0,flow.p.alpha_max);
        flow.z[i] -= depth;
        flow.h[i] += depth;
        flow.hs[i] += a * depth;
        flow.AddProperties(i,a * depth);
        flow.hr[i] += depth * std::min(1.0,S.release_pore * flow.Hydrostatic(a));
        released[i] += depth;
        released_volume += depth * flow.dx * flow.dy;
        slopes.Fail(r,c);
        flow.Touch();
    }
    // a structure of boxes in map coordinates (centre X, Y; half length along its axis, half width; base and top
    // heights; the angle of its axis from north): a bridge pier, a deck, a barrier. It blocks the share of the cells it
    // covers (from its base to its top) for the flow, and stands in the way of the bodies.
    int AddStructure(const std::string & name, const std::vector<Bodies::Box> & boxes_map)
    {
        MHStructure st;
        st.name = name;
        std::vector<Bodies::Box> boxes;
        for(const Bodies::Box & b : boxes_map) { Bodies::Box l = b; FromMap(b.x,b.z,l.x,l.z); boxes.push_back(l); }
        if(S.bodies) st.body_structure = bodies.AddStructure(name,boxes);
        // the share of the cells: points of a 6 x 6 pattern per cell inside a box; every box on its own, with its own
        // base and top: a deck over the river does not block the water under it
        for(const Bodies::Box & b : boxes)
        {
            double th = b.angle_deg * M_PI / 180.0;
            double ax = std::sin(th), az = -std::cos(th);   // the long axis (x east, z along the rows: south)
            double rad = std::hypot(b.half_len,b.half_wid);
            int c0 = std::max(0,(int)(std::floor((b.x - rad) / flow.dx))), c1 = std::min(flow.nc - 1,(int)(std::ceil((b.x + rad) / flow.dx)));
            int r0 = std::max(0,(int)(std::floor((b.z - rad) / flow.dy))), r1 = std::min(flow.nr - 1,(int)(std::ceil((b.z + rad) / flow.dy)));
            for(int r = r0; r <= r1; r++) for(int c = c0; c <= c1; c++)
            {
                int in = 0;
                for(int a = 0; a < 6; a++) for(int q = 0; q < 6; q++)
                {
                    double px = (c - 0.5 + (a + 0.5) / 6.0) * flow.dx - b.x, pz = (r - 0.5 + (q + 0.5) / 6.0) * flow.dy - b.z;
                    double along = px * ax + pz * az, across = -px * az + pz * ax;
                    if(std::fabs(along) <= b.half_len && std::fabs(across) <= b.half_wid) in++;
                }
                if(in == 0) continue;
                st.cells.push_back(flow.Id(r,c)); st.share.push_back(in / 36.0); st.base.push_back(b.base); st.top.push_back(b.top);
            }
        }
        structures.push_back(st);
        return (int)(structures.size()) - 1;
    }

    // the state of the structures: the forces of the flow and the bodies on them, the bodies against them (jams)
    struct Report { std::string name; double peak_flow_force, flow_force, peak_impact, impulse, max_blocked; int touching; double jam_volume; };
    std::vector<Report> Structures() const
    {
        std::vector<Report> v;
        std::vector<StructureState> bs = S.bodies? bodies.Structures() : std::vector<StructureState>();
        for(const MHStructure & st : structures)
        {
            Report r{st.name,st.peak_flow_force,st.flow_force,0,0,st.max_blocked,0,0};
            if(st.body_structure >= 0 && st.body_structure < (int)(bs.size()))
            {
                const StructureState & b = bs[(size_t)(st.body_structure)];
                r.peak_impact = b.peak_impact; r.impulse = b.impulse; r.touching = b.touching; r.jam_volume = b.touching_volume;
            }
            v.push_back(r);
        }
        return v;
    }

    // --- interventions from outside (scripts) on the running model, in map coordinates -----------------------------
    // the cells within a radius of a point (map coordinates)
    std::vector<size_t> CellsNear(double X, double Y, double radius) const
    {
        double x, z;
        FromMap(X,Y,x,z);
        std::vector<size_t> v;
        for(int r = 0; r < flow.nr; r++) for(int c = 0; c < flow.nc; c++)
            if(std::hypot(c * flow.dx - x,r * flow.dy - z) <= std::max(radius,0.5 * std::min(flow.dx,flow.dy))) v.push_back(flow.Id(r,c));
        return v;
    }
    // the cells within half a width of a line (map coordinates)
    std::vector<size_t> CellsAlong(double X1, double Y1, double X2, double Y2, double width) const
    {
        double x1, z1, x2, z2;
        FromMap(X1,Y1,x1,z1); FromMap(X2,Y2,x2,z2);
        double lx = x2 - x1, lz = z2 - z1, L2 = lx * lx + lz * lz;
        std::vector<size_t> v;
        double half = std::max(0.5 * width,0.5 * std::min(flow.dx,flow.dy));
        for(int r = 0; r < flow.nr; r++) for(int c = 0; c < flow.nc; c++)
        {
            double px = c * flow.dx - x1, pz = r * flow.dy - z1;
            double t = L2 > 0.0? std::clamp((px * lx + pz * lz) / L2,0.0,1.0) : 0.0;
            if(std::hypot(px - t * lx,pz - t * lz) <= half) v.push_back(flow.Id(r,c));
        }
        return v;
    }
    // releases the ground within a radius as a landslide of a depth now; returns the volume
    double ReleaseNear(double X, double Y, double radius, double depth, double alpha)
    {
        double before = released_volume;
        for(size_t i : CellsNear(X,Y,radius)) Release((int)(i / (size_t)(flow.nc)),(int)(i % (size_t)(flow.nc)),depth,alpha);
        Event(flow.time,"release",CellsNear(X,Y,radius).empty()? 0 : CellsNear(X,Y,radius)[0],released_volume - before,"released by hand: " + std::to_string((long long)(released_volume - before)) + " m3");
        return released_volume - before;
    }
    // a breach along a line: the bed lowered to a level (a dam, a levee, a dike); returns the cells changed
    int Breach(double X1, double Y1, double X2, double Y2, double width, double bottom)
    {
        int k = 0;
        for(size_t i : CellsAlong(X1,Y1,X2,Y2,width)) if(flow.active[i] && flow.z[i] > bottom) { flow.z[i] = bottom; slopes.dirty[i] = 1; k++; }
        flow.Touch();
        if(k > 0) Event(flow.time,"breach",CellsAlong(X1,Y1,X2,Y2,width)[0],k,"breach of " + std::to_string(k) + " cells down to " + std::to_string(bottom) + " m");
        return k;
    }
    // a barrier along a line: the bed raised by a height (sandbags, a wall); returns the cells changed
    int Barrier(double X1, double Y1, double X2, double Y2, double width, double height)
    {
        int k = 0;
        for(size_t i : CellsAlong(X1,Y1,X2,Y2,width)) if(flow.active[i]) { flow.z[i] += height; k++; }
        flow.Touch();
        if(k > 0) Event(flow.time,"barrier",CellsAlong(X1,Y1,X2,Y2,width)[0],k,"barrier of " + std::to_string(k) + " cells, " + std::to_string(height) + " m");
        return k;
    }
    // an inflow at a point from now, for a duration: discharge (m3/s), solid fraction
    bool Inflow(double X, double Y, double q, double duration, double alpha)
    {
        double x, z;
        FromMap(X,Y,x,z);
        int c = (int)(std::lround(x / flow.dx)), r = (int)(std::lround(z / flow.dy));
        if(r < 0 || c < 0 || r >= flow.nr || c >= flow.nc || !flow.active[flow.Id(r,c)]) return false;
        mp::MPInflow f;
        f.r = r; f.c = c; f.alpha = alpha;
        double t0 = flow.time, t1 = flow.time + std::max(1.0,duration);
        f.t = {t0,t1,t1 + 1e-3}; f.q = {q,q,0.0};
        flow.inflows.push_back(f);
        flow.Touch();
        return true;
    }
    // the wind from now on (the next update at once)
    void SetWind(double speed, double dir)
    {
        S.wind = true;
        S.wind_t = {0.0}; S.wind_speed = {speed}; S.wind_dir = {dir};
        next_wind_ = flow.time;
    }
    // the rain from now on (duration < 0: to the end)
    void SetRain(double mmh, double duration)
    {
        S.rain_t = {0.0}; S.rain = {mmh};
        if(duration >= 0.0) { S.rain_t.push_back(flow.time + duration); S.rain.push_back(0.0); }
    }
    // a live field of the run by name (empty: unknown): depth, velocity, solids, bed, bed_change, fos, wetness,
    // wind_speed, gust, trees_fallen, blocked, released, max_depth, max_velocity, solids_at_peak
    std::vector<double> Field(const std::string & name) const
    {
        size_t n = flow.h.size();
        std::vector<double> v(n,0.0);
        if(name == "depth") return flow.h;
        if(name == "bed") return flow.z;
        if(name == "max_depth") return flow.h_max;
        if(name == "max_velocity") return flow.v_max;
        if(name == "solids_at_peak") return flow.a_peak;
        if(name == "fos") { v = slopes.fos; for(double & x : v) x = std::min(x,99.0); return v; }
        if(name == "wetness") return slopes.wetness;
        if(name == "gust") return gust;
        if(name == "trees_fallen") return trees.fallen;
        if(name == "blocked") return blocked;
        if(name == "released") return released;
        for(size_t i = 0; i < n; i++)
        {
            double h = flow.h[i];
            if(name == "velocity") v[i] = h > 0.001? std::hypot(flow.hu[i],flow.hv[i]) / h : 0.0;
            else if(name == "solids") v[i] = h > 0.001? flow.hs[i] / h : 0.0;
            else if(name == "bed_change") v[i] = flow.z[i] - bed0_[i];
            else if(name == "wind_speed") v[i] = std::hypot(wind_u[i],wind_v[i]);
            else return std::vector<double>();
        }
        return v;
    }

    int AddBoulder(double X, double Y, double d) { double x, z; FromMap(X,Y,x,z); return S.bodies? bodies.AddBoulder(x,z,d) : -1; }
    int AddCar(double X, double Y, double dir) { double x, z; FromMap(X,Y,x,z); return S.bodies? bodies.AddCar(x,z,dir) : -1; }
    int AddLog(double X, double Y, double len, double dia, double dir) { double x, z; FromMap(X,Y,x,z); return S.bodies? bodies.AddLog(x,z,len,dia,dir) : -1; }

    // --- the run ------------------------------------------------------------------------------------------------
    // to t_end (the duration with -1); progress(fraction) may return false to stop
    bool Run(double t_end = -1.0, const std::function<bool(double)> & progress = nullptr)
    {
        if(t_end < 0.0) t_end = S.duration;
        // the flow on the GPU between the clocks of the other processes, which stay on the CPU
        std::string why;
        if(S.gpu && !S.wind && !(S.bodies && (bodies.Count() > 0 || S.boulders_per_release > 0)) && structures.empty() && mp::MPGpu::Supports(flow,why))
        {
            bool started = false, ok = true;
            if(S.gpu([&](fhcompute::Device & d, std::string & e)
            {
                mp::MPGpu g;
                if(!g.Init(flow,d,e,S.landslides)) return false;
                started = true;
                while(ok && flow.time < t_end - 1e-9)
                {
                    const double next = Clocks(t_end);
                    g.Upload(flow);
                    if(!g.RunTo(next,nullptr,error)) { ok = false; break; }
                    g.Download(flow);
                    if(progress && !progress(flow.time / t_end)) { error = "Cancelled"; ok = false; }
                }
                return true;
            },why) && started) return ok;
            Log("The GPU can not run the flow: " + why);
        }
        while(flow.time < t_end - 1e-9)
        {
            const double next = Clocks(t_end);
            if(next < 0.0) return false;
            //the flow, to the next clock at most
            double dt = std::min(flow.StableDt(),std::max(1e-3,next - flow.time));
            if(S.wind) WindStress(dt);
            flow.Step(dt);
            for(size_t i = 0; i < gust.size(); i++) gust_max[i] = std::max(gust_max[i],gust[i]);
            if(S.bodies && bodies.Count() > 0) BodiesStep(flow.last_dt);
            if(!structures.empty() || (S.bodies && bodies.Count() > 0)) Blockage(flow.last_dt);
            if(progress && !progress(flow.time / t_end)) { error = "Cancelled"; return false; }
        }
        return true;
    }

    // the processes whose time has come, and the time of the next one, at most t_end (below 0: the wind failed)
    double Clocks(double t_end)
    {
        const double t = flow.time;
        if(t >= next_hydro_ - 1e-9) { Hydrology(S.hydrology_every); next_hydro_ = t + S.hydrology_every; }
        if(S.wind && t >= next_wind_ - 1e-9) { if(!WindUpdate(t)) return -1.0; next_wind_ = t + S.wind_every; }
        if(S.landslides && t >= next_slope_ - 1e-9) { SlopeCheck(t); next_slope_ = t + S.slope_every; }
        return std::min({t_end,next_hydro_,S.landslides? next_slope_ : 1e300,S.wind? next_wind_ : 1e300});
    }

    // the rain (mm/h) of a time
    double RainAt(double t) const
    {
        size_t k = 0;
        while(k + 1 < S.rain_t.size() && S.rain_t[k + 1] <= t) k++;
        return S.rain[k];
    }

    double WindAt(double t, double & dir) const
    {
        size_t k = 0;
        while(k + 1 < S.wind_t.size() && S.wind_t[k + 1] <= t) k++;
        if(k + 1 >= S.wind_t.size() || S.wind_t.size() == 1) { dir = S.wind_dir[std::min(k,S.wind_dir.size() - 1)]; return S.wind_speed[std::min(k,S.wind_speed.size() - 1)]; }
        double f = (t - S.wind_t[k]) / std::max(1e-9,S.wind_t[k + 1] - S.wind_t[k]);
        double d0 = S.wind_dir[k], d1 = S.wind_dir[k + 1];
        double dd = std::remainder(d1 - d0,360.0);
        dir = std::fmod(d0 + f * dd + 360.0,360.0);
        return (1 - f) * S.wind_speed[k] + f * S.wind_speed[k + 1];
    }

private:
    const GeoMapf * dem_ = nullptr;
    std::vector<double> building_h_;
    std::vector<int> building_id_;
    std::vector<double> bed0_;
    std::vector<double> static_block_;

    // the blockage of the flow by bodies and structures, and the forces of the flow on the structures
    void Blockage(double dt)
    {
        size_t n = flow.h.size();
        double area = flow.dx * flow.dy;
        std::fill(blocked.begin(),blocked.end(),0.0);
        // bodies: the share of a cell under their bounds, times the share of their height below the surface
        struct Part { int id; size_t cell; double share; double vx, vz; };
        std::vector<Part> parts;
        if(S.bodies)
        {
            for(const Footprint & f : bodies.Footprints())
            {
                if(!f.in_flow) continue;
                int c0 = std::max(0,(int)(std::floor(f.x0 / flow.dx + 0.5))), c1 = std::min(flow.nc - 1,(int)(std::floor(f.x1 / flow.dx + 0.5)));
                int r0 = std::max(0,(int)(std::floor(f.z0 / flow.dy + 0.5))), r1 = std::min(flow.nr - 1,(int)(std::floor(f.z1 / flow.dy + 0.5)));
                for(int r = r0; r <= r1; r++) for(int c = c0; c <= c1; c++)
                {
                    size_t i = flow.Id(r,c);
                    double h = flow.h[i];
                    if(h <= 0.02) continue;
                    double ox = std::max(0.0,std::min(f.x1,(c + 0.5) * flow.dx) - std::max(f.x0,(c - 0.5) * flow.dx));
                    double oz = std::max(0.0,std::min(f.z1,(r + 0.5) * flow.dy) - std::max(f.z0,(r - 0.5) * flow.dy));
                    double surf = flow.z[i] + h;
                    double vert = std::clamp((std::min(surf,f.top) - std::max(flow.z[i],f.bottom)) / h,0.0,1.0);
                    double sh = ox * oz / area * vert;
                    if(sh <= 0.0) continue;
                    blocked[i] += sh;
                    parts.push_back({f.id,i,sh,f.vx,f.vz});
                }
            }
        }
        std::vector<double> body_share(blocked);
        // structures: the share of a cell they cover, times the share of the depth between their base and top
        std::vector<std::pair<size_t,double>> sparts;   // (structure index * n + cell, share)
        for(size_t k = 0; k < structures.size(); k++)
        {
            MHStructure & st = structures[k];
            if(st.building) continue;
            for(size_t q = 0; q < st.cells.size(); q++)
            {
                size_t i = st.cells[q];
                double h = flow.h[i];
                if(h <= 0.02) continue;
                double surf = flow.z[i] + h;
                double vert = std::clamp((std::min(surf,st.top[q]) - std::max(flow.z[i],st.base[q])) / h,0.0,1.0);
                double sh = st.share[q] * vert;
                if(sh <= 0.0) continue;
                blocked[i] += sh;
                sparts.push_back({k * n + i,sh});
            }
        }
        //the loss of the contraction in every blocked cell, implicit; its momentum to the bodies and structures there
        std::map<size_t,std::pair<double,double>> taken;   // cell: momentum (kg m/s) taken, x and z
        for(size_t i = 0; i < n; i++)
        {
            double phi = std::min(0.95,blocked[i]);
            if(phi <= 0.0 || flow.h[i] <= 0.02 || !flow.active[i]) continue;
            double h = flow.h[i];
            double u = flow.hu[i] / h, v = flow.hv[i] / h;
            double sp = std::hypot(u,v);
            if(sp <= 1e-6) continue;
            double pb = std::min(phi,body_share[i]);
            // bodies: only the excess over their own drag; structures: all of it
            double K = S.block_cd * (phi / ((1.0 - phi) * (1.0 - phi)) - pb);
            if(K <= 0.0) continue;
            double f = 1.0 / (1.0 + dt * K * sp / (2.0 * flow.dx));
            double rho = flow.p.rho_f + std::clamp(flow.hs[i] / h,0.0,1.0) * (flow.p.grains.density - flow.p.rho_f);
            double dmx = rho * h * u * (1.0 - f) * area, dmz = rho * h * v * (1.0 - f) * area;
            flow.hu[i] *= f; flow.hv[i] *= f;
            taken[i] = {dmx,dmz};
        }
        // to the bodies by their share of the cell's blockage
        for(const Part & p : parts)
        {
            auto t = taken.find(p.cell);
            if(t == taken.end()) continue;
            double w = p.share / std::max(1e-12,blocked[p.cell]);
            bodies.AddImpulse(p.id,t->second.first * w,t->second.second * w);
        }
        //the forces on the structures: their share of the momentum taken in their cells (over dt), and the pressure of
        //the water on the walls of the buildings (the depth and the momentum against each wall face)
        for(MHStructure & st : structures) st.flow_force = 0.0;
        std::vector<double> fx(structures.size(),0.0), fz(structures.size(),0.0);
        for(const auto & sp : sparts)
        {
            size_t k = sp.first / n, i = sp.first % n;
            auto t = taken.find(i);
            if(t == taken.end()) continue;
            double w = sp.second / std::max(1e-12,blocked[i]);
            fx[k] += t->second.first * w / dt; fz[k] += t->second.second * w / dt;
        }
        for(size_t k = 0; k < structures.size(); k++)
        {
            MHStructure & st = structures[k];
            if(!st.building) continue;
            for(size_t i : st.cells)
            {
                int r = (int)(i / (size_t)(flow.nc)), c = (int)(i % (size_t)(flow.nc));
                for(int d = 0; d < 4; d++)
                {
                    int rr = r + (d == 0) - (d == 1), cc = c + (d == 2) - (d == 3);
                    if(rr < 0 || cc < 0 || rr >= flow.nr || cc >= flow.nc) continue;
                    size_t j = flow.Id(rr,cc);
                    if(!flow.active[j] || flow.h[j] <= 0.01) continue;
                    double h = flow.h[j];
                    double rho = flow.p.rho_f + std::clamp(flow.hs[j] / h,0.0,1.0) * (flow.p.grains.density - flow.p.rho_f);
                    // the outward normal of the wall points to the water cell: the water pushes against it, -normal
                    double nx = cc - c, nz = rr - r;
                    double un = -(flow.hu[j] * nx + flow.hv[j] * nz) / h;     // towards the wall
                    double len = nx != 0.0? flow.dy : flow.dx;
                    double p = 0.5 * rho * MP_G_() * h * h + (un > 0.0? rho * h * un * un : 0.0);
                    fx[k] -= p * len * nx; fz[k] -= p * len * nz;
                }
            }
        }
        for(size_t k = 0; k < structures.size(); k++)
        {
            MHStructure & st = structures[k];
            st.flow_force = std::hypot(fx[k],fz[k]);
            st.peak_flow_force = std::max(st.peak_flow_force,st.flow_force);
            // the blockage at it: its cells and their neighbours
            for(size_t i : st.cells)
            {
                int r = (int)(i / (size_t)(flow.nc)), c = (int)(i % (size_t)(flow.nc));
                for(int dr = -1; dr <= 1; dr++) for(int dc = -1; dc <= 1; dc++)
                {
                    int rr = r + dr, cc = c + dc;
                    if(rr < 0 || cc < 0 || rr >= flow.nr || cc >= flow.nc) continue;
                    st.max_blocked = std::max(st.max_blocked,std::min(1.0,blocked[flow.Id(rr,cc)]));
                }
            }
        }
    }
    static double MP_G_() { return mp::MP_G; }
    double next_hydro_ = 0, next_slope_ = 0, next_wind_ = 0;
    std::mt19937 rng_;

    void Log(const std::string & s) { if(log) log(s); }
    void Event(double t, const std::string & kind, size_t i, double value, const std::string & text)
    {
        MHEvent e;
        e.t = t; e.kind = kind; e.value = value; e.text = text;
        int r = (int)(i / (size_t)(flow.nc)), c = (int)(i % (size_t)(flow.nc));
        ToMap(c * flow.dx,r * flow.dy,e.x,e.y);
        events.push_back(e);
    }

    // the rain and the infiltration of the ponded water (water only: a cell with solids keeps its water)
    void Hydrology(double dt)
    {
        double rain = RainAt(flow.time) / 3600000.0 * dt;
        bool added = false;
        for(size_t i = 0; i < flow.h.size(); i++)
        {
            if(!flow.active[i]) continue;
            double w = rain;
            rain_volume += rain * flow.dx * flow.dy;
            // the ponded water infiltrates too, where the flow is water
            double ponded = (flow.hs[i] <= 1e-6 * std::max(flow.h[i],1e-9))? flow.h[i] : 0.0;
            double take = slopes.Infiltrate(i,w + ponded,dt);
            infiltrated_volume += take * flow.dx * flow.dy;
            double from_rain = std::min(w,take), from_pond = take - from_rain;
            double add = w - from_rain - from_pond;
            if(add != 0.0)
            {
                double h0 = flow.h[i];
                double hn = std::max(0.0,h0 + add);
                if(h0 > 0.0) { double f = hn / h0; flow.hu[i] *= f; flow.hv[i] *= f; flow.hr[i] *= f; }
                else flow.hr[i] = hn;
                flow.h[i] = hn;
                added = true;
            }
            if(S.slope.drain > 0.0) { slopes.wetness[i] = std::max(0.0,slopes.wetness[i] - S.slope.drain * dt); slopes.dirty[i] = 1; }
        }
        if(added) flow.Touch();
    }

    // the slopes: changed cells checked, failing cells released (and their trees with them), and again around them until
    // what is left stands
    void SlopeCheck(double t)
    {
        std::vector<size_t> failing, round;
        double vol = 0;
        for(;;)
        {
            slopes.Check(flow.z,flow.active,[&](size_t i) { return trees.RootCohesion(i); },round);
            if(round.empty()) break;
            for(size_t i : round)
            {
                int r = (int)(i / (size_t)(flow.nc)), c = (int)(i % (size_t)(flow.nc));
                double d = slopes.depth[i];
                Release(r,c,d,S.release_alpha);
                vol += d * flow.dx * flow.dy;
                if(trees.density[i] > 0.0) trees.fallen[i] = 1.0;
            }
            failing.insert(failing.end(),round.begin(),round.end());
        }
        if(failing.empty()) { FlowOnTrees(t); return; }
        size_t mid = failing[failing.size() / 2];
        Event(t,"release",mid,vol,std::to_string(failing.size()) + " cells failed, " + std::to_string((long long)(vol)) + " m3");
        Log("t = " + std::to_string((int)(t)) + " s: " + std::to_string(failing.size()) + " cells of slope failed (" + std::to_string((long long)(vol)) + " m3)");
        if(S.bodies && S.boulders_per_release > 0)
        {
            std::uniform_int_distribution<size_t> pick(0,failing.size() - 1);
            for(int k = 0; k < S.boulders_per_release; k++)
            {
                size_t i = failing[pick(rng_)];
                int r = (int)(i / (size_t)(flow.nc)), c = (int)(i % (size_t)(flow.nc));
                bodies.AddBoulder(c * flow.dx,r * flow.dy,S.boulder_size);
            }
        }
        FlowOnTrees(t);
    }

    // trees broken by the flow (with the slope clock)
    void FlowOnTrees(double t)
    {
        if(!S.trees) return;
        // (the loop runs in parallel and changes only its own cell: the totals, the random numbers and the new logs
        // come after it, in the order of the cells, so the run is the same with any number of threads)
        std::vector<std::vector<std::pair<size_t,double>>> broken(std::max(1,omp_get_max_threads()));
        flow.ForActive([&](int r, int c)
        {
            size_t i = flow.Id(r,c);
            double h = flow.h[i];
            if(h <= 0.05 || trees.density[i] <= 0.0) return;
            double u = std::hypot(flow.hu[i],flow.hv[i]) / h;
            double a = std::clamp(flow.hs[i] / h,0.0,1.0);
            double rho = flow.p.rho_f + a * (flow.p.grains.density - flow.p.rho_f);
            double share = trees.Flow(i,h,u,rho,slopes.wetness[i]);
            if(share <= 0.0) return;
            double n = trees.Trees(i,share,flow.dx * flow.dy);
            broken[(size_t)(std::min(omp_get_thread_num(),(int)(broken.size()) - 1))].push_back({i,n});
        });
        std::vector<std::pair<size_t,double>> all;
        for(auto & v : broken) all.insert(all.end(),v.begin(),v.end());
        std::sort(all.begin(),all.end());
        double total = 0;
        size_t where = 0;
        for(auto & [i,n] : all) { total += n; where = i; MakeLogs(i,n); }
        if(total > 0.5) Event(t,"flowbreak",where,total,std::to_string((long long)(total)) + " trees broken by the flow");
    }

    // logs from fallen trees where there is water deep enough to carry them
    void MakeLogs(size_t i, double trees_n)
    {
        if(!S.bodies || logs_made >= S.max_logs) return;
        int r = (int)(i / (size_t)(flow.nc)), c = (int)(i % (size_t)(flow.nc));
        if(flow.h[i] < S.log_min_depth) return;
        int k = (int)(std::floor(trees_n));
        std::uniform_real_distribution<double> u01(0.0,1.0);
        if(u01(rng_) < trees_n - k) k++;
        for(int q = 0; q < k && logs_made < S.max_logs; q++)
        {
            double x = (c + u01(rng_) - 0.5) * flow.dx, z = (r + u01(rng_) - 0.5) * flow.dy;
            double H = std::max(3.0,trees.height[i]);
            if(bodies.AddLog(x,z,0.8 * H,trees.dbh[i],360.0 * u01(rng_),S.tree.wood_density * 0.8) >= 0) logs_made++;
        }
    }

    double last_wind_speed_ = 0, last_wind_dir_ = 0;
    std::vector<float> last_z0_;
    // a wind update: the RANS field for the wind of now, on the terrain with the roughness of the standing trees
    bool WindUpdate(double t)
    {
        double dir, speed = WindAt(t,dir);
        size_t n = gust.size();
        if(speed <= 0.1)
        {
            std::fill(wind_u.begin(),wind_u.end(),0.0); std::fill(wind_v.begin(),wind_v.end(),0.0); std::fill(gust.begin(),gust.end(),0.0);
            return true;
        }
        std::unique_ptr<GeoMapf> z0(dem_->GetCopy0()), bmap(dem_->GetCopy0());
        for(int r = 0; r < flow.nr; r++) for(int c = 0; c < flow.nc; c++)
        {
            size_t i = flow.Id(r,c);
            z0->data[r][c] = (float)(trees.Z0(i,S.z0_open));
            bmap->data[r][c] = (float)(building_h_[i]);
        }
        // the same wind on nearly the same roughness: the field of the last update still holds, and the RANS, the
        // costliest part of a storm, is not solved again; trees thrown since then change it once they are 2% of the cells
        if(wind_updates > 0 && std::fabs(speed - last_wind_speed_) <= 0.02 * last_wind_speed_ &&
           std::fabs(std::remainder(dir - last_wind_dir_,360.0)) <= 2.0 && last_z0_.size() == n)
        {
            size_t changed = 0;
            for(int r = 0; r < flow.nr; r++) for(int c = 0; c < flow.nc; c++)
            {
                size_t i = flow.Id(r,c);
                double a = z0->data[r][c], b = last_z0_[i];
                if(std::fabs(a - b) > 0.1 * std::max(a,b)) changed++;
            }
            if(changed <= n / 50)
            {
                Log("t = " + std::to_string((int)(t)) + " s: the wind and the roughness are the same, the wind field is kept");
                if(S.trees) Windthrow(t);
                return true;
            }
        }
        last_wind_speed_ = speed; last_wind_dir_ = dir;
        last_z0_.assign(n,0.0f);
        for(int r = 0; r < flow.nr; r++) for(int c = 0; c < flow.nc; c++) last_z0_[flow.Id(r,c)] = z0->data[r][c];
        fwrans::RansParams P;
        P.speed = speed; P.direction = dir; P.ref_height = 10.0; P.z0 = S.z0_open;
        P.max_iterations = S.wind_iterations;
        fwrans::RansOnMaps run;
        run.gpu = S.gpu;
        run.sequence = false;
        bool any_b = false;
        for(double b : building_h_) if(b > 0.0) { any_b = true; break; }
        if(!run.Run(dem_,any_b? bmap.get() : nullptr,z0.get(),P,std::max(1,S.wind_coarsen),nullptr,nullptr)) { error = "The wind: " + run.error; return false; }
        wind_updates++;
        fwrans::RansOnMaps::Level L10 = run.At(10.0);
        // the gust at the crowns: at 0.7 of the tallest trees, at least 10 m
        double hmax = 0;
        for(double h : trees.height) hmax = std::max(hmax,h);
        fwrans::RansOnMaps::Level Lc = run.At(std::max(10.0,0.7 * hmax));
        for(int r = 0; r < flow.nr; r++) for(int c = 0; c < flow.nc; c++)
        {
            size_t i = flow.Id(r,c);
            auto val = [](const std::unique_ptr<GeoMapf> & m, int rr, int cc) { float v = m->data[rr][cc]; return (pcr::isMV(v) || !std::isfinite(v))? 0.0 : (double)(v); };
            wind_u[i] = val(L10.east,r,c);
            // the rows of the grid go south when the cell size in y is negative
            wind_v[i] = dem_->cellSizeY() < 0.0? -val(L10.north,r,c) : val(L10.north,r,c);
            gust[i] = val(Lc.gust,r,c);
        }
        Event(t,"wind",n / 2,speed,"wind " + std::to_string((int)(speed)) + " m/s from " + std::to_string((int)(dir)) + " degrees (" + run.device + ", " +
              std::to_string(run.s.iterations) + " iterations)");
        Log("t = " + std::to_string((int)(t)) + " s: wind updated, " + std::to_string((int)(speed)) + " m/s from " + std::to_string((int)(dir)));
        if(S.trees) Windthrow(t);
        return true;
    }

    void Windthrow(double t)
    {
        double total = 0;
        size_t where = 0;
        for(size_t i = 0; i < gust.size(); i++)
        {
            if(trees.density[i] <= 0.0) continue;
            double share = trees.Wind(i,gust[i],slopes.wetness[i]);
            if(share <= 0.0) continue;
            double nt = trees.Trees(i,share,flow.dx * flow.dy);
            total += nt; where = i;
            slopes.dirty[i] = 1;     // (fewer roots)
            // near water: logs; elsewhere the fallen trees stay a change of the field
            if(flow.h[i] >= S.log_min_depth) MakeLogs(i,nt);
        }
        if(total > 0.5)
        {
            Event(t,"windthrow",where,total,std::to_string((long long)(total)) + " trees thrown by the wind");
            Log("t = " + std::to_string((int)(t)) + " s: " + std::to_string((long long)(total)) + " trees thrown by the wind");
        }
    }

    // the stress of the wind on the water: d(hu)/dt = rho_air Cd |U| U / rho_water (water only)
    void WindStress(double dt)
    {
        const double k = 1.225 * S.wind_drag / flow.p.rho_f * dt;
        flow.ForActive([&](int r, int c)
        {
            size_t i = flow.Id(r,c);
            if(flow.h[i] <= 0.05 || flow.hs[i] > 0.05 * flow.h[i]) return;
            double U = std::hypot(wind_u[i],wind_v[i]);
            flow.hu[i] += k * U * wind_u[i];
            flow.hv[i] += k * U * wind_v[i];
        });
    }

    // the bodies over the step of the flow, and the momentum they took from it
    std::vector<double> dmx_, dmz_;
    void BodiesStep(double dt)
    {
        FluidView f;
        f.nr = flow.nr; f.nc = flow.nc; f.dx = flow.dx; f.dy = flow.dy;
        f.z = flow.z.data(); f.h = flow.h.data(); f.hu = flow.hu.data(); f.hv = flow.hv.data(); f.hs = flow.hs.data();
        f.rho_f = flow.p.rho_f; f.rho_s = flow.p.grains.density;
        dmx_.assign(flow.h.size(),0.0); dmz_.assign(flow.h.size(),0.0);
        bodies.Step(dt,&f,&dmx_,&dmz_,S.body_substep);
        double area = flow.dx * flow.dy;
        for(size_t i = 0; i < dmx_.size(); i++)
        {
            if(dmx_[i] == 0.0 && dmz_[i] == 0.0) continue;
            double h = flow.h[i];
            if(h <= 0.0) continue;
            double a = std::clamp(flow.hs[i] / h,0.0,1.0);
            double rho = flow.p.rho_f + a * (flow.p.grains.density - flow.p.rho_f);
            // what the flow gave, at most the momentum it has
            double du = dmx_[i] / (rho * area), dv = dmz_[i] / (rho * area);
            flow.hu[i] -= std::copysign(std::min(std::fabs(du),std::fabs(flow.hu[i]) + 1e-12),du);
            flow.hv[i] -= std::copysign(std::min(std::fabs(dv),std::fabs(flow.hv[i]) + 1e-12),dv);
        }
    }
};

}
}

#endif // MHCOUPLER_H
