// The registration of the tools of fhterrainanalysis.h: compiled once here, not again in every file that includes the header.
#include "../algorithms/rasteralgorithms/derivatives.h"
#include "../algorithms/rasteralgorithms/distancefield.h"
#include "../common/registry/toolregistry.h"
#include "../common/registry/clitools.h"
#include "fhdatasources.h"
#include "fhterrainanalysis.h"

void FHRegisterTerrainAnalysisTools()
{
    using namespace fhterrain;
    const char * cat = "Terrain/Derivatives";
    auto sigma_of = [](ToolContext & ctx){ return ctx.args.GetText("method","horn") == "convolution"? std::max(0.5,ctx.args.GetNumber("radius",2.0)) : 0.0; };

    AddTool("TerrainSlope","Slope (kernels)",cat,"The steepness of the terrain with a choice of kernel: Horn, Zevenbergen-Thorne, or a convolution at a larger scale. In degrees, percent or as a fraction.",
        {"slope","gradient","steepness","horn","zevenbergen","convolution","kernel"},
        {ParamData("dem","The elevation model","Map"),Method(),Radius(),ParamChoice("units","The units of the slope",{"degrees","percent","fraction"},"degrees")},
        {ToolOutput("slope","Map","The slope")},
        [sigma_of](ToolContext & ctx)
        {
            GeoMapf * dem = NeedMap(ctx,"dem","elevation model");
            if(dem == nullptr) return false;
            std::string u = ctx.args.GetText("units","degrees");
            bool horn = ctx.args.GetText("method","horn") != "zevenbergen-thorne";
            GeoMapf * res = DerivMap(dem,sigma_of(ctx),horn,[u](const Derivs & d)
            {
                double g = std::sqrt(d.p * d.p + d.q * d.q);
                return u == "degrees"? std::atan(g) * 180.0/PI : (u == "percent"? 100.0 * g : g);
            });
            ctx.Output(res,"slope","Slope (" + u + ")","TerrainSlope");
            return true;
        });

    AddTool("TerrainAspect","Aspect",cat,"The direction the slope faces: degrees clockwise from the north (0 north, 90 east, 180 south, 270 west); -1 where the terrain is flat.",
        {"aspect","exposure","direction","orientation","northness"},
        {ParamData("dem","The elevation model","Map"),Method(),Radius()},
        {ToolOutput("aspect","Map","The aspect (degrees)")},
        [sigma_of](ToolContext & ctx)
        {
            GeoMapf * dem = NeedMap(ctx,"dem","elevation model");
            if(dem == nullptr) return false;
            bool horn = ctx.args.GetText("method","horn") != "zevenbergen-thorne";
            GeoMapf * res = DerivMap(dem,sigma_of(ctx),horn,[](const Derivs & d)
            {
                if(std::fabs(d.p) < 1e-12 && std::fabs(d.q) < 1e-12) return -1.0;
                //(the downslope direction, east and north components)
                double a = std::atan2(-d.p,-d.q) * 180.0/PI;
                return a < 0.0? a + 360.0 : a;
            });
            ctx.Output(res,"aspect","Aspect (degrees from the north)","TerrainAspect");
            return true;
        });

    AddTool("TerrainCurvature","Curvature",cat,"The curvature of the terrain (Zevenbergen-Thorne, 1/m): total (positive on hills, negative in valleys), profile (along the slope: negative where the slope steepens, the flow accelerates), planform (across the slope: positive where the flow spreads, negative where it converges), tangential and mean. Times 100 gives the values of ArcGIS.",
        {"curvature","profile","planform","plan","tangential","convex","concave","convergence"},
        {ParamData("dem","The elevation model","Map"),
         ParamChoice("type","Which curvature",{"total","profile","planform","tangential","mean"},"total"),
         ParamNumber("smoothing","Radius of a Gaussian smoothing of the terrain first (cells, 0: none): the curvature at a larger scale",0.0,0.0,500.0,"cells"),
         ParamBool("times_100","Times 100 (as ArcGIS)",false)},
        {ToolOutput("curvature","Map","The curvature")},
        [](ToolContext & ctx)
        {
            GeoMapf * dem = NeedMap(ctx,"dem","elevation model");
            if(dem == nullptr) return false;
            std::string type = ctx.args.GetText("type","total");
            double f100 = ctx.args.GetBool("times_100",false)? 100.0 : 1.0;
            GeoMapf * res = DerivMap(dem,ctx.args.GetNumber("smoothing",0.0),false,[type,f100](const Derivs & d)
            {
                double G = d.p, H = d.q, g2 = G * G + H * H;
                double v;
                if(type == "profile") v = g2 > 1e-12? -2.0 * (d.D * G * G + d.E * H * H + d.F * G * H)/g2 : 0.0;
                else if(type == "planform") v = g2 > 1e-12? 2.0 * (d.D * H * H + d.E * G * G - d.F * G * H)/g2 : 0.0;
                else if(type == "tangential") v = g2 > 1e-12? 2.0 * (d.D * H * H + d.E * G * G - d.F * G * H)/(g2 * std::sqrt(1.0 + g2)) : 0.0;
                else if(type == "mean") v = -(d.D + d.E);
                else v = -2.0 * (d.D + d.E);
                return v * f100;
            });
            ctx.Output(res,"curvature","Curvature (" + type + ", 1/m" + (f100 > 1.0? " x 100" : "") + ")","TerrainCurvature");
            return true;
        });

    AddTool("TerrainRuggedness","Terrain ruggedness index",cat,"The terrain ruggedness index of Riley: the square root of the sum of the squared differences of a cell with its 8 neighbours (m). Below 80 m level, above 500 m extremely rugged (for 90 m cells).",
        {"ruggedness","tri","riley","rough","relief"},
        {ParamData("dem","The elevation model","Map"),ParamChoice("variant","Riley: square root of the summed squares; mean: the mean absolute difference (Wilson)",{"riley","mean"},"riley")},
        {ToolOutput("tri","Map","The ruggedness (m)")},
        [](ToolContext & ctx)
        {
            GeoMapf * dem = NeedMap(ctx,"dem","elevation model");
            if(dem == nullptr) return false;
            bool mean = ctx.args.GetText("variant","riley") == "mean";
            GeoMapf * out = dem->GetCopy();
            for(int r = 0; r < dem->nrRows(); r++)
            {
                for(int c = 0; c < dem->nrCols(); c++)
                {
                    double z[9];
                    if(!Window(dem,r,c,z)) continue;
                    double s = 0.0;
                    for(int k = 0; k < 9; k++) s += mean? std::fabs(z[k] - z[4]) : (z[k] - z[4]) * (z[k] - z[4]);
                    out->data[r][c] = (float)(mean? s/8.0 : std::sqrt(s));
                }
            }
            ctx.Output(out,"tri","Terrain ruggedness index (m)","TerrainRuggedness");
            return true;
        });

    AddTool("TerrainRoughness","Roughness",cat,"The roughness of the terrain in a window around every cell: the range (highest minus lowest, as GDAL), the standard deviation, or the standard deviation of the terrain minus its smoothed form (the small bumps only).",
        {"roughness","range","standard deviation","texture","relief"},
        {ParamData("dem","The elevation model","Map"),ParamChoice("statistic","The measure of the roughness",{"range","standard deviation","residual"},"range"),Radius(1.0)},
        {ToolOutput("roughness","Map","The roughness (m)")},
        [](ToolContext & ctx)
        {
            GeoMapf * dem = NeedMap(ctx,"dem","elevation model");
            if(dem == nullptr) return false;
            std::string st = ctx.args.GetText("statistic","range");
            int n = std::max(1,(int)(std::lround(ctx.args.GetNumber("radius",1.0))));
            GeoMapf * src = dem;
            GeoMapf * resid = nullptr;
            if(st == "residual")
            {
                GeoMapf * sm = Smooth(dem,n);
                resid = dem->GetCopy();
                for(int r = 0; r < dem->nrRows(); r++)
                    for(int c = 0; c < dem->nrCols(); c++)
                        if(!pcr::isMV(dem->data[r][c]) && !pcr::isMV(sm->data[r][c])) resid->data[r][c] = dem->data[r][c] - sm->data[r][c];
                delete sm;
                src = resid;
            }
            GeoMapf * out = WindowMap(src,n,[st](float, const std::vector<double> & v)
            {
                if(v.empty()) return 0.0;
                if(st == "range") return *std::max_element(v.begin(),v.end()) - *std::min_element(v.begin(),v.end());
                double m = 0.0, s = 0.0;
                for(double x : v) m += x;
                m /= v.size();
                for(double x : v) s += (x - m) * (x - m);
                return std::sqrt(s/v.size());
            });
            delete resid;
            ctx.Output(out,"roughness","Roughness (" + st + ", m)","TerrainRoughness");
            return true;
        });

    AddTool("TerrainPosition","Topographic position index",cat,"The height of a cell above (positive: ridges, hilltops) or below (negative: valleys) the mean of the terrain in a window around it (m). Small windows find small features, large windows landforms.",
        {"tpi","topographic position","landform","ridge","valley"},
        {ParamData("dem","The elevation model","Map"),Radius(10.0)},
        {ToolOutput("tpi","Map","The topographic position (m)")},
        [](ToolContext & ctx)
        {
            GeoMapf * dem = NeedMap(ctx,"dem","elevation model");
            if(dem == nullptr) return false;
            int n = std::max(1,(int)(std::lround(ctx.args.GetNumber("radius",10.0))));
            //(the mean of the window with a box sum of the rows and columns: fast for large windows)
            GeoMapf * out = dem->GetCopy();
            int rows = dem->nrRows(), cols = dem->nrCols();
            std::vector<double> S((size_t)(rows + 1) * (cols + 1),0.0), N((size_t)(rows + 1) * (cols + 1),0.0);
            for(int r = 0; r < rows; r++)
            {
                for(int c = 0; c < cols; c++)
                {
                    float v = dem->data[r][c];
                    bool ok = !pcr::isMV(v) && std::isfinite(v);
                    size_t i = (size_t)(r + 1) * (cols + 1) + c + 1;
                    S[i] = (ok? v : 0.0) + S[i - 1] + S[i - cols - 1] - S[i - cols - 2];
                    N[i] = (ok? 1.0 : 0.0) + N[i - 1] + N[i - cols - 1] - N[i - cols - 2];
                }
            }
            auto box = [&](const std::vector<double> & A, int r0, int c0, int r1, int c1)
            {
                return A[(size_t)(r1 + 1) * (cols + 1) + c1 + 1] - A[(size_t)(r0) * (cols + 1) + c1 + 1] - A[(size_t)(r1 + 1) * (cols + 1) + c0] + A[(size_t)(r0) * (cols + 1) + c0];
            };
            for(int r = 0; r < rows; r++)
            {
                for(int c = 0; c < cols; c++)
                {
                    if(pcr::isMV(dem->data[r][c])) continue;
                    int r0 = std::max(0,r - n), r1 = std::min(rows - 1,r + n), c0 = std::max(0,c - n), c1 = std::min(cols - 1,c + n);
                    double cnt = box(N,r0,c0,r1,c1);
                    if(cnt > 0.0) out->data[r][c] = (float)(dem->data[r][c] - box(S,r0,c0,r1,c1)/cnt);
                }
            }
            ctx.Output(out,"tpi","Topographic position index (m)","TerrainPosition");
            return true;
        });

    AddTool("TerrainHillshade","Hillshade","Terrain/Visualization","The terrain lit from a direction (0 dark to 255 lit), or from several directions at once (multidirectional, as GDAL: the shapes show whatever way they face).",
        {"hillshade","shaded relief","illumination","multidirectional"},
        {ParamData("dem","The elevation model","Map"),ParamNumber("azimuth","Direction of the light (degrees from the north)",315.0,0.0,360.0,"degrees"),
         ParamNumber("altitude","Height of the light above the horizon",45.0,1.0,90.0,"degrees"),ParamNumber("z_factor","Vertical exaggeration",1.0,0.01,100.0,""),
         ParamBool("multidirectional","Light from 4 directions (225, 270, 315, 360 degrees, weighted by the aspect)",false)},
        {ToolOutput("hillshade","Map","The hillshade (0 to 255)")},
        [](ToolContext & ctx)
        {
            GeoMapf * dem = NeedMap(ctx,"dem","elevation model");
            if(dem == nullptr) return false;
            double zf = ctx.args.GetNumber("z_factor",1.0);
            double alt = ctx.args.GetNumber("altitude",45.0) * PI/180.0;
            double az0 = ctx.args.GetNumber("azimuth",315.0);
            bool multi = ctx.args.GetBool("multidirectional",false);
            GeoMapf * res = DerivMap(dem,0.0,true,[=](const Derivs & d)
            {
                double p = d.p * zf, q = d.q * zf;
                double slope = std::atan(std::sqrt(p * p + q * q));
                double aspect = std::atan2(-p,-q);
                auto shade = [&](double az_deg)
                {
                    double az = az_deg * PI/180.0;
                    return std::max(0.0,std::cos(alt) * std::sin(slope) * std::cos(az - aspect) + std::sin(alt) * std::cos(slope));
                };
                if(!multi) return 255.0 * shade(az0);
                double sum = 0.0, wsum = 0.0;
                for(double a : {225.0,270.0,315.0,360.0})
                {
                    double w = std::pow(std::sin(aspect - a * PI/180.0),2.0) + 1e-6;
                    sum += w * shade(a);
                    wsum += w;
                }
                return 255.0 * sum/wsum;
            });
            ctx.Output(res,"hillshade","Hillshade","TerrainHillshade");
            return true;
        });

    AddTool("TerrainWetness","Topographic wetness index",cat,"ln(a / tan(slope)): a the upstream area per meter of contour (from the drain directions of the filled terrain), the slope at least 0.1 percent. High where water gathers on flat ground.",
        {"twi","wetness","topographic wetness","saturation","moisture"},
        {ParamData("dem","The elevation model","Map")},
        {ToolOutput("twi","Map","The topographic wetness index")},
        [](ToolContext & ctx)
        {
            GeoMapf * dem = NeedMap(ctx,"dem","elevation model");
            if(dem == nullptr) return false;
            ctx.Progress(0.2,"Drain directions");
            GeoMapf * ldd = fhhydro::Ldd(dem,false);
            ctx.Progress(0.6,"Upstream area");
            GeoMapf * area = fhhydro::UpstreamArea(ldd);
            double dx, dy;
            CellMeters(dem,dx,dy);
            GeoMapf * slope = DerivMap(dem,0.0,true,[](const Derivs & d){ return std::sqrt(d.p * d.p + d.q * d.q); });
            GeoMapf * out = dem->GetCopy();
            for(int r = 0; r < dem->nrRows(); r++)
            {
                for(int c = 0; c < dem->nrCols(); c++)
                {
                    if(pcr::isMV(dem->data[r][c]) || pcr::isMV(area->data[r][c]) || pcr::isMV(slope->data[r][c]))
                    {
                        pcr::setMV(out->data[r][c]);
                        continue;
                    }
                    double a = area->data[r][c]/std::sqrt(dx * dy);
                    out->data[r][c] = (float)(std::log(std::max(1e-6,a)/std::max(0.001,(double)(slope->data[r][c]))));
                }
            }
            delete ldd;
            delete area;
            delete slope;
            ctx.Output(out,"twi","Topographic wetness index","TerrainWetness");
            return true;
        });

    AddTool("TerrainSmooth","Smooth the terrain","Terrain/Filters","The elevation model smoothed with a Gaussian (a convolution) of a radius in cells: less noise, the larger forms stay.",
        {"smooth","gaussian","filter","convolution","blur","denoise"},
        {ParamData("dem","The elevation model","Map"),Radius(2.0)},
        {ToolOutput("smoothed","Map","The smoothed elevation")},
        [](ToolContext & ctx)
        {
            GeoMapf * dem = NeedMap(ctx,"dem","elevation model");
            if(dem == nullptr) return false;
            ctx.Output(Smooth(dem,std::max(0.0,ctx.args.GetNumber("radius",2.0))),"smoothed","Smoothed elevation","TerrainSmooth");
            return true;
        });

    AddTool("ObjectMask","Object mask","Terrain/Objects","The objects that stand out of the terrain (buildings, trees, embankments): their height above the terrain and a mask of them (1 object, 0 ground). The terrain comes from a terrain model, or is estimated from the surface model alone with a morphological opening (the lowest level in a window, then the highest: what is narrower than the window goes).",
        {"object","mask","building","vegetation","ndsm","normalized dsm","height above ground","opening"},
        {ParamData("dsm","The surface model (with the objects)","Map"),ParamData("dtm","The terrain model (empty: estimated from the surface model)","Map",true),
         ParamNumber("window","The size of the widest object, for the estimate of the terrain",40.0,1.0,10000.0,"m"),
         ParamNumber("min_height","The least height of an object",2.0,0.0,1000.0,"m"),
         ParamNumber("min_size","The least size of an object (smaller ones are left out of the mask)",4.0,0.0,1e6,"cells")},
        {ToolOutput("mask","Map","The objects (1) and ground (0)"),ToolOutput("object_height","Map","The height above the terrain (m)")},
        [](ToolContext & ctx)
        {
            GeoMapf * dsm = NeedMap(ctx,"dsm","surface model");
            if(dsm == nullptr) return false;
            GeoMapf * dtm = ctx.args.GetData<GeoMapf>("dtm");
            std::unique_ptr<GeoMapf> est;
            if(dtm != nullptr && (dtm->nrRows() != dsm->nrRows() || dtm->nrCols() != dsm->nrCols()))
            {
                ctx.error = "The terrain model is not on the grid of the surface model (resample it first)";
                return false;
            }
            if(dtm == nullptr)
            {
                double dx, dy;
                CellMeters(dsm,dx,dy);
                int n = std::max(1,(int)(std::lround(0.5 * ctx.args.GetNumber("window",40.0)/std::max(1e-6,std::min(dx,dy)))));
                ctx.Progress(0.2,"Estimating the terrain (opening)");
                GeoMapf * mn = MinMaxFilter(dsm,n,false);
                est.reset(MinMaxFilter(mn,n,true));
                delete mn;
                dtm = est.get();
            }
            double hmin = ctx.args.GetNumber("min_height",2.0);
            GeoMapf * h = dsm->GetCopy();
            GeoMapf * mask = dsm->GetCopy0();
            for(int r = 0; r < dsm->nrRows(); r++)
            {
                for(int c = 0; c < dsm->nrCols(); c++)
                {
                    float a = dsm->data[r][c], b = dtm->data[r][c];
                    if(pcr::isMV(a) || pcr::isMV(b))
                    {
                        pcr::setMV(h->data[r][c]);
                        pcr::setMV(mask->data[r][c]);
                        continue;
                    }
                    h->data[r][c] = std::max(0.0f,a - b);
                    mask->data[r][c] = (a - b) >= hmin? 1.0f : 0.0f;
                }
            }
            //(objects smaller than the least size out: the connected cells of the mask counted)
            double min_size = ctx.args.GetNumber("min_size",4.0);
            if(min_size > 1.0)
            {
                int rows = mask->nrRows(), cols = mask->nrCols();
                std::vector<int> lab((size_t)(rows) * cols,0);
                std::vector<int> stack;
                int next = 0;
                for(int r = 0; r < rows; r++)
                {
                    for(int c = 0; c < cols; c++)
                    {
                        size_t i = (size_t)(r) * cols + c;
                        if(lab[i] != 0 || pcr::isMV(mask->data[r][c]) || mask->data[r][c] < 0.5f) continue;
                        next++;
                        std::vector<size_t> cells;
                        stack.assign(1,(int)(i));
                        lab[i] = next;
                        while(!stack.empty())
                        {
                            size_t j = (size_t)(stack.back());
                            stack.pop_back();
                            cells.push_back(j);
                            int rr = (int)(j/cols), cc = (int)(j % cols);
                            for(int dr = -1; dr <= 1; dr++)
                                for(int dc = -1; dc <= 1; dc++)
                                {
                                    int r2 = rr + dr, c2 = cc + dc;
                                    if(r2 < 0 || c2 < 0 || r2 >= rows || c2 >= cols) continue;
                                    size_t k = (size_t)(r2) * cols + c2;
                                    if(lab[k] != 0 || pcr::isMV(mask->data[r2][c2]) || mask->data[r2][c2] < 0.5f) continue;
                                    lab[k] = next;
                                    stack.push_back((int)(k));
                                }
                        }
                        if((double)(cells.size()) < min_size)
                        {
                            for(size_t j : cells) mask->data[(int)(j/cols)][(int)(j % cols)] = 0.0f;
                        }
                    }
                }
            }
            ctx.Output(mask,"mask","Object mask (1 object, 0 ground)","ObjectMask");
            ctx.Output(h,"object_height","Height of the objects above the terrain (m)","ObjectMask");
            return true;
        });
}
