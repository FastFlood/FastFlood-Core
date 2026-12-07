#ifndef FHGISTOOLS_H
#define FHGISTOOLS_H

/*
 * The GIS tools of the application (Tools tab, and script functions of the same name; RunTool):
 *  Vector/Geoprocessing: Buffer, Simplify, Centroids, ConvexHull, Dissolve, Clip, Erase, Intersection, Merge,
 *                        Reproject
 *  Vector/Selection:     SelectByAttribute (SQL WHERE), SelectByLocation (intersects, within, contains, disjoint)
 *  Vector/Attributes:    FieldCalculator (SQLite SQL), GeometryAttributes, SpatialJoin, NearestDistance,
 *                        RasterValuesToShapes (a value of a map at the middle of every shape, or a statistic of its cells)
 *  Raster/Conversion:    Contours, Polygonize, RasterToPoints, Heatmap
 *  Raster/Analysis:      Sieve, Proximity, Viewshed, Reclassify, Mosaic, ClipToPolygons
 * The geometry operations are those of GDAL/OGR (GEOS); the shapes are converted per feature (ToGDALShape,
 * FromGDALShape). The attributes of the input stay with every output shape.
 */

#include <string>
#include <vector>
#include <map>
#include <set>
#include <cmath>
#include <memory>
#include <sstream>
#include <algorithm>
#include "ogrsf_frmts.h"
#include "ogr_api.h"
#include "ogr_geometry.h"
#include "gdal_priv.h"
#include "gdal_alg.h"
#include "cpl_string.h"
#include <cfloat>
#include "fhgisutil.h"
#include "fhvisibility.h"
#include "fhdistance.h"
#include "fhstatstools.h"
#include "../geospatial/shape/shapefile.h"
#include "../geospatial/shape/feature.h"
#include "../algorithms/rasteralgorithms/vectorwarp.h"
#include "../algorithms/rasteralgorithms/rasterize.h"
#include "../algorithms/rasteralgorithms/rastercontour.h"
#include "../algorithms/rasteralgorithms/vectorize.h"
#include "../common/registry/toolregistry.h"

