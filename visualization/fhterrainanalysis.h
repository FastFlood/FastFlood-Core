#ifndef FHTERRAINANALYSIS_H
#define FHTERRAINANALYSIS_H

/*
 * Terrain analysis of an elevation model (category Terrain/Derivatives and Terrain/Objects), as in the usual terrain
 * processing tools:
 *  - slope and aspect with a choice of kernel: Horn (3 x 3 Sobel, as GDAL and ArcGIS), Zevenbergen-Thorne, or a
 *    convolution at a larger scale (the terrain smoothed with a Gaussian of a radius first)
 *  - curvature: total, profile (along the slope), planform (across it), tangential and mean (Zevenbergen-Thorne, in 1/m;
 *    ArcGIS shows them times 100)
 *  - terrain ruggedness index (Riley), roughness (range or standard deviation in a window), topographic position index
 *  - hillshade (one direction or multidirectional)
 *  - topographic wetness index (ln of the specific upstream area over the tangent of the slope)
 *  - object mask: objects (buildings, vegetation) standing out of the terrain, from a surface model and a terrain model,
 *    or from the surface model alone (the terrain estimated with a morphological opening)
 *  - Gaussian smoothing of the terrain
 * Grids in longitude and latitude are measured in meters (a local scale). Missing values stay missing; a missing neighbour
 * counts as the value of the cell itself.
 */

#include <string>
#include <vector>
#include <cmath>
#include <deque>
#include <algorithm>
#include "../geospatial/map/map.h"
#include "../common/registry/toolregistry.h"
#include "../algorithms/rasteralgorithms/hydrology.h"
#include "fhrivertools.h"

