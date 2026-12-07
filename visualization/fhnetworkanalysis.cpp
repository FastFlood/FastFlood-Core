// The registration of the tools of fhnetworkanalysis.h: compiled once here, not again in every file that includes the header.
#include "../algorithms/rasteralgorithms/derivatives.h"
#include "../algorithms/rasteralgorithms/distancefield.h"
#include "../common/registry/toolregistry.h"
#include "../common/registry/clitools.h"
#include "fhdatasources.h"
#include "fhnetworkanalysis.h"

void FHRegisterNetworkAnalysisTools()
{
    using namespace fhgis;
    const std::string cat = "Vector/Networks";
    auto common = [](std::vector<ToolParam> extra)
    {
        std::vector<ToolParam> p = {ParamData("network","The roads or paths (lines; speeds from maxspeed or the road class)","Shapes"),ParamChoice("mode","Travel by",{"drive","walk"},"drive"),
                                    ParamData("hazard","A hazard map that blocks roads (empty: none)","Map",true),ParamNumber("threshold","Roads are blocked above this value of the hazard map",0.3,0.0)};
        p.insert(p.end(),extra.begin(),extra.end());
        return p;
    };
    auto build = [](ToolContext & ctx, ShapeFile *& net, fhnet::Graph & g) -> bool
    {
        net = NeedShapes(ctx,"network","network");
        if(net == nullptr) return false;
        std::string err;
        int blocked = 0;
        if(!fhnet::Build(net,ctx.args.GetText("mode","drive"),ctx.args.GetData<GeoMapf>("hazard"),ctx.args.GetNumber("threshold",0.3),g,err,blocked)) { ctx.error = err; return false; }
        if(blocked > 0) ctx.Log(std::to_string(blocked) + " road segments blocked by the hazard");
        return true;
    };
    Add("NetworkCentrality","Network centrality",cat,"How much every road segment and junction matters for travel over the network (as v.net.centrality): the betweenness (the number of fastest routes between all pairs of junctions that use it; Brandes 2001) and the closeness (reached junctions per second of travel). Critical roads in an evacuation or a flood have a high betweenness. A sample of the junctions as starts speeds it up on large networks.",
        {"centrality","betweenness","closeness","v.net.centrality","critical roads","network","resilience"},
        common({ParamInteger("sample","Junctions to start from (0: all)",500,0,10000000),ParamInteger("seed","Random seed of the sample",1,0,1000000)}),
        {ToolOutput("roads","Shapes","Road segments with betweenness"),ToolOutput("junctions","Shapes","Junctions with betweenness and closeness")},
        [common,build](ToolContext & ctx)
        {
            ShapeFile * net = nullptr;
            fhnet::Graph g;
            if(!build(ctx,net,g)) return false;
            std::map<std::pair<int,int>,double> eb;
            std::vector<double> nb, cl;
            fhnet2::Centrality(g,(int)(ctx.args.GetNumber("sample",500)),(unsigned)(ctx.args.GetNumber("seed",1)),eb,nb,cl);
            ShapeLayer * rl = nullptr, * jl = nullptr;
            ShapeFile * roads = NewLayerLike(net,{"betweenness","feature"},rl);
            ShapeFile * junc = NewLayerLike(net,{"betweenness","closeness"},jl);
            std::set<std::pair<int,int>> done;
            for(size_t u = 0; u < g.adj.size(); u++) for(const fhnet::Edge & e : g.adj[u])
            {
                std::pair<int,int> k = {std::min((int)(u),e.to),std::max((int)(u),e.to)};
                if(!done.insert(k).second) continue;
                int f = AddLine(rl,{g.xy[u],g.xy[(size_t)(e.to)]});
                auto it = eb.find(k);
                rl->SetFeatureAttribute(f,"betweenness",it == eb.end()? 0.0 : it->second);
                rl->SetFeatureAttribute(f,"feature",(double)(e.feature + 1));
            }
            for(size_t u = 0; u < g.xy.size(); u++)
            {
                if(g.adj[u].empty()) continue;
                int f = AddPoint(jl,g.xy[u].first,g.xy[u].second);
                jl->SetFeatureAttribute(f,"betweenness",nb[u]);
                jl->SetFeatureAttribute(f,"closeness",cl[u]);
            }
            ctx.Output(roads,"roads","Road segments with betweenness","NetworkCentrality");
            ctx.Output(junc,"junctions","Junctions with centrality","NetworkCentrality");
            return true;
        });
    Add("NetworkAllocation","Allocate the network to facilities",cat,"Every road segment goes to the facility (shelter, hospital, fire station) that is fastest to reach from it (as v.net.alloc): the segments get the attributes facility (the number of the facility) and time_min (the travel time from the facility to the segment).",
        {"allocation","service areas","v.net.alloc","facilities","hospitals","fire stations","network"},
        common({ParamData("facilities","The facilities (points or polygons)","Shapes")}),
        {ToolOutput("allocation","Shapes","Road segments with their facility")},
        [build](ToolContext & ctx)
        {
            ShapeFile * net = nullptr;
            fhnet::Graph g;
            if(!build(ctx,net,g)) return false;
            ShapeFile * fac = NeedShapes(ctx,"facilities","facilities");
            if(fac == nullptr) return false;
            std::vector<int> src = fhnet2::NodesOf(g,fac,net);
            std::vector<double> t;
            std::vector<int> prev, which;
            fhnet::Dijkstra(g,src,t,prev,which);
            ShapeLayer * l = nullptr;
            ShapeFile * out = NewLayerLike(net,{"facility","time_min"},l);
            std::set<std::pair<int,int>> done;
            std::map<int,double> km;
            for(size_t u = 0; u < g.adj.size(); u++) for(const fhnet::Edge & e : g.adj[u])
            {
                std::pair<int,int> k = {std::min((int)(u),e.to),std::max((int)(u),e.to)};
                if(!done.insert(k).second) continue;
                //(the segment belongs to the facility of its nearer end)
                int a = t[u] <= t[(size_t)(e.to)]? (int)(u) : e.to;
                bool ok = std::isfinite(t[(size_t)(a)]);
                int f = AddLine(l,{g.xy[u],g.xy[(size_t)(e.to)]});
                l->SetFeatureAttribute(f,"facility",ok? (double)(which[(size_t)(a)] + 1) : std::nan(""));
                l->SetFeatureAttribute(f,"time_min",ok? (t[(size_t)(a)] + 0.5 * e.time) / 60.0 : std::nan(""));
                if(ok) km[which[(size_t)(a)] + 1] += e.length / 1000.0;
            }
            ctx.Output(out,"allocation","Network allocated to the facilities","NetworkAllocation");
            std::ostringstream o;
            for(auto & kv : km) o << "facility " << kv.first << ": " << kv.second << " km of road\n";
            ctx.result_text = o.str();
            return true;
        });
    Add("NetworkTour","Round trip along stops",cat,"The fastest round trip that visits all stops and comes back to the first (the travelling salesman; nearest neighbour then 2-opt, as v.net.salesman). Gives the route as lines in the order of the trip and the stops with their order.",
        {"salesman","tour","round trip","v.net.salesman","stops","inspection","route"},
        common({ParamData("stops","The stops (points or polygons; the first is the start)","Shapes")}),
        {ToolOutput("tour","Shapes","The route of the trip"),ToolOutput("order","Shapes","The stops with their order")},
        [build](ToolContext & ctx)
        {
            ShapeFile * net = nullptr;
            fhnet::Graph g;
            if(!build(ctx,net,g)) return false;
            ShapeFile * st = NeedShapes(ctx,"stops","stops");
            if(st == nullptr) return false;
            std::vector<XY> xy;
            std::vector<int> nodes = fhnet2::NodesOf(g,st,net,&xy);
            std::vector<int> keep;
            for(size_t i = 0; i < nodes.size(); i++) if(nodes[i] >= 0) keep.push_back((int)(i));
            if(keep.size() < 2) { ctx.error = "At least 2 stops on the network"; return false; }
            std::vector<int> nk;
            for(int i : keep) nk.push_back(nodes[(size_t)(i)]);
            std::vector<std::vector<int>> prev;
            std::vector<std::vector<double>> m = fhnet2::TimeMatrix(g,nk,prev);
            double total = 0;
            std::vector<int> t = fhnet2::Tour(m,total);
            if(!std::isfinite(total)) { ctx.error = "Not all stops can be reached from each other"; return false; }
            ShapeLayer * l = nullptr, * ol = nullptr;
            ShapeFile * out = NewLayerLike(net,{"leg","from","to","time_min"},l);
            ShapeFile * ord = NewLayerLike(net,{"stop","order"},ol);
            for(size_t k = 0; k < t.size(); k++)
            {
                int a = t[k], b = t[(k + 1) % t.size()];
                std::vector<int> p = fhnet2::PathTo(prev[(size_t)(a)],nk[(size_t)(b)]);
                Path line;
                for(int u : p) line.push_back(g.xy[(size_t)(u)]);
                if(line.size() < 2) line.push_back(line.empty()? xy[(size_t)(keep[(size_t)(a)])] : line[0]);
                int f = AddLine(l,line);
                l->SetFeatureAttribute(f,"leg",(double)(k + 1));
                l->SetFeatureAttribute(f,"from",(double)(keep[(size_t)(a)] + 1));
                l->SetFeatureAttribute(f,"to",(double)(keep[(size_t)(b)] + 1));
                l->SetFeatureAttribute(f,"time_min",m[(size_t)(a)][(size_t)(b)] / 60.0);
                int s = AddPoint(ol,xy[(size_t)(keep[(size_t)(a)])].first,xy[(size_t)(keep[(size_t)(a)])].second);
                ol->SetFeatureAttribute(s,"stop",(double)(keep[(size_t)(a)] + 1));
                ol->SetFeatureAttribute(s,"order",(double)(k + 1));
            }
            ctx.Output(out,"tour","Round trip","NetworkTour");
            ctx.Output(ord,"order","Stops in the order of the trip","NetworkTour");
            ctx.result_text = "round trip of " + std::to_string(total / 60.0) + " minutes";
            return true;
        });
    Add("NetworkSteiner","Shortest connecting network",cat,"The shortest part of the network that connects all points (as v.net.steiner, approximated by the minimum spanning tree of the fastest routes between the points): for example the roads to keep open to reach all villages.",
        {"steiner","spanning tree","v.net.steiner","connect","network","minimum"},
        common({ParamData("points","The points to connect","Shapes")}),
        {ToolOutput("connection","Shapes","The connecting roads")},
        [build](ToolContext & ctx)
        {
            ShapeFile * net = nullptr;
            fhnet::Graph g;
            if(!build(ctx,net,g)) return false;
            ShapeFile * pts = NeedShapes(ctx,"points","points");
            if(pts == nullptr) return false;
            std::vector<int> nodes = fhnet2::NodesOf(g,pts,net);
            std::vector<int> nk;
            for(int v : nodes) if(v >= 0) nk.push_back(v);
            if(nk.size() < 2) { ctx.error = "At least 2 points on the network"; return false; }
            std::vector<std::vector<int>> prev;
            std::vector<std::vector<double>> m = fhnet2::TimeMatrix(g,nk,prev);
            //(Prim on the matrix)
            size_t n = nk.size();
            std::vector<char> in(n,0);
            std::vector<double> key(n,std::numeric_limits<double>::infinity());
            std::vector<int> par(n,-1);
            key[0] = 0;
            std::set<std::pair<int,int>> edges;
            for(size_t it = 0; it < n; it++)
            {
                int u = -1;
                for(size_t i = 0; i < n; i++) if(!in[i] && (u < 0 || key[i] < key[(size_t)(u)])) u = (int)(i);
                if(u < 0 || !std::isfinite(key[(size_t)(u)])) { ctx.error = "Not all points can be reached from each other"; return false; }
                in[(size_t)(u)] = 1;
                if(par[(size_t)(u)] >= 0)
                {
                    std::vector<int> p = fhnet2::PathTo(prev[(size_t)(par[(size_t)(u)])],nk[(size_t)(u)]);
                    for(size_t k = 0; k + 1 < p.size(); k++) edges.insert({std::min(p[k],p[k + 1]),std::max(p[k],p[k + 1])});
                }
                for(size_t v = 0; v < n; v++) if(!in[v] && m[(size_t)(u)][v] < key[v]) { key[v] = m[(size_t)(u)][v]; par[v] = u; }
            }
            ShapeLayer * l = nullptr;
            ShapeFile * out = NewLayerLike(net,{"length_m"},l);
            double total = 0;
            for(auto & e : edges)
            {
                double len = g.Dist(g.xy[(size_t)(e.first)].first,g.xy[(size_t)(e.first)].second,g.xy[(size_t)(e.second)].first,g.xy[(size_t)(e.second)].second);
                int f = AddLine(l,{g.xy[(size_t)(e.first)],g.xy[(size_t)(e.second)]});
                l->SetFeatureAttribute(f,"length_m",len);
                total += len;
            }
            ctx.Output(out,"connection","Connecting network","NetworkSteiner");
            ctx.result_text = "connecting network of " + std::to_string(total / 1000.0) + " km";
            return true;
        });
}
