// ECMWF forecasts in scripts and tools.
#include "fhforecast.h"
#include "../util/platform/fhplatform.h"
#include "fhanimation.h"
#include "fhparallel.h"
#include "fhgisanalysis.h"
#include "fhdatatoken.h"
#include "../common/registry/toolregistry.h"
#include "../common/registry/clitools.h"
#include "fhdatasources.h"
#include <mutex>
#include "fhscriptcall.h"

namespace
{
std::mutex g_ForecastMutex;
std::string g_ForecastFolder;      // empty: the cloud

std::string Source() { std::lock_guard<std::mutex> l(g_ForecastMutex); return g_ForecastFolder; }

// the run of a text, on the reader, near a point
bool RunOf(const std::string & text, FFForecast::Run & run, std::string & err, double lng, double lat)
{
    return FFForecast::ResolveRun(text,FHForecastReader(),run,err,lng,lat);
}

LSMVector2 MiddleLngLat(GeoMapf * m) { return m->GetPixelLngLat(m->nrRows() / 2,m->nrCols() / 2); }

void SetSource(const std::string & s)
{
    std::lock_guard<std::mutex> l(g_ForecastMutex);
    std::string t = s;
    if(t == "cloud" || t == "cogdata" || t == "online") t.clear();
    g_ForecastFolder = t.empty()? t : fhgisapi::ScriptPath(t);
}
std::string GetSource() { std::string s = Source(); return s.empty()? "cloud" : s; }

std::string Latest()
{
    FFForecast::Run r;
    std::string err;
    if(!FFForecast::LatestRun(FHForecastReader(),r,err)) { ScriptSetException("ForecastLatest: " + err); return ""; }
    return r.Day() + "/" + std::to_string(r.run);
}

GeoMapf * MapOf(const GeoMapf & grid, const std::string & var, double hour, const std::string & run_text)
{
    GeoMapf * g = const_cast<GeoMapf *>(&grid);
    LSMVector2 mid = MiddleLngLat(g);
    FFForecast::Run run;
    std::string err;
    if(!RunOf(run_text,run,err,mid.x,mid.y)) { ScriptSetException("ForecastMap: " + err); return nullptr; }
    std::shared_ptr<GeoMapf> m = FFForecast::Field(g,run,var,hour,FHForecastReader(),err);
    if(!m) { ScriptSetException("ForecastMap: " + err); return nullptr; }
    return m->GetCopy();
}

// a small grid in degrees around a point
GeoMapf * PointGrid(double lng, double lat)
{
    return new GeoMapf(MaskedRaster<float>(3,3,lat + 0.015,lng - 0.015,0.01,-0.01),GeoProjection::GetFromEPSG(4326).GetWKT(),"");
}

CScriptArray * Series(double lng, double lat, const std::string & var, const std::string & run_text)
{
    FFForecast::Run run;
    std::string err;
    if(!RunOf(run_text,run,err,lng,lat)) { ScriptSetException("ForecastSeries: " + err); return fhpar::DoubleArray({}); }
    std::unique_ptr<GeoMapf> g(PointGrid(lng,lat));
    std::vector<double> out;
    for(double h : FFForecast::BandHours(var == "speed" || var == "direction"? "u10" : var))
    {
        if(var.rfind("rain",0) == 0 && h == 0.0 && var == "rain") continue;
        std::shared_ptr<GeoMapf> m = FFForecast::Field(g.get(),run,var,h,FHForecastReader(),err);
        if(!m) { ScriptSetException("ForecastSeries: " + err); return fhpar::DoubleArray(out); }
        float v = m->data[1][1];
        out.push_back(pcr::isMV(v)? NAN : (double)(v));
    }
    return fhpar::DoubleArray(out);
}

CScriptArray * Hours(const std::string & var)
{
    if(!FFForecast::IsVariable(var)) { ScriptSetException("ForecastHours: no variable " + var); return fhpar::DoubleArray({}); }
    std::vector<double> h = FFForecast::BandHours(var == "speed" || var == "direction"? "u10" : var);
    if(var == "rain" && !h.empty()) h.erase(h.begin());
    return fhpar::DoubleArray(h);
}

std::string RunTime(const std::string & run_text, double hour)
{
    FFForecast::Run run;
    std::string err;
    if(!FFForecast::ParseRun(run_text,run)) { ScriptSetException("ForecastTime: not a run " + run_text); return ""; }
    std::time_t t = run.BaseUtc() + (std::time_t)(std::llround(hour * 3600.0));
    std::tm tm_buf{};
    tm_buf = fhplatform::UtcTime(t);
    char b[32];
    std::strftime(b,sizeof(b),"%Y-%m-%d %H:%M UTC",&tm_buf);
    return b;
}
}

std::string FHForecastFolder() { return Source(); }

FFForecast::RegionReader FHForecastReader()
{
    std::string f = Source();
    if(!f.empty()) return FFForecast::FolderReader(f);
    return FFForecast::CogReader(FHDataToken());
}

