#ifndef FH3DTOOLS_H
#define FH3DTOOLS_H

/*
 * 3D models of places (glTF 2.0, for Blender, web viewers, Cesium, game engines and 3D printing), as tools (3D):
 *  - Export3DModel: the terrain (colored by height, by a map draped over it, or textured with an image such as an
 *    aerial photo), water (depth or level, as a transparent surface), buildings (polygons raised to their height,
 *    on the terrain) and trees (points, or a map of tree cover, as trunks and crowns), with a vertical exaggeration
 *  - Import3DModel: the triangles of a glTF model onto a grid: the highest surface (a surface model: terrain with
 *    buildings and trees) and the lowest, for use in the models (for example buildings as obstacles for water)
 * The coordinates of the file are metres around an origin, which is kept in the file (fhmodel3d.h), so an exported
 * model is imported at its place; models from other programs need their origin.
 * The parts are made by builders (TerrainMesh, WaterMesh, Buildings, TreesMesh, Surfaces) that the type Model3D of
 * scripts (fh3dscript.h) uses too.
 */

#include <vector>
#include <string>
#include <cmath>
#include <random>
#include <algorithm>
#include <array>
#include <functional>
#include "fhgisutil.h"
#include "fhmodel3d.h"
#include "../geospatial/shape/triangulate.h"
#include "gdal_priv.h"
#include "gdal_alg.h"
#include "gdalwarper.h"
#include "cpl_vsi.h"

