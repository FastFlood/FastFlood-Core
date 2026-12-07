// The registration of the tools of fhmltools.h: compiled once here, not again in every file that includes the header.
#include "../algorithms/rasteralgorithms/derivatives.h"
#include "../algorithms/rasteralgorithms/distancefield.h"
#include "../common/registry/toolregistry.h"
#include "../common/registry/clitools.h"
#include "fhdatasources.h"
#include "fhmltools.h"

void FHRegisterMLTools()
{
    using namespace fhmlapi;
    if(GetToolRegistry().Find("TrainModel") == nullptr)
    {
        ToolInfo t;
        t.id = "TrainModel";
        t.name = "Train a model (machine learning)";
        t.category = "Statistics/Machine learning";
        t.origin = "C++";
        t.description = "Learns a value, yes/no (susceptibility) or classes from maps of predictors: glm (linear/logistic/Poisson regression), forest (random forest), boost (gradient boosted trees) or mlp (neural network). Labels: a map, or points/polygons (an attribute, or presence points with random absences). Cross validation by spatial blocks, and the importance of every predictor. The model is kept by its name for Predict with a model (and MLSave).";
        t.keywords = {"machine learning","train","random forest","boosting","xgboost","logistic regression","glm","neural network","susceptibility","classification","regression"};
        t.params.push_back(ParamText("name","The name of the model","model"));
        t.params.push_back(ParamChoice("model","The kind of model",{"forest","boost","glm","mlp"},"forest"));
        t.params.push_back(ParamText("predictors","The predictor maps (names of data, comma separated)",""));
        t.params.push_back(ParamText("labels","The labels: a map, or points/polygons (name of data)",""));
        t.params.push_back(ParamText("attribute","The attribute of points/polygons with the label (empty: presence, with random absences)",""));
        t.params.back().optional = true;
        t.params.push_back(ParamChoice("task","What is learned",{"auto","binary","classes","regression","count"},"auto"));
        t.params.push_back(ParamInteger("samples","The most samples",50000,100,10000000));
        t.params.push_back(ParamInteger("folds","Folds of the cross validation (0: none)",5,0,20));
        t.params.push_back(ParamInteger("block","The size of the spatial blocks of the cross validation (cells)",50,1,100000));
        t.params.push_back(ParamText("options","Options of the model: trees, depth, mtry, min_leaf, rate, lambda, hidden (32,16), epochs, seed",""));
        t.params.back().optional = true;
        t.run = [](ToolContext & ctx) -> bool
        {
            std::string err;
            std::vector<std::string> names;
            std::vector<const GeoMapf *> p = MapsByName(ctx.args.GetText("predictors",""),names,err);
            if(p.empty()) { ctx.error = err.empty()? std::string("No predictors") : err; return false; }
            std::string opts = ctx.args.GetText("options","") + ";task=" + ctx.args.GetText("task","auto") + ";samples=" + std::to_string((int)(ctx.args.GetNumber("samples",50000))) +
                               ";folds=" + std::to_string((int)(ctx.args.GetNumber("folds",5))) + ";block=" + std::to_string((int)(ctx.args.GetNumber("block",50)));
            std::string nm;
            for(const std::string & n : names) nm += (nm.empty()? "" : ",") + n;
            opts += ";names=" + nm;
            std::shared_ptr<DataItem> li = GetDataCatalog().Find(ctx.args.GetText("labels",""));
            if(!li) { ctx.error = "No labels " + ctx.args.GetText("labels",""); return false; }
            std::unique_ptr<GeoMapf> own;
            const GeoMapf * lab = li->As<GeoMapf>();
            if(lab == nullptr)
            {
                ShapeFile * s = li->As<ShapeFile>();
                if(s == nullptr) { ctx.error = "The labels must be a map or points/polygons"; return false; }
                own.reset(LabelsFrom(p[0],s,ctx.args.GetText("attribute",""),fhpar::Options(opts),err));
                if(!own) { ctx.error = err; return false; }
                lab = own.get();
            }
            std::string rep = TrainWith(ctx.args.GetText("name","model"),ctx.args.GetText("model","forest"),p,lab,opts,err,
                                        [&ctx](double f, const std::string & s){ ctx.Progress(f,s); });
            if(!err.empty()) { ctx.error = err; return false; }
            ctx.Log(rep);
            ctx.result_text = rep;
            return true;
        };
        GetToolRegistry().Register(t);
    }
    if(GetToolRegistry().Find("PredictModel") == nullptr)
    {
        ToolInfo t;
        t.id = "PredictModel";
        t.name = "Predict with a model";
        t.category = "Statistics/Machine learning";
        t.origin = "C++";
        t.description = "A map from a trained model (TrainModel, MLTrain or MLLoad) and the same predictor maps in the same order: the probability (yes/no), the class or the probability of a class (classes), or the value.";
        t.keywords = {"predict","machine learning","inference","susceptibility","classification","map"};
        t.params.push_back(ParamText("name","The name of the model","model"));
        t.params.push_back(ParamText("predictors","The predictor maps (names of data, comma separated, in the order of training)",""));
        t.params.push_back(ParamChoice("output","What to map",{"auto","class","probability"},"auto"));
        t.params.push_back(ParamInteger("class_index","The class index for output=probability (classes)",0,0,1000));
        t.run = [](ToolContext & ctx) -> bool
        {
            std::string err;
            std::shared_ptr<fhml::Model> m = Find(ctx.args.GetText("name","model"),err);
            if(!m) { ctx.error = err; return false; }
            std::vector<std::string> names;
            std::vector<const GeoMapf *> p = MapsByName(ctx.args.GetText("predictors",""),names,err);
            if(p.size() != m->features.size()) { ctx.error = err.empty()? "The model has " + std::to_string(m->features.size()) + " predictors" : err; return false; }
            if(!SameGrid(p,p[0],err)) { ctx.error = err; return false; }
            std::string out = ctx.args.GetText("output","auto");
            GeoMapf * r = fhml::PredictMaps(*m,p,out == "auto"? "" : out,(int)(ctx.args.GetNumber("class_index",0)));
            std::string what = m->task == fhml::Task::Binary && out != "class"? "probability" : (m->task == fhml::Task::Classes && out != "probability"? "class" : "prediction");
            ctx.Output(r,ctx.args.GetText("name","model") + " " + what,"Prediction of the model " + ctx.args.GetText("name","model"),"PredictModel");
            return true;
        };
        GetToolRegistry().Register(t);
    }
}
