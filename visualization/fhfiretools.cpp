// The fire spread tool: Rothermel spread with an elliptical shape over a landscape, with constant weather, an ECMWF
// forecast, and the wind downscaled by FastWind (model/fastwildfire/firespreadrun.h).
#include "../common/registry/toolregistry.h"
#include "../common/registry/clitools.h"
#include "fhdatasources.h"
#include "fhgisutil.h"
#include "fhgisanalysis.h"
#include "fhforecast.h"
#include "fhanimation.h"
#include "../model/fastwildfire/firespreadrun.h"
#include "../model/fastmodeldata/fastmodelfuel.h"
#include "fhdatatoken.h"

void FHRegisterFireTools()
{
    using namespace fhgis;
    // the parameters in groups
    std::vector<ToolParam> ps;
    auto group = [&](const char * name, std::vector<ToolParam> own) { for(ToolParam & p : own) { p.group = name; ps.push_back(p); } };
    group("",{ParamData("dem","The elevation model","Map"),
        ParamData("landcover","Land cover (ESA WorldCover codes)","Map"),
        ParamData("ignitions","Ignition points (optional)","Shapes",true),
        ParamData("ignition_map","Ignition cells: values above 0 (optional)","Map",true),
        ParamNumber("duration","Duration (hours)",6.0,0.1,240.0,"h")});
    group("Weather",{ParamChoice("weather","The weather",{"constant","table","forecast"},"constant"),
        ShownIf(ParamText("weather_table","Weather over time: rows of hours, wind speed at 10 m (m/s), direction it comes from (degrees), temperature (C), humidity (%), with ; between them",""),"weather=table"),
        ParamNumber("wind_speed","Wind speed at 10 m (constant)",5.0,0.0,60.0,"m/s"),
        ParamNumber("wind_from","Direction the wind comes from (degrees, constant)",270.0,0.0,360.0),
        ParamNumber("temperature","Temperature (C; constant, or without a forecast)",25.0,-30.0,55.0),
        ParamNumber("humidity","Relative humidity (%)",30.0,1.0,100.0,"%"),
        ParamNumber("rain_24h","Rain of the day before (mm; constant)",0.0,0.0,500.0,"mm"),
        ParamText("run","The forecast run (latest, or 2026_11_23/1)","latest"),
        ParamNumber("start_hour","The hour after the run of the ignition",0.0,0.0,240.0,"h"),
        ParamNumber("frame_step","Minutes between the weather frames",60.0,5.0,1440.0,"min")});
    group("Wind over the terrain",{ParamBool("fastwind","Downscale the wind of every frame with FastWind",false),
        ParamData("buildings","Building heights for FastWind (optional)","Map",true),
        ParamData("roughness","Roughness (Manning) for FastWind (optional: open land everywhere, as the fuels take their own drag off the wind)","Map",true),
        ParamData("wind_east","Wind towards the east (m/s; optional: a map of FastWind instead of the wind above)","Map",true),
        ParamData("wind_north","Wind towards the north (m/s; optional, with the one towards the east)","Map",true),
        ParamNumber("wind_map_height","Height of the wind maps above the ground (m)",6.0,1.0,100.0,"m")});
    group("Fuels",{ParamData("flammability","Flammability 0..1 of FastWildfire (optional)","Map",true),
        ParamNumber("live_moisture","Moisture of the live woody fuels (%)",100.0,30.0,300.0,"%"),
        ParamNumber("curing","Curing of the grasses and herbs (%: 0 green, 100 dry)",70.0,0.0,100.0,"%"),
        ParamBool("fuel_climate","Choose the fuel models by the WorldClim climate (online, with the data token)",false),
        ParamData("fuel_models","Scott and Burgan fuel models (codes 101 .. 204) instead (optional)","Map",true)});
    group("Crowns and embers",{ParamBool("crowns","The crowns of trees may burn as well",false),
        ParamData("canopy_base","Height of the base of the canopy (m; optional)","Map",true),
        ParamData("canopy_density","Density of the canopy (kg/m3; optional, with the base)","Map",true),
        ParamData("canopy_height","Height of the trees (m; optional)","Map",true),
        ParamNumber("foliar_moisture","Moisture of needles and leaves (%)",100.0,30.0,300.0,"%"),
        ParamNumber("embers","Embers per hectare that still glow when they land (0: none)",0.0,0.0,10000.0),
        ParamInteger("ember_runs","How often to repeat the fire with other embers",20,1,1000),
        ParamInteger("ember_seed","The seed of the embers",1,0,1000000)});
    group("Animation",{ParamText("folder","A folder for the animation (empty: none)",""),
        ParamNumber("animation_step","Minutes between the frames of the animation",30.0,1.0,1440.0,"min")});
    Add("FireSpread","Fire spread (Rothermel)","Hazard/Wildfire","The spread of a fire from ignitions over the landscape (as r.ros and r.spread): the fuels of FastWildfire (the land cover, ESA WorldCover codes, with its flammability map) as the standard fuel models of Scott and Burgan (2005), chosen by the climate of the cells (WorldClim: annual rain, mean temperature, dry summers; online with the data token, else the middle choice), the moisture of the dead fuels from the temperature, humidity and the rain of the day before and the curing of the herbs, the rate of spread of Rothermel (1972) with the wind and the slope, an elliptical fire (Anderson 1983) and the earliest arrival over a 16 neighbour stencil. The weather is constant, a table over time, or an ECMWF forecast from an hour after a run, changing every frame step; with fastwind the wind of every frame is first downscaled over the terrain (and buildings) by FastWind. Wind maps that FastWind made before can drive the fire as well. With crowns the trees burn as well where the fire below them is intense enough (Van Wagner 1977; the speed of Cruz and others 2005), and embers start new fires ahead of the front (the distances of Sardoy and others 2008). Outputs: arrival time (hours), head rate of spread (m/min), fire line intensity (kW/m), flame length (m) and the direction of the head; with a folder also an animation of the burned area and the wind.",
        {"fire","wildfire","fire spread","rothermel","r.ros","r.spread","arrival time","flame length","fireline intensity","forecast","fastwind"},
        ps,
        {ToolOutput("arrival","Map","Arrival time (hours)"),ToolOutput("rate","Map","Head rate of spread (m/min)"),ToolOutput("intensity","Map","Fire line intensity (kW/m)"),ToolOutput("flame","Map","Flame length (m)"),ToolOutput("direction","Map","Direction of the head (degrees)"),ToolOutput("fuel_models","Map","The fuel models"),ToolOutput("crown","Map","Burning crowns (with crowns)"),ToolOutput("share","Map","Share of the runs in which a cell burns (with embers)")},
        [](ToolContext & ctx)
        {
            GeoMapf * dem = NeedMap(ctx,"dem","elevation model");
            GeoMapf * lc = dem? NeedMap(ctx,"landcover","land cover") : nullptr;
            if(dem == nullptr || lc == nullptr) return false;
            FireSpreadRun::Inputs in;
            in.DEM = std::shared_ptr<GeoMapf>(dem->GetCopy());
            if(!SameGrid(lc,dem)) { ctx.error = "The land cover needs the rows and columns of the elevation model"; return false; }
            in.LU = std::shared_ptr<GeoMapf>(lc->GetCopy());
            auto opt = [&](const char * n) -> std::shared_ptr<GeoMapf>
            {
                GeoMapf * m = ctx.args.GetData<GeoMapf>(n);
                if(m == nullptr) return nullptr;
                if(!SameGrid(m,dem)) { ctx.error = std::string("The map ") + n + " needs the rows and columns of the elevation model"; return nullptr; }
                return std::shared_ptr<GeoMapf>(m->GetCopy());
            };
            in.FUEL = opt("flammability"); in.BH = opt("buildings"); in.MAN = opt("roughness"); in.FUELCODES = opt("fuel_models");
            in.WINDEAST = opt("wind_east"); in.WINDNORTH = opt("wind_north");
            in.CANOPYBASE = opt("canopy_base"); in.CANOPYDENSITY = opt("canopy_density"); in.CANOPYHEIGHT = opt("canopy_height");
            if(!ctx.error.empty()) return false;
            // the ignitions
            if(ShapeFile * s = ctx.args.GetData<ShapeFile>("ignitions"))
            {
                bool w = false;
                ShapeFile * s2 = LikeMap(s,dem,w);
                for(const XY & p : FeaturePoints(s2)) { int r, c; if(CellOf(dem,p.first,p.second,r,c)) in.ignitions.push_back({r,c}); }
                Free(s2,w);
            }
            if(GeoMapf * im = ctx.args.GetData<GeoMapf>("ignition_map"))
            {
                if(!SameGrid(im,dem)) { ctx.error = "The ignition map needs the rows and columns of the elevation model"; return false; }
                for(int r = 0; r < im->nrRows(); r++) for(int c = 0; c < im->nrCols(); c++) if(!IsMV(im->data[r][c]) && im->data[r][c] > 0) in.ignitions.push_back({r,c});
            }
            if(in.ignitions.empty()) { ctx.error = "No ignitions: give points or an ignition map (cells above 0) in the area"; return false; }
            in.duration_min = ctx.args.GetNumber("duration",6.0) * 60.0;
            in.frame_step_min = ctx.args.GetNumber("frame_step",60.0);
            in.wind_speed = ctx.args.GetNumber("wind_speed",5.0);
            in.wind_from_deg = ctx.args.GetNumber("wind_from",270.0);
            in.temp = ctx.args.GetNumber("temperature",25.0);
            in.rh = ctx.args.GetNumber("humidity",30.0);
            in.rain24 = ctx.args.GetNumber("rain_24h",0.0);
            in.live_moisture = ctx.args.GetNumber("live_moisture",100.0);
            in.curing = ctx.args.GetNumber("curing",70.0) / 100.0;
            in.fastwind = ctx.args.GetBool("fastwind",false);
            if((in.WINDEAST != nullptr) != (in.WINDNORTH != nullptr)) { ctx.error = "The wind needs a map towards the east and one towards the north"; return false; }
            in.wind_map_height = ctx.args.GetNumber("wind_map_height",6.0);
            if((in.CANOPYBASE != nullptr) != (in.CANOPYDENSITY != nullptr)) { ctx.error = "The canopy needs a map of its base and one of its density"; return false; }
            in.options.crowns = ctx.args.GetBool("crowns",false);
            in.options.foliar_moisture = ctx.args.GetNumber("foliar_moisture",100.0);
            in.options.embers = ctx.args.GetNumber("embers",0.0);
            in.options.runs = (int)(ctx.args.GetNumber("ember_runs",20));
            in.options.seed = (unsigned)(ctx.args.GetNumber("ember_seed",1));
            std::string err;
            const std::string weather = ctx.args.GetText("weather","constant");
            if(weather == "table" && !FireSpreadRun::ReadWeather(ctx.args.GetText("weather_table",""),in.table,err)) { ctx.error = err; return false; }
            if(weather == "forecast")
            {
                in.use_forecast = true;
                in.reader = FHForecastReader();
                LSMVector2 mid = dem->GetPixelLngLat(dem->nrRows() / 2,dem->nrCols() / 2);
                if(!FFForecast::ResolveRun(ctx.args.GetText("run","latest"),in.reader,in.run,err,mid.x,mid.y)) { ctx.error = err; return false; }
                in.start_hour = ctx.args.GetNumber("start_hour",0.0);
            }
            std::string fuel_note;
            if(!in.FUELCODES && ctx.args.GetBool("fuel_climate",false))
            {
                std::string e;
                if(!FFFuel::FetchFuelClimate(in.DEM,FHDataToken(),"",in.PRECIP,in.TMEAN,in.DRYSUMMER,e)) fuel_note = "; fuel models without the climate (" + e + ")";
            }
            in.progress = [&ctx](double f, const std::string & what) { ctx.Progress(f,what); };
            FireSpreadRun::Outputs out;
            if(!FireSpreadRun::Run(in,out,err)) { ctx.error = err; return false; }
            // the arrival in hours
            fhalg::Grid hours = out.result.arrival;
            for(float & v : hours.v) if(std::isfinite(v)) v /= 60.0f;
            ctx.Output(FireSpreadRun::MapOf(hours,dem)->GetCopy(),"arrival","Fire arrival time (hours)","FireSpread");
            ctx.Output(FireSpreadRun::MapOf(out.result.rate,dem)->GetCopy(),"rate","Head rate of spread (m/min)","FireSpread");
            ctx.Output(FireSpreadRun::MapOf(out.result.intensity,dem)->GetCopy(),"intensity","Fire line intensity (kW/m)","FireSpread");
            ctx.Output(FireSpreadRun::MapOf(out.result.flame,dem)->GetCopy(),"flame","Flame length (m)","FireSpread");
            ctx.Output(FireSpreadRun::MapOf(out.result.direction,dem)->GetCopy(),"direction","Direction of the head fire (degrees)","FireSpread");
            {
                std::shared_ptr<GeoMapf> fm = FireSpreadRun::MapOf(out.result.fuel,dem);
                std::vector<std::pair<int,std::string>> names = {{0,"No fuel"}};
                for(const fhalg::FuelModel & f : fhalg::ScottBurganModels()) names.push_back({f.code,f.name});
                SetClassNames(ctx.Output(fm->GetCopy(),"fuel_models","Scott and Burgan fuel models","FireSpread"),names);
            }
            if(in.options.crowns) SetClassNames(ctx.Output(FireSpreadRun::MapOf(out.result.crown,dem)->GetCopy(),"crown","Burning crowns","FireSpread"),{{0,"The ground"},{1,"Single trees"},{2,"From crown to crown"}});
            if(in.options.embers > 0.0) ctx.Output(FireSpreadRun::MapOf(out.result.share,dem)->GetCopy(),"share","Share of the runs in which a cell burns","FireSpread");
            ctx.result_text = out.log + fuel_note + (in.use_forecast? ", forecast run " + in.run.Label() + " from +" + std::to_string((int)(in.start_hour)) + " h" : std::string());
            // the animation: the burned area every step, and the wind of the weather frame
            std::string folder = ctx.args.GetText("folder","");
            if(!folder.empty())
            {
                FHAnimation anim(fhgisapi::ScriptPath(folder));
                anim.history.type = "fire";
                double step = ctx.args.GetNumber("animation_step",30.0);
                anim.timeline.start = 0.0;
                anim.timeline.end = std::floor(in.duration_min / step + 1e-9) * step / 60.0;
                anim.timeline.frames = (int)(std::floor(in.duration_min / step + 1e-9)) + 1;
                for(double t = 0.0; t <= in.duration_min + 1e-9; t += step)
                {
                    fhalg::Grid burned = hours.like();
                    for(size_t i = 0; i < burned.v.size(); i++) { float a = out.result.arrival.v[i]; if(std::isfinite(a) && a <= t) burned.v[i] = a / 60.0f; }
                    if(!anim.Add(t / 60.0,"burned (arrival hours)",FireSpreadRun::MapOf(burned,dem).get())) { ctx.error = anim.error; return false; }
                    size_t k = 0;
                    while(k + 1 < out.frame_minutes.size() && out.frame_minutes[k + 1] <= t) k++;
                    std::shared_ptr<GeoMapf> sp(out.wind_u[k]->GetCopy());
                    for(int r = 0; r < sp->nrRows(); r++) for(int c = 0; c < sp->nrCols(); c++)
                    {
                        float a = out.wind_u[k]->data[r][c], b = out.wind_v[k]->data[r][c];
                        if(IsMV(a) || IsMV(b)) pcr::setMV(sp->data[r][c]); else sp->data[r][c] = std::sqrt(a * a + b * b);
                    }
                    if(!anim.Add(t / 60.0,"wind speed (m/s)",sp.get())) { ctx.error = anim.error; return false; }
                }
                std::string p = anim.Save();
                if(p.empty()) { ctx.error = anim.error; return false; }
                ctx.result_text += "; animation " + p;
            }
            ctx.Log(ctx.result_text);
            return true;
        });
}
