// EXPERIMENTAL: the tools of the multi-hazard system (option FH_EXPERIMENTAL; compiled into the interface library
// with it). Tool ids start with Experimental and are in the toolbox category Experimental; in scripts they are also
// in the namespace Experimental (Experimental::MultiHazard(...)).
#include "mhtools.h"
#include "mhcoupler.h"
#include "mhgustsmaps.h"
#include "fhgisutil.h"
#include "fhanimation.h"
#include "fhkernel.h"
#include "fhgistools.h"
#include "fhgisanalysis.h"
#include "../../common/registry/toolregistry.h"
#include <filesystem>
#include <fstream>
#include <sstream>
#include <map>
#include <mutex>

namespace
{
using namespace fhgis;
using namespace fhexp::multihazard;

std::vector<std::string> MaterialNames()
{
    std::vector<std::string> v;
    for(const mp::MPMaterial & m : mp::MPMaterials()) v.push_back(m.name);
    return v;
}

bool Has(const std::string & list, const char * what) { return (", " + list + ",").find(std::string(what)) != std::string::npos; }

// the paths of the bodies as GeoJSON lines (in the coordinates of the elevation model)
bool WritePaths(const MultiHazard & m, const std::string & file, std::string & err)
{
    std::ofstream o(file);
    if(!o) { err = "Cannot write " + file; return false; }
    o.precision(10);
    o << "{\"type\":\"FeatureCollection\",\"features\":[";
    bool first = true;
    for(const BodyState & b : m.bodies.States())
    {
        const std::vector<double> & p = m.bodies.Path(b.id);
        if(p.size() < 6) continue;
        o << (first? "" : ",") << "{\"type\":\"Feature\",\"properties\":{\"id\":" << b.id << ",\"kind\":\""
          << (b.kind == BodyKind::Boulder? "boulder" : b.kind == BodyKind::Log? "log" : "car") << "\",\"mass\":" << b.mass << ",\"peak_force\":" << b.peak_force
          << "},\"geometry\":{\"type\":\"LineString\",\"coordinates\":[";
        for(size_t k = 0; k + 2 < p.size(); k += 3)
        {
            double X, Y;
            m.ToMap(p[k],p[k + 2],X,Y);
            o << (k? "," : "") << "[" << X << "," << Y << "," << p[k + 1] << "]";
        }
        o << "]}}";
        first = false;
    }
    o << "]}";
    return true;
}

// --- running models controlled from scripts: a session per model, by its id -------------------------------------------
struct Session
{
    std::unique_ptr<GeoMapf> dem, canopy, buildings, release;
    MultiHazard m;
    size_t events_seen = 0;
};
std::mutex & SessionsLock() { static std::mutex m; return m; }
std::map<int,std::unique_ptr<Session>> & Sessions() { static std::map<int,std::unique_ptr<Session>> s; return s; }

Session * SessionOf(ToolContext & ctx)
{
    std::string id = ctx.args.GetText("id","");
    std::lock_guard<std::mutex> l(SessionsLock());
    auto it = Sessions().find(std::atoi(id.c_str()));
    if(id.empty() || it == Sessions().end()) { ctx.error = "No running experimental model with the id '" + id + "' (Experimental::SimulationStart gives one)"; return nullptr; }
    return it->second.get();
}

std::unique_ptr<GeoMapf> CopyOf(const GeoMapf * m) { return m? std::unique_ptr<GeoMapf>(m->GetCopy()) : nullptr; }

std::string EventsSince(Session & s)
{
    std::ostringstream os;
    for(size_t k = s.events_seen; k < s.m.events.size(); k++)
    {
        const MHEvent & e = s.m.events[k];
        os << "t = " << (int)(e.t) << " s: " << e.text << " at " << (long long)(e.x) << ", " << (long long)(e.y) << "\n";
    }
    s.events_seen = s.m.events.size();
    return os.str();
}

ToolParam StormParam()
{
    ToolParam p = ParamText("storm","A storm over time in place of the constant rain and wind, to its last row: rows of minutes, rain (mm/h), wind (m/s), direction (degrees), with ; between them (empty: the constant rain and wind)","");
    p.optional = true;
    p.editor = "storm";
    return p;
}

// the storm of the argument "storm", in place of the constant rain and wind; none: they stay
bool StormOf(ToolContext & ctx, MHSettings & S)
{
    std::string text = ctx.args.GetText("storm","");
    if(text.empty()) return true;
    Storm storm;
    if(!Storm::Parse(text,storm,ctx.error)) return false;
    S.SetStorm(storm);
    return true;
}

// the rain, the wind and the failed soil over the run, and what happened, for the player of the frames
void Record(const MultiHazard & m, const std::vector<double> & times, const std::vector<double> & failed, fhalg::History & h)
{
    std::vector<double> wt, wind;
    for(double t : times) { double dir; wt.push_back(t); wind.push_back(m.WindAt(t,dir)); }
    std::vector<double> rt = m.S.rain_t, rain = m.S.rain;
    if(rt.back() < m.S.duration) { rt.push_back(m.S.duration); rain.push_back(rain.back()); }
    h.curves = {{"Rain","mm/h",rt,rain,true},{"Wind","m/s",wt,wind,false},{"Failed soil","m3",times,failed,false}};
    for(const MHEvent & e : m.events) h.events.push_back({e.t,e.x,e.y,e.kind,e.text});
}

bool RunMultiHazard(ToolContext & ctx)
{
    GeoMapf * dem = NeedMap(ctx,"dem","elevation model");
    if(dem == nullptr) return false;
    std::string proc = ctx.args.GetText("processes","landslides,wind,trees,bodies");
    MHSettings S;
    S.landslides = Has(proc,"landslides");
    S.wind = Has(proc,"wind");
    S.trees = Has(proc,"trees");
    S.bodies = Has(proc,"bodies");
    S.material = ctx.args.GetText("material","landslide (saturated soil)");
    S.duration = ctx.args.GetNumber("duration",3600.0);
    S.SetRain(ctx.args.GetNumber("rain",0.0),ctx.args.GetNumber("rain_duration",-1.0));
    S.wind_speed = {ctx.args.GetNumber("wind_speed",25.0)};
    S.wind_dir = {ctx.args.GetNumber("wind_direction",270.0)};
    if(!StormOf(ctx,S)) return false;
    S.wind_every = ctx.args.GetNumber("wind_every",600.0);
    S.wind_coarsen = (int)(ctx.args.GetNumber("wind_coarsen",2.0));
    S.slope.soil_depth = ctx.args.GetNumber("soil_depth",1.5);
    S.slope.cohesion = ctx.args.GetNumber("cohesion",6500.0);
    S.slope.friction_deg = ctx.args.GetNumber("friction_angle",33.0);
    S.slope.wetness0 = ctx.args.GetNumber("wetness",0.5);
    S.slope.ks = ctx.args.GetNumber("infiltration",20.0) / 3.6e6;
    S.slope_every = ctx.args.GetNumber("slope_every",120.0);
    S.release_alpha = ctx.args.GetNumber("solid_fraction",-1.0);
    S.release_pore = ctx.args.GetNumber("pore_pressure",-1.0);
    S.manning = ctx.args.GetNumber("manning",-1.0);
    S.boulders_per_release = (int)(ctx.args.GetNumber("boulders_per_release",3.0));
    S.boulder_size = ctx.args.GetNumber("boulder_size",1.0);
    std::string gpu = ctx.args.GetText("gpu","auto");
    if(gpu != "off") S.gpu = gpu == "on"? FHWithGpu : FHWithFastGpu;
    GeoMapf * canopy = ctx.args.GetData<GeoMapf>("canopy");
    if(S.trees && canopy == nullptr) { ctx.Log("No canopy height map: no trees"); S.trees = false; }
    MultiHazard m;
    m.log = [&](const std::string & l) { ctx.Log(l); };
    if(!m.Setup(dem,canopy,ctx.args.GetData<GeoMapf>("buildings"),ctx.args.GetData<GeoMapf>("release"),S,ctx.args.GetData<GeoMapf>("soil_depth_map"))) { ctx.error = m.error; return false; }
    //frames for the time slider
    int frames = (int)(ctx.args.GetNumber("frames",31));
    std::string folder = ctx.args.GetText("folder","");
    std::unique_ptr<FHAnimation> anim;
    if(frames > 1 && !folder.empty())
    {
        anim.reset(new FHAnimation(fhgisapi::ScriptPath(folder)));
        anim->history.type = "multihazard";
        std::error_code ec;
        std::filesystem::create_directories(anim->folder,ec);
    }
    std::vector<double> times, failed;
    auto frame = [&]()
    {
        times.push_back(m.flow.time);
        failed.push_back(m.released_volume);
        double dir, wind = m.WindAt(m.flow.time,dir);
        ctx.AddSeriesRow("Storm",{{"Time (min)",m.flow.time / 60.0},{"Rain (mm/h)",m.RainAt(m.flow.time)},{"Wind (m/s)",wind},{"Failed soil (m3)",m.released_volume}});
        if(!anim) return;
        std::vector<double> speed = mp::MPSpeed(m.flow), solids(m.flow.h.size(),0.0);
        for(size_t i = 0; i < solids.size(); i++) if(m.flow.h[i] > 0.001) solids[i] = m.flow.hs[i] / m.flow.h[i];
        std::unique_ptr<GeoMapf> d = mp::MPFieldMap(m.flow,dem,m.flow.h,true,&m.flow.h);
        std::unique_ptr<GeoMapf> v = mp::MPFieldMap(m.flow,dem,speed,true,&m.flow.h);
        std::unique_ptr<GeoMapf> a = mp::MPFieldMap(m.flow,dem,solids,true,&m.flow.h);
        anim->Add(m.flow.time,"depth",d.get());
        anim->Add(m.flow.time,"velocity",v.get());
        anim->Add(m.flow.time,"solids",a.get());
    };
    frame();
    int nf = std::max(1,frames - 1);
    for(int k = 1; k <= nf; k++)
    {
        double t = S.duration * k / nf;
        double t0 = m.flow.time;
        if(!m.Run(t,[&](double) { ctx.Progress((m.flow.time) / S.duration,"Simulating"); return !ctx.Cancelled(); })) { ctx.error = m.error; return false; }
        (void)(t0);
        frame();
    }
    //results
    std::string src = "ExperimentalMultiHazard";
    std::vector<double> fallen(m.trees.fallen), fos(m.slopes.fos_min);
    for(double & f : fos) if(f >= 99.0) f = 99.0;
    ctx.Output(mp::MPFieldMap(m.flow,dem,m.flow.h_max,true,&m.flow.h_max).release(),"max_depth","Peak depth of the flow (m)",src);
    ctx.Output(mp::MPFieldMap(m.flow,dem,m.flow.v_max,true,&m.flow.h_max).release(),"max_velocity","Peak velocity (m/s)",src);
    ctx.Output(mp::MPFieldMap(m.flow,dem,m.flow.a_peak,true,&m.flow.h_max).release(),"solids_at_peak","Solid fraction at the moment of the peak depth (0 to 1)",src);
    ctx.Output(mp::MPFieldMap(m.flow,dem,m.flow.h,true,&m.flow.h).release(),"deposit","Depth of the flow and its deposits at the end (m)",src);
    if(S.landslides)
    {
        ctx.Output(mp::MPFieldMap(m.flow,dem,m.released).release(),"released","Depth of soil that failed (m)",src);
        ctx.Output(mp::MPFieldMap(m.flow,dem,fos).release(),"fos_min","Lowest factor of safety of the soil during the run",src);
    }
    if(S.trees) ctx.Output(mp::MPFieldMap(m.flow,dem,fallen).release(),"trees_fallen","Share of the trees fallen (0 to 1)",src);
    if(S.wind) ctx.Output(mp::MPFieldMap(m.flow,dem,m.gust_max).release(),"gust_max","Highest gust at the crowns (m/s)",src);
    std::string paths = ctx.args.GetText("paths","");
    if(S.bodies && !paths.empty())
    {
        std::string err;
        if(!WritePaths(m,fhgisapi::ScriptPath(paths),err)) ctx.Log(err);
        else ctx.Log("The paths of " + std::to_string(m.bodies.Count()) + " bodies in " + paths);
    }
    if(anim)
    {
        Record(m,times,failed,anim->history);
        std::string path = anim->Save();
        if(path.empty()) ctx.Log("The frames could not be written: " + anim->error);
        else ctx.Log(std::to_string(anim->Frames()) + " frames in " + path);
    }
    std::ostringstream os;
    os.precision(4);
    os << "EXPERIMENTAL multi-hazard run of " << m.flow.time << " s (" << m.flow.steps << " steps): " << m.released_volume << " m3 of soil failed, "
       << m.rain_volume << " m3 of rain (" << m.infiltrated_volume << " m3 infiltrated), " << m.wind_updates << " wind updates, " << m.bodies.Count() << " bodies ("
       << m.logs_made << " logs from fallen trees), " << m.events.size() << " events";
    for(const MHEvent & e : m.events) os << "\n  t = " << (int)(e.t) << " s: " << e.text;
    ctx.result_text = os.str();
    ctx.Log(os.str());
    return true;
}
}

