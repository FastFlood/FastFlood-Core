// The registration of the tools of fhwindtools.h: compiled once here, not again in every file that includes the header.
#include "../algorithms/rasteralgorithms/derivatives.h"
#include "../algorithms/rasteralgorithms/distancefield.h"
#include "../common/registry/toolregistry.h"
#include "../common/registry/clitools.h"
#include "fhdatasources.h"
#include "fhwindtools.h"
#include "fhgisutil.h"
#include "fhstreamlines.h"

// streamlines of any field of two maps (the wind of a layer of FastWind, the flow velocity of FastFlood, currents, ...)
static void FHRegisterStreamlineTool()
{
    fhgis::Add("Streamlines","Streamlines of a vector field","Raster/Analysis",
        "Lines that follow a vector field given as two maps on one grid (x: the component towards the east, y: towards the north; for example the wind velocity of a layer of FastWind, or the peak flow velocity x and y of FastFlood), as the paths of particles that move with it. The lines start every spacing cells and are traced both ways in steps of step cells, until the field is weaker than min_speed, leaves the grid, or comes closer to another line than half the spacing, so the lines are spread evenly; lines shorter than min_length cells are left out. Every line has its mean and highest speed and its length (m) as attributes, to color it. Scripts: Streamlines(vx, vy, ...); in the 3D view of fields (Field3DShowVectors, the wind result of FastWind) the same lines are traced in three dimensions.",
        {"streamlines","flow lines","vector field","wind","velocity","currents","flow","arrows","trajectories","particles"},
        {ParamData("vx","The component towards the east (x)","Map"),ParamData("vy","The component towards the north (y)","Map"),
         ParamNumber("spacing","Distance between the lines (cells)",8.0,1.0,1000.0),ParamNumber("step","Step along a line (cells)",0.4,0.05,5.0),
         ParamNumber("min_speed","Stop where the field is weaker than this",0.01,0.0,1e9),ParamNumber("min_length","Leave out lines shorter than this (cells)",3.0,0.0,1e6),
         ParamInteger("max_lines","At most this many lines",20000,1,1000000)},
        {ToolOutput("lines","Shapes","The streamlines, with speed_mean, speed_max and length (m)")},
        [](ToolContext & ctx)
        {
            GeoMapf * vx = fhgis::NeedMap(ctx,"vx","x component");
            GeoMapf * vy = vx? fhgis::NeedMap(ctx,"vy","y component") : nullptr;
            if(vx == nullptr || vy == nullptr) return false;
            if(!fhgis::SameGrid(vx,vy)) { ctx.error = "The x and y components need the same grid"; return false; }
            FHStreamOptions o;
            o.spacing = ctx.args.GetNumber("spacing",8.0);
            o.step = ctx.args.GetNumber("step",0.4);
            o.min_speed = ctx.args.GetNumber("min_speed",0.01);
            o.min_length = ctx.args.GetNumber("min_length",3.0);
            o.max_lines = (int)(ctx.args.GetNumber("max_lines",20000));
            std::vector<FHStreamline> lines = FHStreamlines2D(vx,vy,o);
            ShapeLayer * l = nullptr;
            ShapeFile * s = fhgis::NewLayer(vx->projectionstring(),{"speed_mean","speed_max","length"},l);
            // meters of the coordinates: geographic at the latitude of the middle
            double mx = 1.0, my = 1.0;
            if(std::fabs(vx->cellSizeX()) < 0.05 && std::fabs(vx->west()) <= 360.0 && std::fabs(vx->north()) <= 90.0)
            {
                double lat = vx->north() + vx->cellSizeY() * vx->nrRows() * 0.5;
                mx = 111320.0 * std::cos(lat * M_PI / 180.0);
                my = 110540.0;
            }
            for(const FHStreamline & sl : lines)
            {
                fhgis::Path p;
                double sum = 0.0, mxs = 0.0, len = 0.0;
                for(size_t i = 0; i < sl.x.size(); i++)
                {
                    p.push_back({sl.x[i],sl.y[i]});
                    sum += sl.speed[i];
                    mxs = std::max(mxs,(double)(sl.speed[i]));
                    if(i > 0) len += std::hypot((sl.x[i] - sl.x[i - 1]) * mx,(sl.y[i] - sl.y[i - 1]) * my);
                }
                int f = fhgis::AddLine(l,p);
                if(f < 0) continue;
                l->SetFeatureAttribute(f,"speed_mean",sum / std::max<size_t>(1,sl.x.size()));
                l->SetFeatureAttribute(f,"speed_max",mxs);
                l->SetFeatureAttribute(f,"length",len);
            }
            ctx.result_text = std::to_string(lines.size()) + " streamlines";
            ctx.Log(ctx.result_text);
            ctx.Output(s,"lines","Streamlines","Streamlines");
            return true;
        });
}

