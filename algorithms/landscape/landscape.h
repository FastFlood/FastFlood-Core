#ifndef FHALG_LANDSCAPE_H
#define FHALG_LANDSCAPE_H

/*
 * Landscape indices of a map of classes (land cover), in the spirit of FRAGSTATS and r.li:
 *  - patches: the connected groups of cells of one class (eight neighbours), each with its area, perimeter (the
 *    length of the edges to other classes or no data) and shape index (perimeter / the perimeter of a square of the
 *    same area: 1 compact, larger more complex)
 *  - per class: the number of patches, their total and mean area, the share of the landscape, the largest patch
 *    index, the edge density and the mean shape index
 *  - for the whole map: the number of patches, the patch density, the edge density, richness, Shannon and Simpson
 *    diversity and Shannon evenness
 *  - moving windows (a radius in cells): richness, Shannon, Simpson, evenness, dominance (the share of the largest
 *    class), edge density (m/ha) and patch density (patches/100 ha) around every cell
 */

#include <vector>
#include <map>
#include <unordered_map>
#include <string>
#include <sstream>
#include <cmath>
#include <algorithm>
#include "../grid.h"

namespace fhalg
{

struct Patch
{
    int id = 0, cls = 0;
    long long cells = 0;
    double area = 0.0, perimeter = 0.0, shape = 0.0;     // m2, m, -
    int r0 = 0, c0 = 0;                                  // a cell of the patch
};

struct ClassStats
{
    int cls = 0;
    int patches = 0;
    double area = 0.0, mean_area = 0.0, share = 0.0, largest_index = 0.0, edge_density = 0.0, mean_shape = 0.0;
};

struct LandscapeStats
{
    std::vector<Patch> patches;
    std::vector<ClassStats> classes;
    double area = 0.0, patch_density = 0.0, edge_density = 0.0, shannon = 0.0, simpson = 0.0, evenness = 0.0;
    int richness = 0;
    std::vector<int> label;                              // the patch of every cell (-1: none)
};

// the class of a cell (the value rounded; no data: a very small number)
inline int ClassOf(float v) { return std::isfinite(v)? (int)(std::lround(v)) : -2147483647; }

inline LandscapeStats Landscape(const Grid & g)
{
    LandscapeStats L;
    int R = g.rows, C = g.cols;
    double ca = g.dx * g.dy;
    L.label.assign(g.size(),-1);
    std::vector<int> stack;
    for(int r = 0; r < R; r++) for(int c = 0; c < C; c++)
    {
        size_t k = (size_t)(r) * C + c;
        if(!std::isfinite(g.v[k]) || L.label[k] >= 0) continue;
        Patch p;
        p.id = (int)(L.patches.size());
        p.cls = ClassOf(g.v[k]);
        p.r0 = r; p.c0 = c;
        stack.assign(1,(int)(k));
        L.label[k] = p.id;
        while(!stack.empty())
        {
            int q = stack.back();
            stack.pop_back();
            int rr = q / C, cc = q % C;
            p.cells++;
            // the edges: the four sides to another class or no data
            static const int dr4[4] = {-1,1,0,0}, dc4[4] = {0,0,-1,1};
            for(int i = 0; i < 4; i++)
            {
                int a = rr + dr4[i], b = cc + dc4[i];
                if(!g.in(a,b) || ClassOf(g.at(a,b)) != p.cls) p.perimeter += (i < 2)? g.dx : g.dy;
            }
            for(int i = 0; i < 8; i++)
            {
                int a = rr + N8R[i], b = cc + N8C[i];
                if(!g.in(a,b)) continue;
                size_t j = (size_t)(a) * C + b;
                if(L.label[j] >= 0 || !std::isfinite(g.v[j]) || ClassOf(g.v[j]) != p.cls) continue;
                L.label[j] = p.id;
                stack.push_back((int)(j));
            }
        }
        p.area = p.cells * ca;
        p.shape = p.area > 0? p.perimeter / (4.0 * std::sqrt(p.area)) : 0.0;
        L.patches.push_back(p);
    }
    std::map<int,ClassStats> cs;
    double total = 0.0, edge = 0.0;
    std::map<int,double> largest, shape_sum;
    for(const Patch & p : L.patches)
    {
        ClassStats & s = cs[p.cls];
        s.cls = p.cls;
        s.patches++;
        s.area += p.area;
        total += p.area;
        largest[p.cls] = std::max(largest[p.cls],p.area);
        shape_sum[p.cls] += p.shape;
        s.edge_density += p.perimeter;
        edge += p.perimeter;
    }
    double ha = total / 10000.0;
    for(auto & kv : cs)
    {
        ClassStats & s = kv.second;
        s.mean_area = s.area / s.patches;
        s.share = total > 0? s.area / total : 0.0;
        s.largest_index = total > 0? 100.0 * largest[kv.first] / total : 0.0;
        s.edge_density = ha > 0? s.edge_density / ha : 0.0;
        s.mean_shape = shape_sum[kv.first] / s.patches;
        L.classes.push_back(s);
        if(s.share > 0) { L.shannon -= s.share * std::log(s.share); L.simpson += s.share * s.share; }
    }
    L.area = total;
    L.richness = (int)(L.classes.size());
    L.simpson = 1.0 - L.simpson;
    L.evenness = L.richness > 1? L.shannon / std::log((double)(L.richness)) : 0.0;
    L.patch_density = ha > 0? 100.0 * L.patches.size() / ha : 0.0;
    // edges between two patches are counted by both: halved, the outer border once
    L.edge_density = ha > 0? 0.5 * edge / ha : 0.0;
    return L;
}

inline std::string LandscapeReport(const LandscapeStats & L)
{
    std::ostringstream o;
    o.precision(4);
    o << "landscape: " << L.area / 10000.0 << " ha, " << L.patches.size() << " patches, " << L.richness << " classes\n";
    o << "patch density " << L.patch_density << " per 100 ha, edge density " << L.edge_density << " m/ha\n";
    o << "Shannon diversity " << L.shannon << ", evenness " << L.evenness << ", Simpson diversity " << L.simpson << "\n";
    o << "class, patches, area (ha), share (%), mean patch (ha), largest patch index (%), edge density (m/ha), mean shape index\n";
    for(const ClassStats & s : L.classes)
        o << s.cls << ", " << s.patches << ", " << s.area / 10000.0 << ", " << 100.0 * s.share << ", " << s.mean_area / 10000.0 << ", " << s.largest_index << ", " << s.edge_density << ", " << s.mean_shape << "\n";
    return o.str();
}

// moving windows: metric richness, shannon, simpson, evenness, dominance, edge_density, patch_density
inline Grid LandscapeWindow(const Grid & g, const std::vector<int> & label, int radius, const std::string & metric)
{
    Grid out = g.like();
    int R = g.rows, C = g.cols;
    radius = std::max(1,radius);
    #pragma omp parallel for schedule(monotonic:dynamic,4)
    for(int r = 0; r < R; r++)
    {
        std::unordered_map<int,int> count, patches;
        for(int c = 0; c < C; c++)
        {
            if(!g.ok(r,c)) continue;
            count.clear(); patches.clear();
            int n = 0;
            double edges = 0.0;
            for(int i = std::max(0,r - radius); i <= std::min(R - 1,r + radius); i++)
                for(int j = std::max(0,c - radius); j <= std::min(C - 1,c + radius); j++)
                {
                    if(!g.ok(i,j)) continue;
                    int k = ClassOf(g.at(i,j));
                    count[k]++;
                    n++;
                    if(metric == "patch_density") patches[label[(size_t)(i) * C + j]]++;
                    if(metric == "edge_density")
                    {
                        if(j + 1 <= std::min(C - 1,c + radius) && g.ok(i,j + 1) && ClassOf(g.at(i,j + 1)) != k) edges += g.dy;
                        if(i + 1 <= std::min(R - 1,r + radius) && g.ok(i + 1,j) && ClassOf(g.at(i + 1,j)) != k) edges += g.dx;
                    }
                }
            if(n == 0) continue;
            double ha = n * g.dx * g.dy / 10000.0, v = 0.0;
            if(metric == "richness") v = (double)(count.size());
            else if(metric == "patch_density") v = 100.0 * patches.size() / ha;
            else if(metric == "edge_density") v = edges / ha;
            else
            {
                double sh = 0, si = 0, mx = 0;
                for(auto & kv : count) { double p = (double)(kv.second) / n; sh -= p * std::log(p); si += p * p; mx = std::max(mx,p); }
                if(metric == "shannon") v = sh;
                else if(metric == "simpson") v = 1.0 - si;
                else if(metric == "evenness") v = count.size() > 1? sh / std::log((double)(count.size())) : 0.0;
                else v = mx;     // dominance
            }
            out.at(r,c) = (float)(v);
        }
    }
    return out;
}

}

#endif