void RegisterSessionTools()
{
    const char * cat = "Experimental";
    auto id = []() { return ParamText("id","The id of the running model (from Experimental::SimulationStart)",""); };
    auto num = [](const char * n, const char * d, double def) { return ParamNumber(n,d,def); };
    fhgis::Add("ExperimentalSimulationStart","Start a multi-hazard model (experimental)",cat,
        "EXPERIMENTAL: sets up a multi-hazard model to run and change from a script, and returns its id. The processes, the rain and the wind as ExperimentalMultiHazard; then Experimental::SimulationRun, the interventions (SimulationRelease, SimulationBreach, SimulationBarrier, SimulationInflow, SimulationSetWind, SimulationSetRain, SimulationAddBoulder, SimulationAddLog, SimulationAddCar, SimulationAddStructure) and the results (SimulationField, SimulationBodyState, SimulationBodyPaths, SimulationImpacts, SimulationEvents), and SimulationStop.",
        {"experimental","multi-hazard","script","live","simulation"},
        {ParamData("dem","The elevation model","Map"),ParamText("processes","The processes: landslides, wind, trees, bodies","landslides,bodies"),
         num("rain","Rain (mm/h)",0.0),num("wind_speed","Wind speed at 10 m (m/s; 0: no wind)",0.0),num("wind_direction","Wind direction (degrees, where it comes from)",270.0),
         ParamChoice("material","The flow material",MaterialNames(),"landslide (saturated soil)"),
         ParamData("canopy","Canopy height (m; optional)","Map",true),ParamData("buildings","Heights of buildings (m; optional)","Map",true),
         ParamData("release","Material released at the start (m; optional)","Map",true),ParamData("soil_depth_map","Soil depth (m; optional: a map in place of the one depth)","Map",true),
         num("soil_depth","Soil depth on gentle slopes (m)",1.5),num("cohesion","Soil cohesion with roots (Pa)",6500.0),num("wetness","Soil wetness at the start (0 to 1)",0.5),
         num("infiltration","Infiltration capacity (mm/h)",20.0),StormParam()},
        {},
        [](ToolContext & ctx)
        {
            GeoMapf * dem = NeedMap(ctx,"dem","elevation model");
            if(dem == nullptr) return false;
            std::unique_ptr<Session> s(new Session());
            s->dem = CopyOf(dem);
            s->canopy = CopyOf(ctx.args.GetData<GeoMapf>("canopy"));
            s->buildings = CopyOf(ctx.args.GetData<GeoMapf>("buildings"));
            s->release = CopyOf(ctx.args.GetData<GeoMapf>("release"));
            std::string proc = ctx.args.GetText("processes","landslides,bodies");
            MHSettings S;
            S.landslides = Has(proc,"landslides"); S.trees = Has(proc,"trees") && s->canopy; S.bodies = Has(proc,"bodies");
            double ws = ctx.args.GetNumber("wind_speed",0.0);
            S.wind = Has(proc,"wind") || ws > 0.0;
            S.wind_speed = {ws}; S.wind_dir = {ctx.args.GetNumber("wind_direction",270.0)};
            S.SetRain(ctx.args.GetNumber("rain",0.0));
            S.material = ctx.args.GetText("material","landslide (saturated soil)");
            S.slope.soil_depth = ctx.args.GetNumber("soil_depth",1.5);
            S.slope.cohesion = ctx.args.GetNumber("cohesion",6500.0);
            S.slope.wetness0 = ctx.args.GetNumber("wetness",0.5);
            S.slope.ks = ctx.args.GetNumber("infiltration",20.0) / 3.6e6;
            if(!StormOf(ctx,S)) return false;
            S.duration = 1e12;
            S.gpu = FHWithFastGpu;
            if(!s->m.Setup(s->dem.get(),s->canopy.get(),s->buildings.get(),s->release.get(),S,ctx.args.GetData<GeoMapf>("soil_depth_map"))) { ctx.error = s->m.error; return false; }
            std::lock_guard<std::mutex> l(SessionsLock());
            static int next = 1;
            int key = next++;
            Sessions()[key] = std::move(s);
            ctx.result_text = std::to_string(key);
            return true;
        });
    fhgis::Add("ExperimentalSimulationRun","Run a multi-hazard model on (experimental)",cat,
        "EXPERIMENTAL: runs a model of Experimental::SimulationStart on to a time (s from its start), and returns the events since the last call (slopes that failed, trees that fell, wind updates, breaches).",
        {"experimental","multi-hazard","script","run"},
        {id(),num("until","Run to this time (s from the start)",60.0)},{},
        [](ToolContext & ctx)
        {
            Session * s = SessionOf(ctx);
            if(!s) return false;
            if(!s->m.Run(ctx.args.GetNumber("until",60.0),[&](double) { return !ctx.Cancelled(); })) { ctx.error = s->m.error; return false; }
            ctx.result_text = "t = " + std::to_string((int)(s->m.flow.time)) + " s\n" + EventsSince(*s);
            return true;
        });
    fhgis::Add("ExperimentalSimulationRelease","Release a slope in a running model (experimental)",cat,
        "EXPERIMENTAL: releases the ground within a radius of a point as a landslide of a depth, now (the bed is lowered by it). Returns the volume released (m3).",
        {"experimental","landslide","release","script"},
        {id(),num("x","x of the point (map units)",0.0),num("y","y of the point",0.0),num("radius","Radius (m)",20.0),num("depth","Depth of the released soil (m)",2.0),
         num("solid_fraction","Solid fraction of the released material",0.6)},{},
        [](ToolContext & ctx)
        {
            Session * s = SessionOf(ctx);
            if(!s) return false;
            double v = s->m.ReleaseNear(ctx.args.GetNumber("x",0.0),ctx.args.GetNumber("y",0.0),ctx.args.GetNumber("radius",20.0),ctx.args.GetNumber("depth",2.0),ctx.args.GetNumber("solid_fraction",0.6));
            ctx.result_text = std::to_string(v);
            return true;
        });
    fhgis::Add("ExperimentalSimulationBreach","Breach a dam or levee in a running model (experimental)",cat,
        "EXPERIMENTAL: lowers the bed along a line to a level (a breach of a dam, levee or dike), now. Returns the number of cells changed.",
        {"experimental","breach","dam","levee","script"},
        {id(),num("x1","x of the start of the line",0.0),num("y1","y of the start",0.0),num("x2","x of the end",0.0),num("y2","y of the end",0.0),
         num("width","Width of the breach (m)",10.0),num("bottom","Level of the bottom of the breach (m)",0.0)},{},
        [](ToolContext & ctx)
        {
            Session * s = SessionOf(ctx);
            if(!s) return false;
            ctx.result_text = std::to_string(s->m.Breach(ctx.args.GetNumber("x1",0.0),ctx.args.GetNumber("y1",0.0),ctx.args.GetNumber("x2",0.0),ctx.args.GetNumber("y2",0.0),
                                                         ctx.args.GetNumber("width",10.0),ctx.args.GetNumber("bottom",0.0)));
            return true;
        });
    fhgis::Add("ExperimentalSimulationBarrier","Add a barrier in a running model (experimental)",cat,
        "EXPERIMENTAL: raises the bed along a line by a height (a wall, sandbags, a temporary barrier), now. Returns the number of cells changed.",
        {"experimental","barrier","wall","sandbags","script"},
        {id(),num("x1","x of the start of the line",0.0),num("y1","y of the start",0.0),num("x2","x of the end",0.0),num("y2","y of the end",0.0),
         num("width","Width (m)",2.0),num("height","Height (m)",1.0)},{},
        [](ToolContext & ctx)
        {
            Session * s = SessionOf(ctx);
            if(!s) return false;
            ctx.result_text = std::to_string(s->m.Barrier(ctx.args.GetNumber("x1",0.0),ctx.args.GetNumber("y1",0.0),ctx.args.GetNumber("x2",0.0),ctx.args.GetNumber("y2",0.0),
                                                          ctx.args.GetNumber("width",2.0),ctx.args.GetNumber("height",1.0)));
            return true;
        });
    fhgis::Add("ExperimentalSimulationInflow","Add an inflow to a running model (experimental)",cat,
        "EXPERIMENTAL: water or debris flowing in at a point from now on, for a duration.",
        {"experimental","inflow","hydrograph","script"},
        {id(),num("x","x of the point",0.0),num("y","y of the point",0.0),num("discharge","Discharge (m3/s)",10.0),num("duration","Duration (s)",600.0),
         num("solid_fraction","Solid fraction (0: water)",0.0)},{},
        [](ToolContext & ctx)
        {
            Session * s = SessionOf(ctx);
            if(!s) return false;
            if(!s->m.Inflow(ctx.args.GetNumber("x",0.0),ctx.args.GetNumber("y",0.0),ctx.args.GetNumber("discharge",10.0),ctx.args.GetNumber("duration",600.0),ctx.args.GetNumber("solid_fraction",0.0)))
            { ctx.error = "The point is outside the model"; return false; }
            ctx.result_text = "ok";
            return true;
        });
    fhgis::Add("ExperimentalSimulationSetWind","Change the wind of a running model (experimental)",cat,
        "EXPERIMENTAL: the wind from now on (the wind field is updated at once).",
        {"experimental","wind","script"},{id(),num("speed","Wind speed at 10 m (m/s)",20.0),num("direction","Direction (degrees, where it comes from)",270.0)},{},
        [](ToolContext & ctx)
        {
            Session * s = SessionOf(ctx);
            if(!s) return false;
            s->m.SetWind(ctx.args.GetNumber("speed",20.0),ctx.args.GetNumber("direction",270.0));
            ctx.result_text = "ok";
            return true;
        });
    fhgis::Add("ExperimentalSimulationSetRain","Change the rain of a running model (experimental)",cat,
        "EXPERIMENTAL: the rain from now on, for a duration (negative: to the end).",
        {"experimental","rain","script"},{id(),num("rain","Rain (mm/h)",50.0),num("duration","Duration (s; negative: to the end)",-1.0)},{},
        [](ToolContext & ctx)
        {
            Session * s = SessionOf(ctx);
            if(!s) return false;
            s->m.SetRain(ctx.args.GetNumber("rain",50.0),ctx.args.GetNumber("duration",-1.0));
            ctx.result_text = "ok";
            return true;
        });
    auto body_tool = [&](const char * tid, const char * name, const char * what, std::vector<ToolParam> extra, std::function<int(Session &, ToolContext &, double, double)> add)
    {
        std::vector<ToolParam> ps = {id(),ParamNumber("x","x of the place",0.0),ParamNumber("y","y of the place",0.0)};
        for(const ToolParam & p : extra) ps.push_back(p);
        fhgis::Add(tid,name,cat,std::string("EXPERIMENTAL: adds ") + what + " to a running model with bodies (processes with bodies), and returns its id.",
            {"experimental","rigid body","Jolt","script"},ps,{},
            [add](ToolContext & ctx)
            {
                Session * s = SessionOf(ctx);
                if(!s) return false;
                if(!s->m.S.bodies) { ctx.error = "The model has no bodies (start it with the process bodies)"; return false; }
                int b = add(*s,ctx,ctx.args.GetNumber("x",0.0),ctx.args.GetNumber("y",0.0));
                if(b < 0) { ctx.error = "The body could not be added"; return false; }
                ctx.result_text = std::to_string(b);
                return true;
            });
    };
    body_tool("ExperimentalSimulationAddBoulder","Add a boulder (experimental)","a boulder",{ParamNumber("diameter","Diameter (m)",1.0),ParamNumber("density","Density (kg/m3)",2650.0)},
              [](Session & s, ToolContext & ctx, double X, double Y) { double x, z; s.m.FromMap(X,Y,x,z); return s.m.bodies.AddBoulder(x,z,ctx.args.GetNumber("diameter",1.0),ctx.args.GetNumber("density",2650.0)); });
    body_tool("ExperimentalSimulationAddLog","Add a log (experimental)","a log",{ParamNumber("length","Length (m)",8.0),ParamNumber("diameter","Diameter (m)",0.4),ParamNumber("direction","Direction of its axis (degrees from north)",0.0)},
              [](Session & s, ToolContext & ctx, double X, double Y) { return s.m.AddLog(X,Y,ctx.args.GetNumber("length",8.0),ctx.args.GetNumber("diameter",0.4),ctx.args.GetNumber("direction",0.0)); });
    body_tool("ExperimentalSimulationAddCar","Add a car (experimental)","a car",{ParamNumber("direction","Direction it faces (degrees from north)",0.0)},
              [](Session & s, ToolContext & ctx, double X, double Y) { return s.m.AddCar(X,Y,ctx.args.GetNumber("direction",0.0)); });
    fhgis::Add("ExperimentalSimulationAddStructure","Add a structure to a running model (experimental)",cat,
        "EXPERIMENTAL: adds a box of a structure (a bridge pier or deck, a wall) to a running model: it blocks the flow between its base and top and stands in the way of the bodies; its forces are in SimulationImpacts. Boxes with the same name are one structure. Returns its id.",
        {"experimental","structure","bridge","pier","script"},
        {id(),ParamText("name","Name of the structure","bridge"),num("x","x of the centre",0.0),num("y","y of the centre",0.0),num("length","Length along its axis (m)",4.0),
         num("width","Width (m)",1.0),num("direction","Direction of its axis (degrees from north)",0.0),num("base","Height of its base (m)",0.0),num("top","Height of its top (m)",10.0)},{},
        [](ToolContext & ctx)
        {
            Session * s = SessionOf(ctx);
            if(!s) return false;
            Bodies::Box b{ctx.args.GetNumber("x",0.0),ctx.args.GetNumber("y",0.0),0.5 * ctx.args.GetNumber("length",4.0),0.5 * ctx.args.GetNumber("width",1.0),
                          ctx.args.GetNumber("base",0.0),ctx.args.GetNumber("top",10.0),ctx.args.GetNumber("direction",0.0)};
            ctx.result_text = std::to_string(s->m.AddStructure(ctx.args.GetText("name","bridge"),{b}));
            return true;
        });
    fhgis::Add("ExperimentalSimulationField","A live field of a running model (experimental)",cat,
        "EXPERIMENTAL: a map of the state of a running model now: depth, velocity, solids (fraction), bed, bed_change, fos (factor of safety), wetness, wind_speed, gust, trees_fallen, blocked, released, max_depth, max_velocity or solids_at_peak (the solid fraction at the moment of the peak depth).",
        {"experimental","field","map","script"},
        {id(),ParamChoice("name","The field",{"depth","velocity","solids","bed","bed_change","fos","wetness","wind_speed","gust","trees_fallen","blocked","released","max_depth","max_velocity","solids_at_peak"},"depth")},
        {ToolOutput("field","Map","The field")},
        [](ToolContext & ctx)
        {
            Session * s = SessionOf(ctx);
            if(!s) return false;
            std::string name = ctx.args.GetText("name","depth");
            std::vector<double> v = s->m.Field(name);
            if(v.empty()) { ctx.error = "Unknown field: " + name; return false; }
            bool wet = name == "depth" || name == "velocity" || name == "solids";
            ctx.Output(mp::MPFieldMap(s->m.flow,s->dem.get(),v,wet,&s->m.flow.h).release(),name,"The " + name + " of the running model at " + std::to_string((int)(s->m.flow.time)) + " s","ExperimentalSimulationField");
            return true;
        });
    fhgis::Add("ExperimentalSimulationBodyState","The state of a body of a running model (experimental)",cat,
        "EXPERIMENTAL: the position (map coordinates and height), velocity, mass and largest force of a body: x y z vx vy vz mass peak_force awake in_flow.",
        {"experimental","rigid body","script"},{id(),ParamInteger("body","The id of the body",0)},{},
        [](ToolContext & ctx)
        {
            Session * s = SessionOf(ctx);
            if(!s) return false;
            BodyState b = s->m.bodies.State((int)(ctx.args.GetNumber("body",0.0)));
            if(b.id < 0) { ctx.error = "No such body"; return false; }
            double X, Y;
            s->m.ToMap(b.x,b.z,X,Y);
            std::ostringstream os;
            os.precision(10);
            os << X << " " << Y << " " << b.y << " " << b.vx << " " << -b.vz << " " << b.vy << " " << b.mass << " " << b.peak_force << " " << (b.awake? 1 : 0) << " " << (b.in_flow? 1 : 0);
            ctx.result_text = os.str();
            return true;
        });
    fhgis::Add("ExperimentalSimulationBodyPaths","Write the paths of the bodies of a running model (experimental)",cat,
        "EXPERIMENTAL: writes the paths of all bodies of a running model as GeoJSON lines (kind, mass and largest force as attributes).",
        {"experimental","rigid body","paths","script"},{id(),ParamText("file","The GeoJSON file to write","body_paths.geojson")},{},
        [](ToolContext & ctx)
        {
            Session * s = SessionOf(ctx);
            if(!s) return false;
            std::string err, f = fhgisapi::ScriptPath(ctx.args.GetText("file","body_paths.geojson"));
            if(!WritePaths(s->m,f,err)) { ctx.error = err; return false; }
            ctx.result_text = f;
            return true;
        });
    fhgis::Add("ExperimentalSimulationImpacts","The forces on the structures of a running model (experimental)",cat,
        "EXPERIMENTAL: per structure (buildings and added structures): the largest force of the flow, the largest impact of the bodies, their impulse, the bodies against it now and their volume (a jam), and the largest blocked share of its cells. One line per structure: name; peak flow force (N); flow force now (N); peak impact (N); impulse (N s); bodies; jam volume (m3); blocked.",
        {"experimental","impact","force","jam","bridge","script"},{id()},{},
        [](ToolContext & ctx)
        {
            Session * s = SessionOf(ctx);
            if(!s) return false;
            std::ostringstream os;
            for(const MultiHazard::Report & r : s->m.Structures())
                os << r.name << "; " << r.peak_flow_force << "; " << r.flow_force << "; " << r.peak_impact << "; " << r.impulse << "; " << r.touching << "; " << r.jam_volume << "; " << r.max_blocked << "\n";
            ctx.result_text = os.str();
            return true;
        });
    fhgis::Add("ExperimentalSimulationEvents","The events of a running model (experimental)",cat,
        "EXPERIMENTAL: all events of a running model so far (slopes that failed, trees that fell, wind updates, breaches, barriers), one per line with its time and place.",
        {"experimental","events","script"},{id()},{},
        [](ToolContext & ctx)
        {
            Session * s = SessionOf(ctx);
            if(!s) return false;
            size_t keep = s->events_seen;
            s->events_seen = 0;
            ctx.result_text = EventsSince(*s);
            s->events_seen = std::max(keep,s->events_seen);
            return true;
        });
    fhgis::Add("ExperimentalSimulationStop","Stop a running model (experimental)",cat,
        "EXPERIMENTAL: ends a model of Experimental::SimulationStart and frees it.",
        {"experimental","script"},{id()},{},
        [](ToolContext & ctx)
        {
            std::string id = ctx.args.GetText("id","");
            std::lock_guard<std::mutex> l(SessionsLock());
            if(Sessions().erase(std::atoi(id.c_str())) == 0) { ctx.error = "No running experimental model with the id '" + id + "'"; return false; }
            ctx.result_text = "ok";
            return true;
        });
}

