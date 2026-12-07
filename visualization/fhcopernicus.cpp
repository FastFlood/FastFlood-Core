// The registration of the tools of fhcopernicus.h: compiled once here, not again in every file that includes the header.
#include "../algorithms/rasteralgorithms/derivatives.h"
#include "../algorithms/rasteralgorithms/distancefield.h"
#include "../common/registry/toolregistry.h"
#include "../common/registry/clitools.h"
#include "fhdatasources.h"
#include "fhcopernicus.h"

void FHRegisterCopernicusTools()
{
    using namespace fhcop;
    std::vector<std::string> data, models = {"eurosat-rgb","s2-esrgan-x4","s2-carn-x2","s2-esrgan-x2","s2-sen2venus-x2","landcover-s2"};
    for(const Preset & p : Presets()) data.push_back(p.name);
    auto grid = [](ToolContext & ctx, double res, Grid & g, std::string & err) -> bool
    {
        if(const GeoMapf * d = ctx.args.GetData<GeoMapf>("domain"))
        {
            if(!GridOfMap(d,g,err)) return false;
            if(res > 0 && std::fabs(std::fabs(g.dx) - res) > 1e-6 && g.epsg != 4326)
            {
                double x1 = g.west + g.cols * g.dx, y1 = g.north + g.rows * g.dy;
                g.dx = res; g.dy = -res;
                g.cols = std::max(1,(int)(std::ceil((x1 - g.west) / res)));
                g.rows = std::max(1,(int)(std::ceil((g.north - y1) / res)));
            }
            return true;
        }
        std::vector<double> a = fhonnx::Numbers(ctx.args.GetText("area",""));
        if(a.size() != 4) { err = "Give a domain map, or the area as west, south, east, north (degrees)"; return false; }
        return GridOfRegion(BoundingBox(a[0],a[2],a[1],a[3]),res > 0? res : 10.0,0,g,err);
    };
    fhgis::Add("CopernicusLoad","Copernicus data for an area",std::string("Data/Copernicus"),
        "Sentinel-2 quarterly cloudless mosaics, Sentinel-2 L2A and L1C (least cloudy), Sentinel-1 GRD and the Copernicus DEM for the grid of a map (exactly its rows and columns) "
        "or an area in degrees (in UTM), from the Sentinel Hub of the Copernicus Data Space. Needs an OAuth client of your (free) account: CopernicusLogin, or FH_CDSE_CLIENT_ID and FH_CDSE_CLIENT_SECRET.",
        {"copernicus","sentinel-2","sentinel-1","mosaic","dem","cdse","sentinel hub","download","satellite"},
        {ParamChoice("data","The data",data,"s2-mosaic"),ParamData("domain","The grid to fill (a map; or the area)","Map",true),ParamText("area","Or the area: west, south, east, north (degrees)",""),
         ParamText("dates","Dates: 2024-Q2, 2024-06, 2024, 2024-06-15 or 2024-05-01/2024-07-31","2024-Q2"),ParamText("bands","Bands (empty: the usual ones of the data)",""),
         ParamNumber("res","Cell size (m; 0: of the domain, or of the data)",0.0,0.0,10000.0),ParamNumber("cloud","Most cloud cover of scenes (%, L2A and L1C)",30.0,0.0,100.0)},
        {ToolOutput("band1","Map","The first band")},
        [grid](ToolContext & ctx)
        {
            std::string err;
            std::string data = ctx.args.GetText("data","s2-mosaic");
            const Preset * p = PresetOf(data);
            double res = ctx.args.GetNumber("res",0.0);
            if(res <= 0 && !ctx.args.GetData<GeoMapf>("domain")) res = p? p->res : 10.0;
            Grid g;
            if(!grid(ctx,res,g,err)) { ctx.error = err; return false; }
            std::map<std::string,std::string> o;
            if(!ctx.args.GetText("bands","").empty()) o["bands"] = ctx.args.GetText("bands","");
            o["cloud"] = std::to_string(ctx.args.GetNumber("cloud",30.0));
            std::vector<GeoMapf *> maps;
            std::vector<std::string> names;
            if(!Load(data,g,ctx.args.GetText("dates","2024-Q2"),o,maps,names,err,[](double f){ return fhgis::Tick(f); })) { for(GeoMapf * m : maps) delete m; ctx.error = err; return false; }
            for(size_t i = 0; i < maps.size(); i++) ctx.Output(maps[i],i == 0? std::string("band1") : "band" + std::to_string(i + 1),names[i],"CopernicusLoad");
            ctx.result_text = err.empty()? std::to_string(maps.size()) + " bands of " + std::to_string(g.cols) + " x " + std::to_string(g.rows) + " cells" : err;
            return true;
        });
    fhgis::Add("CopernicusAIModel","Copernicus + AI model",std::string("Imagery/AI models"),
        "Land use, land cover or super resolution for a domain map or an area in one step: the Sentinel-2 bands the model needs (in its order) from the quarterly mosaics or the least cloudy L2A "
        "scenes of the Copernicus Data Space, converted to the values the model expects (8-bit colour by a stretch, 0 to 1, or reflectance x 10000), then the model of the catalog applied in tiles. "
        "Needs an OAuth client of your Copernicus Data Space account and a Python with onnxruntime.",
        {"copernicus","sentinel-2","land use","land cover","classification","super resolution","eurosat","mosaic","ai","onnx","model"},
        {ParamChoice("model","The model (of data/models/catalog.json)",models,"eurosat-rgb"),ParamData("domain","The domain (a map; or the area)","Map",true),
         ParamText("area","Or the area: west, south, east, north (degrees)",""),ParamText("dates","Dates: 2024-Q2 (mosaic), 2024-06, 2024-05-01/2024-07-31","2024-Q2"),
         ParamChoice("source","Sentinel-2 from",{"auto","s2-mosaic","s2-l2a"},"auto"),ParamNumber("cloud","Most cloud cover of scenes (%, L2A)",30.0,0.0,100.0),
         ParamNumber("stretch","Reflectance x 10000 that becomes the brightest colour (models of 8-bit colour)",2750.0,100.0,20000.0),
         ParamChoice("output","Classes only, or also the probability of every class",{"classes","all"},"classes"),ParamBool("keep_bands","Also the Sentinel-2 bands",false)},
        {ToolOutput("result","Map","Classes, values or the first band of the super resolution")},
        [grid](ToolContext & ctx)
        {
            std::string err;
            Grid g;
            if(!grid(ctx,10.0,g,err)) { ctx.error = err; return false; }
            std::map<std::string,std::string> o;
            if(ctx.args.GetText("source","auto") != "auto") o["source"] = ctx.args.GetText("source","auto");
            o["cloud"] = std::to_string(ctx.args.GetNumber("cloud",30.0));
            o["stretch"] = std::to_string(ctx.args.GetNumber("stretch",2750.0));
            o["output"] = ctx.args.GetText("output","classes");
            ModelRun run;
            if(!Sentinel2Model(g,ctx.args.GetText("dates","2024-Q2"),ctx.args.GetText("model","eurosat-rgb"),o,run,err,[](double f){ return fhgis::Tick(f); }))
            { for(GeoMapf * b : run.bands) delete b; for(auto & x : run.outs) { delete x.map; } ctx.error = err; return false; }
            for(size_t i = 0; i < run.outs.size(); i++) if(run.outs[i].map) ctx.Output(run.outs[i].map,i == 0? std::string("result") : run.outs[i].name,run.outs[i].title,"CopernicusAIModel");
            if(ctx.args.GetBool("keep_bands",false)) for(size_t i = 0; i < run.bands.size(); i++) ctx.Output(run.bands[i],"s2_" + std::to_string(i + 1),"Sentinel-2 band " + std::to_string(i + 1),"CopernicusAIModel");
            else for(GeoMapf * b : run.bands) delete b;
            ctx.result_text = run.report;
            ctx.Log(run.report);
            return true;
        });
}
