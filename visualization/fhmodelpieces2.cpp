// The building blocks of the heat, wildfire and noise models as tools (fhmodelpieces.h): the mean radiant temperature,
// UTCI, PET, the fire risk index with its Fosberg and McArthur indices, and the propagation of noise from sources.
#include "../common/registry/toolregistry.h"
#include "../model/fastheat/fastheat.h"
#include "../model/fastwildfire/fastwildfire.h"
#include "../model/fastnoise/fastnoise.h"
#include "fhmodelpieces.h"

namespace
{

using namespace fhgis;
using namespace fhpieces;

// the grid of a tool whose inputs are all numbers or maps: the first map that is given
const GeoMapf * GridOf(ToolContext & ctx, std::initializer_list<const char *> names)
{
    const GeoMapf * g = ctx.args.GetData<GeoMapf>("like");
    for(const char * n : names) if(g == nullptr) g = ctx.args.GetData<GeoMapf>(std::string(n) + "_map");
    if(g == nullptr) ctx.error = "Give at least one of the values as a map (or a map as like)";
    return g;
}

// the classes of the thermal stress of UTCI (Broede et al. 2012) and of the thermal perception of PET (Matzarakis)
const std::vector<std::pair<int,std::string>> & UTCIClasses()
{
    static const std::vector<std::pair<int,std::string>> v = {{1,"Extreme cold stress"},{2,"Very strong cold stress"},{3,"Strong cold stress"},{4,"Moderate cold stress"},{5,"Slight cold stress"},
        {6,"No thermal stress"},{7,"Moderate heat stress"},{8,"Strong heat stress"},{9,"Very strong heat stress"},{10,"Extreme heat stress"}};
    return v;
}
int UTCIClass(double u)
{
    const double t[] = {-40.0,-27.0,-13.0,0.0,9.0,26.0,32.0,38.0,46.0};
    int k = 1;
    for(double x : t) if(u > x) k++;
    return k;
}
const std::vector<std::pair<int,std::string>> & PETClasses()
{
    static const std::vector<std::pair<int,std::string>> v = {{1,"Very cold"},{2,"Cold"},{3,"Cool"},{4,"Slightly cool"},{5,"Comfortable"},{6,"Slightly warm"},{7,"Warm"},{8,"Hot"},{9,"Very hot"}};
    return v;
}
int PETClass(double p)
{
    const double t[] = {4.0,8.0,13.0,18.0,23.0,29.0,35.0,41.0};
    int k = 1;
    for(double x : t) if(p > x) k++;
    return k;
}
// the fire danger rating of the McArthur index (Australia)
int FFDIClass(double f)
{
    const double t[] = {12.0,25.0,50.0,75.0,100.0};
    int k = 1;
    for(double x : t) if(f >= x) k++;
    return k;
}

}

