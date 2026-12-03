// The registration of the tools of fhtorch.h: compiled once here, not again in every file that includes the header.
#include "../algorithms/rasteralgorithms/derivatives.h"
#include "../algorithms/rasteralgorithms/distancefield.h"
#include "../common/registry/toolregistry.h"
#include "../common/registry/clitools.h"
#include "fhdatasources.h"
#include "fhtorch.h"

void FHRegisterTorchTools()
{
    if(GetToolRegistry().Find("TorchTrain") != nullptr) return;
    ToolInfo t;
    t.id = "TorchTrain";
    t.name = "Train a deep learning model (PyTorch)";
    t.category = "Statistics/Machine learning";
    t.origin = "C++";
    t.description = "Trains a convolutional network on a dataset of patches (TorchDataset) with the Python and PyTorch of this computer (found automatically; see TorchInfo). Architectures: unet, resunet, fcn, pixel (and your own in fh_torch.py in the folder). Runs on the GPU of PyTorch when there is one.";
    t.keywords = {"deep learning","pytorch","torch","unet","cnn","neural network","segmentation","train","gpu"};
    t.params.push_back(ParamText("folder","The folder of the dataset",""));
    t.params.push_back(ParamChoice("arch","Architecture",{"unet","resunet","fcn","pixel"},"unet"));
    t.params.push_back(ParamInteger("epochs","Epochs",50,1,100000));
    t.params.push_back(ParamInteger("batch","Patches per batch",16,1,4096));
    t.params.push_back(ParamNumber("rate","Learning rate",0.001,1e-7,10.0));
    t.params.push_back(ParamInteger("base","Channels of the first level",32,4,1024));
    t.params.push_back(ParamInteger("depth","Levels (unet) or layers",4,1,10));
    t.params.push_back(ParamChoice("device","Device",{"auto","cuda","mps","cpu"},"auto"));
    t.run = [](ToolContext & ctx) -> bool
    {
        std::map<std::string,std::string> o;
        for(const char * k : {"arch","device"}) o[k] = ctx.args.GetText(k,"");
        for(const char * k : {"epochs","batch","base","depth"}) o[k] = std::to_string((int)(ctx.args.GetNumber(k,1)));
        o["rate"] = std::to_string(ctx.args.GetNumber("rate",0.001));
        std::string err;
        std::string r = fhtorch::Train(ctx.args.GetText("folder",""),o,err,[&ctx](double f, const std::string & s){ ctx.Progress(f,s); ctx.Log(s); },[&ctx](){ return ctx.Cancelled(); });
        if(r.empty()) { ctx.error = err; return false; }
        ctx.result_text = r;
        return true;
    };
    GetToolRegistry().Register(t);
}