namespace fhterrain
{

const double PI = 3.14159265358979323846;

// the cell size in meters (x, y)
inline void CellMeters(GeoMapf * m, double & dx, double & dy)
{
    double kx, ky;
    fhrivers::MetersPerUnit(m,kx,ky);
    dx = std::fabs(m->cellSizeX()) * kx;
    dy = std::fabs(m->cellSizeY()) * ky;
}

// the 3 x 3 window around a cell (z[0..8], row by row from the north-west), missing neighbours as the cell itself
inline bool Window(GeoMapf * m, int r, int c, double z[9])
{
    float z5 = m->data[r][c];
    if(pcr::isMV(z5) || !std::isfinite(z5)) return false;
    int k = 0;
    for(int dr = -1; dr <= 1; dr++)
    {
        for(int dc = -1; dc <= 1; dc++)
        {
            int rr = std::clamp(r + dr,0,m->nrRows() - 1), cc = std::clamp(c + dc,0,m->nrCols() - 1);
            float v = m->data[rr][cc];
            z[k++] = (pcr::isMV(v) || !std::isfinite(v))? z5 : v;
        }
    }
    return true;
}

// a Gaussian smoothed copy (sigma in cells; 0: a copy), missing values left out of the averages
inline GeoMapf * Smooth(GeoMapf * m, double sigma)
{
    GeoMapf * out = m->GetCopy();
    if(sigma <= 0.0) return out;
    int R = std::max(1,(int)(std::ceil(3.0 * sigma)));
    std::vector<double> w((size_t)(2 * R + 1));
    for(int i = -R; i <= R; i++) w[(size_t)(i + R)] = std::exp(-0.5 * i * i/(sigma * sigma));
    int rows = m->nrRows(), cols = m->nrCols();
    std::vector<double> tmp((size_t)(rows) * cols,0.0), tw((size_t)(rows) * cols,0.0);
    //(along the rows, then along the columns)
    for(int r = 0; r < rows; r++)
    {
        for(int c = 0; c < cols; c++)
        {
            double s = 0.0, ws = 0.0;
            for(int k = -R; k <= R; k++)
            {
                int cc = c + k;
                if(cc < 0 || cc >= cols) continue;
                float v = m->data[r][cc];
                if(pcr::isMV(v) || !std::isfinite(v)) continue;
                s += w[(size_t)(k + R)] * v;
                ws += w[(size_t)(k + R)];
            }
            tmp[(size_t)(r) * cols + c] = s;
            tw[(size_t)(r) * cols + c] = ws;
        }
    }
    for(int r = 0; r < rows; r++)
    {
        for(int c = 0; c < cols; c++)
        {
            if(pcr::isMV(m->data[r][c])) continue;
            double s = 0.0, ws = 0.0;
            for(int k = -R; k <= R; k++)
            {
                int rr = r + k;
                if(rr < 0 || rr >= rows) continue;
                size_t i = (size_t)(rr) * cols + c;
                if(tw[i] <= 0.0) continue;
                s += w[(size_t)(k + R)] * tmp[i];
                ws += w[(size_t)(k + R)] * tw[i];
            }
            if(ws > 0.0) out->data[r][c] = (float)(s/ws);
        }
    }
    return out;
}

// the first derivatives (east, north) and second derivatives of a cell (Zevenbergen-Thorne), or with Horn for the
// first derivatives
struct Derivs { double p, q, D, E, F; };
inline Derivs Derivatives(const double z[9], double dx, double dy, bool horn)
{
    Derivs d;
    if(horn)
    {
        d.p = ((z[2] + 2 * z[5] + z[8]) - (z[0] + 2 * z[3] + z[6]))/(8.0 * dx);
        d.q = ((z[0] + 2 * z[1] + z[2]) - (z[6] + 2 * z[7] + z[8]))/(8.0 * dy);
    }else
    {
        d.p = (z[5] - z[3])/(2.0 * dx);
        d.q = (z[1] - z[7])/(2.0 * dy);
    }
    d.D = ((z[3] + z[5])/2.0 - z[4])/(dx * dx);
    d.E = ((z[1] + z[7])/2.0 - z[4])/(dy * dy);
    d.F = (-z[0] + z[2] + z[6] - z[8])/(4.0 * dx * dy);
    return d;
}

// a map of a function of the derivatives of every cell, of the terrain smoothed with a Gaussian of sigma cells
template<typename Fn>
inline GeoMapf * DerivMap(GeoMapf * dem, double sigma, bool horn, Fn fn)
{
    GeoMapf * src = Smooth(dem,sigma);
    double dx, dy;
    CellMeters(dem,dx,dy);
    GeoMapf * out = dem->GetCopy();
    for(int r = 0; r < dem->nrRows(); r++)
    {
        for(int c = 0; c < dem->nrCols(); c++)
        {
            double z[9];
            if(pcr::isMV(dem->data[r][c]) || !Window(src,r,c,z))
            {
                pcr::setMV(out->data[r][c]);
                continue;
            }
            double v = fn(Derivatives(z,dx,dy,horn));
            if(std::isfinite(v)) out->data[r][c] = (float)(v);
            else pcr::setMV(out->data[r][c]);
        }
    }
    delete src;
    return out;
}

// a statistic of the window of radius n cells around every cell (missing cells left out)
template<typename Fn>
inline GeoMapf * WindowMap(GeoMapf * dem, int n, Fn fn)
{
    GeoMapf * out = dem->GetCopy();
    std::vector<double> vals;
    for(int r = 0; r < dem->nrRows(); r++)
    {
        for(int c = 0; c < dem->nrCols(); c++)
        {
            float z0 = dem->data[r][c];
            if(pcr::isMV(z0) || !std::isfinite(z0)) continue;
            vals.clear();
            for(int rr = std::max(0,r - n); rr <= std::min(dem->nrRows() - 1,r + n); rr++)
            {
                for(int cc = std::max(0,c - n); cc <= std::min(dem->nrCols() - 1,c + n); cc++)
                {
                    float v = dem->data[rr][cc];
                    if(!pcr::isMV(v) && std::isfinite(v)) vals.push_back(v);
                }
            }
            out->data[r][c] = (float)(fn(z0,vals));
        }
    }
    return out;
}

// the minimum (or maximum) over a square window of radius n cells, separable and with a running deque (fast for large
// windows)
inline GeoMapf * MinMaxFilter(GeoMapf * m, int n, bool is_max)
{
    int rows = m->nrRows(), cols = m->nrCols();
    const float big = is_max? -1e30f : 1e30f;
    auto better = [is_max](float a, float b){ return is_max? a >= b : a <= b; };
    std::vector<float> tmp((size_t)(rows) * cols);
    auto pass = [&](int len, std::function<float(int)> get, std::function<void(int,float)> set)
    {
        std::deque<int> dq;
        for(int i = 0; i < len + n; i++)
        {
            if(i < len)
            {
                float v = get(i);
                while(!dq.empty() && better(v,get(dq.back()))) dq.pop_back();
                dq.push_back(i);
            }
            int o = i - n;
            if(o >= 0)
            {
                while(!dq.empty() && dq.front() < o - n) dq.pop_front();
                set(o,dq.empty()? big : get(dq.front()));
            }
        }
    };
    for(int r = 0; r < rows; r++)
    {
        pass(cols,[&](int c){ float v = m->data[r][c]; return (pcr::isMV(v) || !std::isfinite(v))? big : v; },
             [&](int c, float v){ tmp[(size_t)(r) * cols + c] = v; });
    }
    GeoMapf * out = m->GetCopy();
    for(int c = 0; c < cols; c++)
    {
        pass(rows,[&](int r){ return tmp[(size_t)(r) * cols + c]; },
             [&](int r, float v){ if(!pcr::isMV(out->data[r][c])) out->data[r][c] = v; });
    }
    return out;
}

inline GeoMapf * NeedMap(ToolContext & ctx, const char * name, const char * what)
{
    GeoMapf * m = ctx.args.GetData<GeoMapf>(name);
    if(m == nullptr) ctx.error = std::string("No ") + what + " (" + name + ")";
    return m;
}

inline void AddTool(const char * id, const char * name, const char * cat, const char * desc, std::vector<std::string> kw, std::vector<ToolParam> params,
                    std::vector<ToolOutputInfo> outs, std::function<bool(ToolContext &)> run)
{
    if(GetToolRegistry().Find(id) != nullptr) return;
    ToolInfo t;
    t.id = id;
    t.name = name;
    t.category = cat;
    t.description = desc;
    t.keywords = kw;
    t.origin = "C++";
    t.params = params;
    t.outputs = outs;
    t.run = [run](ToolContext & ctx) -> bool
    {
        try
        {
            return run(ctx);
        }catch(const std::exception & e)
        {
            ctx.error = e.what();
        }catch(...)
        {
            ctx.error = "The terrain analysis failed";
        }
        return false;
    };
    GetToolRegistry().Register(t);
}

inline ToolParam Method()
{
    ToolParam p = ParamChoice("method","Horn: the 3 x 3 Sobel kernel (as GDAL and ArcGIS); Zevenbergen-Thorne: the neighbours in the four directions only; convolution: Horn on the terrain smoothed with a Gaussian of the radius (the slope at a larger scale, less noise of a detailed elevation model)",{"horn","zevenbergen-thorne","convolution"},"horn");
    p.label = "Kernel";
    return p;
}
inline ToolParam Radius(double def = 2.0)
{
    ToolParam p = ParamNumber("radius","The radius of the Gaussian (cells) for the convolution, or the window (cells) of a statistic",def,0.0,500.0,"cells");
    return p;
}

} // namespace fhterrain

// (defined in fhterrainanalysis.cpp: the tools are registered in one file, not compiled in every file that includes
// this one)
void FHRegisterTerrainAnalysisTools();

#endif // FHTERRAINANALYSIS_H
