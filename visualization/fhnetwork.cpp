// The registration of the tools of fhnetwork.h: compiled once here, not again in every file that includes the header.
#include "../algorithms/rasteralgorithms/derivatives.h"
#include "../algorithms/rasteralgorithms/distancefield.h"
#include "../common/registry/toolregistry.h"
#include "../common/registry/clitools.h"
#include "fhdatasources.h"
#include "fhnetwork.h"

void FHRegisterNetworkTools()
{
    auto common = [](ToolInfo & t)
    {
        t.params.push_back(ParamData("network","The roads or paths (lines; speeds from maxspeed or the road class)","Shapes"));
        t.params.push_back(ParamChoice("mode","Travel by",{"drive","walk"},"drive"));
        t.params.push_back(ParamData("hazard","A hazard map that blocks roads (for example the flood depth; empty: none)","Map",true));
        t.params.push_back(ParamNumber("threshold","Roads are blocked above this value of the hazard map",0.3,0.0));
    };
    if(GetToolRegistry().Find("Route") == nullptr)
    {
        ToolInfo t;
        t.id = "Route";
        t.name = "Fastest route";
        t.category = "Vector/Networks";
        t.origin = "C++";
        t.description = "The fastest route over a network of roads between two places (in the coordinates of the network), around roads that a hazard map blocks.";
        t.keywords = {"route","routing","shortest path","network","roads","travel time","navigation"};
        common(t);
        t.params.push_back(ParamNumber("from_x","Start x (coordinates of the network)",0.0));
        t.params.push_back(ParamNumber("from_y","Start y",0.0));
        t.params.push_back(ParamNumber("to_x","End x",0.0));
        t.params.push_back(ParamNumber("to_y","End y",0.0));
        t.run = [](ToolContext & ctx) -> bool
        {
            ShapeFile * net = ctx.args.GetData<ShapeFile>("network");
            if(net == nullptr) { ctx.error = "No network"; return false; }
            fhnet::Graph g;
            std::string err;
            int blocked = 0;
            if(!fhnet::Build(net,ctx.args.GetText("mode","drive"),fhnet::HazardFor(ctx),ctx.args.GetNumber("threshold",0.3),g,err,blocked)) { ctx.error = err; return false; }
            double d0, d1;
            int a = g.Nearest(ctx.args.GetNumber("from_x",0),ctx.args.GetNumber("from_y",0),d0), b = g.Nearest(ctx.args.GetNumber("to_x",0),ctx.args.GetNumber("to_y",0),d1);
            if(a < 0 || b < 0) { ctx.error = "No roads"; return false; }
            std::vector<double> time;
            std::vector<int> prev, src;
            fhnet::Dijkstra(g,{a},time,prev,src);
            if(!std::isfinite(time[(size_t)(b)])) { ctx.error = "There is no route" + std::string(blocked > 0? " (" + std::to_string(blocked) + " segments are blocked by the hazard)" : ""); return false; }
            ShapeFile * out = new ShapeFile();
            out->SetProjection(net->GetProjection());
            ShapeLayer * ol = new ShapeLayer();
            out->AddLayer(ol);
            ol->AddAttribute("time_min",ATTRIBUTE_TYPE_FLOAT64);
            ol->AddAttribute("length_m",ATTRIBUTE_TYPE_FLOAT64);
            Feature * f = new Feature();
            LSMLine * l = fhnet::Path(g,prev,b);
            double len = 0;
            for(int u = b; prev[(size_t)(u)] >= 0; u = prev[(size_t)(u)]) len += g.Dist(g.xy[(size_t)(u)].first,g.xy[(size_t)(u)].second,g.xy[(size_t)(prev[(size_t)(u)])].first,g.xy[(size_t)(prev[(size_t)(u)])].second);
            f->AddShape(l);
            int id = ol->AddFeature(f);
            ol->SetFeatureAttribute(id,"time_min",time[(size_t)(b)] / 60.0);
            ol->SetFeatureAttribute(id,"length_m",len);
            ctx.Output(out,"route","Fastest route","Route");
            ctx.result_text = std::to_string(time[(size_t)(b)] / 60.0) + " minutes, " + std::to_string(len / 1000.0) + " km";
            ctx.Log(ctx.result_text);
            return true;
        };
        GetToolRegistry().Register(t);
    }
    if(GetToolRegistry().Find("TravelTime") == nullptr)
    {
        ToolInfo t;
        t.id = "TravelTime";
        t.name = "Travel time (service areas)";
        t.category = "Vector/Networks";
        t.origin = "C++";
        t.description = "The travel time from the nearest origin (hospitals, fire stations, shelters) to every segment of a network: the network with an attribute time_min (service areas, isochrones), around roads that a hazard map blocks.";
        t.keywords = {"travel time","service area","isochrone","accessibility","network","reachability"};
        common(t);
        t.params.push_back(ParamData("origins","The origins (points or polygons)","Shapes"));
        t.params.push_back(ParamNumber("max_minutes","Longest time (minutes; 0: no limit)",0.0,0.0));
        t.run = [](ToolContext & ctx) -> bool
        {
            ShapeFile * net = ctx.args.GetData<ShapeFile>("network");
            ShapeFile * org = ctx.args.GetData<ShapeFile>("origins");
            if(net == nullptr || org == nullptr) { ctx.error = "Give a network and origins"; return false; }
            fhnet::Graph g;
            std::string err;
            int blocked = 0;
            if(!fhnet::Build(net,ctx.args.GetText("mode","drive"),fhnet::HazardFor(ctx),ctx.args.GetNumber("threshold",0.3),g,err,blocked)) { ctx.error = err; return false; }
            bool w = false;
            ShapeFile * o2 = fhnet::Like(org,net,w);
            std::vector<int> src;
            for(auto & p : fhnet::Points(o2)) { double d; src.push_back(std::isfinite(p.first)? g.Nearest(p.first,p.second,d) : -1); }
            if(w) { o2->Destroy(); delete o2; }
            std::vector<double> time;
            std::vector<int> prev, which;
            double mx = ctx.args.GetNumber("max_minutes",0.0);
            fhnet::Dijkstra(g,src,time,prev,which,mx > 0? mx * 60.0 : std::numeric_limits<double>::infinity());
            ShapeFile * out = new ShapeFile();
            out->SetProjection(net->GetProjection());
            ShapeLayer * ol = new ShapeLayer();
            out->AddLayer(ol);
            ol->AddAttribute("time_min",ATTRIBUTE_TYPE_FLOAT64);
            ol->AddAttribute("origin",ATTRIBUTE_TYPE_FLOAT64);
            for(size_t u = 0; u < g.adj.size(); u++)
            {
                for(const fhnet::Edge & e : g.adj[u])
                {
                    if((int)(u) > e.to) continue;
                    double t2 = std::min(time[u],time[(size_t)(e.to)]);
                    if(!std::isfinite(t2) || (mx > 0 && t2 > mx * 60.0)) continue;
                    Feature * f = new Feature();
                    LSMLine * l = new LSMLine();
                    l->AddVertex(g.xy[u].first,g.xy[u].second);
                    l->AddVertex(g.xy[(size_t)(e.to)].first,g.xy[(size_t)(e.to)].second);
                    f->AddShape(l);
                    int id = ol->AddFeature(f);
                    ol->SetFeatureAttribute(id,"time_min",(time[u] + time[(size_t)(e.to)]) / 120.0);
                    ol->SetFeatureAttribute(id,"origin",(double)(which[time[u] <= time[(size_t)(e.to)]? u : (size_t)(e.to)] + 1));
                }
            }
            ctx.Output(out,"travel_time","Travel time from the origins (minutes)","TravelTime");
            if(blocked > 0) ctx.Log(std::to_string(blocked) + " segments are blocked by the hazard");
            return true;
        };
        GetToolRegistry().Register(t);
    }
    if(GetToolRegistry().Find("Evacuation") == nullptr)
    {
        ToolInfo t;
        t.id = "Evacuation";
        t.name = "Evacuation to shelters";
        t.category = "Vector/Networks";
        t.origin = "C++";
        t.description = "For every person, address or building: the nearest shelter that can be reached over the network, the travel time and the route, around roads that a hazard map blocks. The people get the attributes shelter, time_min and reachable; the routes are a line layer.";
        t.keywords = {"evacuation","shelters","routes","emergency","escape","network","flood","accessibility"};
        common(t);
        t.params.push_back(ParamData("people","People, addresses or buildings (points or polygons)","Shapes"));
        t.params.push_back(ParamData("shelters","The shelters (points or polygons)","Shapes"));
        t.params.push_back(ParamBool("routes","Also the routes (lines)",true));
        t.run = [](ToolContext & ctx) -> bool
        {
            ShapeFile * net = ctx.args.GetData<ShapeFile>("network");
            ShapeFile * ppl = ctx.args.GetData<ShapeFile>("people");
            ShapeFile * sh = ctx.args.GetData<ShapeFile>("shelters");
            if(net == nullptr || ppl == nullptr || sh == nullptr) { ctx.error = "Give a network, people and shelters"; return false; }
            fhnet::Graph g;
            std::string err;
            int blocked = 0;
            ctx.Progress(0.1,"Network");
            if(!fhnet::Build(net,ctx.args.GetText("mode","drive"),fhnet::HazardFor(ctx),ctx.args.GetNumber("threshold",0.3),g,err,blocked)) { ctx.error = err; return false; }
            bool w1 = false, w2 = false;
            ShapeFile * s2 = fhnet::Like(sh,net,w1);
            ShapeFile * p2 = fhnet::Like(ppl,net,w2);
            std::vector<int> src;
            for(auto & p : fhnet::Points(s2)) { double d; src.push_back(std::isfinite(p.first)? g.Nearest(p.first,p.second,d) : -1); }
            std::vector<std::pair<double,double>> people = fhnet::Points(p2);
            ctx.Progress(0.3,"Times from the shelters");
            std::vector<double> time;
            std::vector<int> prev, which;
            fhnet::Dijkstra(g,src,time,prev,which);
            //the people: a copy with the results
            ShapeFile * out = new ShapeFile();
            out->SetProjection(net->GetProjection());
            ShapeLayer * ol = new ShapeLayer();
            out->AddLayer(ol);
            ol->AddAttribute("shelter",ATTRIBUTE_TYPE_FLOAT64);
            ol->AddAttribute("time_min",ATTRIBUTE_TYPE_FLOAT64);
            ol->AddAttribute("reachable",ATTRIBUTE_TYPE_FLOAT64);
            ShapeFile * routes = nullptr;
            ShapeLayer * rl = nullptr;
            bool want_routes = ctx.args.GetBool("routes",true);
            if(want_routes)
            {
                routes = new ShapeFile();
                routes->SetProjection(net->GetProjection());
                rl = new ShapeLayer();
                routes->AddLayer(rl);
                rl->AddAttribute("person",ATTRIBUTE_TYPE_FLOAT64);
                rl->AddAttribute("shelter",ATTRIBUTE_TYPE_FLOAT64);
                rl->AddAttribute("time_min",ATTRIBUTE_TYPE_FLOAT64);
            }
            int unreachable = 0;
            double total = 0;
            int counted = 0;
            for(size_t i = 0; i < people.size(); i++)
            {
                if(!std::isfinite(people[i].first)) continue;
                double d;
                int u = g.Nearest(people[i].first,people[i].second,d);
                Feature * f = new Feature();
                f->AddShape(new LSMPoint(people[i].first,people[i].second));
                int id = ol->AddFeature(f);
                bool ok = u >= 0 && std::isfinite(time[(size_t)(u)]);
                //(the walk to the network at 5 km/h)
                double t = ok? time[(size_t)(u)] + d / (5.0 / 3.6) : std::nan("");
                ol->SetFeatureAttribute(id,"shelter",ok? (double)(which[(size_t)(u)] + 1) : std::nan(""));
                ol->SetFeatureAttribute(id,"time_min",ok? t / 60.0 : std::nan(""));
                ol->SetFeatureAttribute(id,"reachable",ok? 1.0 : 0.0);
                if(!ok) { unreachable++; continue; }
                total += t / 60.0; counted++;
                if(rl)
                {
                    Feature * rf = new Feature();
                    LSMLine * l = new LSMLine();
                    l->AddVertex(people[i].first,people[i].second);
                    for(int v = u; v >= 0; v = prev[(size_t)(v)]) l->AddVertex(g.xy[(size_t)(v)].first,g.xy[(size_t)(v)].second);
                    rf->AddShape(l);
                    int rid = rl->AddFeature(rf);
                    rl->SetFeatureAttribute(rid,"person",(double)(i + 1));
                    rl->SetFeatureAttribute(rid,"shelter",(double)(which[(size_t)(u)] + 1));
                    rl->SetFeatureAttribute(rid,"time_min",t / 60.0);
                }
            }
            if(w1) { s2->Destroy(); delete s2; }
            if(w2) { p2->Destroy(); delete p2; }
            ctx.Output(out,"evacuation","Evacuation: shelter, time (minutes), reachable","Evacuation");
            if(routes) ctx.Output(routes,"evacuation_routes","Evacuation routes","Evacuation");
            std::ostringstream o;
            o << people.size() << " people/buildings: " << unreachable << " can not reach a shelter";
            if(counted > 0) o << ", the others " << total / counted << " minutes on average";
            if(blocked > 0) o << " (" << blocked << " road segments blocked by the hazard)";
            ctx.result_text = o.str();
            ctx.Log(o.str());
            return true;
        };
        GetToolRegistry().Register(t);
    }
}
