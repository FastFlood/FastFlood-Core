// the tools of the dynamic multiphase model (model/multiphase): debris flows, mudflows, rock avalanches, the dynamic
// runout of landslides (from the factor of safety and failure depth of FastSlide) and coastal waves. Each is a tool
// that runs to the end (scripts, the toolbox) and a live simulation (the form: the flow on the map while it runs).
#include "fhmultiphase.h"
#include "fhgisutil.h"
#include "fhanimation.h"
#include "fhgistools.h"
#include "fhgisanalysis.h"
#include "fhkernel.h"
#include "../model/multiphase/mpmaps.h"
#include "../model/simulation.h"
#include "../algorithms/rasteralgorithms/rasterize.h"
#include "../common/registry/toolregistry.h"
#include <filesystem>
#include <sstream>
#include <deque>
#include <chrono>

namespace
{
using namespace fhgis;

// the properties of the solids that can be a map: the name of the input, and what it is
struct PropertyInput { mp::MPProperty property; const char * name; const char * what; };
const PropertyInput PROPERTY_MAPS[] = {
    {mp::MP_MU,"friction_map","Basal friction angle per cell, degrees"},
    {mp::MP_COHESION,"cohesion_map","Cohesion per cell, Pa"},
    {mp::MP_SIZE,"grain_size_map","Mean size of the larger grains per cell, m"},
    {mp::MP_FINES,"fines_map","Share of clay and silt in the solids per cell, 0 to 1"},
    {mp::MP_DENSITY,"density_map","Density of the solids per cell, kg/m3"},
    {mp::MP_BROKEN,"broken_map","How far the material is broken up per cell: 0 a block, 1 loose"}};

std::vector<std::string> MaterialNames()
{
    std::vector<std::string> v;
    for(const mp::MPMaterial & m : mp::MPMaterials()) v.push_back(m.name);
    return v;
}

// the parameters of the material, shared by the tools (a value below 0 keeps that of the material)
std::vector<ToolParam> MaterialParams(const std::string & def)
{
    auto adv = [](ToolParam p) { p.advanced = true; return p; };
    std::vector<ToolParam> v;
    // the material and its main properties are in view (group Main/Material of the form), the rest with the options
    ToolParam m = ParamChoice("material","The material: sets the solid fraction, friction, grain size, pore pressure and water friction (each can be changed below)",MaterialNames(),def);
    m.label = "Material type"; m.group = "Main/Material"; v.push_back(m);
    ToolParam sf = ParamNumber("solid_fraction","Solid fraction of the released material, 0 to 0.65 (-1: of the material)",-1.0,-1.0,0.65);
    sf.label = "Solid fraction"; sf.group = "Main/Material"; v.push_back(sf);
    ToolParam fa = ParamNumber("friction_angle","Basal friction angle, degrees (-1: of the material)",-1.0,-1.0,60.0,"degrees");
    fa.label = "Friction angle"; fa.group = "Main/Material"; v.push_back(fa);
    auto more = [&](ToolParam p, const char * group = "Material") { p.group = group; v.push_back(adv(p)); };
    ToolParam fi = ParamNumber("fines","Share of clay and silt in the solids, 0 to 1 (-1: of the material). They make the water heavier and thicker, so mud runs further",-1.0,-1.0,1.0);
    fi.label = "Clay and silt"; fi.group = "Main/Material"; v.push_back(fi);
    more(ParamNumber("grain_size","Mean size of the larger grains, m (-1: of the material): sets the drag between water and solids, the friction at speed and the drag over the bed",-1.0,-1.0,20.0,"m"));
    more(ParamNumber("fine_size","Mean size of the clay and silt, m (-1: of the material): 0.000002 clay, 0.00002 silt",-1.0,-1.0,0.001,"m"));
    more(ParamNumber("solid_density","Density of the solids, kg/m3",2650.0,1000.0,8000.0,"kg/m3"));
    more(ParamNumber("cohesion","Cohesion, Pa, on top of the yield stress of the clay and silt (-1: of the material)",-1.0,-1.0,1e6,"Pa"));
    ToolParam pp = ParamNumber("pore_pressure","Pore pressure of the released material relative to hydrostatic: 1 saturated, above 1 towards liquefaction, 0 dry (-1: of the material)",-1.0,-1.0,3.0);
    pp.label = "Pore pressure"; pp.group = "Main/Material"; v.push_back(pp);
    more(ParamNumber("pore_diffusivity","How fast the excess pore pressure leaks away, m2/s (-1: from the permeability of the grains)",-1.0,-1.0,1e6,"m2/s"));
    more(ParamNumber("viscosity","Viscosity of the mud, Pa s (-1: from the grains)",-1.0,-1.0,1e6,"Pa s"));
    more(ParamNumber("yield_stress","Yield stress of the mud, Pa (-1: from the clay and silt)",-1.0,-1.0,1e6,"Pa"));
    more(ParamBool("viscous","The viscous stresses along the flow (Pudasaini 2012)",true));
    more(ParamBool("grain_drag","The solids scrape over a bed as rough as they are: a drag with the square of their speed, from the grain size",true));
    ToolParam di = ParamNumber("dilatancy","Dilatancy: loose material that shears raises its pore pressure (0: off)",0.0,0.0,100.0);
    di.group = "Material"; v.push_back(adv(di));
    ToolParam ep = ParamBool("earth_pressure","The grains hold each other, so the material pushes sideways with 1 - sin(friction angle) of its weight (Jaky 1944). Off: as a fluid",true);
    ep.group = "Material"; v.push_back(adv(ep));
    ToolParam tp = ParamBool("two_phase","Water and solids move with their own velocity, with a drag between them from the grain size. Off: with one velocity",true);
    tp.group = "Material"; v.push_back(adv(tp));
    ToolParam mn = ParamNumber("manning","Manning's n of the water (-1: of the material)",-1.0,-1.0,1.0);
    mn.group = "Material"; v.push_back(adv(mn));
    more(ParamNumber("voellmy","An extra drag on the solids with the square of their speed: g u2 / (xi h), with xi in m/s2 (0: none; 100 to 1000 in the literature)",0.0,0.0,1e5,"m/s2"));
    more(ParamBool("virtual_mass","The water that has to speed up with the solids (Pudasaini 2012). It changes little",false));
    more(ParamNumber("broken","How far the material is broken up: 1 loose, it spreads freely; 0 a block that keeps its shape (Pudasaini and Mergili 2024)",1.0,0.0,1.0),"Block");
    more(ParamNumber("rock_strength","Strength of the block, Pa: it breaks where the ground bends it with more (0: it never breaks)",0.0,0.0,1e9,"Pa"),"Block");
    more(ParamData("solid_fraction_map","Solid fraction of the released material per cell, 0 to 0.65 (optional)","Map",true),"Maps of the material");
    for(const PropertyInput & q : PROPERTY_MAPS) more(ParamData(q.name,std::string(q.what) + " (optional; cells without a value: of the material)","Map",true),"Maps of the material");
    ToolParam er = ParamNumber("erosion","Erosion of the bed by the stress of the flow above the strength of the bed (0: off; 0.1 is typical; 1: all the stress erodes)",0.0,0.0,1.0);
    er.group = "Entrainment"; v.push_back(er);
    more(ParamNumber("erosion_depth","How deep the stress reaches, m per kPa (Frank and others 2015: 0.1)",0.1,0.0,100.0,"m/kPa"),"Entrainment");
    more(ParamNumber("bed_pressure","Pore pressure in the bed relative to that at rest: 1 wet, above 1 it liquefies under the load, 0 dry (-1: as the material)",-1.0,-1.0,3.0),"Entrainment");
    ToolParam en = ParamNumber("entrainment","Or a growth of the flow with its depth and speed, rate E of McDougall and Hungr (1/m; 0: off; 0.001 to 0.02 is typical). It grows without end on a deep bed",0.0,0.0,1.0,"1/m");
    en.group = "Entrainment"; v.push_back(en);
    ToolParam em = ParamData("erodible","Depth of the bed that can be entrained, m (optional; else the uniform depth)","Map",true);
    em.group = "Entrainment"; v.push_back(em);
    ToolParam ed = ParamNumber("erodible_depth","Uniform depth of the bed that can be entrained, m",1.0,0.0,100.0,"m");
    ed.group = "Entrainment"; v.push_back(ed);
    return v;
}

std::vector<ToolParam> RunParams(const std::string & folder, double duration)
{
    std::vector<ToolParam> v;
    v.push_back(ParamNumber("duration","Simulated time, s",duration,1.0,1e7,"s"));
    ToolParam fr = ParamInteger("frames","Frames of the flow written during the run (depth and velocity; 0: none)",31,0,2000);
    fr.group = "Run"; v.push_back(fr);
    ToolParam fo = ParamText("folder","The folder of the frames (history.json for the time slider)",folder);
    fo.group = "Run"; v.push_back(fo);
    ToolParam ob = ParamBool("open_boundaries","Material may leave the map at its edges (else the edges are walls)",true);
    ob.group = "Run"; ob.advanced = true; v.push_back(ob);
    ToolParam cf = ParamNumber("cfl","Courant number of the time step (0.1 to 0.5)",0.45,0.05,0.5);
    cf.group = "Run"; cf.advanced = true; v.push_back(cf);
    ToolParam gp = ParamChoice("gpu","Run on the GPU (auto: when there is a hardware GPU, else the CPU; on: any GPU, an error without one). The dispersive waves of the coast stay on the CPU",{"auto","on","off"},"auto");
    gp.group = "Run"; gp.advanced = true; v.push_back(gp);
    return v;
}

std::vector<ToolOutputInfo> Outputs()
{
    return {ToolOutput("max_depth","Map","Peak flow depth (m)"),ToolOutput("max_velocity","Map","Peak velocity (m/s)"),
            ToolOutput("solids_at_peak","Map","Solid fraction at the moment of the peak depth (0 to 1)"),
            ToolOutput("deposit","Map","Depth of the material at the end (m)"),ToolOutput("eroded","Map","Depth of bed entrained (m)"),
            ToolOutput("arrival","Map","Time the flow arrived (s)")};
}

// the material and the overrides of the form into the inputs of a run
bool MaterialOf(ToolContext & ctx, mp::MPMapInputs & in, const std::string & def)
{
    mp::MPMaterial m;
    std::string name = ctx.args.GetText("material",def);
    if(!mp::MPMaterialByName(name,m)) { ctx.error = "Unknown material \"" + name + "\""; return false; }
    auto over = [&](const char * key, double & v) { double x = ctx.args.GetNumber(key,-1.0); if(x >= 0.0) v = x; };
    over("solid_fraction",m.alpha);
    over("friction_angle",m.friction_deg);
    over("grain_size",m.grain_size);
    over("cohesion",m.cohesion);
    over("pore_pressure",m.r_rel);
    over("fines",m.fines);
    over("fine_size",m.fine_size);
    over("manning",m.manning);
    m.given = {ctx.args.GetNumber("viscosity",-1.0),ctx.args.GetNumber("yield_stress",-1.0),ctx.args.GetNumber("pore_diffusivity",-1.0)};
    mp::MPApplyMaterial(m,in.params);
    in.params.grains.density = ctx.args.GetNumber("solid_density",2650.0);
    in.params.voellmy_xi = ctx.args.GetNumber("voellmy",0.0);
    in.params.viscous = ctx.args.GetBool("viscous",true);
    in.params.grain_drag = ctx.args.GetBool("grain_drag",true);
    in.params.virtual_mass = ctx.args.GetBool("virtual_mass",false);
    in.params.broken = ctx.args.GetNumber("broken",1.0);
    in.params.rock_strength = ctx.args.GetNumber("rock_strength",0.0);
    in.release_alpha = ctx.args.GetData<GeoMapf>("solid_fraction_map");
    for(const PropertyInput & q : PROPERTY_MAPS) in.properties[q.property] = ctx.args.GetData<GeoMapf>(q.name);
    in.alpha = m.alpha;
    in.r_rel = m.r_rel;
    in.params.dilatancy = ctx.args.GetNumber("dilatancy",0.0);
    in.params.earth_pressure = ctx.args.GetBool("earth_pressure",true);
    in.params.two_phase = ctx.args.GetBool("two_phase",true);
    in.params.erosion = ctx.args.GetNumber("erosion",0.0);
    in.params.erosion_depth = 0.001 * ctx.args.GetNumber("erosion_depth",0.1);
    const double bed = ctx.args.GetNumber("bed_pressure",-1.0);
    in.params.bed_r = bed < 0.0? m.r_rel : bed;
    in.params.entrainment = ctx.args.GetNumber("entrainment",0.0);
    in.params.bed_alpha = m.alpha > 0.0? m.alpha : 0.6;
    in.erodible = ctx.args.GetData<GeoMapf>("erodible");
    in.erodible_value = ctx.args.GetNumber("erodible_depth",1.0);
    in.params.open_boundaries = ctx.args.GetBool("open_boundaries",true);
    in.params.cfl = ctx.args.GetNumber("cfl",0.45);
    in.duration = ctx.args.GetNumber("duration",600.0);
    in.frames = (int)(ctx.args.GetNumber("frames",31));
    ctx.Log("Material: " + name + " (solid fraction " + std::to_string(m.alpha).substr(0,4) + ", friction angle " + std::to_string(m.friction_deg).substr(0,4) +
            " degrees, clay and silt " + std::to_string(m.fines).substr(0,4) + ", pore pressure " + std::to_string(m.r_rel).substr(0,4) + " x that at rest)");
    const mp::MPMixture mix = mp::MPMixtureOf(in.params.grains,m.alpha,m.rho_f,m.given);
    std::ostringstream os;
    os.precision(3);
    os << "From its grains: viscosity " << mix.viscosity << " Pa s, yield stress " << mix.yield << " Pa, " << 100.0 * mix.hydrostatic << "% of the weight carried by the water at rest, excess pressure leaks away at " << mp::MPDiffusivity(mix,m.alpha,0.0,m.given) << " m2/s";
    ctx.Log(os.str());
    return true;
}

// --- the case of a run: the inputs of the solver and what the tool made for them ---------------------------------

// kept alive while the solver runs (the solver reads the maps when it is set up, a live run sets it up later)
struct MPCase
{
    std::string kind;                              // the tool: SimulateDebrisFlow, SimulateLandslideDynamic, SimulateCoastalWaves
    mp::MPMapInputs in;
    std::unique_ptr<GeoMapf> dem, release, release_alpha, release_friction;   // made here (a filled sea, the sources)
    // the coast
    double level = 0.0;                            // the still-water level with the surge
    int sea_cells = 0;
};

// the sources drawn on the map (polygons) onto the grid of the elevation: per polygon the depth of the fluid and of
// the solids (m) and the basal friction angle (degrees; 0 or none: of the material). A polygon with only a depth
// has the solid fraction of the material. They come on top of a released depth map.
bool SourcesOf(ToolContext & ctx, MPCase & C)
{
    ShapeFile * sf = ctx.args.GetData<ShapeFile>("sources");
    if(sf == nullptr || sf->GetFeatureCount() == 0) return true;
    const GeoMapf * dem = C.in.dem;
    auto has = [&](const char * a) { for(int l = 0; l < sf->GetLayerCount(); l++) if(sf->GetLayer(l)->GetAttributeIndex(a) >= 0) return true; return false; };
    // a map of an attribute, the cells outside the polygons missing
    auto burn = [&](const char * attr) -> std::unique_ptr<GeoMapf>
    {
        std::unique_ptr<GeoMapf> m(dem->GetCopy0());
        for(int r = 0; r < m->nrRows(); r++) for(int c = 0; c < m->nrCols(); c++) pcr::setMV(m->data[r][c]);
        if(attr == nullptr) Rasterize(m.get(),sf,"",true,1.0f);
        else Rasterize(m.get(),sf,attr);
        return m;
    };
    std::unique_ptr<GeoMapf> inside = burn(nullptr);
    std::unique_ptr<GeoMapf> fluid = has("fluid_depth")? burn("fluid_depth") : nullptr;
    std::unique_ptr<GeoMapf> solid = has("solid_depth")? burn("solid_depth") : nullptr;
    std::unique_ptr<GeoMapf> depth = has("depth")? burn("depth") : nullptr;
    std::unique_ptr<GeoMapf> fric = has("friction_angle")? burn("friction_angle") : nullptr;
    auto val = [](const std::unique_ptr<GeoMapf> & m, int r, int c) { if(!m) return -1.0; float v = m->data[r][c]; return IsMV(v)? -1.0 : (double)(v); };
    C.release.reset(dem->GetCopy0());
    C.release_alpha.reset(dem->GetCopy0());
    C.release_friction.reset(dem->GetCopy0());
    int cells = 0;
    bool own_friction = false;
    for(int r = 0; r < dem->nrRows(); r++) for(int c = 0; c < dem->nrCols(); c++)
    {
        // a released depth map below the sources
        double base = 0.0;
        if(C.in.release != nullptr) { float b = C.in.release->data[r][c]; if(!IsMV(b) && b > 0.0f) base = b; }
        pcr::setMV(C.release_alpha->data[r][c]);
        pcr::setMV(C.release_friction->data[r][c]);
        C.release->data[r][c] = (float)(base);
        if(IsMV(inside->data[r][c]) || IsMV(dem->data[r][c])) continue;
        double f = std::max(0.0,val(fluid,r,c)), s = std::max(0.0,val(solid,r,c)), d = val(depth,r,c);
        double total = f + s, alpha = C.in.alpha;
        if(total > 0.0) alpha = s / total;
        else if(d > 0.0) total = d;
        if(total <= 0.0) continue;
        // with a released depth below: the mixture of both
        double h = base + total;
        C.release->data[r][c] = (float)(h);
        C.release_alpha->data[r][c] = (float)((base * C.in.alpha + total * alpha) / h);
        double fa = val(fric,r,c);
        if(fa > 0.0) { C.release_friction->data[r][c] = (float)(fa); own_friction = true; }
        cells++;
    }
    if(cells == 0) { ctx.Log("The sources cover no cell of the elevation model with a depth"); C.release.reset(); C.release_alpha.reset(); C.release_friction.reset(); return true; }
    C.in.release = C.release.get();
    C.in.release_alpha = C.release_alpha.get();
    if(own_friction) C.in.properties[mp::MP_MU] = C.release_friction.get();
    ctx.Log(std::to_string(sf->GetFeatureCount()) + " sources over " + std::to_string(cells) + " cells" + (own_friction? " (with friction angles of their own)" : ""));
    return true;
}

// the sea where the elevation model has no data: those cells get a bed that falls away from the nearest cell with
// data at a slope, from that cell's height (or the sea level, if lower), down to a depth below the sea level. The
// distance is to the nearest cell with data over the grid (8 neighbours, the straight line to that cell).
int FillBathymetry(GeoMapf & dem, double level, double slope, double max_depth)
{
    int R = dem.nrRows(), C = dem.nrCols();
    double dx = std::fabs(dem.cellSizeX()), dy = std::fabs(dem.cellSizeY());
    if(dx < 0.01) { dx = dem.CellSizeXApproximateMeters(); dy = dem.CellSizeYApproximateMeters(); }
    std::vector<int> src((size_t)(R) * C,-1);
    std::vector<double> dist((size_t)(R) * C,1e300);
    std::deque<int> q;
    for(int r = 0; r < R; r++) for(int c = 0; c < C; c++)
    {
        if(IsMV(dem.data[r][c])) continue;
        int i = r * C + c;
        src[(size_t)(i)] = i; dist[(size_t)(i)] = 0.0;
        q.push_back(i);
    }
    if(q.empty()) return 0;
    while(!q.empty())
    {
        int i = q.front(); q.pop_front();
        int r = i / C, c = i % C, s = src[(size_t)(i)], sr = s / C, sc = s % C;
        for(int a = -1; a <= 1; a++) for(int b = -1; b <= 1; b++)
        {
            int rr = r + a, cc = c + b;
            if((a == 0 && b == 0) || rr < 0 || cc < 0 || rr >= R || cc >= C || !IsMV(dem.data[rr][cc])) continue;
            size_t j = (size_t)(rr) * C + cc;
            double d = std::hypot((rr - sr) * dy,(cc - sc) * dx);
            if(d + 1e-9 < dist[j]) { dist[j] = d; src[j] = s; q.push_back((int)(j)); }
        }
    }
    int n = 0;
    for(int r = 0; r < R; r++) for(int c = 0; c < C; c++)
    {
        if(!IsMV(dem.data[r][c])) continue;
        size_t j = (size_t)(r) * C + c;
        if(src[j] < 0) continue;
        double zs = std::min((double)(dem.data[src[j] / C][src[j] % C]),level);
        dem.data[r][c] = (float)(std::max(level - max_depth,zs - slope * dist[j]));
        n++;
    }
    return n;
}

// the debris flow: released material (a map, polygons drawn on the map) and/or an inflow at a point
bool DebrisCase(ToolContext & ctx, MPCase & C)
{
    mp::MPMapInputs & in = C.in;
    in.dem = NeedMap(ctx,"dem","elevation model");
    if(in.dem == nullptr) return false;
    in.release = ctx.args.GetData<GeoMapf>("release");
    if(!MaterialOf(ctx,in,"debris flow")) return false;
    if(!SourcesOf(ctx,C)) return false;
    double x = ctx.args.GetNumber("inflow_x",-1.0), y = ctx.args.GetNumber("inflow_y",-1.0);
    if(x != -1.0 && y != -1.0)
    {
        mp::MPInflow f;
        f.c = (int)(std::floor((x - in.dem->west()) / in.dem->cellSizeX()));
        f.r = (int)(std::floor((y - in.dem->north()) / in.dem->cellSizeY()));
        double qp = ctx.args.GetNumber("inflow_peak",50.0), d = ctx.args.GetNumber("inflow_duration",120.0);
        f.t = {0.0,0.5 * d,d}; f.q = {0.0,qp,0.0};
        f.alpha = in.alpha;
        in.inflows.push_back(f);
    }
    if(in.release == nullptr && in.inflows.empty()) { ctx.error = "No source: draw source areas (sources), give released material (release) or an inflow point (inflow_x, inflow_y)"; return false; }
    return true;
}

// the landslides of FastSlide that fail
bool LandslideCase(ToolContext & ctx, MPCase & C)
{
    mp::MPMapInputs & in = C.in;
    in.dem = NeedMap(ctx,"dem","elevation model");
    GeoMapf * fos = NeedMap(ctx,"fos","factor of safety");
    GeoMapf * fd = NeedMap(ctx,"failure_depth","failure depth");
    if(in.dem == nullptr || fos == nullptr || fd == nullptr) return false;
    if(fos->nrRows() != in.dem->nrRows() || fos->nrCols() != in.dem->nrCols() || fd->nrRows() != in.dem->nrRows() || fd->nrCols() != in.dem->nrCols())
    {
        ctx.error = "The factor of safety and failure depth must be on the grid of the elevation model";
        return false;
    }
    if(!MaterialOf(ctx,in,"landslide (saturated soil)")) return false;
    double thr = ctx.args.GetNumber("fos_threshold",1.0);
    C.release.reset(in.dem->GetCopy0());
    int failed = 0;
    for(int r = 0; r < in.dem->nrRows(); r++) for(int c = 0; c < in.dem->nrCols(); c++)
    {
        float f = fos->data[r][c], d = fd->data[r][c];
        bool fail = !IsMV(f) && !IsMV(d) && f < thr && d > 0.0f;
        C.release->data[r][c] = fail? d : 0.0f;
        if(fail) failed++;
    }
    if(failed == 0) { ctx.error = "No cell has a factor of safety below " + std::to_string(thr) + " and a failure depth"; return false; }
    ctx.Log(std::to_string(failed) + " cells fail");
    in.release = C.release.get();
    return true;
}

// the coast: the sea filled to the level from the edges, waves from the seaward edge; the other edges with sea absorb
// what reaches them (relaxation zones at the still level), the rest are walls
bool CoastalCase(ToolContext & ctx, MPCase & C)
{
    mp::MPMapInputs & in = C.in;
    GeoMapf * dem = NeedMap(ctx,"dem","elevation model with bathymetry");
    if(dem == nullptr) return false;
    in.dem = dem;
    in.params.manning = ctx.args.GetNumber("manning",0.025);
    in.params.dispersive = ctx.args.GetBool("dispersive",true);
    in.params.nh_min_depth = std::max(0.01,ctx.args.GetNumber("dispersive_min_depth",1.0));
    in.params.open_boundaries = false;
    in.params.cfl = ctx.args.GetNumber("cfl",0.45);
    in.params.h_dry = 1e-4;
    in.duration = ctx.args.GetNumber("duration",900.0);
    in.frames = (int)(ctx.args.GetNumber("frames",31));
    double level = ctx.args.GetNumber("sea_level",0.0) + ctx.args.GetNumber("surge",0.0);
    C.level = level;
    // the sea where the elevation has no data: an assumed bed falling away from the coast
    if(ctx.args.GetBool("fill_bathymetry",false))
    {
        double slope = ctx.args.GetNumber("bathymetry_slope",0.02), depth = ctx.args.GetNumber("bathymetry_depth",30.0);
        C.dem.reset(dem->GetCopy());
        int n = FillBathymetry(*C.dem,level,slope,depth);
        if(n > 0)
        {
            ctx.Log(std::to_string(n) + " cells without data became sea bed: falling " + std::to_string(slope * 100.0).substr(0,5) + " % from the coast to " +
                    std::to_string(depth).substr(0,5) + " m below the sea level");
            in.dem = C.dem.get();
        }
    }
    double tide = ctx.args.GetNumber("tide_amplitude",0.0), tperiod = ctx.args.GetNumber("tide_period",44712.0);
    double hs = ctx.args.GetNumber("wave_height",1.0), tp = ctx.args.GetNumber("wave_period",10.0);
    double dir = ctx.args.GetNumber("wave_direction",0.0);
    std::string edge_s = ctx.args.GetText("edge","auto");
    double zone = ctx.args.GetNumber("zone_width",0.0);
    bool absorb = ctx.args.GetBool("absorbing_edges",true);
    bool filled = C.dem != nullptr;
    double duration = in.duration;
    GeoMapf * grid = const_cast<GeoMapf *>(in.dem);
    MPCase * pc = &C;
    ToolContext * px = &ctx;
    in.prepare = [=](mp::MPSolver & s, std::string & err)
    {
        // the solver's edges: 0 first column, 1 last column, 2 first row, 3 last row; the first row is the north
        // of the map when the rows go south, as in most files
        std::vector<std::string> names = {"west","east","south","north"};
        if(grid->cellSizeY() < 0.0) std::swap(names[2],names[3]);
        int edge = -1;
        for(int e = 0; e < 4; e++) if(edge_s == names[(size_t)(e)]) edge = e;
        if(edge < 0) edge = mp::MPSeawardEdge(s,level);
        pc->sea_cells = mp::MPFillSea(s,level,-1);
        if(pc->sea_cells == 0)
        {
            err = "No sea: no cell below the sea level (" + std::to_string(level) + " m) is connected to an edge of the map" +
                  (filled? std::string() : std::string(". Where the elevation model has no data over the sea, switch on fill_bathymetry"));
            return false;
        }
        // the depth of an edge (mean over its sea cells) and its number of sea cells
        auto edge_depth = [&](int e, int & n)
        {
            double d = 0.0; n = 0;
            int len = e < 2? s.nr : s.nc;
            for(int k = 0; k < len; k++)
            {
                int r = e < 2? k : (e == 2? 0 : s.nr - 1), c = e < 2? (e == 0? 0 : s.nc - 1) : k;
                if(s.h[s.Id(r,c)] > 0.0) { d += s.h[s.Id(r,c)]; n++; }
            }
            return n > 0? d / n : 10.0;
        };
        int n = 0;
        double depth_edge = edge_depth(edge,n);
        double L = 2.0 * M_PI / mp::MPWaveNumber(tp,depth_edge);
        double width = zone > 0.0? zone : std::max(L,3.0 * std::max(s.dx,s.dy));
        std::vector<double> lt, lv;
        if(tide > 0.0)
        {
            for(double t = 0.0; t <= duration + tperiod / 48.0; t += tperiod / 48.0) { lt.push_back(t); lv.push_back(level + tide * std::sin(2.0 * M_PI * t / tperiod)); }
        }
        mp::MPWaveMaker wm;
        wm.edge = edge;
        wm.width = width;
        if(hs > 0.0) wm.waves.push_back({0.5 * hs,tp,dir,0.0});
        wm.level_t = lt; wm.level = lv;
        s.wavemakers.push_back(wm);
        // the other edges with sea: they take up the waves that reach them instead of sending them back. The edge
        // across from the waves gets a zone of at most a quarter of the map; the edges at the sides of the waves only
        // when the map is wide enough (a narrow strip, a channel, would lose its waves to them)
        std::string absorbed;
        if(absorb)
        {
            for(int e = 0; e < 4; e++)
            {
                if(e == edge) continue;
                int ne = 0;
                edge_depth(e,ne);
                if(ne < 3) continue;
                bool side = (e < 2) != (edge < 2);
                double extent = e < 2? s.nc * s.dx : s.nr * s.dy;     // the map away from that edge
                if(side && extent < 8.0 * width) continue;
                mp::MPWaveMaker a;
                a.edge = e;
                a.width = std::min(width,0.25 * extent);
                a.level_t = lt; a.level = lv;
                s.wavemakers.push_back(a);
                absorbed += (absorbed.empty()? "" : ", ") + names[(size_t)(e)];
            }
        }
        px->Log("Sea: " + std::to_string(pc->sea_cells) + " cells below " + std::to_string(level).substr(0,6) + " m; waves from the " + names[(size_t)(edge)] +
                " edge (" + std::to_string(depth_edge).substr(0,5) + " m deep there, wavelength " + std::to_string(L).substr(0,6) + " m, a zone of " +
                std::to_string(width).substr(0,6) + " m where the sea is made to follow the waves)" +
                (absorbed.empty()? std::string("; the other edges are walls") : "; the " + absorbed + " edge" + (absorbed.find(',') != std::string::npos? "s take" : " takes") +
                 " up the waves that reach " + (absorbed.find(',') != std::string::npos? "them" : "it") + ", the rest are walls"));
        return true;
    };
    return true;
}

bool CaseOf(const std::string & kind, ToolContext & ctx, MPCase & C)
{
    C.kind = kind;
    if(kind == "SimulateDebrisFlow") return DebrisCase(ctx,C);
    if(kind == "SimulateLandslideDynamic") return LandslideCase(ctx,C);
    if(kind == "SimulateCoastalWaves") return CoastalCase(ctx,C);
    ctx.error = "Unknown model " + kind;
    return false;
}

// the GPU of a run from the option gpu (auto, on, off)
void GpuOf(ToolContext & ctx, mp::MPMapInputs & in)
{
    std::string gpu = ctx.args.GetText("gpu","auto");
    if(gpu != "off") in.gpu = gpu == "on"? FHWithGpu : FHWithFastGpu;
    in.gpu_required = gpu == "on";
}

// the outputs of a debris flow or landslide runout
void DebrisOutputs(ToolContext & ctx, mp::MPMapResults & res, const std::string & source)
{
    ctx.Output(res.h_max.release(),"max_depth","Peak flow depth (m)",source);
    ctx.Output(res.v_max.release(),"max_velocity","Peak velocity (m/s)",source);
    ctx.Output(res.a_peak.release(),"solids_at_peak","Solid fraction at the moment of the peak depth (0 to 1)",source);
    ctx.Output(res.deposit.release(),"deposit","Depth of the material at the end (m)",source);
    ctx.Output(res.eroded.release(),"eroded","Depth of bed entrained (m)",source);
    ctx.Output(res.arrival.release(),"arrival","Time the flow arrived (s)",source);
}

// the outputs of the coast: the flooding on land is the depth where the bed is above the still-water level
void CoastOutputs(ToolContext & ctx, const MPCase & C, mp::MPMapResults & res)
{
    const GeoMapf * dem = C.in.dem;
    std::unique_ptr<GeoMapf> land(res.h_max->GetCopy0());
    for(int r = 0; r < land->nrRows(); r++) for(int c = 0; c < land->nrCols(); c++)
    {
        float z = dem->data[r][c], d = res.h_max->data[r][c];
        land->data[r][c] = (!IsMV(z) && !IsMV(d) && z >= C.level && d > 0.0f)? d : 0.0f;
        if(IsMV(z)) pcr::setMV(land->data[r][c]);
    }
    ctx.Output(land.release(),"inundation","Peak water depth on land (m)","SimulateCoastalWaves");
    ctx.Output(res.level_max.release(),"max_level","Peak water level (m)","SimulateCoastalWaves");
    ctx.Output(res.v_max.release(),"max_velocity","Peak velocity (m/s)","SimulateCoastalWaves");
    ctx.Output(res.h_max.release(),"max_depth","Peak water depth (m)","SimulateCoastalWaves");
    ctx.Output(res.arrival.release(),"arrival","Time the water arrived (s)","SimulateCoastalWaves");
}

std::string SummaryOf(const mp::MPMapResults & res, bool volumes)
{
    std::ostringstream os;
    os.precision(4);
    os << "Simulated on the " << res.device << (res.gpu_note.empty()? std::string() : " (" + res.gpu_note + ")") << ": " << res.time << " s in " << res.steps << " steps";
    if(volumes)
        os << "; volume " << res.volume_start << " m3 at the start, " << res.volume_end << " m3 at the end (" << res.volume_in << " m3 entrained or flowed in, " << res.volume_out << " m3 left the map)";
    return os.str();
}

// a run of a tool to the end: the frames for the time slider, the outputs
bool RunToEnd(ToolContext & ctx, const std::string & kind)
{
    MPCase C;
    if(!CaseOf(kind,ctx,C)) return false;
    mp::MPMapInputs & in = C.in;
    bool coast = kind == "SimulateCoastalWaves";
    std::string folder = ctx.args.GetText("folder","");
    std::unique_ptr<FHAnimation> anim;
    if(in.frames > 0 && !folder.empty())
    {
        anim.reset(new FHAnimation(fhgisapi::ScriptPath(folder)));
        anim->history.type = "multiphase";
        std::error_code ec;
        std::filesystem::create_directories(anim->folder,ec);
        // the terrain, so the player and the animations show the flow on its slopes
        anim->SetTerrain(in.dem);
    }
    auto frame = [&](double t, const mp::MPSolver & s)
    {
        if(!anim) return;
        std::vector<double> speed = mp::MPSpeed(s);
        std::unique_ptr<GeoMapf> v = mp::MPFieldMap(s,in.dem,speed,true,&s.h);
        if(coast)
        {
            std::vector<double> lev(s.h.size(),0.0);
            for(size_t i = 0; i < lev.size(); i++) lev[i] = s.z[i] + s.h[i];
            std::unique_ptr<GeoMapf> l = mp::MPFieldMap(s,in.dem,lev,true,&s.h);
            anim->Add(t,"water_level",l.get());
        }else
        {
            std::unique_ptr<GeoMapf> d = mp::MPFieldMap(s,in.dem,s.h,true,&s.h);
            anim->Add(t,"depth",d.get());
        }
        anim->Add(t,"velocity",v.get());
    };
    auto progress = [&](double f) { ctx.Progress(f,"Simulating"); return !ctx.Cancelled(); };
    GpuOf(ctx,in);
    mp::MPMapResults res = mp::MPRun(in,frame,progress);
    if(!res.error.empty()) { ctx.error = res.error; return false; }
    std::string summary = SummaryOf(res,!coast);
    ctx.Log(summary);
    if(coast) CoastOutputs(ctx,C,res);
    else DebrisOutputs(ctx,res,kind);
    if(anim)
    {
        std::string path = anim->Save();
        if(path.empty()) ctx.Log("The frames could not be written: " + anim->error);
        else ctx.Log(std::to_string(anim->Frames()) + " frames in " + path + " (open with Home > Model > History or SimulationHistoryOpen)");
    }
    ctx.result_text = summary;
    return true;
}

// --- the live run: the same model step by step, its maps on the map while it runs (model/simulation.h) -------------
class MPLiveSimulation : public Simulation
{
    std::string m_Kind;
    std::unique_ptr<MPCase> m_Case;
    mp::MPSolver m_S;
    std::unique_ptr<mp::MPGpu> m_Gpu;
    bool m_GpuDirty = false;
    std::string m_Device = "CPU", m_GpuNote;
    double m_Chunk = 1.0;          // simulated seconds per step on the GPU (adjusted to the budget of a step)
    double m_Volume0 = 0.0;
    double m_Peak = 0.0;
    bool m_Finished = false;
    bool m_Coast = false;
    struct Live { std::string name, unit; std::unique_ptr<GeoMapf> map; };
    std::vector<Live> m_Maps;

