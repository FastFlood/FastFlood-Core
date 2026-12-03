#ifndef FHDEMCONDITION_H
#define FHDEMCONDITION_H

/*
 * Conditioning of elevation models for flow models:
 *  - BurnStreams: streams cut into the elevation along lines (your own lines, or the global river network of
 *    FastFlood made to fall monotonically): a depth, a width and the shape of the channel (flat bottom or V); the bed
 *    falls monotonically along each line in the direction of flow (bridges, roads and other obstacles in the bed are
 *    cut through)
 *  - RaiseBuildings: buildings raised in the elevation: footprints from a file (heights from an attribute such as
 *    height, building:levels or bh) or the global footprints of FastFlood, heights where they are not known from the
 *    gridded building heights (as the models use by default) or a fixed height
 */

#include <string>
#include <vector>
#include <cmath>
#include <algorithm>
#include <memory>
#include "../geospatial/map/map.h"
#include "../geospatial/shape/shapefile.h"
#include "../algorithms/rasteralgorithms/rasterize.h"
#include "../algorithms/rasteralgorithms/vectorwarp.h"
#include "../common/registry/toolregistry.h"
#include "fhterraintools.h"

namespace fhdem
{

// the lines of a shapefile as lists of points (x, y)
inline std::vector<std::vector<std::pair<double,double>>> Lines(ShapeFile * s)
{
    std::vector<std::vector<std::pair<double,double>>> out;
    auto add = [&out](LSMLine * l)
    {
        std::vector<std::pair<double,double>> p;
        int n = l->GetVertexCount();
        double * v = l->GetVertexData();
        for(int i = 0; i < n; i++) p.push_back({v[2 * i],v[2 * i + 1]});
        if(p.size() >= 2) out.push_back(p);
    };
    for(int li = 0; li < s->GetLayerCount(); li++)
    {
        ShapeLayer * lay = s->GetLayer(li);
        for(int fi = 0; fi < lay->GetFeatureCount(); fi++)
        {
            Feature * f = lay->GetFeature(fi);
            for(int si = 0; si < f->GetShapeCount(); si++)
            {
                LSMShape * sh = f->GetShape(si);
                if(sh->GetType() == LISEM_SHAPE_LINE) add((LSMLine *)(sh));
                else if(sh->GetType() == LISEM_SHAPE_MULTILINE)
                {
                    LSMMultiLine * ml = (LSMMultiLine *)(sh);
                    for(int k = 0; k < ml->GetLineCount(); k++) add(ml->GetLine(k));
                }
            }
        }
    }
    return out;
}

// cuts the lines into the elevation: depth (m) below the monotonic bed, width (m), shape: flat or v; direction: auto
// (the bed falls from the higher end), drawn (from the first point) or reverse
inline int Burn(cTMapf * dem, const std::vector<std::vector<std::pair<double,double>>> & lines, double depth, double width, const std::string & shape, const std::string & direction)
{
    double dx = std::fabs(dem->cellSizeX()), dy = std::fabs(dem->cellSizeY());
    double cs = std::min(dx,dy);
    double half = std::max(0.5 * width,0.5 * cs);
    int rad = (int)(std::ceil(half / cs));
    cTMapf * orig = dem->GetCopy();
    int burned = 0;
    auto sample_min = [&](double x, double y, double & z) -> bool
    {
        int c = (int)(std::floor((x - dem->west()) / dem->cellSizeX()));
        int r = (int)(std::floor((y - dem->north()) / dem->cellSizeY()));
        bool any = false;
        z = 1e30;
        for(int i = -rad; i <= rad; i++) for(int j = -rad; j <= rad; j++)
        {
            int rr = r + i, cc = c + j;
            if(rr < 0 || cc < 0 || rr >= dem->nrRows() || cc >= dem->nrCols()) continue;
            if(std::hypot(i * dy,j * dx) > half + 0.5 * cs) continue;
            float v = orig->data[rr][cc];
            if(pcr::isMV(v)) continue;
            z = std::min(z,(double)(v));
            any = true;
        }
        return any;
    };
    for(const auto & line : lines)
    {
        //points along the line every half cell
        std::vector<std::pair<double,double>> pts;
        for(size_t i = 0; i + 1 < line.size(); i++)
        {
            double len = std::hypot(line[i + 1].first - line[i].first,line[i + 1].second - line[i].second);
            int n = std::max(1,(int)(std::ceil(len / (0.5 * cs))));
            for(int k = 0; k < n; k++)
            {
                double t = (double)(k) / n;
                pts.push_back({line[i].first + t * (line[i + 1].first - line[i].first),line[i].second + t * (line[i + 1].second - line[i].second)});
            }
        }
        pts.push_back(line.back());
        std::vector<double> z(pts.size(),1e30);
        std::vector<char> ok(pts.size(),0);
        for(size_t i = 0; i < pts.size(); i++) ok[i] = sample_min(pts[i].first,pts[i].second,z[i]);
        //(the direction of flow)
        double z0 = 1e30, z1 = 1e30;
        for(size_t i = 0; i < pts.size(); i++) if(ok[i]) { z0 = z[i]; break; }
        for(size_t i = pts.size(); i-- > 0;) if(ok[i]) { z1 = z[i]; break; }
        bool rev = direction == "reverse" || (direction != "drawn" && z1 > z0);
        if(rev) { std::reverse(pts.begin(),pts.end()); std::reverse(z.begin(),z.end()); std::reverse(ok.begin(),ok.end()); }
        //the bed falls monotonically
        double run = 1e30;
        for(size_t i = 0; i < pts.size(); i++)
        {
            if(ok[i]) run = std::min(run,z[i]);
            z[i] = run;
        }
        //the channel stamped around every point
        for(size_t i = 0; i < pts.size(); i++)
        {
            if(z[i] >= 1e29) continue;
            int c = (int)(std::floor((pts[i].first - dem->west()) / dem->cellSizeX()));
            int r = (int)(std::floor((pts[i].second - dem->north()) / dem->cellSizeY()));
            for(int a = -rad; a <= rad; a++) for(int b = -rad; b <= rad; b++)
            {
                int rr = r + a, cc = c + b;
                if(rr < 0 || cc < 0 || rr >= dem->nrRows() || cc >= dem->nrCols()) continue;
                double d = std::hypot(a * dy,b * dx);
                if(d > half + 0.5 * cs) continue;
                double f = shape == "v"? std::max(0.0,1.0 - d / (half + 0.5 * cs)) : 1.0;
                double bed = z[i] - depth * f;
                float & v = dem->data[rr][cc];
                if(pcr::isMV(v)) continue;
                if(bed < v) { v = (float)(bed); burned++; }
            }
        }
    }
    delete orig;
    return burned;
}

} // namespace fhdem

// (defined in fhdemcondition.cpp: the tools are registered in one file, not compiled in every file that includes
// this one)
void FHRegisterDEMConditioningTools();

#endif // FHDEMCONDITION_H
