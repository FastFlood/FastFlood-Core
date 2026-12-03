// The registration of the tools of fhstations.h: compiled once here, not again in every file that includes the header.
#include "../algorithms/rasteralgorithms/derivatives.h"
#include "../algorithms/rasteralgorithms/distancefield.h"
#include "../common/registry/toolregistry.h"
#include "../common/registry/clitools.h"
#include "fhdatasources.h"
#include "fhstations.h"

void FHRegisterStationTools()
{
    if(GetToolRegistry().Find("Stations") != nullptr)
    {
        return;
    }
    ToolInfo t;
    t.id = "Stations";
    t.name = "Measuring stations";
    t.category = "Data/Stations";
    t.description = "Adds the measuring stations of an area to the map: rainfall (GEV and IDF curves), river discharge (return periods with bounds), heat (extreme temperatures) or wind (extremes for 12 directions). Click a station for its charts.";
    t.keywords = {"stations","gauges","rainfall","discharge","idf","gev","grdc","ghcn","heat","wind","observations"};
    t.origin = "C++";
    std::vector<std::string> ids;
    for(const FHStationSet & s : FHStationSets()) ids.push_back(s.id);
    t.params.push_back(ParamChoice("stations","Which stations",ids,"rain"));
    ToolParam area = ParamRegion("area","The area (longitude and latitude), for example the map view");
    t.params.push_back(area);
    ToolParam src = ParamText("source","Another PMTiles archive with the stations (a file or address; empty: the stations of FastFlood)","");
    src.optional = true;
    src.advanced = true;
    t.params.push_back(src);
    t.outputs.push_back(ToolOutput("stations","Shapes","The stations"));
    t.run = [](ToolContext & ctx) -> bool
    {
        std::string which = ctx.args.GetText("stations","rain");
        const FHStationSet * set = nullptr;
        for(const FHStationSet & s : FHStationSets())
        {
            if(s.id == which) set = &s;
        }
        if(set == nullptr)
        {
            ctx.error = "Unknown stations " + which + " (rain, discharge, heat or wind)";
            return false;
        }
        BoundingBox area = ctx.args.Get<BoundingBox>("area",BoundingBox());
        if(!(area.GetSizeX() > 0.0 && area.GetSizeY() > 0.0))
        {
            ctx.error = "No area";
            return false;
        }
        ctx.Progress(0.1,"Reading " + set->name);
        std::string err;
        FHStationSet use = *set;
        if(!ctx.args.GetText("source","").empty()) use.url = ctx.args.GetText("source","");
        ShapeFile * sf = FHReadStations(use,area,err);
        if(sf == nullptr)
        {
            ctx.error = err;
            return false;
        }
        int n = sf->GetLayerCount() > 0? sf->GetLayer(0)->GetFeatureCount() : 0;
        ctx.Log(std::to_string(n) + " " + set->name + " in the area");
        if(n == 0)
        {
            ctx.Log("There are no stations in the area; try a larger area");
        }
        ctx.Output(sf,set->name,set->description + " (click a station for its charts)","FastFlood stations");
        ctx.Progress(1.0,"Done");
        return true;
    };
    GetToolRegistry().Register(t);
}
