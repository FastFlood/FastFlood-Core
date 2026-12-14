// The registration of the tools of fhgismore.h.
#include "../common/registry/toolregistry.h"
#include "../common/registry/clitools.h"
#include "fhdatasources.h"
#include "fhgismore.h"
#include "fhsurfacetools.h"
#include "fhanimation.h"
#include "fhmultiphase.h"
#include "fhwindrans.h"
#if FH_EXPERIMENTAL
#include "../experimental/multihazard/mhtools.h"
#endif
#include "fhgisanalysis.h"
#include "fhforecast.h"
#include "../algorithms/terrain/terrainindices.h"
#include "../algorithms/landscape/landscape.h"
#include "../algorithms/landscape/urbangrowth.h"
#include "../algorithms/classify/classify.h"
#include "../algorithms/classify/fuzzyrules.h"
#include "../algorithms/interpolation/costinterp.h"
#include "../algorithms/hydrology/evapotranspiration.h"
#include "../algorithms/hydrology/groundwater.h"
#include "../algorithms/visibility/visibility.h"
#include "../algorithms/terrain/landscapeevolution.h"
#include <sstream>
#include <ctime>

namespace
{
// the grids of maps of names (all of the rows and columns of the first)
bool GridsOf(ToolContext & ctx, const std::string & param, std::vector<fhalg::Grid> & g, const GeoMapf *& like)
{
    std::string err;
    std::vector<const GeoMapf *> m = fhgis::MapsOfNames(ctx.args.GetText(param,""),err);
    if(!err.empty()) { ctx.error = err; return false; }
    if(m.empty()) { ctx.error = "No bands"; return false; }
    for(const GeoMapf * x : m) if(!fhgis::SameGrid(x,m[0])) { ctx.error = "The bands need the same rows and columns"; return false; }
    like = m[0];
    for(const GeoMapf * x : m) g.push_back(fhgis::GridOf(x));
    return true;
}

// the day of the year of a date (yyyy-mm-dd) or a number
int DayOfYear(const std::string & s)
{
    int y = 0, mo = 0, d = 0;
    if(std::sscanf(s.c_str(),"%d-%d-%d",&y,&mo,&d) == 3)
    {
        static const int cum[12] = {0,31,59,90,120,151,181,212,243,273,304,334};
        bool leap = (y % 4 == 0 && y % 100 != 0) || y % 400 == 0;
        return cum[std::clamp(mo,1,12) - 1] + d + (leap && mo > 2? 1 : 0);
    }
    int n = std::atoi(s.c_str());
    return n >= 1 && n <= 366? n : 180;
}
}

