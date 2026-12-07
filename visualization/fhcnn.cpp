// The registration of the tools of fhcnn.h: compiled once here, not again in every file that includes the header.
#include "../algorithms/rasteralgorithms/derivatives.h"
#include "../algorithms/rasteralgorithms/distancefield.h"
#include "../common/registry/toolregistry.h"
#include "../common/registry/clitools.h"
#include "fhdatasources.h"
#include "fhcnn.h"

void FHRegisterCnnTools()
{
    using namespace fhgis;
    const std::string cat = "Imagery";
    Add("ClassifyCNN","Classes from image patches (CNN)",cat,"Supervised classes with a convolutional neural network (MiniDNN): every cell is classified from the patch of bands around it (patch x patch cells), so that texture and shape count and not only the values of the cell; for land cover from aerial images, buildings, landslide scars or flooded areas. The network (a 3 x 3 convolution with a number of filters, 2 x 2 max pooling, a hidden layer, softmax) is trained with Adam on the cells of the training map (class codes > 0, at most per_class per class); the part test of them tests it (accuracy and kappa in the result). Outputs: the class of every cell with values in all bands, and its probability.",
        {"cnn","convolutional","neural network","deep learning","classification","supervised","land cover","patches","texture","minidnn"},
        {ParamText("bands","The bands (names of maps, separated by commas)",""),ParamData("training","Training areas: class codes > 0, other cells missing or 0","Map"),
         ParamInteger("patch","Size of the patches (cells, odd)",9,5,63),ParamInteger("filters","Filters of the convolution",8,1,128),ParamInteger("hidden","Neurons of the hidden layer",32,4,1024),
         ParamInteger("epochs","Passes over the training cells",20,1,1000),ParamInteger("per_class","At most this many training cells per class",2000,10,1000000),
         ParamNumber("rate","Learning rate (Adam)",0.002,1e-6,1.0),ParamNumber("test","Part of the training cells to test the network",0.2,0.0,0.9),ParamInteger("seed","Seed of the random numbers",1,1,1000000)},
        {ToolOutput("classes","Map","The classes"),ToolOutput("probability","Map","The probability of the class")},
        [](ToolContext & ctx)
        {
            std::string err;
            std::vector<const GeoMapf *> b = MapsOfNames(ctx.args.GetText("bands",""),err);
            if(!err.empty() || b.empty()) { ctx.error = err.empty()? "Give the bands (names of maps)" : err; return false; }
            GeoMapf * tr = NeedMap(ctx,"training","training map");
            if(tr == nullptr) return false;
            for(const GeoMapf * m : b) if(!SameGrid(m,b[0])) { ctx.error = "The bands need the same grid"; return false; }
            if(!SameGrid(tr,b[0])) { ctx.error = "The training map needs the grid of the bands"; return false; }
            fhcnn::Options o;
            o.patch = (int)(ctx.args.GetNumber("patch",9));
            o.filters = (int)(ctx.args.GetNumber("filters",8));
            o.hidden = (int)(ctx.args.GetNumber("hidden",32));
            o.epochs = (int)(ctx.args.GetNumber("epochs",20));
            o.per_class = (int)(ctx.args.GetNumber("per_class",2000));
            o.rate = ctx.args.GetNumber("rate",0.002);
            o.test = ctx.args.GetNumber("test",0.2);
            o.seed = (int)(ctx.args.GetNumber("seed",1));
            std::vector<int> cls;
            std::vector<float> prob;
            fhcnn::Result res;
            if(!fhcnn::Classify(b,tr,o,cls,prob,res,err)) { ctx.error = err; return false; }
            GeoMapf * cm = NewMV(b[0]), * pm = NewMV(b[0]);
            int C = b[0]->nrCols();
            for(size_t i = 0; i < cls.size(); i++)
            {
                if(cls[i] == 0) continue;
                cm->data[(int)(i / C)][(int)(i % C)] = (float)(cls[i]);
                pm->data[(int)(i / C)][(int)(i % C)] = prob[i];
            }
            char t[200];
            if(res.tested > 0) std::snprintf(t,sizeof(t),"%zu classes, %zu training cells; on %zu test cells: accuracy %.1f %%, kappa %.3f",res.codes.size(),res.train,res.tested,100.0 * res.accuracy,res.kappa);
            else std::snprintf(t,sizeof(t),"%zu classes, %zu training cells (none kept to test)",res.codes.size(),res.train);
            ctx.Log(t);
            ctx.result_text = t;
            ctx.Output(cm,"classes","Classes (CNN)","ClassifyCNN");
            ctx.Output(pm,"probability","Probability of the class (CNN)","ClassifyCNN");
            return true;
        });
}
