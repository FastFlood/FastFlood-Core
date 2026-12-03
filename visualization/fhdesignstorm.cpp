// The registration of the tools of fhdesignstorm.h: compiled once here, not again in every file that includes the header.
#include "../algorithms/rasteralgorithms/derivatives.h"
#include "../algorithms/rasteralgorithms/distancefield.h"
#include "../common/registry/toolregistry.h"
#include "../common/registry/clitools.h"
#include "fhdatasources.h"
#include "fhdesignstorm.h"

void FHRegisterDesignStormTool()
{
    if(GetToolRegistry().Find("DesignStorm") != nullptr) return;
    ToolInfo t;
    t.id = "DesignStorm";
    t.name = "Design storm (Chicago)";
    t.category = "Hydrology/Rainfall";
    t.origin = "C++";
    t.description = "A Chicago design storm (hyetograph) from the rainfall statistics of a place (the IDF curves, as on the website) or from your own Sherman parameters a, b, n (i = a / (t + b)^n, t in hours, i in mm/h). Returns the hyetograph as CSV: time (minutes), intensity (mm/h), depth and cumulative depth (mm); also written to a file when one is given.";
    t.keywords = {"design storm","chicago","hyetograph","idf","rainfall","sherman","keifer","storm profile"};
    t.params.push_back(ParamNumber("lon","Longitude of the place",0.0,-180.0,180.0));
    t.params.push_back(ParamNumber("lat","Latitude of the place",0.0,-90.0,90.0));
    t.params.push_back(ParamChoice("return_period","Return period (years)",{"2","5","10","20","50","100","200","500","1000"},"10"));
    t.params.push_back(ParamNumber("hours","Duration of the storm (hours)",4.0,0.1,240.0));
    t.params.push_back(ParamNumber("step","Time step (minutes)",5.0,1.0,360.0));
    t.params.push_back(ParamNumber("peak","Position of the peak (0 to 1)",0.5,0.01,0.99));
    t.params.push_back(ParamNumber("a","Sherman a (0: from the statistics of the place)",0.0,0.0));
    t.params.push_back(ParamNumber("b","Sherman b (hours)",0.5,0.0));
    t.params.push_back(ParamNumber("n","Sherman n",0.7,0.01,0.99));
    t.params.push_back(ParamFile("file","A CSV file to write (optional)","csv",true));
    t.params.back().optional = true;
    t.run = [](ToolContext & ctx) -> bool
    {
        double rp = std::atof(ctx.args.GetText("return_period","10").c_str());
        FHSherman s;
        if(ctx.args.GetNumber("a",0.0) > 0.0)
        {
            s.a = ctx.args.GetNumber("a",0.0);
            s.b = ctx.args.GetNumber("b",0.5);
            s.n = ctx.args.GetNumber("n",0.7);
            s.r2 = 1.0;
        }else
        {
            ctx.Progress(0.1,"Reading the rainfall statistics");
            FHClimateResult r = FHClimateAt("rain",ctx.args.GetNumber("lon",0.0),ctx.args.GetNumber("lat",0.0));
            if(!r.error.empty() || r.charts.empty()) { ctx.error = r.error.empty()? std::string("No rainfall statistics here") : r.error; return false; }
            auto idf = FHIdfFromChart(r.charts[0]);
            auto it = idf.find(rp);
            if(it == idf.end()) { ctx.error = "No curve for this return period"; return false; }
            s = FHFitSherman(it->second.first,it->second.second);
        }
        FHDesignStorm d = FHChicagoStorm(s,ctx.args.GetNumber("hours",4.0),ctx.args.GetNumber("step",5.0),ctx.args.GetNumber("peak",0.5));
        d.rp = rp;
        std::string csv = FHDesignStormCsv(d);
        std::string file = ctx.args.GetText("file","");
        if(!file.empty())
        {
            std::ofstream f(file);
            f << csv;
            ctx.Log("Written to " + file);
        }
        ctx.Log("Total " + std::to_string(d.total) + " mm, peak " + std::to_string(d.peak) + " mm/h");
        ctx.result_text = csv;
        return true;
    };
    GetToolRegistry().Register(t);
}
