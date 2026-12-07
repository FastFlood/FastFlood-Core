// The registration of the tools of fhimagerytools.h: compiled once here, not again in every file that includes the header.
#include "../algorithms/rasteralgorithms/derivatives.h"
#include "../algorithms/rasteralgorithms/distancefield.h"
#include "../common/registry/toolregistry.h"
#include "../common/registry/clitools.h"
#include "fhdatasources.h"
#include "fhimagerytools.h"

void FHRegisterImageryTools()
{
    using namespace fhgis;
    const std::string cat = "Imagery";
    Add("VegetationIndex","Vegetation and water index",cat,"An index of the reflectance of bands (as i.vi): ndvi, evi, evi2, savi, msavi (vegetation), ndwi, mndwi (open water), nbr (burned areas), ndbi (built up), ndmi (moisture), gndvi, ndre (red edge), arvi, bsi (bare soil). For Sentinel-2: blue B02, green B03, red B04, red edge B05, nir B08, swir1 B11, swir2 B12. Values of Sentinel-2 L2A (0 to 10000) are scaled automatically.",
        {"ndvi","vegetation index","i.vi","ndwi","nbr","sentinel-2","landsat","water","burn"},
        {ParamChoice("index","The index",{"ndvi","evi","evi2","savi","msavi","ndwi","mndwi","nbr","ndbi","ndmi","gndvi","ndre","arvi","bsi"},"ndvi"),ParamData("red","Red band","Map",true),ParamData("nir","Near infrared band","Map",true),ParamData("blue","Blue band","Map",true),ParamData("green","Green band","Map",true),
         ParamData("swir1","Short wave infrared band (1.6 µm)","Map",true),ParamData("swir2","Short wave infrared band (2.2 µm)","Map",true),ParamData("rededge","Red edge band","Map",true),ParamNumber("scale","Multiplies the bands (0: automatic)",0.0,0.0,1e6),ParamNumber("soil","The soil factor L of savi",0.5,0.0,1.0)},
        {ToolOutput("index","Map","The index")},
        [](ToolContext & ctx)
        {
            std::string err;
            auto m = [&](const char * n) { return ctx.args.GetData<GeoMapf>(n); };
            GeoMapf * res = fhimg::Index(ctx.args.GetText("index","ndvi"),m("red"),m("nir"),m("blue"),m("green"),m("swir1"),m("swir2"),m("rededge"),ctx.args.GetNumber("scale",0.0),ctx.args.GetNumber("soil",0.5),err);
            if(res == nullptr) { ctx.error = err; return false; }
            ctx.Output(res,ctx.args.GetText("index","ndvi"),"Index " + ctx.args.GetText("index","ndvi"),"VegetationIndex");
            return true;
        });
    Add("KMeansClusters","Unsupervised classes (k-means)",cat,"Groups the cells into classes of similar values of the bands (k-means with the seeds of k-means++ on a sample; as i.cluster), ordered by the first band. The report gives the centres.",
        {"k-means","clustering","unsupervised","classification","i.cluster","land cover"},
        {ParamText("bands","The bands (names of maps, separated by commas)",""),ParamInteger("classes","Number of classes",5,1,255),ParamInteger("iterations","Iterations at most",50,1,1000),ParamInteger("sample","Cells for the seeds (0: all)",20000,0,100000000),ParamInteger("seed","Random seed",1,0,1000000),ParamBool("standardize","Bands in units of their spread",true)},
        {ToolOutput("classes","Map","The classes")},
        [](ToolContext & ctx)
        {
            std::string err;
            std::vector<const GeoMapf *> b = MapsOfNames(ctx.args.GetText("bands",""),err);
            fhimg::Pixels p;
            if(!err.empty() || !fhimg::PixelsOf(b,ctx.args.GetBool("standardize",true),p,err)) { ctx.error = err; return false; }
            std::vector<std::vector<double>> centers;
            double inertia = 0;
            std::vector<int> cls = fhimg::KMeans(p,(int)(ctx.args.GetNumber("classes",5)),(int)(ctx.args.GetNumber("iterations",50)),(size_t)(ctx.args.GetNumber("sample",20000)),(unsigned)(ctx.args.GetNumber("seed",1)),centers,inertia);
            ctx.Output(fhimg::ToMap(b[0],p,cls),"classes","K-means classes","KMeansClusters");
            std::ostringstream o;
            for(size_t k = 0; k < centers.size(); k++) { o << "class " << k + 1 << ":"; for(size_t j = 0; j < centers[k].size(); j++) o << " " << (ctx.args.GetBool("standardize",true)? centers[k][j] * p.sd[j] + p.mean[j] : centers[k][j]); o << "\n"; }
            o << "within sum of squares " << inertia << "\n";
            ctx.result_text = o.str();
            return true;
        });
    Add("MaximumLikelihood","Supervised classes (maximum likelihood)",cat,"Classes from training areas (as i.maxlik): every class of the training map (codes > 0) is a Gaussian of the bands; every cell gets the class with the highest likelihood (with the share of the class in the training as prior) and the posterior probability of it.",
        {"maximum likelihood","supervised","classification","i.maxlik","training","land cover"},
        {ParamText("bands","The bands (names of maps, separated by commas)",""),ParamData("training","Training areas: class codes > 0, other cells missing or 0","Map")},
        {ToolOutput("classes","Map","The classes"),ToolOutput("probability","Map","Posterior probability")},
        [](ToolContext & ctx)
        {
            std::string err;
            std::vector<const GeoMapf *> b = MapsOfNames(ctx.args.GetText("bands",""),err);
            GeoMapf * tr = NeedMap(ctx,"training","training map");
            if(tr == nullptr) return false;
            fhimg::Pixels p;
            if(!err.empty() || !fhimg::PixelsOf(b,true,p,err)) { ctx.error = err; return false; }
            if(!SameGrid(tr,b[0])) { ctx.error = "The training map needs the rows and columns of the bands"; return false; }
            std::vector<int> lab(p.x.size(),0);
            for(size_t i = 0; i < p.x.size(); i++) { float v = tr->data[p.cell[i] / tr->nrCols()][p.cell[i] % tr->nrCols()]; lab[i] = IsMV(v) || v <= 0? 0 : (int)(std::lround(v)); }
            std::vector<int> cls, codes;
            std::vector<float> post;
            if(!fhimg::MaxLikelihood(p,lab,cls,post,codes,err)) { ctx.error = err; return false; }
            ctx.Output(fhimg::ToMap(b[0],p,cls),"classes","Maximum likelihood classes","MaximumLikelihood");
            ctx.Output(fhimg::ToMapF(b[0],p,post),"probability","Posterior probability of the class","MaximumLikelihood");
            //(the agreement with the training cells)
            size_t ok = 0, n = 0;
            for(size_t i = 0; i < lab.size(); i++) if(lab[i] > 0) { n++; if(cls[i] == lab[i]) ok++; }
            ctx.result_text = "training cells classified as their class: " + std::to_string(n? 100.0 * ok / n : 0.0) + "%";
            return true;
        });
    Add("PrincipalComponents","Principal components",cat,"The principal components of bands (as i.pca): new bands that are not correlated, ordered by the variance they explain (in the report, with the loadings of the bands). Standardized: on the correlations (bands of different units).",
        {"pca","principal components","i.pca","decorrelation","dimension reduction","bands"},
        {ParamText("bands","The bands (names of maps, separated by commas)",""),ParamInteger("components","Number of components",3,1,1000),ParamBool("standardize","On the correlations (else the covariances)",true)},
        {ToolOutput("pc","Map","The first component (all as outputs)")},
        [](ToolContext & ctx)
        {
            std::string err, rep;
            std::vector<const GeoMapf *> b = MapsOfNames(ctx.args.GetText("bands",""),err);
            if(!err.empty()) { ctx.error = err; return false; }
            std::vector<GeoMapf *> pc = fhimg::Pca(b,(int)(ctx.args.GetNumber("components",3)),ctx.args.GetBool("standardize",true),rep,err);
            if(pc.empty()) { ctx.error = err; return false; }
            for(size_t k = 0; k < pc.size(); k++) ctx.Output(pc[k],"pc" + std::to_string(k + 1),"Principal component " + std::to_string(k + 1),"PrincipalComponents");
            ctx.result_text = rep;
            return true;
        });
    Add("Segmentation","Segmentation into objects",cat,"Objects of similar neighbouring cells (as i.segment): every cell starts as an object, objects merge with their most similar neighbour while both are each other's best match and the difference of their means (in units of the spread of the bands) is below the threshold; objects smaller than min_size join their most similar neighbour. For object based classification.",
        {"segmentation","objects","region growing","i.segment","obia","superpixels"},
        {ParamText("bands","The bands (names of maps, separated by commas)",""),ParamNumber("threshold","Largest difference of objects that merge (standardized)",0.1,0.0,100.0),ParamInteger("min_size","Smallest object (cells)",5,1,100000000),ParamInteger("passes","Merge passes at most",100,1,10000)},
        {ToolOutput("segments","Map","Object ids")},
        [](ToolContext & ctx)
        {
            std::string err;
            std::vector<const GeoMapf *> b = MapsOfNames(ctx.args.GetText("bands",""),err);
            fhimg::Pixels p;
            if(!err.empty() || !fhimg::PixelsOf(b,true,p,err)) { ctx.error = err; return false; }
            int count = 0;
            std::vector<int> s = fhimg::Segment(p,b[0]->nrRows(),b[0]->nrCols(),ctx.args.GetNumber("threshold",0.1),(int)(ctx.args.GetNumber("min_size",5)),(int)(ctx.args.GetNumber("passes",100)),count);
            ctx.Output(fhimg::ToMap(b[0],p,s),"segments","Segments","Segmentation");
            ctx.result_text = std::to_string(count) + " objects";
            return true;
        });
}