void RegisterGustTools()
{
    std::vector<ToolParam> ps = {ParamData("dem","The elevation model","Map"),ParamNumber("speed","Wind speed at 10 m (m/s)",20.0,1.0,100.0,"m/s"),
                                 ParamNumber("direction","Wind direction (degrees, where it comes from)",270.0,0.0,360.0,"degrees")};
    auto grp = [](ToolParam p, const char * g, bool adv = true) { p.group = g; p.advanced = adv; return p; };
    ps.push_back(grp(ParamData("buildings","Heights of buildings above the terrain (m; optional)","Map",true),"Custom data",false));
    ps.push_back(grp(ParamNumber("x","x of the centre of the box (0 with y 0: the centre of the map)",0.0),"Box",false));
    ps.push_back(grp(ParamNumber("y","y of the centre of the box",0.0),"Box",false));
    ps.push_back(grp(ParamNumber("length","Length of the box along the wind (m)",1000.0,50.0,1e5,"m"),"Box",false));
    ps.push_back(grp(ParamNumber("width","Width of the box across the wind (m)",600.0,50.0,1e5,"m"),"Box",false));
    ps.push_back(grp(ParamNumber("resolution","Cell size of the box (m)",10.0,0.5,100.0,"m"),"Box"));
    ps.push_back(grp(ParamNumber("spinup","Simulated time before the statistics (s)",120.0,0.0,1e5,"s"),"Solver"));
    ps.push_back(grp(ParamNumber("sample","Simulated time of the statistics (s)",300.0,10.0,1e6,"s"),"Solver"));
    ps.push_back(grp(ParamNumber("z0","Roughness length of the ground (m)",0.05,1e-4,5.0,"m"),"Solver"));
    ps.push_back(grp(ParamBool("rans","The inflow from the RANS wind field (else the log law)",true),"Solver"));
    ps.push_back(grp(ParamChoice("gpu","The RANS field on the GPU (auto: when there is a hardware GPU)",{"auto","on","off"},"auto"),"Solver"));
    fhgis::Add("ExperimentalWindGusts","Wind gusts, LES (experimental)","Experimental",
        "EXPERIMENTAL: the gusts of a wind in a box over the terrain and buildings, with a lattice Boltzmann large-eddy simulation driven by the RANS wind field (the gust mode of FastWind). The turbulence of the incoming wind and the eddies of ridges and buildings make the gusts. Outputs at 10 m: the mean speed, the gust (the largest 3 s mean), the gust factor and the turbulence intensity, inside the box. The box is aligned with the wind; its cells are metres to tens of metres, so the turbulence it resolves is that of the larger eddies (the gust factors are lower than over real open ground: about 1.3 against 1.4 to 1.5).",
        {"experimental","wind","gust","LES","lattice Boltzmann","turbulence","buildings"},
        ps,{ToolOutput("gust","Map","Gust (m/s, the largest 3 s mean) at 10 m"),ToolOutput("gust_mean","Map","Mean wind speed at 10 m (m/s)"),
            ToolOutput("gust_factor","Map","Gust factor"),ToolOutput("gust_turbulence","Map","Turbulence intensity")},
        [](ToolContext & ctx)
        {
            GustMapInputs in;
            in.dem = NeedMap(ctx,"dem","elevation model");
            if(!in.dem) return false;
            in.buildings = ctx.args.GetData<GeoMapf>("buildings");
            in.speed = ctx.args.GetNumber("speed",20.0); in.direction = ctx.args.GetNumber("direction",270.0);
            in.cx = ctx.args.GetNumber("x",0.0); in.cy = ctx.args.GetNumber("y",0.0);
            in.length = ctx.args.GetNumber("length",1000.0); in.width = ctx.args.GetNumber("width",600.0);
            in.lbm.dl = ctx.args.GetNumber("resolution",10.0);
            in.lbm.spinup = ctx.args.GetNumber("spinup",120.0); in.lbm.sample = ctx.args.GetNumber("sample",300.0);
            in.lbm.z0 = ctx.args.GetNumber("z0",0.05);
            in.rans = ctx.args.GetBool("rans",true);
            if(ctx.args.GetText("gpu","auto") != "off") in.gpu = ctx.args.GetText("gpu","auto") == "on"? FHWithGpu : FHWithFastGpu;
            GustMapResults r = RunGustsOnMaps(in,[&](double f) { ctx.Progress(f,"Simulating the gusts"); return !ctx.Cancelled(); });
            if(!r.error.empty()) { ctx.error = r.error; return false; }
            ctx.Log(r.log);
            ctx.Output(r.gust.release(),"gust","Gust at 10 m (m/s)","ExperimentalWindGusts");
            ctx.Output(r.mean.release(),"gust_mean","Mean wind speed at 10 m (m/s)","ExperimentalWindGusts");
            ctx.Output(r.factor.release(),"gust_factor","Gust factor at 10 m","ExperimentalWindGusts");
            ctx.Output(r.intensity.release(),"gust_turbulence","Turbulence intensity at 10 m","ExperimentalWindGusts");
            ctx.result_text = r.log;
            return true;
        });
}

