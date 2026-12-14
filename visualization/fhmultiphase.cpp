// the tools of the dynamic multiphase model (model/multiphase): debris flows, mudflows, rock avalanches and the
// dynamic runout of landslides (from the factor of safety and failure depth of FastSlide)
#include "fhmultiphase.h"
#include "fhgisutil.h"
#include "fhanimation.h"
#include "fhgistools.h"
#include "fhgisanalysis.h"
#include "fhkernel.h"
#include "../model/multiphase/mpmaps.h"
#include "../common/registry/toolregistry.h"
#include <filesystem>
#include <sstream>

namespace
{
using namespace fhgis;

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
    ToolParam gs = ParamNumber("grain_size","Grain size for the rheology mu(I), m (-1: of the material)",-1.0,-1.0,5.0,"m");
    gs.group = "Material"; v.push_back(adv(gs));
    ToolParam co = ParamNumber("cohesion","Cohesion, Pa (-1: of the material)",-1.0,-1.0,1e6,"Pa");
    co.group = "Material"; v.push_back(adv(co));
    ToolParam pp = ParamNumber("pore_pressure","Pore pressure of the released material relative to hydrostatic: 1 saturated, above 1 towards liquefaction, 0 dry (-1: of the material)",-1.0,-1.0,3.0);
    pp.label = "Pore pressure"; pp.group = "Main/Material"; v.push_back(pp);
    ToolParam pd = ParamNumber("pore_diffusivity","How fast the pore pressure returns to hydrostatic, m2/s (-1: of the material)",-1.0,-1.0,10.0,"m2/s");
    pd.group = "Material"; v.push_back(adv(pd));
    ToolParam di = ParamNumber("dilatancy","Dilatancy: loose material that shears raises its pore pressure (0: off)",0.0,0.0,100.0);
    di.group = "Material"; v.push_back(adv(di));
    ToolParam mn = ParamNumber("manning","Manning's n of the water (-1: of the material)",-1.0,-1.0,1.0);
    mn.group = "Material"; v.push_back(adv(mn));
    ToolParam vx = ParamNumber("voellmy","Voellmy turbulence xi, m/s2, the speed-squared resistance of dry avalanches (-1: of the material; 0: none; 100 to 1000 is typical)",-1.0,-1.0,1e5,"m/s2");
    vx.group = "Material"; v.push_back(adv(vx));
    ToolParam en = ParamNumber("entrainment","Entrainment of the bed: growth rate E of McDougall and Hungr (1/m; 0: off; 0.001 to 0.02 is typical)",0.0,0.0,1.0,"1/m");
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
    over("pore_diffusivity",m.diffusivity);
    over("manning",m.manning);
    over("voellmy",m.voellmy_xi);
    mp::MPApplyMaterial(m,in.params);
    in.alpha = m.alpha;
    in.r_rel = m.r_rel;
    in.params.dilatancy = ctx.args.GetNumber("dilatancy",0.0);
    in.params.entrainment = ctx.args.GetNumber("entrainment",0.0);
    in.params.bed_alpha = m.alpha > 0.0? m.alpha : 0.6;
    in.erodible = ctx.args.GetData<GeoMapf>("erodible");
    in.erodible_value = ctx.args.GetNumber("erodible_depth",1.0);
    in.params.open_boundaries = ctx.args.GetBool("open_boundaries",true);
    in.params.cfl = ctx.args.GetNumber("cfl",0.45);
    in.duration = ctx.args.GetNumber("duration",600.0);
    in.frames = (int)(ctx.args.GetNumber("frames",31));
    ctx.Log("Material: " + name + " (solid fraction " + std::to_string(m.alpha).substr(0,4) + ", friction angle " + std::to_string(m.friction_deg).substr(0,4) +
            " degrees, pore pressure " + std::to_string(m.r_rel).substr(0,4) + " x hydrostatic)");
    return true;
}