void FHRegisterWindTools()
{
    FHRegisterStreamlineTool();
    if(GetToolRegistry().Find("WindField") != nullptr) return;
    ToolInfo t;
    t.id = "WindField";
    t.name = "Wind field (3D)";
    t.category = "Hazard models/Wind";
    t.description = "The wind model of FastWind with all inputs given: the elevation, the building heights and the roughness as maps, the wind at the boundaries as maps (vx, vy) or a speed and an angle, the heights of the layers and their cell sizes. Gives the whole 3D wind field: per layer the velocity (u east, v north, w up; m/s), the gust speed and the pressure (outputs u_<height>m, v_..., w_..., gust_..., pressure_...), the higher layers on coarser grids (the cell sizes of the layers).";
    t.keywords = {"wind","wind field","3d","fastwind","cfd","diagnostic wind model","buildings","urban wind","gust","velocity"};
    t.origin = "C++";
    t.params.push_back(ParamData("dem","The elevation (m); the other maps on its grid","Map"));
    t.params.push_back(ParamData("buildings","The building heights above the ground (m; none: no buildings)","Map",true));
    t.params.push_back(ParamData("roughness","The roughness (Manning n, as the hazard model; none: the value of roughness_value)","Map",true));
    t.params.push_back(ParamNumber("roughness_value","The roughness where there is no roughness map (Manning n)",0.03,0.0,1.0));
    ToolParam vx = ParamData("vx","The wind at the reference height towards the east (m/s, a map; none: from speed and angle)","Map",true);
    vx.group = "Wind";
    t.params.push_back(vx);
    ToolParam vy = ParamData("vy","The wind at the reference height towards the north (m/s, a map)","Map",true);
    vy.group = "Wind";
    t.params.push_back(vy);
    ToolParam sp = ParamNumber("speed","Without vx and vy: the wind speed at the reference height (m/s)",20.0,0.0,200.0,"m/s");
    sp.group = "Wind";
    t.params.push_back(sp);
    ToolParam an = ParamNumber("angle","Without vx and vy: the angle of the wind (degrees, as the command line: 0 the wind along +y, positive turns it counterclockwise)",0.0,-360.0,360.0,"degrees");
    an.group = "Wind";
    t.params.push_back(an);
    ToolParam rh = ParamNumber("reference_height","The height of the given wind above the ground (m)",2.0,0.1,1000.0,"m");
    rh.group = "Wind";
    t.params.push_back(rh);
    ToolParam lz = ParamText("layers","The heights of the layers above the ground (m)","2,6,12,20,50,100,200,500");
    lz.group = "Layers";
    t.params.push_back(lz);
    ToolParam ls = ParamText("layer_scales","The cell size of every layer in cells of the elevation (the first 1; each the same or 3 times the one before)","1,1,1,3,3,9,27,81");
    ls.group = "Layers";
    t.params.push_back(ls);
    auto adv = [&t](ToolParam p){ p.group = "Model"; p.advanced = true; t.params.push_back(p); };
    adv(ParamInteger("flow_iterations","Iterations of the potential flow",250,1,10000));
    adv(ParamInteger("multigrid_levels","Grid levels of the multigrid solver (1: off)",3,1,8));
    adv(ParamInteger("shadow_iterations","Iterations of the sweeps of the shadows of terrain and buildings",6,0,100));
    adv(ParamInteger("turbulence_iterations","Iterations of the spreading of the turbulence",3,0,100));
    adv(ParamNumber("deficit","Velocity deficit behind obstacles (shadowing)",0.4,0.0,2.0));
    adv(ParamNumber("deficit_angle","Strength of the critical shadowing angle",1.0,0.0,5.0));
    adv(ParamNumber("wake_diffusion","Wake expansion rate",0.25,0.0,2.0));
    adv(ParamNumber("vertical_weight","Weight of the vertical against the horizontal adjustment (alpha squared)",0.1,0.0001,1000.0));
    adv(ParamInteger("momentum_iterations","Iterations of the simplified momentum relaxation after the flow: the return flow at cliffs and behind steep slopes (0: off, faster)",FW_MOMENTUM_ITERATIONS,0,1000));
    adv(ParamNumber("rotor","Strength of the cavities and wakes of buildings (0: off, 1: nominal)",0.5,0.0,2.0));
    adv(ParamNumber("urban_displacement","Displacement of the wind over built areas (0: off, 1: nominal)",1.0,0.0,2.0));
    adv(ParamNumber("urban_canopy","Attenuation of the wind below the roofs (0: off, 1: nominal)",1.0,0.0,2.0));
    adv(ParamNumber("urban_radius","Radius of the neighbourhood of the shape of the built area (m)",100.0,1.0,5000.0,"m"));
    t.outputs.push_back(ToolOutput("u_<height>m","Map","Per layer: the velocity towards the east (m/s)"));
    t.outputs.push_back(ToolOutput("v_<height>m","Map","Per layer: the velocity towards the north (m/s)"));
    t.outputs.push_back(ToolOutput("w_<height>m","Map","Per layer: the vertical velocity (m/s)"));
    t.outputs.push_back(ToolOutput("gust_<height>m","Map","Per layer: the gust speed (the total speed with the gusts, m/s)"));
    t.outputs.push_back(ToolOutput("pressure_<height>m","Map","Per layer: the pressure"));
    t.run = [](ToolContext & ctx) -> bool
    {
        using namespace fhwt;
        GeoMapf * dem = ctx.args.GetData<GeoMapf>("dem");
        if(dem == nullptr)
        {
            ctx.error = "No elevation";
            return false;
        }
        for(int r = 0; r < dem->nrRows(); r++) for(int c = 0; c < dem->nrCols(); c++)
        {
            if(pcr::isMV(dem->data[r][c]) || !std::isfinite(dem->data[r][c]))
            {
                ctx.error = "The elevation has missing cells: fill them first (FillNodata)";
                return false;
            }
        }
        bool ok = true;
        std::shared_ptr<GeoMapf> bh = OnGrid(ctx,"buildings",dem,0.0f,ok);
        std::shared_ptr<GeoMapf> n = OnGrid(ctx,"roughness",dem,(float)(ctx.args.GetNumber("roughness_value",0.03)),ok);
        std::shared_ptr<GeoMapf> vx = OnGrid(ctx,"vx",dem,0.0f,ok), vy = OnGrid(ctx,"vy",dem,0.0f,ok);
        if(!ok) return false;
        if(!bh) bh = Constant(dem,0.0f);
        if(!n) n = Constant(dem,(float)(ctx.args.GetNumber("roughness_value",0.03)));
        if(!vx || !vy)
        {
            // as the command line: the speed along +y, turned by the angle
            double s = ctx.args.GetNumber("speed",20.0), a = ctx.args.GetNumber("angle",0.0) * 3.14159265358979323846 / 180.0;
            vx = Constant(dem,(float)(-s * std::sin(a)));
            vy = Constant(dem,(float)(s * std::cos(a)));
        }
        std::vector<float> z = List<float>(ctx.args.GetText("layers",""),{2,6,12,20,50,100,200,500});
        std::vector<int> sc = List<int>(ctx.args.GetText("layer_scales",""),{1,1,1,3,3,9,27,81});
        if(sc.size() != z.size())
        {
            ctx.error = "There are " + std::to_string(z.size()) + " layers and " + std::to_string(sc.size()) + " layer scales";
            return false;
        }
        for(size_t i = 0; i < sc.size(); i++)
        {
            bool good = i == 0? sc[0] == 1 : (sc[i] == sc[i - 1] || sc[i] == 3 * sc[i - 1]);
            if(!good || (i > 0 && z[i] <= z[i - 1]))
            {
                ctx.error = "The layers must rise, and their scales start at 1 and stay the same or grow 3 times per layer";
                return false;
            }
        }
        std::vector<std::shared_ptr<GeoMapf>> ou, ov, ow, op, og;
        int ret = -1;
        ctx.Progress(0.05,"Wind model");
        try
        {
            ret = FastWind(dem,bh.get(),n.get(),z,sc,vx.get(),vy.get(),ou,ov,ow,op,og,false,
                           (int)(ctx.args.GetNumber("shadow_iterations",6)),(float)(ctx.args.GetNumber("reference_height",2.0)),
                           (int)(ctx.args.GetNumber("flow_iterations",250)),(int)(ctx.args.GetNumber("turbulence_iterations",3)),
                           (float)(ctx.args.GetNumber("deficit",0.4)),(float)(ctx.args.GetNumber("deficit_angle",1.0)),
                           (float)(ctx.args.GetNumber("wake_diffusion",0.25)),(float)(ctx.args.GetNumber("vertical_weight",0.1)),
                           0.25f,0.41f,(int)(ctx.args.GetNumber("momentum_iterations",FW_MOMENTUM_ITERATIONS)),(float)(ctx.args.GetNumber("rotor",0.5)),
                           (float)(ctx.args.GetNumber("urban_displacement",1.0)),(float)(ctx.args.GetNumber("urban_canopy",1.0)),
                           (float)(ctx.args.GetNumber("urban_radius",100.0)),nullptr,(int)(ctx.args.GetNumber("multigrid_levels",3)),0);
        }catch(const std::exception & e)
        {
            ctx.error = std::string("The wind model failed: ") + e.what();
            return false;
        }
        if(ret < 0 || ou.size() != z.size())
        {
            ctx.error = "The wind model failed (code " + std::to_string(ret) + ")";
            return false;
        }
        auto out = [&](const std::vector<std::shared_ptr<GeoMapf>> & v, size_t i, const std::string & what, const std::string & desc)
        {
            if(i < v.size() && v[i]) ctx.Output(v[i]->GetCopy(),what + "_" + Height(z[i]),desc + " at " + Height(z[i]),"WindField");
        };
        for(size_t i = 0; i < z.size(); i++)
        {
            out(ou,i,"u","Wind towards the east (m/s)");
            out(ov,i,"v","Wind towards the north (m/s)");
            out(ow,i,"w","Vertical wind (m/s)");
            out(og,i,"gust","Gust speed (m/s)");
            out(op,i,"pressure","Pressure");
        }
        return true;
    };
    GetToolRegistry().Register(t);
}
