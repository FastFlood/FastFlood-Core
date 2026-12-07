// The registration of the tools of fhonnx.h: compiled once here, not again in every file that includes the header.
#include "../algorithms/rasteralgorithms/derivatives.h"
#include "../algorithms/rasteralgorithms/distancefield.h"
#include "../common/registry/toolregistry.h"
#include "../common/registry/clitools.h"
#include "fhdatasources.h"
#include "fhonnx.h"

void FHRegisterOnnxTools()
{
    using namespace fhonnx;
    const std::string cat = "Imagery/AI models";
    std::vector<std::string> names;
    for(const Entry & e : Catalog()) names.push_back(e.name);
    auto model_param = [](){ ToolParam p = ParamFile("model","The model (.onnx), or the name of a model of the catalog (esrgan-x4, landcover-ai, ...)","onnx"); return p; };
    fhgis::Add("InspectOnnxModel","Inspect ONNX model",cat,
        "What an ONNX model needs and gives, in words: the number and order of its bands, how values are scaled, the size of its tiles, the size of cells it was made for, "
        "its classes or the factor of super resolution, and where every setting comes from (the model, its metadata, a description <model>.json, or a default). "
        "Needs a Python with onnxruntime (pip install onnxruntime numpy).",
        {"onnx","model","inspect","deep learning","machine learning","ai","requirements"},
        {model_param(),ParamText("options","Options (optional; key=value; ...): tile, overlap, bands, scale, mean, std, resolution, classes, task, ...","")},
        {},
        [](ToolContext & ctx)
        {
            std::string err;
            std::string file = ModelFile(ctx.args.GetText("model",""),err);
            Spec s;
            if(file.empty() || !Resolve(file,Opts(ctx.args.GetText("options","")),s,err)) { ctx.error = err; return false; }
            ctx.result_text = Explain(s);
            ctx.Log(ctx.result_text);
            return true;
        });
    fhgis::Add("ApplyOnnxModel","Apply ONNX model",cat,
        "Applies an ONNX model to maps: segmentation (a class per cell), classification of scenes (a class per tile), probabilities, regression, super resolution (maps with smaller cells), or object detection (boxes as polygons with class and score). "
        "Give the bands in the order the model takes them (Inspect ONNX model tells it); they are checked first (the number of bands, one grid, the size of cells, the range of values). "
        "Maps of any size are cut into overlapping tiles. Settings come from the model and a description <model>.json next to it; options override them.",
        {"onnx","model","apply","predict","inference","deep learning","segmentation","classification","super resolution","ai","land cover"},
        {model_param(),ParamData("map","The first band","Map",true),ParamData("map2","The second band","Map",true),ParamData("map3","The third band","Map",true),ParamData("map4","The fourth band","Map",true),
         ParamText("bands","Or the bands (names of maps, separated by commas, in the order of the model)",""),
         ParamChoice("output","Classes only, or also the probability of every class",{"classes","all"},"classes"),
         ParamText("options","Options (optional; key=value; ...): tile, overlap, batch, scale, offset, mean, std, resolution, resolution_check, classes, task, activation, threshold, device","")},
        {ToolOutput("result","Map","Classes, values or the first band of the super resolution"),ToolOutput("objects","Shapes","Boxes of objects (models of object detection)")},
        [](ToolContext & ctx)
        {
            std::string err;
            std::string file = ModelFile(ctx.args.GetText("model",""),err);
            if(file.empty()) { ctx.error = err; return false; }
            std::vector<const GeoMapf *> b;
            for(const char * k : {"map","map2","map3","map4"}) if(const GeoMapf * m = ctx.args.GetData<GeoMapf>(k)) b.push_back(m);
            if(!ctx.args.GetText("bands","").empty())
            {
                if(!b.empty()) { ctx.error = "Give the bands as maps or by name, not both"; return false; }
                b = fhgis::MapsOfNames(ctx.args.GetText("bands",""),err);
                if(!err.empty()) { ctx.error = err; return false; }
            }
            std::map<std::string,std::string> o = Opts(ctx.args.GetText("options",""));
            if(!o.count("output")) o["output"] = ctx.args.GetText("output","classes");
            std::vector<Output> outs;
            std::string report;
            if(!Apply(file,b,o,outs,report,err,[&](double f){ return fhgis::Tick(f); })) { ctx.error = err; return false; }
            for(size_t i = 0; i < outs.size(); i++)
            {
                if(outs[i].shapes) ctx.Output(outs[i].shapes,"objects",outs[i].title,"ApplyOnnxModel");
                else ctx.Output(outs[i].map,i == 0? std::string("result") : outs[i].name,outs[i].title,"ApplyOnnxModel");
            }
            ctx.result_text = report;
            ctx.Log(report);
            return true;
        });
    fhgis::Add("DownloadOnnxModel","Download ONNX model",cat,
        "Downloads a pre-built model of the catalog (data/models/catalog.json) once, into the folder models next to the program (or of the user when that can not be written), checks it, and tells what it needs. Check the licence of a model and the terms of its training data before you use its results.",
        {"onnx","model","download","catalog","super resolution","land cover","pre-built","ai"},
        {ParamChoice("name","The model",names,names.empty()? std::string() : names[0])},
        {},
        [](ToolContext & ctx)
        {
            std::string err;
            std::string f = Fetch(ctx.args.GetText("name",""),"",err,[&](double now, double total){ return total > 0? fhgis::Tick(now / total) : true; });
            if(f.empty()) { ctx.error = err; return false; }
            Spec s;
            std::vector<Entry> cat = Catalog();
            const Entry * e = Find(cat,ctx.args.GetText("name",""));
            ctx.result_text = (e? Terms(*e) : "Downloaded: " + f) + "\nFile: " + f + "\n\n" + (Resolve(f,{},s,err)? Explain(s) : "(" + err + ")");
            ctx.Log(ctx.result_text);
            return true;
        });
}
