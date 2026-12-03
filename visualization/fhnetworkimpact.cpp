// The registration of the tools of fhnetworkimpact.h: compiled once here, not again in every file that includes the header.
#include "../algorithms/rasteralgorithms/derivatives.h"
#include "../algorithms/rasteralgorithms/distancefield.h"
#include "../common/registry/toolregistry.h"
#include "../common/registry/clitools.h"
#include "fhdatasources.h"
#include "fhnetworkimpact.h"

void FHRegisterNetworkImpactTools()
{
    using namespace fhgis;
    using fhnet::Graph;
    using fhnet::Edge;
    const std::string cat = "Vector/Networks";

    Add("NetworkFloodImpact","Flood impact on a road network",cat,"Which roads a flood cuts and who is cut off: the segments where the hazard (a map of flood depth, or any hazard) is above the threshold are closed. Roads get depth_max (the highest hazard on them), cut (1: closed somewhere) and component (the part of the network they belong to during the flood; -1: closed). Every building or person (places: points, or the middle of polygons) gets time_before and time_after (minutes to the nearest facility, -1: none reachable), extra_min, and state: 0 reachable, 1 slower (more than slower_min extra), 2 cut off (no facility reachable during the flood), 3 flooded (the hazard at the place itself is above the threshold), 4 not reachable before. Without facilities, the places are compared with the largest part of the network. People: an attribute with the number of people of a place (empty: 1 each).",
        {"flood","road","network","access","isolated","cut off","evacuation","hospital","shelter","critical infrastructure","connectivity","impact","resilience"},
        {ParamData("roads","The roads (lines)","Shapes"),ParamData("hazard","Flood depth (or another hazard), in the coordinates of the roads","Map"),ParamNumber("threshold","Hazard above which a road is closed",0.3,0.0),
         ParamData("places","Buildings or people (points or polygons)","Shapes",true),ParamData("facilities","Hospitals, shelters, fire stations (points or polygons)","Shapes",true),
         ParamText("people","Attribute with the number of people of a place (empty: 1)",""),ParamChoice("mode","Travel by",{"drive","walk"},"drive"),
         ParamNumber("slower_min","Extra minutes that count as slower",5.0,0.0)},
        {ToolOutput("roads","Shapes","The roads with depth_max, cut and component"),ToolOutput("places","Shapes","The places with times and state")},
        [](ToolContext & ctx)
        {
            ShapeFile * roads = NeedShapes(ctx,"roads","roads");
            cTMapf * hz = roads? NeedMap(ctx,"hazard","hazard map") : nullptr;
            if(roads == nullptr || hz == nullptr) return false;
            double th = ctx.args.GetNumber("threshold",0.3);
            Graph g;
            std::string err;
            int b0 = 0;
            if(!fhnet::Build(roads,ctx.args.GetText("mode","drive"),nullptr,0.0,g,err,b0)) { ctx.error = err; return false; }
            fhnetx::Snapper sn;
            sn.Build(g);
            fhnetx::Blocked bl = fhnetx::Block(g,hz,th);
            if(!Tick(0.2)) { ctx.error = "Cancelled"; return false; }
            std::vector<double> clen;
            std::vector<int> comp = fhnetx::Components(g,&bl,clen);
            //the roads: the highest hazard, closed, the component (of the largest part of the feature that is open)
            std::map<int,double> fdepth;
            std::map<int,int> fcut;
            std::map<int,std::map<int,double>> fcomp;
            double km_cut = 0, km_all = 0;
            for(size_t u = 0; u < g.adj.size(); u++) for(size_t k = 0; k < g.adj[u].size(); k++)
            {
                const Edge & e = g.adj[u][k];
                if((int)(u) > e.to) continue;
                km_all += e.length / 1000.0;
                fdepth[e.feature] = std::max(fdepth[e.feature],(double)(bl.d[u][k]));
                if(bl.b[u][k]) { fcut[e.feature] = 1; km_cut += e.length / 1000.0; }
                else fcomp[e.feature][comp[u]] += e.length;
            }
            ShapeLayer * rl = nullptr;
            std::vector<std::pair<int,int>> idx;
            ShapeFile * ro = fhnetx::CopyFeatures(roads,{"depth_max","cut","component"},rl,idx);
            for(size_t i = 0; i < idx.size(); i++)
            {
                //(the features of fhnet are numbered per layer: the first layer)
                if(idx[i].first != 0) continue;
                int f = idx[i].second;
                rl->SetFeatureAttribute((int)(i),"depth_max",fdepth.count(f)? fdepth[f] : 0.0);
                rl->SetFeatureAttribute((int)(i),"cut",fcut.count(f)? 1.0 : 0.0);
                int best = -1;
                double bl2 = -1;
                if(fcomp.count(f)) for(auto & kv : fcomp[f]) if(kv.second > bl2) { bl2 = kv.second; best = kv.first; }
                rl->SetFeatureAttribute((int)(i),"component",(double)(best));
            }
            int largest = clen.empty()? -1 : (int)(std::max_element(clen.begin(),clen.end()) - clen.begin());
            char b[400];
            std::snprintf(b,sizeof(b),"%.1f of %.1f km of road closed; the network falls apart in %zu parts (the largest %.1f km)",km_cut,km_all,clen.size(),largest >= 0? clen[(size_t)(largest)] / 1000.0 : 0.0);
            std::string report = b;
            ShapeFile * po = nullptr;
            if(ShapeFile * places = ctx.args.GetData<ShapeFile>("places"))
            {
                fhnetx::Places p = fhnetx::PlacesOf(g,sn,places,roads,ctx.args.GetText("people",""));
                std::vector<double> t0, t1;
                std::vector<int> pr, src;
                ShapeFile * fac = ctx.args.GetData<ShapeFile>("facilities");
                if(fac)
                {
                    fhnetx::Places f = fhnetx::PlacesOf(g,sn,fac,roads,"");
                    fhnetx::Times(g,nullptr,f.node,t0,pr,src);
                    if(!Tick(0.5)) { ctx.error = "Cancelled"; return false; }
                    fhnetx::Times(g,&bl,f.node,t1,pr,src);
                }else
                {
                    //(no facilities: reachable means connected to the largest part during the flood)
                    t0.assign(g.xy.size(),0.0);
                    t1.assign(g.xy.size(),INFINITY);
                    for(size_t i = 0; i < g.xy.size(); i++) if(comp[i] == largest && largest >= 0) t1[i] = 0.0;
                }
                double slower = ctx.args.GetNumber("slower_min",5.0);
                ShapeLayer * pl = nullptr;
                std::vector<std::pair<int,int>> pidx;
                po = fhnetx::CopyFeatures(places,{"time_before","time_after","extra_min","state","people"},pl,pidx);
                double count[5] = {0,0,0,0,0};
                bool w = false;
                ShapeFile * pw = fhnet::Like(places,roads,w);
                std::vector<std::pair<double,double>> pxy = fhnet::Points(pw);
                if(w) { pw->Destroy(); delete pw; }
                for(size_t i = 0; i < p.node.size() && i < pidx.size(); i++)
                {
                    int n = p.node[i];
                    double a = n >= 0? t0[(size_t)(n)] : INFINITY, c = n >= 0? t1[(size_t)(n)] : INFINITY;
                    //(the time from the place to its junction at walking pace is not added: the snap distance is small)
                    int state = 0;
                    if(i < pxy.size() && fhnetx::HazardAt(hz,pxy[i].first,pxy[i].second) > th) state = 3;
                    else if(!std::isfinite(a)) state = 4;
                    else if(!std::isfinite(c)) state = 2;
                    else if((c - a) / 60.0 > slower) state = 1;
                    count[state] += p.weight[i];
                    pl->SetFeatureAttribute((int)(i),"time_before",std::isfinite(a)? a / 60.0 : -1.0);
                    pl->SetFeatureAttribute((int)(i),"time_after",std::isfinite(c)? c / 60.0 : -1.0);
                    pl->SetFeatureAttribute((int)(i),"extra_min",std::isfinite(a) && std::isfinite(c)? (c - a) / 60.0 : -1.0);
                    pl->SetFeatureAttribute((int)(i),"state",(double)(state));
                    pl->SetFeatureAttribute((int)(i),"people",p.weight[i]);
                }
                std::snprintf(b,sizeof(b),"; people: %.0f reachable, %.0f slower, %.0f cut off, %.0f flooded, %.0f not reachable before",count[0],count[1],count[2],count[3],count[4]);
                report += b;
            }
            ctx.Log(report);
            ctx.result_text = report;
            ctx.Output(ro,"roads","Roads during the flood","NetworkFloodImpact");
            if(po) ctx.Output(po,"places","Access during the flood","NetworkFloodImpact");
            return true;
        });

    Add("NetworkComponents","Connected parts of a network",cat,"The parts of a network of lines that are connected (as v.net.components): component (0 is the largest part) and component_km for every line, and the number of parts. Small parts are often errors of drawing (lines that do not meet).",
        {"components","connected","connectivity","islands","network","topology","disconnected"},
        {ParamData("lines","The lines","Shapes")},
        {ToolOutput("components","Shapes","The lines with component and component_km")},
        [](ToolContext & ctx)
        {
            ShapeFile * lines = NeedShapes(ctx,"lines","lines");
            if(lines == nullptr) return false;
            Graph g;
            std::string err;
            int b = 0;
            if(!fhnet::Build(lines,"drive",nullptr,0.0,g,err,b)) { ctx.error = err; return false; }
            std::vector<double> clen;
            std::vector<int> comp = fhnetx::Components(g,nullptr,clen);
            //(numbered from the largest)
            std::vector<int> order(clen.size());
            std::iota(order.begin(),order.end(),0);
            std::sort(order.begin(),order.end(),[&](int a, int c){ return clen[(size_t)(a)] > clen[(size_t)(c)]; });
            std::vector<int> rank(clen.size());
            for(size_t i = 0; i < order.size(); i++) rank[(size_t)(order[i])] = (int)(i);
            std::map<int,int> fc;
            for(size_t u = 0; u < g.adj.size(); u++) for(const Edge & e : g.adj[u]) if(comp[u] >= 0) fc[e.feature] = rank[(size_t)(comp[u])];
            ShapeLayer * l = nullptr;
            std::vector<std::pair<int,int>> idx;
            ShapeFile * o = fhnetx::CopyFeatures(lines,{"component","component_km"},l,idx);
            for(size_t i = 0; i < idx.size(); i++)
            {
                int c = idx[i].first == 0 && fc.count(idx[i].second)? fc[idx[i].second] : -1;
                l->SetFeatureAttribute((int)(i),"component",(double)(c));
                l->SetFeatureAttribute((int)(i),"component_km",c >= 0? clen[(size_t)(order[(size_t)(c)])] / 1000.0 : 0.0);
            }
            ctx.result_text = std::to_string(clen.size()) + " connected parts";
            ctx.Output(o,"components","Connected parts","NetworkComponents");
            return true;
        });

    Add("NetworkTopology","Clean network topology",cat,"A clean network of any lines (roads, pipes, rivers): ends closer than snap are joined, lines are split at the ends of other lines that touch them and, with split_crossings, where they cross (leave it off for OpenStreetMap, where bridges and tunnels cross without meeting). Output: the segments between junctions (merged through junctions of two lines) with from_node, to_node, length_m and the attributes of their line, and the junctions with node, degree and dead_end.",
        {"topology","network","clean","snap","split","junctions","nodes","dead ends","v.clean","graph"},
        {ParamData("lines","The lines","Shapes"),ParamNumber("snap","Distance within which ends are joined (units of the coordinates)",0.5,0.0),ParamBool("split_crossings","Split lines where they cross",false)},
        {ToolOutput("segments","Shapes","Segments between junctions"),ToolOutput("junctions","Shapes","Junctions and ends")},
        [](ToolContext & ctx)
        {
            ShapeFile * lines = NeedShapes(ctx,"lines","lines");
            if(lines == nullptr) return false;
            double snap = ctx.args.GetNumber("snap",0.5);
            bool cross = ctx.args.GetBool("split_crossings",false);
            //the segments of the lines, with their feature
            struct Seg { double x0, y0, x1, y1; int li, fi; };
            std::vector<Seg> segs;
            for(int li = 0; li < lines->GetLayerCount(); li++)
            {
                ShapeLayer * l = lines->GetLayer(li);
                for(int fi = 0; fi < l->GetFeatureCount(); fi++)
                {
                    std::vector<Path> paths;
                    Feature * f = l->GetFeature(fi);
                    for(int si = 0; si < f->GetShapeCount(); si++)
                    {
                        LSMShape * sh = f->GetShape(si);
                        if(sh == nullptr) continue;
                        auto add = [&](LSMLine * ln){ int n = ln->GetVertexCount(); double * v = ln->GetVertexData(); for(int i = 0; i + 1 < n; i++) segs.push_back({v[2 * i],v[2 * i + 1],v[2 * i + 2],v[2 * i + 3],li,fi}); };
                        if(sh->GetType() == LISEM_SHAPE_LINE) add((LSMLine *)(sh));
                        else if(sh->GetType() == LISEM_SHAPE_MULTILINE) { LSMMultiLine * ml = (LSMMultiLine *)(sh); for(int k = 0; k < ml->GetLineCount(); k++) add(ml->GetLine(k)); }
                    }
                }
            }
            if(segs.empty()) { ctx.error = "No lines"; return false; }
            //the points that split segments: ends of lines (and crossings) near a segment
            double cell = 1.0;
            {
                double s = 0;
                for(const Seg & q : segs) s += std::hypot(q.x1 - q.x0,q.y1 - q.y0);
                cell = std::max(snap * 4.0,2.0 * s / segs.size());
            }
            auto key = [](long long a, long long c) { return a * 2000003LL + c; };
            std::unordered_map<long long,std::vector<int>> grid;
            for(size_t i = 0; i < segs.size(); i++)
            {
                const Seg & q = segs[i];
                long long a0 = (long long)(std::floor((std::min(q.x0,q.x1) - snap) / cell)), a1 = (long long)(std::floor((std::max(q.x0,q.x1) + snap) / cell));
                long long c0 = (long long)(std::floor((std::min(q.y0,q.y1) - snap) / cell)), c1 = (long long)(std::floor((std::max(q.y0,q.y1) + snap) / cell));
                if((a1 - a0 + 1) * (c1 - c0 + 1) > 4096) continue;
                for(long long a = a0; a <= a1; a++) for(long long c = c0; c <= c1; c++) grid[key(a,c)].push_back((int)(i));
            }
            std::vector<std::vector<double>> cuts(segs.size(),std::vector<double>{0.0,1.0});
            auto nearby = [&](double px, double py, std::vector<int> & out)
            {
                out.clear();
                auto it = grid.find(key((long long)(std::floor(px / cell)),(long long)(std::floor(py / cell))));
                if(it != grid.end()) out = it->second;
            };
            std::vector<int> cand;
            for(size_t i = 0; i < segs.size(); i++)
            {
                const Seg & q = segs[i];
                for(int e = 0; e < 2; e++)
                {
                    double px = e? q.x1 : q.x0, py = e? q.y1 : q.y0;
                    nearby(px,py,cand);
                    for(int j : cand)
                    {
                        if((size_t)(j) == i) continue;
                        const Seg & s = segs[(size_t)(j)];
                        double ex = s.x1 - s.x0, ey = s.y1 - s.y0, l2 = ex * ex + ey * ey;
                        if(l2 <= 0) continue;
                        double t = ((px - s.x0) * ex + (py - s.y0) * ey) / l2;
                        if(t <= 1e-9 || t >= 1 - 1e-9) continue;
                        if(std::hypot(s.x0 + t * ex - px,s.y0 + t * ey - py) <= snap) cuts[(size_t)(j)].push_back(t);
                    }
                }
                if(!cross) continue;
                nearby(0.5 * (q.x0 + q.x1),0.5 * (q.y0 + q.y1),cand);
                for(int j : cand)
                {
                    if((size_t)(j) <= i) continue;
                    const Seg & s = segs[(size_t)(j)];
                    double rx = q.x1 - q.x0, ry = q.y1 - q.y0, sx = s.x1 - s.x0, sy = s.y1 - s.y0;
                    double den = rx * sy - ry * sx;
                    if(std::fabs(den) < 1e-15) continue;
                    double t = ((s.x0 - q.x0) * sy - (s.y0 - q.y0) * sx) / den, u = ((s.x0 - q.x0) * ry - (s.y0 - q.y0) * rx) / den;
                    if(t <= 1e-9 || t >= 1 - 1e-9 || u <= 1e-9 || u >= 1 - 1e-9) continue;
                    cuts[i].push_back(t);
                    cuts[(size_t)(j)].push_back(u);
                }
            }
            //nodes: ends of the pieces, joined within snap
            std::vector<std::pair<double,double>> nodes;
            std::unordered_map<long long,std::vector<int>> ngrid;
            double nc = std::max(snap,1e-9) * 2.0;
            auto node = [&](double x, double y)
            {
                long long a = (long long)(std::floor(x / nc)), c = (long long)(std::floor(y / nc));
                for(long long da = -1; da <= 1; da++) for(long long dc = -1; dc <= 1; dc++)
                {
                    auto it = ngrid.find(key(a + da,c + dc));
                    if(it == ngrid.end()) continue;
                    for(int n : it->second) if(std::hypot(nodes[(size_t)(n)].first - x,nodes[(size_t)(n)].second - y) <= std::max(snap,1e-9)) return n;
                }
                int n = (int)(nodes.size());
                nodes.push_back({x,y});
                ngrid[key(a,c)].push_back(n);
                return n;
            };
            struct Piece { int a, b, li, fi; double x0, y0, x1, y1; };
            std::vector<Piece> pieces;
            for(size_t i = 0; i < segs.size(); i++)
            {
                std::vector<double> & t = cuts[i];
                std::sort(t.begin(),t.end());
                t.erase(std::unique(t.begin(),t.end(),[](double a, double c){ return std::fabs(a - c) < 1e-9; }),t.end());
                const Seg & q = segs[i];
                for(size_t k = 0; k + 1 < t.size(); k++)
                {
                    double x0 = q.x0 + t[k] * (q.x1 - q.x0), y0 = q.y0 + t[k] * (q.y1 - q.y0), x1 = q.x0 + t[k + 1] * (q.x1 - q.x0), y1 = q.y0 + t[k + 1] * (q.y1 - q.y0);
                    int a = node(x0,y0), b = node(x1,y1);
                    if(a == b) continue;
                    pieces.push_back({a,b,q.li,q.fi,nodes[(size_t)(a)].first,nodes[(size_t)(a)].second,nodes[(size_t)(b)].first,nodes[(size_t)(b)].second});
                }
            }
            //the degree of the nodes; chains of pieces of one feature through nodes of degree 2 become one segment
            std::vector<std::vector<int>> at(nodes.size());
            for(size_t i = 0; i < pieces.size(); i++) { at[(size_t)(pieces[i].a)].push_back((int)(i)); at[(size_t)(pieces[i].b)].push_back((int)(i)); }
            std::vector<char> used(pieces.size(),0);
            ShapeLayer * sl = nullptr;
            ShapeFile * so = NewLayerLike(lines,{},sl);
            for(int li = 0; li < lines->GetLayerCount(); li++) AddAttributesOf(lines->GetLayer(li),sl);
            for(const char * a : {"from_node","to_node","length_m"}) if(sl->GetAttributeIndex(a) < 0) sl->AddAttribute(a,ATTRIBUTE_TYPE_FLOAT64);
            bool geo = !lines->GetProjection().IsValid() || lines->GetProjection().IsGeneric() || !lines->GetProjection().IsProjected();
            Graph metric;
            metric.geographic = geo;
            auto through = [&](int n, int from)
            {
                if(at[(size_t)(n)].size() != 2) return -1;
                int o = at[(size_t)(n)][0] == from? at[(size_t)(n)][1] : at[(size_t)(n)][0];
                const Piece & p = pieces[(size_t)(o)], & q = pieces[(size_t)(from)];
                return (!used[(size_t)(o)] && p.li == q.li && p.fi == q.fi)? o : -1;
            };
            int nseg = 0;
            for(size_t i = 0; i < pieces.size(); i++)
            {
                if(used[i]) continue;
                used[i] = 1;
                std::vector<int> chain = {(int)(i)};
                std::vector<int> ns = {pieces[i].a,pieces[i].b};
                //(forward from b, and backward from a)
                for(int dir = 0; dir < 2; dir++)
                {
                    int cur = (int)(i);
                    int n = dir == 0? pieces[i].b : pieces[i].a;
                    while(true)
                    {
                        int o = through(n,cur);
                        if(o < 0) break;
                        used[(size_t)(o)] = 1;
                        int nx = pieces[(size_t)(o)].a == n? pieces[(size_t)(o)].b : pieces[(size_t)(o)].a;
                        if(dir == 0) { chain.push_back(o); ns.push_back(nx); } else { chain.insert(chain.begin(),o); ns.insert(ns.begin(),nx); }
                        cur = o;
                        n = nx;
                        if(nx == ns.front() && dir == 0) break;
                    }
                }
                Path p;
                double len = 0;
                for(size_t k = 0; k < ns.size(); k++)
                {
                    p.push_back(nodes[(size_t)(ns[k])]);
                    if(k > 0) len += metric.Dist(p[k - 1].first,p[k - 1].second,p[k].first,p[k].second);
                }
                int f = AddLine(sl,p);
                CopyAttributes(lines->GetLayer(pieces[i].li),pieces[i].fi,sl,f);
                sl->SetFeatureAttribute(f,"from_node",(double)(ns.front()));
                sl->SetFeatureAttribute(f,"to_node",(double)(ns.back()));
                sl->SetFeatureAttribute(f,"length_m",len);
                nseg++;
            }
            ShapeLayer * nl = nullptr;
            ShapeFile * no = NewLayerLike(lines,{"node","degree","dead_end"},nl);
            int dead = 0;
            for(size_t n = 0; n < nodes.size(); n++)
            {
                if(at[n].empty()) continue;
                int f = AddPoint(nl,nodes[n].first,nodes[n].second);
                nl->SetFeatureAttribute(f,"node",(double)(n));
                nl->SetFeatureAttribute(f,"degree",(double)(at[n].size()));
                nl->SetFeatureAttribute(f,"dead_end",at[n].size() == 1? 1.0 : 0.0);
                dead += at[n].size() == 1;
            }
            ctx.result_text = std::to_string(nseg) + " segments, " + std::to_string(nl->GetFeatureCount()) + " junctions and ends (" + std::to_string(dead) + " dead ends)";
            ctx.Log(ctx.result_text);
            ctx.Output(so,"segments","Network segments","NetworkTopology");
            ctx.Output(no,"junctions","Network junctions","NetworkTopology");
            return true;
        });

    Add("NetworkODMatrix","Origin-destination matrix",cat,"The travel time (minutes) and distance (km) over a network from every origin to every destination, or to the k nearest destinations (k > 0): lines from origin to destination with origin, destination, time_min and km (the fid of the features), and the table as a CSV file when one is given. With a hazard map, roads where it is above the threshold are closed.",
        {"od matrix","origin destination","travel time","distance matrix","accessibility","network","routing"},
        {ParamData("roads","The roads (lines)","Shapes"),ParamData("origins","Origins (points or polygons)","Shapes"),ParamData("destinations","Destinations (points or polygons)","Shapes"),
         ParamInteger("k","Only the k nearest destinations of every origin (0: all)",0,0,100000),ParamChoice("mode","Travel by",{"drive","walk"},"drive"),
         ParamData("hazard","A hazard map that closes roads (optional)","Map",true),ParamNumber("threshold","Hazard above which a road is closed",0.3,0.0),
         [](){ ToolParam p = ParamFile("file","The matrix as a CSV file (optional)","csv",true); p.optional = true; return p; }()},
        {ToolOutput("matrix","Shapes","Lines from origins to destinations")},
        [](ToolContext & ctx)
        {
            ShapeFile * roads = NeedShapes(ctx,"roads","roads");
            ShapeFile * org = roads? NeedShapes(ctx,"origins","origins") : nullptr;
            ShapeFile * dst = org? NeedShapes(ctx,"destinations","destinations") : nullptr;
            if(dst == nullptr) return false;
            Graph g;
            std::string err;
            int b = 0;
            if(!fhnet::Build(roads,ctx.args.GetText("mode","drive"),nullptr,0.0,g,err,b)) { ctx.error = err; return false; }
            fhnetx::Snapper sn;
            sn.Build(g);
            const cTMapf * hz = ctx.args.GetData<cTMapf>("hazard");
            fhnetx::Blocked bl;
            if(hz) bl = fhnetx::Block(g,hz,ctx.args.GetNumber("threshold",0.3));
            fhnetx::Places o = fhnetx::PlacesOf(g,sn,org,roads,""), d = fhnetx::PlacesOf(g,sn,dst,roads,"");
            if((double)(o.node.size()) * d.node.size() > 5e7) { ctx.error = "More than 50 million pairs: use k"; return false; }
            int k = (int)(ctx.args.GetNumber("k",0));
            //(from every destination: one search per destination, the network is the same both ways)
            std::vector<std::vector<double>> T(o.node.size(),std::vector<double>(d.node.size(),INFINITY)), L = T;
            for(size_t j = 0; j < d.node.size(); j++)
            {
                if(d.node[j] < 0) continue;
                std::vector<double> t;
                std::vector<int> pr, src;
                fhnetx::Times(g,hz? &bl : nullptr,{d.node[j]},t,pr,src);
                for(size_t i = 0; i < o.node.size(); i++)
                {
                    if(o.node[i] < 0 || !std::isfinite(t[(size_t)(o.node[i])])) continue;
                    T[i][j] = t[(size_t)(o.node[i])];
                    double len = 0;
                    for(int u = o.node[i]; pr[(size_t)(u)] >= 0; u = pr[(size_t)(u)]) len += g.Dist(g.xy[(size_t)(u)].first,g.xy[(size_t)(u)].second,g.xy[(size_t)(pr[(size_t)(u)])].first,g.xy[(size_t)(pr[(size_t)(u)])].second);
                    L[i][j] = len;
                }
                if(!Tick((j + 1.0) / d.node.size())) { ctx.error = "Cancelled"; return false; }
            }
            ShapeLayer * l = nullptr;
            ShapeFile * out = NewLayerLike(roads,{"origin","destination","time_min","km"},l);
            std::string file = ctx.args.GetText("file","");
            std::ofstream csv;
            if(!file.empty()) { csv.open(fhutf8::U8Path(file)); if(!csv) { ctx.error = "Can not write " + file; return false; } csv << "origin,destination,time_min,km\n"; }
            size_t pairs = 0;
            for(size_t i = 0; i < o.node.size(); i++)
            {
                std::vector<size_t> js;
                for(size_t j = 0; j < d.node.size(); j++) if(std::isfinite(T[i][j])) js.push_back(j);
                if(k > 0 && (int)(js.size()) > k) { std::partial_sort(js.begin(),js.begin() + k,js.end(),[&](size_t a, size_t c){ return T[i][a] < T[i][c]; }); js.resize((size_t)(k)); }
                for(size_t j : js)
                {
                    int f = AddLine(l,{o.xy[i],d.xy[j]});
                    l->SetFeatureAttribute(f,"origin",(double)(i));
                    l->SetFeatureAttribute(f,"destination",(double)(j));
                    l->SetFeatureAttribute(f,"time_min",T[i][j] / 60.0);
                    l->SetFeatureAttribute(f,"km",L[i][j] / 1000.0);
                    if(csv) csv << i << "," << j << "," << T[i][j] / 60.0 << "," << L[i][j] / 1000.0 << "\n";
                    pairs++;
                }
            }
            ctx.result_text = std::to_string(pairs) + " pairs connected (" + std::to_string(o.node.size()) + " origins, " + std::to_string(d.node.size()) + " destinations)";
            ctx.Output(out,"matrix","Origin-destination matrix","NetworkODMatrix");
            return true;
        });
}
