#ifndef FHNETWORKANALYSIS_H
#define FHNETWORKANALYSIS_H

/*
 * More analysis of road networks (fhnetwork.h has the graph, routes, travel times and evacuation):
 *  - NetworkCentrality:   betweenness (how many fastest routes use a road; Brandes 2001) and closeness of the
 *                         network, which roads matter most (as v.net.centrality)
 *  - NetworkAllocation:   every road to the facility (shelter, hospital, fire station) that is fastest to reach (as
 *                         v.net.alloc)
 *  - NetworkTour:         the fastest round trip along stops (nearest neighbour and 2-opt; as v.net.salesman)
 *  - NetworkSteiner:      the shortest network that connects points (the minimum spanning tree of the fastest
 *                         routes between them; as v.net.steiner)
 */

#include "fhnetwork.h"
#include "fhgisutil.h"

namespace fhnet2
{

using fhnet::Graph;
using fhnet::Edge;

// betweenness of the edges and nodes, and the closeness of the nodes, from all (or a sample of) sources
inline void Centrality(const Graph & g, int sample, unsigned seed, std::map<std::pair<int,int>,double> & edge_bc, std::vector<double> & node_bc, std::vector<double> & closeness)
{
    size_t n = g.xy.size();
    node_bc.assign(n,0.0);
    closeness.assign(n,0.0);
    std::vector<int> src;
    for(size_t i = 0; i < n; i++) if(!g.adj[i].empty()) src.push_back((int)(i));
    double scale = 1.0;
    if(sample > 0 && sample < (int)(src.size()))
    {
        std::mt19937 rng(seed);
        std::shuffle(src.begin(),src.end(),rng);
        scale = (double)(src.size()) / sample;
        src.resize((size_t)(sample));
    }
    std::mutex mu;
    std::atomic<size_t> next{0};
    std::vector<std::thread> th;
    unsigned nt = std::max(1u,std::thread::hardware_concurrency());
    for(unsigned t = 0; t < nt; t++)
    {
        th.emplace_back([&]()
        {
            std::map<std::pair<int,int>,double> eb;
            std::vector<double> nb(n,0.0), cl(n,0.0);
            std::vector<double> dist(n), sigma(n), delta(n);
            std::vector<std::vector<std::pair<int,int>>> pred(n);
            while(true)
            {
                size_t k = next.fetch_add(1);
                if(k >= src.size()) break;
                int s = src[k];
                std::fill(dist.begin(),dist.end(),std::numeric_limits<double>::infinity());
                std::fill(sigma.begin(),sigma.end(),0.0);
                std::fill(delta.begin(),delta.end(),0.0);
                for(auto & p : pred) p.clear();
                std::vector<int> stack;
                using Q = std::pair<double,int>;
                std::priority_queue<Q,std::vector<Q>,std::greater<Q>> q;
                dist[(size_t)(s)] = 0; sigma[(size_t)(s)] = 1;
                q.push({0,s});
                std::vector<char> done(n,0);
                while(!q.empty())
                {
                    auto [d,u] = q.top();
                    q.pop();
                    if(done[(size_t)(u)]) continue;
                    done[(size_t)(u)] = 1;
                    stack.push_back(u);
                    for(const Edge & e : g.adj[(size_t)(u)])
                    {
                        double nd = d + e.time;
                        if(nd < dist[(size_t)(e.to)] - 1e-9)
                        {
                            dist[(size_t)(e.to)] = nd;
                            sigma[(size_t)(e.to)] = sigma[(size_t)(u)];
                            pred[(size_t)(e.to)].assign(1,{u,e.feature});
                            q.push({nd,e.to});
                        }
                        else if(std::fabs(nd - dist[(size_t)(e.to)]) <= 1e-9)
                        {
                            sigma[(size_t)(e.to)] += sigma[(size_t)(u)];
                            pred[(size_t)(e.to)].push_back({u,e.feature});
                        }
                    }
                }
                double tot = 0;
                int reached = 0;
                for(int v : stack) if(v != s) { tot += dist[(size_t)(v)]; reached++; }
                if(tot > 0) cl[(size_t)(s)] += reached / tot;
                for(auto it = stack.rbegin(); it != stack.rend(); ++it)
                {
                    int w = *it;
                    for(auto & pv : pred[(size_t)(w)])
                    {
                        int v = pv.first;
                        double c = sigma[(size_t)(v)] / sigma[(size_t)(w)] * (1.0 + delta[(size_t)(w)]);
                        eb[{std::min(v,w),std::max(v,w)}] += c;
                        delta[(size_t)(v)] += c;
                    }
                    if(w != s) nb[(size_t)(w)] += delta[(size_t)(w)];
                }
            }
            std::lock_guard<std::mutex> lock(mu);
            for(auto & kv : eb) edge_bc[kv.first] += kv.second * scale;
            for(size_t i = 0; i < n; i++) { node_bc[i] += nb[i] * scale; closeness[i] += cl[i]; }
        });
    }
    for(auto & t : th) t.join();
    //(undirected: every route is counted from both ends)
    for(auto & kv : edge_bc) kv.second *= 0.5;
    for(double & v : node_bc) v *= 0.5;
}

// the fastest times between stops (a matrix) and the routes between them
inline std::vector<std::vector<double>> TimeMatrix(const Graph & g, const std::vector<int> & stops, std::vector<std::vector<int>> & prev)
{
    std::vector<std::vector<double>> m(stops.size());
    prev.assign(stops.size(),std::vector<int>());
    fhgis::ParallelRows((int)(stops.size()),[&](int i)
    {
        std::vector<double> t;
        std::vector<int> src;
        fhnet::Dijkstra(g,{stops[(size_t)(i)]},t,prev[(size_t)(i)],src);
        for(int s : stops) m[(size_t)(i)].push_back(s >= 0? t[(size_t)(s)] : std::numeric_limits<double>::infinity());
    });
    return m;
}

// a round trip: nearest neighbour from the first stop, improved with 2-opt
inline std::vector<int> Tour(const std::vector<std::vector<double>> & m, double & total)
{
    size_t n = m.size();
    std::vector<int> t = {0};
    std::vector<char> used(n,0);
    used[0] = 1;
    for(size_t k = 1; k < n; k++)
    {
        int last = t.back(), best = -1;
        double bd = std::numeric_limits<double>::infinity();
        for(size_t j = 0; j < n; j++) if(!used[j] && m[(size_t)(last)][j] < bd) { bd = m[(size_t)(last)][j]; best = (int)(j); }
        if(best < 0) for(size_t j = 0; j < n; j++) if(!used[j]) { best = (int)(j); break; }
        used[(size_t)(best)] = 1;
        t.push_back(best);
    }
    auto len = [&](const std::vector<int> & v) { double s = 0; for(size_t k = 0; k < v.size(); k++) s += m[(size_t)(v[k])][(size_t)(v[(k + 1) % v.size()])]; return s; };
    bool better = true;
    while(better && n > 3)
    {
        better = false;
        for(size_t a = 1; a + 1 < n; a++) for(size_t b = a + 1; b < n; b++)
        {
            std::vector<int> v = t;
            std::reverse(v.begin() + (long)(a),v.begin() + (long)(b) + 1);
            if(len(v) < len(t) - 1e-9) { t = v; better = true; }
        }
    }
    total = len(t);
    return t;
}

// the path of nodes from the source of a Dijkstra (prev) to a node
inline std::vector<int> PathTo(const std::vector<int> & prev, int to)
{
    std::vector<int> p;
    for(int u = to; u >= 0; u = prev[(size_t)(u)]) p.push_back(u);
    std::reverse(p.begin(),p.end());
    return p;
}

// the snapped nodes of points
inline std::vector<int> NodesOf(const Graph & g, ShapeFile * pts, ShapeFile * net, std::vector<fhgis::XY> * xy_out = nullptr)
{
    bool w = false;
    ShapeFile * p = fhnet::Like(pts,net,w);
    std::vector<std::pair<double,double>> xy = fhnet::Points(p);
    if(w) { p->Destroy(); delete p; }
    std::vector<int> n;
    for(auto & q : xy) { double d; n.push_back(std::isfinite(q.first)? g.Nearest(q.first,q.second,d) : -1); }
    if(xy_out) *xy_out = xy;
    return n;
}

} // namespace fhnet2

// (defined in fhnetworkanalysis.cpp: the tools are registered in one file, not compiled in every file that includes
// this one)
void FHRegisterNetworkAnalysisTools();

#endif // FHNETWORKANALYSIS_H