    // the time of work of a step: the map follows while the model runs
    static constexpr double kBudget = 0.12;

    GeoMapf * MapOf(const char * name)
    {
        for(Live & l : m_Maps) if(l.name == name) return l.map.get();
        return nullptr;
    }
    void AddMap(const char * name, const char * unit)
    {
        Live l;
        l.name = name; l.unit = unit;
        l.map.reset(m_Case->in.dem->GetCopy0());
        m_Maps.push_back(std::move(l));
    }
    template<class F> bool WithGpu(F f, std::string & err)
    {
        return FHWithGpu([&](fhcompute::Device &, std::string & e) { return f(e); },err);
    }
    void ReleaseGpu()
    {
        if(!m_Gpu) return;
        std::string err;
        WithGpu([&](std::string &) { m_Gpu.reset(); return true; },err);
        m_Gpu.reset();
    }
    // the maps from the state of the solver
    void Refresh()
    {
        const mp::MPSolver & s = m_S;
        const GeoMapf * dem = m_Case->in.dem;
        double ysign = dem->cellSizeY() < 0.0? -1.0 : 1.0, xsign = dem->cellSizeX() < 0.0? -1.0 : 1.0;
        GeoMapf * depth = MapOf(m_Coast? "Water depth" : "Flow depth"), * speed = MapOf("Velocity"), * vx = MapOf("Velocity X"), * vy = MapOf("Velocity Y");
        GeoMapf * peak = MapOf(m_Coast? "Peak water level" : "Peak depth"), * eta = MapOf("Surface elevation"), * solids = MapOf("Solid fraction"), * ero = MapOf("Eroded depth");
        double level = m_Case->level, pk = 0.0;
        #pragma omp parallel for reduction(max:pk)
        for(int r = 0; r < s.nr; r++)
        {
            for(int c = 0; c < s.nc; c++)
            {
                size_t i = s.Id(r,c);
                bool wet = s.active[i] && s.h[i] > 0.001;
                auto set = [&](GeoMapf * m, double v, bool show) { if(m == nullptr) return; if(show && s.active[i]) m->data[r][c] = (float)(v); else pcr::setMV(m->data[r][c]); };
                double hc = s.h[i];
                double u = wet? s.hu[i] / hc : 0.0, v = wet? s.hv[i] / hc : 0.0;
                set(depth,hc,wet);
                set(speed,std::hypot(u,v),wet);
                set(vx,xsign * u,wet);
                set(vy,ysign * v,wet);
                set(eta,s.z[i] + hc - level,wet);
                set(solids,hc > 0.0? s.hs[i] / hc : 0.0,wet);
                set(ero,s.eroded[i],s.eroded[i] > 0.0);
                if(m_Coast) set(peak,s.z[i] + s.h_max[i],s.h_max[i] > 0.001);
                else set(peak,s.h_max[i],s.h_max[i] > 0.001);
                if(wet) pk = std::max(pk,std::hypot(u,v));
            }
        }
        m_Peak = pk;
    }
public:
    explicit MPLiveSimulation(const std::string & kind) : m_Kind(kind) {}
    ~MPLiveSimulation() override { ReleaseGpu(); }

