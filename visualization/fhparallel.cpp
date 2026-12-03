// The registration of the tools of fhparallel.h: compiled once here, not again in every file that includes the header.
#include "../algorithms/rasteralgorithms/derivatives.h"
#include "../algorithms/rasteralgorithms/distancefield.h"
#include "../common/registry/toolregistry.h"
#include "../common/registry/clitools.h"
#include "fhdatasources.h"
#include "fhparallel.h"

void FHRegisterCalibrationTool()
{
    if(GetToolRegistry().Find("Calibrate") != nullptr) return;
    ToolInfo t;
    t.id = "Calibrate";
    t.name = "Calibrate a model";
    t.category = "Statistics/Calibration";
    t.origin = "C++";
    t.description = "Finds the parameters of a tool (a hazard model, a GIS tool) that fit an observed map best: a sweep of the parameter space (Latin hypercube), gradient descent from the best points and a Nelder-Mead polish. Parameters: name=low..high (log for a logarithmic range), name=a,b,c (choices); separated by ; or new lines. Error measures: rmse, mae, bias, nse, kge, csi, f1, hitrate, far (flood extents: wet above the threshold).";
    t.keywords = {"calibrate","calibration","optimize","minimize","fit","parameters","error","gradient descent","nelder mead"};
    t.params.push_back(ParamText("tool","The tool to calibrate (its id, see ToolSearch)",""));
    t.params.push_back(ParamText("arguments","The other arguments of the tool (name=value; ...)",""));
    t.params.back().optional = true;
    t.params.push_back(ParamText("parameters","The parameters and their ranges (name=low..high; name=a,b,c)",""));
    t.params.push_back(ParamText("observed","The observed map (a name of data or a file)",""));
    t.params.push_back(ParamText("output","The output of the tool to compare (part of its name; empty: the first map)",""));
    t.params.back().optional = true;
    t.params.push_back(ParamChoice("metric","Error measure",{"rmse","mae","bias","nse","kge","csi","f1","hitrate","far","accuracy"},"rmse"));
    t.params.push_back(ParamNumber("threshold","Wet above this value (csi, f1, hitrate, far, accuracy)",0.1));
    t.params.push_back(ParamChoice("method","hybrid: sweep, gradient descent and Nelder-Mead",{"hybrid","sweep","grid","gradient","nelder-mead"},"hybrid"));
    t.params.push_back(ParamInteger("budget","The number of runs of the tool",60,4,100000));
    t.params.push_back(ParamInteger("threads","Runs at the same time (1 for models that are not thread safe)",1,1,256));
    t.params.push_back(ParamFile("history","A CSV file of all runs (optional)","csv",true));
    t.params.back().optional = true;
    t.run = [](ToolContext & ctx) -> bool
    {
        std::string opts = "method=" + ctx.args.GetText("method","hybrid") + ";budget=" + std::to_string((int)(ctx.args.GetNumber("budget",60))) +
                           ";threads=" + std::to_string((int)(ctx.args.GetNumber("threads",1)));
        if(!ctx.args.GetText("history","").empty()) opts += ";history=" + ctx.args.GetText("history","");
        std::vector<std::string> names;
        std::vector<double> best;
        double e = 0;
        std::string report, err;
        if(!fhpar::CalibrateToolRun(ctx.args.GetText("tool",""),ctx.args.GetText("arguments",""),ctx.args.GetText("parameters",""),ctx.args.GetText("observed",""),
                                    ctx.args.GetText("output",""),ctx.args.GetText("metric","rmse"),ctx.args.GetNumber("threshold",0.1),opts,names,best,e,report,err,&ctx))
        {
            ctx.error = err;
            return false;
        }
        ctx.Log(report);
        std::ostringstream o;
        for(size_t i = 0; i < names.size(); i++) o << (i? "; " : "") << names[i] << "=" << fhpar::FormatNumber(best[i]);
        ctx.result_text = o.str();
        return true;
    };
    GetToolRegistry().Register(t);
}