namespace fh3d
{

using fhgis::IsMV;

// the coordinates of the file of a place of the map: metres east, up and south from the origin
struct Frame
{
    FHGeoRef3D g;
    void Init(const GeoMapf * dem, double exaggeration)
    {
        double x0 = dem->west(), x1 = dem->west() + dem->cellSizeX() * dem->nrCols();
        double y0 = dem->north(), y1 = dem->north() + dem->cellSizeY() * dem->nrRows();
        g.x0 = 0.5 * (x0 + x1);
        g.y0 = 0.5 * (y0 + y1);
        double zmin = 1e300;
        for(int r = 0; r < dem->nrRows(); r++) for(int c = 0; c < dem->nrCols(); c++) { float v = dem->data[r][c]; if(!IsMV(v) && std::isfinite(v)) zmin = std::min(zmin,(double)(v)); }
        g.z0 = zmin < 1e300? zmin : 0.0;
        g.exaggeration = exaggeration > 0? exaggeration : 1.0;
        g.crs = dem->projectionstring();
        GeoProjection p = GeoProjection::FromString(g.crs);
        g.geographic = p.IsValid() && !p.IsGeneric() && !p.IsProjected();
        if(g.geographic)
        {
            g.mx = 111320.0 * std::cos(g.y0 * 3.14159265358979 / 180.0);
            g.my = 110540.0;
        }
        g.known = true;
    }
    void To(double x, double y, double z, float * out) const
    {
        out[0] = (float)((x - g.x0) * g.mx);
        out[1] = (float)((z - g.z0) * g.exaggeration);
        out[2] = (float)(-(y - g.y0) * g.my);
    }
};

// the value of a map at a place (nearest cell; nan outside or missing)
inline double At(const GeoMapf * m, double x, double y)
{
    int r, c;
    if(!fhgis::CellOf(m,x,y,r,c)) return NAN;
    float v = m->data[r][c];
    return IsMV(v) || !std::isfinite(v)? NAN : v;
}

inline void Push(std::vector<float> & v, float a, float b, float c) { v.push_back(a); v.push_back(b); v.push_back(c); }
inline void Push4(std::vector<float> & v, const float * c) { v.insert(v.end(),c,c + 4); }

// smooth normals of a mesh from its triangles
inline void Normals(FHMesh3D & m)
{
    m.normal.assign(m.pos.size(),0.0f);
    for(size_t t = 0; t + 2 < m.index.size(); t += 3)
    {
        const float * a = &m.pos[(size_t)(m.index[t]) * 3], * b = &m.pos[(size_t)(m.index[t + 1]) * 3], * c = &m.pos[(size_t)(m.index[t + 2]) * 3];
        float u[3] = {b[0] - a[0],b[1] - a[1],b[2] - a[2]}, w[3] = {c[0] - a[0],c[1] - a[1],c[2] - a[2]};
        float n[3] = {u[1] * w[2] - u[2] * w[1],u[2] * w[0] - u[0] * w[2],u[0] * w[1] - u[1] * w[0]};
        for(int k = 0; k < 3; k++) for(int q = 0; q < 3; q++) m.normal[(size_t)(m.index[t + (size_t)(k)]) * 3 + (size_t)(q)] += n[q];
    }
    for(size_t i = 0; i + 2 < m.normal.size(); i += 3)
    {
        float l = std::sqrt(m.normal[i] * m.normal[i] + m.normal[i + 1] * m.normal[i + 1] + m.normal[i + 2] * m.normal[i + 2]);
        if(l > 0) { m.normal[i] /= l; m.normal[i + 1] /= l; m.normal[i + 2] /= l; } else m.normal[i + 1] = 1.0f;
    }
}

// a color ramp (t from 0 to 1): terrain (green, yellow, brown, white) or values (blue, green, yellow, red)
inline void Ramp(double t, bool terrain, float * c)
{
    static const float T[5][3] = {{0.20f,0.45f,0.25f},{0.55f,0.65f,0.35f},{0.80f,0.72f,0.48f},{0.55f,0.42f,0.30f},{0.95f,0.95f,0.95f}};
    static const float V[5][3] = {{0.17f,0.32f,0.70f},{0.16f,0.62f,0.70f},{0.45f,0.78f,0.35f},{0.98f,0.82f,0.25f},{0.85f,0.20f,0.15f}};
    const float (*P)[3] = terrain? T : V;
    t = std::max(0.0,std::min(1.0,t)) * 4.0;
    int i = std::min(3,(int)(t));
    double f = t - i;
    for(int k = 0; k < 3; k++) c[k] = (float)(P[i][k] * (1 - f) + P[i + 1][k] * f);
    c[3] = 1.0f;
}

// a grid surface: the cells every step, at a height (nan: none); quads with 4 corners become 2 triangles
inline FHMesh3D GridMesh(const std::string & name, const GeoMapf * like, int step, const Frame & fr, const std::function<double(int,int)> & z)
{
    FHMesh3D m;
    m.name = name;
    int R = like->nrRows(), C = like->nrCols();
    std::vector<int> rows, cols;
    for(int r = 0; r < R; r += step) rows.push_back(r);
    if(rows.back() != R - 1) rows.push_back(R - 1);
    for(int c = 0; c < C; c += step) cols.push_back(c);
    if(cols.back() != C - 1) cols.push_back(C - 1);
    std::vector<int64_t> id(rows.size() * cols.size(),-1);
    for(size_t i = 0; i < rows.size(); i++) for(size_t j = 0; j < cols.size(); j++)
    {
        double h = z(rows[i],cols[j]);
        if(!std::isfinite(h)) continue;
        fhgis::XY p = fhgis::CenterOf(like,rows[i],cols[j]);
        float v[3];
        fr.To(p.first,p.second,h,v);
        id[i * cols.size() + j] = (int64_t)(m.pos.size() / 3);
        m.pos.insert(m.pos.end(),v,v + 3);
        m.uv.push_back((float)((cols[j] + 0.5) / C));
        m.uv.push_back((float)((rows[i] + 0.5) / R));
    }
    for(size_t i = 0; i + 1 < rows.size(); i++) for(size_t j = 0; j + 1 < cols.size(); j++)
    {
        int64_t a = id[i * cols.size() + j], b = id[i * cols.size() + j + 1], d = id[(i + 1) * cols.size() + j], e = id[(i + 1) * cols.size() + j + 1];
        //(seen from above, counter clockwise: north west, south west, north east; north east, south west, south east)
        if(a >= 0 && d >= 0 && b >= 0) { m.index.push_back((uint32_t)(a)); m.index.push_back((uint32_t)(d)); m.index.push_back((uint32_t)(b)); }
        if(b >= 0 && d >= 0 && e >= 0) { m.index.push_back((uint32_t)(b)); m.index.push_back((uint32_t)(d)); m.index.push_back((uint32_t)(e)); }
    }
    Normals(m);
    return m;
}

// an image file (an aerial photo, a map) on the grid of a map, as a PNG of at most max pixels wide (GDAL warps it)
inline bool Texture(const std::string & file, const GeoMapf * dem, int max, std::vector<unsigned char> & png, std::string & err)
{
    GDALDataset * src = (GDALDataset *)(GDALOpen(file.c_str(),GA_ReadOnly));
    if(src == nullptr) { err = "The image " + file + " can not be read"; return false; }
    int C = dem->nrCols(), R = dem->nrRows();
    double f = std::min(1.0,(double)(max) / std::max(C,R));
    //(at least the cells of the map, at most max)
    double up = std::max(1.0,std::min(4.0,(double)(max) / std::max(C,R)));
    int W = std::max(2,(int)(std::lround(C * (f < 1? f : up)))), H = std::max(2,(int)(std::lround(R * (f < 1? f : up))));
    int nb = std::min(3,src->GetRasterCount());
    GDALDriver * mem = GetGDALDriverManager()->GetDriverByName("MEM");
    GDALDataset * dst = mem? mem->Create("",W,H,nb == 3? 3 : 1,GDT_Byte,nullptr) : nullptr;
    if(dst == nullptr) { GDALClose(src); err = "No memory for the texture"; return false; }
    double gt[6] = {dem->west(),dem->cellSizeX() * C / W,0.0,dem->north(),0.0,dem->cellSizeY() * R / H};
    dst->SetGeoTransform(gt);
    std::string wkt = dem->projectionstring();
    dst->SetProjection(wkt.c_str());
    const char * swkt = src->GetProjectionRef();
    CPLErr e = GDALReprojectImage(src,(swkt && *swkt)? swkt : wkt.c_str(),dst,wkt.c_str(),GRA_Bilinear,0.0,0.125,nullptr,nullptr,nullptr);
    GDALClose(src);
    if(e != CE_None) { GDALClose(dst); err = "The image could not be put on the grid of the elevation"; return false; }
    //(a single band: grey)
    GDALDriver * pd = GetGDALDriverManager()->GetDriverByName("PNG");
    std::string vf = "/vsimem/fh3d_texture_" + std::to_string((uintptr_t)(dst)) + ".png";
    GDALDataset * out = pd? pd->CreateCopy(vf.c_str(),dst,FALSE,nullptr,nullptr,nullptr) : nullptr;
    GDALClose(dst);
    if(out == nullptr) { err = "The texture could not be made (PNG)"; return false; }
    GDALClose(out);
    vsi_l_offset len = 0;
    GByte * buf = VSIGetMemFileBuffer(vf.c_str(),&len,FALSE);
    if(buf != nullptr && len > 0) png.assign(buf,buf + len);
    VSIUnlink(vf.c_str());
    if(png.empty()) { err = "The texture could not be made"; return false; }
    return true;
}

// buildings: polygons raised from the lowest terrain under them to their height; walls and flat roofs
inline FHMesh3D Buildings(ShapeFile * s, const GeoMapf * dem, const Frame & fr, const std::string & hattr, double hdef, size_t & count)
{
    FHMesh3D m;
    m.name = "buildings";
    m.double_sided = true;
    m.roughness = 0.8f;
    count = 0;
    const float wall[4] = {0.86f,0.84f,0.80f,1.0f}, roof[4] = {0.62f,0.36f,0.30f,1.0f};
    for(int li = 0; li < s->GetLayerCount(); li++)
    {
        ShapeLayer * l = s->GetLayer(li);
        for(int fi = 0; fi < l->GetFeatureCount(); fi++)
        {
            std::vector<fhgis::Poly> polys;
            fhgis::FeaturePolys(l->GetFeature(fi),polys);
            if(polys.empty()) continue;
            double h = fhgis::Attribute(l,hattr,fi,NAN);
            if(!(h > 0)) { double lv = fhgis::Attribute(l,"building:levels",fi,NAN); if(!(lv > 0)) lv = fhgis::Attribute(l,"levels",fi,NAN); if(lv > 0) h = 3.0 * lv; }
            if(!(h > 0)) h = hdef;
            for(const fhgis::Poly & q : polys)
            {
                if(q.outer.size() < 3) continue;
                double base = 1e300;
                for(const fhgis::XY & p : q.outer) { double z = At(dem,p.first,p.second); if(std::isfinite(z)) base = std::min(base,z); }
                if(base >= 1e300) continue;
                double top = base + h;
                count++;
                //walls
                std::vector<const fhgis::Path *> rings = {&q.outer};
                for(const fhgis::Path & hp : q.holes) rings.push_back(&hp);
                for(const fhgis::Path * rp : rings)
                {
                    const fhgis::Path & r = *rp;
                    size_t n = r.size();
                    if(n > 1 && r.front() == r.back()) n--;
                    for(size_t i = 0; i < n; i++)
                    {
                        const fhgis::XY & a = r[i], & b = r[(i + 1) % n];
                        float p[4][3];
                        fr.To(a.first,a.second,base,p[0]); fr.To(b.first,b.second,base,p[1]); fr.To(b.first,b.second,top,p[2]); fr.To(a.first,a.second,top,p[3]);
                        float dx = p[1][0] - p[0][0], dz = p[1][2] - p[0][2], ln = std::sqrt(dx * dx + dz * dz);
                        if(ln <= 0) continue;
                        uint32_t o = (uint32_t)(m.pos.size() / 3);
                        for(int k = 0; k < 4; k++) { m.pos.insert(m.pos.end(),p[k],p[k] + 3); Push(m.normal,dz / ln,0.0f,-dx / ln); Push4(m.color,wall); }
                        m.index.insert(m.index.end(),{o,o + 1,o + 2,o,o + 2,o + 3});
                    }
                }
                //the roof (earcut on the rings, in metres around the first vertex)
                std::vector<std::vector<std::array<double,2>>> poly;
                double ox = q.outer[0].first, oy = q.outer[0].second;
                std::vector<fhgis::XY> flat;
                for(const fhgis::Path * rp : rings)
                {
                    std::vector<std::array<double,2>> ring;
                    size_t n = rp->size();
                    if(n > 1 && rp->front() == rp->back()) n--;
                    for(size_t i = 0; i < n; i++) { ring.push_back({((*rp)[i].first - ox) * fr.g.mx,((*rp)[i].second - oy) * fr.g.my}); flat.push_back((*rp)[i]); }
                    poly.push_back(ring);
                }
                std::vector<uint32_t> tri = mapbox::earcut<uint32_t>(poly);
                uint32_t o = (uint32_t)(m.pos.size() / 3);
                for(const fhgis::XY & p : flat) { float v[3]; fr.To(p.first,p.second,top,v); m.pos.insert(m.pos.end(),v,v + 3); Push(m.normal,0.0f,1.0f,0.0f); Push4(m.color,roof); }
                for(size_t t = 0; t + 2 < tri.size(); t += 3)
                {
                    //(counter clockwise seen from above: y up, z south)
                    const float * a = &m.pos[(size_t)(o + tri[t]) * 3], * b = &m.pos[(size_t)(o + tri[t + 1]) * 3], * c = &m.pos[(size_t)(o + tri[t + 2]) * 3];
                    float ny = (b[2] - a[2]) * (c[0] - a[0]) - (b[0] - a[0]) * (c[2] - a[2]);
                    if(ny >= 0) m.index.insert(m.index.end(),{o + tri[t],o + tri[t + 1],o + tri[t + 2]});
                    else m.index.insert(m.index.end(),{o + tri[t],o + tri[t + 2],o + tri[t + 1]});
                }
            }
        }
    }
    return m;
}

// a tree: a trunk (6 sides) and a crown (an icosahedron, a little higher than wide)
inline void AddTree(FHMesh3D & m, const float * base, float h, float ex, std::mt19937 & rng)
{
    std::uniform_real_distribution<float> U(-0.08f,0.08f);
    const float trunk[4] = {0.40f,0.28f,0.18f,1.0f};
    float crown[4] = {0.20f + U(rng),0.45f + U(rng),0.20f + 0.5f * U(rng),1.0f};
    float rt = 0.05f * h, ht = 0.35f * h * ex;
    uint32_t o = (uint32_t)(m.pos.size() / 3);
    for(int k = 0; k < 6; k++)
    {
        float a = (float)(k) * 1.0471976f, cx = std::cos(a), cz = std::sin(a);
        Push(m.pos,base[0] + rt * cx,base[1],base[2] + rt * cz); Push(m.normal,cx,0.0f,cz); Push4(m.color,trunk);
        Push(m.pos,base[0] + rt * cx,base[1] + ht,base[2] + rt * cz); Push(m.normal,cx,0.0f,cz); Push4(m.color,trunk);
    }
    for(uint32_t k = 0; k < 6; k++)
    {
        uint32_t a = o + 2 * k, b = o + 2 * ((k + 1) % 6);
        m.index.insert(m.index.end(),{a,a + 1,b,b,a + 1,b + 1});
    }
    static const float t = 1.618034f;
    static const float V[12][3] = {{-1,t,0},{1,t,0},{-1,-t,0},{1,-t,0},{0,-1,t},{0,1,t},{0,-1,-t},{0,1,-t},{t,0,-1},{t,0,1},{-t,0,-1},{-t,0,1}};
    static const int F[20][3] = {{0,11,5},{0,5,1},{0,1,7},{0,7,10},{0,10,11},{1,5,9},{5,11,4},{11,10,2},{10,7,6},{7,1,8},{3,9,4},{3,4,2},{3,2,6},{3,6,8},{3,8,9},{4,9,5},{2,4,11},{6,2,10},{8,6,7},{9,8,1}};
    float rc = 0.32f * h, cy = base[1] + 0.65f * h * ex, sy = 1.25f * ex;
    uint32_t c0 = (uint32_t)(m.pos.size() / 3);
    for(int k = 0; k < 12; k++)
    {
        float l = std::sqrt(V[k][0] * V[k][0] + V[k][1] * V[k][1] + V[k][2] * V[k][2]);
        float x = V[k][0] / l, y = V[k][1] / l, z = V[k][2] / l;
        Push(m.pos,base[0] + rc * x,cy + rc * sy * y,base[2] + rc * z);
        Push(m.normal,x,y,z);
        Push4(m.color,crown);
    }
    for(int f = 0; f < 20; f++) m.index.insert(m.index.end(),{c0 + (uint32_t)(F[f][0]),c0 + (uint32_t)(F[f][1]),c0 + (uint32_t)(F[f][2])});
}

// --- builders of the parts of models (for the tools and the type Model3D of scripts) ------------------------------------

// the step of the cells of a grid for at most max_cells cells
inline int StepFor(const GeoMapf * dem, double max_cells)
{
    size_t valid = 0;
    for(int r = 0; r < dem->nrRows(); r++) for(int c = 0; c < dem->nrCols(); c++) { float v = dem->data[r][c]; if(!IsMV(v) && std::isfinite(v)) valid++; }
    return std::max(1,(int)(std::ceil(std::sqrt((double)(valid) / std::max(1000.0,max_cells)))));
}

// the terrain: colored by height, by a map draped over it, or with an image (a file) on it
inline bool TerrainMesh(const GeoMapf * dem, const Frame & fr, int step, const GeoMapf * drape, const std::string & image, FHMesh3D & m, std::string & err)
{
    int R = dem->nrRows(), C = dem->nrCols();
    if(drape && (drape->nrRows() != R || drape->nrCols() != C)) { err = "The map to drape needs the grid of the elevation"; return false; }
    m = GridMesh("terrain",dem,step,fr,[&](int r, int c){ float v = dem->data[r][c]; return IsMV(v) || !std::isfinite(v)? NAN : (double)(v); });
    if(m.index.empty()) { err = "The elevation has no values"; return false; }
    if(!image.empty()) return Texture(image,dem,4096,m.png,err);
    const GeoMapf * src = drape? drape : dem;
    double dmin = 1e300, dmax = -1e300;
    for(int r = 0; r < R; r++) for(int c = 0; c < C; c++) { float v = src->data[r][c]; if(IsMV(v) || !std::isfinite(v)) continue; dmin = std::min(dmin,(double)(v)); dmax = std::max(dmax,(double)(v)); }
    for(size_t i = 0; i < m.pos.size() / 3; i++)
    {
        int c = std::min(C - 1,(int)(m.uv[i * 2] * C)), r = std::min(R - 1,(int)(m.uv[i * 2 + 1] * R));
        float col[4];
        float v = src->data[r][c];
        if(IsMV(v) || !std::isfinite(v)) { col[0] = col[1] = col[2] = 0.75f; col[3] = 1.0f; }
        else Ramp((v - dmin) / std::max(1e-12,dmax - dmin),drape == nullptr,col);
        m.color.insert(m.color.end(),col,col + 4);
    }
    m.uv.clear();
    return true;
}

// water: a transparent surface where the depth (or the level above the terrain) is more than wmin
inline bool WaterMesh(const GeoMapf * dem, const GeoMapf * w, bool level, double wmin, const Frame & fr, int step, FHMesh3D & m, std::string & err)
{
    if(w->nrRows() != dem->nrRows() || w->nrCols() != dem->nrCols()) { err = "The water map needs the grid of the elevation"; return false; }
    m = GridMesh("water",dem,step,fr,[&](int r, int c)
    {
        float v = w->data[r][c], z = dem->data[r][c];
        if(IsMV(v) || !std::isfinite(v) || IsMV(z)) return (double)(NAN);
        double d = level? v - z : v;
        return d > wmin? (double)(z) + d : (double)(NAN);
    });
    m.uv.clear();
    m.base[0] = 0.12f; m.base[1] = 0.45f; m.base[2] = 0.80f; m.base[3] = 0.65f;
    m.blend = true;
    m.double_sided = true;
    m.roughness = 0.1f;
    m.metallic = 0.1f;
    return true;
}

struct Tree { double x, y, h; };

// trees of points (in the coordinates of the elevation): the height of an attribute, or h
inline std::vector<Tree> TreesOfPoints(ShapeFile * t, const GeoMapf * dem, const std::string & hattr, double h)
{
    std::vector<Tree> trees;
    bool warped = false;
    ShapeFile * tw = fhgis::LikeMap(t,dem,warped);
    std::vector<int> fid;
    std::vector<fhgis::XY> p = fhgis::FeaturePoints(tw,&fid);
    ShapeLayer * l = tw->GetLayerCount() > 0? tw->GetLayer(0) : nullptr;
    for(size_t i = 0; i < p.size(); i++)
    {
        if(!std::isfinite(p[i].first)) continue;
        double th = l && (int)(i) < l->GetFeatureCount()? fhgis::Attribute(l,hattr,fid[i],NAN) : NAN;
        trees.push_back({p[i].first,p[i].second,th > 0? th : h});
    }
    fhgis::Free(tw,warped);
    return trees;
}

// trees in the cells of a map of tree cover (> 0), every spacing m, a little out of line
inline std::vector<Tree> TreesOfCover(const GeoMapf * tc, const GeoMapf * dem, const Frame & fr, double spacing, double h)
{
    std::vector<Tree> trees;
    double sx = spacing / fr.g.mx, sy = spacing / fr.g.my;
    double x0 = dem->west(), x1 = dem->west() + dem->cellSizeX() * dem->nrCols();
    double y0 = dem->north() + dem->cellSizeY() * dem->nrRows(), y1 = dem->north();
    if(x0 > x1) std::swap(x0,x1);
    if(y0 > y1) std::swap(y0,y1);
    if((x1 - x0) / sx * (y1 - y0) / sy > 5e7) return trees;
    std::mt19937 rng(7);
    std::uniform_real_distribution<double> J(-0.35,0.35), Hh(0.8,1.2);
    for(double y = y0 + 0.5 * sy; y < y1; y += sy) for(double x = x0 + 0.5 * sx; x < x1; x += sx)
    {
        double px = x + J(rng) * sx, py = y + J(rng) * sy;
        double v = At(tc,px,py);
        if(std::isfinite(v) && v > 0) trees.push_back({px,py,h * Hh(rng)});
    }
    return trees;
}

// the trees as one mesh (at most max, evenly spread over the list); n: the trees on the terrain
inline FHMesh3D TreesMesh(std::vector<Tree> trees, const GeoMapf * dem, const Frame & fr, size_t max, size_t & n)
{
    if(trees.size() > max)
    {
        std::vector<Tree> keep;
        for(size_t i = 0; i < max; i++) keep.push_back(trees[i * trees.size() / std::max<size_t>(1,max)]);
        trees.swap(keep);
    }
    FHMesh3D tm;
    tm.name = "trees";
    std::mt19937 rng(11);
    n = 0;
    for(const Tree & t : trees)
    {
        double z = At(dem,t.x,t.y);
        if(!std::isfinite(z)) continue;
        float b[3];
        fr.To(t.x,t.y,z,b);
        AddTree(tm,b,(float)(t.h),(float)(fr.g.exaggeration),rng);
        n++;
    }
    return tm;
}

// the highest and lowest surface of triangles (coordinates of a model at its place g) on the grid of ref, or on a grid
// over the triangles with cells of cs; the caller owns the maps
inline bool Surfaces(const std::vector<FHTriangle3D> & tris, const FHGeoRef3D & g, const GeoMapf * ref, double cs, GeoMapf *& top, GeoMapf *& bot, size_t & hit, std::string & err)
{
    top = bot = nullptr;
    std::vector<double> v(tris.size() * 9);
    double x0 = 1e300, x1 = -1e300, y0 = 1e300, y1 = -1e300;
    for(size_t t = 0; t < tris.size(); t++) for(int k = 0; k < 3; k++)
    {
        const float * p = &tris[t].p[k * 3];
        double x = g.x0 + p[0] / g.mx, y = g.y0 - p[2] / g.my, z = g.z0 + p[1] / g.exaggeration;
        v[t * 9 + (size_t)(k) * 3] = x; v[t * 9 + (size_t)(k) * 3 + 1] = y; v[t * 9 + (size_t)(k) * 3 + 2] = z;
        x0 = std::min(x0,x); x1 = std::max(x1,x); y0 = std::min(y0,y); y1 = std::max(y1,y);
    }
    if(ref)
    {
        GeoProjection from = GeoProjection::FromString(g.crs), to = GeoProjection::FromString(ref->projectionstring());
        if(from.IsValid() && !from.IsGeneric() && to.IsValid() && !to.IsGeneric() && !from.IsEqualTo(to))
        {
            std::shared_ptr<GeoCoordTransformer> tr = GeoCoordTransformer::GetCoordTransformerSP(from,to);
            std::vector<double> xs(v.size() / 3), ys(v.size() / 3);
            for(size_t i = 0; i < xs.size(); i++) { xs[i] = v[i * 3]; ys[i] = v[i * 3 + 1]; }
            if(tr) tr->Transform((int)(xs.size()),xs.data(),ys.data());
            for(size_t i = 0; i < xs.size(); i++) { v[i * 3] = xs[i]; v[i * 3 + 1] = ys[i]; }
        }
        top = fhgis::NewMV(ref);
        bot = fhgis::NewMV(ref);
    }else
    {
        if(!(cs > 0)) { err = "Give a cell size larger than 0, or a reference map"; return false; }
        if(g.geographic) cs /= 111320.0;
        int cols = std::max(1,(int)(std::ceil((x1 - x0) / cs))), rows = std::max(1,(int)(std::ceil((y1 - y0) / cs)));
        if((double)(rows) * cols > 50e6) { err = "The grid would have more than 50 million cells: give a larger cell size or a reference map"; return false; }
        top = new GeoMapf(MaskedRaster<float>(rows,cols,y1,x0,cs,-cs),g.crs,"");
        for(int r = 0; r < rows; r++) for(int c = 0; c < cols; c++) pcr::setMV(top->data[r][c]);
        bot = top->GetCopy();
    }
    int R = top->nrRows(), C = top->nrCols();
    hit = 0;
    for(size_t t = 0; t < tris.size(); t++)
    {
        const double * a = &v[t * 9], * b = a + 3, * c = a + 6;
        double det = (b[1] - c[1]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[1] - c[1]);
        if(std::fabs(det) < 1e-18) continue;
        double tx0 = std::min({a[0],b[0],c[0]}), tx1 = std::max({a[0],b[0],c[0]}), ty0 = std::min({a[1],b[1],c[1]}), ty1 = std::max({a[1],b[1],c[1]});
        double cx = top->cellSizeX(), cy = top->cellSizeY();
        int c0 = std::max(0,(int)(std::floor((tx0 - top->west()) / cx - 0.5))), c1 = std::min(C - 1,(int)(std::ceil((tx1 - top->west()) / cx - 0.5)));
        int ra = (int)(std::floor((ty1 - top->north()) / cy - 0.5)), rb = (int)(std::ceil((ty0 - top->north()) / cy - 0.5));
        int r0 = std::max(0,std::min(ra,rb)), r1 = std::min(R - 1,std::max(ra,rb));
        for(int r = r0; r <= r1; r++) for(int cc = c0; cc <= c1; cc++)
        {
            fhgis::XY p = fhgis::CenterOf(top,r,cc);
            double l1 = ((b[1] - c[1]) * (p.first - c[0]) + (c[0] - b[0]) * (p.second - c[1])) / det;
            double l2 = ((c[1] - a[1]) * (p.first - c[0]) + (a[0] - c[0]) * (p.second - c[1])) / det;
            double l3 = 1.0 - l1 - l2;
            if(l1 < -1e-9 || l2 < -1e-9 || l3 < -1e-9) continue;
            float z = (float)(l1 * a[2] + l2 * b[2] + l3 * c[2]);
            float & tz = top->data[r][cc], & bz = bot->data[r][cc];
            if(IsMV(tz)) { tz = z; bz = z; hit++; }
            else { tz = std::max(tz,z); bz = std::min(bz,z); }
        }
    }
    return true;
}

// the triangles of a model (coordinates of the file)
inline std::vector<FHTriangle3D> Triangles(const FHModel3D & m)
{
    std::vector<FHTriangle3D> t;
    for(const FHMesh3D & me : m.meshes) for(size_t i = 0; i + 2 < me.index.size(); i += 3)
    {
        FHTriangle3D x;
        for(int k = 0; k < 3; k++) for(int c = 0; c < 3; c++) x.p[k * 3 + c] = me.pos[(size_t)(me.index[i + (size_t)(k)]) * 3 + (size_t)(c)];
        t.push_back(x);
    }
    return t;
}

} // namespace fh3d

// (defined in fh3dtools.cpp: the tools are registered in one file, not compiled in every file that includes
// this one)
void FHRegisterModel3DTools();

#endif // FH3DTOOLS_H