// runs, writes the frames and outputs the maps
bool RunAndOutput(ToolContext & ctx, mp::MPMapInputs & in, const std::string & source)
{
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
        std::unique_ptr<GeoMapf> d = mp::MPFieldMap(s,in.dem,s.h,true,&s.h);
        std::unique_ptr<GeoMapf> v = mp::MPFieldMap(s,in.dem,speed,true,&s.h);
        anim->Add(t,"depth",d.get());
        anim->Add(t,"velocity",v.get());
    };
    auto progress = [&](double f) { ctx.Progress(f,"Simulating"); return !ctx.Cancelled(); };
    std::string gpu = ctx.args.GetText("gpu","auto");
    if(gpu != "off") in.gpu = gpu == "on"? FHWithGpu : FHWithFastGpu;
    in.gpu_required = gpu == "on";
    mp::MPMapResults res = mp::MPRun(in,frame,progress);
    if(!res.error.empty()) { ctx.error = res.error; return false; }
    std::ostringstream os;
    os.precision(4);
    os << "Simulated on the " << res.device << (res.gpu_note.empty()? std::string() : " (" + res.gpu_note + ")") << ": " << res.time << " s in " << res.steps << " steps; volume " << res.volume_start << " m3 at the start, "
       << res.volume_end << " m3 at the end (" << res.volume_in << " m3 entrained or flowed in, " << res.volume_out << " m3 left the map)";
    ctx.Log(os.str());
    ctx.Output(res.h_max.release(),"max_depth","Peak flow depth (m)",source);
    ctx.Output(res.v_max.release(),"max_velocity","Peak velocity (m/s)",source);
    ctx.Output(res.deposit.release(),"deposit","Depth of the material at the end (m)",source);
    ctx.Output(res.eroded.release(),"eroded","Depth of bed entrained (m)",source);
    ctx.Output(res.arrival.release(),"arrival","Time the flow arrived (s)",source);
    if(anim)
    {
        std::string path = anim->Save();
        if(path.empty()) ctx.Log("The frames could not be written: " + anim->error);
        else ctx.Log(std::to_string(anim->Frames()) + " frames in " + path + " (open with Home > Model > History or SimulationHistoryOpen)");
    }
    ctx.result_text = os.str();
    return true;
}

