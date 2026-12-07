#ifndef FHINTERPOLATION_H
#define FHINTERPOLATION_H

/*
 * Interpolation and filling of missing values, as tools (Data/Interpolation):
 *  - Interpolate: values at points, along lines (sampled every half cell) or at the cells of a grid that have a value
 *    (all other cells missing value!), onto a grid (the grid of a reference map, or of the input grid): inverse distance
 *    (with a search radius and a number of points, quick), nearest, linear (on a triangulation of the points) or a
 *    moving average (GDAL grid, GDALGridCreate)
 *  - Fill missing values (GDAL fill nodata): from the edges inward, with a search distance and smoothing
 *  - Fill missing values with a constant
 */

#include <string>
#include <vector>
#include <cmath>
#include <algorithm>
#include <cstdlib>
#include "gdal_priv.h"
#include "gdal_alg.h"
#include "gdalgrid.h"
#include "cpl_conv.h"
#include "../common/registry/toolregistry.h"
#include "fhsurfacetools.h"
#include "../geospatial/map/map.h"
#include "../geospatial/shape/shapefile.h"
#include "../geospatial/geocoordtransform.h"

namespace fhinterp
{

// the points (x, y in the coordinates of the map, value) of shapes: the vertices of points, and of lines and polygon
// edges every half cell; value: a number attribute
inline bool PointsOfShapes(ShapeFile * sf, GeoMapf * ref, const std::string & attribute, std::vector<double> & x, std::vector<double> & y, std::vector<double> & z, std::string & err)
{
    std::shared_ptr<GeoCoordTransformer> tr;
    GeoProjection from = sf->GetProjection(), to = GeoProjection::FromString(ref->projectionstring());
    if(from.IsValid() && !from.IsGeneric() && to.IsValid() && !to.IsGeneric() && !from.IsEqualTo(to))
    {
        tr = GeoCoordTransformer::GetCoordTransformerSP(from,to);
    }
    double step = 0.5 * std::min(std::fabs(ref->cellSizeX()),std::fabs(ref->cellSizeY()));
    bool found = false;
    for(int li = 0; li < sf->GetLayerCount(); li++)
    {
        ShapeLayer * l = sf->GetLayer(li);
        if(l == nullptr) continue;
        int a = l->GetAttributeIndex(attribute);
        if(a < 0) continue;
        found = true;
        for(int fi = 0; fi < l->GetFeatureCount(); fi++)
        {
            Feature * f = l->GetFeature(fi);
            if(f == nullptr) continue;
            std::string sv = l->GetAttributeValue(a,fi);
            char * e = nullptr;
            double v = std::strtod(sv.c_str(),&e);
            if(e == sv.c_str() || !std::isfinite(v)) continue;
            for(int si = 0; si < f->GetShapeCount(); si++)
            {
                LSMShape * s = f->GetShape(si);
                if(s == nullptr) continue;
                int n = s->GetVertexCount();
                bool connect = s->GetType() == FH_SHAPE_LINE || s->GetType() == FH_SHAPE_MULTILINE || s->GetType() == FH_SHAPE_POLYGON || s->GetType() == FH_SHAPE_MULTIPOLYGON;
                LSMVector2 prev;
                for(int k = 0; k < n; k++)
                {
                    LSMVector2 p = s->GetVertex(k);
                    if(tr) p = tr->Transform(p);
                    if(connect && k > 0)
                    {
                        double len = std::hypot(p.x - prev.x,p.y - prev.y);
                        int ns = (int)(std::floor(len/step));
                        //(a jump between parts of a multi shape is not sampled: longer than 50 cells)
                        if(ns > 0 && ns < 100)
                        {
                            for(int q = 1; q < ns; q++)
                            {
                                x.push_back(prev.x + (p.x - prev.x) * q/ns);
                                y.push_back(prev.y + (p.y - prev.y) * q/ns);
                                z.push_back(v);
                            }
                        }
                    }
                    x.push_back(p.x);
                    y.push_back(p.y);
                    z.push_back(v);
                    prev = p;
                }
            }
        }
    }
    if(!found)
    {
        err = "The shapes have no attribute " + attribute;
        return false;
    }
    if(z.empty())
    {
        err = "The attribute " + attribute + " has no numbers";
        return false;
    }
    return true;
}

// the points of a grid: the cells that have a value (the centers)
inline void PointsOfGrid(GeoMapf * g, std::vector<double> & x, std::vector<double> & y, std::vector<double> & z)
{
    for(int r = 0; r < g->nrRows(); r++)
    {
        for(int c = 0; c < g->nrCols(); c++)
        {
            float v = g->data[r][c];
            if(pcr::isMV(v) || !std::isfinite(v)) continue;
            x.push_back(g->west() + (c + 0.5) * g->cellSizeX());
            y.push_back(g->north() + (r + 0.5) * g->cellSizeY());
            z.push_back(v);
        }
    }
}

// the points interpolated onto the grid of ref (a new map; nullptr and err when it failed); algo: a GDAL grid
// algorithm string (invdistnn:power=2:radius=..., nearest, linear, average)
inline GeoMapf * GridPoints(GeoMapf * ref, const std::vector<double> & x, const std::vector<double> & y, const std::vector<double> & z, const std::string & algo, std::string & err)
{
    //linear needs the Delaunay triangulation of GDAL, which needs QHull: without it the triangles of our own Delaunay
    //(the same surface: linear over the triangles, cells outside them missing)
    if(algo.rfind("linear",0) == 0 && !GDALHasTriangulation())
    {
        if(z.size() < 3)
        {
            err = "Linear interpolation needs at least 3 points";
            return nullptr;
        }
        std::vector<fhsurf::Pt> p;
        std::vector<fhgis::XY> xy;
        for(size_t i = 0; i < z.size(); i++)
        {
            p.push_back({x[i],y[i],z[i],(int)(i)});
            xy.push_back({x[i],y[i]});
        }
        return fhsurf::TinToMap(p,fhsurf::Delaunay(xy),ref);
    }
    GDALGridAlgorithm alg;
    void * opts = nullptr;
    //(newer GDAL renamed ParseAlgorithmAndOptions to GDALGridParseAlgorithmAndOptions and keeps the old name as a
    //macro; older GDAL has only the old function)
#if defined(ParseAlgorithmAndOptions) || GDAL_VERSION_NUM >= GDAL_COMPUTE_VERSION(3,7,0)
    if(GDALGridParseAlgorithmAndOptions(algo.c_str(),&alg,&opts) != CE_None || opts == nullptr)
#else
    if(ParseAlgorithmAndOptions(algo.c_str(),&alg,&opts) != CE_None || opts == nullptr)
#endif
    {
        err = "The interpolation method is not known (" + algo + ")";
        return nullptr;
    }
    int rows = ref->nrRows(), cols = ref->nrCols();
    double west = ref->west(), east = ref->west() + cols * ref->cellSizeX();
    double north = ref->north(), south = ref->north() + rows * ref->cellSizeY();
    std::vector<float> out((size_t)(rows) * cols,0.0f);
    //(GDAL grids from the lowest y: the first row of its output is the south)
    CPLErr e = GDALGridCreate(alg,opts,(GUInt32)(z.size()),x.data(),y.data(),z.data(),std::min(west,east),std::max(west,east),std::min(north,south),std::max(north,south),
                              (GUInt32)(cols),(GUInt32)(rows),GDT_Float32,out.data(),nullptr,nullptr);
    CPLFree(opts);
    if(e != CE_None)
    {
        err = "The interpolation failed (" + std::string(CPLGetLastErrorMsg()) + ")";
        return nullptr;
    }
    GeoMapf * m = ref->GetCopy0();
    bool flip_y = south < north;
    bool flip_x = east < west;
    for(int r = 0; r < rows; r++)
    {
        int rr = flip_y? rows - 1 - r : r;
        for(int c = 0; c < cols; c++)
        {
            int cc = flip_x? cols - 1 - c : c;
            float v = out[(size_t)(rr) * cols + cc];
            if(!std::isfinite(v) || v == -1e30f) pcr::setMV(m->data[r][c]);
            else m->data[r][c] = v;
        }
    }
    return m;
}

// the missing values of a map filled from their edges inward (GDAL fill nodata): max_dist (cells) the farthest a value
// is searched, smooth: smoothing passes over the filled cells
inline GeoMapf * FillNodata(GeoMapf * in, double max_dist, int smooth, std::string & err)
{
    int rows = in->nrRows(), cols = in->nrCols();
    GDALDriver * drv = GetGDALDriverManager()->GetDriverByName("MEM");
    if(drv == nullptr)
    {
        err = "The GDAL memory driver is not there";
        return nullptr;
    }
    GDALDataset * ds = drv->Create("",cols,rows,1,GDT_Float32,nullptr);
    if(ds == nullptr)
    {
        err = "Could not make a dataset in memory";
        return nullptr;
    }
    const float nod = -3.4e38f;
    std::vector<float> buf((size_t)(rows) * cols);
    for(int r = 0; r < rows; r++)
    {
        for(int c = 0; c < cols; c++)
        {
            float v = in->data[r][c];
            buf[(size_t)(r) * cols + c] = (pcr::isMV(v) || !std::isfinite(v))? nod : v;
        }
    }
    GDALRasterBand * b = ds->GetRasterBand(1);
    b->SetNoDataValue(nod);
    CPLErr e = b->RasterIO(GF_Write,0,0,cols,rows,buf.data(),cols,rows,GDT_Float32,0,0);
    if(e == CE_None)
    {
        e = GDALFillNodata(b,nullptr,std::max(1.0,max_dist),0,std::max(0,smooth),nullptr,nullptr,nullptr);
    }
    if(e == CE_None)
    {
        e = b->RasterIO(GF_Read,0,0,cols,rows,buf.data(),cols,rows,GDT_Float32,0,0);
    }
    GDALClose(ds);
    if(e != CE_None)
    {
        err = "Filling the missing values failed (" + std::string(CPLGetLastErrorMsg()) + ")";
        return nullptr;
    }
    GeoMapf * m = in->GetCopy();
    for(int r = 0; r < rows; r++)
    {
        for(int c = 0; c < cols; c++)
        {
            float v = buf[(size_t)(r) * cols + c];
            if(v == nod || !std::isfinite(v)) pcr::setMV(m->data[r][c]);
            else m->data[r][c] = v;
        }
    }
    return m;
}

} // namespace fhinterp

// (defined in fhinterpolation.cpp: the tools are registered in one file, not compiled in every file that includes
// this one)
void FHRegisterInterpolationTools();

#endif // FHINTERPOLATION_H
