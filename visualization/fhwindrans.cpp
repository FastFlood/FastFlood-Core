// the steady RANS wind tool (model/fastwind/rans): the wind over terrain and around buildings with k-epsilon turbulence,
// the dynamic mode of FastWind next to its fast solver
#include "fhwindrans.h"
#include "fhgisutil.h"
#include "../model/fastwind/rans/fwransmaps.h"
#include "fhkernel.h"
#include "../common/registry/toolregistry.h"
#include <sstream>

namespace
{
using namespace fhgis;

// the heights of a list "10,50" (m above the ground)
std::vector<double> Heights(const std::string & s)
{
    std::vector<double> v;
    std::string cur;
    for(char ch : s + ",")
    {
        if(ch == ',' || ch == ';' || ch == ' ') { if(!cur.empty()) { double x = std::atof(cur.c_str()); if(x > 0.0) v.push_back(x); cur.clear(); } }
        else cur += ch;
    }
    return v;
}

std::string HeightName(double h)
{
    std::ostringstream os;
    os << h;
    return os.str() + "m";
}

bool RunRans(ToolContext & ctx)
{
    GeoMapf * dem = NeedMap(ctx,"dem","elevation model");
    if(dem == nullptr) return false;
    fwrans::RansParams P;
    P.speed = ctx.args.GetNumber("speed",10.0);
    P.direction = ctx.args.GetNumber("direction",270.0);
    P.ref_height = ctx.args.GetNumber("ref_height",10.0);
    P.z0 = ctx.args.GetNumber("z0",0.03);
    P.top = ctx.args.GetNumber("top",200.0);
    P.dz0 = ctx.args.GetNumber("dz0",0.0);
    P.max_iterations = (int)(ctx.args.GetNumber("iterations",4000));
    P.cfl = ctx.args.GetNumber("cfl",0.5);
    fwrans::RansOnMaps run;
    std::string gpu = ctx.args.GetText("gpu","auto");
    if(gpu != "off") run.gpu = gpu == "on"? FHWithGpu : FHWithFastGpu;
    run.gpu_required = gpu == "on";
    bool ok = run.Run(dem,ctx.args.GetData<GeoMapf>("buildings"),ctx.args.GetData<GeoMapf>("roughness"),P,(int)(ctx.args.GetNumber("coarsen",1.0)),
                      [&](double f) { ctx.Progress(f,"Solving the wind"); return !ctx.Cancelled(); },[&](const std::string & l) { ctx.Log(l); });
    if(!ok) { ctx.error = run.error; return false; }
    if(ctx.Cancelled()) { ctx.error = "Cancelled"; return false; }
    std::ostringstream os;
    os.precision(3);
    os << "On the " << run.device << ": " << (run.converged? "converged" : "not fully converged") << " after " << run.s.iterations << " iterations (residual " << run.s.residual << ", divergence " << run.s.MaxDivergence() << ")";
    ctx.Log(os.str());
    std::vector<double> hs = Heights(ctx.args.GetText("heights","10"));
    if(hs.empty()) hs.push_back(10.0);
    for(double h : hs)
    {
        fwrans::RansOnMaps::Level L = run.At(h);
        std::string n = HeightName(h);
        ctx.Output(L.speed.release(),"speed_" + n,"Wind speed (m/s) at " + n,"SimulateWindRANS");
        ctx.Output(L.direction.release(),"direction_" + n,"Wind direction (degrees, where it comes from) at " + n,"SimulateWindRANS");
        ctx.Output(L.gust.release(),"gust_" + n,"Gust (m/s, the mean plus three standard deviations of the turbulence) at " + n,"SimulateWindRANS");
        ctx.Output(L.turbulence.release(),"turbulence_" + n,"Turbulence intensity at " + n,"SimulateWindRANS");
        ctx.Output(L.east.release(),"u_" + n,"Wind towards the east (m/s) at " + n,"SimulateWindRANS");
        ctx.Output(L.north.release(),"v_" + n,"Wind towards the north (m/s) at " + n,"SimulateWindRANS");
        ctx.Output(L.up.release(),"w_" + n,"Vertical wind (m/s) at " + n,"SimulateWindRANS");
    }
    ctx.result_text = os.str();
    return true;
}
}

void FHRegisterWindRansTools()
{
    std::vector<ToolParam> ps = {ParamData("dem","The elevation model","Map"),ParamData("buildings","Heights of buildings above the terrain, m (optional)","Map",true),
                                 ParamData("roughness","Roughness length z0 of the ground, m (optional; else z0)","Map",true),
                                 ParamNumber("speed","Wind speed at the reference height, m/s",10.0,0.5,100.0,"m/s"),
                                 ParamNumber("direction","Wind direction, degrees: where it comes from (270 = from the west)",270.0,0.0,360.0,"degrees"),
                                 ParamText("heights","Heights above the ground of the output maps, m (a list: 10,50)","10")};
    auto grp = [](ToolParam p, const char * g, bool adv) { p.group = g; p.advanced = adv; return p; };
    ps.push_back(grp(ParamNumber("ref_height","Height of the wind speed, m",10.0,1.0,500.0,"m"),"Inflow",true));
    ps.push_back(grp(ParamNumber("z0","Roughness length of the inflow (and the ground without a map), m",0.03,1e-4,5.0,"m"),"Inflow",false));
    ps.push_back(grp(ParamInteger("coarsen","Cells of the elevation per column of the solver (2: twice as coarse, 4 times fewer columns)",1,1,64),"Grid",false));
    ps.push_back(grp(ParamNumber("top","Height of the top above the highest ground, m",200.0,20.0,5000.0,"m"),"Grid",true));
    ps.push_back(grp(ParamNumber("dz0","Thickness of the lowest layer, m (0: a tenth of the column width, 1 to 10 m)",0.0,0.0,50.0,"m"),"Grid",true));
    ps.push_back(grp(ParamInteger("iterations","Largest number of iterations",4000,50,100000),"Solver",true));
    ps.push_back(grp(ParamChoice("gpu","Solve on the GPU (auto: when there is a hardware GPU, else the CPU; on: any GPU, an error without one)",{"auto","on","off"},"auto"),"Solver",true));
    ps.push_back(grp(ParamNumber("cfl","Courant number of the pseudo-time steps",0.5,0.05,0.9),"Solver",true));
    fhgis::Add("SimulateWindRANS","Wind field (RANS)","Hazard/Wind",
        "The steady wind over the terrain and around buildings from the Reynolds-averaged equations of the flow with the k-epsilon model of turbulence: the dynamic mode of FastWind, for detailed wind fields of a direction and speed. The grid follows the terrain (the first layer is the same height above the ground everywhere), buildings are blocked cells, the ground has the log law of its roughness, and the neutral surface layer flows in. Outputs, at each height: the speed, the direction, gusts (the mean plus three standard deviations of the turbulence), the turbulence intensity and the components.",
        {"wind","RANS","CFD","k-epsilon","turbulence","speed-up","gust","buildings","terrain","FastWind"},
        ps,{ToolOutput("speed_10m","Map","Wind speed (m/s) at 10 m"),ToolOutput("direction_10m","Map","Wind direction at 10 m"),ToolOutput("gust_10m","Map","Gust (m/s) at 10 m"),
            ToolOutput("turbulence_10m","Map","Turbulence intensity at 10 m")},
        RunRans);
}
