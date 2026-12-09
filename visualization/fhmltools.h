#ifndef FHMLTOOLS_H
#define FHMLTOOLS_H

/*
 * Machine learning in scripts and in the Tools tab (see fhml.h for the models):
 *  MLTrain("slides", "forest", {dem, slope, landuse}, inventory, "names=dem,slope,landuse; trees=300")
 *  Map@ p = MLPredict("slides", {dem, slope, landuse})
 *  MLPredictFiles("slides", "dem.tif;slope.tif;landuse.tif", "susceptibility.tif")   (rasters of any size)
 *  MLSave("slides", "slides.json"); MLLoad("slides", "slides.json"); MLInfo("slides")
 */

#include "fhml.h"
#include "fhparallel.h"
#include "../algorithms/rasteralgorithms/rasterize.h"
#include "../algorithms/rasteralgorithms/vectorwarp.h"
#include "fhscriptcall.h"

namespace fhmlapi
{

using namespace fhml;

inline std::vector<const GeoMapf *> MapsOf(const CScriptArray * a)
{
    std::vector<const GeoMapf *> v;
    if(a) for(asUINT i = 0; i < a->GetSize(); i++) v.push_back(*(const GeoMapf * const *)(a->At(i)));
    return v;
}

inline bool SameGrid(const std::vector<const GeoMapf *> & m, const GeoMapf * like, std::string & err)
{
    for(size_t i = 0; i < m.size(); i++)
    {
        if(m[i] == nullptr || m[i]->nrRows() != like->nrRows() || m[i]->nrCols() != like->nrCols())
        {
            err = "The maps must have the same rows and columns (predictor " + std::to_string(i + 1) + " differs)";
            return false;
        }
    }
    return true;
}

inline std::vector<std::string> Names(const std::map<std::string,std::string> & o, size_t n)
{
    std::vector<std::string> names = o.count("names")? fhpar::SplitList(o.at("names")) : std::vector<std::string>();
    for(size_t k = names.size(); k < n; k++) names.push_back("x" + std::to_string(k + 1));
    names.resize(n);
    return names;
}

// labels from points or polygons on the grid of a map: an attribute, or presence (1) with random absences (0)
inline GeoMapf * LabelsFrom(const GeoMapf * like, ShapeFile * s, const std::string & attribute, const std::map<std::string,std::string> & o, std::string & err)
{
    GeoMapf * lab = like->GetCopy();
    for(int r = 0; r < lab->nrRows(); r++) for(int c = 0; c < lab->nrCols(); c++) pcr::setMV(lab->data[r][c]);
    if(s == nullptr || s->GetFeatureCount() == 0) { err = "No samples"; delete lab; return nullptr; }
    if(!attribute.empty())
    {
        Rasterize(lab,s,attribute,false,1.0f,false,true,false,true);
        return lab;
    }
    Rasterize(lab,s,"",true,1.0f,false,true,false,true);
    //(absences at random cells that are not presences, apart from them)
    double ratio = fhml::OptNum(o,"absences",1.0);
    int buffer = (int)(fhml::OptNum(o,"absence_buffer",2));
    std::vector<std::pair<int,int>> pres, cand;
    for(int r = 0; r < lab->nrRows(); r++) for(int c = 0; c < lab->nrCols(); c++) if(!pcr::isMV(lab->data[r][c]) && lab->data[r][c] > 0) pres.push_back({r,c});
    std::vector<char> nearby((size_t)(lab->nrRows()) * (size_t)(lab->nrCols()),0);
    for(auto & p : pres) for(int a = -buffer; a <= buffer; a++) for(int b = -buffer; b <= buffer; b++)
    {
        int rr = p.first + a, cc = p.second + b;
        if(rr >= 0 && cc >= 0 && rr < lab->nrRows() && cc < lab->nrCols()) nearby[(size_t)(rr) * (size_t)(lab->nrCols()) + (size_t)(cc)] = 1;
    }
    for(int r = 0; r < lab->nrRows(); r++) for(int c = 0; c < lab->nrCols(); c++) if(!nearby[(size_t)(r) * (size_t)(lab->nrCols()) + (size_t)(c)] && !pcr::isMV(like->data[r][c])) cand.push_back({r,c});
    std::mt19937 rng((unsigned)(fhml::OptNum(o,"seed",1)));
    std::shuffle(cand.begin(),cand.end(),rng);
    size_t na = std::min(cand.size(),(size_t)(std::ceil(ratio * pres.size())));
    for(size_t i = 0; i < na; i++) lab->data[cand[i].first][cand[i].second] = 0.0f;
    return lab;
}

inline std::string TrainWith(const std::string & name, const std::string & kind, const std::vector<const GeoMapf *> & pred, const GeoMapf * labels,
                             const std::string & options, std::string & err, const std::function<void(double,const std::string &)> & progress)
{
    std::map<std::string,std::string> o = fhpar::Options(options);
    if(pred.empty()) { err = "No predictors"; return ""; }
    if(!SameGrid(pred,labels,err)) return "";
    Data d = SampleMaps(pred,labels,(size_t)(OptNum(o,"samples",50000)),(int)(OptNum(o,"block",50)),(unsigned)(OptNum(o,"seed",1)));
    std::string ts = o.count("task")? o["task"] : "auto";
    Task task = ts == "auto"? GuessTask(d.y) : TaskFrom(ts);
    TrainResult tr;
    if(!Train(name,kind,d,task,Names(o,pred.size()),o,tr,err,progress)) return "";
    return tr.report;
}

inline std::string MLTrain(const std::string & name, const std::string & kind, const CScriptArray * predictors, const GeoMapf & labels, const std::string & options)
{
    std::string err;
    std::string rep = TrainWith(name,kind,MapsOf(predictors),&labels,options,err,nullptr);
    if(!err.empty()) { ScriptSetException("MLTrain: " + err); return ""; }
    AS_PRINT_STRING(rep);
    return rep;
}

inline std::string MLTrainSamples(const std::string & name, const std::string & kind, const CScriptArray * predictors, ShapeFile & samples, const std::string & attribute, const std::string & options)
{
    std::vector<const GeoMapf *> p = MapsOf(predictors);
    std::string err;
    if(p.empty()) { ScriptSetException("MLTrainSamples: no predictors"); return ""; }
    GeoMapf * lab = LabelsFrom(p[0],&samples,attribute,fhpar::Options(options),err);
    if(lab == nullptr) { ScriptSetException("MLTrainSamples: " + err); return ""; }
    std::string rep = TrainWith(name,kind,p,lab,options,err,nullptr);
    delete lab;
    if(!err.empty()) { ScriptSetException("MLTrainSamples: " + err); return ""; }
    AS_PRINT_STRING(rep);
    return rep;
}

inline std::shared_ptr<Model> Find(const std::string & name, std::string & err)
{
    std::lock_guard<std::mutex> lock(ModelsMutex());
    auto it = Models().find(name);
    if(it == Models().end()) { err = "No model " + name + " (MLTrain or MLLoad first)"; return nullptr; }
    return it->second.model;
}

inline GeoMapf * MLPredict(const std::string & name, const CScriptArray * predictors, const std::string & output, int cls)
{
    std::string err;
    std::shared_ptr<Model> m = Find(name,err);
    std::vector<const GeoMapf *> p = MapsOf(predictors);
    if(m && p.size() != m->features.size()) err = "The model has " + std::to_string(m->features.size()) + " predictors, " + std::to_string(p.size()) + " maps were given";
    if(err.empty() && !p.empty()) SameGrid(p,p[0],err);
    if(!err.empty() || p.empty()) { ScriptSetException("MLPredict: " + (err.empty()? std::string("no maps") : err)); return nullptr; }
    return PredictMaps(*m,p,output,cls);
}

inline std::string MLPredictFiles(const std::string & name, const std::string & inputs, const std::string & output, const std::string & options)
{
    std::string err;
    std::shared_ptr<Model> m = Find(name,err);
    std::map<std::string,std::string> o = fhpar::Options(options);
    std::vector<std::string> files = fhpar::SplitList(inputs,';');
    if(m && files.size() != m->features.size()) err = "The model has " + std::to_string(m->features.size()) + " predictors, " + std::to_string(files.size()) + " files were given";
    if(!err.empty()) { ScriptSetException("MLPredictFiles: " + err); return ""; }
    std::string out = o.count("output")? o["output"] : "";
    int cls = o.count("class")? std::atoi(o["class"].c_str()) : 0;
    bool ok = fhpar::BlockProcess(files,output,o,[&](const std::vector<GeoMapf *> & maps)
    {
        std::vector<const GeoMapf *> p(maps.begin(),maps.end());
        return PredictMaps(*m,p,out,cls);
    },err);
    if(!ok) { ScriptSetException("MLPredictFiles: " + err); return ""; }
    return output;
}

inline bool MLSave(const std::string & name, const std::string & file)
{
    std::lock_guard<std::mutex> lock(ModelsMutex());
    auto it = Models().find(name);
    if(it == Models().end()) { ScriptSetException("MLSave: no model " + name); return false; }
    std::ofstream f(file);
    f << Save(it->second).dump();
    return (bool)(f);
}

inline bool MLLoad(const std::string & name, const std::string & file)
{
    std::ifstream f(file);
    if(!f) { ScriptSetException("MLLoad: could not read " + file); return false; }
    Entry e;
    std::string err;
    try
    {
        json j = json::parse(f);
        if(!Load(j,e,err)) { ScriptSetException("MLLoad: " + err); return false; }
    }catch(const std::exception & ex)
    {
        ScriptSetException(std::string("MLLoad: ") + ex.what());
        return false;
    }
    std::lock_guard<std::mutex> lock(ModelsMutex());
    Models()[name] = e;
    return true;
}

inline std::string MLInfo(const std::string & name)
{
    std::lock_guard<std::mutex> lock(ModelsMutex());
    auto it = Models().find(name);
    if(it == Models().end()) return "No model " + name;
    std::string s = it->second.report;
    if(s.empty()) s = it->second.model->Kind() + " (" + TaskName(it->second.model->task) + ")\n";
    return s;
}

inline CScriptArray * MLModels()
{
    std::vector<std::string> v;
    std::lock_guard<std::mutex> lock(ModelsMutex());
    for(const auto & kv : Models()) v.push_back(kv.first);
    return ScriptStringArray(v);
}

// maps of data names (comma separated) for the tools
inline std::vector<const GeoMapf *> MapsByName(const std::string & names, std::vector<std::string> & labels, std::string & err)
{
    std::vector<const GeoMapf *> v;
    for(const std::string & n : fhpar::SplitList(names))
    {
        std::shared_ptr<DataItem> it = GetDataCatalog().Find(n);
        const GeoMapf * m = it? it->As<GeoMapf>() : nullptr;
        if(m == nullptr) { err = "No map " + n + " in the data"; return {}; }
        v.push_back(m);
        labels.push_back(n);
    }
    return v;
}

} // namespace fhmlapi

