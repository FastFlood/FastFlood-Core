// The registration of the tools of fhmodeldatatools.h: compiled once here, not again in every file that includes the header.
#include "../algorithms/rasteralgorithms/derivatives.h"
#include "../algorithms/rasteralgorithms/distancefield.h"
#include "../common/registry/toolregistry.h"
#include "../common/registry/clitools.h"
#include "fhdatasources.h"
#include "fhmodeldatatools.h"
#include "../model/inputprepare/coastlevel.h"

void FHRegisterModelDataTools()
{
    using namespace fhmdt;
    const std::string land = "Data/Land and soil", clim = "Data/Climate extremes";
    const std::vector<std::string> scen = {"ssp126","ssp245","ssp370","ssp585"};
    const std::vector<std::string> quant = {"q15","q50","q85"};
    const std::vector<std::string> period = {"2041-2060","2061-2080","2081-2100"};

    Add("ModelLandUse","Land use of the models",land,"The land use of the area of an elevation model (classes of ESA WorldCover) and the Manning roughness from it, as the flood and wind models use them.",
        {"land use","landcover","worldcover","manning","roughness"},
        {ParamData("dem","The elevation model (the area and the grid)","Map")},
        {ToolOutput("landuse","Map","The land use classes"),ToolOutput("manning","Map","The Manning roughness (s/m^(1/3))")},
        [](ToolContext & ctx)
        {
            std::shared_ptr<GeoMapf> ref = DemRef(ctx,"dem");
            return ref && Fetch(ctx,"Land use",[&]()
            {
                std::shared_ptr<FastModelLandUseData> d = FetchFastModelLandUseData(ref,FHDataToken(),"");
                if(!d) return false;
                Out(ctx,d->lu,"landuse","Land use","ModelLandUse");
                Out(ctx,d->manning,"manning","Manning roughness","ModelLandUse");
                return d->lu != nullptr;
            });
        });
    Add("ModelSoil","Soil of the models",land,"The soil of the area of an elevation model as the models use it: the infiltration capacity, the porosity and the fractions of clay, silt, sand, organic matter and gravel.",
        {"soil","infiltration","ksat","porosity","texture","clay","sand","silt"},
        {ParamData("dem","The elevation model (the area and the grid)","Map")},
        {ToolOutput("infiltration","Map","Infiltration capacity"),ToolOutput("porosity","Map","Porosity (saturated water content)"),ToolOutput("clay","Map","Clay fraction"),
         ToolOutput("silt","Map","Silt fraction"),ToolOutput("sand","Map","Sand fraction"),ToolOutput("organic","Map","Organic matter"),ToolOutput("gravel","Map","Gravel fraction")},
        [](ToolContext & ctx)
        {
            std::shared_ptr<GeoMapf> ref = DemRef(ctx,"dem");
            return ref && Fetch(ctx,"Soil",[&]()
            {
                std::shared_ptr<FastModelSoilData> d = FetchFastModelSoilData(ref,FHDataToken(),"");
                if(!d) return false;
                Out(ctx,d->infiltration,"infiltration","Infiltration capacity","ModelSoil");
                Out(ctx,d->thetas,"porosity","Porosity","ModelSoil");
                Out(ctx,d->soilclay,"clay","Clay fraction","ModelSoil");
                Out(ctx,d->soilsilt,"silt","Silt fraction","ModelSoil");
                Out(ctx,d->soilsand,"sand","Sand fraction","ModelSoil");
                Out(ctx,d->soilorganic,"organic","Organic matter","ModelSoil");
                Out(ctx,d->soilgravel,"gravel","Gravel fraction","ModelSoil");
                return true;
            });
        });
    Add("ModelSoilMoisture","Soil moisture of the models",land,"The soil moisture (m3/m3) of the area of an elevation model at a quantile of its monthly values, as the flood and slide models use it.",
        {"soil moisture","wetness","antecedent","sm"},
        {ParamData("dem","The elevation model (the area and the grid)","Map"),ParamNumber("quantile","The quantile of the monthly soil moisture (0 driest, 1 wettest)",0.5,0.0,1.0)},
        {ToolOutput("moisture","Map","Soil moisture (m3/m3)")},
        [](ToolContext & ctx)
        {
            std::shared_ptr<GeoMapf> ref = DemRef(ctx,"dem");
            double q = ctx.args.GetNumber("quantile",0.5);
            return ref && Fetch(ctx,"Soil moisture",[&]()
            {
                return Out(ctx,FetchFastModelSoilMoistureData(ref,ref,q,FHDataToken(),""),"moisture","Soil moisture","ModelSoilMoisture");
            });
        });
    Add("ModelSoilDepth","Soil depth of the models",land,"The depth of the soil (m) of the area of an elevation model, as the slide model uses it.",
        {"soil depth","regolith","bedrock"},
        {ParamData("dem","The elevation model (the area and the grid)","Map")},
        {ToolOutput("depth","Map","Soil depth (m)")},
        [](ToolContext & ctx)
        {
            std::shared_ptr<GeoMapf> ref = DemRef(ctx,"dem");
            return ref && Fetch(ctx,"Soil depth",[&]()
            {
                return Out(ctx,FetchFastModelSoilDepthData(ref,FHDataToken(),""),"depth","Soil depth","ModelSoilDepth");
            });
        });
    Add("ExtremeTemperature","Extreme temperature",clim,"The extreme daily maximum temperature (degrees C) of a return period on the area of an elevation model (ERA5-Land, generalized extreme value fit), as FastHeat uses it.",
        {"temperature","heat","extreme","return period","era5","gev"},
        {ParamData("dem","The elevation model (the area and the grid)","Map"),ParamNumber("return_period","The return period (years)",50.0,1.0,10000.0,"years")},
        {ToolOutput("temperature","Map","Temperature of the return period (degrees C)")},
        [](ToolContext & ctx)
        {
            std::shared_ptr<GeoMapf> ref = DemRef(ctx,"dem");
            double rp = ctx.args.GetNumber("return_period",50.0);
            return ref && Fetch(ctx,"Extreme temperature",[&]()
            {
                return Out(ctx,FetchERA5LGEVTemperature(ref,rp,FHDataToken(),""),"temperature","Temperature of " + Num(rp) + " years","ExtremeTemperature");
            });
        });
    Add("TemperatureChange","Change of the temperature",clim,"The change of the extreme temperature (degrees C) with the climate for a scenario, a period and a quantile of the climate models (CMIP6), on the area of an elevation model, as FastHeat uses it.",
        {"temperature","climate change","warming","cmip6","ssp","scenario"},
        {ParamData("dem","The elevation model (the area and the grid)","Map"),ParamChoice("scenario","The emission scenario",scen,"ssp245"),
         ParamChoice("period","The period",period,"2041-2060"),ParamChoice("quantile","The quantile of the climate models",quant,"q50")},
        {ToolOutput("change","Map","Change of the temperature (degrees C)")},
        [](ToolContext & ctx)
        {
            std::shared_ptr<GeoMapf> ref = DemRef(ctx,"dem");
            std::string s = ctx.args.GetText("scenario","ssp245"), p = ctx.args.GetText("period","2041-2060"), q = ctx.args.GetText("quantile","q50");
            return ref && Fetch(ctx,"Temperature change",[&]()
            {
                return Out(ctx,FetchTemperatureClimateDeltaMap(ref,s,p,q,FHDataToken(),""),"change","Temperature change " + s + " " + p + " " + q,"TemperatureChange");
            });
        });
    Add("ExtremeWind","Extreme wind speed",clim,"The extreme wind speed (m/s) of a return period on the area of an elevation model (ERA5-Land, generalized extreme value fit): from all directions, from one of the 12 sectors of 30 degrees (0: 0-30 degrees), or from the direction with the strongest winds, as FastWind uses it.",
        {"wind","storm","gust","extreme","return period","era5","gev","direction"},
        {ParamData("dem","The elevation model (the area and the grid)","Map"),ParamNumber("return_period","The return period (years)",50.0,1.0,10000.0,"years"),
         ParamChoice("direction","From all directions, the strongest direction, or a sector (degrees)",
                     {"all","strongest","0-30","30-60","60-90","90-120","120-150","150-180","180-210","210-240","240-270","270-300","300-330","330-360"},"all")},
        {ToolOutput("speed","Map","Wind speed of the return period (m/s)")},
        [](ToolContext & ctx)
        {
            std::shared_ptr<GeoMapf> ref = DemRef(ctx,"dem");
            double rp = ctx.args.GetNumber("return_period",50.0);
            std::string dir = ctx.args.GetText("direction","all");
            return ref && Fetch(ctx,"Extreme wind",[&]()
            {
                std::shared_ptr<GeoMapf> m;
                std::string what = "Wind speed of " + Num(rp) + " years";
                if(dir == "strongest")
                {
                    int sector = -1;
                    float angle = 0.0f;
                    m = FetchDominantERA5LGEVWindSpeed(ref,rp,sector,angle,FHDataToken(),"");
                    ctx.Log("The strongest winds come from " + GetWindSectorName(sector) + " (" + Num(angle) + " degrees)");
                    what += ", from " + GetWindSectorName(sector);
                }else
                {
                    // a sector by the first number of its range; all: -1, from all directions
                    int sector = dir == "all"? -1 : std::atoi(dir.c_str()) / 30;
                    m = FetchERA5LGEVWindSpeed(ref,rp,sector,FHDataToken(),"",true,false);
                    if(sector >= 0) what += ", from " + dir + " degrees";
                }
                return Out(ctx,m,"speed",what,"ExtremeWind");
            });
        });
    Add("WindChange","Change of the extreme wind",clim,"The factor of change of the extreme wind speed with the climate for a scenario, a period and a quantile of the climate models (CMIP6), on the area of an elevation model, as FastWind uses it.",
        {"wind","climate change","cmip6","ssp","scenario","factor"},
        {ParamData("dem","The elevation model (the area and the grid)","Map"),ParamChoice("scenario","The emission scenario",scen,"ssp245"),
         ParamChoice("period","The period",period,"2041-2060"),ParamChoice("quantile","The quantile of the climate models",quant,"q50")},
        {ToolOutput("factor","Map","Factor of the extreme wind speed (1: no change)")},
        [](ToolContext & ctx)
        {
            std::shared_ptr<GeoMapf> ref = DemRef(ctx,"dem");
            std::string s = ctx.args.GetText("scenario","ssp245"), p = ctx.args.GetText("period","2041-2060"), q = ctx.args.GetText("quantile","q50");
            return ref && Fetch(ctx,"Wind change",[&]()
            {
                return Out(ctx,FetchCMIP6WindClimateFactorMap(ref,s,p,q,FHDataToken(),""),"factor","Wind factor " + s + " " + p + " " + q,"WindChange");
            });
        });
    Add("ExtremeHail","Extreme hail size",clim,"The extreme hail size (cm) of a return period on the area of an elevation model (ERA5-Land, generalized extreme value fit), as FastHail uses it.",
        {"hail","hailstone","storm","extreme","return period"},
        {ParamData("dem","The elevation model (the area and the grid)","Map"),ParamNumber("return_period","The return period (years)",50.0,1.0,10000.0,"years")},
        {ToolOutput("size","Map","Hail size of the return period (cm)")},
        [](ToolContext & ctx)
        {
            std::shared_ptr<GeoMapf> ref = DemRef(ctx,"dem");
            double rp = ctx.args.GetNumber("return_period",50.0);
            return ref && Fetch(ctx,"Extreme hail",[&]()
            {
                return Out(ctx,FetchERA5LGEVHailSize(ref,rp,false,FHDataToken(),""),"size","Hail size of " + Num(rp) + " years","ExtremeHail");
            });
        });
    Add("StormWind","Storm wind speed",clim,"The wind speed (m/s) of the storms of a return period on the area of an elevation model (ERA5-Land), as FastHail uses it with the hail.",
        {"wind","storm","convective","hail","extreme","return period"},
        {ParamData("dem","The elevation model (the area and the grid)","Map"),ParamNumber("return_period","The return period (years)",50.0,1.0,10000.0,"years")},
        {ToolOutput("speed","Map","Storm wind speed (m/s)")},
        [](ToolContext & ctx)
        {
            std::shared_ptr<GeoMapf> ref = DemRef(ctx,"dem");
            double rp = ctx.args.GetNumber("return_period",50.0);
            return ref && Fetch(ctx,"Storm wind",[&]()
            {
                return Out(ctx,FetchERA5LStormWindSpeed(ref,rp,FHDataToken(),""),"speed","Storm wind of " + Num(rp) + " years","StormWind");
            });
        });

    // any of the data above for an area, as the input fields of the forms load it: on the grid of an elevation model
    // (given, else the FastFlood elevation of the area, made first), or on a coarse grid of the area for its values
    std::vector<std::string> ids;
    for(const Layer & l : Layers()) ids.push_back(l.id);
    ToolParam area = ParamRegion("area","The area (longitude and latitude), for example the current map view");
    ToolParam layer = ParamChoice("layer","Which data",ids,"elevation");
    ToolParam rp = ParamNumber("return_period","The return period of the climate extremes and the sea level (years)",100.0,1.0,10000.0,"years");
    ToolParam dem = ParamData("dem","An elevation model whose grid the data gets (empty: the FastFlood elevation of the area, or the coarse grid)","Map");
    dem.optional = true;
    ToolParam grid = ParamChoice("grid","Without an elevation model: the FastFlood elevation of the area (for inputs of the models), or a grid of about 100 m (quick, for the values of the area)",{"elevation","coarse"},"elevation");
    ToolParam detail = ParamChoice("detail","The detail of the FastFlood elevation (its resolution follows the size of the area)",{"low","medium","high","veryhigh"},"medium");
    Add("FastFloodData","FastFlood data for an area","Data","The data of the FastFlood models for an area: the elevation, land use, Manning roughness, infiltration, soil, soil moisture, "
        "the climate extremes of a return period, or the sea level at the coast (a value). The values of the area (mean, median, spread) are in the log and the result.",
        {"fastflood","data","area","elevation","land use","manning","infiltration","soil moisture","wind","temperature","sea level","statistics"},
        {area,layer,rp,dem,grid,detail},
        {ToolOutput("data","Map","The data on the grid")},
        [](ToolContext & ctx)
        {
            const Layer * l = FindLayer(ctx.args.GetText("layer","elevation"));
            if(l == nullptr) { ctx.error = "No data " + ctx.args.GetText("layer",""); return false; }
            double ulx, uly, brx, bry;
            if(!CLIRegionFromArgs(ctx.args,"area",ulx,uly,brx,bry)) { ctx.error = "No area"; return false; }
            BoundingBox box(ulx,brx,bry,uly);
            const double rpv = ctx.args.GetNumber("return_period",100.0);
            const std::string token = FHDataToken();
            if(token.empty()) { ctx.error = "Sign in to load the data of FastFlood"; return false; }
            if(!l->map)
            {
                // the sea level: a value for the coast of the area
                FFCoastLevel sea;
                std::string err;
                bool ok = Fetch(ctx,"Sea level",[&]() { return FFCoastLevelOf(AreaGrid(box,1000.0,64),rpv,token,"","",0.0,"",sea,err); });
                if(!ok) { if(!err.empty()) ctx.error = err; return false; }
                ctx.result_text = Num(sea.level);
                ctx.Log("Sea level of " + Num(rpv) + " years at the coast: " + Num(sea.level) + " m (tide " + Num(sea.tide) + " m)");
                return true;
            }
            // the grid: the elevation model given, the FastFlood elevation, or the coarse grid
            std::shared_ptr<GeoMapf> ref;
            std::shared_ptr<DataItem> keep;
            if(GeoMapf * d = ctx.args.GetData<GeoMapf>("dem")) ref = std::shared_ptr<GeoMapf>(d,[](GeoMapf *){});
            else if(ctx.args.GetText("grid","elevation") == "coarse" && l->id != "elevation") ref = AreaGrid(box);
            else
            {
                const ToolInfo * et = GetToolRegistry().Find("FastFloodElevation");
                if(et == nullptr) { ctx.error = "No FastFloodElevation"; return false; }
                ToolContext e;
                e.add_to_catalog = false;
                e.args.Set("area",box);
                e.args.Set("detail",ctx.args.GetText("detail","medium"));
                ctx.Progress(0.1,"Elevation");
                if(!et->run(e)) { ctx.error = e.error.empty()? "The elevation could not be made" : e.error; return false; }
                for(const auto & o : e.Outputs()) if(o && o->Name() == "elevation") keep = o;
                GeoMapf * m = keep? keep->As<GeoMapf>() : nullptr;
                if(m == nullptr) { ctx.error = "No elevation for the area"; return false; }
                ref = std::shared_ptr<GeoMapf>(m,[](GeoMapf *){});
            }
            std::shared_ptr<GeoMapf> out;
            std::shared_ptr<DataItem> made;
            if(l->id == "elevation") out = ref;
            else
            {
                const ToolInfo * t = GetToolRegistry().Find(l->tool);
                if(t == nullptr) { ctx.error = "No " + l->tool; return false; }
                ToolContext sub;
                sub.add_to_catalog = false;
                sub.args.Set("dem",ref.get());
                sub.args.Set("return_period",rpv);
                ctx.Progress(0.5,l->label);
                if(!t->run(sub)) { ctx.error = sub.error.empty()? "The " + l->label + " could not be loaded" : sub.error; return false; }
                for(const auto & o : sub.Outputs()) if(o && o->Name() == l->output) made = o;
                GeoMapf * m = made? made->As<GeoMapf>() : nullptr;
                if(m == nullptr) { ctx.error = "No " + l->label + " for the area"; return false; }
                out = std::shared_ptr<GeoMapf>(m,[](GeoMapf *){});
            }
            Stats st = StatsOf(*out);
            char b[256];
            std::snprintf(b,sizeof(b),"%g %g %g %g %g %g",st.mean,st.min,st.p10,st.median,st.p90,st.max);
            ctx.result_text = b;
            ctx.Log("Values of the area: mean " + Num(st.mean) + ", median " + Num(st.median) + ", 10% " + Num(st.p10) + ", 90% " + Num(st.p90) +
                    ", from " + Num(st.min) + " to " + Num(st.max) + " " + l->unit);
            std::string name = "FastFlood " + l->label + (l->return_period? " " + Num(rpv) + " years" : "");
            ctx.Output(out->GetCopy(),name,l->label + " (" + l->unit + ")","FastFloodData");
            return true;
        });
}