    bool Init(ToolContext & ctx) override
    {
        m_Case.reset(new MPCase());
        if(!CaseOf(m_Kind,ctx,*m_Case)) return false;
        m_Coast = m_Kind == "SimulateCoastalWaves";
        mp::MPMapInputs & in = m_Case->in;
        std::string err;
        if(!mp::MPSetup(in,m_S,err) || (in.prepare && !in.prepare(m_S,err))) { ctx.error = err; return false; }
        m_Volume0 = m_S.Volume();
        // the GPU: kept for the whole run, the state back for the maps
        std::string gpu = ctx.args.GetText("gpu","auto");
        if(gpu != "off")
        {
            std::string why;
            if(!mp::MPGpu::Supports(m_S,why))
            {
                if(gpu == "on") { ctx.error = "The GPU can not run this: " + why; return false; }
                m_GpuNote = why;
            }else
            {
                std::unique_ptr<mp::MPGpu> g(new mp::MPGpu());
                std::string e;
                bool ok = (gpu == "on"? FHWithGpu : FHWithFastGpu)([&](fhcompute::Device & d, std::string & ee) { return g->Init(m_S,d,ee); },e);
                if(ok) { m_Gpu = std::move(g); m_Device = "GPU"; }
                else
                {
                    if(g) WithGpu([&](std::string &) { g.reset(); return true; },e);
                    if(gpu == "on") { ctx.error = "The GPU could not run the model: " + e; return false; }
                    m_GpuNote = e;
                }
            }
        }
        if(m_Coast)
        {
            AddMap("Surface elevation","m");
            AddMap("Water depth","m");
            AddMap("Velocity","m/s");
            AddMap("Peak water level","m");
        }else
        {
            AddMap("Flow depth","m");
            AddMap("Velocity","m/s");
            AddMap("Peak depth","m");
            AddMap("Solid fraction","");
            if(in.params.entrainment > 0.0) AddMap("Eroded depth","m");
        }
        AddMap("Velocity X","m/s");
        AddMap("Velocity Y","m/s");
        Refresh();
        ctx.Log("Live run on the " + m_Device + (m_GpuNote.empty()? std::string() : " (" + m_GpuNote + ")") + ": " + std::to_string(m_S.nr) + " x " + std::to_string(m_S.nc) + " cells, " +
                std::to_string((int)(in.duration)) + " s");
        return true;
    }

