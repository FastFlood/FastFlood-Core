#ifndef FHNETWORKIMPACT_H
#define FHNETWORKIMPACT_H

/*
 * Networks of lines (roads, paths, pipes, rivers) and floods (Network):
 *  - NetworkFloodImpact: which roads a flood (a map of depth, or any hazard) cuts, the parts of the network that fall
 *    apart, and for every building (or person) the time to the nearest facility (hospital, shelter, fire station)
 *    before and during the flood: slower, cut off (isolated) or flooded itself; with people (an attribute) counted
 *  - NetworkTopology: a clean network of any line layer: ends within a distance joined, lines split where they
 *    cross (optional; bridges and tunnels in OpenStreetMap only meet at their ends) and at ends that touch them,
 *    segments between junctions with from_node, to_node and length, and the junctions (degree; dead ends)
 *  - NetworkComponents: the parts of a network that are connected (component and its length)
 *  - NetworkODMatrix: the travel time and distance from every origin to every destination (or the nearest k)
 * In scripts the type Network: routes, travel times, components, blocking by a hazard map and betweenness.
 * Times use the speeds of fhnet (attributes maxspeed or speed, else the road class; walk: 5 km/h).
 * Places are snapped to the nearest junction with a k-d tree (fhpointtools.h).
 */

#include <string>
#include <vector>
#include <map>
#include <queue>
#include <cmath>
#include <limits>
#include <fstream>
#include <algorithm>
#include <numeric>
#include <unordered_map>
#include "fhunicode.h"
#include "fhnetwork.h"
#include "fhnetworkanalysis.h"
#include "fhpointtools.h"
#include "fhgisutil.h"
#include "fhparallel.h"
#include "fhscriptcall.h"

