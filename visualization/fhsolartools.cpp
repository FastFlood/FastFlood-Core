// The registration of the tools of fhsolartools.h: compiled once here, not again in every file that includes the header.
#include "../algorithms/rasteralgorithms/derivatives.h"
#include "../algorithms/rasteralgorithms/distancefield.h"
#include "../common/registry/toolregistry.h"
#include "../common/registry/clitools.h"
#include "fhdatasources.h"
#include "fhsolartools.h"

void FHRegisterSolarTools()
{
    using namespace fhgis;
    const std::string cat = "Terrain/Sun";
    auto surface = [](std::vector<ToolParam> p)
    {
        std::vector<ToolParam> v = {ParamData("dem","The elevation: a surface model (with buildings and trees), or a terrain model with the maps below","Map"),
            ParamData("buildings","Heights of buildings above the terrain (m; they shade fully)","Map",true),
            ParamData("vegetation","Heights of trees above the terrain (m; they let a part of the sun through)","Map",true),
            ParamNumber("transmissivity","The part of the direct sun that comes through vegetation",0.1,0.0,1.0),
            ParamText("date","The date (yyyy-mm-dd)","2026-06-21"),
            ParamNumber("lon","Longitude (empty: the middle of the map)",-999.0),
            ParamNumber("lat","Latitude (empty: the middle of the map)",-999.0)};
        v.insert(v.end(),p.begin(),p.end());
        return v;
    };
    Add("Shadow","Shadow at a date and time",cat,"Sun and shadow on the terrain at a moment: 1 in the sun, 0 in the shadow (or at night), between under trees. On a surface model, or a terrain model with heights of buildings (full shadow) and vegetation (lets the transmissivity through). Shadows of the terrain and of objects far away are included (a sweep over the whole map).",
        {"shadow","shade","sun","buildings","trees","dsm","solar","urban heat"},
        surface({ParamText("time","Local time (hh:mm)","12:00"),ParamNumber("utc_offset","Hours of the local time ahead of UTC (empty: the longitude / 15)",-99.0,-99.0,24.0)}),
        {ToolOutput("shadow","Map","1 sun, 0 shadow")},
        [](ToolContext & ctx)
        {
            GeoMapf * dem = NeedMap(ctx,"dem","elevation model");
            if(dem == nullptr) return false;
            double lon, lat;
            int y, m, d;
            if(!fhsun::Place(ctx,dem,lon,lat) || !fhsun::DateOf(ctx,y,m,d)) return false;
            double hour = ParseHour(ctx.args.GetText("time","12:00"));
            if(std::isnan(hour)) { ctx.error = "The time as hh:mm"; return false; }
            double utc = hour - fhsun::Offset(ctx.args.GetNumber("utc_offset",-99.0),lon);
            fhsun::Surface s;
            std::string err;
            if(!fhsun::MakeSurface(dem,ctx.args.GetData<GeoMapf>("buildings"),ctx.args.GetData<GeoMapf>("vegetation"),ctx.args.GetNumber("transmissivity",0.1),s,err)) { ctx.error = err; return false; }
            SolarShadow::SolarPosition p = fhsun::Sun(lon,lat,y,m,d,utc);
            std::shared_ptr<GeoMapf> b = fhsun::BeamAt(s,p.azimuthDeg,p.elevationDeg);
            ctx.Output(fhsun::Back(dem,b.get()),"shadow","Sun (1) and shadow (0) at " + ctx.args.GetText("date","") + " " + ctx.args.GetText("time",""),"Shadow");
            std::ostringstream o;
            o << "Sun at azimuth " << p.azimuthDeg << ", elevation " << p.elevationDeg << " degrees";
            ctx.result_text = o.str();
            ctx.Log(o.str());
            return true;
        });
    Add("SunHours","Hours of direct sun",cat,"The hours of direct sun on a date, with the shadows of the terrain, buildings and trees (behind trees the transmissivity of the hours). With days > 1 the sum over the days from the date (every day_step days, scaled to all days).",
        {"sun hours","sunshine","shadow","insolation","solar","urban heat","gardens","solar panels"},
        surface({ParamInteger("steps","Moments of the day (between sunrise and sunset)",24,1,1440),ParamInteger("days","Days from the date",1,1,366),ParamInteger("day_step","Every so many days (the others are scaled)",1,1,366)}),
        {ToolOutput("sun_hours","Map","Hours of direct sun")},
        [](ToolContext & ctx)
        {
            GeoMapf * dem = NeedMap(ctx,"dem","elevation model");
            if(dem == nullptr) return false;
            double lon, lat;
            int y, m, d;
            if(!fhsun::Place(ctx,dem,lon,lat) || !fhsun::DateOf(ctx,y,m,d)) return false;
            fhsun::Surface s;
            std::string err;
            if(!fhsun::MakeSurface(dem,ctx.args.GetData<GeoMapf>("buildings"),ctx.args.GetData<GeoMapf>("vegetation"),ctx.args.GetNumber("transmissivity",0.1),s,err)) { ctx.error = err; return false; }
            int days = (int)(ctx.args.GetNumber("days",1)), step = std::max(1,(int)(ctx.args.GetNumber("day_step",1)));
            int steps = (int)(ctx.args.GetNumber("steps",24));
            std::unique_ptr<GeoMapf> h(s.dem->GetCopy0());
            for(int r = 0; r < h->nrRows(); r++) for(int c = 0; c < h->nrCols(); c++) if(IsMV(s.dem->data[r][c])) pcr::setMV(h->data[r][c]);
            int done = 0;
            for(int k = 0; k < days; k += step)
            {
                int yy = y, mm = m, dd = d;
                fhsun::AddDays(yy,mm,dd,k);
                fhsun::AddSunHours(s,lon,lat,yy,mm,dd,steps,h.get());
                done++;
                ctx.Progress((double)(k + 1) / days,"Day " + std::to_string(k + 1));
            }
            double scale = done > 0? (double)(days) / done : 1.0;
            for(int r = 0; r < h->nrRows(); r++) for(int c = 0; c < h->nrCols(); c++) if(!IsMV(h->data[r][c])) h->data[r][c] *= (float)(scale);
            ctx.Output(fhsun::Back(dem,h.get()),"sun_hours","Hours of direct sun","SunHours");
            return true;
        });
    Add("SolarRadiation","Solar radiation (clear sky)",cat,"The clear sky radiation on the sloping terrain (kWh/m², as r.sun): the direct beam on the slope (with the shadows of the terrain, buildings and trees), the diffuse light of the sky (times the sky view factor) and the light reflected by the surroundings (the albedo). Over the day of the date, or summed over days. clear_sky: the part of the clear sky radiation that comes through the clouds (1: clear).",
        {"solar radiation","insolation","irradiance","r.sun","solar panels","energy","snowmelt","evaporation"},
        surface({ParamNumber("step","Minutes between the moments of the day",15.0,1.0,240.0),ParamInteger("days","Days from the date",1,1,366),ParamInteger("day_step","Every so many days (the others are scaled)",1,1,366),
                 ParamNumber("albedo","Reflection of the surroundings",0.2,0.0,1.0),ParamNumber("clear_sky","Part of the clear sky beam that comes through (1: no clouds)",1.0,0.0,1.0),
                 ParamBool("sky_view","Diffuse light with the sky view factor of the terrain (else from the slope)",true),ParamNumber("radius","Radius of the sky view (m)",200.0,1.0,1e5)}),
        {ToolOutput("global","Map","Global radiation (kWh/m²)"),ToolOutput("beam","Map","Direct beam (kWh/m²)"),ToolOutput("diffuse","Map","Diffuse (kWh/m²)"),ToolOutput("reflected","Map","Reflected (kWh/m²)"),ToolOutput("sun_hours","Map","Hours of direct sun on the slope")},
        [](ToolContext & ctx)
        {
            GeoMapf * dem = NeedMap(ctx,"dem","elevation model");
            if(dem == nullptr) return false;
            double lon, lat;
            int y, m, d;
            if(!fhsun::Place(ctx,dem,lon,lat) || !fhsun::DateOf(ctx,y,m,d)) return false;
            fhsun::Surface s;
            std::string err;
            GeoMapf * bh = ctx.args.GetData<GeoMapf>("buildings");
            GeoMapf * ch = ctx.args.GetData<GeoMapf>("vegetation");
            if(!fhsun::MakeSurface(dem,bh,ch,ctx.args.GetNumber("transmissivity",0.1),s,err)) { ctx.error = err; return false; }
            //(the slope of the surface the light falls on: with the buildings)
            std::unique_ptr<GeoMapf> top(s.dem->GetCopy());
            if(s.bh) for(int r = 0; r < top->nrRows(); r++) for(int c = 0; c < top->nrCols(); c++) if(!IsMV(s.bh->data[r][c]) && !IsMV(top->data[r][c])) top->data[r][c] += std::max(0.0f,s.bh->data[r][c]);
            std::vector<float> slope, aspect, svf;
            fhsun::SlopeAspect(top.get(),slope,aspect);
            if(ctx.args.GetBool("sky_view",true))
            {
                ctx.Progress(0.05,"Sky view");
                std::unique_ptr<GeoMapf> sv(top->GetCopy0());
                fhvis::SkyView(top.get(),ctx.args.GetNumber("radius",200.0),16,sv.get(),nullptr,nullptr);
                svf.resize((size_t)(top->nrRows()) * top->nrCols());
                for(int r = 0; r < top->nrRows(); r++) for(int c = 0; c < top->nrCols(); c++) { float v = sv->data[r][c]; svf[(size_t)(r) * top->nrCols() + c] = IsMV(v)? 1.0f : v; }
            }
            fhsun::Radiation out;
            std::unique_ptr<GeoMapf> g(NewValue(s.dem.get(),0.0f)), b(NewValue(s.dem.get(),0.0f)), df(NewValue(s.dem.get(),0.0f)), rf(NewValue(s.dem.get(),0.0f)), hr(NewValue(s.dem.get(),0.0f));
            out.global = g.get(); out.beam = b.get(); out.diffuse = df.get(); out.reflected = rf.get(); out.hours = hr.get();
            //(the elevation of the place for the air mass)
            double zsum = 0; size_t zn = 0;
            for(int r = 0; r < dem->nrRows(); r++) for(int c = 0; c < dem->nrCols(); c++) if(!IsMV(dem->data[r][c])) { zsum += dem->data[r][c]; zn++; }
            double zmean = zn? zsum / zn : 0.0;
            int days = (int)(ctx.args.GetNumber("days",1)), step = std::max(1,(int)(ctx.args.GetNumber("day_step",1)));
            int done = 0;
            for(int k = 0; k < days; k += step)
            {
                int yy = y, mm = m, dd = d;
                fhsun::AddDays(yy,mm,dd,k);
                fhsun::AddRadiation(s,slope,aspect,svf,lon,lat,zmean,yy,mm,dd,ctx.args.GetNumber("step",15.0),ctx.args.GetNumber("albedo",0.2),ctx.args.GetNumber("clear_sky",1.0),out);
                done++;
                ctx.Progress(0.1 + 0.9 * (k + 1) / days,"Day " + std::to_string(k + 1));
            }
            double scale = done > 0? (double)(days) / done : 1.0;
            std::vector<GeoMapf *> all = {g.get(),b.get(),df.get(),rf.get(),hr.get()};
            for(GeoMapf * x : all) for(int r = 0; r < x->nrRows(); r++) for(int c = 0; c < x->nrCols(); c++) { if(IsMV(dem->data[r][c])) pcr::setMV(x->data[r][c]); else x->data[r][c] *= (float)(scale); }
            ctx.Output(fhsun::Back(dem,g.get()),"global","Global radiation (kWh/m²)","SolarRadiation");
            ctx.Output(fhsun::Back(dem,b.get()),"beam","Direct beam radiation (kWh/m²)","SolarRadiation");
            ctx.Output(fhsun::Back(dem,df.get()),"diffuse","Diffuse radiation (kWh/m²)","SolarRadiation");
            ctx.Output(fhsun::Back(dem,rf.get()),"reflected","Reflected radiation (kWh/m²)","SolarRadiation");
            ctx.Output(fhsun::Back(dem,hr.get()),"sun_hours","Hours of direct sun on the slope","SolarRadiation");
            return true;
        });
    Add("SunPosition","Position of the sun",cat,"The position of the sun at a place and time (azimuth clockwise from the north, elevation above the horizon), the solar noon, sunrise and sunset (local times) and the length of the day. The place: lon and lat, or the middle of a map.",
        {"sun","azimuth","elevation","sunrise","sunset","day length","solar noon"},
        {ParamData("map","A map for the place (empty: lon and lat)","Map",true),ParamNumber("lon","Longitude",-999.0),ParamNumber("lat","Latitude",-999.0),ParamText("date","The date (yyyy-mm-dd)","2026-06-21"),ParamText("time","Local time (hh:mm)","12:00"),ParamNumber("utc_offset","Hours of the local time ahead of UTC (empty: the longitude / 15)",-99.0,-99.0,24.0)},
        {},
        [](ToolContext & ctx)
        {
            double lon, lat;
            int y, m, d;
            if(!fhsun::Place(ctx,ctx.args.GetData<GeoMapf>("map"),lon,lat) || !fhsun::DateOf(ctx,y,m,d)) return false;
            double off = fhsun::Offset(ctx.args.GetNumber("utc_offset",-99.0),lon);
            double hour = ParseHour(ctx.args.GetText("time","12:00"));
            if(std::isnan(hour)) { ctx.error = "The time as hh:mm"; return false; }
            SolarShadow::SolarPosition p = fhsun::Sun(lon,lat,y,m,d,hour - off);
            double rise, set, noon;
            fhsun::RiseSet(lon,lat,y,m,d,rise,set,noon);
            std::ostringstream o;
            o.setf(std::ios::fixed);
            o.precision(2);
            o << "azimuth " << p.azimuthDeg << " degrees, elevation " << p.elevationDeg << " degrees\n";
            o << "solar noon " << fhsun::Clock(noon + off) << ", sunrise " << fhsun::Clock(rise + off) << ", sunset " << fhsun::Clock(set + off) << " (UTC" << (off >= 0? "+" : "") << off << ")\n";
            o << "day length " << (std::isnan(rise)? 0.0 : set - rise) << " hours\n";
            ctx.result_text = o.str();
            ctx.Log(o.str());
            return true;
        });
}