    bool Step(ToolContext & ctx) override
    {
        double end = m_Case->in.duration;
        auto t0 = std::chrono::steady_clock::now();
        auto spent = [&]() { return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(); };
        if(m_Gpu)
        {
            double target = std::min(end,m_Gpu->Time() + m_Chunk);
            std::string err, run_err;
            bool ok = WithGpu([&](std::string &) { return m_Gpu->RunTo(target,[&](double) { return spent() < kBudget; },run_err); },err);
            if(!ok || !run_err.empty()) { ctx.error = "The GPU: " + (run_err.empty()? err : run_err); return false; }
            m_GpuDirty = true;
            // the step to the next time: as far as the budget goes
            double w = spent();
            if(m_Gpu->Time() >= target - 1e-9 && w < 0.5 * kBudget) m_Chunk *= 1.5;
            else if(m_Gpu->Time() < target - 1e-9) m_Chunk = std::max(0.05,m_Chunk * 0.7);
            return true;
        }
        do
        {
            m_S.Step(std::min(m_S.StableDt(),end - m_S.time));
        }while(m_S.time < end - 1e-9 && spent() < kBudget);
        return true;
    }

    double Time() const override { return m_Gpu? m_Gpu->Time() : m_S.time; }
    double EndTime() const override { return m_Case? m_Case->in.duration : 0.0; }
    bool Done() const override { return Time() >= EndTime() - 1e-9; }

