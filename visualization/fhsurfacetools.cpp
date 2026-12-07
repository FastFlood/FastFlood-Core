// The registration of the tools of fhsurfacetools.h: compiled once here, not again in every file that includes the header.
#include "../algorithms/rasteralgorithms/derivatives.h"
#include "../algorithms/rasteralgorithms/distancefield.h"
#include "../common/registry/toolregistry.h"
#include "../common/registry/clitools.h"
#include "fhdatasources.h"
#include "fhsurfacetools.h"
#include "../algorithms/timeseries/kriging.h"

void FHRegisterSurfaceTools()
{
    using namespace fhgis;
    const std::string cat = "Interpolation";
    Add("ThiessenPolygons","Thiessen polygons",cat,"The Voronoi (Thiessen) polygons of points: for every point the area that is closer to it than to any other point, with the attributes of the point and its area. Inside the extent of the points with a margin, or of a map. For the areal rain of gauges see ThiessenRainfall.",
        {"thiessen","voronoi","v.voronoi","nearest","polygons","rain gauges","proximity"},
        {ParamData("points","The points","Shapes"),ParamData("extent","A map that sets the extent (empty: the points with a margin)","Map",true),ParamNumber("margin","Margin around the points (part of their extent)",0.1,0.0,10.0)},
        {ToolOutput("polygons","Shapes","Thiessen polygons")},
        [](ToolContext & ctx)
        {
            ShapeFile * s = NeedShapes(ctx,"points","points");
            if(s == nullptr) return false;
            std::vector<fhsurf::Pt> p = fhsurf::PointsOf(s,"");
            if(p.size() < 2) { ctx.error = "At least 2 points"; return false; }
            double x0 = 1e300, y0 = 1e300, x1 = -1e300, y1 = -1e300;
            GeoMapf * ex = ctx.args.GetData<GeoMapf>("extent");
            if(ex) { x0 = ex->west(); x1 = ex->west() + ex->nrCols() * ex->cellSizeX(); y1 = ex->north(); y0 = ex->north() + ex->nrRows() * ex->cellSizeY(); if(x0 > x1) std::swap(x0,x1); if(y0 > y1) std::swap(y0,y1); }
            else
            {
                for(auto & q : p) { x0 = std::min(x0,q.x); y0 = std::min(y0,q.y); x1 = std::max(x1,q.x); y1 = std::max(y1,q.y); }
                double m = ctx.args.GetNumber("margin",0.1) * std::max(x1 - x0,y1 - y0) + 1e-6;
                x0 -= m; y0 -= m; x1 += m; y1 += m;
            }
            std::vector<XY> xy;
            for(auto & q : p) xy.push_back({q.x,q.y});
            std::vector<Path> cells;
            std::vector<std::vector<int>> nb;
            fhsurf::Voronoi(xy,x0,y0,x1,y1,cells,nb);
            ShapeLayer * l = nullptr;
            ShapeFile * out = NewLayerLike(s,{"area"},l);
            ShapeLayer * src = s->GetLayer(0);
            AddAttributesOf(src,l);
            for(size_t i = 0; i < p.size(); i++)
            {
                if(cells[i].size() < 3) continue;
                Poly q;
                q.outer = cells[i];
                int f = AddPolygon(l,q);
                CopyAttributes(src,p[i].f,l,f);
                l->SetFeatureAttribute(f,"area",std::fabs(RingArea(cells[i])));
            }
            ctx.Output(out,"polygons","Thiessen polygons","ThiessenPolygons");
            return true;
        });
    Add("Delaunay","Delaunay triangulation",cat,"The Delaunay triangles of points (no point lies in the circle through the corners of a triangle; as v.delaunay), as polygons with the numbers of their points, or as their edges (lines).",
        {"delaunay","triangulation","tin","v.delaunay","triangles","mesh"},
        {ParamData("points","The points","Shapes"),ParamBool("lines","The edges as lines (else triangles)",false)},
        {ToolOutput("triangles","Shapes","Delaunay triangles")},
        [](ToolContext & ctx)
        {
            ShapeFile * s = NeedShapes(ctx,"points","points");
            if(s == nullptr) return false;
            std::vector<fhsurf::Pt> p = fhsurf::PointsOf(s,"");
            std::vector<XY> xy;
            for(auto & q : p) xy.push_back({q.x,q.y});
            std::vector<fhsurf::Tri> t = fhsurf::Delaunay(xy);
            if(t.empty()) { ctx.error = "No triangles (at least 3 points, not on one line)"; return false; }
            bool lines = ctx.args.GetBool("lines",false);
            ShapeLayer * l = nullptr;
            ShapeFile * out = NewLayerLike(s,lines? std::vector<std::string>{"from","to"} : std::vector<std::string>{"a","b","c","area"},l);
            std::set<std::pair<int,int>> done;
            for(auto & tr : t)
            {
                if(lines)
                {
                    int v[3] = {tr.a,tr.b,tr.c};
                    for(int k = 0; k < 3; k++)
                    {
                        int a = std::min(v[k],v[(k + 1) % 3]), b = std::max(v[k],v[(k + 1) % 3]);
                        if(!done.insert({a,b}).second) continue;
                        int f = AddLine(l,{xy[(size_t)(a)],xy[(size_t)(b)]});
                        l->SetFeatureAttribute(f,"from",(double)(p[(size_t)(a)].f + 1));
                        l->SetFeatureAttribute(f,"to",(double)(p[(size_t)(b)].f + 1));
                    }
                    continue;
                }
                Poly q;
                q.outer = {xy[(size_t)(tr.a)],xy[(size_t)(tr.b)],xy[(size_t)(tr.c)]};
                int f = AddPolygon(l,q);
                l->SetFeatureAttribute(f,"a",(double)(p[(size_t)(tr.a)].f + 1));
                l->SetFeatureAttribute(f,"b",(double)(p[(size_t)(tr.b)].f + 1));
                l->SetFeatureAttribute(f,"c",(double)(p[(size_t)(tr.c)].f + 1));
                l->SetFeatureAttribute(f,"area",std::fabs(RingArea(q.outer)));
            }
            ctx.Output(out,"triangles","Delaunay triangles","Delaunay");
            ctx.result_text = std::to_string(t.size()) + " triangles";
            return true;
        });
    auto pts = [](std::vector<ToolParam> extra)
    {
        std::vector<ToolParam> v = {ParamData("points","The points","Shapes"),ParamText("attribute","The attribute with the values","value"),ParamData("map","A map for the grid of the result (rows, columns, cells)","Map")};
        v.insert(v.end(),extra.begin(),extra.end());
        return v;
    };
    auto load = [](ToolContext & ctx, GeoMapf *& like, std::vector<fhsurf::Pt> & p) -> bool
    {
        ShapeFile * s = NeedShapes(ctx,"points","points");
        like = s? NeedMap(ctx,"map","map for the grid") : nullptr;
        if(s == nullptr || like == nullptr) return false;
        bool w = false;
        ShapeFile * s2 = LikeMap(s,like,w);
        p = fhsurf::PointsOf(s2,ctx.args.GetText("attribute","value"));
        Free(s2,w);
        if(p.size() < 3) { ctx.error = "At least 3 points with a value of " + ctx.args.GetText("attribute","value"); return false; }
        return true;
    };
    Add("InterpolateTIN","Interpolate over triangles",cat,"Linear interpolation of the values of points over their Delaunay triangles (a TIN). Cells outside the triangles get no value.",
        {"tin","triangulated","linear","interpolation","delaunay"},pts({}),{ToolOutput("surface","Map","The surface")},
        [load](ToolContext & ctx)
        {
            GeoMapf * like = nullptr;
            std::vector<fhsurf::Pt> p;
            if(!load(ctx,like,p)) return false;
            std::vector<XY> xy;
            for(auto & q : p) xy.push_back({q.x,q.y});
            ctx.Output(fhsurf::TinToMap(p,fhsurf::Delaunay(xy),like),"surface","Surface over triangles","InterpolateTIN");
            return true;
        });
    Add("InterpolateSpline","Interpolate with splines (RST)",cat,"The regularized spline with tension (Mitasova and Mitas 1993; as v.surf.rst): a smooth surface through or near the points. Tension: low makes a stiff plate, high a membrane; smooth: 0 goes through the points. Solved over overlapping segments of points. The report gives the leave-one-out error of the cross validation.",
        {"spline","rst","v.surf.rst","tension","interpolation","smooth","cross validation"},
        pts({ParamNumber("tension","Tension",40.0,0.001,1e5),ParamNumber("smooth","Smoothing (0: exact)",0.1,0.0,1e5),ParamInteger("segment","Cells of a segment",16,2,1000),ParamInteger("npmin","Points per segment at least",40,3,500),ParamInteger("npmax","Points per segment at most",120,3,800),ParamInteger("cross_validation","Points for the cross validation (0: none)",50,0,100000)}),
        {ToolOutput("surface","Map","The surface")},
        [load](ToolContext & ctx)
        {
            GeoMapf * like = nullptr;
            std::vector<fhsurf::Pt> p;
            if(!load(ctx,like,p)) return false;
            double norm = 1;
            double t = ctx.args.GetNumber("tension",40.0), s = ctx.args.GetNumber("smooth",0.1);
            size_t npmin = (size_t)(ctx.args.GetNumber("npmin",40)), npmax = std::max(npmin,(size_t)(ctx.args.GetNumber("npmax",120)));
            GeoMapf * m = fhsurf::SplineToMap(p,like,t,s,(int)(ctx.args.GetNumber("segment",16)),npmin,npmax,norm);
            ctx.Output(m,"surface","Spline surface","InterpolateSpline");
            int cv = (int)(ctx.args.GetNumber("cross_validation",50));
            if(cv > 0)
            {
                double e = fhsurf::SplineCrossValidation(p,t,s,norm,npmin,npmax,(size_t)(cv));
                ctx.result_text = "leave-one-out RMSE " + std::to_string(e);
                ctx.Log(ctx.result_text);
            }
            return true;
        });
    //kriging: the points (and a secondary map) to the grid of a map, the estimate and its standard deviation
    auto krig_points = [](const std::vector<fhsurf::Pt> & p)
    {
        fhts::Points k;
        for(const fhsurf::Pt & q : p) { k.x.push_back(q.x); k.y.push_back(q.y); k.v.push_back(q.z); }
        return fhts::CleanPoints(k);
    };
    auto krig_maps = [](ToolContext & ctx, const GeoMapf * like, const std::vector<double> & e, const std::vector<double> & var, const std::string & what)
    {
        GeoMapf * a = NewMV(like), * b = NewMV(like);
        size_t k = 0;
        for(int r = 0; r < like->nrRows(); r++) for(int c = 0; c < like->nrCols(); c++, k++)
        {
            if(std::isfinite(e[k])) a->data[r][c] = (float)(e[k]);
            if(std::isfinite(var[k])) b->data[r][c] = (float)(std::sqrt(var[k]));
        }
        ctx.Output(a,"estimate",what + ": the estimate",what);
        ctx.Output(b,"sd",what + ": the standard deviation (the uncertainty)",what);
    };
    auto centres = [](const GeoMapf * g, std::vector<double> & x, std::vector<double> & y)
    {
        for(int r = 0; r < g->nrRows(); r++) for(int c = 0; c < g->nrCols(); c++) { XY q = CenterOf(g,r,c); x.push_back(q.first); y.push_back(q.second); }
    };
    std::vector<std::string> models = {"auto","spherical","exponential","gaussian","linear"};
    Add("Kriging","Interpolate with kriging",cat,"Ordinary kriging: the values of points to every cell of a grid, with the standard deviation of the estimate (its uncertainty: small near the points, large far from them). The variogram is fitted to the points (model auto: the best of spherical, exponential, gaussian and linear, with a nugget); each cell uses its nearest points, in parallel, so large grids take seconds. The report gives the variogram.",
        {"kriging","ordinary kriging","variogram","geostatistics","uncertainty","interpolation","standard deviation","semivariogram"},
        pts({ParamChoice("model","The variogram model",models,"auto"),ParamInteger("neighbours","The nearest points of each cell",16,3,200)}),
        {ToolOutput("estimate","Map","The estimate"),ToolOutput("sd","Map","The standard deviation")},
        [load,krig_points,krig_maps,centres](ToolContext & ctx)
        {
            GeoMapf * like = nullptr;
            std::vector<fhsurf::Pt> p;
            if(!load(ctx,like,p)) return false;
            fhts::Points k = krig_points(p);
            double m = 0, s = 0;
            for(double v : k.v) m += v;
            m /= std::max<size_t>(1,k.v.size());
            for(double v : k.v) s += (v - m) * (v - m);
            fhts::Variogram vg = fhts::FitVariogram(fhts::Experimental(k),ctx.args.GetText("model","auto"),s / std::max<size_t>(1,k.v.size() - 1));
            std::vector<double> x, y, e, var;
            centres(like,x,y);
            fhts::KrigeMany(k,vg,x,y,(size_t)(ctx.args.GetNumber("neighbours",16)),e,var);
            krig_maps(ctx,like,e,var,"Kriging");
            ctx.result_text = "variogram " + vg.model + ": nugget " + std::to_string(vg.nugget) + ", sill " + std::to_string(vg.sill) + ", range " + std::to_string(vg.range);
            ctx.Log(ctx.result_text);
            return true;
        });
    Add("CoKriging","Interpolate with cokriging",cat,"Collocated cokriging: sparse points of a variable and a map of a correlated variable known everywhere (for example rain gauges and elevation, or temperature and elevation). The secondary map at each cell corrects the estimate, by their correlation; the result is on the grid of the secondary map, with the standard deviation of the estimate (smaller than of kriging alone where the correlation is strong). The report gives the correlation.",
        {"cokriging","co-kriging","collocated","kriging","secondary variable","external drift","geostatistics","uncertainty","interpolation"},
        pts({ParamChoice("model","The variogram model",models,"auto"),ParamInteger("neighbours","The nearest points of each cell",16,3,200)}),
        {ToolOutput("estimate","Map","The estimate"),ToolOutput("sd","Map","The standard deviation")},
        [load,krig_points,krig_maps,centres](ToolContext & ctx)
        {
            GeoMapf * sec = nullptr;
            std::vector<fhsurf::Pt> p;
            if(!load(ctx,sec,p)) return false;
            fhts::Points k = krig_points(p);
            std::vector<double> s0k;
            for(size_t i = 0; i < k.v.size(); i++)
            {
                int r, c;
                double v = NAN;
                if(CellOf(sec,k.x[i],k.y[i],r,c)) { float a = sec->data[r][c]; if(!pcr::isMV(a)) v = a; }
                s0k.push_back(v);
            }
            fhts::CoKrigingModel cm = fhts::FitCoKriging(k,s0k,ctx.args.GetText("model","auto"));
            std::vector<double> x, y, s0, e, var;
            centres(sec,x,y);
            for(int r = 0; r < sec->nrRows(); r++) for(int c = 0; c < sec->nrCols(); c++) { float a = sec->data[r][c]; s0.push_back(pcr::isMV(a)? (double)(NAN) : (double)(a)); }
            fhts::CoKrigeMany(k,cm,x,y,s0,(size_t)(ctx.args.GetNumber("neighbours",16)),e,var);
            krig_maps(ctx,sec,e,var,"CoKriging");
            ctx.result_text = "correlation with the secondary map " + std::to_string(cm.rho) + "; variogram " + cm.vg.model + ", range " + std::to_string(cm.vg.range);
            ctx.Log(ctx.result_text);
            return true;
        });
    Add("InterpolateBSpline","Interpolate with B-splines",cat,"A bicubic B-spline surface with knots every step (m), fitted to the points with Tikhonov smoothing (lambda; as v.surf.bspline), for many points (LiDAR, bathymetry). The report gives the error at the points.",
        {"bspline","v.surf.bspline","lidar","bathymetry","interpolation","smoothing","tikhonov"},
        pts({ParamNumber("step","Distance of the knots (m)",50.0,0.0001,1e7),ParamNumber("lambda","Smoothing",0.01,0.0,1e6),ParamInteger("iterations","Iterations of the solver at most",500,1,100000)}),
        {ToolOutput("surface","Map","The surface")},
        [load](ToolContext & ctx)
        {
            GeoMapf * like = nullptr;
            std::vector<fhsurf::Pt> p;
            if(!load(ctx,like,p)) return false;
            double rmse = 0;
            ctx.Output(fhsurf::BSplineToMap(p,like,ctx.args.GetNumber("step",50.0),ctx.args.GetNumber("lambda",0.01),(int)(ctx.args.GetNumber("iterations",500)),rmse),"surface","B-spline surface","InterpolateBSpline");
            ctx.result_text = "RMSE at the points " + std::to_string(rmse);
            return true;
        });
    Add("ThiessenRainfall","Thiessen rainfall of areas",cat,"The rain over areas (catchments) from gauges with Thiessen weights: the part of an area closest to each gauge. The areas get the attribute rain (the weighted value) and the report the weights of the gauges per area.",
        {"thiessen","areal rainfall","gauges","catchment rain","weights","hydrology"},
        {ParamData("gauges","Rain gauges (points)","Shapes"),ParamText("attribute","The attribute with the rain","value"),ParamData("areas","The areas (polygons)","Shapes")},
        {ToolOutput("areas_rain","Shapes","The areas with the rain")},
        [](ToolContext & ctx)
        {
            ShapeFile * g = NeedShapes(ctx,"gauges","gauges");
            ShapeFile * a = g? NeedShapes(ctx,"areas","areas") : nullptr;
            if(g == nullptr || a == nullptr) return false;
            bool w = false;
            ShapeFile * g2 = LikeShapes(g,a,w);
            std::vector<fhsurf::Pt> p = fhsurf::PointsOf(g2,ctx.args.GetText("attribute","value"));
            Free(g2,w);
            if(p.empty()) { ctx.error = "No gauges with a value"; return false; }
            ShapeLayer * al = a->GetLayer(0);
            double x0 = 1e300, y0 = 1e300, x1 = -1e300, y1 = -1e300;
            for(auto & q : p) { x0 = std::min(x0,q.x); y0 = std::min(y0,q.y); x1 = std::max(x1,q.x); y1 = std::max(y1,q.y); }
            std::vector<std::vector<Poly>> polys;
            for(int fi = 0; fi < al->GetFeatureCount(); fi++)
            {
                std::vector<Poly> v;
                FeaturePolys(al->GetFeature(fi),v);
                for(auto & q : v) for(auto & xy : q.outer) { x0 = std::min(x0,xy.first); y0 = std::min(y0,xy.second); x1 = std::max(x1,xy.first); y1 = std::max(y1,xy.second); }
                polys.push_back(v);
            }
            double m = 0.1 * std::max(x1 - x0,y1 - y0) + 1.0;
            std::vector<XY> xy;
            for(auto & q : p) xy.push_back({q.x,q.y});
            std::vector<Path> cells;
            std::vector<std::vector<int>> nb;
            if(p.size() == 1) cells = {{{x0 - m,y0 - m},{x1 + m,y0 - m},{x1 + m,y1 + m},{x0 - m,y1 + m}}};
            else fhsurf::Voronoi(xy,x0 - m,y0 - m,x1 + m,y1 + m,cells,nb);
            ShapeLayer * l = nullptr;
            ShapeFile * out = NewLayerLike(a,{"rain"},l);
            AddAttributesOf(al,l);
            std::ostringstream rep;
            rep.setf(std::ios::fixed);
            rep.precision(4);
            for(size_t fi = 0; fi < polys.size(); fi++)
            {
                double total = 0, rain = 0;
                std::vector<double> wts(p.size(),0.0);
                for(auto & q : polys[fi])
                {
                    for(size_t k = 0; k < p.size(); k++)
                    {
                        double ar = std::fabs(RingArea(ClipConvex(q.outer,cells[k])));
                        for(auto & h : q.holes) ar -= std::fabs(RingArea(ClipConvex(h,cells[k])));
                        wts[k] += ar;
                    }
                }
                for(double v : wts) total += v;
                rep << "area " << fi + 1 << ":";
                for(size_t k = 0; k < p.size(); k++) if(total > 0 && wts[k] > 0) { rain += wts[k] / total * p[k].z; rep << " gauge " << p[k].f + 1 << " " << wts[k] / total; }
                rep << " -> " << rain << "\n";
                Feature * f = new Feature();
                for(auto & q : polys[fi]) f->AddShape(MakePolygon(q));
                int id = l->AddFeature(f);
                CopyAttributes(al,(int)(fi),l,id);
                l->SetFeatureAttribute(id,"rain",total > 0? rain : std::nan(""));
            }
            ctx.Output(out,"areas_rain","Areas with the Thiessen rain","ThiessenRainfall");
            ctx.result_text = rep.str();
            ctx.Log(rep.str());
            return true;
        });
}