// the coastal tool: the sea filled to the level, waves from the seaward edge
bool CoastalRun(ToolContext & ctx)
{
    mp::MPMapInputs in;
    in.dem = NeedMap(ctx,"dem","elevation model with bathymetry");
    if(in.dem == nullptr) return false;
    in.params.manning = ctx.args.GetNumber("manning",0.025);
    in.params.dispersive = ctx.args.GetBool("dispersive",true);
    in.params.nh_min_depth = std::max(0.01,ctx.args.GetNumber("dispersive_min_depth",1.0));
    in.params.open_boundaries = false;
    in.params.cfl = ctx.args.GetNumber("cfl",0.45);
    in.params.h_dry = 1e-4;
    in.duration = ctx.args.GetNumber("duration",900.0);
    in.frames = (int)(ctx.args.GetNumber("frames",31));
    double level = ctx.args.GetNumber("sea_level",0.0) + ctx.args.GetNumber("surge",0.0);
    double tide = ctx.args.GetNumber("tide_amplitude",0.0), tperiod = ctx.args.GetNumber("tide_period",44712.0);
    double hs = ctx.args.GetNumber("wave_height",1.0), tp = ctx.args.GetNumber("wave_period",10.0);
    double dir = ctx.args.GetNumber("wave_direction",0.0);
    std::string edge_s = ctx.args.GetText("edge","auto");
    double zone = ctx.args.GetNumber("zone_width",0.0);
    int sea_cells = 0, edge = 0;
    in.prepare = [&](mp::MPSolver & s, std::string & err)
    {
        // the solver's edges: 0 first column, 1 last column, 2 first row, 3 last row; the first row is the north
        // of the map when the rows go south, as in most files
        std::vector<std::string> names = {"west","east","south","north"};
        if(in.dem->cellSizeY() < 0.0) std::swap(names[2],names[3]);
        edge = -1;
        for(int e = 0; e < 4; e++) if(edge_s == names[(size_t)(e)]) edge = e;
        if(edge < 0) edge = mp::MPSeawardEdge(s,level);
        // rows run down the map: row 0 is the north edge when the cell size in y is negative
        sea_cells = mp::MPFillSea(s,level,-1);
        if(sea_cells == 0) { err = "No sea: no cell below the sea level (" + std::to_string(level) + " m) is connected to an edge of the map"; return false; }
        mp::MPWaveMaker wm;
        wm.edge = edge;
        // a regular wave of the height and period: amplitude H / 2; the zone a wavelength wide at the depth of the edge
        double depth_edge = 0.0; int n = 0;
        int len = edge < 2? s.nr : s.nc;
        for(int k = 0; k < len; k++)
        {
            int r = edge < 2? k : (edge == 2? 0 : s.nr - 1), c = edge < 2? (edge == 0? 0 : s.nc - 1) : k;
            if(s.h[s.Id(r,c)] > 0.0) { depth_edge += s.h[s.Id(r,c)]; n++; }
        }
        depth_edge = n > 0? depth_edge / n : 10.0;
        double L = 2.0 * M_PI / mp::MPWaveNumber(tp,depth_edge);
        wm.width = zone > 0.0? zone : std::max(L,3.0 * std::max(s.dx,s.dy));
        if(hs > 0.0) wm.waves.push_back({0.5 * hs,tp,dir,0.0});
        if(tide > 0.0)
        {
            for(double t = 0.0; t <= in.duration + tperiod / 48.0; t += tperiod / 48.0) { wm.level_t.push_back(t); wm.level.push_back(level + tide * std::sin(2.0 * M_PI * t / tperiod)); }
        }
        s.wavemakers.push_back(wm);
        ctx.Log("Sea: " + std::to_string(sea_cells) + " cells below " + std::to_string(level).substr(0,6) + " m; waves from the " + names[(size_t)(edge)] +
                " edge (" + std::to_string(depth_edge).substr(0,5) + " m deep there, wavelength " + std::to_string(L).substr(0,6) + " m, relaxation zone " + std::to_string(wm.width).substr(0,6) + " m)");
        return true;
    };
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
        std::vector<double> lev(s.h.size(),0.0), speed = mp::MPSpeed(s);
        for(size_t i = 0; i < lev.size(); i++) lev[i] = s.z[i] + s.h[i];
        std::unique_ptr<GeoMapf> l = mp::MPFieldMap(s,in.dem,lev,true,&s.h);
        std::unique_ptr<GeoMapf> v = mp::MPFieldMap(s,in.dem,speed,true,&s.h);
        anim->Add(t,"water_level",l.get());
        anim->Add(t,"velocity",v.get());
    };
    auto progress = [&](double f) { ctx.Progress(f,"Simulating"); return !ctx.Cancelled(); };
    std::string gpu = ctx.args.GetText("gpu","auto");
    if(gpu != "off") in.gpu = gpu == "on"? FHWithGpu : FHWithFastGpu;
    in.gpu_required = gpu == "on";
    mp::MPMapResults res = mp::MPRun(in,frame,progress);
    if(!res.error.empty()) { ctx.error = res.error; return false; }
    // the flooding on land: the depth where the bed is above the still-water level
    std::unique_ptr<GeoMapf> land(res.h_max->GetCopy0());
    for(int r = 0; r < land->nrRows(); r++) for(int c = 0; c < land->nrCols(); c++)
    {
        float z = in.dem->data[r][c], d = res.h_max->data[r][c];
        land->data[r][c] = (!IsMV(z) && !IsMV(d) && z >= level && d > 0.0f)? d : 0.0f;
        if(IsMV(z)) pcr::setMV(land->data[r][c]);
    }
    std::ostringstream os;
    os.precision(4);
    os << "Simulated on the " << res.device << (res.gpu_note.empty()? std::string() : " (" + res.gpu_note + ")") << ": " << res.time << " s in " << res.steps << " steps";
    ctx.Log(os.str());
    ctx.Output(land.release(),"inundation","Peak water depth on land (m)","SimulateCoastalWaves");
    ctx.Output(res.level_max.release(),"max_level","Peak water level (m)","SimulateCoastalWaves");
    ctx.Output(res.v_max.release(),"max_velocity","Peak velocity (m/s)","SimulateCoastalWaves");
    ctx.Output(res.h_max.release(),"max_depth","Peak water depth (m)","SimulateCoastalWaves");
    ctx.Output(res.arrival.release(),"arrival","Time the water arrived (s)","SimulateCoastalWaves");
    if(anim)
    {
        std::string path = anim->Save();
        if(!path.empty()) ctx.Log(std::to_string(anim->Frames()) + " frames in " + path + " (open with Home > Model > History or SimulationHistoryOpen)");
    }
    ctx.result_text = os.str();
    return true;
}
}