    void Sync() override
    {
        if(m_Gpu && m_GpuDirty)
        {
            std::string err;
            WithGpu([&](std::string &) { m_Gpu->Download(m_S); return true; },err);
            m_GpuDirty = false;
        }
        Refresh();
    }

    std::vector<SimulationMap> LiveMaps() override
    {
        std::vector<SimulationMap> v;
        for(Live & l : m_Maps) v.push_back({l.name,l.unit,l.map.get()});
        return v;
    }
    std::vector<std::string> HistoryMaps() override
    {
        std::vector<std::string> v;
        for(const Live & l : m_Maps) v.push_back(l.name);
        return v;
    }

    std::vector<std::pair<std::string,std::string>> Statistics() override
    {
        auto f = [](double x, int p) { std::ostringstream os; os.precision(p); os << x; return os.str(); };
        std::vector<std::pair<std::string,std::string>> v;
        v.push_back({"Device",m_Device});
        v.push_back({"Volume",f(m_S.Volume(),4) + " m3"});
        if(!m_Coast) v.push_back({"Flowed in or entrained",f(m_S.volume_in,4) + " m3"});
        if(!m_Coast) v.push_back({"Left the map",f(m_S.volume_out,4) + " m3"});
        v.push_back({"Fastest now",f(m_Peak,3) + " m/s"});
        v.push_back({"Time step",f(m_S.last_dt,3) + " s"});
        return v;
    }
    std::vector<std::pair<std::string,double>> Balance() override
    {
        if(m_Coast) return {{"Volume (m3)",m_S.Volume()}};
        return {{"Volume (m3)",m_S.Volume()},{"In (m3)",m_S.volume_in},{"Out (m3)",m_S.volume_out}};
    }