namespace fhnetx
{

using fhnet::Graph;
using fhnet::Edge;
const double INF = std::numeric_limits<double>::infinity();

// snapping of places to the nodes of a graph (a k-d tree; longitude scaled by the cosine of the latitude)
struct Snapper
{
    fhknn::Index ix;
    std::vector<int> node;
    double sx = 1.0;
    void Build(const Graph & g)
    {
        std::vector<double> x, y;
        double lat = 0;
        int n = 0;
        for(size_t i = 0; i < g.xy.size(); i++) if(!g.adj[i].empty()) { lat += g.xy[i].second; n++; }
        sx = g.geographic && n > 0? std::cos(lat / n * 3.14159265358979 / 180.0) : 1.0;
        for(size_t i = 0; i < g.xy.size(); i++)
        {
            if(g.adj[i].empty()) continue;
            x.push_back(g.xy[i].first * sx);
            y.push_back(g.xy[i].second);
            node.push_back((int)(i));
        }
        ix.Build(x,y);
    }
    int Nearest(const Graph & g, double x, double y, double & d) const
    {
        std::vector<size_t> id;
        std::vector<double> dd;
        if(!std::isfinite(x) || ix.Nearest(x * sx,y,1,id,dd) == 0) { d = INF; return -1; }
        int n = node[id[0]];
        d = g.Dist(x,y,g.xy[(size_t)(n)].first,g.xy[(size_t)(n)].second);
        return n;
    }
};

// the value of a map at a place (0 outside or missing)
inline double HazardAt(const GeoMapf * h, double x, double y)
{
    if(h == nullptr) return 0.0;
    int c = (int)(std::floor((x - h->west()) / h->cellSizeX())), r = (int)(std::floor((y - h->north()) / h->cellSizeY()));
    if(r < 0 || c < 0 || r >= h->nrRows() || c >= h->nrCols()) return 0.0;
    float v = h->data[r][c];
    return pcr::isMV(v) || !std::isfinite(v)? 0.0 : v;
}

// the blocked edges of a graph under a hazard (the ends and the middle of a segment above the threshold; as
// fhnet::Build): a set of (node, index in adj)
struct Blocked
{
    std::vector<std::vector<char>> b;
    std::vector<double> depth;             // the highest hazard on every edge (per node and index)
    std::vector<std::vector<float>> d;
    bool Is(int u, size_t k) const { return !b.empty() && b[(size_t)(u)][k]; }
};
inline Blocked Block(const Graph & g, const GeoMapf * hazard, double threshold)
{
    Blocked bl;
    bl.b.resize(g.adj.size());
    bl.d.resize(g.adj.size());
    for(size_t u = 0; u < g.adj.size(); u++)
    {
        bl.b[u].assign(g.adj[u].size(),0);
        bl.d[u].assign(g.adj[u].size(),0.0f);
        for(size_t k = 0; k < g.adj[u].size(); k++)
        {
            const auto & a = g.xy[u];
            const auto & c = g.xy[(size_t)(g.adj[u][k].to)];
            //(samples along the segment: every quarter, so a narrow flood across a long segment is found)
            double h = 0;
            for(int s = 0; s <= 4; s++) { double t = s / 4.0; h = std::max(h,HazardAt(hazard,a.first + t * (c.first - a.first),a.second + t * (c.second - a.second))); }
            bl.d[u][k] = (float)(h);
            bl.b[u][k] = h > threshold;
        }
    }
    return bl;
}

// times from sources, skipping blocked edges
inline void Times(const Graph & g, const Blocked * bl, const std::vector<int> & sources, std::vector<double> & time, std::vector<int> & prev, std::vector<int> & src)
{
    size_t n = g.xy.size();
    time.assign(n,INF);
    prev.assign(n,-1);
    src.assign(n,-1);
    using Q = std::pair<double,int>;
    std::priority_queue<Q,std::vector<Q>,std::greater<Q>> q;
    for(size_t i = 0; i < sources.size(); i++)
    {
        int s = sources[i];
        if(s < 0 || time[(size_t)(s)] == 0) continue;
        time[(size_t)(s)] = 0;
        src[(size_t)(s)] = (int)(i);
        q.push({0.0,s});
    }
    while(!q.empty())
    {
        auto [t,u] = q.top();
        q.pop();
        if(t > time[(size_t)(u)]) continue;
        const std::vector<Edge> & adj = g.adj[(size_t)(u)];
        for(size_t k = 0; k < adj.size(); k++)
        {
            if(bl && bl->Is(u,k)) continue;
            double nt = t + adj[k].time;
            if(nt < time[(size_t)(adj[k].to)])
            {
                time[(size_t)(adj[k].to)] = nt;
                prev[(size_t)(adj[k].to)] = u;
                src[(size_t)(adj[k].to)] = src[(size_t)(u)];
                q.push({nt,adj[k].to});
            }
        }
    }
}

// the connected parts (component of every node, -1 for nodes without edges); sizes: the length of each part
inline std::vector<int> Components(const Graph & g, const Blocked * bl, std::vector<double> & length)
{
    std::vector<int> comp(g.xy.size(),-1);
    length.clear();
    for(size_t s = 0; s < g.xy.size(); s++)
    {
        if(comp[s] >= 0) continue;
        bool any = false;
        for(size_t k = 0; k < g.adj[s].size(); k++) if(!(bl && bl->Is((int)(s),k))) any = true;
        if(!any) continue;
        int c = (int)(length.size());
        length.push_back(0.0);
        std::vector<int> st = {(int)(s)};
        comp[s] = c;
        while(!st.empty())
        {
            int u = st.back();
            st.pop_back();
            for(size_t k = 0; k < g.adj[(size_t)(u)].size(); k++)
            {
                if(bl && bl->Is(u,k)) continue;
                const Edge & e = g.adj[(size_t)(u)][k];
                if(u < e.to) length[(size_t)(c)] += e.length;
                if(comp[(size_t)(e.to)] < 0) { comp[(size_t)(e.to)] = c; st.push_back(e.to); }
            }
        }
    }
    return comp;
}

// a copy of the features of a layer (shapes and attributes) with attributes added
inline ShapeFile * CopyFeatures(ShapeFile * s, const std::vector<std::string> & add, ShapeLayer *& l, std::vector<std::pair<int,int>> & index)
{
    ShapeFile * o = fhgis::NewLayerLike(s,{},l);
    index.clear();
    for(int li = 0; li < s->GetLayerCount(); li++)
    {
        ShapeLayer * sl = s->GetLayer(li);
        fhgis::AddAttributesOf(sl,l);
        for(const std::string & a : add) if(l->GetAttributeIndex(a) < 0) l->AddAttribute(a,ATTRIBUTE_TYPE_FLOAT64);
        for(int fi = 0; fi < sl->GetFeatureCount(); fi++)
        {
            Feature * f = sl->GetFeature(fi);
            Feature * nf = new Feature();
            for(int k = 0; k < f->GetShapeCount(); k++) if(f->GetShape(k)) nf->AddShape(f->GetShape(k)->Copy());
            int id = l->AddFeature(nf);
            fhgis::CopyAttributes(sl,fi,l,id);
            index.push_back({li,fi});
        }
    }
    return o;
}

// the snapped nodes and weights of places (points, or the middle of buildings), in the coordinates of the network
struct Places
{
    std::vector<std::pair<double,double>> xy;
    std::vector<int> node;
    std::vector<double> snap, weight;
};
inline Places PlacesOf(const Graph & g, const Snapper & sn, ShapeFile * pts, ShapeFile * net, const std::string & weight)
{
    Places p;
    bool w = false;
    ShapeFile * q = fhnet::Like(pts,net,w);
    p.xy = fhnet::Points(q);
    ShapeLayer * l = q->GetLayerCount() > 0? q->GetLayer(0) : nullptr;
    int fi = 0;
    for(auto & xy : p.xy)
    {
        double d = INF;
        p.node.push_back(sn.Nearest(g,xy.first,xy.second,d));
        p.snap.push_back(d);
        double v = (!weight.empty() && l && fi < l->GetFeatureCount())? fhgis::Attribute(l,weight,fi,1.0) : 1.0;
        p.weight.push_back(std::isfinite(v)? v : 1.0);
        fi++;
    }
    if(w) { q->Destroy(); delete q; }
    return p;
}

// --- the type Network of scripts ------------------------------------------------------------------------------------------

class Network
{
public:
    Graph g;
    Snapper sn;
    Blocked bl;
    bool blocked = false;
    std::string crs;
    int refs = 1;
    void AddRef() { refs++; }
    void Release() { if(--refs == 0) delete this; }
};

inline Network * NetworkOf(const ShapeFile * lines, const std::string & mode)
{
    if(lines == nullptr) { ScriptSetException("No lines"); return nullptr; }
    Network * n = new Network();
    std::string err;
    int b = 0;
    if(!fhnet::Build(const_cast<ShapeFile *>(lines),mode,nullptr,0.0,n->g,err,b)) { delete n; ScriptSetException(err); return nullptr; }
    n->sn.Build(n->g);
    n->crs = const_cast<ShapeFile *>(lines)->GetProjection().GetWKT();
    return n;
}
inline int NNodes(Network * n) { return (int)(n->g.xy.size()); }
inline int NEdges(Network * n) { size_t e = 0; for(auto & a : n->g.adj) e += a.size(); return (int)(e / 2); }
inline bool Valid(Network * n, int a) { if(a < 0 || a >= (int)(n->g.xy.size())) { ScriptSetException("No node " + std::to_string(a)); return false; } return true; }
inline double NX(int a, Network * n) { return Valid(n,a)? n->g.xy[(size_t)(a)].first : NAN; }
inline double NY(int a, Network * n) { return Valid(n,a)? n->g.xy[(size_t)(a)].second : NAN; }
inline int NDegree(int a, Network * n) { return Valid(n,a)? (int)(n->g.adj[(size_t)(a)].size()) : 0; }
inline int NNearest(double x, double y, Network * n) { double d; return n->sn.Nearest(n->g,x,y,d); }
inline void NBlock(const GeoMapf * hazard, double threshold, Network * n) { if(hazard == nullptr) return; n->bl = Block(n->g,hazard,threshold); n->blocked = true; }
inline void NUnblock(Network * n) { n->bl = Blocked(); n->blocked = false; }
inline int NBlockedEdges(Network * n) { int c = 0; if(!n->blocked) return 0; for(auto & v : n->bl.b) for(char x : v) c += x; return c / 2; }

inline CScriptArray * DoubleArray(const std::vector<double> & v)
{
    asIScriptContext * ctx = asGetActiveContext();
    CScriptArray * a = CScriptArray::Create(ctx->GetEngine()->GetTypeInfoByDecl("array<double>"),(asUINT)(v.size()));
    for(size_t i = 0; i < v.size(); i++) *(double *)(a->At((asUINT)(i))) = v[i];
    return a;
}
inline CScriptArray * IntArray(const std::vector<int> & v)
{
    asIScriptContext * ctx = asGetActiveContext();
    CScriptArray * a = CScriptArray::Create(ctx->GetEngine()->GetTypeInfoByDecl("array<int>"),(asUINT)(v.size()));
    for(size_t i = 0; i < v.size(); i++) *(int *)(a->At((asUINT)(i))) = v[i];
    return a;
}
// seconds to every node (infinity: not reachable)
inline CScriptArray * NTimes(int from, Network * n)
{
    if(!Valid(n,from)) return nullptr;
    std::vector<double> t;
    std::vector<int> p, s;
    Times(n->g,n->blocked? &n->bl : nullptr,{from},t,p,s);
    return DoubleArray(t);
}
inline CScriptArray * NRoute(int from, int to, Network * n)
{
    if(!Valid(n,from) || !Valid(n,to)) return nullptr;
    std::vector<double> t;
    std::vector<int> p, s;
    Times(n->g,n->blocked? &n->bl : nullptr,{from},t,p,s);
    if(!std::isfinite(t[(size_t)(to)])) return IntArray({});
    return IntArray(fhnet2::PathTo(p,to));
}
inline double NTime(int from, int to, Network * n)
{
    if(!Valid(n,from) || !Valid(n,to)) return NAN;
    std::vector<double> t;
    std::vector<int> p, s;
    Times(n->g,n->blocked? &n->bl : nullptr,{from},t,p,s);
    return t[(size_t)(to)];
}
inline ShapeFile * NRouteShape(int from, int to, Network * n)
{
    if(!Valid(n,from) || !Valid(n,to)) return nullptr;
    std::vector<double> t;
    std::vector<int> p, s;
    Times(n->g,n->blocked? &n->bl : nullptr,{from},t,p,s);
    ShapeLayer * l = nullptr;
    ShapeFile * o = fhgis::NewLayer(n->crs,{"time_s","length_m"},l);
    if(!std::isfinite(t[(size_t)(to)])) return o;
    std::vector<int> path = fhnet2::PathTo(p,to);
    fhgis::Path q;
    double len = 0;
    for(size_t i = 0; i < path.size(); i++)
    {
        q.push_back({n->g.xy[(size_t)(path[i])].first,n->g.xy[(size_t)(path[i])].second});
        if(i > 0) len += n->g.Dist(q[i - 1].first,q[i - 1].second,q[i].first,q[i].second);
    }
    int f = fhgis::AddLine(l,q);
    l->SetFeatureAttribute(f,"time_s",t[(size_t)(to)]);
    l->SetFeatureAttribute(f,"length_m",len);
    return o;
}
inline CScriptArray * NComponents(Network * n)
{
    std::vector<double> len;
    return IntArray(Components(n->g,n->blocked? &n->bl : nullptr,len));
}
inline CScriptArray * NBetweenness(int sample, Network * n)
{
    std::map<std::pair<int,int>,double> ebc;
    std::vector<double> nbc, cl;
    fhnet2::Centrality(n->g,sample,1,ebc,nbc,cl);
    return DoubleArray(nbc);
}

} // namespace fhnetx