void FHRegisterExperimentalTools()
{
    RegisterSessionTools();
    RegisterGustTools();
    std::vector<ToolParam> ps = {ParamData("dem","The elevation model","Map"),
                                 ParamText("processes","The processes, a list of: landslides, wind, trees, bodies (the flow of water and material always runs)","landslides,wind,trees,bodies"),
                                 ShownIf(ParamNumber("duration","Simulated time (s)",3600.0,1.0,1e7,"s"),"storm="),
                                 ShownIf(ParamNumber("rain","Rain (mm/h)",50.0,0.0,1000.0,"mm/h"),"storm="),
                                 ShownIf(ParamNumber("wind_speed","Wind speed at 10 m (m/s)",25.0,0.0,100.0,"m/s"),"storm="),
                                 ShownIf(ParamNumber("wind_direction","Wind direction (degrees, where it comes from)",270.0,0.0,360.0,"degrees"),"storm="),
                                 StormParam()};
    for(ToolParam & p : ps) if(p.type != ParamType::Data) p.group = "Main";
    auto grp = [](ToolParam p, const char * g, bool adv = true) { p.group = g; p.advanced = adv; return p; };
    ps.push_back(grp(ParamData("canopy","Canopy height (m): trees where it is 3 m or more (optional)","Map",true),"Custom data",false));
    ps.push_back(grp(ParamData("buildings","Heights of buildings above the terrain (m; optional): walls of the flow, static bodies","Map",true),"Custom data",false));
    ps.push_back(grp(ParamData("release","Depth of material released at the start (m; optional)","Map",true),"Custom data",false));
    ps.push_back(grp(ParamData("soil_depth_map","Soil depth (m; optional: a map in place of the soil depth below, for example of the tool SoilDepth)","Map",true),"Custom data",false));
    ps.push_back(grp(ShownIf(ParamNumber("rain_duration","Rain duration (s; negative: the whole run)",-1.0,-1.0,1e7,"s"),"storm="),"Climate"));
    ps.push_back(grp(ParamNumber("wind_every","Wind field updated every (s)",600.0,60.0,1e6,"s"),"Climate"));
    ps.push_back(grp(ParamChoice("material","The flow material (its friction, grains and pore pressure)",MaterialNames(),"landslide (saturated soil)"),"Material"));
    ps.push_back(grp(ParamNumber("solid_fraction","Solid fraction of the soil that fails: less is more water in it (-1: of the material)",-1.0,-1.0,0.65),"Material"));
    ps.push_back(grp(ParamNumber("pore_pressure","Pore pressure of the soil that fails relative to hydrostatic: above 1 it is liquefied and runs far (-1: of the material)",-1.0,-1.0,3.0),"Material"));
    ps.push_back(grp(ParamNumber("manning","Manning's n of the bed; steep streams with boulders have 0.08 or more (-1: of the material)",-1.0,-1.0,1.0),"Material"));
    ps.push_back(grp(ParamNumber("soil_depth","Soil depth (m; thinner on slopes over 40 degrees)",1.5,0.1,20.0,"m"),"Material"));
    ps.push_back(grp(ParamNumber("cohesion","Soil cohesion with roots (Pa)",6500.0,0.0,1e6,"Pa"),"Material"));
    ps.push_back(grp(ParamNumber("friction_angle","Soil friction angle (degrees)",33.0,5.0,60.0,"degrees"),"Material"));
    ps.push_back(grp(ParamNumber("wetness","Soil wetness at the start (0 dry to 1 saturated)",0.5,0.0,1.0),"Material"));
    ps.push_back(grp(ParamNumber("infiltration","Infiltration capacity (mm/h)",20.0,0.0,1000.0,"mm/h"),"Material"));
    ps.push_back(grp(ParamNumber("slope_every","Slopes checked every (s)",120.0,5.0,1e6,"s"),"Solver"));
    ps.push_back(grp(ParamInteger("wind_coarsen","Cells of the elevation per column of the wind solver",2,1,32),"Solver"));
    ps.push_back(grp(ParamChoice("gpu","The wind on the GPU (auto: when there is a hardware GPU)",{"auto","on","off"},"auto"),"Solver"));
    ps.push_back(grp(ParamInteger("boulders_per_release","Boulders from every slope failure",3,0,1000),"Bodies"));
    ps.push_back(grp(ParamNumber("boulder_size","Boulder diameter (m)",1.0,0.1,20.0,"m"),"Bodies"));
    ps.push_back(grp(ParamText("paths","File for the paths of the bodies (GeoJSON; empty: none)",""),"Outputs"));
    ps.push_back(grp(ParamInteger("frames","Frames for the time slider",31,0,1000),"Outputs"));
    ps.push_back(grp(ParamText("folder","Folder of the frames (history.json for the time slider)","multi_hazard"),"Outputs"));
    fhgis::Add("ExperimentalMultiHazard","Multi-hazard (experimental)","Experimental",
        "EXPERIMENTAL: the live multi-hazard model, every process on one grid with its own clock. Rain infiltrates into the soil and runs off as the flow; slopes whose soil becomes too wet fail and run out as debris flows (the dynamic multiphase model); the wind field (RANS) is updated every 10 minutes and its stress drives the water; trees fall in the gusts on exposed ridges and in strong flows, and those that fall into water become logs; boulders from the failures, logs and cars move with Jolt Physics, carried by the flow and taking momentum from it. The names, parameters and results may change.",
        {"experimental","multi-hazard","landslide","debris flow","wind","windthrow","trees","boulders","rigid bodies","Jolt","rain"},
        ps,{ToolOutput("max_depth","Map","Peak depth of the flow (m)"),ToolOutput("max_velocity","Map","Peak velocity (m/s)"),ToolOutput("solids_at_peak","Map","Solid fraction at the moment of the peak depth (0 to 1)"),ToolOutput("deposit","Map","Depth at the end (m)")},
        RunMultiHazard);
}