// (defined in fhmltools.cpp: the tools are registered in one file, not compiled in every file that includes
// this one)
void FHRegisterMLTools();

inline void FHRegisterMLScripting(const FHScriptReg & reg)
{
    using namespace fhmlapi;
    reg("string MLTrain(const string &in name, const string &in model, const array<Map@> &in predictors, const Map &in labels, const string &in options = \"\")",FH_SCRIPT_PTR_FUNCTION(MLTrain),"Machine learning","Trains a model (glm, forest, boost, mlp) on predictor maps and a map of labels (missing: not used); returns the report of the spatial block cross validation and the importance of the predictors. options: names=a,b,c, task=auto|binary|classes|regression|count, samples, folds, block (cells), seed, trees, depth, mtry, min_leaf, rate, lambda, subsample, hidden=32,16, epochs, batch.");
    reg("string MLTrainSamples(const string &in name, const string &in model, const array<Map@> &in predictors, const Shapes &in samples, const string &in attribute = \"\", const string &in options = \"\")",FH_SCRIPT_PTR_FUNCTION(MLTrainSamples),"Machine learning","Trains a model on points or polygons: an attribute is the label; without an attribute they are presences, with random absences (options absences=1 (ratio), absence_buffer=2 cells).");
    reg("Map@+ MLPredict(const string &in name, const array<Map@> &in predictors, const string &in output = \"\", int cls = 0)",FH_SCRIPT_PTR_FUNCTION(MLPredict),"Machine learning","A map of a model: the probability (yes/no; output=class for 0/1), the class (classes; output=probability with cls for the probability of a class) or the value.");
    reg("string MLPredictFiles(const string &in name, const string &in inputs, const string &in output, const string &in options = \"\")",FH_SCRIPT_PTR_FUNCTION(MLPredictFiles),"Machine learning","Predicts for rasters of any size (files separated by ;, in the order of training, warped to the first) block by block into a GeoTIFF/COG: options block, threads, cog, compress, output, class.");
    reg("bool MLSave(const string &in name, const string &in file)",FH_SCRIPT_PTR_FUNCTION(MLSave),"Machine learning","Saves a model as JSON.");
    reg("bool MLLoad(const string &in name, const string &in file)",FH_SCRIPT_PTR_FUNCTION(MLLoad),"Machine learning","Reads a model from JSON and keeps it by a name.");
    reg("string MLInfo(const string &in name)",FH_SCRIPT_PTR_FUNCTION(MLInfo),"Machine learning","The report of a model: scores of the cross validation, importance, coefficients (glm).");
    reg("array<string>@ MLModels()",FH_SCRIPT_PTR_FUNCTION(MLModels),"Machine learning","The names of the models of this session.");
}

#endif // FHMLTOOLS_H
