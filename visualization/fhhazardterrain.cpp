// The registration of the tools of fhhazardterrain.h: compiled once here, not again in every file that includes the header.
#include "../algorithms/rasteralgorithms/derivatives.h"
#include "../algorithms/rasteralgorithms/distancefield.h"
#include "../common/registry/toolregistry.h"
#include "../common/registry/clitools.h"
#include "fhdatasources.h"
#include "fhhazardterrain.h"

void FHRegisterHazardTerrainTools()
{
    using namespace fhgis;
    using namespace fhhazterrain;
    const std::string ch = "Terrain/Conditioning", cl = "Terrain/Landslides";

    Add("BreachDepressions","Breach depressions",ch,"Least-cost breaching of depressions (Lindsay 2016): from every pit, lowest first, the path that needs the least lowering of the terrain to a lower cell or the edge is cut into the elevation, falling eps per cell. Flow then follows roads, culverts and narrow valleys instead of filling the depression behind them, and the terrain changes far less than by filling. max_length (cells) and max_depth (m) limit a cut (0: none); pits that can not be breached within them are filled (fill=true) or left.",
        {"breach","breaching","lindsay","depressions","sinks","pits","fill","hydrological conditioning","least cost"},
        {ParamData("dem","The elevation","Map"),ParamInteger("max_length","Longest cut (cells; 0: no limit)",0,0,1000000),ParamNumber("max_depth","Deepest cut (m; 0: no limit)",0.0,0.0,1e6,"m"),
         ParamBool("fill","Fill what can not be breached",true),ParamNumber("eps","Drop per cell along a cut (m)",0.001,0.0,1.0,"m")},
        {ToolOutput("breached","Map","The breached elevation"),ToolOutput("cut","Map","How much was cut (m; negative: filled)")},
        [](ToolContext & ctx)
        {
            GeoMapf * dem = NeedMap(ctx,"dem","elevation");
            if(dem == nullptr) return false;
            BreachResult br;
            std::vector<float> z = Breach(dem,(int)(ctx.args.GetNumber("max_length",0)),ctx.args.GetNumber("max_depth",0.0),ctx.args.GetBool("fill",true),ctx.args.GetNumber("eps",0.001),br);
            GeoMapf * o = NewMV(dem), * d = NewMV(dem);
            int C = dem->nrCols();
            for(int r = 0; r < dem->nrRows(); r++) for(int c = 0; c < C; c++)
            {
                float v = z[(size_t)(r) * C + c];
                if(std::isnan(v)) continue;
                o->data[r][c] = v;
                d->data[r][c] = dem->data[r][c] - v;
            }
            char b[256];
            std::snprintf(b,sizeof(b),"%d pits: %d breached, %d filled, %d left; %.1f m3 cut",br.pits,br.breached,br.filled,br.left,br.cut_volume);
            ctx.Log(b);
            ctx.result_text = b;
            ctx.Output(o,"breached","Breached elevation","BreachDepressions");
            ctx.Output(d,"cut","Breached depth","BreachDepressions");
            return true;
        });

    Add("BurnCulverts","Burn culverts",ch,"Culverts through road embankments: where a stream (a map of streams, or the cells draining more than threshold m2) crosses a road (lines, as wide as width m), the cells under the road are lowered along the stream to a straight line from the stream bed above the road to the bed below it, so water passes the road as through a culvert or under a bridge. Lines of the culverts as shapes.",
        {"culvert","bridge","road","embankment","stream","burn","hydrological conditioning","crossing"},
        {ParamData("dem","The elevation","Map"),ParamData("roads","Roads (lines)","Shapes"),ParamData("streams","Streams (cells > 0; empty: from threshold)","Map",true),
         ParamNumber("threshold","Area that makes a stream (m2)",100000.0,0.0,1e15,"m2"),ParamNumber("width","Width of the roads (m)",15.0,0.0,1000.0,"m"),ParamInteger("max_cells","Longest culvert (cells)",20,1,10000)},
        {ToolOutput("burned","Map","The elevation with the culverts"),ToolOutput("culverts","Shapes","The culverts (lines)")},
        [](ToolContext & ctx)
        {
            GeoMapf * dem = NeedMap(ctx,"dem","elevation");
            ShapeFile * roads = dem? NeedShapes(ctx,"roads","roads") : nullptr;
            if(dem == nullptr || roads == nullptr) return false;
            GeoMapf * st = ctx.args.GetData<GeoMapf>("streams");
            if(st && !SameGrid(st,dem)) { ctx.error = "The streams need the grid of the elevation"; return false; }
            std::vector<fhgis::Path> paths;
            std::vector<char> road = LineCells(dem,roads,ctx.args.GetNumber("width",15.0),&paths);
            std::vector<Culvert> cv;
            std::vector<float> z = Culverts(dem,road,paths,st,ctx.args.GetNumber("threshold",100000.0),(int)(ctx.args.GetNumber("max_cells",20)),cv);
            GeoMapf * o = NewMV(dem);
            int C = dem->nrCols();
            for(int r = 0; r < dem->nrRows(); r++) for(int c = 0; c < C; c++) { float v = z[(size_t)(r) * C + c]; if(!std::isnan(v)) o->data[r][c] = v; }
            ShapeLayer * l = nullptr;
            ShapeFile * s = NewLayer(dem->projectionstring(),{"z_above","z_below","drop"},l);
            for(const Culvert & k : cv)
            {
                XY a = CenterOf(dem,k.r0,k.c0), b = CenterOf(dem,k.r1,k.c1);
                int f = AddLine(l,{a,b});
                if(f < 0) continue;
                l->SetFeatureAttribute(f,"z_above",k.z0); l->SetFeatureAttribute(f,"z_below",k.z1); l->SetFeatureAttribute(f,"drop",k.z0 - k.z1);
            }
            ctx.Log(std::to_string(cv.size()) + " culverts");
            ctx.result_text = std::to_string(cv.size()) + " culverts";
            ctx.Output(o,"burned","Elevation with culverts","BurnCulverts");
            ctx.Output(s,"culverts","Culverts","BurnCulverts");
            return true;
        });

    Add("LandslideSusceptibility","Landslide susceptibility",cl,"The landslide susceptibility workflow: mapping units (cells, or slope units as SlopeUnits), the factors per unit (their mean; classes: the most common), the factor of safety of the FastSlide model (infinite slope with soil depth, cohesion, friction angle, density, the water table as a fraction of the soil depth, and the peak ground acceleration of an earthquake) as one more factor, a model (logistic regression, random forest or boosting) trained on the units with and without landslides of an inventory (a map > 0, or shapes), and validation on a part of the units left out (test=0.3): the ROC curve and the AUC. The susceptibility (0-1) and five classes (by the quantiles of the units: very low to very high); the table of the ROC curve and the importance of the factors in the log.",
        {"landslide","susceptibility","slope units","logistic regression","random forest","roc","auc","inventory","fastslide","factor of safety","hazard"},
        {ParamData("dem","The elevation","Map"),ParamData("inventory","Landslides (a map > 0, or shapes)","Map",true),ParamData("inventory_shapes","Or landslides as shapes","Shapes",true),
         ParamText("factors","Factors (names of maps: lithology, land use, distance to roads, ...)",""),ParamChoice("units","Mapping units",{"slope_units","cells"},"slope_units"),
         ParamChoice("model","The model",{"logistic","forest","boost"},"logistic"),ParamBool("safety","The FastSlide factor of safety as a factor",true),
         ParamNumber("soil_depth","Soil depth (m)",1.5,0.01,100.0,"m"),ParamNumber("cohesion","Cohesion (Pa)",5000.0,0.0,1e7,"Pa"),ParamNumber("friction","Friction angle (degrees)",32.0,1.0,89.0,"degrees"),
         ParamNumber("density","Density of the soil (kg/m3)",1800.0,500.0,4000.0,"kg/m3"),ParamNumber("saturation","Water table (fraction of the soil depth)",0.5,0.0,1.0),ParamNumber("pga","Peak ground acceleration (m/s2)",0.0,0.0,50.0,"m/s2"),
         ParamNumber("min_share","A unit has landslides when this part of its cells has (0: any cell)",0.0,0.0,1.0),ParamNumber("test","Part of the units for validation",0.3,0.0,0.9),ParamInteger("seed","Seed of the random split",1,0,1000000),
         ParamNumber("unit_area","Slope units: smallest unit split (m2)",50000.0,0.0,1e12,"m2"),ParamNumber("cv_min","Slope units: circular variance kept",0.25,0.0,1.0)},
        {ToolOutput("susceptibility","Map","Susceptibility (0-1)"),ToolOutput("classes","Map","1 very low to 5 very high"),ToolOutput("units","Map","The mapping units"),ToolOutput("safety","Map","FastSlide factor of safety")},
        [](ToolContext & ctx)
        {
            GeoMapf * dem = NeedMap(ctx,"dem","elevation");
            if(dem == nullptr) return false;
            int R = dem->nrRows(), C = dem->nrCols();
            size_t N = (size_t)(R) * C;
            //the inventory as cells
            std::vector<char> slide(N,0);
            if(GeoMapf * inv = ctx.args.GetData<GeoMapf>("inventory"))
            {
                if(!SameGrid(inv,dem)) { ctx.error = "The inventory needs the grid of the elevation"; return false; }
                for(int r = 0; r < R; r++) for(int c = 0; c < C; c++) { float v = inv->data[r][c]; slide[(size_t)(r) * C + c] = !IsMV(v) && v > 0; }
            }else if(ShapeFile * s = ctx.args.GetData<ShapeFile>("inventory_shapes"))
            {
                bool warped = false;
                ShapeFile * w = LikeMap(s,dem,warped);
                for(int li = 0; w && li < w->GetLayerCount(); li++)
                {
                    ShapeLayer * l = w->GetLayer(li);
                    for(int fi = 0; fi < l->GetFeatureCount(); fi++)
                    {
                        std::vector<Poly> polys;
                        FeaturePolys(l->GetFeature(fi),polys);
                        for(const Poly & q : polys)
                        {
                            // the cells of the bounding box of the polygon
                            double x0 = 1e300, x1 = -1e300, y0 = 1e300, y1 = -1e300;
                            for(const XY & v : q.outer) { x0 = std::min(x0,v.first); x1 = std::max(x1,v.first); y0 = std::min(y0,v.second); y1 = std::max(y1,v.second); }
                            int ra, ca, rb, cb;
                            double cx = dem->cellSizeX(), cy = dem->cellSizeY();
                            ca = std::max(0,(int)(std::floor((std::min(x0,x1) - dem->west()) / cx)) - 1); cb = std::min(C - 1,(int)(std::floor((std::max(x0,x1) - dem->west()) / cx)) + 1);
                            ra = (int)(std::floor((y1 - dem->north()) / cy)); rb = (int)(std::floor((y0 - dem->north()) / cy));
                            if(ra > rb) std::swap(ra,rb);
                            ra = std::max(0,ra - 1); rb = std::min(R - 1,rb + 1);
                            for(int r = ra; r <= rb; r++) for(int c = ca; c <= cb; c++) { XY p = CenterOf(dem,r,c); if(PointInPoly(q,p.first,p.second)) slide[(size_t)(r) * C + c] = 1; }
                        }
                    }
                }
                std::vector<XY> pts = FeaturePoints(w);
                for(const XY & p : pts) { int r, c; if(CellOf(dem,p.first,p.second,r,c)) slide[(size_t)(r) * C + c] = 1; }
                Free(w,warped);
            }else { ctx.error = "Give the landslide inventory (a map or shapes)"; return false; }
            //the factors
            std::string err;
            std::vector<std::string> fnames = fhstream::Split(ctx.args.GetText("factors",""),',');
            std::vector<const GeoMapf *> factors = MapsOfNames(ctx.args.GetText("factors",""),err);
            if(!err.empty()) { ctx.error = err; return false; }
            for(const GeoMapf * f : factors) if(!SameGrid(f,dem)) { ctx.error = "The factors need the grid of the elevation"; return false; }
            // slope always; the factor of safety of FastSlide
            std::vector<double> slope = fhstream::SlopeOf(dem);
            std::unique_ptr<GeoMapf> fs;
            if(ctx.args.GetBool("safety",true))
            {
                double depth = ctx.args.GetNumber("soil_depth",1.5);
                std::unique_ptr<GeoMapf> sd(NewValue(dem,(float)(depth))), coh(NewValue(dem,(float)(ctx.args.GetNumber("cohesion",5000.0)))),
                    ifa(NewValue(dem,(float)(ctx.args.GetNumber("friction",32.0) * 3.14159265358979 / 180.0))), dens(NewValue(dem,(float)(ctx.args.GetNumber("density",1800.0)))),
                    wh(NewValue(dem,(float)(depth * ctx.args.GetNumber("saturation",0.5)))), pga(NewValue(dem,(float)(ctx.args.GetNumber("pga",0.0))));
                std::unique_ptr<GeoMapf> d0(dem->GetCopy());
                std::vector<GeoMapf *> r = AS_SlopeStabilityISS(d0.get(),sd.get(),coh.get(),ifa.get(),dens.get(),wh.get(),SoilWater::Table,pga.get(),1000.0f,false,1.0f,1.0f);
                if(!r.empty()) { fs.reset(r[0]); for(size_t k = 1; k < r.size(); k++) delete r[k]; }
            }
            //the mapping units
            std::vector<int> unit(N,0);
            int nu = 0;
            if(ctx.args.GetText("units","slope_units") == "slope_units")
            {
                size_t valid = 0;
                for(int r = 0; r < R; r++) for(int c = 0; c < C; c++) if(!IsMV(dem->data[r][c])) valid++;
                unit = fhstream::SlopeUnits(dem,0.25 * valid * CellArea(dem),ctx.args.GetNumber("unit_area",50000.0),ctx.args.GetNumber("cv_min",0.25),0.5,20,0.2 * ctx.args.GetNumber("unit_area",50000.0),nu);
            }else
            {
                for(size_t i = 0; i < N; i++) if(!IsMV(dem->data[(int)(i / C)][(int)(i % C)])) unit[i] = ++nu;
            }
            ctx.Progress(0.3,std::to_string(nu) + " units");
            //the statistics per unit: slope (mean, max), factor of safety (min, mean), factors (mean; classes: the most common)
            std::vector<std::string> names = {"slope_mean","slope_max"};
            if(fs) { names.push_back("safety_min"); names.push_back("safety_mean"); }
            for(size_t k = 0; k < factors.size(); k++) names.push_back(k < fnames.size()? fhstream::Trim(fnames[k]) : "factor" + std::to_string(k + 1));
            size_t nf = names.size();
            std::vector<std::vector<double>> sum((size_t)(nu) + 1,std::vector<double>(nf,0.0));
            std::vector<std::vector<double>> mx((size_t)(nu) + 1,std::vector<double>(nf,-1e300)), mn((size_t)(nu) + 1,std::vector<double>(nf,1e300));
            std::vector<std::vector<std::map<int,int>>> major(factors.size());
            for(auto & m : major) m.resize((size_t)(nu) + 1);
            std::vector<bool> classes_f(factors.size(),false);
            for(size_t k = 0; k < factors.size(); k++)
            {
                // integer maps with few values are classes
                std::set<int> u;
                bool integer = true;
                for(int r = 0; r < R && integer; r += std::max(1,R / 100)) for(int c = 0; c < C && integer; c += std::max(1,C / 100)) { float v = factors[k]->data[r][c]; if(IsMV(v)) continue; if(v != std::floor(v)) integer = false; else u.insert((int)(v)); }
                classes_f[k] = integer && u.size() <= 30;
            }
            std::vector<int> count((size_t)(nu) + 1,0), slides((size_t)(nu) + 1,0);
            for(size_t i = 0; i < N; i++)
            {
                int u = unit[i];
                if(u <= 0) continue;
                int r = (int)(i / C), c = (int)(i % C);
                count[(size_t)(u)]++;
                if(slide[i]) slides[(size_t)(u)]++;
                auto add = [&](size_t k, double v) { if(std::isnan(v)) return; sum[(size_t)(u)][k] += v; mx[(size_t)(u)][k] = std::max(mx[(size_t)(u)][k],v); mn[(size_t)(u)][k] = std::min(mn[(size_t)(u)][k],v); };
                double s = slope[i] * 180.0 / 3.14159265358979;   // SlopeOf gives the angle in radians
                add(0,s); add(1,s);
                size_t k0 = 2;
                if(fs) { float v = fs->data[r][c]; if(!IsMV(v)) { add(2,v); add(3,v); } k0 = 4; }
                for(size_t k = 0; k < factors.size(); k++)
                {
                    float v = factors[k]->data[r][c];
                    if(IsMV(v)) continue;
                    if(classes_f[k]) major[k][(size_t)(u)][(int)(v)]++;
                    else add(k0 + k,v);
                }
            }
            double min_share = ctx.args.GetNumber("min_share",0.0);
            fhml::Data d;
            std::vector<int> unit_of;
            for(int u = 1; u <= nu; u++)
            {
                if(count[(size_t)(u)] == 0) continue;
                std::vector<float> x(nf,NAN);
                x[0] = (float)(sum[(size_t)(u)][0] / count[(size_t)(u)]);
                x[1] = (float)(mx[(size_t)(u)][1]);
                size_t k0 = 2;
                if(fs) { x[2] = (float)(mn[(size_t)(u)][2]); x[3] = (float)(sum[(size_t)(u)][3] / count[(size_t)(u)]); k0 = 4; }
                for(size_t k = 0; k < factors.size(); k++)
                {
                    if(classes_f[k])
                    {
                        int best = 0, bc = -1;
                        for(auto & kv : major[k][(size_t)(u)]) if(kv.second > bc) { bc = kv.second; best = kv.first; }
                        x[k0 + k] = bc >= 0? (float)(best) : NAN;
                    }else x[k0 + k] = (float)(sum[(size_t)(u)][k0 + k] / count[(size_t)(u)]);
                }
                bool ok = true;
                for(float v : x) if(!std::isfinite(v)) ok = false;
                if(!ok) continue;
                d.x.push_back(x);
                d.y.push_back((slides[(size_t)(u)] > 0 && slides[(size_t)(u)] >= min_share * count[(size_t)(u)])? 1.0f : 0.0f);
                d.block.push_back(u);
                unit_of.push_back(u);
            }
            size_t npos = 0;
            for(float v : d.y) if(v > 0.5) npos++;
            if(npos < 3 || npos + 3 > d.y.size()) { ctx.error = "The inventory needs landslides in at least 3 units and units without them (" + std::to_string(npos) + " of " + std::to_string(d.y.size()) + " units have landslides; " + std::to_string(nu) + " mapping units, " + std::to_string(std::count(slide.begin(),slide.end(),1)) + " cells of landslides)"; return false; }
            // classes of a factor as one-hot columns for the logistic regression
            std::string kind = ctx.args.GetText("model","logistic");
            //the split into training and validation units
            std::mt19937 rng((unsigned)(ctx.args.GetNumber("seed",1)));
            std::vector<int> idx(d.x.size());
            std::iota(idx.begin(),idx.end(),0);
            std::shuffle(idx.begin(),idx.end(),rng);
            size_t ntest = (size_t)(std::floor(ctx.args.GetNumber("test",0.3) * idx.size()));
            std::vector<int> test(idx.begin(),idx.begin() + (long)(ntest)), train(idx.begin() + (long)(ntest),idx.end());
            fhml::Data dt;
            for(int i : train) { dt.x.push_back(d.x[(size_t)(i)]); dt.y.push_back(d.y[(size_t)(i)]); dt.block.push_back(d.block[(size_t)(i)]); }
            std::unique_ptr<fhml::Model> m = fhml::Make(kind == "logistic"? "glm" : kind);
            if(!m) { ctx.error = "Unknown model " + kind; return false; }
            m->task = fhml::Task::Binary;
            m->features = names;
            std::map<std::string,std::string> mo = {{"trees","200"},{"seed",std::to_string((int)(ctx.args.GetNumber("seed",1)))}};
            m->Fit(dt,mo);
            std::vector<double> p(d.x.size());
            for(size_t i = 0; i < d.x.size(); i++) { double o = 0; m->Predict(d.x[i].data(),&o); p[i] = o; }
            std::vector<double> pt;
            std::vector<float> yt;
            for(int i : (test.empty()? train : test)) { pt.push_back(p[(size_t)(i)]); yt.push_back(d.y[(size_t)(i)]); }
            double auc = fhml::Auc(pt,yt);
            std::vector<RocPoint> roc = Roc(pt,yt);
            //the importance: the drop of the AUC when a factor is shuffled
            fhml::Data dv;
            for(size_t q = 0; q < pt.size(); q++) { int i = (test.empty()? train : test)[q]; dv.x.push_back(d.x[(size_t)(i)]); dv.y.push_back(d.y[(size_t)(i)]); }
            std::vector<int> all(dv.x.size());
            std::iota(all.begin(),all.end(),0);
            std::string imp;
            for(size_t k = 0; k < nf; k++)
            {
                fhml::Score s = fhml::ScoreOf(*m,dv,all,(int)(k),7);
                char b[96];
                std::snprintf(b,sizeof(b),"%s%s %.3f",imp.empty()? "" : ", ",names[k].c_str(),auc - s.main);
                imp += b;
            }
            //the maps: susceptibility per unit, classes by the quantiles of the units (ties in the lower class)
            std::vector<double> sorted = p;
            std::sort(sorted.begin(),sorted.end());
            auto q = [&](double f) { return sorted[std::min(sorted.size() - 1,(size_t)(f * (sorted.size() - 1)))]; };
            double b1 = q(0.2), b2 = q(0.4), b3 = q(0.6), b4 = q(0.8);
            std::vector<double> pu((size_t)(nu) + 1,NAN);
            for(size_t i = 0; i < unit_of.size(); i++) pu[(size_t)(unit_of[i])] = p[i];
            GeoMapf * sm = NewMV(dem), * cm = NewMV(dem), * um = NewMV(dem);
            for(size_t i = 0; i < N; i++)
            {
                int u = unit[i];
                if(u <= 0) continue;
                int r = (int)(i / C), c = (int)(i % C);
                um->data[r][c] = (float)(u);
                double v = pu[(size_t)(u)];
                if(std::isnan(v)) continue;
                sm->data[r][c] = (float)(v);
                cm->data[r][c] = v <= b1? 1.0f : (v <= b2? 2.0f : (v <= b3? 3.0f : (v <= b4? 4.0f : 5.0f)));
            }
            // the share of the landslides in the very high and high classes: how well the map would have predicted them
            double sl_hi = 0, sl_all = 0;
            for(size_t i = 0; i < N; i++) if(slide[i]) { float v = cm->data[(int)(i / C)][(int)(i % C)]; if(IsMV(v)) continue; sl_all++; if(v >= 4) sl_hi++; }
            char b[256];
            std::snprintf(b,sizeof(b),"%d units (%zu with landslides), %s; AUC %.3f on %zu validation units; %.0f %% of the landslide cells in the high and very high classes",nu,npos,kind.c_str(),auc,test.size(),sl_all > 0? 100.0 * sl_hi / sl_all : 0.0);
            ctx.Log(b);
            ctx.Log("importance (drop of the AUC when shuffled): " + imp);
            std::string rt = "threshold,true_positive_rate,false_positive_rate";
            for(const RocPoint & r : roc) { char x[96]; std::snprintf(x,sizeof(x),"\n%.3f,%.4f,%.4f",r.threshold,r.tpr,r.fpr); rt += x; }
            ctx.Log("ROC curve:\n" + rt);
            ctx.result_text = b;
            ctx.Output(sm,"susceptibility","Landslide susceptibility","LandslideSusceptibility");
            SetClassNames(ctx.Output(cm,"classes","Susceptibility classes","LandslideSusceptibility"),{{1,"Very low"},{2,"Low"},{3,"Moderate"},{4,"High"},{5,"Very high"}});
            ctx.Output(um,"units","Mapping units","LandslideSusceptibility");
            if(fs) ctx.Output(fs.release(),"safety","Factor of safety (FastSlide)","LandslideSusceptibility");
            return true;
        });
}
