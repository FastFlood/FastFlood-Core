// The registration of the tools of fhimagefilters.h: compiled once here, not again in every file that includes the header.
#include "../algorithms/rasteralgorithms/derivatives.h"
#include "../algorithms/rasteralgorithms/distancefield.h"
#include "../common/registry/toolregistry.h"
#include "../common/registry/clitools.h"
#include "fhdatasources.h"
#include "fhimagefilters.h"

void FHRegisterImageFilterTools()
{
    using namespace fhgis;
    using namespace fhfilt;
    const std::string cf = "Imagery/Filters", cm = "Imagery/Morphology", ce = "Imagery/Edges and detection", cs = "Imagery/Segmentation";
    auto one = [](ToolContext & ctx, GeoMapf *& m, Grid & g) { m = NeedMap(ctx,"map","map"); if(m == nullptr) return false; g = FromMap(m); return true; };

    //any tool of one map on every band of an image: the multi-band version of the filters, inpainting, morphology, ...
    Add("ApplyToBands","Apply a tool to every band",cf,"Runs a tool of one map on every band of an image (the red, green, blue and alpha of a photo or a satellite image, or any list of maps) with the same settings, and gives the results as the bands of a new image, shown in its colors: the multi-band version of every filter, inpainting, morphology or other tool of one map. image: an image in the data catalog (its bands are there as maps, as an image file is opened); or bands: the names of the maps. band_param: the parameter of the tool that gets the band (empty: its first map); args: the other values (name=value | name=value; in a script the arguments of RunTool are already separated by ;). In a form, the same runs with All bands of the image.",
        {"bands","multiband","multi-band","rgb","color","image","per band","apply","each band","photo"},
        {ParamText("tool","The tool (its id, for example GaussianBlur)",""),ParamText("image","The image (its name in the data catalog)",""),ParamText("bands","Or the bands (names of maps, in order)",""),
         ParamText("band_param","The parameter that gets the band (empty: the first map)",""),ParamText("args","The other values of the tool (name=value | name=value) (optional)","")},
        {},
        [](ToolContext & ctx)
        {
            const ToolInfo * t = GetToolRegistry().Find(ctx.args.GetText("tool",""));
            if(t == nullptr || !t->run) { ctx.error = "No tool " + ctx.args.GetText("tool",""); return false; }
            //the bands: of the image (by their meta), or the list
            std::vector<std::shared_ptr<DataItem>> bands;
            std::string image = ctx.args.GetText("image","");
            if(!image.empty())
            {
                for(const auto & it : GetDataCatalog().Items()) if(it && it->GetMeta("image","") == image && it->As<GeoMapf>()) bands.push_back(it);
                std::sort(bands.begin(),bands.end(),[](const auto & a, const auto & b) { return std::atoi(a->GetMeta("band","0").c_str()) < std::atoi(b->GetMeta("band","0").c_str()); });
            }
            for(const std::string & n : fhstream::Split(ctx.args.GetText("bands",""),','))
            {
                std::shared_ptr<DataItem> it = GetDataCatalog().Find(fhstream::Trim(n));
                if(it && it->As<GeoMapf>()) bands.push_back(it);
            }
            if(bands.empty()) { ctx.error = "No bands: give an image or the names of maps"; return false; }
            //the parameter of the band
            std::string bp = ctx.args.GetText("band_param","");
            if(bp.empty()) for(const ToolParam & p : t->params) if(p.type == ParamType::Data && p.data_type == "Map") { bp = p.name; break; }
            if(bp.empty() || t->Param(bp) == nullptr) { ctx.error = "The tool " + t->id + " has no map parameter " + bp; return false; }
            //the other values
            ToolArgs base;
            std::string argtext = ctx.args.GetText("args","");
            for(const std::string & kv : fhstream::Split(argtext,argtext.find('|') != std::string::npos? '|' : ';'))
            {
                size_t e = kv.find('=');
                if(e == std::string::npos) continue;
                base.Set(fhstream::Trim(kv.substr(0,e)),fhstream::Trim(kv.substr(e + 1)));
            }
            std::string group = t->id + " of " + (image.empty()? bands[0]->Name() : image);
            std::string range = bands[0]->GetMeta("range","");
            for(size_t b = 0; b < bands.size(); b++)
            {
                ctx.Progress((double)(b) / bands.size(),"Band " + std::to_string(b + 1) + " of " + std::to_string(bands.size()));
                ToolContext inner;
                inner.args = base;
                inner.args.Set(bp,bands[b]);
                inner.add_to_catalog = false;
                t->ApplyDefaults(inner.args);
                std::string verr = t->Validate(inner.args);
                if(!verr.empty()) { ctx.error = verr; return false; }
                bool ok = false;
                try { ok = t->run(inner); } catch(const std::exception & e) { inner.error = e.what(); }
                if(!ok) { ctx.error = "Band " + std::to_string(b + 1) + ": " + (inner.error.empty()? std::string("failed") : inner.error); return false; }
                //(its first map is the band of the result; the other outputs as they are)
                bool first = true;
                for(const auto & o : inner.Outputs())
                {
                    if(!o) continue;
                    if(first && o->Kind() == DataKind::Raster)
                    {
                        first = false;
                        o->SetName(GetDataCatalog().UniqueName(group + " band " + std::to_string(b + 1)));
                        o->SetMeta("image",group);
                        o->SetMeta("band",std::to_string(b + 1));
                        if(!range.empty()) o->SetMeta("range",range);
                    }else
                    {
                        o->SetName(GetDataCatalog().UniqueName(o->Name() + " band " + std::to_string(b + 1)));
                    }
                    ctx.AddOutput(o);
                }
                if(ctx.Cancelled()) return false;
            }
            ctx.result_text = std::to_string(bands.size()) + " bands";
            return true;
        });

    Add("BoxFilter","Box filter",cf,"The mean of a square window of (2 radius + 1) cells (running sums: any radius at the same cost). Missing cells are left out of the mean and stay missing.",
        {"box","mean","average","blur","smooth","filter","boxfilter"},
        {ParamData("map","The map","Map"),ParamInteger("radius","Half the width of the window (cells)",1,1,10000),ParamChoice("gpu","Where it runs: off (CPU, exact at the edges of the map), auto (the GPU when there is one, else all cores), on",{"off","auto","on"},"off")},
        {ToolOutput("filtered","Map","The mean in the window")},
        [one](ToolContext & ctx) { GeoMapf * m; Grid g; if(!one(ctx,m,g)) return false; int r = (int)(ctx.args.GetNumber("radius",1));
            std::string gpu = ctx.args.GetText("gpu","off");
            if(gpu != "off") { std::string err; GeoMapf * k = KernelBox(m,r,gpu,err); if(!k) { ctx.error = err; return false; } ctx.Output(k,"filtered","Box filter","BoxFilter"); return true; }
            Grid o = BoxMean(g,r,r); KeepMissing(o,g); ctx.Output(ToMap(o,m),"filtered","Box filter","BoxFilter"); return true; });
    Add("GaussianBlur","Gaussian blur",cf,"A convolution with a Gaussian of a standard deviation in cells (separable: a row and a column pass, vectorized); weights normalized over the cells with a value.",
        {"gaussian","blur","smooth","filter","convolution","gaussianblur"},
        {ParamData("map","The map","Map"),ParamNumber("sigma","Standard deviation (cells)",2.0,0.1,1000.0,"cells"),ParamChoice("gpu","Where it runs: off (CPU, exact at the edges of the map), auto (the GPU when there is one, else all cores), on",{"off","auto","on"},"off")},
        {ToolOutput("blurred","Map","The blurred map")},
        [one](ToolContext & ctx) { GeoMapf * m; Grid g; if(!one(ctx,m,g)) return false; double s = ctx.args.GetNumber("sigma",2.0);
            std::string gpu = ctx.args.GetText("gpu","off");
            if(gpu != "off") { std::string err; GeoMapf * k = KernelGaussian(m,s,gpu,err); if(!k) { ctx.error = err; return false; } ctx.Output(k,"blurred","Gaussian blur","GaussianBlur"); return true; }
            Grid o = Gaussian(g,s,s); KeepMissing(o,g); ctx.Output(ToMap(o,m),"blurred","Gaussian blur","GaussianBlur"); return true; });
    Add("MedianFilter","Median filter",cf,"The median of a square window: removes spikes and salt-and-pepper noise and keeps edges.",
        {"median","filter","despeckle","salt and pepper","noise","medianblur"},
        {ParamData("map","The map","Map"),ParamInteger("radius","Half the width of the window (cells)",1,1,50)},
        {ToolOutput("filtered","Map","The median in the window")},
        [one](ToolContext & ctx) { GeoMapf * m; Grid g; if(!one(ctx,m,g)) return false;
            Grid o = Median(g,(int)(ctx.args.GetNumber("radius",1))); KeepMissing(o,g); ctx.Output(ToMap(o,m),"filtered","Median filter","MedianFilter"); return true; });
    Add("BilateralFilter","Bilateral filter",cf,"Edge preserving smoothing: the weights fall with the distance (sigma_space, cells) and with the difference of the values (sigma_range, units of the map; 0: three times the noise of the map). Steps such as building edges and banks stay sharp.",
        {"bilateral","edge preserving","smooth","denoise","filter","bilateralfilter"},
        {ParamData("map","The map","Map"),ParamNumber("sigma_space","Standard deviation of the distance (cells)",3.0,0.3,100.0,"cells"),ParamNumber("sigma_range","Standard deviation of the differences (0: from the noise)",0.0,0.0,1e12),ParamInteger("radius","Half the width of the window (cells; 0: 2 sigma_space)",0,0,200),ParamChoice("gpu","Where it runs: off (CPU, exact at the edges of the map), auto (the GPU when there is one, else all cores), on",{"off","auto","on"},"off")},
        {ToolOutput("filtered","Map","The filtered map")},
        [one](ToolContext & ctx) { GeoMapf * m; Grid g; if(!one(ctx,m,g)) return false;
            double sr = ctx.args.GetNumber("sigma_range",0.0);
            if(sr <= 0) { sr = 3.0 * NoiseSigma(g); if(!(sr > 0)) sr = 1.0; ctx.Log("sigma_range " + std::to_string(sr)); }
            std::string gpu = ctx.args.GetText("gpu","off");
            if(gpu != "off")
            {
                double ss = ctx.args.GetNumber("sigma_space",3.0);
                int rr = (int)(ctx.args.GetNumber("radius",0));
                if(rr <= 0) rr = std::max(1,(int)(std::ceil(2.0 * ss)));
                std::string err; GeoMapf * k = KernelBilateral(m,ss,sr,rr,gpu,err); if(!k) { ctx.error = err; return false; }
                ctx.Output(k,"filtered","Bilateral filter","BilateralFilter"); return true;
            }
            Grid o = Bilateral(g,ctx.args.GetNumber("sigma_space",3.0),sr,(int)(ctx.args.GetNumber("radius",0)));
            ctx.Output(ToMap(o,m),"filtered","Bilateral filter","BilateralFilter"); return true; });
    Add("GuidedFilter","Guided filter",cf,"Edge preserving smoothing (He et al.): in every window the result is a linear function of a guide map (the map itself when there is none). Fast for any radius; epsilon: how strongly it smooths (0: from the noise).",
        {"guided","edge preserving","smooth","filter","denoise"},
        {ParamData("map","The map","Map"),ParamData("guide","The guide (empty: the map itself)","Map",true),ParamInteger("radius","Half the width of the window (cells)",4,1,1000),ParamNumber("epsilon","Regularization (units of the guide squared; 0: from the noise)",0.0,0.0,1e12)},
        {ToolOutput("filtered","Map","The filtered map")},
        [one](ToolContext & ctx) { GeoMapf * m; Grid g; if(!one(ctx,m,g)) return false;
            GeoMapf * gm = ctx.args.GetData<GeoMapf>("guide");
            if(gm != nullptr && !SameGrid(gm,m)) { ctx.error = "The guide needs the rows and columns of the map"; return false; }
            Grid I = gm? FromMap(gm) : g;
            double eps = ctx.args.GetNumber("epsilon",0.0);
            if(eps <= 0) { double s = NoiseSigma(I); eps = std::max(1e-12,9.0 * s * s); }
            Grid o = Guided(g,I,(int)(ctx.args.GetNumber("radius",4)),eps);
            ctx.Output(ToMap(o,m),"filtered","Guided filter","GuidedFilter"); return true; });
    Add("AnisotropicDiffusion","Anisotropic diffusion",cf,"Smoothing that stops at edges (Perona-Malik): the values flow to their neighbours, little across steps larger than kappa (0: from the gradients). conduction exp keeps sharp edges, quadratic favours wide regions.",
        {"anisotropic","diffusion","perona","malik","edge preserving","denoise","smooth"},
        {ParamData("map","The map","Map"),ParamInteger("iterations","Iterations",20,1,10000),ParamNumber("kappa","The difference of an edge (0: from the gradients)",0.0,0.0,1e12),ParamNumber("lambda","Step (at most 0.25)",0.2,0.01,0.25),ParamChoice("conduction","Conduction",{"exp","quadratic"},"exp"),ParamChoice("gpu","Where it runs: off (CPU, exact at the edges of the map), auto (the GPU when there is one, else all cores), on",{"off","auto","on"},"off")},
        {ToolOutput("diffused","Map","The smoothed map")},
        [one](ToolContext & ctx) { GeoMapf * m; Grid g; if(!one(ctx,m,g)) return false;
            std::string gpu = ctx.args.GetText("gpu","off");
            if(gpu != "off")
            {
                double kappa = ctx.args.GetNumber("kappa",0.0);
                if(kappa <= 0)
                {
                    //(as on the CPU: from the median gradient)
                    std::vector<float> gr;
                    for(int r = 0; r + 1 < g.h; r++) for(int c = 0; c + 1 < g.w; c++) { float a = g.At(r,c), b = g.At(r,c + 1), d = g.At(r + 1,c); if(!std::isnan(a) && !std::isnan(b)) gr.push_back(std::fabs(b - a)); if(!std::isnan(a) && !std::isnan(d)) gr.push_back(std::fabs(d - a)); }
                    kappa = std::max(1e-6,1.4826 * Quantile(gr,0.5) * 2.0);
                }
                std::string err; GeoMapf * k = KernelDiffusion(m,(int)(ctx.args.GetNumber("iterations",20)),kappa,ctx.args.GetNumber("lambda",0.2),ctx.args.GetText("conduction","exp") != "quadratic",gpu,err);
                if(!k) { ctx.error = err; return false; }
                ctx.Output(k,"diffused","Anisotropic diffusion","AnisotropicDiffusion"); return true;
            }
            Grid o = AnisotropicDiffusion(g,(int)(ctx.args.GetNumber("iterations",20)),ctx.args.GetNumber("kappa",0.0),ctx.args.GetNumber("lambda",0.2),ctx.args.GetText("conduction","exp") != "quadratic");
            ctx.Output(ToMap(o,m),"diffused","Anisotropic diffusion","AnisotropicDiffusion"); return true; });
    Add("DenoiseNLMeans","Non-local means denoising",cf,"Removes noise and keeps texture (as fastNlMeansDenoising of OpenCV): every cell becomes a weighted mean of cells in a search window whose surrounding patch looks alike. With map2, map3 (or bands) the patches are compared over all bands at once and all are denoised (as fastNlMeansDenoisingColored). h: the strength (0: from the noise).",
        {"non-local means","nlmeans","denoise","noise","fastnlmeans","colored","texture"},
        {ParamData("map","The map (or the first band)","Map",true),ParamData("map2","A second band","Map",true),ParamData("map3","A third band","Map",true),ParamText("bands","Or the bands (names of maps, separated by commas)",""),
         ParamNumber("h","Strength (units of the map; 0: from the noise)",0.0,0.0,1e12),ParamInteger("template","Half the width of a patch (cells)",3,1,10),ParamInteger("search","Half the width of the search window (cells)",10,1,50)},
        {ToolOutput("denoised","Map","The denoised map"),ToolOutput("denoised2","Map","The second band"),ToolOutput("denoised3","Map","The third band")},
        [](ToolContext & ctx) { std::string err; std::vector<const GeoMapf *> b = BandsOf(ctx,err); if(!err.empty()) { ctx.error = err; return false; }
            std::vector<Grid> g = GridsOf(b);
            std::vector<Grid> o = NonLocalMeans(Ptrs(g),ctx.args.GetNumber("h",0.0),(int)(ctx.args.GetNumber("template",3)),(int)(ctx.args.GetNumber("search",10)));
            for(size_t i = 0; i < o.size(); i++) ctx.Output(ToMap(o[i],b[i]),i == 0? std::string("denoised") : "denoised" + std::to_string(i + 1),"Non-local means " + std::to_string(i + 1),"DenoiseNLMeans");
            return true; });
    Add("AddNoise","Add noise",cf,"Noise added to a map, to test filters: gaussian (standard deviation amount), uniform (-amount to amount) or salt_pepper (a part amount of the cells set to the lowest or highest value).",
        {"noise","random","test","salt and pepper","gaussian"},
        {ParamData("map","The map","Map"),ParamChoice("kind","The noise",{"gaussian","uniform","salt_pepper"},"gaussian"),ParamNumber("amount","Standard deviation, half range or part of the cells",1.0,0.0,1e12),ParamInteger("seed","Random seed",1,0,1000000000)},
        {ToolOutput("noisy","Map","The map with noise")},
        [one](ToolContext & ctx) { GeoMapf * m; Grid g; if(!one(ctx,m,g)) return false;
            Grid o = AddNoise(g,ctx.args.GetText("kind","gaussian"),ctx.args.GetNumber("amount",1.0),(unsigned)(ctx.args.GetNumber("seed",1)));
            ctx.Output(ToMap(o,m),"noisy","With noise","AddNoise"); return true; });

    //morphology
    auto morph = [](const std::string & id, const std::string & op) {
        return [id,op](ToolContext & ctx) {
            GeoMapf * m = NeedMap(ctx,"map","map"); if(m == nullptr) return false;
            std::string o = op.empty()? ctx.args.GetText("operation","dilate") : op;
            Grid r = Morphology(FromMap(m),o,(int)(ctx.args.GetNumber("radius",1)),ctx.args.GetText("shape","disk") != "square",(int)(ctx.args.GetNumber("iterations",1)));
            if(r.N() == 0) { ctx.error = "Unknown operation " + o; return false; }
            ctx.Output(ToMap(r,m),op.empty()? std::string("result") : op == "dilate"? std::string("dilated") : std::string("eroded"),"Morphology " + o,id);
            return true; };
    };
    std::vector<ToolParam> mp = {ParamData("map","The map","Map"),ParamInteger("radius","Radius of the structuring element (cells)",1,1,1000),ParamChoice("shape","Shape of the element",{"disk","square"},"disk"),ParamInteger("iterations","Times applied",1,1,100)};
    Add("Dilate","Dilate",cm,"The maximum within a disk or square around every cell (van Herk / Gil-Werman: a few comparisons per cell for any radius): bright objects grow, holes close.",
        {"dilate","dilation","maximum","morphology","grow"},mp,{ToolOutput("dilated","Map","The dilated map")},morph("Dilate","dilate"));
    Add("Erode","Erode",cm,"The minimum within a disk or square around every cell: bright objects shrink, specks disappear.",
        {"erode","erosion","minimum","morphology","shrink"},mp,{ToolOutput("eroded","Map","The eroded map")},morph("Erode","erode"));
    std::vector<ToolParam> mp2 = mp;
    mp2.insert(mp2.begin() + 1,ParamChoice("operation","The operation",{"dilate","erode","open","close","gradient","tophat","blackhat"},"open"));
    Add("Morphology","Morphology",cm,"Morphological operations: dilate, erode, open (erode then dilate: removes small bright objects), close (dilate then erode: fills small dark holes), gradient (dilate - erode: the edges), tophat (map - open: small bright objects) and blackhat (close - map: small dark objects).",
        {"morphology","open","close","tophat","blackhat","gradient","morphologyex"},mp2,{ToolOutput("result","Map","The result")},morph("Morphology",""));

    //edges and detection
    Add("EdgeDetection","Edge detection",ce,"The edges of a map: canny (thin edges, hysteresis between a low and a high threshold from the sensitivity), or the gradient of sobel, scharr, prewitt or the laplacian, with edges where it is among the strongest. The magnitude is per meter, the direction in degrees clockwise from the north (where the values rise).",
        {"edges","canny","sobel","scharr","prewitt","laplacian","gradient","edge detection"},
        {ParamData("map","The map","Map"),ParamChoice("method","The method",{"canny","sobel","scharr","prewitt","laplacian"},"canny"),ParamNumber("sensitivity","0: only the strongest edges, 1: many",0.5,0.0,1.0),ParamNumber("sigma","Smoothing before (cells; 0: none)",1.0,0.0,100.0,"cells"),
         ParamNumber("low","Low threshold of canny (per meter; 0: from the sensitivity)",0.0,0.0,1e12),ParamNumber("high","High threshold of canny (0: from the sensitivity)",0.0,0.0,1e12)},
        {ToolOutput("edges","Map","1 on an edge, 0 elsewhere"),ToolOutput("magnitude","Map","The gradient (or the laplacian)"),ToolOutput("direction","Map","Direction of the gradient (degrees)")},
        [](ToolContext & ctx) {
            GeoMapf * m = NeedMap(ctx,"map","map"); if(m == nullptr) return false;
            Grid g = FromMap(m);
            std::string me = ctx.args.GetText("method","canny");
            double s = ctx.args.GetNumber("sensitivity",0.5), sig = ctx.args.GetNumber("sigma",1.0), cx = CellX(m), cy = CellY(m);
            Grid mag, gx, gy, edges;
            if(me == "canny") edges = Canny(g,sig,s,ctx.args.GetNumber("low",0.0),ctx.args.GetNumber("high",0.0),cx,cy,&mag,&gx,&gy);
            else
            {
                Grid sm = sig > 0? Gaussian(g,sig,sig) : g;
                Gradient(sm,me == "laplacian"? std::string("sobel") : me,cx,cy,gx,gy);
                if(me == "laplacian") mag = Laplacian(sm,cx,cy);
                else { mag = Grid(g.w,g.h,NaNf); for(size_t i = 0; i < g.N(); i++) if(!std::isnan(gx.v[i])) mag.v[i] = std::hypot(gx.v[i],gy.v[i]); }
                Grid a = mag;
                for(float & x : a.v) x = std::fabs(x);
                double lo = 0, hi = 0;
                AutoThresholds(a,s,lo,hi);
                edges = Grid(g.w,g.h,0.0f);
                for(size_t i = 0; i < g.N(); i++) edges.v[i] = std::isnan(a.v[i])? NaNf : (a.v[i] >= hi? 1.0f : 0.0f);
            }
            //(the direction where there is a gradient: above a thousandth of the largest, not on rounding noise of flats)
            double gmax = 0;
            for(size_t i = 0; i < g.N(); i++) if(!std::isnan(gx.v[i])) gmax = std::max(gmax,std::hypot((double)(gx.v[i]),(double)(gy.v[i])));
            Grid dir(g.w,g.h,NaNf);
            for(size_t i = 0; i < g.N(); i++) if(!std::isnan(gx.v[i]) && std::hypot((double)(gx.v[i]),(double)(gy.v[i])) > 1e-3 * gmax) { double a = std::atan2(gx.v[i],gy.v[i]) * 180.0 / PI; dir.v[i] = (float)(a < 0? a + 360.0 : a); }
            KeepMissing(edges,g); KeepMissing(mag,g);
            ctx.Output(ToMap(edges,m),"edges","Edges (" + me + ")","EdgeDetection");
            ctx.Output(ToMap(mag,m),"magnitude","Gradient magnitude","EdgeDetection");
            ctx.Output(ToMap(dir,m),"direction","Gradient direction","EdgeDetection");
            return true; });

    auto edgesOf = [](ToolContext & ctx, GeoMapf * m, Grid & e, Grid * gx, Grid * gy) {
        Grid g = FromMap(m);
        double s = ctx.args.GetNumber("sensitivity",0.5), sig = ctx.args.GetNumber("sigma",1.0);
        if(IsBinary(g))
        {
            //(a map of 0 and 1: its cells are the edges; for the directions the gradient of the smoothed map)
            e = g;
            for(float & x : e.v) if(std::isnan(x)) x = 0;
            if(gx) { Grid sm = Gaussian(g,std::max(1.0,sig),std::max(1.0,sig)); Gradient(sm,"sobel",1.0,1.0,*gx,*gy); }
        }else
        {
            Grid mag;
            e = Canny(g,sig,s,0,0,1.0,1.0,&mag,gx,gy);
            for(float & x : e.v) if(std::isnan(x)) x = 0;
        }
    };
    auto lineLayer = [](GeoMapf * m, ShapeLayer *& l, std::vector<std::string> attrs) { return NewLayer(m->projectionstring(),attrs,l); };
    Add("DetectEdges","Detect edges as lines",ce,"The edges of a map (canny, or the cells of a map of 0 and 1) traced into lines and simplified (Douglas-Peucker, tolerance in cells). sensitivity: 0 only the strongest edges, 1 many.",
        {"edges","contours","trace","canny","vectorize","findcontours","lines"},
        {ParamData("map","The map","Map"),ParamNumber("sensitivity","0: only the strongest edges, 1: many",0.5,0.0,1.0),ParamNumber("sigma","Smoothing before (cells)",1.0,0.0,100.0,"cells"),
         ParamInteger("min_cells","The shortest edge (cells)",10,2,1000000),ParamNumber("tolerance","Simplification (cells)",1.0,0.0,1000.0,"cells")},
        {ToolOutput("edges","Shapes","The edges as lines (length_m)")},
        [edgesOf,lineLayer](ToolContext & ctx) {
            GeoMapf * m = NeedMap(ctx,"map","map"); if(m == nullptr) return false;
            Grid e; edgesOf(ctx,m,e,nullptr,nullptr);
            auto lines = TraceEdges(e,(int)(ctx.args.GetNumber("min_cells",10)),ctx.args.GetNumber("tolerance",1.0));
            ShapeLayer * l = nullptr;
            ShapeFile * o = lineLayer(m,l,{"length_m"});
            for(auto & ln : lines)
            {
                Path p;
                for(auto & q : ln) p.push_back(MapXY(m,q));
                int f = AddLine(l,p);
                if(f >= 0) l->SetFeatureAttribute(f,"length_m",PathLength(p));
            }
            ctx.Log(std::to_string(lines.size()) + " edges");
            ctx.Output(o,"edges","Edges","DetectEdges");
            return true; });
    Add("DetectLines","Detect straight lines",ce,"Straight line segments (a Hough transform, as HoughLinesP of OpenCV) in the edges of a map (canny), or in the cells of a map of 0 and 1 (for example rasterized roads). sensitivity: 0 only clear lines with many cells, 1 also short and weak ones; segments are split at gaps longer than max_gap.",
        {"hough","lines","straight","houghlines","segments","detection"},
        {ParamData("map","The map","Map"),ParamNumber("sensitivity","0: only clear lines, 1: also weak ones",0.5,0.0,1.0),ParamNumber("sigma","Smoothing before canny (cells)",1.0,0.0,100.0,"cells"),
         ParamNumber("min_length","The shortest segment (m; 0: 10 cells)",0.0,0.0,1e9,"m"),ParamNumber("max_gap","The largest gap in a segment (m; 0: 2 cells)",0.0,0.0,1e9,"m"),ParamInteger("max_lines","At most this many segments",200,1,100000)},
        {ToolOutput("lines","Shapes","The segments (length_m, angle: degrees clockwise from the north, votes)")},
        [edgesOf,lineLayer](ToolContext & ctx) {
            GeoMapf * m = NeedMap(ctx,"map","map"); if(m == nullptr) return false;
            Grid e; edgesOf(ctx,m,e,nullptr,nullptr);
            double cs = std::fabs(CellX(m));
            double minlen = ctx.args.GetNumber("min_length",0.0) > 0? ctx.args.GetNumber("min_length",0.0) / cs : 10.0;
            double gap = ctx.args.GetNumber("max_gap",0.0) > 0? ctx.args.GetNumber("max_gap",0.0) / cs : 2.0;
            double s = ctx.args.GetNumber("sensitivity",0.5);
            int votes = std::max(5,(int)((1.1 - s) * minlen));
            auto segs = HoughLines(e,votes,minlen,gap,(int)(ctx.args.GetNumber("max_lines",200)));
            ShapeLayer * l = nullptr;
            ShapeFile * o = lineLayer(m,l,{"length_m","angle","votes"});
            for(auto & sg : segs)
            {
                Path p = {MapXY(m,sg.a),MapXY(m,sg.b)};
                int f = AddLine(l,p);
                if(f < 0) continue;
                double ang = std::atan2(p[1].first - p[0].first,p[1].second - p[0].second) * 180.0 / PI;
                while(ang < 0) ang += 180.0;
                while(ang >= 180.0) ang -= 180.0;
                l->SetFeatureAttribute(f,"length_m",PathLength(p));
                l->SetFeatureAttribute(f,"angle",ang);
                l->SetFeatureAttribute(f,"votes",(double)(sg.votes));
            }
            ctx.Log(std::to_string(segs.size()) + " segments");
            ctx.Output(o,"lines","Straight lines","DetectLines");
            return true; });
    Add("DetectCircles","Detect circles",ce,"Circles (the Hough gradient method, as HoughCircles of OpenCV) in the edges of a map: every edge cell votes for centres along its gradient; a circle is kept when enough of its circumference has edge cells. sensitivity: 0 only complete circles, 1 also partial ones.",
        {"hough","circles","houghcircles","round","detection","ponds","tanks","craters"},
        {ParamData("map","The map","Map"),ParamNumber("sensitivity","0: only complete circles, 1: also partial ones",0.5,0.0,1.0),ParamNumber("sigma","Smoothing before canny (cells)",1.0,0.0,100.0,"cells"),
         ParamNumber("min_radius","Smallest radius (m; 0: 3 cells)",0.0,0.0,1e9,"m"),ParamNumber("max_radius","Largest radius (m; 0: 50 cells)",0.0,0.0,1e9,"m"),ParamInteger("max_circles","At most this many circles",50,1,10000)},
        {ToolOutput("circles","Shapes","The circles (x, y, radius_m, support: the part of the circle on edges)")},
        [edgesOf](ToolContext & ctx) {
            GeoMapf * m = NeedMap(ctx,"map","map"); if(m == nullptr) return false;
            Grid e, gx, gy; edgesOf(ctx,m,e,&gx,&gy);
            double cs = std::fabs(CellX(m));
            double rmin = ctx.args.GetNumber("min_radius",0.0) > 0? ctx.args.GetNumber("min_radius",0.0) / cs : 3.0;
            double rmax = ctx.args.GetNumber("max_radius",0.0) > 0? ctx.args.GetNumber("max_radius",0.0) / cs : 50.0;
            rmax = std::max(rmin + 1,std::min(rmax,0.5 * std::min(e.w,e.h)));
            double s = ctx.args.GetNumber("sensitivity",0.5);
            auto circles = HoughCircles(e,gx,gy,rmin,rmax,std::max(2.0,rmin),0.9 - 0.6 * s,(int)(ctx.args.GetNumber("max_circles",50)));
            ShapeLayer * l = nullptr;
            ShapeFile * o = NewLayer(m->projectionstring(),{"x","y","radius_m","support"},l);
            for(auto & c : circles)
            {
                Poly q;
                for(int k = 0; k <= 64; k++) { double a = 2 * PI * k / 64; q.outer.push_back(MapXY(m,{c.x + c.r * std::cos(a),c.y + c.r * std::sin(a)})); }
                int f = AddPolygon(l,q);
                if(f < 0) continue;
                XY ctr = MapXY(m,{c.x,c.y});
                l->SetFeatureAttribute(f,"x",ctr.first); l->SetFeatureAttribute(f,"y",ctr.second);
                l->SetFeatureAttribute(f,"radius_m",c.r * cs); l->SetFeatureAttribute(f,"support",c.support);
            }
            ctx.Log(std::to_string(circles.size()) + " circles");
            ctx.Output(o,"circles","Circles","DetectCircles");
            return true; });
    Add("DetectBoxes","Detect boxes",ce,"Objects as rotated rectangles (as findContours and minAreaRect of OpenCV): the connected cells above a threshold (a map of 0 and 1 as it is; empty threshold: Otsu) and their smallest rectangle; kept when the object fills enough of it. sensitivity: 0 only clean rectangles, 1 also rough shapes. For buildings, fields, tanks, containers.",
        {"boxes","rectangles","minarearect","objects","buildings","detection","bounding box"},
        {ParamData("map","The map","Map"),ParamText("threshold","Cells above it are objects (empty: 0 and 1 as they are, otherwise Otsu)",""),ParamNumber("sensitivity","0: only clean rectangles, 1: rough shapes too",0.5,0.0,1.0),
         ParamNumber("min_area","Smallest object (m2; 0: 4 cells)",0.0,0.0,1e15,"m2"),ParamNumber("max_area","Largest object (m2; 0: no limit)",0.0,0.0,1e15,"m2"),ParamNumber("max_aspect","Largest length / width",10.0,1.0,1e6)},
        {ToolOutput("boxes","Shapes","The rectangles (length_m, width_m, angle: of the long side, clockwise from the north, fill, area_m2)")},
        [](ToolContext & ctx) {
            GeoMapf * m = NeedMap(ctx,"map","map"); if(m == nullptr) return false;
            Grid g = FromMap(m);
            std::string th = ctx.args.GetText("threshold","");
            double t = th.empty()? (IsBinary(g)? 0.5 : Otsu(g)) : std::atof(th.c_str());
            Grid fg(g.w,g.h,0.0f);
            for(size_t i = 0; i < g.N(); i++) fg.v[i] = !std::isnan(g.v[i]) && g.v[i] > t? 1.0f : 0.0f;
            double cx = std::fabs(CellX(m)), cy = std::fabs(CellY(m)), ca = cx * cy;
            int minc = ctx.args.GetNumber("min_area",0.0) > 0? std::max(1,(int)(ctx.args.GetNumber("min_area",0.0) / ca)) : 4;
            int maxc = ctx.args.GetNumber("max_area",0.0) > 0? std::max(1,(int)(ctx.args.GetNumber("max_area",0.0) / ca)) : 0;
            double s = ctx.args.GetNumber("sensitivity",0.5);
            auto boxes = DetectBoxes(fg,minc,maxc,0.95 - 0.35 * s,ctx.args.GetNumber("max_aspect",10.0));
            ShapeLayer * l = nullptr;
            ShapeFile * o = NewLayer(m->projectionstring(),{"length_m","width_m","angle","fill","area_m2"},l);
            for(auto & b : boxes)
            {
                Poly q;
                for(auto & c : b.corners) q.outer.push_back(MapXY(m,c));
                q.outer.push_back(q.outer.front());
                int f = AddPolygon(l,q);
                if(f < 0) continue;
                l->SetFeatureAttribute(f,"length_m",b.len * cx); l->SetFeatureAttribute(f,"width_m",b.wid * cx);
                l->SetFeatureAttribute(f,"angle",b.angle); l->SetFeatureAttribute(f,"fill",b.fill); l->SetFeatureAttribute(f,"area_m2",b.cells * ca);
            }
            ctx.Log(std::to_string(boxes.size()) + " boxes (threshold " + std::to_string(t) + ")");
            ctx.Output(o,"boxes","Boxes","DetectBoxes");
            return true; });

    //filling gaps
    Add("Inpaint","Fill gaps (inpainting)","Interpolation","Fills missing cells, and the cells where a mask is not 0 (as inpaint of OpenCV): sweep (the nearest values in 8 directions, inverse distance weights, then smoothing; fast for any gap), harmonic (a smooth membrane), biharmonic (slopes continue into the gap; best for terrain), telea (fast marching from the edge inward), gdal (GDAL fill nodata) and fastflood (the sweeping fill of FastFlood). low_bias prefers the lower values around a gap (terrain under removed buildings). Harmonic and biharmonic are solved coarse to fine.",
        {"inpaint","fill","gaps","nodata","missing","void","holes","telea","harmonic","biharmonic","sweep"},
        {ParamData("map","The map","Map"),ParamData("mask","Cells to fill: a value other than 0 (besides the missing ones)","Map",true),ParamChoice("method","The method",{"sweep","harmonic","biharmonic","telea","gdal","fastflood"},"sweep"),
         ParamNumber("max_distance","Fill no farther than this from a value (cells; 0: everything)",0.0,0.0,1e9,"cells"),ParamInteger("iterations","Smoothing iterations (sweep: after the fill; harmonic, biharmonic: per level)",30,0,100000),
         ParamNumber("radius","Radius of telea (cells)",5.0,1.0,100.0,"cells"),ParamNumber("low_bias","Preference for the lower values (0 to 1; sweep)",0.0,0.0,1.0)},
        {ToolOutput("filled","Map","The map with the gaps filled")},
        [](ToolContext & ctx) {
            GeoMapf * m = NeedMap(ctx,"map","map"); if(m == nullptr) return false;
            Grid g = FromMap(m);
            GeoMapf * mask = ctx.args.GetData<GeoMapf>("mask");
            if(mask != nullptr && !SameGrid(mask,m)) { ctx.error = "The mask needs the rows and columns of the map"; return false; }
            if(mask) for(int r = 0; r < g.h; r++) for(int c = 0; c < g.w; c++) { float x = mask->data[r][c]; if(!IsMV(x) && x != 0.0f) g.At(r,c) = NaNf; }
            std::vector<char> gap(g.N(),0);
            size_t ngap = 0;
            for(size_t i = 0; i < g.N(); i++) if(std::isnan(g.v[i])) { gap[i] = 1; ngap++; }
            std::string me = ctx.args.GetText("method","sweep");
            double maxd = ctx.args.GetNumber("max_distance",0.0);
            if(maxd <= 0) maxd = 1e30;
            int it = (int)(ctx.args.GetNumber("iterations",30));
            Grid out;
            if(me == "gdal" || me == "fastflood")
            {
                GeoMapf * in = ToMap(g,m);
                GeoMapf * res = nullptr;
                if(me == "gdal") { std::string err; res = fhinterp::FillNodata(in,std::min(maxd,1e7),std::min(it,100),err); delete in; if(res == nullptr) { ctx.error = err; return false; } }
                else { MapDataFill(in,(int)(std::min(maxd,1e7)),std::max(1,std::min(it,1000)),false,maxd < 1e29); res = in; }
                ctx.Output(res,"filled","Gaps filled (" + me + ")","Inpaint");
                return true;
            }
            if(me == "telea") out = Telea(g,ctx.args.GetNumber("radius",5.0));
            else
            {
                out = SweepFill(g,maxd,me == "sweep"? ctx.args.GetNumber("low_bias",0.0) : 0.0);
                std::vector<char> fill(g.N(),0);
                for(size_t i = 0; i < g.N(); i++) fill[i] = gap[i] && !std::isnan(out.v[i]);
                if(me == "sweep") Relax(out,fill,1,it);
                else
                {
                    //(the levels need values everywhere: cells beyond max_distance are left out at the end)
                    Grid full = SweepFill(g,1e30,0.0);
                    for(size_t i = 0; i < g.N(); i++) if(std::isnan(full.v[i])) full.v[i] = 0;
                    FillLevels(full,gap,me == "biharmonic"? 2 : 1,std::max(1,it));
                    for(size_t i = 0; i < g.N(); i++) if(gap[i] && !std::isnan(out.v[i])) out.v[i] = full.v[i];
                }
            }
            ctx.Log(std::to_string(ngap) + " cells to fill");
            ctx.Output(ToMap(out,m),"filled","Gaps filled (" + me + ")","Inpaint");
            return true; });

    Add("ShapeFromShading","Shape from shading","Imagery/Shape from shading","An elevation from the brightness of an image or a hillshade (0 to 1, or 0 to 255) lit from an azimuth and altitude, for a surface that reflects as Lambert's law (Horn's method: slopes that explain the brightness, smooth and integrable, coarse to fine). The level is free (mean 0); the slopes are in the units of the cells.",
        {"shape from shading","photoclinometry","relief","hillshade","elevation","sfs"},
        {ParamData("image","The brightness (0 to 1 or 0 to 255)","Map"),ParamNumber("azimuth","Direction of the light (degrees from the north)",315.0,0.0,360.0,"degrees"),ParamNumber("altitude","Height of the light (degrees)",45.0,1.0,90.0,"degrees"),
         ParamInteger("iterations","Iterations per level",200,1,100000),ParamNumber("smoothness","Smoothness (larger: smoother, slower)",1.0,0.01,1000.0)},
        {ToolOutput("elevation","Map","The elevation (mean 0)")},
        [](ToolContext & ctx) {
            GeoMapf * m = NeedMap(ctx,"image","image"); if(m == nullptr) return false;
            Grid g = FromMap(m);
            float mx = 0;
            for(float x : g.v) if(!std::isnan(x)) mx = std::max(mx,x);
            if(mx > 1.5f) for(float & x : g.v) if(!std::isnan(x)) x /= 255.0f;
            Grid z = ShapeFromShading(g,ctx.args.GetNumber("azimuth",315.0),ctx.args.GetNumber("altitude",45.0),std::fabs(CellX(m)),std::fabs(CellY(m)),(int)(ctx.args.GetNumber("iterations",200)),ctx.args.GetNumber("smoothness",1.0));
            KeepMissing(z,FromMap(m));
            ctx.Output(ToMap(z,m),"elevation","Elevation from shading","ShapeFromShading");
            return true; });

    //segmentation
    std::vector<ToolParam> bp = {ParamData("map","The map (or the first band)","Map",true),ParamData("map2","A second band","Map",true),ParamData("map3","A third band","Map",true),ParamText("bands","Or the bands (names of maps, separated by commas)","")};
    auto with = [bp](std::vector<ToolParam> extra) { std::vector<ToolParam> p = bp; p.insert(p.end(),extra.begin(),extra.end()); return p; };
    Add("SuperpixelsSLIC","Superpixels (SLIC)",cs,"Regions of about the same size and similar values (SLIC: k-means of the values and the position, then connected): a segmentation into about n superpixels; compactness weighs the position against the (standardized) values.",
        {"slic","superpixels","segmentation","objects","obia","regions"},
        with({ParamInteger("segments","About this many regions",200,2,10000000),ParamNumber("compactness","Weight of the position",10.0,0.01,1000.0),ParamInteger("iterations","Iterations",10,1,100)}),
        {ToolOutput("segments","Map","The region numbers")},
        [](ToolContext & ctx) { std::string err; auto b = BandsOf(ctx,err); if(!err.empty()) { ctx.error = err; return false; }
            auto g = GridsOf(b);
            auto lab = SLIC(Ptrs(g),(int)(ctx.args.GetNumber("segments",200)),ctx.args.GetNumber("compactness",10.0),(int)(ctx.args.GetNumber("iterations",10)));
            ctx.Output(LabelMap(lab,b[0]),"segments","SLIC superpixels","SuperpixelsSLIC"); return true; });
    Add("WatershedSegmentation","Watershed segmentation",cs,"The watershed of a map (Meyer's flooding): regions that fill from markers (a map of labels > 0), or without markers from the minima at least depth deep. Of a gradient (EdgeDetection magnitude) it separates objects; of an elevation it gives the basins. lines: 0 where regions meet.",
        {"watershed","segmentation","basins","markers","flooding","objects"},
        {ParamData("map","The map (a gradient, an elevation, ...)","Map"),ParamData("markers","Markers: labels > 0 (empty: the minima)","Map",true),ParamNumber("depth","Depth of a minimum that starts a region (0: 5 % of the range)",0.0,0.0,1e12),ParamBool("lines","0 on the lines between regions",false)},
        {ToolOutput("segments","Map","The region numbers")},
        [](ToolContext & ctx) {
            GeoMapf * m = NeedMap(ctx,"map","map"); if(m == nullptr) return false;
            Grid g = FromMap(m);
            std::vector<int> mk;
            if(GeoMapf * k = ctx.args.GetData<GeoMapf>("markers"))
            {
                if(!SameGrid(k,m)) { ctx.error = "The markers need the rows and columns of the map"; return false; }
                mk.assign(g.N(),0);
                for(int r = 0; r < g.h; r++) for(int c = 0; c < g.w; c++) { float x = k->data[r][c]; if(!IsMV(x) && x > 0) mk[(size_t)(r) * g.w + c] = (int)(std::lround(x)); }
            }
            double depth = ctx.args.GetNumber("depth",0.0);
            if(depth <= 0) { float lo = 1e30f, hi = -1e30f; for(float x : g.v) if(!std::isnan(x)) { lo = std::min(lo,x); hi = std::max(hi,x); } depth = std::max(1e-9,0.05 * (hi - lo)); }
            auto lab = Watershed(g,mk,depth,ctx.args.GetBool("lines",false));
            Renumber(lab);
            ctx.Output(LabelMap(lab,m),"segments","Watershed regions","WatershedSegmentation"); return true; });
    Add("GraphSegmentation","Graph based segmentation",cs,"Regions of similar neighbouring cells (Felzenszwalb and Huttenlocher): neighbours join while their difference is small compared to the differences inside the regions; scale (in standard deviations) gives larger regions, regions smaller than min_size join a neighbour. One or more bands.",
        {"felzenszwalb","graph","segmentation","regions","objects","obia"},
        with({ParamNumber("scale","Larger: larger regions (standard deviations)",1.0,0.001,1e6),ParamInteger("min_size","Smallest region (cells)",20,1,100000000)}),
        {ToolOutput("segments","Map","The region numbers")},
        [](ToolContext & ctx) { std::string err; auto b = BandsOf(ctx,err); if(!err.empty()) { ctx.error = err; return false; }
            auto g = GridsOf(b);
            auto lab = GraphSegments(Ptrs(g),ctx.args.GetNumber("scale",1.0),(int)(ctx.args.GetNumber("min_size",20)));
            ctx.Output(LabelMap(lab,b[0]),"segments","Graph segments","GraphSegmentation"); return true; });
    Add("FloodFill","Flood fill",cs,"The connected region of similar cells from seed points (as floodFill of OpenCV): cells within tolerance of the value of the seed (or, floating, of the cell they are reached from) join; one region number per seed. One or more bands (the distance over the bands).",
        {"flood fill","floodfill","region growing","magic wand","seed","segmentation"},
        with({ParamData("seeds","Seed points","Shapes",true),ParamNumber("x","X of one seed (without seed points)",0.0),ParamNumber("y","Y of one seed",0.0),ParamNumber("tolerance","The largest difference",1.0,0.0,1e12),
              ParamBool("floating","Compared to the neighbour instead of the seed",false),ParamBool("diagonal","Also over the diagonals",true)}),
        {ToolOutput("region","Map","The region number of the seed")},
        [](ToolContext & ctx) { std::string err; auto b = BandsOf(ctx,err); if(!err.empty()) { ctx.error = err; return false; }
            auto g = GridsOf(b);
            std::vector<std::pair<int,int>> seeds;
            if(ShapeFile * s = ctx.args.GetData<ShapeFile>("seeds"))
            {
                bool w = false;
                ShapeFile * s2 = LikeMap(s,b[0],w);
                for(auto & p : FeaturePoints(s2)) { int r, c; if(CellOf(b[0],p.first,p.second,r,c)) seeds.push_back({r,c}); else seeds.push_back({-1,-1}); }
                Free(s2,w);
            }else { int r, c; if(CellOf(b[0],ctx.args.GetNumber("x",0.0),ctx.args.GetNumber("y",0.0),r,c)) seeds.push_back({r,c}); }
            if(seeds.empty()) { ctx.error = "No seed inside the map"; return false; }
            auto lab = FloodFill(Ptrs(g),seeds,ctx.args.GetNumber("tolerance",1.0),ctx.args.GetBool("floating",false),ctx.args.GetBool("diagonal",true));
            ctx.Output(LabelMap(lab,b[0]),"region","Flood fill","FloodFill"); return true; });
    Add("SpectralAngleMapper","Spectral angle mapper",cs,"Classes of bands by the angle between the spectrum of a cell and reference spectra (independent of the brightness): the references are the mean spectra of the classes of a training map, or given as spectra (values of the bands, ; between the classes). Cells farther than max_angle from every reference get 0.",
        {"spectral angle mapper","sam","classification","spectra","hyperspectral","multispectral"},
        with({ParamData("training","Training areas: class codes > 0","Map",true),ParamText("spectra","Or the reference spectra: 0.1,0.2,0.4; 0.05,0.1,0.1","" ),ParamNumber("max_angle","Largest angle of a class (degrees)",10.0,0.0,180.0,"degrees")}),
        {ToolOutput("classes","Map","The class of the smallest angle"),ToolOutput("angle","Map","The smallest angle (degrees)")},
        [](ToolContext & ctx) { std::string err; auto b = BandsOf(ctx,err); if(!err.empty()) { ctx.error = err; return false; }
            auto g = GridsOf(b);
            std::vector<std::vector<double>> refs;
            std::vector<int> codes;
            if(GeoMapf * tr = ctx.args.GetData<GeoMapf>("training"))
            {
                if(!SameGrid(tr,b[0])) { ctx.error = "The training map needs the rows and columns of the bands"; return false; }
                std::map<int,std::pair<std::vector<double>,double>> sums;
                for(int r = 0; r < g[0].h; r++) for(int c = 0; c < g[0].w; c++)
                {
                    float x = tr->data[r][c];
                    if(IsMV(x) || x <= 0) continue;
                    int k = (int)(std::lround(x));
                    auto & s = sums[k];
                    if(s.first.empty()) s.first.assign(g.size(),0.0);
                    bool ok = true;
                    for(size_t q = 0; q < g.size(); q++) if(std::isnan(g[q].At(r,c))) ok = false;
                    if(!ok) continue;
                    for(size_t q = 0; q < g.size(); q++) s.first[q] += g[q].At(r,c);
                    s.second += 1;
                }
                for(auto & kv : sums) if(kv.second.second > 0) { std::vector<double> v = kv.second.first; for(double & x : v) x /= kv.second.second; refs.push_back(v); codes.push_back(kv.first); }
            }else
            {
                std::stringstream ss(ctx.args.GetText("spectra",""));
                std::string part;
                while(std::getline(ss,part,';')) { std::vector<double> v = Numbers(part); if(v.empty()) continue; if(v.size() != g.size()) { ctx.error = "A spectrum needs a value per band"; return false; } refs.push_back(v); codes.push_back((int)(refs.size())); }
            }
            if(refs.empty()) { ctx.error = "Give a training map or spectra"; return false; }
            std::vector<int> cls;
            Grid ang;
            SpectralAngle(Ptrs(g),refs,ctx.args.GetNumber("max_angle",10.0),cls,ang);
            for(int & c : cls) if(c > 0) c = codes[(size_t)(c - 1)];
            ctx.Output(LabelMap(cls,b[0]),"classes","Spectral angle classes","SpectralAngleMapper");
            ctx.Output(ToMap(ang,b[0]),"angle","Spectral angle (degrees)","SpectralAngleMapper");
            return true; });

    Add("SegmentStatistics","Statistics of segments",cs,"The segments (regions of SuperpixelsSLIC, GraphSegmentation, WatershedSegmentation, or any map of ids) as polygons with the statistics of bands in them (mean, std, min, max, median, of every band: band1_mean, ...), their area and, with texture=true, the texture of the first band in them (GLCM of 16 levels: contrast, homogeneity, entropy): objects for an object based classification (MLTrainSamples, KMeansClusters of the attributes).",
        {"segments","objects","obia","zonal","statistics","texture","glcm","polygons","features"},
        with({ParamData("segments","The segments (ids > 0)","Map"),ParamText("stats","The statistics","mean,std"),ParamBool("texture","The texture of the first band",true)}),
        {ToolOutput("objects","Shapes","Polygons of the segments with their statistics")},
        [](ToolContext & ctx)
        {
            GeoMapf * seg = NeedMap(ctx,"segments","segments");
            if(seg == nullptr) return false;
            std::string err;
            std::vector<const GeoMapf *> b = BandsOf(ctx,err);
            if(!err.empty()) { ctx.error = err; return false; }
            for(const GeoMapf * x : b) if(!SameGrid(x,seg)) { ctx.error = "The bands need the grid of the segments"; return false; }
            std::vector<std::string> stats;
            for(const std::string & x : fhstream::Split(ctx.args.GetText("stats","mean,std"),',')) stats.push_back(fhstream::Lower(x));
            for(const std::string & x : stats) if(x != "mean" && x != "std" && x != "min" && x != "max" && x != "median") { ctx.error = "Unknown statistic " + x + " (mean, std, min, max, median)"; return false; }
            int R = seg->nrRows(), C = seg->nrCols();
            //(the cells of every segment)
            std::map<int,std::vector<int>> cells;
            for(int r = 0; r < R; r++) for(int c = 0; c < C; c++) { float v = seg->data[r][c]; if(!IsMV(v) && v > 0) cells[(int)(std::lround(v))].push_back(r * C + c); }
            if(cells.empty()) { ctx.error = "No segments (ids > 0)"; return false; }
            //the polygons
            const ToolInfo * pt = GetToolRegistry().Find("Polygonize");
            if(pt == nullptr) { ctx.error = "No tool Polygonize"; return false; }
            ToolContext pc;
            pc.add_to_catalog = false;
            pc.args.Set("map",std::any(seg));
            pt->ApplyDefaults(pc.args);
            if(!pt->Run(pc) || pc.Outputs().empty()) { ctx.error = "Polygonize: " + pc.error; return false; }
            ShapeFile * poly = pc.Outputs()[0]->As<ShapeFile>();
            if(poly == nullptr || poly->GetLayerCount() == 0) { ctx.error = "No polygons"; return false; }
            ShapeFile * out = poly->GetCopy();
            ShapeLayer * l = out->GetLayer(0);
            int vi = l->GetAttributeIndex("value");
            //the statistics per segment
            std::map<int,std::map<std::string,double>> val;
            double cellarea = std::fabs(CellX(seg) * CellY(seg));
            Grid tex0;
            bool texture = ctx.args.GetBool("texture",true) && !b.empty();
            float lo = 0, hi = 1;
            if(texture)
            {
                tex0 = FromMap(b[0]);
                lo = 1e30f; hi = -1e30f;
                for(float x : tex0.v) if(!std::isnan(x)) { lo = std::min(lo,x); hi = std::max(hi,x); }
                if(!(hi > lo)) texture = false;
            }
            size_t done = 0;
            for(auto & kv : cells)
            {
                if(((++done) & 255) == 0 && !fhgis::Tick((double)(done) / cells.size())) break;
                auto & st = val[kv.first];
                st["area_m2"] = kv.second.size() * cellarea;
                for(size_t k = 0; k < b.size(); k++)
                {
                    std::vector<double> v;
                    for(int i : kv.second) { float x = b[k]->data[i / C][i % C]; if(!IsMV(x)) v.push_back(x); }
                    std::string pre = "band" + std::to_string(k + 1) + "_";
                    if(v.empty()) continue;
                    double m = 0; for(double x : v) m += x; m /= v.size();
                    double q = 0; for(double x : v) q += (x - m) * (x - m);
                    for(const std::string & sname : stats)
                    {
                        double r = 0;
                        if(sname == "mean") r = m;
                        else if(sname == "std") r = v.size() > 1? std::sqrt(q / (v.size() - 1)) : 0.0;
                        else if(sname == "min") r = *std::min_element(v.begin(),v.end());
                        else if(sname == "max") r = *std::max_element(v.begin(),v.end());
                        else { std::vector<double> u = v; std::nth_element(u.begin(),u.begin() + (long)(u.size() / 2),u.end()); r = u[u.size() / 2]; }
                        st[pre + sname] = r;
                    }
                }
                if(texture)
                {
                    //(grey level co-occurrence of horizontal and vertical neighbours within the segment)
                    int sid = kv.first;
                    double P[16][16] = {{0}};
                    double n = 0;
                    auto lvl = [&](float x) { return std::max(0,std::min(15,(int)((x - lo) / (hi - lo) * 16.0f))); };
                    for(int i : kv.second)
                    {
                        int r = i / C, c = i % C;
                        float a = tex0.At(r,c);
                        if(std::isnan(a)) continue;
                        for(int d = 0; d < 2; d++)
                        {
                            int rr = r + (d == 1), cc = c + (d == 0);
                            if(rr >= R || cc >= C) continue;
                            float s2 = seg->data[rr][cc];
                            if(IsMV(s2) || (int)(std::lround(s2)) != sid) continue;
                            float bb = tex0.At(rr,cc);
                            if(std::isnan(bb)) continue;
                            int x = lvl(a), y = lvl(bb);
                            P[x][y] += 1; P[y][x] += 1; n += 2;
                        }
                    }
                    double con = 0, hom = 0, ent = 0;
                    if(n > 0) for(int x = 0; x < 16; x++) for(int y = 0; y < 16; y++) { double p = P[x][y] / n; if(p <= 0) continue; con += p * (x - y) * (x - y); hom += p / (1.0 + std::abs(x - y)); ent -= p * std::log(p); }
                    st["contrast"] = con; st["homogeneity"] = hom; st["entropy"] = ent;
                }
            }
            //the attributes of the polygons (a segment of several parts: every part gets them)
            std::set<std::string> names;
            for(auto & kv : val) for(auto & x : kv.second) names.insert(x.first);
            for(const std::string & n : names) l->AddAttribute(n,ATTRIBUTE_TYPE_FLOAT64);
            for(int f = 0; f < l->GetFeatureCount(); f++)
            {
                int id = (int)(std::lround(std::atof(l->GetAttributeValue(vi,f).c_str())));
                auto it = val.find(id);
                if(it == val.end()) continue;
                for(auto & x : it->second) l->SetFeatureAttribute(f,x.first,x.second);
            }
            ctx.Log(std::to_string(cells.size()) + " segments, " + std::to_string(names.size()) + " attributes");
            ctx.Output(out,"objects","Segments with statistics","SegmentStatistics");
            return true;
        });
}
