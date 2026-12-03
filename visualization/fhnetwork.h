#ifndef FHNETWORK_H
#define FHNETWORK_H

/*
 * Routes over networks of lines (roads, paths):
 *  - the network: the lines joined where their vertices meet; the time of a segment from its length and a speed (an
 *    attribute maxspeed or speed in km/h, else the class of the road: highway, fclass, type; or walking)
 *  - hazards: a map (flood depth, ...) blocks the segments where it is above a threshold
 *  - Route: the fastest route between two places; TravelTime: the time from origins to every segment (service areas);
 *    Evacuation: from every person or building to the nearest reachable shelter, with the route and the time
 */

#include <string>
#include <vector>
#include <map>
#include <queue>
#include <unordered_map>
#include <cmath>
#include <limits>
#include <algorithm>
#include "../geospatial/map/map.h"
#include "../geospatial/shape/shapefile.h"
#include "../algorithms/rasteralgorithms/vectorwarp.h"
#include "../common/registry/toolregistry.h"

namespace fhnet
{

struct Edge { int to; double time, length; int feature; };

struct Graph
{
    std::vector<std::pair<double,double>> xy;
    std::vector<std::vector<Edge>> adj;
    bool geographic = false;
    std::map<std::pair<long long,long long>,int> index;
    double tol = 1e-6;
    int Node(double x, double y)
    {
        std::pair<long long,long long> k = {(long long)(std::llround(x / tol)),(long long)(std::llround(y / tol))};
        auto it = index.find(k);
        if(it != index.end()) return it->second;
        int id = (int)(xy.size());
        index[k] = id;
        xy.push_back({x,y});
        adj.emplace_back();
        return id;
    }
    double Dist(double x0, double y0, double x1, double y1) const
    {
        if(!geographic) return std::hypot(x1 - x0,y1 - y0);
        double p = 3.14159265358979 / 180.0;
        double a = std::sin((y1 - y0) * p / 2), b = std::sin((x1 - x0) * p / 2);
        double h = a * a + std::cos(y0 * p) * std::cos(y1 * p) * b * b;
        return 2 * 6371000.0 * std::asin(std::min(1.0,std::sqrt(h)));
    }
    // the nearest node (brute force over the nodes)
    int Nearest(double x, double y, double & d) const
    {
        int best = -1;
        d = std::numeric_limits<double>::infinity();
        for(size_t i = 0; i < xy.size(); i++)
        {
            if(adj[i].empty()) continue;
            double e = Dist(x,y,xy[i].first,xy[i].second);
            if(e < d) { d = e; best = (int)(i); }
        }
        return best;
    }
};

// the speed of a road class (km/h)
inline double ClassSpeed(std::string c)
{
    std::transform(c.begin(),c.end(),c.begin(),[](unsigned char x){ return (char)(std::tolower(x)); });
    static const std::vector<std::pair<const char *,double>> s = {{"motorway",100},{"trunk",80},{"primary",60},{"secondary",50},{"tertiary",40},
        {"unclassified",30},{"residential",30},{"living",15},{"service",20},{"track",15},{"cycle",15},{"foot",5},{"path",5},{"pedestrian",5},{"steps",3}};
    for(const auto & p : s) if(c.find(p.first) != std::string::npos) return p.second;
    return 30.0;
}

// builds the network of the lines; mode: drive or walk (5 km/h); hazard and threshold: blocked segments
inline bool Build(ShapeFile * lines, const std::string & mode, const cTMapf * hazard, double threshold, Graph & g, std::string & err, int & blocked)
{
    blocked = 0;
    g.geographic = !lines->GetProjection().IsValid() || lines->GetProjection().IsGeneric() || !lines->GetProjection().IsProjected();
    g.tol = g.geographic? 1e-6 : 0.01;
    ShapeFile * hz = nullptr;
    (void)(hz);
    auto hazard_at = [&](double x, double y) -> double
    {
        if(hazard == nullptr) return 0.0;
        int c = (int)(std::floor((x - hazard->west()) / hazard->cellSizeX()));
        int r = (int)(std::floor((y - hazard->north()) / hazard->cellSizeY()));
        if(r < 0 || c < 0 || r >= hazard->nrRows() || c >= hazard->nrCols()) return 0.0;
        float v = hazard->data[r][c];
        return pcr::isMV(v)? 0.0 : v;
    };
    //the segments of all lines (with the speed and the feature), and the ends of the lines
    struct Seg { double x0, y0, x1, y1, ms; int fi; };
    std::vector<Seg> segs;
    std::vector<std::pair<double,double>> ends;
    for(int li = 0; li < lines->GetLayerCount(); li++)
    {
        ShapeLayer * lay = lines->GetLayer(li);
        int ai = -1, ci = -1;
        for(const char * a : {"maxspeed","speed","max_speed","snelheid"}) if(ai < 0) ai = lay->GetAttributeIndex(a);
        for(const char * a : {"highway","fclass","type","class","road_type"}) if(ci < 0) ci = lay->GetAttributeIndex(a);
        for(int fi = 0; fi < lay->GetFeatureCount(); fi++)
        {
            Feature * f = lay->GetFeature(fi);
            double kmh = 30.0;
            if(mode == "walk") kmh = 5.0;
            else
            {
                if(ci >= 0) kmh = ClassSpeed(lay->GetAttributeValue(ci,fi));
                if(ai >= 0) { double v = std::atof(lay->GetAttributeValue(ai,fi).c_str()); if(v > 0) kmh = v; }
            }
            double ms = kmh / 3.6;
            auto add = [&](LSMLine * l)
            {
                int n = l->GetVertexCount();
                double * v = l->GetVertexData();
                if(n < 2 || v == nullptr) return;
                for(int i = 0; i + 1 < n; i++) segs.push_back({v[2 * i],v[2 * i + 1],v[2 * i + 2],v[2 * i + 3],ms,fi});
                ends.push_back({v[0],v[1]});
                ends.push_back({v[2 * n - 2],v[2 * n - 1]});
            };
            for(int si = 0; si < f->GetShapeCount(); si++)
            {
                LSMShape * sh = f->GetShape(si);
                if(sh == nullptr) continue;
                if(sh->GetType() == LISEM_SHAPE_LINE) add((LSMLine *)(sh));
                else if(sh->GetType() == LISEM_SHAPE_MULTILINE) { LSMMultiLine * ml = (LSMMultiLine *)(sh); for(int k = 0; k < ml->GetLineCount(); k++) add(ml->GetLine(k)); }
            }
        }
    }
    //ends of lines on another line (T junctions, as drawn by hand) split that line there; lines that only cross
    //(bridges, tunnels) stay apart, as in OpenStreetMap
    double snap = g.geographic? 5e-6 : 0.5;
    double cell = g.geographic? 1e-3 : 100.0;
    std::unordered_map<long long,std::vector<int>> grid;
    auto key = [](long long a, long long b) { return a * 2000003LL + b; };
    for(size_t i = 0; i < ends.size(); i++) grid[key((long long)(std::floor(ends[i].first / cell)),(long long)(std::floor(ends[i].second / cell)))].push_back((int)(i));
    for(const Seg & sg : segs)
    {
        std::vector<double> ts = {0.0,1.0};
        double ex = sg.x1 - sg.x0, ey = sg.y1 - sg.y0, l2 = ex * ex + ey * ey;
        if(l2 > 0)
        {
            long long ca = (long long)(std::floor((std::min(sg.x0,sg.x1) - snap) / cell)), cb = (long long)(std::floor((std::max(sg.x0,sg.x1) + snap) / cell));
            long long ra = (long long)(std::floor((std::min(sg.y0,sg.y1) - snap) / cell)), rb = (long long)(std::floor((std::max(sg.y0,sg.y1) + snap) / cell));
            auto test = [&](int e)
            {
                double px = ends[(size_t)(e)].first, py = ends[(size_t)(e)].second;
                double t = ((px - sg.x0) * ex + (py - sg.y0) * ey) / l2;
                if(t <= 1e-9 || t >= 1.0 - 1e-9) return;
                double qx = sg.x0 + t * ex, qy = sg.y0 + t * ey;
                if(std::hypot(px - qx,py - qy) <= snap) ts.push_back(t);
            };
            //(a long segment over many cells: all the ends, else the ends in the cells around the segment)
            if((double)(cb - ca + 1) * (double)(rb - ra + 1) > (double)(ends.size())) { for(size_t e = 0; e < ends.size(); e++) test((int)(e)); }
            else for(long long a = ca; a <= cb; a++) for(long long b = ra; b <= rb; b++)
            {
                auto it = grid.find(key(a,b));
                if(it == grid.end()) continue;
                for(int e : it->second) test(e);
            }
        }
        std::sort(ts.begin(),ts.end());
        ts.erase(std::unique(ts.begin(),ts.end()),ts.end());
        for(size_t k = 0; k + 1 < ts.size(); k++)
        {
            double x0 = sg.x0 + ts[k] * ex, y0 = sg.y0 + ts[k] * ey, x1 = sg.x0 + ts[k + 1] * ex, y1 = sg.y0 + ts[k + 1] * ey;
            if(hazard && (hazard_at(x0,y0) > threshold || hazard_at(x1,y1) > threshold || hazard_at(0.5 * (x0 + x1),0.5 * (y0 + y1)) > threshold)) { blocked++; continue; }
            int a = g.Node(x0,y0), b = g.Node(x1,y1);
            if(a == b) continue;
            double len = g.Dist(x0,y0,x1,y1);
            g.adj[(size_t)(a)].push_back({b,len / sg.ms,len,sg.fi});
            g.adj[(size_t)(b)].push_back({a,len / sg.ms,len,sg.fi});
        }
    }
    if(g.xy.empty()) { err = "The network has no lines"; return false; }
    return true;
}

// times from the sources (multi source Dijkstra); prev: the previous node on the fastest route, src: the source reached
inline void Dijkstra(const Graph & g, const std::vector<int> & sources, std::vector<double> & time, std::vector<int> & prev, std::vector<int> & src, double max_time = std::numeric_limits<double>::infinity())
{
    size_t n = g.xy.size();
    time.assign(n,std::numeric_limits<double>::infinity());
    prev.assign(n,-1);
    src.assign(n,-1);
    using Q = std::pair<double,int>;
    std::priority_queue<Q,std::vector<Q>,std::greater<Q>> q;
    for(size_t i = 0; i < sources.size(); i++)
    {
        int s = sources[i];
        if(s < 0) continue;
        time[(size_t)(s)] = 0;
        src[(size_t)(s)] = (int)(i);
        q.push({0,s});
    }
    while(!q.empty())
    {
        auto [t,u] = q.top();
        q.pop();
        if(t > time[(size_t)(u)] || t > max_time) continue;
        for(const Edge & e : g.adj[(size_t)(u)])
        {
            double nt = t + e.time;
            if(nt < time[(size_t)(e.to)])
            {
                time[(size_t)(e.to)] = nt;
                prev[(size_t)(e.to)] = u;
                src[(size_t)(e.to)] = src[(size_t)(u)];
                q.push({nt,e.to});
            }
        }
    }
}

inline std::vector<std::pair<double,double>> Points(ShapeFile * s)
{
    std::vector<std::pair<double,double>> p;
    for(int li = 0; li < s->GetLayerCount(); li++) for(int fi = 0; fi < s->GetLayer(li)->GetFeatureCount(); fi++)
    {
        Feature * f = s->GetLayer(li)->GetFeature(fi);
        double sx = 0, sy = 0;
        int n = 0;
        //(points, else the middle of the vertices of the shape: buildings)
        for(int si = 0; si < f->GetShapeCount(); si++)
        {
            LSMShape * sh = f->GetShape(si);
            if(sh->GetType() == LISEM_SHAPE_POINT) { sx += ((LSMPoint *)(sh))->GetX(); sy += ((LSMPoint *)(sh))->GetY(); n++; }
            else
            {
                BoundingBox b = sh->GetBoundingBox();
                sx += 0.5 * (b.GetMinX() + b.GetMaxX()); sy += 0.5 * (b.GetMinY() + b.GetMaxY()); n++;
            }
        }
        p.push_back(n > 0? std::make_pair(sx / n,sy / n) : std::make_pair(std::nan(""),std::nan("")));
    }
    return p;
}

// points in the coordinate system of the network
inline ShapeFile * Like(ShapeFile * s, ShapeFile * net, bool & warped)
{
    warped = false;
    if(s->GetProjection().IsValid() && !s->GetProjection().IsGeneric() && net->GetProjection().IsValid() && !s->GetProjection().IsEqualTo(net->GetProjection()))
    {
        warped = true;
        return VectorWarp(s,net->GetProjection());
    }
    return s;
}

inline LSMLine * Path(const Graph & g, const std::vector<int> & prev, int to)
{
    LSMLine * l = new LSMLine();
    for(int u = to; u >= 0; u = prev[(size_t)(u)]) l->AddVertex(g.xy[(size_t)(u)].first,g.xy[(size_t)(u)].second);
    return l;
}

// a hazard map in the coordinate system of the network (nullptr: none)
inline const cTMapf * HazardFor(ToolContext & ctx)
{
    return ctx.args.GetData<cTMapf>("hazard");
}

} // namespace fhnet

// (defined in fhnetwork.cpp: the tools are registered in one file, not compiled in every file that includes
// this one)
void FHRegisterNetworkTools();

#endif // FHNETWORK_H