inline void FHRegisterNetworkScripting(asIScriptEngine * engine, const FHScriptReg & reg)
{
    using namespace fhnetx;
    int r = engine->RegisterObjectType("Network",0,asOBJ_REF); assert(r >= 0);
    r = engine->RegisterObjectBehaviour("Network",asBEHAVE_ADDREF,"void f()",FH_SCRIPT_METHOD(Network,AddRef)); assert(r >= 0);
    r = engine->RegisterObjectBehaviour("Network",asBEHAVE_RELEASE,"void f()",FH_SCRIPT_METHOD(Network,Release)); assert(r >= 0);
    auto m = [&](const char * decl, const asSFuncPtr & f) { int q = engine->RegisterObjectMethod("Network",decl,f,FH_SCRIPT_CONV_OBJLAST); assert(q >= 0); (void)(q); };
    m("int Nodes()",FH_SCRIPT_PTR_OBJLAST(NNodes));
    m("int Edges()",FH_SCRIPT_PTR_OBJLAST(NEdges));
    m("double X(int node)",FH_SCRIPT_PTR_OBJLAST(NX));
    m("double Y(int node)",FH_SCRIPT_PTR_OBJLAST(NY));
    m("int Degree(int node)",FH_SCRIPT_PTR_OBJLAST(NDegree));
    m("int Nearest(double x, double y)",FH_SCRIPT_PTR_OBJLAST(NNearest));
    m("void Block(const Map &in hazard, double threshold)",FH_SCRIPT_PTR_OBJLAST(NBlock));
    m("void Unblock()",FH_SCRIPT_PTR_OBJLAST(NUnblock));
    m("int BlockedEdges()",FH_SCRIPT_PTR_OBJLAST(NBlockedEdges));
    m("array<double>@ Times(int from)",FH_SCRIPT_PTR_OBJLAST(NTimes));
    m("double Time(int from, int to)",FH_SCRIPT_PTR_OBJLAST(NTime));
    m("array<int>@ Route(int from, int to)",FH_SCRIPT_PTR_OBJLAST(NRoute));
    m("Shapes@ RouteShape(int from, int to)",FH_SCRIPT_PTR_OBJLAST(NRouteShape));
    m("array<int>@ Components()",FH_SCRIPT_PTR_OBJLAST(NComponents));
    m("array<double>@ Betweenness(int sample = 0)",FH_SCRIPT_PTR_OBJLAST(NBetweenness));
    reg("Network@ NetworkOf(const Shapes &in lines, const string &in mode = \"drive\")",FH_SCRIPT_PTR_FUNCTION(NetworkOf),"Network","A network of lines (roads; mode drive or walk) for routes and travel times in scripts: n.Nearest(x, y), n.Route(a, b), n.Time(a, b) (s), n.Times(a), n.RouteShape(a, b), n.Block(flood, 0.3) (segments above the threshold closed), n.Unblock(), n.Components(), n.Betweenness(), n.Degree(node), n.X(node), n.Y(node).");
}

// (defined in fhnetworkimpact.cpp: the tools are registered in one file, not compiled in every file that includes
// this one)
void FHRegisterNetworkImpactTools();

#endif // FHNETWORKIMPACT_H
