// The registration of the tools of fhstreamtools.h: compiled once here, not again in every file that includes the header.
#include "../algorithms/rasteralgorithms/derivatives.h"
#include "../algorithms/rasteralgorithms/distancefield.h"
#include "../common/registry/toolregistry.h"
#include "../common/registry/clitools.h"
#include "fhdatasources.h"
#include "fhstreamtools.h"

void FHRegisterStreamTools()
{
    using namespace fhgis;
    using fhflow::Network;
    const std::string cat = "Hydrology/Streams";
    auto np = [](std::vector<ToolParam> extra, bool dem_required = false)
    {
        std::vector<ToolParam> p = fhflow::NetworkParams(dem_required);
        p.insert(p.end(),extra.begin(),extra.end());
        return p;
    };
    Add("Watershed","Watershed analysis",cat,"As r.watershed: the flow over the terrain through depressions (a priority flood from the edges, so no filling is needed), with one (d8) or all lower neighbours (mfd). Gives the upstream area (m²), the drain directions, the streams above the threshold area (segment ids), the basins of the segments, the half basins (the sides of the segments) and the RUSLE LS factor (Moore and Burch 1986) and S factor (McCool 1987).",
        {"r.watershed","accumulation","basins","streams","half basins","ls factor","rusle","erosion","drainage"},
        {ParamData("dem","The elevation model","Map"),ParamChoice("method","Flow directions: d8 or mfd (all lower neighbours)",{"d8","mfd"},"mfd"),ParamNumber("convergence","Exponent of the slope for mfd",1.1,0.1,100.0),
         ParamNumber("threshold","Upstream area of the streams (m²)",1e6,0.0,1e15,"m²"),ParamNumber("max_slope_length","The longest slope for the LS factor (m; 0: no limit)",0.0,0.0,1e6,"m"),
         ParamNumber("m","Exponent of the area for LS",0.4,0.0,2.0),ParamNumber("n","Exponent of the slope for LS",1.3,0.0,3.0)},
        {ToolOutput("accumulation","Map","Upstream area (m²)"),ToolOutput("ldd","Map","Drain directions"),ToolOutput("streams","Map","Stream segments"),ToolOutput("basins","Map","Basins of the segments"),ToolOutput("half_basins","Map","Half basins"),ToolOutput("ls","Map","RUSLE LS factor"),ToolOutput("s","Map","RUSLE S factor")},
        [](ToolContext & ctx)
        {
            GeoMapf * dem = NeedMap(ctx,"dem","elevation model");
            if(dem == nullptr) return false;
            ctx.Progress(0.05,"Network");
            Network n = fhflow::FromDem(dem,ctx.args.GetText("method","mfd"),ctx.args.GetNumber("convergence",1.1));
            Network d8 = ctx.args.GetText("method","mfd") == "d8"? n : fhflow::FromDem(dem,"d8");
            ctx.Progress(0.3,"Accumulation");
            std::vector<double> area = fhstream::AreaOf(n);
            std::vector<double> area8 = fhstream::AreaOf(d8);
            double t = ctx.args.GetNumber("threshold",1e6);
            std::vector<char> st = fhstream::StreamsOf(d8,nullptr,area8,t);
            int nseg = 0;
            std::vector<int> seg = fhstream::Segments(d8,st,nseg);
            //(basins: every cell gets the segment it drains to first)
            std::vector<int> basin(d8.N(),0);
            for(auto it = d8.order.rbegin(); it != d8.order.rend(); ++it)
            {
                int i = *it;
                if(seg[(size_t)(i)] > 0) { basin[(size_t)(i)] = seg[(size_t)(i)]; continue; }
                int p = d8.parent[(size_t)(i)];
                if(p >= 0) basin[(size_t)(i)] = basin[(size_t)(p)];
            }
            std::vector<char> all(d8.N(),0);
            for(size_t i = 0; i < d8.N(); i++) all[i] = d8.valid[i];
            int labels = 0;
            std::vector<int> hb = fhstream::HalfBasins(d8,st,all,labels);
            ctx.Progress(0.7,"LS factor");
            std::vector<double> slope = fhstream::SlopeOf(dem);
            double maxl = ctx.args.GetNumber("max_slope_length",0.0), mexp = ctx.args.GetNumber("m",0.4), nexp = ctx.args.GetNumber("n",1.3);
            double w = std::sqrt(n.dx * n.dy);
            std::vector<double> ls(n.N(),std::nan("")), sf(n.N(),std::nan(""));
            for(size_t i = 0; i < n.N(); i++)
            {
                if(!n.valid[i] || !std::isfinite(slope[i])) continue;
                double as = area[i] / w;   //(the specific catchment area, m)
                if(maxl > 0) as = std::min(as,maxl);
                double sb = std::sin(slope[i]);
                ls[i] = std::pow(as / 22.13,mexp) * std::pow(sb / 0.0896,nexp);
                sf[i] = std::tan(slope[i]) < 0.09? 10.8 * sb + 0.03 : 16.8 * sb - 0.5;
            }
            ctx.Output(fhflow::ToMap(n,dem,area),"accumulation","Upstream area (m²)","Watershed");
            ctx.Output(fhflow::LddOf(d8,dem),"ldd","Drain directions","Watershed");
            ctx.Output(fhflow::ToMapI(d8,dem,seg),"streams","Stream segments","Watershed");
            ctx.Output(fhflow::ToMapI(d8,dem,basin),"basins","Basins of the stream segments","Watershed");
            ctx.Output(fhflow::ToMapI(d8,dem,hb),"half_basins","Half basins","Watershed");
            ctx.Output(fhflow::ToMap(n,dem,ls),"ls","RUSLE LS factor","Watershed");
            ctx.Output(fhflow::ToMap(n,dem,sf),"s","RUSLE S factor","Watershed");
            ctx.result_text = std::to_string(nseg) + " stream segments";
            return true;
        });
    Add("FlowAccumulation","Flow accumulation",cat,"Accumulates a material over a flow network: the sum (every cell passes its value and all it receives on, split over its directions), the maximum or minimum of all cells upstream, or the average upstream (weighted by the share that arrives). The network: an elevation model (d8, mfd, or the 4 fraction network of FastFlood), a drain direction map, or the 4 flow fractions of LddInf. Without a material: the upstream area (m²) or the cells.",
        {"accumulation","accuflux","upstream","mfd","multiple flow directions","fractions","catchment area","upstream average"},
        np({ParamData("material","The material (empty: 1 per cell)","Map",true),ParamChoice("statistic","What is accumulated",{"sum","maximum","minimum","average"},"sum"),ParamChoice("units","Without a material: area (m²) or cells",{"area","cells"},"area")}),
        {ToolOutput("accumulation","Map","The accumulation")},
        [](ToolContext & ctx)
        {
            Network n;
            const GeoMapf * like = nullptr;
            if(!fhflow::NetworkOf(ctx,n,like)) return false;
            GeoMapf * mat = ctx.args.GetData<GeoMapf>("material");
            if(mat && !SameGrid(mat,like)) { ctx.error = "The material needs the rows and columns of the network"; return false; }
            std::string st = ctx.args.GetText("statistic","sum");
            std::vector<double> m = mat? fhflow::Values(mat) : std::vector<double>();
            std::vector<double> a = fhflow::Accumulate(n,m,st);
            if(!mat && st == "sum" && ctx.args.GetText("units","area") == "area") for(double & v : a) v *= n.dx * n.dy;
            ctx.Output(fhflow::ToMap(n,like,a),"accumulation","Flow accumulation (" + st + ")","FlowAccumulation");
            return true;
        });
    Add("OutletCatchments","Catchments of outlets",cat,"The catchments of outlets (points, or a map of ids > 0) over a flow network with one or more directions per cell: every cell gets the outlet its water mostly reaches, and the share of its water that reaches an outlet (1 with one direction per cell; between 0 and 1 where the flow splits over a divide). Points are moved to the largest upstream area within the snap distance first.",
        {"catchment","watershed","outlets","delineation","mfd","shares","divide","pour points"},
        np({ParamData("outlets","Outlets (points)","Shapes",true),ParamData("outlets_map","Outlets as a map of ids (instead of points)","Map",true),ParamNumber("snap","Move points to the largest upstream area within (m)",0.0,0.0,1e6,"m"),ParamNumber("min_share","Cells with less of their water to the outlet are left out",0.5,0.0,1.0)}),
        {ToolOutput("catchment","Map","Catchments (the id of the outlet)"),ToolOutput("share","Map","Share of the water that reaches an outlet")},
        [](ToolContext & ctx)
        {
            Network n;
            const GeoMapf * like = nullptr;
            if(!fhflow::NetworkOf(ctx,n,like)) return false;
            std::vector<double> area = fhstream::AreaOf(n);
            std::vector<int> target;
            std::vector<std::pair<int,int>> cells;
            if(!fhstream::Outlets(ctx,n,like,area,target,cells)) return false;
            std::vector<double> share;
            std::vector<int> label;
            fhflow::Shares(n,target,share,label);
            double ms = ctx.args.GetNumber("min_share",0.5);
            for(size_t i = 0; i < n.N(); i++) if(share[i] < ms) label[i] = 0;
            ctx.Output(fhflow::ToMapI(n,like,label),"catchment","Catchments of the outlets","OutletCatchments");
            ctx.Output(fhflow::ToMap(n,like,share),"share","Share of the water that reaches an outlet","OutletCatchments");
            std::map<int,size_t> cnt;
            for(int l : label) if(l > 0) cnt[l]++;
            std::ostringstream o;
            for(auto & kv : cnt) o << "outlet " << kv.first << ": " << kv.second * n.dx * n.dy / 1e6 << " km²\n";
            ctx.result_text = o.str();
            return true;
        });
    Add("StreamExtract","Extract streams",cat,"Streams where the upstream area is at least the threshold, as segments (between sources and junctions) with ids, and their Strahler order. The network: an elevation model, a drain direction map or the 4 flow fractions (the segments follow the main direction).",
        {"streams","channels","network","extract","r.stream.extract","drainage","segments"},
        np({ParamNumber("threshold","Upstream area of a stream (m²)",1e6,0.0,1e15,"m²"),ParamNumber("min_length","Remove first order segments shorter than this (m)",0.0,0.0,1e6,"m")}),
        {ToolOutput("streams","Map","Stream segments (ids)"),ToolOutput("order","Map","Strahler order")},
        [](ToolContext & ctx)
        {
            Network n;
            const GeoMapf * like = nullptr;
            if(!fhflow::NetworkOf(ctx,n,like)) return false;
            std::vector<double> area = fhstream::AreaOf(n);
            std::vector<char> st = fhstream::StreamsOf(n,nullptr,area,ctx.args.GetNumber("threshold",1e6));
            double minl = ctx.args.GetNumber("min_length",0.0);
            if(minl > 0)
            {
                //(short sources: their cells are removed, once)
                int cnt = 0;
                std::vector<int> seg = fhstream::Segments(n,st,cnt);
                std::vector<int> ord = fhstream::Orders(n,st,"strahler");
                std::vector<double> len((size_t)(cnt) + 1,0.0);
                std::vector<int> o1((size_t)(cnt) + 1,1);
                for(size_t i = 0; i < n.N(); i++) if(seg[i] > 0) { len[(size_t)(seg[i])] += std::sqrt(n.dx * n.dy); if(ord[i] > 1) o1[(size_t)(seg[i])] = 0; }
                for(size_t i = 0; i < n.N(); i++) if(seg[i] > 0 && o1[(size_t)(seg[i])] && len[(size_t)(seg[i])] < minl) st[i] = 0;
            }
            int cnt = 0;
            std::vector<int> seg = fhstream::Segments(n,st,cnt);
            ctx.Output(fhflow::ToMapI(n,like,seg),"streams","Stream segments","StreamExtract");
            ctx.Output(fhflow::ToMapI(n,like,fhstream::Orders(n,st,"strahler")),"order","Strahler order","StreamExtract");
            ctx.result_text = std::to_string(cnt) + " stream segments";
            return true;
        });
    Add("HeightAboveStream","Height above the nearest stream",cat,"For every cell the height above the stream its water reaches (HAND, Rennó et al. 2008) and the distance to it along the flow (as r.stream.distance). With several directions per cell the averages over the directions. The streams: a map (cells with a value other than 0) or an upstream area threshold. Low heights flood first: a quick map of flood susceptibility.",
        {"hand","height above nearest drainage","flood susceptibility","distance to stream","r.stream.distance","relative elevation"},
        np({ParamData("streams","Streams (cells with a value other than 0; empty: from the threshold)","Map",true),ParamNumber("threshold","Upstream area of a stream (m²)",1e6,0.0,1e15,"m²"),ParamBool("clamp","Negative heights (in depressions) become 0",true)},true),
        {ToolOutput("height","Map","Height above the stream (m)"),ToolOutput("distance","Map","Distance to the stream along the flow (m)")},
        [](ToolContext & ctx)
        {
            GeoMapf * dem = NeedMap(ctx,"dem","elevation model");
            if(dem == nullptr) return false;
            Network n;
            const GeoMapf * like = nullptr;
            if(!fhflow::NetworkOf(ctx,n,like)) return false;
            if(!SameGrid(dem,like)) { ctx.error = "The elevation needs the rows and columns of the network"; return false; }
            GeoMapf * sm = ctx.args.GetData<GeoMapf>("streams");
            if(sm && !SameGrid(sm,like)) { ctx.error = "The streams need the rows and columns of the network"; return false; }
            std::vector<double> area = sm? std::vector<double>() : fhstream::AreaOf(n);
            std::vector<char> st = fhstream::StreamsOf(n,sm,area,ctx.args.GetNumber("threshold",1e6));
            std::vector<double> z = fhflow::Values(dem), dist, zs;
            fhflow::Downstream(n,st,z,dist,zs);
            std::vector<double> h(n.N(),std::nan(""));
            bool cl = ctx.args.GetBool("clamp",true);
            for(size_t i = 0; i < n.N(); i++) if(std::isfinite(zs[i]) && std::isfinite(z[i])) h[i] = cl? std::max(0.0,z[i] - zs[i]) : z[i] - zs[i];
            ctx.Output(fhflow::ToMap(n,like,h),"height","Height above the nearest stream (m)","HeightAboveStream");
            ctx.Output(fhflow::ToMap(n,like,dist),"distance","Distance to the stream along the flow (m)","HeightAboveStream");
            return true;
        });
    Add("StreamOrders","Stream orders",cat,"Orders of the cells of streams (as r.stream.order): strahler (two streams of the same order make the next), horton (a whole stream gets the order of its end), shreve (the number of sources upstream), hack (the main stream 1, its tributaries 2, ...) or topological (the number of junctions to the outlet + 1).",
        {"stream order","strahler","horton","shreve","hack","r.stream.order","network"},
        np({ParamData("streams","Streams (cells with a value other than 0; empty: from the threshold)","Map",true),ParamNumber("threshold","Upstream area of a stream (m²)",1e6,0.0,1e15,"m²"),ParamChoice("order","The order",{"strahler","horton","shreve","hack","topological"},"strahler")}),
        {ToolOutput("order","Map","Stream order")},
        [](ToolContext & ctx)
        {
            Network n;
            const GeoMapf * like = nullptr;
            if(!fhflow::NetworkOf(ctx,n,like)) return false;
            GeoMapf * sm = ctx.args.GetData<GeoMapf>("streams");
            if(sm && !SameGrid(sm,like)) { ctx.error = "The streams need the rows and columns of the network"; return false; }
            std::vector<double> area = sm? std::vector<double>() : fhstream::AreaOf(n);
            std::vector<char> st = fhstream::StreamsOf(n,sm,area,ctx.args.GetNumber("threshold",1e6));
            std::string o = ctx.args.GetText("order","strahler");
            ctx.Output(fhflow::ToMapI(n,like,fhstream::Orders(n,st,o)),"order","Stream order (" + o + ")","StreamOrders");
            return true;
        });
    Add("SnapToStream","Snap outlets to streams",cat,"Moves points (gauges, outlets) to the cell with the largest upstream area (or accumulation map) within a distance, so catchments start on the stream (as r.stream.snap). The points get the attributes moved_m and area.",
        {"snap","pour points","outlets","gauges","r.stream.snap","catchment"},
        {ParamData("points","The points","Shapes"),ParamData("accumulation","The upstream area or accumulation (empty: from the elevation)","Map",true),ParamData("dem","The elevation (when there is no accumulation)","Map",true),ParamNumber("radius","Search distance (m)",100.0,0.0,1e6,"m"),ParamNumber("threshold","Only cells with at least this accumulation",0.0,0.0)},
        {ToolOutput("snapped","Shapes","The moved points")},
        [](ToolContext & ctx)
        {
            ShapeFile * pts = NeedShapes(ctx,"points","points");
            if(pts == nullptr) return false;
            GeoMapf * acc = ctx.args.GetData<GeoMapf>("accumulation");
            std::unique_ptr<GeoMapf> own;
            if(acc == nullptr)
            {
                GeoMapf * dem = NeedMap(ctx,"dem","accumulation or elevation");
                if(dem == nullptr) return false;
                Network n = fhflow::FromDem(dem,"d8");
                own.reset(fhflow::ToMap(n,dem,fhstream::AreaOf(n)));
                acc = own.get();
            }
            bool w = false;
            ShapeFile * p = LikeMap(pts,acc,w);
            std::vector<XY> xy = FeaturePoints(p);
            double radius = ctx.args.GetNumber("radius",100.0), thr = ctx.args.GetNumber("threshold",0.0);
            double dx, dy;
            CellMeters(acc,dx,dy);
            int rad = (int)(std::ceil(radius / std::min(dx,dy)));
            ShapeLayer * l = nullptr;
            ShapeFile * out = NewLayerLike(p,{"moved_m","area"},l);
            ShapeLayer * src = p->GetLayerCount() > 0? p->GetLayer(0) : nullptr;
            if(src) AddAttributesOf(src,l);
            for(size_t k = 0; k < xy.size(); k++)
            {
                if(!std::isfinite(xy[k].first)) continue;
                int r, c;
                XY best = xy[k];
                double bv = -1;
                if(CellOf(acc,xy[k].first,xy[k].second,r,c))
                {
                    for(int a = -rad; a <= rad; a++) for(int b = -rad; b <= rad; b++)
                    {
                        int rr = r + a, cc = c + b;
                        if(rr < 0 || cc < 0 || rr >= acc->nrRows() || cc >= acc->nrCols() || std::hypot(a * dy,b * dx) > radius + 1e-9) continue;
                        float v = acc->data[rr][cc];
                        if(IsMV(v) || v < thr || v <= bv) continue;
                        bv = v;
                        best = CenterOf(acc,rr,cc);
                    }
                }
                int f = AddPoint(l,best.first,best.second);
                if(src && (int)(k) < src->GetFeatureCount()) CopyAttributes(src,(int)(k),l,f);
                double mx = (best.first - xy[k].first) / std::fabs(acc->cellSizeX()) * dx, my = (best.second - xy[k].second) / std::fabs(acc->cellSizeY()) * dy;
                l->SetFeatureAttribute(f,"moved_m",std::hypot(mx,my));
                l->SetFeatureAttribute(f,"area",bv < 0? std::nan("") : bv);
            }
            Free(p,w);
            ctx.Output(out,"snapped","Points snapped to the streams","SnapToStream");
            return true;
        });
    Add("FlowPath","Flow paths",cat,"The path water takes from points down over the terrain (through depressions) or a network, as lines (as r.drain), with the attributes length_m and drop_m. Also the cells of the paths as a map.",
        {"flow path","r.drain","downslope","trace","spill","debris","route of water"},
        np({ParamData("points","Start points","Shapes"),ParamNumber("max_length","Stop after (m; 0: to the end)",0.0,0.0,1e8,"m")}),
        {ToolOutput("paths","Shapes","Flow paths"),ToolOutput("path_cells","Map","Cells on the paths (the number of the point)")},
        [](ToolContext & ctx)
        {
            ShapeFile * pts = NeedShapes(ctx,"points","start points");
            if(pts == nullptr) return false;
            Network n;
            const GeoMapf * like = nullptr;
            if(!fhflow::NetworkOf(ctx,n,like)) return false;
            GeoMapf * dem = ctx.args.GetData<GeoMapf>("dem");
            bool w = false;
            ShapeFile * p = LikeMap(pts,like,w);
            std::vector<XY> xy = FeaturePoints(p);
            Free(p,w);
            double maxl = ctx.args.GetNumber("max_length",0.0);
            ShapeLayer * l = nullptr;
            ShapeFile * out = NewLayer(like->projectionstring(),{"point","length_m","drop_m"},l);
            GeoMapf * cells = NewMV(like);
            for(size_t k = 0; k < xy.size(); k++)
            {
                int r, c;
                if(!std::isfinite(xy[k].first) || !CellOf(like,xy[k].first,xy[k].second,r,c)) continue;
                std::vector<int> path = fhstream::PathDown(n,n.Index(r,c),n.N());
                Path line = {xy[k]};
                double len = 0;
                for(size_t q = 0; q < path.size(); q++)
                {
                    double step = q > 0? fhstream::StepLength(n,path[q - 1],path[q]) : 0.0;
                    if(maxl > 0 && len + step > maxl) { path.resize(q); break; }
                    len += step;
                    line.push_back(CenterOf(like,path[q] / n.C,path[q] % n.C));
                    cells->data[path[q] / n.C][path[q] % n.C] = (float)(k + 1);
                }
                int f = AddLine(l,line);
                l->SetFeatureAttribute(f,"point",(double)(k + 1));
                l->SetFeatureAttribute(f,"length_m",len);
                double drop = std::nan("");
                if(dem && SameGrid(dem,like) && !path.empty()) drop = dem->data[path.front() / n.C][path.front() % n.C] - dem->data[path.back() / n.C][path.back() % n.C];
                l->SetFeatureAttribute(f,"drop_m",drop);
            }
            ctx.Output(out,"paths","Flow paths","FlowPath");
            ctx.Output(cells,"path_cells","Cells on the flow paths","FlowPath");
            return true;
        });
    Add("LongestFlowPath","Longest flow path",cat,"The longest flow path in the catchment of every outlet, as lines from the farthest cell to the outlet (as r.accumulate and r.lfp), with the attribute length_m, for the time of concentration of a catchment.",
        {"longest flow path","r.lfp","r.accumulate","flow length","time of concentration","catchment"},
        np({ParamData("outlets","Outlets (points)","Shapes",true),ParamData("outlets_map","Outlets as a map of ids","Map",true),ParamNumber("snap","Move points to the largest upstream area within (m)",0.0,0.0,1e6,"m")}),
        {ToolOutput("paths","Shapes","Longest flow paths")},
        [](ToolContext & ctx)
        {
            Network n;
            const GeoMapf * like = nullptr;
            if(!fhflow::NetworkOf(ctx,n,like)) return false;
            std::vector<double> area = fhstream::AreaOf(n);
            std::vector<int> target;
            std::vector<std::pair<int,int>> cells;
            if(!fhstream::Outlets(ctx,n,like,area,target,cells)) return false;
            //(along the dominant directions)
            std::vector<double> up(n.N(),0.0);
            std::vector<int> from(n.N(),-1);
            for(int i : n.order)
            {
                int p = n.parent[(size_t)(i)];
                if(p < 0) continue;
                double v = up[(size_t)(i)] + fhstream::StepLength(n,i,p);
                if(v > up[(size_t)(p)]) { up[(size_t)(p)] = v; from[(size_t)(p)] = i; }
            }
            ShapeLayer * l = nullptr;
            ShapeFile * out = NewLayer(like->projectionstring(),{"outlet","length_m"},l);
            for(auto & oc : cells)
            {
                int i = n.Index(oc.first,oc.second);
                Path p;
                for(int k = i; k >= 0; k = from[(size_t)(k)]) p.push_back(CenterOf(like,k / n.C,k % n.C));
                std::reverse(p.begin(),p.end());
                if(p.size() < 2) p.push_back(p.front());
                int f = AddLine(l,p);
                l->SetFeatureAttribute(f,"outlet",(double)(target[(size_t)(i)]));
                l->SetFeatureAttribute(f,"length_m",up[(size_t)(i)]);
            }
            ctx.Output(out,"paths","Longest flow paths","LongestFlowPath");
            return true;
        });
    Add("BasinStatistics","Basin statistics",cat,"The characteristics of the catchment of every outlet (as r.basin): area, perimeter, compactness (Gravelius), circularity, elongation, elevation (minimum, mean, maximum), relief, the hypsometric integral and curve, the mean slope, the longest flow path, the drainage density (streams above the threshold) and the time of concentration (Kirpich, Giandotti). The outlets get these as attributes; the report has them per basin.",
        {"r.basin","morphometry","hypsometric","time of concentration","kirpich","giandotti","drainage density","catchment"},
        {ParamData("dem","The elevation model","Map"),ParamData("outlets","Outlets (points)","Shapes",true),ParamData("outlets_map","Outlets as a map of ids","Map",true),ParamNumber("snap","Move points to the largest upstream area within (m)",0.0,0.0,1e6,"m"),ParamNumber("threshold","Upstream area of the streams (m²)",1e6,0.0,1e15,"m²")},
        {ToolOutput("basins","Shapes","Outlets with the statistics"),ToolOutput("catchment","Map","The catchments")},
        [](ToolContext & ctx)
        {
            GeoMapf * dem = NeedMap(ctx,"dem","elevation model");
            if(dem == nullptr) return false;
            Network n = fhflow::FromDem(dem,"d8");
            std::vector<double> area = fhstream::AreaOf(n);
            std::vector<int> target;
            std::vector<std::pair<int,int>> cells;
            if(!fhstream::Outlets(ctx,n,dem,area,target,cells)) return false;
            std::vector<double> share;
            std::vector<int> label;
            fhflow::Shares(n,target,share,label);
            std::vector<double> slope = fhstream::SlopeOf(dem);
            std::vector<double> up(n.N(),0.0);
            std::vector<int> from(n.N(),-1);
            for(int i : n.order)
            {
                int p = n.parent[(size_t)(i)];
                if(p < 0) continue;
                if(target[(size_t)(i)] > 0) continue;   //(an outlet upstream starts its own basin)
                double v = up[(size_t)(i)] + fhstream::StepLength(n,i,p);
                if(v > up[(size_t)(p)]) { up[(size_t)(p)] = v; from[(size_t)(p)] = i; }
            }
            double thr = ctx.args.GetNumber("threshold",1e6), ca = n.dx * n.dy, w = std::sqrt(ca);
            ShapeLayer * l = nullptr;
            std::vector<std::string> attrs = {"outlet","area_km2","perimeter_km","compactness","circularity","elongation","z_min","z_mean","z_max","relief","hypsometric","slope_mean","flow_length_km","drainage_density","tc_kirpich_min","tc_giandotti_h"};
            ShapeFile * out = NewLayer(dem->projectionstring(),attrs,l);
            std::ostringstream rep;
            rep.setf(std::ios::fixed);
            rep.precision(3);
            for(auto & oc : cells)
            {
                int oi = n.Index(oc.first,oc.second);
                int id = target[(size_t)(oi)];
                std::vector<int> mine;
                for(size_t i = 0; i < n.N(); i++) if(label[i] == id) mine.push_back((int)(i));
                if(mine.empty()) continue;
                double A = mine.size() * ca;
                double zmin = 1e30, zmax = -1e30, zs = 0, ss = 0, slen = 0;
                std::vector<double> zz;
                for(int i : mine)
                {
                    int r = i / n.C, c = i % n.C;
                    double z = dem->data[r][c];
                    zmin = std::min(zmin,z); zmax = std::max(zmax,z); zs += z; zz.push_back(z);
                    if(std::isfinite(slope[(size_t)(i)])) ss += std::tan(slope[(size_t)(i)]);
                    if(area[(size_t)(i)] >= thr) slen += w;
                }
                //(the perimeter: the borders of the cells to the outside)
                double P = 0;
                for(int i : mine)
                {
                    int r = i / n.C, c = i % n.C;
                    if(r == 0 || label[(size_t)(n.Index(r - 1,c))] != id) P += n.dx;
                    if(r == n.R - 1 || label[(size_t)(n.Index(r + 1,c))] != id) P += n.dx;
                    if(c == 0 || label[(size_t)(n.Index(r,c - 1))] != id) P += n.dy;
                    if(c == n.C - 1 || label[(size_t)(n.Index(r,c + 1))] != id) P += n.dy;
                }
                double zmean = zs / mine.size();
                double L = up[(size_t)(oi)];
                int src = oi;
                while(from[(size_t)(src)] >= 0) src = from[(size_t)(src)];
                double H = dem->data[src / n.C][src % n.C] - dem->data[oc.first][oc.second];
                double S = L > 0? std::max(1e-4,H / L) : 1e-4;
                double kirpich = L > 0? 0.0195 * std::pow(L,0.77) * std::pow(S,-0.385) : 0.0;
                double giandotti = zmean - zmin > 0? (4 * std::sqrt(A / 1e6) + 1.5 * L / 1000.0) / (0.8 * std::sqrt(zmean - zmin)) : std::nan("");
                double hyps = zmax > zmin? (zmean - zmin) / (zmax - zmin) : std::nan("");
                double vals[16] = {(double)(id),A / 1e6,P / 1000.0,P / (2 * std::sqrt(3.14159265358979 * A)),4 * 3.14159265358979 * A / (P * P),L > 0? 2 * std::sqrt(A / 3.14159265358979) / L : std::nan(""),
                                   zmin,zmean,zmax,zmax - zmin,hyps,ss / mine.size(),L / 1000.0,slen / 1000.0 / (A / 1e6),kirpich,giandotti};
                XY xy = CenterOf(dem,oc.first,oc.second);
                int f = AddPoint(l,xy.first,xy.second);
                for(size_t a = 0; a < attrs.size(); a++) l->SetFeatureAttribute(f,attrs[a],vals[a]);
                rep << "basin " << id << "\n";
                for(size_t a = 1; a < attrs.size(); a++) rep << "  " << attrs[a] << " " << vals[a] << "\n";
                std::sort(zz.begin(),zz.end());
                rep << "  hypsometric curve (part of the area above, relative height):";
                for(int k = 0; k <= 10; k++)
                {
                    double h = zmin + (zmax - zmin) * k / 10.0;
                    size_t above = zz.end() - std::lower_bound(zz.begin(),zz.end(),h);
                    rep << " " << (double)(above) / zz.size() << "@" << k / 10.0;
                }
                rep << "\n";
            }
            ctx.Output(out,"basins","Basin statistics","BasinStatistics");
            ctx.Output(fhflow::ToMapI(n,dem,label),"catchment","Catchments of the outlets","BasinStatistics");
            ctx.result_text = rep.str();
            ctx.Log(rep.str());
            return true;
        });
    Add("Lake","Fill a lake",cat,"Fills a lake from a point up to a water level (as r.lake): the cells below the level that are connected to the point (also diagonally) get the water depth; cells below the level that are cut off by higher ground stay dry. The report gives the area and the volume.",
        {"r.lake","lake","water level","flood","reservoir","bathtub","inundation","dam"},
        {ParamData("dem","The elevation model","Map"),ParamNumber("level","The water level (m, as the elevation)",0.0,-1e5,1e5,"m"),ParamNumber("x","X of the point in the lake",0.0),ParamNumber("y","Y of the point in the lake",0.0),ParamData("seeds","Points in the lake (instead of x and y)","Shapes",true)},
        {ToolOutput("lake","Map","Water depth (m)")},
        [](ToolContext & ctx)
        {
            GeoMapf * dem = NeedMap(ctx,"dem","elevation model");
            if(dem == nullptr) return false;
            std::vector<std::pair<int,int>> seeds;
            ShapeFile * sp = ctx.args.GetData<ShapeFile>("seeds");
            std::vector<XY> xy;
            if(sp) { bool w = false; ShapeFile * p = LikeMap(sp,dem,w); xy = FeaturePoints(p); Free(p,w); }
            else xy.push_back({ctx.args.GetNumber("x",0.0),ctx.args.GetNumber("y",0.0)});
            for(auto & q : xy) { int r, c; if(std::isfinite(q.first) && CellOf(dem,q.first,q.second,r,c)) seeds.push_back({r,c}); }
            if(seeds.empty()) { ctx.error = "The point of the lake is outside the map"; return false; }
            double level = ctx.args.GetNumber("level",0.0);
            bool any = false;
            for(auto & s : seeds) if(!IsMV(dem->data[s.first][s.second]) && dem->data[s.first][s.second] < level) any = true;
            if(!any) { ctx.error = "The point of the lake is not below the water level"; return false; }
            double a = 0, v = 0;
            ctx.Output(fhstream::Lake(dem,level,seeds,a,v),"lake","Lake at " + std::to_string(level) + " m","Lake");
            std::ostringstream o;
            o << "area " << a / 1e6 << " km², volume " << v / 1e6 << " million m³";
            ctx.result_text = o.str();
            ctx.Log(o.str());
            return true;
        });
    Add("ShallowLandslide","Shallow landslide stability",cat,"The stability of the soil on the slopes (the infinite slope, with the wetness of the soil from the upslope area as SHALSTAB and SINMAP): the factor of safety at the recharge, the wetness, the critical recharge (mm/day) at which the slope fails, and the class 1 unconditionally unstable, 2 unstable at the recharge, 3 stable at the recharge, 4 unconditionally stable. Cohesion (soil and roots), friction angle and depth as numbers or maps.",
        {"landslide","shalstab","sinmap","slope stability","factor of safety","infinite slope","critical rainfall","susceptibility"},
        {ParamData("dem","The elevation model","Map"),ParamNumber("cohesion","Cohesion of soil and roots (kPa)",2.0,0.0,1000.0,"kPa"),ParamNumber("friction","Friction angle (degrees)",35.0,1.0,89.0),ParamNumber("depth","Soil depth (m)",1.0,0.01,100.0,"m"),
         ParamNumber("density","Soil density (kg/m³)",1700.0,500.0,3000.0),ParamNumber("transmissivity","Transmissivity of the soil (m²/day)",65.0,0.001,1e6),ParamNumber("recharge","Recharge, the rain that reaches the soil water (mm/day)",50.0,0.0,10000.0),
         ParamData("cohesion_map","Cohesion map (kPa; instead of the number)","Map",true),ParamData("friction_map","Friction angle map (degrees)","Map",true),ParamData("depth_map","Soil depth map (m)","Map",true)},
        {ToolOutput("safety","Map","Factor of safety"),ToolOutput("wetness","Map","Wetness (0 to 1)"),ToolOutput("critical_recharge","Map","Critical recharge (mm/day)"),ToolOutput("stability","Map","Stability class")},
        [](ToolContext & ctx)
        {
            GeoMapf * dem = NeedMap(ctx,"dem","elevation model");
            if(dem == nullptr) return false;
            GeoMapf * cm = ctx.args.GetData<GeoMapf>("cohesion_map");
            GeoMapf * fm = ctx.args.GetData<GeoMapf>("friction_map");
            GeoMapf * dm = ctx.args.GetData<GeoMapf>("depth_map");
            for(GeoMapf * m : {cm,fm,dm}) if(m && !SameGrid(m,dem)) { ctx.error = "The maps need the rows and columns of the elevation"; return false; }
            Network n = fhflow::FromDem(dem,"mfd");
            std::vector<double> area = fhstream::AreaOf(n);
            std::vector<double> slope = fhstream::SlopeOf(dem);
            double w = std::sqrt(n.dx * n.dy);
            std::vector<double> fs(n.N(),std::nan("")), wet(n.N(),std::nan("")), crit(n.N(),std::nan("")), cls(n.N(),std::nan(""));
            double c0 = ctx.args.GetNumber("cohesion",2.0), f0 = ctx.args.GetNumber("friction",35.0), d0 = ctx.args.GetNumber("depth",1.0);
            double rho = ctx.args.GetNumber("density",1700.0), T = ctx.args.GetNumber("transmissivity",65.0), q = ctx.args.GetNumber("recharge",50.0);
            for(size_t i = 0; i < n.N(); i++)
            {
                if(!n.valid[i] || !std::isfinite(slope[i])) continue;
                int r = (int)(i) / n.C, c = (int)(i) % n.C;
                auto pick = [&](GeoMapf * m, double d) { if(!m) return d; float v = m->data[r][c]; return IsMV(v)? d : (double)(v); };
                fhstream::Stability s = fhstream::InfiniteSlope(slope[i],area[i] / w,pick(cm,c0) * 1000.0,pick(fm,f0),std::max(0.01,pick(dm,d0)),rho,T,q);
                fs[i] = std::min(s.fs,100.0); wet[i] = s.wetness; crit[i] = s.critical; cls[i] = s.cls;
            }
            ctx.Output(fhflow::ToMap(n,dem,fs),"safety","Factor of safety","ShallowLandslide");
            ctx.Output(fhflow::ToMap(n,dem,wet),"wetness","Wetness of the soil","ShallowLandslide");
            ctx.Output(fhflow::ToMap(n,dem,crit),"critical_recharge","Critical recharge (mm/day)","ShallowLandslide");
            SetClassNames(ctx.Output(fhflow::ToMap(n,dem,cls),"stability","Stability class","ShallowLandslide"),{{1,"Unconditionally unstable"},{2,"Unstable at the recharge"},{3,"Stable at the recharge"},{4,"Unconditionally stable"}});
            return true;
        });
    Add("SlopeUnits","Slope units",cat,"Slope units (Alvioli et al. 2016; as r.slope.units): parts of the terrain bounded by ridges and valleys with one aspect, the mapping units of landslide susceptibility. Half basins of the streams above the threshold area are split again with the threshold times the reduction factor until a unit is smaller than the minimum area or its circular variance of the aspect is below cv_min; units below clean_size join the neighbour they share the longest border with.",
        {"slope units","r.slope.units","landslide","mapping units","half basins","aspect","susceptibility"},
        {ParamData("dem","The elevation model","Map"),ParamNumber("threshold","First upstream area of the streams (m²; 0: a quarter of the map)",0.0,0.0,1e15,"m²"),ParamNumber("area_min","Smallest unit that is split (m²)",50000.0,0.0,1e15,"m²"),
         ParamNumber("cv_min","Units with a circular variance of the aspect below this are kept",0.25,0.0,1.0),ParamNumber("reduction","Reduction factor of the threshold per split",0.5,0.01,0.99),ParamInteger("iterations","Splits at most",20,1,200),ParamNumber("clean_size","Units below this join a neighbour (m²)",10000.0,0.0,1e15,"m²")},
        {ToolOutput("units","Map","Slope units"),ToolOutput("aspect_variance","Map","Circular variance of the aspect per unit")},
        [](ToolContext & ctx)
        {
            GeoMapf * dem = NeedMap(ctx,"dem","elevation model");
            if(dem == nullptr) return false;
            double t = ctx.args.GetNumber("threshold",0.0);
            if(t <= 0)
            {
                size_t valid = 0;
                for(int r = 0; r < dem->nrRows(); r++) for(int c = 0; c < dem->nrCols(); c++) if(!IsMV(dem->data[r][c])) valid++;
                t = 0.25 * valid * CellArea(dem);
            }
            int units = 0;
            std::vector<double> cv;
            std::vector<int> u = fhstream::SlopeUnits(dem,t,ctx.args.GetNumber("area_min",50000.0),ctx.args.GetNumber("cv_min",0.25),ctx.args.GetNumber("reduction",0.5),(int)(ctx.args.GetNumber("iterations",20)),ctx.args.GetNumber("clean_size",10000.0),units,&cv);
            fhflow::Network shape;
            fhflow::Init(shape,dem);
            for(size_t i = 0; i < shape.N(); i++) shape.valid[i] = 1;
            ctx.Output(fhflow::ToMapI(shape,dem,u),"units","Slope units","SlopeUnits");
            ctx.Output(fhflow::ToMap(shape,dem,cv),"aspect_variance","Circular variance of the aspect","SlopeUnits");
            ctx.result_text = std::to_string(units) + " slope units";
            return true;
        });
}