void FHRegisterGisMoreTools()
{
    using namespace fhgis;
    FHRegisterVectorOverlayTools();
    FHRegisterAnimationTools();
    FHRegisterMultiphaseTools();
    FHRegisterWindRansTools();
#if FH_EXPERIMENTAL
    FHRegisterExperimentalTools();
#endif
    FHRegisterForecastTools();
    FHRegisterFireTools();
    const std::string terrain = "Terrain/Landforms";
    Add("ConvergenceIndex","Convergence index",terrain,"How much the slopes around a cell point to it (Koethe and Lehmeier; as r.convergence): the mean deviation of the aspect of the neighbours from the direction to the cell, scaled from -90 (all point to the cell: valleys, hollows) through 0 (a plane) to +90 (all point away: ridges, spurs). A radius above 1 uses the ring of cells at that distance; weighted by slope, flat neighbours count less.",
        {"convergence","r.convergence","valley","ridge","hollow","flow convergence","terrain"},
        {ParamData("dem","The elevation model","Map"),ParamInteger("radius","Radius of the ring of neighbours (cells)",1,1,100),ParamBool("slope_weighted","Weigh the neighbours by their slope",false)},
        {ToolOutput("convergence","Map","Convergence index (-90 convergent to +90 divergent)")},
        [](ToolContext & ctx)
        {
            GeoMapf * dem = NeedMap(ctx,"dem","elevation model");
            if(dem == nullptr) return false;
            fhalg::Grid g = fhalg::ConvergenceIndex(GridOf(dem),(int)(ctx.args.GetNumber("radius",1)),ctx.args.GetBool("slope_weighted",false));
            ctx.Output(MapOf(g,dem),"convergence","Convergence index","ConvergenceIndex");
            return true;
        });
    Add("ValleyBottomFlatness","Valley bottoms and ridge tops (MrVBF)",terrain,"The multi-resolution valley bottom flatness (MrVBF) and ridge top flatness (MrRTF) of Gallant and Dowling (2003; as r.valley.bottom): cells that are both flat and low (high for ridge tops) relative to their surroundings, tested at ever coarser resolutions (the cell size times 3 each step, a slope threshold halved each step). Values below 0.5 are not valley bottoms; 1 is the finest step, larger values are broader valley floors (depositional areas, deeper soils, floodplains).",
        {"mrvbf","mrrtf","valley bottom","r.valley.bottom","flatness","floodplain","deposition","ridge top","soil depth"},
        {ParamData("dem","The elevation model","Map"),ParamNumber("slope_threshold","Slope threshold of the finest step (%)",16.0,0.1,100.0,"%"),ParamInteger("steps","Steps (0: until the grid is small)",0,0,12),ParamBool("ridge_tops","Also the ridge top flatness (MrRTF)",true)},
        {ToolOutput("mrvbf","Map","Valley bottom flatness"),ToolOutput("mrrtf","Map","Ridge top flatness")},
        [](ToolContext & ctx)
        {
            GeoMapf * dem = NeedMap(ctx,"dem","elevation model");
            if(dem == nullptr) return false;
            fhalg::Grid g = GridOf(dem);
            double t = ctx.args.GetNumber("slope_threshold",16.0);
            int steps = (int)(ctx.args.GetNumber("steps",0));
            ctx.Output(MapOf(fhalg::MultiResolutionFlatness(g,false,t,steps),dem),"mrvbf","Valley bottom flatness (MrVBF)","ValleyBottomFlatness");
            if(ctx.args.GetBool("ridge_tops",true)) ctx.Output(MapOf(fhalg::MultiResolutionFlatness(g,true,t,steps),dem),"mrrtf","Ridge top flatness (MrRTF)","ValleyBottomFlatness");
            return true;
        });


    Add("LandscapeEvolution","Landscape evolution",terrain,"The change of a landscape over years to millennia by water and soil creep (in the spirit of r.landscape.evol): water flows over multiple flow directions, a cell takes up sediment where its flow can carry more than it brings (limited by the erodibility of the soil) and drops it where it brings more than it can carry (transport capacity Kt q^m S^n, q the discharge per unit width), so channels cut in and fans and floodplains build up; hillslopes creep by diffusion; uplift lifts all but the base level (the edges, or an outlet map). Outputs: the elevation at the end, the net change, and the erosion and deposition summed over the time; with a folder an animation of the elevation change (play it back with Home > Model > History).",
        {"landscape evolution","r.landscape.evol","erosion","deposition","sediment transport","soil creep","diffusion","geomorphology","uplift","fan"},
        {ParamData("dem","The elevation model","Map"),ParamNumber("years","Years to simulate",500.0,1.0,1e7,"yr"),ParamNumber("years_per_step","Years per step",10.0,0.01,1e5,"yr"),
         ParamNumber("rain","Effective runoff (m/yr)",0.8,0.0,20.0,"m/yr"),ParamNumber("kt","Transport capacity coefficient Kt",0.01,0.0,10.0),ParamNumber("ke","Erodibility coefficient Ke",0.002,0.0,10.0),
         ParamNumber("m","Exponent of the unit discharge",1.5,0.5,3.0),ParamNumber("n","Exponent of the slope",1.3,0.5,3.0),ParamNumber("creep","Soil creep (m2/yr)",0.01,0.0,10.0,"m2/yr"),
         ParamNumber("uplift","Uplift (m/yr)",0.0,-0.1,0.1,"m/yr"),ParamData("erodibility","Relative erodibility (multiplies Ke; optional)","Map",true),ParamData("outlets","Base level cells: values above 0 (optional; else the edges)","Map",true),
         ParamBool("fixed_edges","The edges are the base level",true),ParamText("folder","A folder for the animation (empty: none)",""),ParamInteger("frames","Frames of the animation",25,2,1000)},
        {ToolOutput("elevation","Map","The elevation at the end"),ToolOutput("change","Map","Net change (m)"),ToolOutput("erosion","Map","Erosion (m)"),ToolOutput("deposition","Map","Deposition (m)")},
        [](ToolContext & ctx)
        {
            GeoMapf * dem = NeedMap(ctx,"dem","elevation model");
            if(dem == nullptr) return false;
            fhalg::EvolutionOptions o;
            o.years_per_step = ctx.args.GetNumber("years_per_step",10.0);
            o.rain = ctx.args.GetNumber("rain",0.8); o.kt = ctx.args.GetNumber("kt",0.01); o.ke = ctx.args.GetNumber("ke",0.002);
            o.m = ctx.args.GetNumber("m",1.5); o.n = ctx.args.GetNumber("n",1.3); o.creep = ctx.args.GetNumber("creep",0.01); o.uplift = ctx.args.GetNumber("uplift",0.0);
            o.fixed_edges = ctx.args.GetBool("fixed_edges",true);
            fhalg::Grid z = GridOf(dem), z0 = z, ero = z.like(0.0f), dep = z.like(0.0f), ek, ou;
            const fhalg::Grid * pk = nullptr, * po = nullptr;
            if(GeoMapf * k = ctx.args.GetData<GeoMapf>("erodibility")) { if(!SameGrid(k,dem)) { ctx.error = "The erodibility needs the rows and columns of the elevation model"; return false; } ek = GridOf(k); pk = &ek; }
            if(GeoMapf * k = ctx.args.GetData<GeoMapf>("outlets")) { if(!SameGrid(k,dem)) { ctx.error = "The outlets need the rows and columns of the elevation model"; return false; } ou = GridOf(k); po = &ou; }
            int steps = std::max(1,(int)(std::ceil(ctx.args.GetNumber("years",500.0) / o.years_per_step)));
            std::string folder = ctx.args.GetText("folder","");
            int frames = std::min(steps + 1,(int)(ctx.args.GetNumber("frames",25)));
            FHAnimation anim(folder.empty()? "" : fhgisapi::ScriptPath(folder));
            anim.history.type = "landscape evolution";
            anim.timeline.start = 0; anim.timeline.end = steps * o.years_per_step; anim.timeline.frames = frames;
            auto frame = [&](int k)
            {
                if(folder.empty()) return true;
                fhalg::Grid ch = z;
                for(size_t i = 0; i < ch.v.size(); i++) if(std::isfinite(ch.v[i])) ch.v[i] -= z0.v[i];
                std::unique_ptr<GeoMapf> a(MapOf(ch,dem)), b(MapOf(z,dem));
                return anim.Add(k * o.years_per_step,"change (m)",a.get()) && anim.Add(k * o.years_per_step,"elevation (m)",b.get());
            };
            if(!frame(0)) { ctx.error = anim.error; return false; }
            int next = 1;
            for(int k = 1; k <= steps; k++)
            {
                if(ctx.Cancelled()) return false;
                fhalg::EvolutionStep s = fhalg::EvolveStep(z,o,pk,po);
                for(size_t i = 0; i < z.v.size(); i++) { ero.v[i] += s.erosion.v[i]; dep.v[i] += s.deposition.v[i]; }
                if(frames > 1 && (k == steps || (double)(k) >= (double)(next) * steps / (frames - 1))) { if(!frame(k)) { ctx.error = anim.error; return false; } next++; }
                ctx.Progress((double)(k) / steps,"Year " + std::to_string((long long)(k * o.years_per_step)));
            }
            fhalg::Grid ch = z;
            double net = 0;
            for(size_t i = 0; i < ch.v.size(); i++) if(std::isfinite(ch.v[i])) { ch.v[i] -= z0.v[i]; net += ch.v[i]; } else { ero.v[i] = dep.v[i] = fhalg::NaNf(); }
            ctx.Output(MapOf(z,dem),"elevation","Elevation after " + std::to_string((long long)(steps * o.years_per_step)) + " years","LandscapeEvolution");
            ctx.Output(MapOf(ch,dem),"change","Net elevation change (m)","LandscapeEvolution");
            ctx.Output(MapOf(ero,dem),"erosion","Erosion (m)","LandscapeEvolution");
            ctx.Output(MapOf(dep,dem),"deposition","Deposition (m)","LandscapeEvolution");
            ctx.result_text = std::to_string(steps) + " steps; net volume change " + std::to_string(net * z.dx * z.dy) + " m3";
            if(!folder.empty()) { std::string p = anim.Save(); if(p.empty()) { ctx.error = anim.error; return false; } ctx.result_text += "; animation " + p; }
            return true;
        });


    Add("Groundwater","Groundwater flow (3D)","Hydrology/Groundwater","Groundwater flow in layers below the terrain (in the spirit of r3.gwflow): a finite volume model of the confined flow equation with the hydraulic conductivity of every cell (horizontal, and vertical by the anisotropy), the specific storage, recharge on the top layer (mm per year), wells (points with a rate in m3/day, negative: pumping, and the layer), fixed heads where water levels are known (rivers, lakes, the sea: a map of heads; and optionally the edges at the starting head), and seepage: where the water would rise above the top it flows out (drains at the terrain), so valleys and streams take the water and the water table follows the terrain. Steady state, or days in implicit steps from a starting depth below the top. Solved by preconditioned conjugate gradients. Outputs the head of every layer, the depth of the groundwater below the top, and the Darcy velocity of the top layer; the report gives the water balance.",
        {"groundwater","r3.gwflow","r.gwflow","aquifer","darcy","hydraulic head","wells","recharge","drawdown","seepage","finite volume"},
        {ParamData("top","Elevation of the top of the aquifer (for example the terrain)","Map"),ParamInteger("layers","Layers",3,1,50),ParamNumber("thickness","Thickness of a layer (m)",10.0,0.1,10000.0,"m"),
         ParamNumber("conductivity","Horizontal hydraulic conductivity (m/day; without a map)",5.0,1e-8,1e5,"m/day"),ParamData("conductivity_map","Horizontal conductivity per cell (m/day, all layers; optional)","Map",true),
         ParamNumber("anisotropy","Vertical over horizontal conductivity",0.1,1e-6,10.0),ParamNumber("storage","Specific storage (1/m)",1e-4,1e-9,1.0,"1/m"),
         ParamNumber("recharge","Recharge (mm/yr; without a map)",200.0,-1e4,1e5,"mm/yr"),ParamData("recharge_map","Recharge per cell (mm/yr; optional)","Map",true),
         ParamData("fixed_heads","Fixed heads of the top layer (m; empty cells are free; optional)","Map",true),ParamBool("fixed_edges","The edges of all layers keep the starting head",false),ParamBool("seepage","Water that rises above the top seeps out (springs, streams, wet valleys)",true),
         ParamNumber("start_depth","Starting depth of the water below the top (m)",2.0,0.0,1000.0,"m"),
         ParamData("wells","Wells (points; optional)","Shapes",true),ParamText("rate_attribute","The attribute of the rate of a well (m3/day, negative: pumping)","rate"),ParamText("layer_attribute","The attribute of the layer of a well (1 is the top)","layer"),ParamNumber("default_rate","The rate of a well without the attribute (m3/day)",-500.0,-1e9,1e9),
         ParamNumber("days","Days (0: the steady state)",0.0,0.0,1e7,"day"),ParamInteger("steps","Steps over the days",10,1,100000)},
        {ToolOutput("head","Map","Head of the top layer (all layers as outputs)"),ToolOutput("depth","Map","Depth of the groundwater below the top (m)"),ToolOutput("velocity","Map","Darcy velocity of the top layer (m/day)")},
        [](ToolContext & ctx)
        {
            GeoMapf * top = NeedMap(ctx,"top","top of the aquifer");
            if(top == nullptr) return false;
            int R = top->nrRows(), C = top->nrCols();
            fhalg::Aquifer a;
            a.rows = R; a.cols = C; a.layers = (int)(ctx.args.GetNumber("layers",3));
            CellMeters(top,a.dx,a.dy);
            a.dz.assign((size_t)(a.layers),ctx.args.GetNumber("thickness",10.0));
            size_t N = a.N();
            a.kh.assign(N,NAN); a.kv.assign(N,NAN); a.ss.assign(N,ctx.args.GetNumber("storage",1e-4)); a.head0.assign(N,NAN); a.fixed.assign(N,NAN); a.source.assign(N,0.0);
            auto same = [&](const char * n) -> GeoMapf * { GeoMapf * m = ctx.args.GetData<GeoMapf>(n); if(m && !SameGrid(m,top)) { ctx.error = std::string("The map ") + n + " needs the rows and columns of the top"; return nullptr; } return m; };
            GeoMapf * km = same("conductivity_map"), * rm = same("recharge_map"), * fh = same("fixed_heads");
            if(!ctx.error.empty()) return false;
            double k0 = ctx.args.GetNumber("conductivity",5.0), an = ctx.args.GetNumber("anisotropy",0.1), r0 = ctx.args.GetNumber("recharge",200.0), d0 = ctx.args.GetNumber("start_depth",2.0);
            bool edges = ctx.args.GetBool("fixed_edges",false);
            for(int l = 0; l < a.layers; l++) for(int r = 0; r < R; r++) for(int c = 0; c < C; c++)
            {
                float t = top->data[r][c];
                if(IsMV(t)) continue;
                size_t i = a.Id(l,r,c);
                double k = km && !IsMV(km->data[r][c])? km->data[r][c] : k0;
                a.kh[i] = k; a.kv[i] = k * an;
                a.head0[i] = t - d0;
                if(edges && (r == 0 || c == 0 || r == R - 1 || c == C - 1)) a.fixed[i] = a.head0[i];
                if(l == 0)
                {
                    double rec = rm && !IsMV(rm->data[r][c])? rm->data[r][c] : r0;
                    a.source[i] += rec / 1000.0 / 365.25 * a.dx * a.dy;
                    if(fh && !IsMV(fh->data[r][c])) a.fixed[i] = fh->data[r][c];
                }
            }
            int nwells = 0;
            if(ShapeFile * w = ctx.args.GetData<ShapeFile>("wells"))
            {
                bool warped = false;
                ShapeFile * w2 = LikeMap(w,top,warped);
                std::string ra = ctx.args.GetText("rate_attribute","rate"), la = ctx.args.GetText("layer_attribute","layer");
                double dr = ctx.args.GetNumber("default_rate",-500.0);
                std::vector<XY> pts = FeaturePoints(w2);
                size_t k = 0;
                for(int li = 0; li < w2->GetLayerCount(); li++) for(int fi = 0; fi < w2->GetLayer(li)->GetFeatureCount(); fi++, k++)
                {
                    ShapeLayer * L = w2->GetLayer(li);
                    double rate = Attribute(L,ra,fi,dr);
                    int layer = std::clamp((int)(Attribute(L,la,fi,1.0)),1,a.layers) - 1;
                    int r, c;
                    if(k < pts.size() && std::isfinite(pts[k].first) && CellOf(top,pts[k].first,pts[k].second,r,c) && !IsMV(top->data[r][c])) { a.source[a.Id(layer,r,c)] += rate; nwells++; }
                }
                Free(w2,warped);
            }
            double days = ctx.args.GetNumber("days",0.0);
            int steps = (int)(ctx.args.GetNumber("steps",10));
            int seeping = 0;
            fhalg::GroundwaterResult res;
            if(ctx.args.GetBool("seepage",true))
            {
                std::vector<double> lim((size_t)(R) * C,NAN);
                for(int r = 0; r < R; r++) for(int c = 0; c < C; c++) if(!IsMV(top->data[r][c])) lim[(size_t)(r) * C + c] = top->data[r][c];
                res = fhalg::GroundwaterFlowSeepage(a,lim,days > 0? days / steps : 0.0,steps,&seeping);
            }
            else res = fhalg::GroundwaterFlow(a,days > 0? days / steps : 0.0,steps);
            for(int l = 0; l < a.layers; l++)
            {
                GeoMapf * m = NewMV(top);
                for(int r = 0; r < R; r++) for(int c = 0; c < C; c++) { double h = res.head[a.Id(l,r,c)]; if(std::isfinite(h)) m->data[r][c] = (float)(h); }
                ctx.Output(m,l == 0? std::string("head") : "head_layer" + std::to_string(l + 1),"Groundwater head of layer " + std::to_string(l + 1) + " (m)","Groundwater");
            }
            GeoMapf * dep = NewMV(top), * vel = NewMV(top);
            for(int r = 0; r < R; r++) for(int c = 0; c < C; c++)
            {
                size_t i = a.Id(0,r,c);
                if(!std::isfinite(res.head[i])) continue;
                dep->data[r][c] = (float)(top->data[r][c] - res.head[i]);
                vel->data[r][c] = (float)(std::sqrt(res.vx[i] * res.vx[i] + res.vy[i] * res.vy[i] + res.vz[i] * res.vz[i]));
            }
            ctx.Output(dep,"depth","Depth of the groundwater below the top (m; negative: above, seepage)","Groundwater");
            ctx.Output(vel,"velocity","Darcy velocity of the top layer (m/day)","Groundwater");
            const fhalg::GroundwaterBalance & B = res.balance;
            char b[400];
            std::snprintf(b,sizeof(b),"water balance (m3/day): recharge %.1f, wells in %.1f, wells out %.1f, from fixed heads %.1f, to fixed heads %.1f, seepage %.1f (%d cells), from storage %.1f; %d wells; %d iterations, residual %.1e",B.recharge,B.wells_in,B.wells_out,B.fixed_in,B.fixed_out,B.seepage,seeping,days > 0? B.storage / days : 0.0,nwells,B.iterations,B.residual);
            ctx.result_text = b;
            ctx.Log(ctx.result_text);
            return true;
        });

    const std::string land = "Landscape";
    Add("LandscapeMetrics","Landscape metrics",land,"The structure of a map of classes (land cover, habitats; as r.li and FRAGSTATS): the patches (8-connected cells of one class) with their area, perimeter and shape index, and per class the number of patches, area, share, mean patch size, largest patch index, edge density and mean shape. For the whole map: patch density, edge density, Shannon and Simpson diversity and evenness. The output map numbers the patches; the report gives the tables.",
        {"r.li","fragstats","landscape","patches","fragmentation","shannon","simpson","diversity","edge density","habitat"},
        {ParamData("classes","Map of classes (whole numbers)","Map")},
        {ToolOutput("patches","Map","The number of the patch of every cell"),ToolOutput("patch_area","Map","The area of the patch of every cell (ha)")},
        [](ToolContext & ctx)
        {
            GeoMapf * m = NeedMap(ctx,"classes","map of classes");
            if(m == nullptr) return false;
            fhalg::Grid g = GridOf(m);
            fhalg::LandscapeStats L = fhalg::Landscape(g);
            fhalg::Grid p = g.like(), a = g.like();
            for(size_t i = 0; i < g.size(); i++) if(L.label[i] >= 0) { p.v[i] = (float)(L.label[i] + 1); a.v[i] = (float)(L.patches[(size_t)(L.label[i])].area / 10000.0); }
            ctx.Output(MapOf(p,m),"patches","Patches","LandscapeMetrics");
            ctx.Output(MapOf(a,m),"patch_area","Area of the patch (ha)","LandscapeMetrics");
            ctx.result_text = fhalg::LandscapeReport(L);
            ctx.Log(ctx.result_text);
            return true;
        });
    Add("LandscapeWindow","Landscape metric in a window",land,"A landscape metric in a moving circle around every cell (as r.li with a moving window): richness (number of classes), shannon, simpson, evenness, dominance (ln of the richness minus Shannon), edge_density (m/ha, between different classes) or patch_density (patches touching the window, per 100 ha). Maps how diverse or fragmented the landscape is.",
        {"r.li","moving window","diversity","shannon","richness","fragmentation","landscape"},
        {ParamData("classes","Map of classes (whole numbers)","Map"),ParamChoice("metric","The metric",{"richness","shannon","simpson","evenness","dominance","edge_density","patch_density"},"shannon"),ParamInteger("radius","Radius of the window (cells)",5,1,200)},
        {ToolOutput("metric","Map","The metric")},
        [](ToolContext & ctx)
        {
            GeoMapf * m = NeedMap(ctx,"classes","map of classes");
            if(m == nullptr) return false;
            fhalg::Grid g = GridOf(m);
            std::string metric = ctx.args.GetText("metric","shannon");
            std::vector<int> label;
            if(metric == "patch_density") label = fhalg::Landscape(g).label;
            ctx.Output(MapOf(fhalg::LandscapeWindow(g,label,(int)(ctx.args.GetNumber("radius",5)),metric),m),"metric","Landscape " + metric,"LandscapeWindow");
            return true;
        });


    Add("UrbanGrowth","Urban growth (FUTURES)",land,"The growth of built-up land as patches (in the spirit of FUTURES, r.futures): the potential of every undeveloped cell is a logistic model of predictor maps (slope, distance to roads or the centre, ...) and the development pressure (the developed cells around it, 1 / distance^gamma within a radius, recomputed every step as the town grows); its coefficients are fitted to the change from an earlier development map to the present one (or given). Every step develops the demand (cells): seeds drawn by their potential grow into patches of a lognormal size into the neighbours with the highest potential (compactness 1) or at random (0). A mask (0 or empty) keeps cells free (water, protected land). Outputs: the step each cell is developed (0: already), the developed land at the end and the potential of the last step; the report gives the fitted coefficients; with a folder an animation.",
        {"urban growth","futures","r.futures","land change","development","logistic regression","patch growing","urbanization","scenario","sprawl"},
        {ParamData("developed","Developed land now (1 developed, 0 not)","Map"),ParamData("earlier","Developed land at an earlier date (to fit the potential)","Map",true),ParamText("predictors","Predictor maps (names, separated by commas)",""),
         ParamText("coefficients","Coefficients when there is no earlier map: intercept, one per predictor, the pressure",""),ParamData("mask","Where land can be developed (above 0; optional)","Map",true),
         ParamInteger("steps","Steps",10,1,1000),ParamInteger("demand","Cells to develop every step",100,1,100000000),ParamNumber("patch_mean","Mean patch size (cells)",20.0,1.0,1e6),ParamNumber("patch_sd","Spread of the patch sizes (sd of the log)",1.0,0.0,3.0),
         ParamNumber("compactness","Compactness of the patches (0 random, 1 the best neighbours)",0.6,0.0,1.0),ParamBool("pressure","Use the development pressure",true),ParamInteger("pressure_radius","Radius of the pressure (cells)",10,1,200),ParamNumber("pressure_gamma","Decay of the pressure with distance",1.5,0.0,5.0),
         ParamInteger("seed","Random seed",1,0,1e9),ParamText("folder","A folder for the animation (empty: none)","")},
        {ToolOutput("step","Map","The step each cell is developed (0: already)"),ToolOutput("developed","Map","Developed land at the end"),ToolOutput("potential","Map","Development potential of the last step")},
        [](ToolContext & ctx)
        {
            GeoMapf * dev = NeedMap(ctx,"developed","developed land");
            if(dev == nullptr) return false;
            std::vector<fhalg::Grid> pg;
            std::string err;
            std::string names = ctx.args.GetText("predictors","");
            if(!names.empty())
            {
                std::vector<const GeoMapf *> m = MapsOfNames(names,err);
                if(!err.empty()) { ctx.error = err; return false; }
                for(const GeoMapf * x : m) { if(!SameGrid(x,dev)) { ctx.error = "The predictors need the rows and columns of the developed land"; return false; } pg.push_back(GridOf(x)); }
            }
            std::vector<const fhalg::Grid *> pp;
            for(auto & g : pg) pp.push_back(&g);
            fhalg::Grid gd = GridOf(dev), ge, gm;
            const fhalg::Grid * pe = nullptr, * pm = nullptr;
            if(GeoMapf * e = ctx.args.GetData<GeoMapf>("earlier")) { if(!SameGrid(e,dev)) { ctx.error = "The earlier map needs the rows and columns of the developed land"; return false; } ge = GridOf(e); pe = &ge; }
            if(GeoMapf * e = ctx.args.GetData<GeoMapf>("mask")) { if(!SameGrid(e,dev)) { ctx.error = "The mask needs the rows and columns of the developed land"; return false; } gm = GridOf(e); pm = &gm; }
            fhalg::UrbanOptions o;
            o.steps = (int)(ctx.args.GetNumber("steps",10)); o.demand = (long long)(ctx.args.GetNumber("demand",100));
            o.patch_mean = ctx.args.GetNumber("patch_mean",20.0); o.patch_sd = ctx.args.GetNumber("patch_sd",1.0); o.compactness = ctx.args.GetNumber("compactness",0.6);
            o.use_pressure = ctx.args.GetBool("pressure",true); o.pressure_radius = (int)(ctx.args.GetNumber("pressure_radius",10)); o.pressure_gamma = ctx.args.GetNumber("pressure_gamma",1.5);
            o.seed = (unsigned)(ctx.args.GetNumber("seed",1));
            std::vector<double> coef = Numbers(ctx.args.GetText("coefficients",""));
            std::string folder = ctx.args.GetText("folder","");
            FHAnimation anim(folder.empty()? "" : fhgisapi::ScriptPath(folder));
            anim.history.type = "urban growth";
            anim.timeline.start = 0; anim.timeline.end = o.steps; anim.timeline.frames = o.steps + 1;
            bool aok = true;
            if(!folder.empty()) { std::unique_ptr<GeoMapf> m(MapOf(gd,dev)); aok = anim.Add(0,"developed",m.get()); }
            fhalg::UrbanResult res = fhalg::UrbanGrowth(pp,gd,pe,pm,o,coef,&err,[&](int s, const fhalg::Grid & d)
            {
                ctx.Progress((double)(s) / o.steps,"Step " + std::to_string(s));
                if(!folder.empty() && aok) { std::unique_ptr<GeoMapf> m(MapOf(d,dev)); aok = anim.Add(s,"developed",m.get()); }
            });
            if(!err.empty()) { ctx.error = err; return false; }
            if(!aok) { ctx.error = anim.error; return false; }
            fhalg::Grid fin = gd;
            for(size_t i = 0; i < fin.v.size(); i++) fin.v[i] = std::isfinite(res.step.v[i])? 1.0f : (std::isfinite(gd.v[i])? 0.0f : fhalg::NaNf());
            ctx.Output(MapOf(res.step,dev),"step","The step of development (0: developed at the start)","UrbanGrowth");
            ctx.Output(MapOf(fin,dev),"developed","Developed land after " + std::to_string(o.steps) + " steps","UrbanGrowth");
            ctx.Output(MapOf(res.potential,dev),"potential","Development potential of the last step","UrbanGrowth");
            std::ostringstream rep;
            rep << res.developed << " cells developed; coefficients (intercept";
            for(size_t k = 0; k < pp.size(); k++) rep << ", predictor " << k + 1;
            if(o.use_pressure) rep << ", pressure";
            rep << "):";
            for(double b : res.model.coef) rep << " " << b;
            if(res.model.n > 0) rep << " (standardized; fitted to " << res.model.n << " cells, deviance " << res.model.deviance << ")";
            ctx.result_text = rep.str();
            if(!folder.empty()) { std::string p = anim.Save(); if(p.empty()) { ctx.error = anim.error; return false; } ctx.result_text += "; animation " + p; }
            return true;
        });

    const std::string img = "Imagery/Classification";
    Add("GaussianMixture","Clusters (Gaussian mixture)",img,"Unsupervised classes of bands (as i.gensigset and i.cluster): a mixture of Gaussians with full covariances fitted by expectation maximization (started from k-means++ seeds) on a sample of the cells. Unlike k-means the clusters can be stretched and of different sizes; every cell gets its most probable cluster (numbered by the mean of the first band) and the probability of it, low on the borders between clusters.",
        {"gmm","gaussian mixture","em","expectation maximization","i.gensigset","i.cluster","unsupervised","clustering","classification"},
        {ParamText("bands","The bands (names of maps, separated by commas)",""),ParamInteger("classes","Number of clusters",5,1,64),ParamInteger("iterations","Largest number of iterations",100,1,10000),ParamInteger("sample","Cells used for the fit",50000,100,10000000),ParamInteger("seed","Random seed",1,0,1e9)},
        {ToolOutput("classes","Map","The clusters"),ToolOutput("probability","Map","Probability of the cluster")},
        [](ToolContext & ctx)
        {
            std::vector<fhalg::Grid> g;
            const GeoMapf * like = nullptr;
            if(!GridsOf(ctx,"bands",g,like)) return false;
            std::vector<const fhalg::Grid *> b;
            for(auto & x : g) b.push_back(&x);
            fhalg::Grid cls, prob;
            std::vector<fhalg::Gaussian> comps;
            int k = (int)(ctx.args.GetNumber("classes",5));
            if(!fhalg::GaussianMixture(b,k,cls,prob,comps,(int)(ctx.args.GetNumber("iterations",100)),(size_t)(ctx.args.GetNumber("sample",50000)),(unsigned)(ctx.args.GetNumber("seed",1)))) { ctx.error = "Too few cells with all bands for " + std::to_string(k) + " clusters"; return false; }
            ctx.Output(MapOf(cls,like),"classes","Gaussian mixture clusters","GaussianMixture");
            ctx.Output(MapOf(prob,like),"probability","Probability of the cluster","GaussianMixture");
            std::ostringstream s;
            s << "cluster, weight, mean of the bands\n";
            for(size_t i = 0; i < comps.size(); i++) { s << i + 1 << ", " << comps[i].weight; for(double m : comps[i].mean) s << ", " << m; s << "\n"; }
            ctx.result_text = s.str();
            return true;
        });
    Add("ContextualClassification","Supervised classes with context (SMAP)",img,"Classes from training areas, like maximum likelihood, but with the context of the neighbours (in the spirit of i.smap): every class is a Gaussian of the bands; the classes are first solved on coarse blocks of a pyramid, then refined level by level, with a prior that neighbouring cells share a class. So no salt and pepper: a cell changes class only with enough support from the bands. Beta sets the strength of the neighbourhood (0: maximum likelihood per cell).",
        {"smap","i.smap","contextual","segmentation","markov random field","potts","supervised","classification","land cover"},
        {ParamText("bands","The bands (names of maps, separated by commas)",""),ParamData("training","Training areas: class codes > 0, other cells missing or 0","Map"),ParamNumber("beta","Strength of the neighbourhood",1.5,0.0,20.0),ParamInteger("levels","Levels of the pyramid",4,1,10)},
        {ToolOutput("classes","Map","The classes"),ToolOutput("probability","Map","Probability of the class of the cell (by the bands alone)")},
        [](ToolContext & ctx)
        {
            std::vector<fhalg::Grid> g;
            const GeoMapf * like = nullptr;
            if(!GridsOf(ctx,"bands",g,like)) return false;
            GeoMapf * tr = NeedMap(ctx,"training","training map");
            if(tr == nullptr) return false;
            if(!SameGrid(tr,like)) { ctx.error = "The training map needs the rows and columns of the bands"; return false; }
            std::vector<const fhalg::Grid *> b;
            for(auto & x : g) b.push_back(&x);
            fhalg::Grid cls, prob;
            std::string err;
            if(!fhalg::ContextualClassify(b,GridOf(tr),ctx.args.GetNumber("beta",1.5),(int)(ctx.args.GetNumber("levels",4)),cls,prob,err)) { ctx.error = err; return false; }
            ctx.Output(MapOf(cls,like),"classes","Contextual classes","ContextualClassification");
            ctx.Output(MapOf(prob,like),"probability","Probability of the class","ContextualClassification");
            size_t ok = 0, n = 0;
            for(int r = 0; r < tr->nrRows(); r++) for(int c = 0; c < tr->nrCols(); c++) { float v = tr->data[r][c]; if(IsMV(v) || v <= 0) continue; n++; if((int)(std::lround(v)) == (int)(cls.at(r,c))) ok++; }
            ctx.result_text = "training cells classified as their class: " + std::to_string(n? 100.0 * ok / n : 0.0) + "%";
            return true;
        });
    Add("FuzzyRules","Fuzzy rule system",img,"Gradual classes from rules (as r.fuzzy.system). Variables: name = map, separated by commas (slope = slope_map, wet = twi). Sets: per variable its fuzzy sets as trapezoids a b c d (0 below a, 1 from b to c, 0 above d; three numbers make a triangle), sets separated by ; or commas, variables by | or new lines (slope: flat = 0 0 2 5; steep = 10 20 90 90 | wet: high = 8 12 30 30). Rules: class = expression with & (and: minimum), | (or: maximum), ! (not) and brackets, separated by ; or commas (wetland = slope.flat & wet.high; ridge = slope.steep & !wet.high). Every cell gets the rule with the highest truth (0 when none reaches the threshold), the truth of it, and a map of the truth of every rule.",
        {"fuzzy","r.fuzzy.system","rules","membership","fuzzy logic","classification","expert system","multi criteria"},
        {ParamText("variables","Variables: name = map, ...",""),ParamText("sets","Fuzzy sets: var: set = a b c d; ... | var: ...",""),ParamText("rules","Rules: class = expression; ...",""),ParamNumber("threshold","Lowest truth for a class",0.1,0.0,1.0)},
        {ToolOutput("classes","Map","The rule with the highest truth"),ToolOutput("truth","Map","The truth of that rule")},
        [](ToolContext & ctx)
        {
            std::map<std::string,std::map<std::string,fhalg::FuzzySet>> sets;
            std::vector<fhalg::FuzzyRule> rules;
            std::string err;
            if(!fhalg::ParseFuzzySets(ctx.args.GetText("sets",""),sets,err) || !fhalg::ParseFuzzyRules(ctx.args.GetText("rules",""),sets,rules,err)) { ctx.error = err; return false; }
            std::map<std::string,const GeoMapf *> vars;
            std::stringstream vs(ctx.args.GetText("variables",""));
            std::string item;
            const GeoMapf * like = nullptr;
            while(std::getline(vs,item,','))
            {
                size_t eq = item.find('=');
                if(eq == std::string::npos) { if(fhalg::FTrim(item).empty()) continue; ctx.error = "A variable needs name = map: " + item; return false; }
                std::string name = fhalg::FTrim(item.substr(0,eq)), map = fhalg::FTrim(item.substr(eq + 1));
                std::vector<const GeoMapf *> m = MapsOfNames(map,err);
                if(!err.empty() || m.empty()) { ctx.error = err.empty()? "No map " + map : err; return false; }
                if(like != nullptr && !SameGrid(like,m[0])) { ctx.error = "The maps of the variables need the same rows and columns"; return false; }
                like = m[0];
                vars[name] = m[0];
            }
            for(auto & s : sets) if(vars.find(s.first) == vars.end()) { ctx.error = "No map for the variable " + s.first + " (variables: name = map)"; return false; }
            if(like == nullptr) { ctx.error = "No variables"; return false; }
            int R = like->nrRows(), C = like->nrCols();
            size_t K = rules.size();
            GeoMapf * cls = NewMV(like), * tru = NewMV(like);
            std::vector<GeoMapf *> per;
            for(size_t k = 0; k < K; k++) per.push_back(NewMV(like));
            double th = ctx.args.GetNumber("threshold",0.1);
            #pragma omp parallel for
            for(int r = 0; r < R; r++)
            {
                std::map<std::string,double> t;
                for(int c = 0; c < C; c++)
                {
                    bool miss = false;
                    for(auto & s : sets)
                    {
                        float v = vars.at(s.first)->data[r][c];
                        if(IsMV(v)) { miss = true; break; }
                        for(auto & f : s.second) t[s.first + "." + f.first] = fhalg::FuzzyValue(f.second,v);
                    }
                    if(miss) continue;
                    int best = -1;
                    double bv = -1;
                    for(size_t k = 0; k < K; k++)
                    {
                        double x = fhalg::FuzzyEval(rules[k].expr,t);
                        if(std::isnan(x)) continue;
                        per[k]->data[r][c] = (float)(x);
                        if(x > bv) { bv = x; best = (int)(k); }
                    }
                    if(best < 0) continue;
                    cls->data[r][c] = bv >= th? (float)(best + 1) : 0.0f;
                    tru->data[r][c] = (float)(bv);
                }
            }
            std::vector<std::pair<int,std::string>> names = {{0,"None"}};
            for(size_t k = 0; k < K; k++) names.push_back({(int)(k + 1),rules[k].name});
            SetClassNames(ctx.Output(cls,"classes","Fuzzy classes","FuzzyRules"),names);
            ctx.Output(tru,"truth","Truth of the class","FuzzyRules");
            for(size_t k = 0; k < K; k++) ctx.Output(per[k],"truth_" + rules[k].name,"Truth of " + rules[k].name,"FuzzyRules");
            return true;
        });

    const std::string interp = "Interpolation";
    Add("CostWeightedInterpolation","Interpolate by cost distance (ICW)",interp,"Inverse cost-weighted interpolation (as v.surf.icw): like inverse distance weighting, but the distance from a point to a cell is the least cost path over a cost map (the length times the cost of the cells passed; cells without a cost are barriers). The values of points spread through water around islands and peninsulas, along rivers or valleys, and not over land or ridges. Cells a point can not reach within the largest cost do not get its value.",
        {"icw","v.surf.icw","cost distance","idw","inverse distance","barriers","estuary","water quality","salinity","interpolation"},
        {ParamData("points","The points","Shapes"),ParamText("attribute","The attribute with the values","value"),ParamData("cost","Cost of the cells (1: the distance; missing: barrier)","Map"),ParamNumber("power","Power of the inverse distance",2.0,0.1,10.0),ParamNumber("max_cost","Largest cost distance of a point (0: no limit)",0.0,0.0,1e12),ParamInteger("nearest","Nearest points of a cell (0: all)",12,0,1000)},
        {ToolOutput("surface","Map","The interpolated surface")},
        [](ToolContext & ctx)
        {
            ShapeFile * s = NeedShapes(ctx,"points","points");
            GeoMapf * cost = s? NeedMap(ctx,"cost","cost map") : nullptr;
            if(s == nullptr || cost == nullptr) return false;
            bool w = false;
            ShapeFile * s2 = LikeMap(s,cost,w);
            std::vector<fhsurf::Pt> p = fhsurf::PointsOf(s2,ctx.args.GetText("attribute","value"));
            Free(s2,w);
            std::vector<fhalg::CostPoint> cp;
            for(auto & q : p) { int r, c; if(CellOf(cost,q.x,q.y,r,c)) cp.push_back({r,c,q.z}); }
            if(cp.empty()) { ctx.error = "No points with a value of " + ctx.args.GetText("attribute","value") + " on the cost map"; return false; }
            ctx.Output(MapOf(fhalg::CostWeightedInterpolation(GridOf(cost),cp,ctx.args.GetNumber("power",2.0),ctx.args.GetNumber("max_cost",0.0),(int)(ctx.args.GetNumber("nearest",12))),cost),"surface","Cost weighted interpolation","CostWeightedInterpolation");
            ctx.result_text = std::to_string(cp.size()) + " points";
            return true;
        });

    const std::string vis = "Terrain/Visibility";
    Add("VisibilityNetwork","Visibility network",vis,"Which points see each other over the terrain (a visibility graph; as v.vis and r.viewshed between points): for every pair within the largest distance, whether the line of sight from the observer height above one to the target height above the other clears the terrain, with the curvature of the earth and refraction. Gives the visible pairs as lines (with the distance) and the points with the number of points they see: for watch towers, antennas, signal fires and line of sight networks.",
        {"visibility","intervisibility","line of sight","visibility graph","v.vis","viewshed","network","towers","antennas"},
        {ParamData("dem","The elevation model","Map"),ParamData("points","The points","Shapes"),ParamNumber("observer","Height of the observer above the terrain (m)",2.0,0.0,10000.0,"m"),ParamNumber("target","Height of the target above the terrain (m)",2.0,0.0,10000.0,"m"),ParamNumber("max_distance","Largest distance (m, 0: no limit)",0.0,0.0,1e8,"m")},
        {ToolOutput("lines","Shapes","The visible pairs"),ToolOutput("seen","Shapes","The points with the number they see")},
        [](ToolContext & ctx)
        {
            GeoMapf * dem = NeedMap(ctx,"dem","elevation model");
            ShapeFile * s = dem? NeedShapes(ctx,"points","points") : nullptr;
            if(dem == nullptr || s == nullptr) return false;
            bool w = false;
            ShapeFile * s2 = LikeMap(s,dem,w);
            std::vector<XY> xy = FeaturePoints(s2);
            Free(s2,w);
            std::vector<fhalg::SightPoint> sp;
            std::vector<XY> kept;
            for(const XY & q : xy)
            {
                int r, c;
                if(!CellOf(dem,q.first,q.second,r,c)) continue;
                sp.push_back({(q.first - dem->west()) / dem->cellSizeX(),(q.second - dem->north()) / dem->cellSizeY()});
                kept.push_back(q);
            }
            if(sp.size() < 2) { ctx.error = "At least 2 points on the elevation model"; return false; }
            std::vector<int> seen;
            std::vector<fhalg::SightPair> net = fhalg::VisibilityNetwork(GridOf(dem),sp,ctx.args.GetNumber("observer",2.0),ctx.args.GetNumber("target",2.0),ctx.args.GetNumber("max_distance",0.0),seen);
            // the layers are in the crs of the elevation model
            ShapeLayer * l = nullptr, * lp = nullptr;
            ShapeFile * lines = NewLayerLike(s,{"from","to","distance"},l);
            ShapeFile * pts = NewLayerLike(s,{"point","seen"},lp);
            for(auto & p : net)
            {
                int f = AddLine(l,{kept[(size_t)(p.a)],kept[(size_t)(p.b)]});
                l->SetFeatureAttribute(f,"from",(double)(p.a + 1));
                l->SetFeatureAttribute(f,"to",(double)(p.b + 1));
                l->SetFeatureAttribute(f,"distance",p.distance);
            }
            for(size_t i = 0; i < kept.size(); i++)
            {
                int f = AddPoint(lp,kept[i].first,kept[i].second);
                lp->SetFeatureAttribute(f,"point",(double)(i + 1));
                lp->SetFeatureAttribute(f,"seen",(double)(seen[i]));
            }
            ctx.Output(lines,"lines","Visible pairs","VisibilityNetwork");
            ctx.Output(pts,"seen","Points with the number they see","VisibilityNetwork");
            ctx.result_text = std::to_string(net.size()) + " visible pairs of " + std::to_string(sp.size()) + " points";
            return true;
        });

    const std::string clim = "Climate";
    Add("ReferenceET","Reference evapotranspiration (Penman-Monteith)",clim,"The daily reference evapotranspiration ET0 (mm/day) of FAO-56 (Allen et al. 1998; as r.evapo.pm): the Penman-Monteith equation for a short grass, from the minimum and maximum temperature, the humidity, the wind (at any height, brought to 2 m), the solar radiation (or a share of the clear sky radiation) and the elevation, with the latitude and the day for the radiation outside the atmosphere. Maps or single values; a map in degrees uses the latitude of every cell.",
        {"evapotranspiration","et0","penman monteith","fao-56","r.evapo.pm","pet","water balance","irrigation","drought"},
        {ParamData("tmax","Daily maximum temperature (°C)","Map"),ParamData("tmin","Daily minimum temperature (°C; empty: tmax - 10)","Map",true),ParamData("humidity","Mean relative humidity (%; empty: the value)","Map",true),ParamNumber("humidity_value","Relative humidity without a map (%)",70.0,0.0,100.0,"%"),
         ParamData("wind","Wind speed (m/s; empty: the value)","Map",true),ParamNumber("wind_value","Wind speed without a map (m/s)",2.0,0.0,100.0,"m/s"),ParamNumber("wind_height","Height of the wind (m)",10.0,0.5,200.0,"m"),
         ParamData("radiation","Solar radiation (MJ/m²/day; empty: a share of the clear sky)","Map",true),ParamNumber("clear_sky_share","Share of the clear sky radiation without a map",0.75,0.05,1.0),
         ParamData("dem","Elevation (m; empty: the value)","Map",true),ParamNumber("elevation","Elevation without a map (m)",0.0,-500.0,9000.0,"m"),ParamText("date","The day (yyyy-mm-dd or day of the year)","2026-07-01"),ParamNumber("latitude","Latitude of a map in meters (degrees)",45.0,-90.0,90.0)},
        {ToolOutput("et0","Map","Reference evapotranspiration (mm/day)")},
        [](ToolContext & ctx)
        {
            GeoMapf * tmax = NeedMap(ctx,"tmax","maximum temperature");
            if(tmax == nullptr) return false;
            auto opt = [&](const char * n) -> const GeoMapf *
            {
                const GeoMapf * m = ctx.args.GetData<GeoMapf>(n);
                return m != nullptr && SameGrid(m,tmax)? m : nullptr;
            };
            for(const char * n : {"tmin","humidity","wind","radiation","dem"}) if(ctx.args.GetData<GeoMapf>(n) != nullptr && opt(n) == nullptr) { ctx.error = std::string("The map ") + n + " needs the rows and columns of tmax"; return false; }
            const GeoMapf * tmin = opt("tmin"), * rh = opt("humidity"), * wind = opt("wind"), * rad = opt("radiation"), * dem = opt("dem");
            int doy = DayOfYear(ctx.args.GetText("date","2026-07-01"));
            bool geo = Geographic(tmax);
            double lat0 = ctx.args.GetNumber("latitude",45.0);
            GeoMapf * out = NewMV(tmax);
            auto val = [](const GeoMapf * m, int r, int c, double def) { if(m == nullptr) return def; float v = m->data[r][c]; return IsMV(v)? NAN : (double)(v); };
            int R = tmax->nrRows(), C = tmax->nrCols();
            const double rh0 = ctx.args.GetNumber("humidity_value",70.0), w0 = ctx.args.GetNumber("wind_value",2.0), wh = ctx.args.GetNumber("wind_height",10.0), cs = ctx.args.GetNumber("clear_sky_share",0.75), z0 = ctx.args.GetNumber("elevation",0.0);
            #pragma omp parallel for
            for(int r = 0; r < R; r++) for(int c = 0; c < C; c++)
            {
                fhalg::ET0Input in;
                in.tmax = val(tmax,r,c,NAN);
                in.tmin = val(tmin,r,c,in.tmax - 10.0);
                in.rh = val(rh,r,c,rh0);
                in.wind = val(wind,r,c,w0);
                in.wind_height = wh;
                in.rs = val(rad,r,c,NAN);
                in.cloud_factor = cs;
                in.elevation = val(dem,r,c,z0);
                in.lat = geo? tmax->north() + (r + 0.5) * tmax->cellSizeY() : lat0;
                in.doy = doy;
                if(std::isnan(in.tmax) || std::isnan(in.tmin) || std::isnan(in.rh) || std::isnan(in.wind) || std::isnan(in.elevation) || (rad != nullptr && std::isnan(in.rs))) continue;
                double e = fhalg::ET0PenmanMonteith(in);
                if(std::isfinite(e)) out->data[r][c] = (float)(e);
            }
            ctx.Output(out,"et0","Reference evapotranspiration (mm/day)","ReferenceET");
            return true;
        });
}