void FHRegisterModelPieceTools2()
{
    const std::string ch = "Hazard models/Heat", cw = "Hazard models/Wildfire", cn = "Hazard models/Noise";

    Add("MeanRadiantTemperature","Mean radiant temperature",ch,"The mean radiant temperature (°C) of a person outdoors as FastHeat computes it (SOLWEIG, Lindberg et al. 2008): the shortwave of the sun (direct where sunlit, 1, and diffuse from the visible sky) and its reflection by the ground, and the longwave of the sky, the ground and the walls, from the air temperature, the humidity, the sky view factor (SkyViewFactor), the sunlit part (Shadow) and the radiation. The land use (ESA WorldCover classes) sets the albedo and emissivity of the ground. The input of UTCI.",
        {"mean radiant temperature","tmrt","solweig","radiation","heat","thermal comfort","sky view factor","shade"},
        Params({NumberOrMap("temperature","Air temperature (°C)",30.0,-60.0,60.0,"°C"),NumberOrMap("humidity","Relative humidity (%)",50.0,0.0,100.0,"%"),
                NumberOrMap("svf","Sky view factor (0 to 1)",1.0,0.0,1.0),NumberOrMap("sunlit","Sunlit part (0 shade to 1 sun)",1.0,0.0,1.0),
                NumberOrMap("direct","Direct normal radiation (W/m²)",700.0,0.0,1500.0,"W/m²"),NumberOrMap("diffuse","Diffuse radiation (W/m²)",120.0,0.0,1000.0,"W/m²"),
                {ParamNumber("sun_elevation","Elevation of the sun (degrees)",55.0,-90.0,90.0,"°"),ParamData("landuse","Land use (ESA WorldCover classes; empty: built-up)","Map",true),
                 ParamData("canopy","Height of the vegetation (m)","Map",true),ParamData("like","The grid of the result (when all values are numbers)","Map",true)}}),
        {ToolOutput("tmrt","Map","Mean radiant temperature (°C)")},
        [](ToolContext & ctx)
        {
            const GeoMapf * g = GridOf(ctx,{"temperature","humidity","svf","sunlit","direct","diffuse"});
            if(g == nullptr) { const GeoMapf * lu = ctx.args.GetData<GeoMapf>("landuse"); if(lu == nullptr) return false; g = lu; ctx.error.clear(); }
            Field ta, rh, svf, sun, dni, dhi;
            if(!GetField(ctx,"temperature",g,ta,30.0) || !GetField(ctx,"humidity",g,rh,50.0) || !GetField(ctx,"svf",g,svf,1.0) || !GetField(ctx,"sunlit",g,sun,1.0) ||
               !GetField(ctx,"direct",g,dni,700.0) || !GetField(ctx,"diffuse",g,dhi,120.0)) return false;
            const GeoMapf * lu = ctx.args.GetData<GeoMapf>("landuse"), * ca = ctx.args.GetData<GeoMapf>("canopy");
            for(const GeoMapf * x : {lu,ca}) if(x && !SameGrid(x,g)) { ctx.error = "The maps need the same rows and columns"; return false; }
            double el = ctx.args.GetNumber("sun_elevation",55.0);
            GeoMapf * o = NewMV(g);
            const int R = g->nrRows(), C = g->nrCols();
            #pragma omp parallel for
            for(int r = 0; r < R; r++) for(int c = 0; c < C; c++)
            {
                if(IsMV(g->data[r][c])) continue;
                int luc = (lu && !IsMV(lu->data[r][c]))? (int)(lu->data[r][c]) : 50;
                float chh = (ca && !IsMV(ca->data[r][c]))? ca->data[r][c] : 0.0f;
                o->data[r][c] = (float)(FastHeatModel::calculateTmrtSOLWEIG(ta.At(r,c),rh.At(r,c),std::clamp(svf.At(r,c),0.0f,1.0f),std::clamp(sun.At(r,c),0.0f,1.0f),dni.At(r,c),dhi.At(r,c),el,luc,chh));
            }
            ctx.Output(o,"tmrt","Mean radiant temperature (°C)","MeanRadiantTemperature");
            return true;
        });

    Add("UTCI","Universal Thermal Climate Index",ch,"The Universal Thermal Climate Index (°C, the official polynomial of Broede et al. 2012, as FastHeat): the temperature of a reference environment with the same strain on the body, from the air temperature, the mean radiant temperature (MeanRadiantTemperature), the wind at 10 m and the humidity; and its class of thermal stress (no thermal stress 9 to 26 °C, strong heat stress 32 to 38 °C, extreme above 46 °C).",
        {"utci","thermal comfort","heat stress","cold stress","universal thermal climate index","feels like","biometeorology"},
        Params({NumberOrMap("temperature","Air temperature (°C)",30.0,-60.0,60.0,"°C"),NumberOrMap("tmrt","Mean radiant temperature (°C)",45.0,-80.0,100.0,"°C"),
                NumberOrMap("wind","Wind speed at 10 m (m/s)",2.0,0.0,50.0,"m/s"),NumberOrMap("humidity","Relative humidity (%)",50.0,0.0,100.0,"%"),
                {ParamData("like","The grid of the result (when all values are numbers)","Map",true)}}),
        {ToolOutput("utci","Map","UTCI (°C)"),ToolOutput("stress","Map","Class of thermal stress")},
        [](ToolContext & ctx)
        {
            const GeoMapf * g = GridOf(ctx,{"temperature","tmrt","wind","humidity"});
            if(g == nullptr) return false;
            Field ta, tm, v, rh;
            if(!GetField(ctx,"temperature",g,ta,30.0) || !GetField(ctx,"tmrt",g,tm,45.0) || !GetField(ctx,"wind",g,v,2.0) || !GetField(ctx,"humidity",g,rh,50.0)) return false;
            GeoMapf * o = NewMV(g), * k = NewMV(g);
            const int R = g->nrRows(), C = g->nrCols();
            #pragma omp parallel for
            for(int r = 0; r < R; r++) for(int c = 0; c < C; c++)
            {
                if(IsMV(g->data[r][c])) continue;
                double t = ta.At(r,c), m = tm.At(r,c);
                // the polynomial holds for Tmrt - Ta from -30 to 70 K
                double u = FastHeatModel::calculateUTCI(t,std::clamp(m,t - 30.0,t + 70.0),v.At(r,c),FastHeatModel::actualVaporPressureHPa(t,rh.At(r,c)));
                o->data[r][c] = (float)(u);
                k->data[r][c] = (float)(UTCIClass(u));
            }
            ctx.Output(o,"utci","UTCI (°C)","UTCI");
            SetClassNames(ctx.Output(k,"stress","Thermal stress (UTCI)","UTCI"),UTCIClasses());
            return true;
        });

    Add("PET","Physiological Equivalent Temperature",ch,"The Physiological Equivalent Temperature (°C, as FastHeat: the regression of the RayMan model, Matzarakis) in the sun and in the shade, blended by the sunlit part: from the air temperature, the humidity, the sky view factor, the global (and diffuse) radiation, the elevation of the sun, the wind at 10 m and the Bowen ratio of the surface (0.4 vegetation and water, 3 urban; or from the land use, ESA WorldCover classes). And its class of thermal perception (comfortable 18 to 23 °C, hot 35 to 41 °C, very hot above 41 °C).",
        {"pet","physiological equivalent temperature","thermal comfort","heat stress","rayman","feels like","biometeorology"},
        Params({NumberOrMap("temperature","Air temperature (°C)",30.0,-60.0,60.0,"°C"),NumberOrMap("humidity","Relative humidity (%)",50.0,0.0,100.0,"%"),
                NumberOrMap("svf","Sky view factor (0 to 1)",1.0,0.0,1.0),NumberOrMap("sunlit","Sunlit part (0 shade to 1 sun)",1.0,0.0,1.0),
                NumberOrMap("global","Global radiation (W/m²)",800.0,0.0,1500.0,"W/m²"),NumberOrMap("wind","Wind speed at 10 m (m/s)",2.0,0.0,50.0,"m/s"),
                NumberOrMap("bowen","Bowen ratio of the surface",3.0,0.01,20.0),
                {ParamNumber("sun_elevation","Elevation of the sun (degrees)",55.0,-90.0,90.0,"°"),ParamNumber("diffuse","Diffuse radiation (W/m²; -1: from the global)",-1.0,-1.0,1000.0,"W/m²"),
                 ParamData("landuse","Land use for the Bowen ratio (ESA WorldCover classes)","Map",true),ParamData("like","The grid of the result (when all values are numbers)","Map",true)}}),
        {ToolOutput("pet","Map","PET (°C)"),ToolOutput("perception","Map","Class of thermal perception")},
        [](ToolContext & ctx)
        {
            const GeoMapf * g = GridOf(ctx,{"temperature","humidity","svf","sunlit","global","wind","bowen"});
            if(g == nullptr) { const GeoMapf * lu = ctx.args.GetData<GeoMapf>("landuse"); if(lu == nullptr) return false; g = lu; ctx.error.clear(); }
            Field ta, rh, svf, sun, gh, v, bo;
            if(!GetField(ctx,"temperature",g,ta,30.0) || !GetField(ctx,"humidity",g,rh,50.0) || !GetField(ctx,"svf",g,svf,1.0) || !GetField(ctx,"sunlit",g,sun,1.0) ||
               !GetField(ctx,"global",g,gh,800.0) || !GetField(ctx,"wind",g,v,2.0) || !GetField(ctx,"bowen",g,bo,3.0)) return false;
            const GeoMapf * lu = ctx.args.GetData<GeoMapf>("landuse");
            if(lu && !SameGrid(lu,g)) { ctx.error = "The land use needs the rows and columns of the other maps"; return false; }
            double el = ctx.args.GetNumber("sun_elevation",55.0), dh = ctx.args.GetNumber("diffuse",-1.0);
            GeoMapf * o = NewMV(g), * k = NewMV(g);
            const int R = g->nrRows(), C = g->nrCols();
            #pragma omp parallel for
            for(int r = 0; r < R; r++) for(int c = 0; c < C; c++)
            {
                if(IsMV(g->data[r][c])) continue;
                double b = bo.At(r,c);
                if(lu && !IsMV(lu->data[r][c]))
                {
                    double fveg = 0.0;
                    FastHeatModel::getSurfaceProperties((int)(lu->data[r][c]),0.0f,fveg,b);
                }
                double p = FastHeatModel::calculatePET(ta.At(r,c),rh.At(r,c),std::clamp(svf.At(r,c),0.0f,1.0f),std::clamp(sun.At(r,c),0.0f,1.0f),gh.At(r,c),el,v.At(r,c),b,dh);
                o->data[r][c] = (float)(p);
                k->data[r][c] = (float)(PETClass(p));
            }
            ctx.Output(o,"pet","PET (°C)","PET");
            SetClassNames(ctx.Output(k,"perception","Thermal perception (PET)","PET"),PETClasses());
            return true;
        });

    Add("FireRiskIndex","Fire risk index",cw,"The fire weather risk of FastWildfire (0 to 1) and the two standard indices it combines: the Fosberg Fire Weather Index (FFWI: the moisture of the fine fuel from the temperature and the humidity, and the wind) and the McArthur Forest Fire Danger Index (FFDI Mark 5: also the drought factor, the part of the fuel that can burn, 1 to 10, or from the soil moisture). Both are mapped smoothly to 0 to 1 and weighed (weight: the part of Fosberg). Also the danger rating of the McArthur index (low-moderate below 12, catastrophic from 100). The wind is the wind at 10 m in km/h; above 45 km/h it counts less (the flames do not get faster without limit).",
        {"fire","wildfire","fire weather","ffwi","fosberg","ffdi","mcarthur","fire danger","drought factor","fire risk"},
        Params({NumberOrMap("temperature","Air temperature (°C)",30.0,-40.0,60.0,"°C"),NumberOrMap("humidity","Relative humidity (%)",25.0,0.0,100.0,"%"),
                NumberOrMap("wind","Wind speed at 10 m (km/h)",20.0,0.0,250.0,"km/h"),NumberOrMap("drought_factor","Drought factor (1 to 10)",8.0,1.0,10.0),
                {ParamData("soil_moisture","Soil moisture (m³/m³; instead of the drought factor)","Map",true),ParamNumber("weight","Weight of Fosberg (0 to 1; the rest McArthur)",0.5,0.0,1.0),
                 ParamData("like","The grid of the result (when all values are numbers)","Map",true)}}),
        {ToolOutput("risk","Map","Fire risk (0 to 1)"),ToolOutput("ffwi","Map","Fosberg Fire Weather Index"),ToolOutput("ffdi","Map","McArthur Forest Fire Danger Index"),ToolOutput("rating","Map","Fire danger rating (McArthur)")},
        [](ToolContext & ctx)
        {
            const GeoMapf * g = GridOf(ctx,{"temperature","humidity","wind","drought_factor"});
            const GeoMapf * sm = ctx.args.GetData<GeoMapf>("soil_moisture");
            if(g == nullptr) { if(sm == nullptr) return false; g = sm; ctx.error.clear(); }
            if(sm && !SameGrid(sm,g)) { ctx.error = "The soil moisture needs the rows and columns of the other maps"; return false; }
            Field ta, rh, v, df;
            if(!GetField(ctx,"temperature",g,ta,30.0) || !GetField(ctx,"humidity",g,rh,25.0) || !GetField(ctx,"wind",g,v,20.0) || !GetField(ctx,"drought_factor",g,df,8.0)) return false;
            double w = ctx.args.GetNumber("weight",0.5);
            GeoMapf * ri = NewMV(g), * fw = NewMV(g), * fd = NewMV(g), * ra = NewMV(g);
            const int R = g->nrRows(), C = g->nrCols();
            #pragma omp parallel for
            for(int r = 0; r < R; r++) for(int c = 0; c < C; c++)
            {
                if(IsMV(g->data[r][c])) continue;
                double d = (sm && !IsMV(sm->data[r][c]))? FastWildfireModel::calculateDroughtFactorFromSM(sm->data[r][c]) : df.At(r,c);
                double a = FastWildfireModel::calculateFFWI(ta.At(r,c),rh.At(r,c),v.At(r,c));
                double b = FastWildfireModel::calculateFFDI(ta.At(r,c),rh.At(r,c),v.At(r,c),d);
                fw->data[r][c] = (float)(a); fd->data[r][c] = (float)(b);
                ri->data[r][c] = (float)(FastWildfireModel::calculateHybridHazard(a,b,w));
                ra->data[r][c] = (float)(FFDIClass(b));
            }
            ctx.Output(ri,"risk","Fire risk (0 to 1)","FireRiskIndex");
            ctx.Output(fw,"ffwi","Fosberg Fire Weather Index","FireRiskIndex");
            ctx.Output(fd,"ffdi","McArthur Forest Fire Danger Index","FireRiskIndex");
            SetClassNames(ctx.Output(ra,"rating","Fire danger rating","FireRiskIndex"),{{1,"Low-moderate"},{2,"High"},{3,"Very high"},{4,"Severe"},{5,"Extreme"},{6,"Catastrophic"}});
            return true;
        });

    Add("NoiseRayTrace","Noise propagation from sources",cn,"The sound levels (dB(A)) of sources of your own, with the propagation of FastNoise (RMG 2012 Bijlage III): from the emission of every source cell (dB(A), for example a road rasterized with its emission, or a point source) along rays in 16 directions with angular wedges, with the screening by the terrain, the buildings, the vegetation and the barriers, the absorption by the ground (0 hard to 1 soft) and the air (temperature, humidity), and facade reflections (bounces). With sources for the evening and the night also Lden. The noise model FastNoise makes the sources from the roads, rail, industry and airports itself.",
        {"noise","sound","propagation","ray tracing","acoustics","lden","rmg 2012","traffic noise","barrier","screening","fastnoise"},
        Params({{ParamData("dem","The elevation","Map"),ParamData("sources","Emission of the sources (dB(A); 0: no source)","Map"),
                 ParamData("buildings","Heights of the buildings (m)","Map",true),ParamData("canopy","Heights of the vegetation (m)","Map",true),ParamData("barriers","Heights of noise barriers (m)","Map",true)},
                NumberOrMap("ground","Ground absorption (0 hard to 1 soft)",0.5,0.0,1.0),
                {ParamData("sources_evening","Emission in the evening (dB(A))","Map",true),ParamData("sources_night","Emission at night (dB(A))","Map",true),
                 ParamNumber("receiver_height","Height of the receivers above the ground (m)",4.0,0.0,100.0,"m"),ParamNumber("distance","Longest distance of the propagation (m)",2500.0,10.0,50000.0,"m"),
                 ParamInteger("bounces","Passes: 1 direct only, more with facade reflections",2,1,6),ParamNumber("background","Background level (dB(A))",35.0,0.0,120.0,"dB(A)"),
                 ParamNumber("temperature","Air temperature (°C)",15.0,-40.0,50.0,"°C"),ParamNumber("humidity","Relative humidity (%)",70.0,0.0,100.0,"%"),
                 ParamBool("points","Every source is a point (a machine, a wind turbine), not a piece of a road",false)}}),
        {ToolOutput("level","Map","Sound level (dB(A))"),ToolOutput("lden","Map","Lden (dB(A); with sources for the evening and the night)")},
        [](ToolContext & ctx)
        {
            GeoMapf * dem = NeedMap(ctx,"dem","elevation");
            GeoMapf * src = dem? NeedMap(ctx,"sources","sources") : nullptr;
            if(src == nullptr) return false;
            GeoMapf * bh = ctx.args.GetData<GeoMapf>("buildings"), * chm = ctx.args.GetData<GeoMapf>("canopy"), * bar = ctx.args.GetData<GeoMapf>("barriers");
            GeoMapf * se = ctx.args.GetData<GeoMapf>("sources_evening"), * sn = ctx.args.GetData<GeoMapf>("sources_night");
            for(GeoMapf * x : {src,bh,chm,bar,se,sn}) if(x && !SameGrid(x,dem)) { ctx.error = "The maps need the rows and columns of the elevation"; return false; }
            Field gr;
            if(!GetField(ctx,"ground",dem,gr,0.5)) return false;
            Metric m(dem);
            auto copy = [&](const GeoMapf * x, float fill) -> std::shared_ptr<GeoMapf>
            {
                if(x == nullptr) return nullptr;
                std::shared_ptr<GeoMapf> c(m.map->GetCopy0());
                for(int r = 0; r < c->nrRows(); r++) for(int k = 0; k < c->nrCols(); k++) { float v = x->data[r][k]; c->data[r][k] = IsMV(v)? fill : v; }
                return c;
            };
            std::shared_ptr<GeoMapf> D(m.map->GetCopy());
            std::shared_ptr<GeoMapf> S = copy(src,0.0f), SE = se? copy(se,0.0f) : S, SN = sn? copy(sn,0.0f) : S;
            std::shared_ptr<GeoMapf> G(FieldMap(gr,m.map).release());
            FastNoiseModel::NoiseModelOutputs out;
            ctx.Progress(0.05,"Propagation");
            int rc = FastNoiseModel::PropagateNoise(D,copy(bh,0.0f),copy(chm,0.0f),copy(bar,0.0f),G,S,SE,SN,ctx.args.GetNumber("temperature",15.0),ctx.args.GetNumber("humidity",70.0),
                                                    ctx.args.GetNumber("receiver_height",4.0),ctx.args.GetNumber("background",35.0),ctx.args.GetNumber("distance",2500.0),
                                                    std::max(1,(int)(ctx.args.GetNumber("bounces",2))),out,ctx.args.GetBool("points",false));
            if(rc != 0 || !out.LDAY) { ctx.error = "The propagation failed"; return false; }
            auto back = [&](const std::shared_ptr<GeoMapf> & x)
            {
                GeoMapf * o = dem->GetCopy0();
                for(int r = 0; r < o->nrRows(); r++) for(int k = 0; k < o->nrCols(); k++) { if(IsMV(dem->data[r][k])) pcr::setMV(o->data[r][k]); else o->data[r][k] = x->data[r][k]; }
                return o;
            };
            ctx.Output(back(out.LDAY),"level","Sound level (dB(A))","NoiseRayTrace");
            if((se || sn) && out.LDEN) ctx.Output(back(out.LDEN),"lden","Lden (dB(A))","NoiseRayTrace");
            return true;
        });
}