void FHRegisterForecastScripting(asIScriptEngine * engine, const FHScriptReg & reg)
{
    (void)(engine);
    reg("void ForecastSource(const string &in source)",FH_SCRIPT_PTR_FUNCTION(SetSource),"Forecast","Where the ECMWF forecasts come from: cloud (the runs of FastDataProcessing on the cogdata worker, with the data token; the default) or a folder with a local copy of the bucket (wind/, temp/ and ensq/ as on R2).");
    reg("string ForecastSource()",FH_SCRIPT_PTR_FUNCTION(GetSource),"Forecast","Where the ECMWF forecasts come from: cloud or the folder.");
    reg("string ForecastLatest()",FH_SCRIPT_PTR_FUNCTION(Latest),"Forecast","The newest ECMWF run that is there, as YYYY_MM_DD/1 (00 UTC) or YYYY_MM_DD/2 (12 UTC).");
    reg("Map@ ForecastMap(const Map &in grid, const string &in variable, double hour, const string &in run = \"latest\")",FH_SCRIPT_PTR_FUNCTION(MapOf),"Forecast","An ECMWF forecast on the grid of a map (bilinear) at an hour after the run: u10, v10 (10 m wind east and north, m/s), speed (m/s), direction (degrees the wind comes from), t2m (2 m temperature, C; 0 to 72 h, every 6 h, linear between), rain (mm/h), rain_acc (mm since the run), rain_24h (mm in the 24 hours before; the median of the 50 member ensemble, up to 240 h). run: latest, or 2026_11_23/1, 2026-11-23T12.");
    reg("array<double>@ ForecastSeries(double lon, double lat, const string &in variable, const string &in run = \"latest\")",FH_SCRIPT_PTR_FUNCTION(Series),"Forecast","An ECMWF forecast at a point for every step of the run (see ForecastHours for their hours).");
    reg("array<double>@ ForecastHours(const string &in variable)",FH_SCRIPT_PTR_FUNCTION(Hours),"Forecast","The hours after the run of the steps of a forecast variable (wind and temperature every 6 h to 72 h, rain up to 240 h).");
    reg("string ForecastTime(const string &in run, double hour)",FH_SCRIPT_PTR_FUNCTION(RunTime),"Forecast","The time (UTC) of an hour after a run.");
}

void FHRegisterForecastTools()
{
    using namespace fhgis;
    Add("ForecastMaps","ECMWF forecast maps",std::string("Climate/Forecast"),"ECMWF forecasts (the runs of FastDataProcessing: 10 m wind, 2 m temperature every 6 hours to 72 hours, the ensemble median of the rain to 240 hours) on the grid of a map, for one or more hours after the run (12, 0,6,12 or 0-72:6). Every hour is an output, and with a folder also an animation (play it back with Home > Model > History). Wind as u10/v10 (east and north, m/s), speed and direction (where it comes from); rain as mm/h, mm since the run, or mm in the 24 hours before.",
        {"ecmwf","forecast","weather","wind","temperature","rain","boundary conditions","animation","ifs"},
        {ParamData("grid","A map for the grid (rows, columns, cells)","Map"),ParamChoice("variable","The variable",{"speed","direction","u10","v10","t2m","rain","rain_acc","rain_24h"},"speed"),ParamText("hours","Hours after the run (12, 0,6,12 or 0-72:6)","0-72:6"),ParamText("run","The run (latest, or 2026_11_23/1)","latest"),ParamText("folder","A folder for the animation (empty: none)","")},
        {ToolOutput("forecast","Map","The forecast of the first hour (all hours as outputs)")},
        [](ToolContext & ctx)
        {
            GeoMapf * grid = NeedMap(ctx,"grid","map for the grid");
            if(grid == nullptr) return false;
            std::string var = ctx.args.GetText("variable","speed");
            std::vector<double> hours = FFForecast::ParseHours(ctx.args.GetText("hours","0-72:6"));
            if(hours.empty()) { ctx.error = "No hours (12, 0,6,12 or 0-72:6)"; return false; }
            LSMVector2 mid = MiddleLngLat(grid);
            FFForecast::Run run;
            std::string err;
            FFForecast::RegionReader reader = FHForecastReader();
            if(!FFForecast::ResolveRun(ctx.args.GetText("run","latest"),reader,run,err,mid.x,mid.y)) { ctx.error = err; return false; }
            std::string folder = ctx.args.GetText("folder","");
            FHAnimation anim(folder.empty()? "" : fhgisapi::ScriptPath(folder));
            anim.history.type = "forecast";
            anim.timeline.start = hours.front();
            anim.timeline.end = hours.back();
            anim.timeline.frames = (int)(hours.size());
            for(size_t i = 0; i < hours.size(); i++)
            {
                if(ctx.Cancelled()) return false;
                std::shared_ptr<GeoMapf> m = FFForecast::Field(grid,run,var,hours[i],reader,err);
                if(!m) { ctx.error = err; return false; }
                if(!folder.empty() && !anim.Add(hours[i],var,m.get())) { ctx.error = anim.error; return false; }
                char h[16];
                std::snprintf(h,sizeof(h),"%03d",(int)(std::lround(hours[i])));
                ctx.Output(m->GetCopy(),var + "_f" + h,"ECMWF " + var + " (" + FFForecast::Unit(var) + ") +" + h + " h of the run " + run.Label(),"ForecastMaps");
                ctx.Progress((double)(i + 1) / hours.size(),"+" + std::string(h) + " h");
            }
            ctx.result_text = "run " + run.Label() + ", " + std::to_string(hours.size()) + " hours";
            if(!folder.empty())
            {
                std::string p = anim.Save();
                if(p.empty()) { ctx.error = anim.error; return false; }
                ctx.result_text += ", animation " + p;
            }
            return true;
        });
}
