// The registration of the tools of fhremotesensing.h: compiled once here, not again in every file that includes the header.
#include "../algorithms/rasteralgorithms/derivatives.h"
#include "../algorithms/rasteralgorithms/distancefield.h"
#include "../common/registry/toolregistry.h"
#include "../common/registry/clitools.h"
#include "fhdatasources.h"
#include "fhremotesensing.h"
#include "../algorithms/rasteralgorithms/demcoregister.h"

void FHRegisterRemoteSensingTools()
{
    using namespace fhgis;
    using namespace fhrs;
    const std::string ci = "Imagery/Remote sensing", cc = "Imagery/Change", ct = "Imagery/Time series";
    std::string list;
    for(const IndexInfo & i : Indices()) list += std::string(list.empty()? "" : "; ") + i.name + ": " + i.what;

    Add("SpectralIndices","Spectral indices",ci,"Spectral indices of the bands of a sensor: " + list + ". The bands are maps (bands=b1,b2,..., all bands of the sensor in its order: sentinel2 L2A has 12 bands B1 B2 B3 B4 B5 B6 B7 B8 B8A B9 B11 B12, landsat8/9 7 bands SR_B1..SR_B7, landsat5/7 6 bands B1 B2 B3 B4 B5 B7, planetscope blue green red nir, rgb), or a file of any size (file=, streamed in blocks into output=). positions= changes where a band is (red=3, nir=4) and the scale and offset of the reflectance; digital numbers (values above 1.5) are converted to reflectance with those of the sensor.",
        {"ndvi","ndwi","mndwi","nbr","ndbi","savi","evi","ndmi","ndsi","index","spectral","sentinel","landsat","vegetation","water","burned"},
        {ParamText("bands","The bands (names of maps, in the order of the sensor)",""),ParamText("file","Or a raster file with the bands (any size: streamed)",""),
         ParamText("indices","The indices (separated by commas)","ndvi,mndwi"),ParamChoice("sensor","The sensor",{"sentinel2","sentinel2_l1c","landsat8","landsat9","landsat7","landsat5","planetscope","rgb","custom"},"sentinel2"),
         ParamText("positions","Other positions of bands, scale and offset (red=3, nir=4, scale=0.0001) (optional)",""),ParamText("output","With file: the output file (a band per index) (optional)",""),
         ParamInteger("block","With file: cells per block",1024,16,100000)},
        {ToolOutput("index","Map","An index per map (with bands)")},
        [](ToolContext & ctx)
        {
            Sensor s;
            std::string err;
            if(!SensorOf(ctx.args.GetText("sensor","sentinel2"),s,err) || !ApplyBandText(ctx.args.GetText("positions",""),s,err)) { ctx.error = err; return false; }
            std::vector<std::string> which = ListOf(ctx.args.GetText("indices","ndvi"));
            if(which.empty()) { ctx.error = "Give the indices"; return false; }
            std::string file = ctx.args.GetText("file","");
            if(!file.empty())
            {
                std::string output = ctx.args.GetText("output","");
                if(output.empty()) output = (std::filesystem::path(file).parent_path() / (std::filesystem::path(file).stem().string() + "_indices.tif")).string();
                fhstream::Options so;
                so.block = (int)(ctx.args.GetNumber("block",1024));
                fhstream::Result res;
                auto row = fhstream::ParallelBlocks([&](fhstream::Block & b, std::string & e) -> bool
                {
                    std::vector<Grid> g = GridsOf(std::vector<const GeoMapf *>(b.in.begin(),b.in.end()));
                    std::vector<Grid> out;
                    if(!ComputeIndices(Ptrs(g),s,which,out,e)) return false;
                    for(Grid & o : out) b.out.push_back(fhfilt::ToMap(o,b.in[0]));
                    return true;
                },0);
                if(!fhstream::Run({file + ":*"},output,which,so,row,res,err,[&ctx](double f){ ctx.Progress(f); return !ctx.Cancelled(); })) { ctx.error = err; return false; }
                ctx.result_text = output;
                ctx.Log(std::to_string(which.size()) + " indices of " + file + " in " + std::to_string(res.blocks) + " blocks: " + output);
                return true;
            }
            std::vector<const GeoMapf *> b = NamedBands(ctx,"bands",err);
            if(!err.empty() || b.empty()) { ctx.error = err.empty()? std::string("Give the bands or a file") : err; return false; }
            std::vector<Grid> g = GridsOf(b), out;
            if(!ComputeIndices(Ptrs(g),s,which,out,err)) { ctx.error = err; return false; }
            for(size_t k = 0; k < out.size(); k++) ctx.Output(fhfilt::ToMap(out[k],b[0]),which[k],Lower(which[k]),"SpectralIndices");
            return true;
        });

    Add("CloudMask","Cloud mask",ci,"Clouds and their shadows: from the scene classification of Sentinel-2 (kind=scl: the SCL band), the QA_PIXEL band of Landsat collection 2 (kind=qa), or from reflectances (kind=spectral, bands=blue,green,red,nir[,swir1]: bright and white is cloud, dark and not water is shadow). 1 = cloud (or shadow, cirrus, snow when asked), 0 = clear. buffer grows the mask (m), as clouds have soft edges.",
        {"cloud","shadow","mask","scl","qa_pixel","fmask","cirrus","snow","clear"},
        {ParamData("map","The classification (SCL or QA_PIXEL)","Map",true),ParamChoice("kind","Where the mask comes from",{"scl","qa","spectral"},"scl"),
         ParamText("bands","kind=spectral: blue,green,red,nir[,swir1] (names of maps, reflectance 0-1)",""),ParamBool("shadow","Shadows are masked",true),ParamBool("cirrus","Cirrus is masked",true),
         ParamBool("snow","Snow is masked",false),ParamNumber("threshold","kind=spectral: blue reflectance of clouds",0.2,0.0,1.0),ParamNumber("buffer","Grows the mask (m)",0.0,0.0,1e6,"m")},
        {ToolOutput("mask","Map","1 cloud or shadow, 0 clear")},
        [](ToolContext & ctx)
        {
            std::string kind = ctx.args.GetText("kind","scl");
            Grid m;
            const GeoMapf * like = nullptr;
            if(kind == "spectral")
            {
                std::string err;
                std::vector<const GeoMapf *> b = NamedBands(ctx,"bands",err);
                if(!err.empty() || b.size() < 4) { ctx.error = err.empty()? std::string("Give bands=blue,green,red,nir[,swir1]") : err; return false; }
                std::vector<Grid> g = GridsOf(b);
                for(Grid & x : g) { double mx = 0; for(float v : x.v) if(!std::isnan(v)) mx = std::max(mx,(double)(v)); if(mx > 1.5) for(float & v : x.v) if(!std::isnan(v)) v *= 0.0001f; }
                m = CloudMaskSpectral(g[0],g[1],g[2],g[3],g.size() > 4? &g[4] : nullptr,ctx.args.GetNumber("threshold",0.2));
                like = b[0];
            }else
            {
                GeoMapf * q = NeedMap(ctx,"map","classification");
                if(q == nullptr) return false;
                m = CloudMaskOf(fhfilt::FromMap(q),kind,ctx.args.GetBool("snow",false),ctx.args.GetBool("shadow",true),ctx.args.GetBool("cirrus",true));
                like = q;
            }
            int r = (int)(std::ceil(ctx.args.GetNumber("buffer",0.0) / std::max(1e-9,std::fabs(fhfilt::CellX(like)))));
            m = GrowMask(m,r);
            size_t n = 0, k = 0;
            for(float v : m.v) if(!std::isnan(v)) { n++; if(v > 0) k++; }
            ctx.Log(std::to_string(n? (int)(std::lround(100.0 * k / n)) : 0) + " % cloud or shadow");
            ctx.Output(fhfilt::ToMap(m,like),"mask","Cloud mask","CloudMask");
            return true;
        });

    Add("ChangeDetection","Change detection",cc,"Change between two dates: difference (after - before), ratio, log_ratio (for SAR) or cva (change vector analysis of bands: the length of the change and its direction). Changed where the size of the change is above the threshold (0: Otsu's threshold of the size of the change). classes: 0 no change, 1 decrease, 2 increase (cva: 1 changed).",
        {"change","difference","before","after","cva","change vector","ratio","sar","detection","dnbr"},
        {ParamData("before","The map before","Map",true),ParamData("after","The map after","Map",true),ParamText("before_bands","cva: the bands before (names) (optional)",""),ParamText("after_bands","cva: the bands after (names) (optional)",""),
         ParamChoice("method","The measure of change",{"difference","ratio","log_ratio","cva"},"difference"),ParamNumber("threshold","Size of a change (0: Otsu)",0.0,0.0,1e12)},
        {ToolOutput("change","Map","The change"),ToolOutput("classes","Map","0 no change, 1 decrease, 2 increase"),ToolOutput("direction","Map","cva: the direction (degrees)")},
        [](ToolContext & ctx)
        {
            std::string me = ctx.args.GetText("method","difference");
            double thr = ctx.args.GetNumber("threshold",0.0);
            if(me == "cva")
            {
                std::string err;
                std::vector<const GeoMapf *> b0 = NamedBands(ctx,"before_bands",err), b1 = err.empty()? NamedBands(ctx,"after_bands",err) : std::vector<const GeoMapf *>{};
                if(!err.empty() || b0.empty() || b0.size() != b1.size()) { ctx.error = err.empty()? std::string("Give as many bands before as after") : err; return false; }
                if(!SameGrid(b0[0],b1[0])) { ctx.error = "The dates need the same rows and columns"; return false; }
                std::vector<Grid> g0 = GridsOf(b0), g1 = GridsOf(b1);
                Grid mag, dir;
                ChangeVector(Ptrs(g0),Ptrs(g1),mag,dir);
                if(thr <= 0) thr = OtsuOf(mag);
                Grid cls(mag.w,mag.h,NaNf);
                for(size_t i = 0; i < mag.N(); i++) if(!std::isnan(mag.v[i])) cls.v[i] = mag.v[i] > thr? 1.0f : 0.0f;
                ctx.Log("threshold " + std::to_string(thr));
                ctx.Output(fhfilt::ToMap(mag,b0[0]),"change","Change magnitude","ChangeDetection");
                ctx.Output(fhfilt::ToMap(cls,b0[0]),"classes","Changed","ChangeDetection");
                ctx.Output(fhfilt::ToMap(dir,b0[0]),"direction","Change direction","ChangeDetection");
                return true;
            }
            GeoMapf * a = NeedMap(ctx,"before","map before"), * b = a? NeedMap(ctx,"after","map after") : nullptr;
            if(a == nullptr || b == nullptr) return false;
            if(!SameGrid(a,b)) { ctx.error = "The dates need the same rows and columns (RasterWarp brings one to the grid of the other)"; return false; }
            Grid g0 = fhfilt::FromMap(a), g1 = fhfilt::FromMap(b), ch(g0.w,g0.h,NaNf), size(g0.w,g0.h,NaNf);
            for(size_t i = 0; i < g0.N(); i++)
            {
                float x = g0.v[i], y = g1.v[i];
                if(std::isnan(x) || std::isnan(y)) continue;
                float v = NaNf;
                if(me == "difference") v = y - x;
                else if(me == "ratio") v = std::fabs(x) > 1e-12f? y / x : NaNf;
                else if(x > 0 && y > 0) v = (float)(std::log(y / x));
                if(std::isnan(v)) continue;
                ch.v[i] = v;
                size.v[i] = me == "ratio"? (float)(std::fabs(std::log(std::max(1e-12f,v)))) : std::fabs(v);
            }
            if(thr <= 0) thr = OtsuOf(size);
            Grid cls(g0.w,g0.h,NaNf);
            for(size_t i = 0; i < ch.N(); i++)
            {
                if(std::isnan(ch.v[i])) continue;
                bool up = me == "ratio"? ch.v[i] > 1.0f : ch.v[i] > 0.0f;
                cls.v[i] = size.v[i] > thr? (up? 2.0f : 1.0f) : 0.0f;
            }
            ctx.Log("threshold " + std::to_string(thr));
            ctx.Output(fhfilt::ToMap(ch,a),"change","Change","ChangeDetection");
            SetClassNames(ctx.Output(fhfilt::ToMap(cls,a),"classes","Change classes","ChangeDetection"),{{0,"No change"},{1,"Decrease"},{2,"Increase"}});
            return true;
        });

    Add("FloodExtent","Flood extent from images",cc,"The flooded area from images before and after a flood: water where a water index (NDWI, MNDWI, AWEI) is above the threshold (kind=index), or where SAR backscatter (dB; linear values are converted) is below it (kind=sar); threshold 0: Otsu's threshold of each image. classes: 0 dry, 1 water before and after (permanent), 2 flooded (water only after), 3 receded (water only before). min_cells removes small specks; mask (1 = not valid, for example clouds) leaves cells out.",
        {"flood","extent","water","sar","sentinel-1","ndwi","mndwi","before","after","mapping","inundation"},
        {ParamData("before","Water index or backscatter before","Map"),ParamData("after","Water index or backscatter after","Map"),ParamChoice("kind","The images",{"index","sar"},"index"),
         ParamNumber("threshold","Water threshold (0: Otsu per image)",0.0,-1e6,1e6),ParamInteger("min_cells","Smallest flooded patch (cells)",4,0,1000000),ParamData("mask","Cells left out (1)","Map",true)},
        {ToolOutput("classes","Map","0 dry, 1 permanent water, 2 flooded, 3 receded"),ToolOutput("flooded","Map","1 flooded"),ToolOutput("water_after","Map","1 water after")},
        [](ToolContext & ctx)
        {
            GeoMapf * a = NeedMap(ctx,"before","image before"), * b = a? NeedMap(ctx,"after","image after") : nullptr;
            if(a == nullptr || b == nullptr) return false;
            if(!SameGrid(a,b)) { ctx.error = "The images need the same rows and columns (RasterWarp brings one to the grid of the other)"; return false; }
            bool sar = ctx.args.GetText("kind","index") == "sar";
            double thr = ctx.args.GetNumber("threshold",0.0);
            auto water = [&](const GeoMapf * m, double & t)
            {
                Grid g = fhfilt::FromMap(m);
                if(sar)
                {
                    //(linear backscatter to dB: when most values are between 0 and 1)
                    std::vector<float> v;
                    for(size_t i = 0; i < g.N(); i += 31) if(!std::isnan(g.v[i])) v.push_back(g.v[i]);
                    if(!v.empty()) { std::nth_element(v.begin(),v.begin() + (long)(v.size() / 2),v.end()); if(v[v.size() / 2] > 0 && v[v.size() / 2] < 1.0f) for(float & x : g.v) x = (!std::isnan(x) && x > 0)? 10.0f * std::log10(x) : NaNf; }
                }
                t = thr != 0.0? thr : OtsuOf(g);
                Grid w(g.w,g.h,NaNf);
                for(size_t i = 0; i < g.N(); i++) if(!std::isnan(g.v[i])) w.v[i] = (sar? g.v[i] < t : g.v[i] > t)? 1.0f : 0.0f;
                return w;
            };
            double t0 = 0, t1 = 0;
            Grid w0 = water(a,t0), w1 = water(b,t1);
            Grid cls(w0.w,w0.h,NaNf), fl(w0.w,w0.h,NaNf);
            Grid mk;
            if(GeoMapf * m = ctx.args.GetData<GeoMapf>("mask")) { if(!SameGrid(m,a)) { ctx.error = "The mask needs the grid of the images"; return false; } mk = fhfilt::FromMap(m); }
            for(size_t i = 0; i < w0.N(); i++)
            {
                if(std::isnan(w0.v[i]) || std::isnan(w1.v[i])) continue;
                if(!mk.v.empty() && !std::isnan(mk.v[i]) && mk.v[i] != 0.0f) continue;
                bool p = w0.v[i] > 0, q = w1.v[i] > 0;
                cls.v[i] = p && q? 1.0f : (q? 2.0f : (p? 3.0f : 0.0f));
                fl.v[i] = (!p && q)? 1.0f : 0.0f;
            }
            //(specks: flooded patches smaller than min_cells become dry)
            int mc = (int)(ctx.args.GetNumber("min_cells",4));
            if(mc > 1)
            {
                std::vector<int> lab(fl.N(),0);
                std::vector<int> stack, cells;
                int w = fl.w, h = fl.h;
                for(int s0 = 0; s0 < w * h; s0++)
                {
                    if(lab[(size_t)(s0)] || !(fl.v[(size_t)(s0)] > 0)) continue;
                    cells.clear(); stack.push_back(s0); lab[(size_t)(s0)] = 1;
                    while(!stack.empty())
                    {
                        int j = stack.back(); stack.pop_back(); cells.push_back(j);
                        int r = j / w, c = j % w;
                        for(int dr = -1; dr <= 1; dr++) for(int dc = -1; dc <= 1; dc++)
                        {
                            int rr = r + dr, cc2 = c + dc;
                            if(rr < 0 || cc2 < 0 || rr >= h || cc2 >= w) continue;
                            size_t k = (size_t)(rr) * w + cc2;
                            if(!lab[k] && fl.v[k] > 0) { lab[k] = 1; stack.push_back((int)(k)); }
                        }
                    }
                    if((int)(cells.size()) < mc) for(int j : cells) { fl.v[(size_t)(j)] = 0.0f; cls.v[(size_t)(j)] = 0.0f; }
                }
            }
            size_t nf = 0;
            for(float v : fl.v) if(v > 0) nf++;
            double area = nf * std::fabs(fhfilt::CellX(a) * fhfilt::CellY(a)) / 1e6;
            ctx.Log("water thresholds " + std::to_string(t0) + " and " + std::to_string(t1) + "; flooded " + std::to_string(area) + " km2");
            ctx.result_text = std::to_string(area) + " km2 flooded";
            SetClassNames(ctx.Output(fhfilt::ToMap(cls,a),"classes","Flood classes","FloodExtent"),{{0,"Dry"},{1,"Permanent water"},{2,"Flooded"},{3,"Receded"}});
            ctx.Output(fhfilt::ToMap(fl,a),"flooded","Flooded","FloodExtent");
            ctx.Output(fhfilt::ToMap(w1,a),"water_after","Water after","FloodExtent");
            return true;
        });

    Add("Coregister","Co-registration",cc,"The shift between two images of the same place (phase correlation of a window of the middle, coarse to fine, to a fraction of a cell) and the second image shifted onto the first. other= shifts more maps (bands of the same image) by the same. peak: the certainty of the match (near 1 good, below 0.05 doubtful).",
        {"coregistration","registration","shift","align","phase correlation","before","after","offset"},
        {ParamData("reference","The reference image","Map"),ParamData("moving","The image to move","Map"),ParamInteger("window","Window (cells, a power of two is used)",512,32,8192),
         ParamText("other","Other maps to shift by the same (names) (optional)","")},
        {ToolOutput("shifted","Map","The moved image on the reference")},
        [](ToolContext & ctx)
        {
            GeoMapf * a = NeedMap(ctx,"reference","reference"), * b = a? NeedMap(ctx,"moving","moving image") : nullptr;
            if(a == nullptr || b == nullptr) return false;
            if(!SameGrid(a,b)) { ctx.error = "The images need the same rows and columns (RasterWarp first)"; return false; }
            double dx = 0, dy = 0, peak = 0;
            if(!Coregister(fhfilt::FromMap(a),fhfilt::FromMap(b),(int)(ctx.args.GetNumber("window",512)),dx,dy,peak)) { ctx.error = "No match between the images"; return false; }
            double cx = fhfilt::CellX(a), cy = fhfilt::CellY(a);
            char buf[256];
            std::snprintf(buf,sizeof(buf),"shift %.2f, %.2f cells (%.2f m east, %.2f m north), peak %.3f",dx,dy,dx * std::fabs(cx),-dy * std::fabs(cy),peak);
            ctx.Log(buf);
            ctx.result_text = buf;
            ctx.Output(fhfilt::ToMap(Shifted(fhfilt::FromMap(b),dx,dy),a),"shifted","Co-registered","Coregister");
            std::string err;
            for(const GeoMapf * o : fhgis::MapsOfNames(ctx.args.GetText("other",""),err)) if(o != nullptr && SameGrid(o,a)) ctx.Output(fhfilt::ToMap(Shifted(fhfilt::FromMap(o),dx,dy),a),"shifted","Co-registered","Coregister");
            return true;
        });

    Add("CoregisterDEM","Co-registration of elevation models",cc,"The shift between two elevation models of the same place (Nuth and Kaab 2011: a horizontal shift shows as differences that follow the aspect of the slopes) east, north and up, and the second model moved onto the first, for differences of elevation (ChangeDetection) without the false changes on the slopes. Stable: the cells of terrain that did not change (1; for example not glaciers, landslides, buildings or vegetation); empty: all cells, with the outliers left out. The spread (NMAD) of the differences before and after shows how much it helped.",
        {"coregistration","co-registration","nuth","kaab","dem","elevation","shift","align","dem differencing","change","glacier","lidar"},
        {ParamData("reference","The reference elevation","Map"),ParamData("moving","The elevation to move","Map"),ParamData("stable","Stable terrain (1)","Map",true),
         ParamInteger("iterations","Iterations at most",10,1,100),ParamNumber("min_slope","Flatter slopes are left out (degrees)",3.0,0.0,45.0,"°"),ParamNumber("max_slope","Steeper slopes are left out (degrees)",70.0,10.0,89.0,"°")},
        {ToolOutput("aligned","Map","The moved elevation on the reference"),ToolOutput("difference","Map","The difference after the co-registration (m)")},
        [](ToolContext & ctx)
        {
            GeoMapf * a = NeedMap(ctx,"reference","reference elevation"), * b = a? NeedMap(ctx,"moving","elevation to move") : nullptr;
            if(a == nullptr || b == nullptr) return false;
            GeoMapf * st = ctx.args.GetData<GeoMapf>("stable");
            if(!SameGrid(a,b) || (st && !SameGrid(st,a))) { ctx.error = "The elevation models need the same rows and columns (RasterWarp first)"; return false; }
            auto grid = [](const GeoMapf * m)
            {
                DEMGrid g;
                g.rows = m->nrRows(); g.cols = m->nrCols();
                CellMeters(m,g.dx,g.dy);
                g.z.resize((size_t)(g.rows) * g.cols);
                for(int r = 0; r < g.rows; r++) for(int c = 0; c < g.cols; c++) { float v = m->data[r][c]; g.z[(size_t)(r) * g.cols + c] = IsMV(v)? std::nanf("") : v; }
                return g;
            };
            DEMGrid ga = grid(a), gb = grid(b);
            std::vector<char> stable;
            if(st) { stable.assign(ga.z.size(),0); for(int r = 0; r < ga.rows; r++) for(int c = 0; c < ga.cols; c++) { float v = st->data[r][c]; stable[(size_t)(r) * ga.cols + c] = !IsMV(v) && v > 0.5f; } }
            DEMCoregisterResult res = DEMCoregister(ga,gb,stable,(int)(ctx.args.GetNumber("iterations",10)),ctx.args.GetNumber("min_slope",3.0),ctx.args.GetNumber("max_slope",70.0),
                                                    [&ctx](int i) { ctx.Progress(0.1 + 0.08 * i); return !ctx.Cancelled(); });
            if(res.samples < 10) { ctx.error = "Too few cells to compare (the models do not overlap, or no stable terrain)"; return false; }
            char buf[300];
            std::snprintf(buf,sizeof(buf),"shift %.2f m east, %.2f m north, %.2f m up (%d iterations); NMAD %.2f m before, %.2f m after",res.east,res.north,res.up,res.iterations,res.nmad_before,res.nmad_after);
            ctx.Log(buf);
            ctx.result_text = buf;
            GeoMapf * o = NewMV(a), * d = NewMV(a);
            for(int r = 0; r < ga.rows; r++) for(int c = 0; c < ga.cols; c++)
            {
                float v = res.aligned[(size_t)(r) * ga.cols + c];
                if(std::isnan(v)) continue;
                o->data[r][c] = v;
                if(!IsMV(a->data[r][c])) d->data[r][c] = v - a->data[r][c];
            }
            ctx.Output(o,"aligned","Co-registered elevation","CoregisterDEM");
            ctx.Output(d,"difference","Difference after co-registration (m)","CoregisterDEM");
            return true;
        });

    Add("TimeSeries","Time series of images",ct,"Statistics per cell of dated rasters: composites (median, mean, max, min, std, count of valid dates), date_max and date_min (days since 1970 of the largest or smallest value), trend (Theil-Sen slope per year, and the Mann-Kendall p value), trend_p, anomaly (z-score of the date at= against the dates from= to=; default the last date against the others), month_mean (12 bands). The rasters are files (files=a.tif;b.tif or folder= and pattern=), streamed in blocks into output= (any size), or maps (maps=a,b,c, in memory). Dates from the file names (YYYYMMDD, YYYY-MM-DD, YYYYDDD) or dates=. masks= (files or maps, the same number, 1 = not valid, for example clouds) leaves dates out per cell: a cloud free median composite is method=median with the cloud masks.",
        {"time series","composite","median","trend","sen","mann-kendall","anomaly","climatology","cloud free","dates","series"},
        {ParamText("files","Raster files (separated by ;)",""),ParamText("folder","Or a folder",""),ParamText("pattern","Files in the folder","*.tif"),ParamText("maps","Or maps (names, separated by commas)",""),
         ParamText("dates","Dates (YYYY-MM-DD, separated by commas; empty: from the names)",""),ParamText("masks","Masks of the dates (files or names; 1 = not valid) (optional)",""),
         ParamChoice("method","The statistic",{"median","mean","max","min","std","count","date_max","date_min","trend","trend_p","anomaly","month_mean"},"median"),
         ParamText("at","anomaly: the date (YYYY-MM-DD; empty: the last)",""),ParamText("ref_from","anomaly: reference from (YYYY-MM-DD) (optional)",""),ParamText("ref_to","anomaly: reference to (YYYY-MM-DD) (optional)",""),
         ParamText("output","With files: the output file (optional)",""),ParamInteger("block","With files: cells per block",1024,16,100000)},
        {ToolOutput("result","Map","The statistic (with maps)")},
        [](ToolContext & ctx)
        {
            SeriesSpec s;
            s.method = ctx.args.GetText("method","median");
            s.at = OptDate(ctx.args.GetText("at","")); s.from = OptDate(ctx.args.GetText("ref_from","")); s.to = OptDate(ctx.args.GetText("ref_to",""));
            std::string err;
            std::vector<std::string> files = FilesOf(ctx.args.GetText("files",""),ctx.args.GetText("folder",""),ctx.args.GetText("pattern","*.tif"));
            std::vector<std::string> names = SeriesNames(s.method);
            if(!files.empty())
            {
                std::vector<double> t;
                if(!DatesOf(files,ctx.args.GetText("dates",""),t,err)) { ctx.error = err; return false; }
                std::vector<std::string> masks = fhstream::Split(ctx.args.GetText("masks",""),';');
                if(!masks.empty() && masks.size() != files.size()) { ctx.error = std::to_string(masks.size()) + " masks for " + std::to_string(files.size()) + " files"; return false; }
                std::string output = ctx.args.GetText("output","");
                if(output.empty()) output = (std::filesystem::path(files[0]).parent_path() / ("series_" + s.method + ".tif")).string();
                std::vector<std::string> inputs = files;
                inputs.insert(inputs.end(),masks.begin(),masks.end());
                fhstream::Options so;
                so.block = (int)(ctx.args.GetNumber("block",1024));
                size_t nf = files.size();
                auto row = fhstream::ParallelBlocks([&](fhstream::Block & b, std::string & e) -> bool
                {
                    std::vector<Grid> g = GridsOf(std::vector<const GeoMapf *>(b.in.begin(),b.in.end()));
                    std::vector<const Grid *> ser, mk;
                    for(size_t i = 0; i < g.size(); i++) (i < nf? ser : mk).push_back(&g[i]);
                    std::vector<Grid> out;
                    if(!SeriesOfCells(ser,mk,t,s,out,e)) return false;
                    for(Grid & o : out) b.out.push_back(fhfilt::ToMap(o,b.in[0]));
                    return true;
                },0);
                fhstream::Result res;
                if(!fhstream::Run(inputs,output,names,so,row,res,err,[&ctx](double f){ ctx.Progress(f); return !ctx.Cancelled(); })) { ctx.error = err; return false; }
                ctx.result_text = output;
                ctx.Log(s.method + " of " + std::to_string(nf) + " dates in " + std::to_string(res.blocks) + " blocks: " + output);
                return true;
            }
            std::vector<const GeoMapf *> maps = NamedBands(ctx,"maps",err);
            if(!err.empty() || maps.empty()) { ctx.error = err.empty()? std::string("Give files, a folder or maps") : err; return false; }
            std::vector<std::string> mn = fhstream::Split(ctx.args.GetText("maps",""),',');
            std::vector<double> t;
            if(!DatesOf(mn,ctx.args.GetText("dates",""),t,err)) { ctx.error = err; return false; }
            std::vector<const GeoMapf *> mm;
            if(!ctx.args.GetText("masks","").empty()) { mm = fhgis::MapsOfNames(ctx.args.GetText("masks",""),err); if(!err.empty()) { ctx.error = err; return false; } }
            std::vector<Grid> g = GridsOf(maps), gm = GridsOf(mm), out;
            if(!SeriesOfCells(Ptrs(g),Ptrs(gm),t,s,out,err)) { ctx.error = err; return false; }
            for(size_t k = 0; k < out.size(); k++) ctx.Output(fhfilt::ToMap(out[k],maps[0]),names[k],names[k],"TimeSeries");
            return true;
        });
}