    void Finish(ToolContext & ctx) override
    {
        if(m_Finished || !m_Case) return;
        m_Finished = true;
        Sync();
        mp::MPMapResults res;
        mp::MPResultsOf(m_S,m_Case->in.dem,res);
        res.volume_start = m_Volume0;
        res.device = m_Device;
        res.gpu_note = m_GpuNote;
        ReleaseGpu();
        std::string summary = SummaryOf(res,!m_Coast);
        ctx.Log(summary);
        if(m_Coast) CoastOutputs(ctx,*m_Case,res);
        else DebrisOutputs(ctx,res,m_Kind);
        ctx.result_text = summary;
    }
};

// the tool also as a live simulation (the form runs it live; scripts run the tool to the end, as before)
void RegisterLive(const char * id)
{
    const ToolInfo * t = GetToolRegistry().Find(id);
    if(t == nullptr) return;
    ToolInfo copy = *t;
    std::string kind = id;
    RegisterLiveForm(copy,[kind]() { return std::unique_ptr<Simulation>(new MPLiveSimulation(kind)); });
}
}

void FHRegisterMultiphaseTools()
{
    using namespace fhgis;
    const std::string cat = "Hazard/Debris flows and landslides";
    {
        // the source in view (group Main/Source of the form): areas drawn on the map, released material and/or an
        // inflow of water and solids
        ToolParam dem = ParamData("dem","The elevation model","Map"); dem.label = "Elevation model";
        ToolParam src = ParamData("sources","Source areas: polygons (drawn on the map, or a vector file) with per polygon the depth of the fluid (fluid_depth, m) and of the solids (solid_depth, m) and the basal friction angle (friction_angle, degrees; 0: of the material). A polygon with only a depth (depth) has the solid fraction of the material","Shapes",true);
        src.label = "Source areas"; src.group = "Main/Source";
        ToolParam rel = ParamData("release","Depth of the released material (m): a landslide body, a deposit that fails, a lake of mud (optional with source areas or an inflow)","Map",true);
        rel.label = "Released material (depth, m)"; rel.group = "Main/Source";
        std::vector<ToolParam> ps = {dem,src,rel};
        ToolParam ix = ParamNumber("inflow_x","Inflow: x of the point in the coordinates of the map (-1: no inflow)",-1.0); ix.label = "Inflow point"; ix.group = "Main/Source"; ps.push_back(ix);
        ToolParam iy = ParamNumber("inflow_y","Inflow: y of the point (-1: no inflow)",-1.0); iy.group = "Main/Source"; ps.push_back(iy);
        ToolParam iq = ParamNumber("inflow_peak","Inflow: peak discharge (m3/s) of a triangular hydrograph",50.0,0.0,1e6,"m3/s"); iq.label = "Inflow peak discharge"; iq.group = "Main/Source"; ps.push_back(iq);
        ToolParam id = ParamNumber("inflow_duration","Inflow: duration of the hydrograph (s), the peak in the middle",120.0,1.0,1e6,"s"); id.label = "Inflow duration"; id.group = "Main/Source"; ps.push_back(id);
        for(const ToolParam & p : MaterialParams("debris flow")) ps.push_back(p);
        for(const ToolParam & p : RunParams("debris_flow",600.0)) ps.push_back(p);
        Add("SimulateDebrisFlow","Debris flow (dynamic)",cat,
            "A dynamic simulation of a debris flow, mudflow, rock avalanche or any mix of water and solids: from source areas (polygons with the depth of the fluid and of the solids and a friction angle each), released material (a depth map) and/or an inflow hydrograph at a point, over the elevation model. One mixture of water and grains with its solid fraction and basal pore pressure: the water has the friction of Manning, the grains the Coulomb friction mu(I) on the effective stress (the weight minus the pore pressure), solved so that material at rest stays at rest; the friction of a source moves with its material; the pore pressure returns to hydrostatic over time (liquefied material runs further), and the flow can entrain the bed. Runs live from the form (the flow on the map as it goes). Outputs the peak depth and velocity, the deposit, the eroded depth and the arrival time, and frames of the flow for the time slider.",
            {"debris flow","mudflow","lahar","rock avalanche","runout","multiphase","dynamic","landslide","mu(I)","pore pressure","entrainment","live"},
            ps,Outputs(),
            [](ToolContext & ctx) { return RunToEnd(ctx,"SimulateDebrisFlow"); });
        RegisterLive("SimulateDebrisFlow");
    }
    {
        std::vector<ToolParam> ps = {ParamData("dem","The elevation model","Map"),
                                     ParamData("fos","Factor of safety (FastSlide: -fosout, or AutoHazardSlide)","Map"),
                                     ParamData("failure_depth","Failure depth (m) (FastSlide: -fdout)","Map"),
                                     ParamNumber("fos_threshold","Cells with a factor of safety below this fail",1.0,0.1,3.0)};
        for(const ToolParam & p : MaterialParams("landslide (saturated soil)")) ps.push_back(p);
        for(const ToolParam & p : RunParams("landslide_runout",300.0)) ps.push_back(p);
        Add("SimulateLandslideDynamic","Landslide runout (dynamic)",cat,
            "The dynamic runout of the landslides of FastSlide: the cells whose factor of safety is below the threshold fail with their failure depth, and the failed soil runs out as a mixture of soil and water (the dynamic multiphase model of SimulateDebrisFlow). Use the factor of safety and failure depth of FastSlide (-fosout, -fdout) or of the automatic landslide hazard. The rapid FastSlide model itself is not changed by this: it is the dynamic option after it. Runs live from the form.",
            {"landslide","runout","dynamic","FastSlide","debris flow","failure","multiphase","live"},
            ps,Outputs(),
            [](ToolContext & ctx) { return RunToEnd(ctx,"SimulateLandslideDynamic"); });
        RegisterLive("SimulateLandslideDynamic");
    }
    {
        std::vector<ToolParam> ps = {ParamData("dem","The elevation model with the bathymetry (the sea bed below sea level, negative)","Map")};
        auto grp = [](ToolParam p, const char * g, bool adv = false) { p.group = g; p.advanced = adv; return p; };
        ps.push_back(grp(ParamNumber("sea_level","Still-water level (m), in the heights of the elevation model",0.0,-100.0,100.0,"m"),"Ocean conditions"));
        ps.push_back(grp(ParamNumber("surge","Storm surge (m) on top of the level",0.0,-10.0,20.0,"m"),"Ocean conditions"));
        ps.push_back(grp(ParamNumber("tide_amplitude","Tide: amplitude (m) around the level (0: none)",0.0,0.0,10.0,"m"),"Ocean conditions"));
        ps.push_back(grp(ParamNumber("tide_period","Tide: period (s); 44712 is the semi-diurnal M2 tide",44712.0,600.0,1e6,"s"),"Ocean conditions",true));
        ps.push_back(grp(ParamNumber("wave_height","Wave height (m), crest to trough (0: no waves)",1.0,0.0,30.0,"m"),"Ocean conditions"));
        ps.push_back(grp(ParamNumber("wave_period","Wave period (s)",10.0,1.0,60.0,"s"),"Ocean conditions"));
        ps.push_back(grp(ParamNumber("wave_direction","Wave direction: degrees from the line straight in from the edge",0.0,-80.0,80.0,"degrees"),"Ocean conditions"));
        ps.push_back(grp(ParamChoice("edge","The edge the waves come from (auto: the one with the most sea)",{"auto","west","east","south","north"},"auto"),"Ocean conditions"));
        ps.push_back(grp(ParamNumber("zone_width","Width of the wave zone at the edge, m (0: a wavelength)",0.0,0.0,1e5,"m"),"Ocean conditions",true));
        ps.push_back(grp(ParamBool("absorbing_edges","The other edges with sea take up the waves that reach them (a zone at the still level), so they do not come back; off: walls",true),"Ocean conditions",true));
        ToolParam fb = ParamBool("fill_bathymetry","Where the elevation model has no data (often the sea), an assumed sea bed: falling away from the coast at the slope below, down to the depth below",false);
        fb.label = "Fill missing elevation with an assumed sea bed"; ps.push_back(grp(fb,"Sea bed"));
        ToolParam bs = ParamNumber("bathymetry_slope","Slope of the assumed sea bed away from the coast (0.02: 2 m deeper every 100 m)",0.02,0.001,1.0);
        bs.show_if = "fill_bathymetry=true"; ps.push_back(grp(bs,"Sea bed"));
        ToolParam bd = ParamNumber("bathymetry_depth","Largest depth of the assumed sea bed below the sea level, m",30.0,1.0,5000.0,"m");
        bd.show_if = "fill_bathymetry=true"; ps.push_back(grp(bd,"Sea bed"));
        ps.push_back(grp(ParamBool("dispersive","Dispersive waves (non-hydrostatic, Boussinesq-type): right for wind waves; off: shallow water only, for long waves and surges",true),"Model",true));
        ps.push_back(grp(ParamNumber("dispersive_min_depth","Water shallower than this (m) is plain shallow water (the swash): 1 m keeps steep rocky shores stable",1.0,0.01,20.0,"m"),"Model",true));
        ps.push_back(grp(ParamNumber("manning","Manning's n of the bed",0.025,0.0,1.0),"Model",true));
        ps.push_back(ParamNumber("duration","Simulated time, s",900.0,1.0,1e7,"s"));
        ps.push_back(grp(ParamInteger("frames","Frames of the water level and velocity written during the run (0: none)",31,0,2000),"Run"));
        ps.push_back(grp(ParamText("folder","The folder of the frames (history.json for the time slider)","coastal_waves"),"Run"));
        ps.push_back(grp(ParamNumber("cfl","Courant number of the time step (0.1 to 0.5)",0.45,0.05,0.5),"Run",true));
        ps.push_back(grp(ParamChoice("gpu","Run on the GPU (auto: when there is a hardware GPU, else the CPU). Dispersive waves and the wave zones run on the CPU",{"auto","on","off"},"auto"),"Run",true));
        Add("SimulateCoastalWaves","Coastal waves and flooding (dynamic)","Hazard/Coast",
            "A dynamic simulation of the sea on a coast: the still-water level with storm surge and tide, and waves coming in from the seaward edge, over an elevation model with its bathymetry (or, where it has no data, an assumed sea bed falling away from the coast). The sea is filled to the level from the edges of the map; in a zone along the seaward edge the water is made to follow the waves of the height and period given (with the tide), and the other edges with sea take up the waves that reach them, so nothing comes back from the edges. The waves are dispersive (a non-hydrostatic model in hyperbolic form) where the water is deep enough and they do not break; where they break and in the swash they are shallow water, so the bores, the run-up and the flooding of the land follow. Runs live from the form. Outputs the peak depth on land, the peak water level, the peak velocity and the arrival time, and frames for the time slider.",
            {"coast","coastal flooding","waves","run-up","overtopping","storm surge","tide","Boussinesq","non-hydrostatic","dynamic","bathymetry","live"},
            ps,
            {ToolOutput("inundation","Map","Peak water depth on land (m)"),ToolOutput("max_level","Map","Peak water level (m)"),ToolOutput("max_velocity","Map","Peak velocity (m/s)"),
             ToolOutput("max_depth","Map","Peak water depth (m)"),ToolOutput("arrival","Map","Time the water arrived (s)")},
            [](ToolContext & ctx) { return RunToEnd(ctx,"SimulateCoastalWaves"); });
        RegisterLive("SimulateCoastalWaves");
    }
}