void FHRegisterMultiphaseTools()
{
    using namespace fhgis;
    const std::string cat = "Hazard/Debris flows and landslides";
    {
        // the source in view (group Main/Source of the form): released material and/or an inflow of water and solids
        ToolParam dem = ParamData("dem","The elevation model","Map"); dem.label = "Elevation model";
        ToolParam rel = ParamData("release","Depth of the released material (m): a landslide body, a deposit that fails, a lake of mud (optional with an inflow)","Map",true);
        rel.label = "Released material (depth, m)"; rel.group = "Main/Source";
        std::vector<ToolParam> ps = {dem,rel};
        ToolParam ix = ParamNumber("inflow_x","Inflow: x of the point in the coordinates of the map (-1: no inflow)",-1.0); ix.label = "Inflow point"; ix.group = "Main/Source"; ps.push_back(ix);
        ToolParam iy = ParamNumber("inflow_y","Inflow: y of the point (-1: no inflow)",-1.0); iy.group = "Main/Source"; ps.push_back(iy);
        ToolParam iq = ParamNumber("inflow_peak","Inflow: peak discharge (m3/s) of a triangular hydrograph",50.0,0.0,1e6,"m3/s"); iq.label = "Inflow peak discharge"; iq.group = "Main/Source"; ps.push_back(iq);
        ToolParam id = ParamNumber("inflow_duration","Inflow: duration of the hydrograph (s), the peak in the middle",120.0,1.0,1e6,"s"); id.label = "Inflow duration"; id.group = "Main/Source"; ps.push_back(id);
        for(const ToolParam & p : MaterialParams("debris flow")) ps.push_back(p);
        for(const ToolParam & p : RunParams("debris_flow",600.0)) ps.push_back(p);
        Add("SimulateDebrisFlow","Debris flow (dynamic)",cat,
            "A dynamic simulation of a debris flow, mudflow, rock avalanche or any mix of water and solids: from released material (a depth map) and/or an inflow hydrograph at a point, over the elevation model. One mixture of water and grains with its solid fraction and basal pore pressure: the water has the friction of Manning, the grains the Coulomb friction mu(I) on the effective stress (the weight minus the pore pressure), solved so that material at rest stays at rest; the pore pressure returns to hydrostatic over time (liquefied material runs further), and the flow can entrain the bed. Outputs the peak depth and velocity, the deposit, the eroded depth and the arrival time, and frames of the flow for the time slider.",
            {"debris flow","mudflow","lahar","rock avalanche","runout","multiphase","dynamic","landslide","mu(I)","pore pressure","entrainment"},
            ps,Outputs(),
            [](ToolContext & ctx)
            {
                mp::MPMapInputs in;
                in.dem = NeedMap(ctx,"dem","elevation model");
                if(in.dem == nullptr) return false;
                in.release = ctx.args.GetData<GeoMapf>("release");
                if(!MaterialOf(ctx,in,"debris flow")) return false;
                double x = ctx.args.GetNumber("inflow_x",-1.0), y = ctx.args.GetNumber("inflow_y",-1.0);
                if(x != -1.0 && y != -1.0)
                {
                    mp::MPInflow f;
                    f.c = (int)(std::floor((x - in.dem->west()) / in.dem->cellSizeX()));
                    f.r = (int)(std::floor((y - in.dem->north()) / in.dem->cellSizeY()));
                    double q = ctx.args.GetNumber("inflow_peak",50.0), d = ctx.args.GetNumber("inflow_duration",120.0);
                    f.t = {0.0,0.5 * d,d}; f.q = {0.0,q,0.0};
                    f.alpha = in.alpha;
                    in.inflows.push_back(f);
                }
                if(in.release == nullptr && in.inflows.empty()) { ctx.error = "No released material (release) and no inflow (inflow_x, inflow_y)"; return false; }
                return RunAndOutput(ctx,in,"SimulateDebrisFlow");
            });
    }
    {
        std::vector<ToolParam> ps = {ParamData("dem","The elevation model","Map"),
                                     ParamData("fos","Factor of safety (FastSlide: -fosout, or AutoHazardSlide)","Map"),
                                     ParamData("failure_depth","Failure depth (m) (FastSlide: -fdout)","Map"),
                                     ParamNumber("fos_threshold","Cells with a factor of safety below this fail",1.0,0.1,3.0)};
        for(const ToolParam & p : MaterialParams("landslide (saturated soil)")) ps.push_back(p);
        for(const ToolParam & p : RunParams("landslide_runout",300.0)) ps.push_back(p);
        Add("SimulateLandslideDynamic","Landslide runout (dynamic)",cat,
            "The dynamic runout of the landslides of FastSlide: the cells whose factor of safety is below the threshold fail with their failure depth, and the failed soil runs out as a mixture of soil and water (the dynamic multiphase model of SimulateDebrisFlow). Use the factor of safety and failure depth of FastSlide (-fosout, -fdout) or of the automatic landslide hazard. The rapid FastSlide model itself is not changed by this: it is the dynamic option after it.",
            {"landslide","runout","dynamic","FastSlide","debris flow","failure","multiphase"},
            ps,Outputs(),
            [](ToolContext & ctx)
            {
                mp::MPMapInputs in;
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
                std::unique_ptr<GeoMapf> release(in.dem->GetCopy0());
                int failed = 0;
                for(int r = 0; r < in.dem->nrRows(); r++) for(int c = 0; c < in.dem->nrCols(); c++)
                {
                    float f = fos->data[r][c], d = fd->data[r][c];
                    bool fail = !IsMV(f) && !IsMV(d) && f < thr && d > 0.0f;
                    release->data[r][c] = fail? d : 0.0f;
                    if(fail) failed++;
                }
                if(failed == 0) { ctx.error = "No cell has a factor of safety below " + std::to_string(thr) + " and a failure depth"; return false; }
                ctx.Log(std::to_string(failed) + " cells fail");
                in.release = release.get();
                return RunAndOutput(ctx,in,"SimulateLandslideDynamic");
            });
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
        ps.push_back(grp(ParamBool("dispersive","Dispersive waves (non-hydrostatic, Boussinesq-type): right for wind waves; off: shallow water only, for long waves and surges",true),"Model",true));
        ps.push_back(grp(ParamNumber("dispersive_min_depth","Water shallower than this (m) is plain shallow water (the swash): 1 m keeps steep rocky shores stable",1.0,0.01,20.0,"m"),"Model",true));
        ps.push_back(grp(ParamNumber("manning","Manning's n of the bed",0.025,0.0,1.0),"Model",true));
        ps.push_back(ParamNumber("duration","Simulated time, s",900.0,1.0,1e7,"s"));
        ps.push_back(grp(ParamInteger("frames","Frames of the water level and velocity written during the run (0: none)",31,0,2000),"Run"));
        ps.push_back(grp(ParamText("folder","The folder of the frames (history.json for the time slider)","coastal_waves"),"Run"));
        ps.push_back(grp(ParamNumber("cfl","Courant number of the time step (0.1 to 0.5)",0.45,0.05,0.5),"Run",true));
        Add("SimulateCoastalWaves","Coastal waves and flooding (dynamic)","Hazard/Coast",
            "A dynamic simulation of the sea on a coast: the still-water level with storm surge and tide, and waves coming in from the seaward edge, over an elevation model with its bathymetry. The waves are dispersive (a non-hydrostatic model in hyperbolic form) where the water is deep enough and they do not break; where they break and in the swash they are shallow water, so the bores, the run-up and the flooding of the land follow. Outputs the peak depth on land, the peak water level, the peak velocity and the arrival time, and frames for the time slider.",
            {"coast","coastal flooding","waves","run-up","overtopping","storm surge","tide","Boussinesq","non-hydrostatic","dynamic"},
            ps,
            {ToolOutput("inundation","Map","Peak water depth on land (m)"),ToolOutput("max_level","Map","Peak water level (m)"),ToolOutput("max_velocity","Map","Peak velocity (m/s)"),
             ToolOutput("max_depth","Map","Peak water depth (m)"),ToolOutput("arrival","Map","Time the water arrived (s)")},
            CoastalRun);
    }
}