namespace fhgistools
{

using fhgis::XY;

// --- geometries of features ----------------------------------------------------------------------------------------

using Geom = std::unique_ptr<OGRGeometry>;

// the shapes of a feature as one OGR geometry (a collection for several shapes); nullptr: no shapes
inline Geom GeomOf(Feature * f)
{
    std::vector<OGRGeometry *> parts;
    for(int i = 0; i < f->GetShapeCount(); i++)
    {
        LSMShape * s = f->GetShape(i);
        if(s == nullptr) continue;
        OGRGeometry * g = ToGDALShape(s);
        if(g) parts.push_back(g);
    }
    if(parts.empty()) return nullptr;
    if(parts.size() == 1) return Geom(parts[0]);
    //(polygons together as a multipolygon, lines as a multiline, else a collection)
    OGRwkbGeometryType t = wkbFlatten(parts[0]->getGeometryType());
    bool same = true;
    for(auto * p : parts) same = same && wkbFlatten(p->getGeometryType()) == t;
    OGRGeometryCollection * c = nullptr;
    if(same && (t == wkbPolygon || t == wkbMultiPolygon)) c = new OGRMultiPolygon();
    else if(same && (t == wkbLineString || t == wkbMultiLineString)) c = new OGRMultiLineString();
    else if(same && (t == wkbPoint || t == wkbMultiPoint)) c = new OGRMultiPoint();
    else c = new OGRGeometryCollection();
    for(auto * p : parts)
    {
        OGRwkbGeometryType pt = wkbFlatten(p->getGeometryType());
        if(OGR_GT_IsSubClassOf(pt,wkbGeometryCollection))
        {
            OGRGeometryCollection * pc = p->toGeometryCollection();
            for(int k = 0; k < pc->getNumGeometries(); k++) c->addGeometry(pc->getGeometryRef(k));
            delete p;
        }
        else c->addGeometryDirectly(p);
    }
    return Geom(c);
}

// the parts of a geometry that the shapes can hold (collections taken apart)
inline void Parts(const OGRGeometry * g, std::vector<const OGRGeometry *> & out)
{
    if(g == nullptr || g->IsEmpty()) return;
    OGRwkbGeometryType t = wkbFlatten(g->getGeometryType());
    if(t == wkbGeometryCollection)
    {
        const OGRGeometryCollection * c = g->toGeometryCollection();
        for(int i = 0; i < c->getNumGeometries(); i++) Parts(c->getGeometryRef(i),out);
        return;
    }
    out.push_back(g);
}

// adds a geometry as a new feature (-1: empty)
inline int AddGeom(ShapeLayer * l, const OGRGeometry * g)
{
    std::vector<const OGRGeometry *> p;
    Parts(g,p);
    Feature * f = new Feature();
    for(const OGRGeometry * q : p)
    {
        LSMShape * s = FromGDALShape(const_cast<OGRGeometry *>(q));
        if(s) f->AddShape(s);
    }
    if(f->GetShapeCount() == 0) { delete f; return -1; }
    return l->AddFeature(f);
}

// a shape set in the coordinates of another (warped: the caller frees it)
inline ShapeFile * Like(ShapeFile * s, ShapeFile * ref, bool & warped)
{
    return fhgis::LikeShapes(s,ref,warped);
}

// all features of all layers: (layer, feature)
inline std::vector<std::pair<ShapeLayer *,int>> Features(ShapeFile * s)
{
    std::vector<std::pair<ShapeLayer *,int>> v;
    for(int li = 0; li < s->GetLayerCount(); li++) for(int fi = 0; fi < s->GetLayer(li)->GetFeatureCount(); fi++) v.push_back({s->GetLayer(li),fi});
    return v;
}

// names the layers of a result after its output
inline void Named(ShapeFile * o, const std::string & name)
{
    for(int li = 0; li < o->GetLayerCount(); li++) o->GetLayer(li)->SetName(name);
}

// a new shape set like another with the attributes of all its layers
inline ShapeFile * NewLike(ShapeFile * s, ShapeLayer *& l)
{
    ShapeFile * o = fhgis::NewLayerLike(s,{},l);
    for(int li = 0; li < s->GetLayerCount(); li++) fhgis::AddAttributesOf(s->GetLayer(li),l);
    if(s->GetLayerCount() > 0) l->SetName(s->GetLayer(0)->GetName());
    return o;
}

// the union of all geometries of a shape set (nullptr: none)
inline Geom UnionOf(ShapeFile * s)
{
    OGRGeometryCollection * c = new OGRGeometryCollection();
    for(auto & lf : Features(s))
    {
        Geom g = GeomOf(lf.first->GetFeature(lf.second));
        if(g) c->addGeometryDirectly(g.release());
    }
    if(c->getNumGeometries() == 0) { delete c; return nullptr; }
    OGRGeometry * u = c->UnionCascaded();
    if(u == nullptr)
    {
        //(not only polygons: union one by one)
        OGRGeometry * acc = c->getGeometryRef(0)->clone();
        for(int i = 1; i < c->getNumGeometries(); i++) { OGRGeometry * n = acc->Union(c->getGeometryRef(i)); delete acc; acc = n; if(acc == nullptr) break; }
        u = acc;
    }
    delete c;
    return Geom(u);
}

// the geometries of a shape set (with their envelopes)
struct Indexed { std::vector<Geom> g; std::vector<OGREnvelope> e; std::vector<std::pair<ShapeLayer *,int>> f; };
inline Indexed Index(ShapeFile * s)
{
    Indexed ix;
    for(auto & lf : Features(s))
    {
        Geom g = GeomOf(lf.first->GetFeature(lf.second));
        if(!g) continue;
        OGREnvelope e;
        g->getEnvelope(&e);
        ix.e.push_back(e);
        ix.g.push_back(std::move(g));
        ix.f.push_back(lf);
    }
    return ix;
}

inline std::string Trim(const std::string & s)
{
    size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
    return a == std::string::npos? std::string() : s.substr(a,b - a + 1);
}

// --- SQL over a layer (OGR) ----------------------------------------------------------------------------------------

// a shape set as a layer of a dataset in memory (the caller closes the dataset)
inline GDALDataset * MemoryOf(ShapeFile * s)
{
    GDALDriver * d = GetGDALDriverManager()->GetDriverByName("Memory");
    if(d == nullptr) d = GetGDALDriverManager()->GetDriverByName("MEM");
    if(d == nullptr) return nullptr;
    GDALDataset * ds = d->Create("fhgis",0,0,0,GDT_Unknown,nullptr);
    if(ds == nullptr) return nullptr;
    ToGDALDataset(ds,s);
    return ds;
}

// --- rasters -------------------------------------------------------------------------------------------------------

inline bool InList(const std::vector<double> & v, double x)
{
    for(double a : v) if(std::fabs(a - x) < 1e-9 * std::max(1.0,std::fabs(a))) return true;
    return false;
}

// areas of connected cells of one value smaller than min cells get the value of the neighbouring area with the
// most cells (repeated until no small areas with neighbours are left)
inline GeoMapf * Sieve(const GeoMapf * m, int min_cells, bool eight)
{
    int R = m->nrRows(), C = m->nrCols();
    GeoMapf * o = m->GetCopy();
    for(int pass = 0; pass < 50; pass++)
    {
        std::vector<int> lab((size_t)(R) * C,-1);
        std::vector<int> size;
        std::vector<float> val;
        static const int D8[8][2] = {{-1,0},{1,0},{0,-1},{0,1},{-1,-1},{-1,1},{1,-1},{1,1}};
        int nd = eight? 8 : 4;
        for(int r = 0; r < R; r++) for(int c = 0; c < C; c++)
        {
            size_t i = (size_t)(r) * C + c;
            float v = o->data[r][c];
            if(lab[i] >= 0 || fhgis::IsMV(v)) continue;
            int id = (int)(size.size());
            size.push_back(0);
            val.push_back(v);
            std::vector<int> st = {(int)(i)};
            lab[i] = id;
            while(!st.empty())
            {
                int k = st.back(); st.pop_back();
                size[(size_t)(id)]++;
                int rr = k / C, cc = k % C;
                for(int d = 0; d < nd; d++)
                {
                    int r2 = rr + D8[d][0], c2 = cc + D8[d][1];
                    if(r2 < 0 || c2 < 0 || r2 >= R || c2 >= C) continue;
                    size_t j = (size_t)(r2) * C + c2;
                    if(lab[j] >= 0 || o->data[r2][c2] != v) continue;
                    lab[j] = id;
                    st.push_back((int)(j));
                }
            }
        }
        //(for every small area the neighbouring area with the most cells)
        std::vector<int> best(size.size(),-1);
        for(int r = 0; r < R; r++) for(int c = 0; c < C; c++)
        {
            int a = lab[(size_t)(r) * C + c];
            if(a < 0 || size[(size_t)(a)] >= min_cells) continue;
            for(int d = 0; d < nd; d++)
            {
                int r2 = r + D8[d][0], c2 = c + D8[d][1];
                if(r2 < 0 || c2 < 0 || r2 >= R || c2 >= C) continue;
                int b = lab[(size_t)(r2) * C + c2];
                if(b < 0 || b == a) continue;
                if(best[(size_t)(a)] < 0 || size[(size_t)(b)] > size[(size_t)(best[(size_t)(a)])]) best[(size_t)(a)] = b;
            }
        }
        bool changed = false;
        //(the smallest first: an area takes the value its neighbour has now)
        for(int r = 0; r < R; r++) for(int c = 0; c < C; c++)
        {
            int a = lab[(size_t)(r) * C + c];
            if(a < 0 || size[(size_t)(a)] >= min_cells || best[(size_t)(a)] < 0) continue;
            o->data[r][c] = val[(size_t)(best[(size_t)(a)])];
            changed = true;
        }
        if(!changed) break;
    }
    return o;
}

// the transformation of coordinates between two maps (nullptr: the same, or not known)
inline OGRCoordinateTransformation * Transform(const std::string & from_wkt, const std::string & to_wkt)
{
    if(from_wkt.empty() || to_wkt.empty() || from_wkt == to_wkt) return nullptr;
    OGRSpatialReference a, b;
    if(a.importFromWkt(from_wkt.c_str()) != OGRERR_NONE || b.importFromWkt(to_wkt.c_str()) != OGRERR_NONE) return nullptr;
    if(a.IsSame(&b)) return nullptr;
    a.SetAxisMappingStrategy(OAMS_TRADITIONAL_GIS_ORDER);
    b.SetAxisMappingStrategy(OAMS_TRADITIONAL_GIS_ORDER);
    return OGRCreateCoordinateTransformation(&a,&b);
}

// maps on the grid of the first, covering all of them (later maps win where they overlap); nearest cell
inline GeoMapf * Mosaic(const std::vector<const GeoMapf *> & maps)
{
    const GeoMapf * f = maps[0];
    double cx = f->cellSizeX(), cy = f->cellSizeY();
    double x0 = f->west(), x1 = f->west() + f->nrCols() * cx, y0 = f->north() + f->nrRows() * cy, y1 = f->north();
    std::vector<OGRCoordinateTransformation *> to(maps.size(),nullptr), back(maps.size(),nullptr);
    for(size_t k = 1; k < maps.size(); k++)
    {
        const GeoMapf * m = maps[k];
        to[k] = Transform(m->projectionstring(),f->projectionstring());
        back[k] = Transform(f->projectionstring(),m->projectionstring());
        //(the corners and the middles of the edges of the map in the coordinates of the first)
        for(int a = 0; a <= 2; a++) for(int b = 0; b <= 2; b++)
        {
            double x = m->west() + 0.5 * a * m->nrCols() * m->cellSizeX(), y = m->north() + 0.5 * b * m->nrRows() * m->cellSizeY();
            if(to[k]) to[k]->Transform(1,&x,&y);
            x0 = std::min(x0,x); x1 = std::max(x1,x); y0 = std::min(y0,y); y1 = std::max(y1,y);
        }
    }
    //(aligned to the cells of the first)
    int c0 = (int)(std::floor((x0 - f->west()) / cx + 1e-9)), c1 = (int)(std::ceil((x1 - f->west()) / cx - 1e-9));
    int r0 = (int)(std::floor((y1 - f->north()) / cy + 1e-9)), r1 = (int)(std::ceil((y0 - f->north()) / cy - 1e-9));
    int R = std::max(1,r1 - r0), C = std::max(1,c1 - c0);
    GeoMapf * o = new GeoMapf(MaskedRaster<float>(R,C,f->north() + r0 * cy,f->west() + c0 * cx,cx,cy),f->projectionstring(),"");
    for(int r = 0; r < R; r++) for(int c = 0; c < C; c++) pcr::setMV(o->data[r][c]);
    for(size_t k = 0; k < maps.size(); k++)
    {
        const GeoMapf * m = maps[k];
        std::vector<double> xs((size_t)(C)), ys((size_t)(C));
        for(int r = 0; r < R; r++)
        {
            for(int c = 0; c < C; c++) { xs[(size_t)(c)] = o->west() + (c + 0.5) * cx; ys[(size_t)(c)] = o->north() + (r + 0.5) * cy; }
            if(back[k]) back[k]->Transform(C,xs.data(),ys.data());
            for(int c = 0; c < C; c++)
            {
                int rr, cc;
                if(!fhgis::CellOf(m,xs[(size_t)(c)],ys[(size_t)(c)],rr,cc)) continue;
                float v = m->data[rr][cc];
                if(!fhgis::IsMV(v)) o->data[r][c] = v;
            }
        }
    }
    for(auto * t : to) if(t) OGRCoordinateTransformation::DestroyCT(t);
    for(auto * t : back) if(t) OGRCoordinateTransformation::DestroyCT(t);
    return o;
}

// a table of ranges "from to value; ..." (* no limit, from inclusive, to exclusive)
struct Range { double lo, hi, v; };
inline bool Ranges(const std::string & table, std::vector<Range> & out, std::string & err)
{
    std::stringstream ss(table);
    std::string line;
    while(std::getline(ss,line,';'))
    {
        for(char & ch : line) if(ch == ',' || ch == '\t' || ch == '\n' || ch == '\r') ch = ' ';
        std::istringstream ls(line);
        std::string a, b, v;
        if(!(ls >> a)) continue;
        if(!(ls >> b >> v)) { err = "A range needs from, to and a value: " + Trim(line); return false; }
        auto num = [&](const std::string & s, double inf, double & d) { if(s == "*") { d = inf; return true; } char * e = nullptr; d = std::strtod(s.c_str(),&e); return e && *e == 0; };
        Range r;
        if(!num(a,-1e300,r.lo) || !num(b,1e300,r.hi) || !num(v,0,r.v) || v == "*") { err = "Not a number in the range: " + Trim(line); return false; }
        out.push_back(r);
    }
    if(out.empty()) { err = "No ranges in the table"; return false; }
    return true;
}

// a map as a raster of GDAL in memory (the caller closes it); type: the type of the band
inline GDALDataset * RasterMemory(const GeoMapf * m, GDALDataType type = GDT_Float32)
{
    GDALDriver * d = GetGDALDriverManager()->GetDriverByName("MEM");
    if(d == nullptr) return nullptr;
    GDALDataset * ds = d->Create("",m->nrCols(),m->nrRows(),1,type,nullptr);
    if(ds == nullptr) return nullptr;
    double gt[6] = {m->west(),m->cellSizeX(),0.0,m->north(),0.0,m->cellSizeY()};
    ds->SetGeoTransform(gt);
    if(!m->projectionstring().empty()) ds->SetProjection(m->projectionstring().c_str());
    GDALRasterBand * b = ds->GetRasterBand(1);
    const double nodata = type == GDT_Float32? -FLT_MAX : -2147483647.0;
    b->SetNoDataValue(nodata);
    std::vector<float> row((size_t)(m->nrCols()));
    for(int r = 0; r < m->nrRows(); r++)
    {
        for(int c = 0; c < m->nrCols(); c++) { float v = m->data[r][c]; row[(size_t)(c)] = fhgis::IsMV(v)? (float)(nodata) : v; }
        if(b->RasterIO(GF_Write,0,r,m->nrCols(),1,row.data(),m->nrCols(),1,GDT_Float32,0,0) != CE_None) { GDALClose(ds); return nullptr; }
    }
    return ds;
}

// a vector dataset of GDAL in memory with one layer (the caller closes it)
inline GDALDataset * VectorMemory(const std::string & wkt, OGRwkbGeometryType type, OGRLayer *& layer)
{
    GDALDriver * d = GetGDALDriverManager()->GetDriverByName("Memory");
    if(d == nullptr) d = GetGDALDriverManager()->GetDriverByName("MEM");
    if(d == nullptr) return nullptr;
    GDALDataset * ds = d->Create("fhgis",0,0,0,GDT_Unknown,nullptr);
    if(ds == nullptr) return nullptr;
    OGRSpatialReference * sr = nullptr;
    OGRSpatialReference ref;
    if(!wkt.empty() && ref.importFromWkt(wkt.c_str()) == OGRERR_NONE) sr = &ref;
    layer = ds->CreateLayer("layer",sr,type,nullptr);
    if(layer == nullptr) { GDALClose(ds); return nullptr; }
    return ds;
}

// the shapes of a vector dataset of GDAL in the coordinate system of a map
inline ShapeFile * ShapesOf(GDALDataset * ds, const GeoMapf * m)
{
    ShapeFile * s = FromGDALDataset(ds);
    if(s && !m->projectionstring().empty()) s->SetProjection(GeoProjection::FromString(m->projectionstring()));
    return s;
}

// the distance of every cell to the target cells (t: 1 for a target) with GDAL (in the units of the coordinates, -1
// beyond max_distance when it is larger than 0); false when GDAL could not do it
inline bool GdalProximity(GeoMapf * m, const std::vector<char> & t, double max_distance, std::vector<float> & d)
{
    int R = m->nrRows(), C = m->nrCols();
    std::unique_ptr<GeoMapf> tm(m->GetCopy0());
    for(int r = 0; r < R; r++) for(int c = 0; c < C; c++) tm->data[r][c] = t[(size_t)(r) * C + c]? 1.0f : 0.0f;
    GDALDataset * src = RasterMemory(tm.get(),GDT_Int32);
    GDALDriver * md = GetGDALDriverManager()->GetDriverByName("MEM");
    GDALDataset * dst = md? md->Create("",C,R,1,GDT_Float32,nullptr) : nullptr;
    bool ok = false;
    if(src && dst)
    {
        double gt[6];
        src->GetGeoTransform(gt);
        dst->SetGeoTransform(gt);
        char ** opt = nullptr;
        opt = CSLSetNameValue(opt,"VALUES","1");
        opt = CSLSetNameValue(opt,"DISTUNITS","GEO");
        if(max_distance > 0)
        {
            opt = CSLSetNameValue(opt,"MAXDIST",std::to_string(max_distance).c_str());
            opt = CSLSetNameValue(opt,"NODATA","-1");
        }
        if(GDALComputeProximity(GDALRasterBand::ToHandle(src->GetRasterBand(1)),GDALRasterBand::ToHandle(dst->GetRasterBand(1)),opt,nullptr,nullptr) == CE_None)
        {
            d.assign((size_t)(R) * C,-1.0f);
            ok = dst->GetRasterBand(1)->RasterIO(GF_Read,0,0,C,R,d.data(),C,R,GDT_Float32,0,0) == CE_None;
        }
        CSLDestroy(opt);
    }
    if(src) GDALClose(src);
    if(dst) GDALClose(dst);
    return ok;
}

} // namespace fhgistools

// (defined in fhgistools.cpp: the tools are registered in one file, not compiled in every file that includes
// this one)
void FHRegisterGISTools();

#endif // FHGISTOOLS_H
