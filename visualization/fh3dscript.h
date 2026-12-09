#ifndef FH3DSCRIPT_H
#define FH3DSCRIPT_H

/*
 * 3D models in scripts: the type Model3D (glTF, fh3dtools.h and fhmodel3d.h) built part by part, saved and loaded, and
 * isosurfaces of 3D fields (marching tetrahedra) as parts of models:
 *   Model3D@ m = Model3DNew(2);                    // vertical exaggeration 2
 *   m.AddTerrain(dem, "image=ortho.tif");  m.AddWater(dem, depth, "min=0.05");  m.AddBuildings(houses, dem, "");
 *   m.AddTrees(trees, dem, "height=15");  m.AddIsosurface(field, 0.5, "color=#e4572e; opacity=0.6");  m.Save("place.glb");
 *   Model3D@ k = Model3DLoad("city.glb", "origin_x=150000; origin_y=450000; crs=EPSG:28992");  Map@ dsm = k.Surface(dem);
 * The first part sets the place of the model (the middle of its grid); later parts must be in the same coordinates.
 */

#include <string>
#include <vector>
#include <unordered_map>
#include <cstdint>
#include <map>
#include <sstream>
#include "fh3dtools.h"
#include "fhparallel.h"
#include "../scripting/extensions/scriptfield3d.h"
#include "fhscriptcall.h"

namespace fh3ds
{

inline std::map<std::string,std::string> Opts(const std::string & text)
{
    std::map<std::string,std::string> o;
    std::stringstream ss(text);
    std::string p;
    while(std::getline(ss,p,';'))
    {
        size_t e = p.find('=');
        std::string k = p.substr(0,e), v = e == std::string::npos? "true" : p.substr(e + 1);
        k.erase(0,k.find_first_not_of(" ")); k.erase(k.find_last_not_of(" ") + 1);
        v.erase(0,v.find_first_not_of(" ")); v.erase(v.find_last_not_of(" ") + 1);
        if(!k.empty()) o[k] = v;
    }
    return o;
}
inline double Num(const std::map<std::string,std::string> & o, const std::string & k, double def) { auto it = o.find(k); if(it == o.end()) return def; char * e = nullptr; double v = std::strtod(it->second.c_str(),&e); return e == it->second.c_str()? def : v; }
inline std::string Text(const std::map<std::string,std::string> & o, const std::string & k, const std::string & def) { auto it = o.find(k); return it == o.end()? def : it->second; }
inline bool Color(const std::string & s, float c[4])
{
    if(s.size() != 7 || s[0] != '#') return false;
    for(int k = 0; k < 3; k++) c[k] = std::stoi(s.substr(1 + 2 * k,2),nullptr,16) / 255.0f;
    return true;
}

// --- isosurfaces of fields ----------------------------------------------------------------------------------------------------

// the surface where a field has a value (marching tetrahedra: 6 per cell of 8 values), oriented to the lower values,
// in the coordinates of a frame
inline FHMesh3D Isosurface(const FHScriptField3D & f, double iso, const fh3d::Frame & fr, size_t max_triangles = 5000000)
{
    FHMesh3D m;
    m.name = "isosurface";
    if(f.nx < 2 || f.ny < 2 || f.nz < 2) return m;
    auto gi = [&](int c, int r, int k) { return ((uint64_t)(k) * f.ny + r) * f.nx + c; };
    auto place = [&](int c, int r, int k, double * p)
    {
        p[0] = f.west + (c + 0.5) * f.dx;
        p[1] = f.north + (r + 0.5) * f.dy;
        double g = 0;
        if(f.terrain_following && !f.ground.empty()) { float v = f.ground[(size_t)(r) * f.nx + c]; g = std::isfinite(v)? v : 0.0; }
        p[2] = f.levels[(size_t)(k)] + g;
    };
    std::unordered_map<uint64_t,uint32_t> edge;
    uint64_t N = (uint64_t)(f.nx) * f.ny * f.nz;
    auto vertex = [&](uint64_t a, uint64_t b, const double * pa, const double * pb, double va, double vb)
    {
        if(a > b) { std::swap(a,b); std::swap(pa,pb); std::swap(va,vb); }
        uint64_t key = a * N + b;
        auto it = edge.find(key);
        if(it != edge.end()) return it->second;
        double t = std::fabs(vb - va) > 1e-30? (iso - va) / (vb - va) : 0.5;
        t = std::max(0.0,std::min(1.0,t));
        float out[3];
        fr.To(pa[0] + t * (pb[0] - pa[0]),pa[1] + t * (pb[1] - pa[1]),pa[2] + t * (pb[2] - pa[2]),out);
        uint32_t id = (uint32_t)(m.pos.size() / 3);
        m.pos.insert(m.pos.end(),out,out + 3);
        edge[key] = id;
        return id;
    };
    static const int off[8][3] = {{0,0,0},{1,0,0},{1,1,0},{0,1,0},{0,0,1},{1,0,1},{1,1,1},{0,1,1}};
    static const int tets[6][4] = {{0,5,1,6},{0,1,2,6},{0,2,3,6},{0,3,7,6},{0,7,4,6},{0,4,5,6}};
    for(int k = 0; k + 1 < f.nz; k++) for(int r = 0; r + 1 < f.ny; r++) for(int c = 0; c + 1 < f.nx; c++)
    {
        double v[8], p[8][3];
        uint64_t g[8];
        bool ok = true;
        int above = 0;
        for(int i = 0; i < 8; i++)
        {
            int cc = c + off[i][0], rr = r + off[i][1], kk = k + off[i][2];
            float x = f.At(cc,rr,kk);
            if(!std::isfinite(x)) { ok = false; break; }
            v[i] = x;
            above += x > iso;
            g[i] = gi(cc,rr,kk);
            place(cc,rr,kk,p[i]);
        }
        if(!ok || above == 0 || above == 8) continue;
        for(const auto & t : tets)
        {
            std::vector<int> in, out;
            for(int q = 0; q < 4; q++) (v[t[q]] > iso? in : out).push_back(t[q]);
            if(in.empty() || out.empty()) continue;
            std::vector<uint32_t> tri;
            if(in.size() == 1 || out.size() == 1)
            {
                int a = in.size() == 1? in[0] : out[0];
                const std::vector<int> & o = in.size() == 1? out : in;
                for(int b : o) tri.push_back(vertex(g[a],g[b],p[a],p[b],v[a],v[b]));
            }else
            {
                uint32_t e0 = vertex(g[in[0]],g[out[0]],p[in[0]],p[out[0]],v[in[0]],v[out[0]]);
                uint32_t e1 = vertex(g[in[0]],g[out[1]],p[in[0]],p[out[1]],v[in[0]],v[out[1]]);
                uint32_t e2 = vertex(g[in[1]],g[out[1]],p[in[1]],p[out[1]],v[in[1]],v[out[1]]);
                uint32_t e3 = vertex(g[in[1]],g[out[0]],p[in[1]],p[out[0]],v[in[1]],v[out[0]]);
                tri = {e0,e1,e2,e0,e2,e3};
            }
            //(the normals point from the higher values to the lower: orient every triangle)
            float ci[3] = {0,0,0}, co[3] = {0,0,0};
            for(int q : in) { float x[3]; fr.To(p[q][0],p[q][1],p[q][2],x); for(int d = 0; d < 3; d++) ci[d] += x[d] / in.size(); }
            for(int q : out) { float x[3]; fr.To(p[q][0],p[q][1],p[q][2],x); for(int d = 0; d < 3; d++) co[d] += x[d] / out.size(); }
            for(size_t s = 0; s + 2 < tri.size(); s += 3)
            {
                const float * A = &m.pos[(size_t)(tri[s]) * 3], * B = &m.pos[(size_t)(tri[s + 1]) * 3], * C = &m.pos[(size_t)(tri[s + 2]) * 3];
                float u[3] = {B[0] - A[0],B[1] - A[1],B[2] - A[2]}, w[3] = {C[0] - A[0],C[1] - A[1],C[2] - A[2]};
                float n[3] = {u[1] * w[2] - u[2] * w[1],u[2] * w[0] - u[0] * w[2],u[0] * w[1] - u[1] * w[0]};
                float d = n[0] * (co[0] - ci[0]) + n[1] * (co[1] - ci[1]) + n[2] * (co[2] - ci[2]);
                if(d >= 0) m.index.insert(m.index.end(),{tri[s],tri[s + 1],tri[s + 2]});
                else m.index.insert(m.index.end(),{tri[s],tri[s + 2],tri[s + 1]});
            }
            if(m.index.size() / 3 > max_triangles) { fh3d::Normals(m); return m; }
        }
    }
    fh3d::Normals(m);
    return m;
}

// a frame for a field (when it is the first part of a model)
inline fh3d::Frame FrameOf(const FHScriptField3D & f, double ex)
{
    fh3d::Frame fr;
    fr.g.x0 = f.west + 0.5 * f.nx * f.dx;
    fr.g.y0 = f.north + 0.5 * f.ny * f.dy;
    double z0 = f.levels.empty()? 0.0 : f.levels[0];
    if(f.terrain_following && !f.ground.empty()) { double gm = 1e300; for(float g : f.ground) if(std::isfinite(g)) gm = std::min(gm,(double)(g)); if(gm < 1e300) z0 += gm; }
    fr.g.z0 = z0;
    fr.g.exaggeration = ex > 0? ex : 1.0;
    fr.g.crs = f.crs;
    GeoProjection p = GeoProjection::FromString(f.crs);
    fr.g.geographic = p.IsValid() && !p.IsGeneric() && !p.IsProjected();
    if(fr.g.geographic) { fr.g.mx = 111320.0 * std::cos(fr.g.y0 * 3.14159265358979 / 180.0); fr.g.my = 110540.0; }
    fr.g.known = true;
    return fr;
}

// --- the type Model3D -------------------------------------------------------------------------------------------------------

class Model3D
{
public:
    FHModel3D m;
    fh3d::Frame fr;
    bool framed = false;
    double ex = 1.0;
    int refs = 1;
    void AddRef() { refs++; }
    void Release() { if(--refs == 0) delete this; }
    // the place of the model: set by the first part; later parts need its coordinate system
    bool Place(const GeoMapf * dem)
    {
        if(!framed) { fr.Init(dem,ex); m.geo = fr.g; framed = true; return true; }
        GeoProjection a = GeoProjection::FromString(fr.g.crs), b = GeoProjection::FromString(dem->projectionstring());
        if(a.IsValid() && b.IsValid() && !a.IsGeneric() && !b.IsGeneric() && !a.IsEqualTo(b)) { ScriptSetException("The parts of a model need the coordinate system of its first part"); return false; }
        return true;
    }
};

inline Model3D * New(double ex) { Model3D * x = new Model3D(); x->ex = ex > 0? ex : 1.0; return x; }

inline bool AddTerrain(const GeoMapf * dem, const GeoMapf * drape, const std::string & options, Model3D * x)
{
    if(dem == nullptr || !x->Place(dem)) return false;
    auto o = Opts(options);
    FHMesh3D t;
    std::string err;
    std::string img = Text(o,"image","");
    if(!img.empty()) img = fhgisapi::ScriptPath(img);
    if(!fh3d::TerrainMesh(dem,x->fr,fh3d::StepFor(dem,Num(o,"max_cells",1e6)),drape,img,t,err)) { ScriptSetException(err); return false; }
    t.name = Text(o,"name","terrain");
    x->m.meshes.push_back(std::move(t));
    return true;
}
inline bool MTerrain(const GeoMapf * dem, const std::string & options, Model3D * x) { return AddTerrain(dem,nullptr,options,x); }
inline bool MTerrainDraped(const GeoMapf * dem, const GeoMapf * drape, const std::string & options, Model3D * x) { return AddTerrain(dem,drape,options,x); }
inline bool MWater(const GeoMapf * dem, const GeoMapf * w, const std::string & options, Model3D * x)
{
    if(dem == nullptr || w == nullptr || !x->Place(dem)) return false;
    auto o = Opts(options);
    FHMesh3D m;
    std::string err;
    if(!fh3d::WaterMesh(dem,w,Text(o,"level","false") == "true",Num(o,"min",0.05),x->fr,fh3d::StepFor(dem,Num(o,"max_cells",1e6)),m,err)) { ScriptSetException(err); return false; }
    float c[4];
    if(Color(Text(o,"color",""),c)) { m.base[0] = c[0]; m.base[1] = c[1]; m.base[2] = c[2]; }
    m.base[3] = (float)(Num(o,"opacity",m.base[3]));
    if(!m.index.empty()) x->m.meshes.push_back(std::move(m));
    return true;
}
inline bool MBuildings(const ShapeFile * b, const GeoMapf * dem, const std::string & options, Model3D * x)
{
    if(b == nullptr || dem == nullptr || !x->Place(dem)) return false;
    auto o = Opts(options);
    bool warped = false;
    ShapeFile * bw = fhgis::LikeMap(const_cast<ShapeFile *>(b),dem,warped);
    size_t n = 0;
    FHMesh3D m = fh3d::Buildings(bw,dem,x->fr,Text(o,"height","height"),Num(o,"default",8.0),n);
    fhgis::Free(bw,warped);
    if(!m.index.empty()) x->m.meshes.push_back(std::move(m));
    return n > 0;
}
inline bool MTrees(const ShapeFile * t, const GeoMapf * dem, const std::string & options, Model3D * x)
{
    if(t == nullptr || dem == nullptr || !x->Place(dem)) return false;
    auto o = Opts(options);
    size_t n = 0;
    FHMesh3D m = fh3d::TreesMesh(fh3d::TreesOfPoints(const_cast<ShapeFile *>(t),dem,Text(o,"attribute","height"),Num(o,"height",12.0)),dem,x->fr,(size_t)(Num(o,"max",20000)),n);
    if(!m.index.empty()) x->m.meshes.push_back(std::move(m));
    return n > 0;
}
inline bool MTreeCover(const GeoMapf * cover, const GeoMapf * dem, const std::string & options, Model3D * x)
{
    if(cover == nullptr || dem == nullptr || !x->Place(dem)) return false;
    if(cover->nrRows() != dem->nrRows() || cover->nrCols() != dem->nrCols()) { ScriptSetException("The tree cover needs the grid of the elevation"); return false; }
    auto o = Opts(options);
    size_t n = 0;
    FHMesh3D m = fh3d::TreesMesh(fh3d::TreesOfCover(cover,dem,x->fr,Num(o,"spacing",10.0),Num(o,"height",12.0)),dem,x->fr,(size_t)(Num(o,"max",20000)),n);
    if(!m.index.empty()) x->m.meshes.push_back(std::move(m));
    return n > 0;
}
inline bool MIsosurface(const FHScriptField3D * f, double value, const std::string & options, Model3D * x)
{
    if(f == nullptr || f->values.empty()) { ScriptSetException("An empty field"); return false; }
    if(!x->framed) { x->fr = FrameOf(*f,x->ex); x->m.geo = x->fr.g; x->framed = true; }
    auto o = Opts(options);
    FHMesh3D m = Isosurface(*f,value,x->fr);
    if(m.index.empty()) return false;
    float c[4] = {0.89f,0.34f,0.18f,1.0f};
    Color(Text(o,"color",""),c);
    m.base[0] = c[0]; m.base[1] = c[1]; m.base[2] = c[2];
    m.base[3] = (float)(Num(o,"opacity",1.0));
    m.blend = m.base[3] < 1.0f;
    m.double_sided = true;
    m.name = Text(o,"name","isosurface " + std::to_string(value));
    x->m.meshes.push_back(std::move(m));
    return true;
}
inline bool MSave(const std::string & file, Model3D * x)
{
    std::string err;
    if(!FHWriteGltf(x->m,fhgisapi::ScriptPath(file),err)) { ScriptSetException(err); return false; }
    return true;
}
inline int MMeshes(Model3D * x) { return (int)(x->m.meshes.size()); }
inline int MTriangles(Model3D * x) { size_t n = 0; for(const FHMesh3D & m : x->m.meshes) n += m.index.size() / 3; return (int)(n); }
inline GeoMapf * Surface(Model3D * x, const GeoMapf * ref, double cs, bool lowest)
{
    if(!x->framed) { ScriptSetException("The model is empty"); return nullptr; }
    GeoMapf * top = nullptr, * bot = nullptr;
    size_t hit = 0;
    std::string err;
    if(!fh3d::Surfaces(fh3d::Triangles(x->m),x->m.geo,ref,cs,top,bot,hit,err)) { ScriptSetException(err); return nullptr; }
    if(lowest) { delete top; return bot; }
    delete bot;
    return top;
}
inline GeoMapf * MSurfaceRef(const GeoMapf * ref, Model3D * x) { return Surface(x,ref,0,false); }
inline GeoMapf * MSurfaceCell(double cs, Model3D * x) { return Surface(x,nullptr,cs,false); }
inline GeoMapf * MBaseRef(const GeoMapf * ref, Model3D * x) { return Surface(x,ref,0,true); }

inline Model3D * Load(const std::string & file, const std::string & options)
{
    std::vector<FHTriangle3D> tris;
    FHGeoRef3D g;
    std::string err;
    if(!FHReadGltf(fhgisapi::ScriptPath(file),tris,g,err)) { ScriptSetException(err); return nullptr; }
    auto o = Opts(options);
    if(!g.known)
    {
        g.x0 = Num(o,"origin_x",0); g.y0 = Num(o,"origin_y",0); g.z0 = Num(o,"origin_z",0);
        std::string crs = Text(o,"crs","");
        g.crs = crs.empty()? std::string() : GeoProjection::FromString(crs).GetWKT();
        GeoProjection p = GeoProjection::FromString(g.crs);
        g.geographic = p.IsValid() && !p.IsGeneric() && !p.IsProjected();
        g.mx = g.geographic? 111320.0 * std::cos(g.y0 * 3.14159265358979 / 180.0) : 1.0;
        g.my = g.geographic? 110540.0 : 1.0;
        g.exaggeration = 1.0;
        g.known = true;
    }
    Model3D * x = new Model3D();
    x->m.geo = g;
    x->fr.g = g;
    x->ex = g.exaggeration;
    x->framed = true;
    FHMesh3D m;
    m.name = "model";
    m.base[0] = m.base[1] = m.base[2] = 0.8f;
    m.double_sided = true;
    for(const FHTriangle3D & t : tris)
    {
        uint32_t o0 = (uint32_t)(m.pos.size() / 3);
        m.pos.insert(m.pos.end(),t.p,t.p + 9);
        m.index.insert(m.index.end(),{o0,o0 + 1,o0 + 2});
    }
    fh3d::Normals(m);
    x->m.meshes.push_back(std::move(m));
    return x;
}

// isosurfaces of a field into a file (colors from blue to red over the values)
inline bool Field3DIsosurfaces(const FHScriptField3D * f, const CScriptArray * values, const std::string & file, const std::string & options)
{
    if(f == nullptr || values == nullptr || values->GetSize() == 0) { ScriptSetException("A field and values"); return false; }
    auto o = Opts(options);
    Model3D x;
    x.ex = Num(o,"exaggeration",1.0);
    size_t n = values->GetSize();
    for(asUINT i = 0; i < n; i++)
    {
        double v = *(const double *)(values->At(i));
        float c[4];
        fh3d::Ramp(n > 1? (double)(i) / (n - 1) : 1.0,false,c);
        char hex[16];
        std::snprintf(hex,sizeof(hex),"#%02x%02x%02x",(int)(c[0] * 255),(int)(c[1] * 255),(int)(c[2] * 255));
        MIsosurface(f,v,"color=" + std::string(hex) + "; opacity=" + std::to_string(Num(o,"opacity",i + 1 < n? 0.45 : 0.8)),&x);
    }
    if(x.m.meshes.empty()) { ScriptSetException("The field does not reach any of the values"); return false; }
    return MSave(file,&x);
}

} // namespace fh3ds

inline void FHRegisterModel3DScripting(asIScriptEngine * engine, const FHScriptReg & reg)
{
    using namespace fh3ds;
    int r = engine->RegisterObjectType("Model3D",0,asOBJ_REF); assert(r >= 0);
    r = engine->RegisterObjectBehaviour("Model3D",asBEHAVE_ADDREF,"void f()",FH_SCRIPT_METHOD(Model3D,AddRef)); assert(r >= 0);
    r = engine->RegisterObjectBehaviour("Model3D",asBEHAVE_RELEASE,"void f()",FH_SCRIPT_METHOD(Model3D,Release)); assert(r >= 0);
    auto m = [&](const char * decl, const asSFuncPtr & f) { int q = engine->RegisterObjectMethod("Model3D",decl,f,FH_SCRIPT_CONV_OBJLAST); assert(q >= 0); (void)(q); };
    m("bool AddTerrain(const Map &in dem, const string &in options = \"\")",FH_SCRIPT_PTR_OBJLAST(MTerrain));
    m("bool AddTerrainDraped(const Map &in dem, const Map &in drape, const string &in options = \"\")",FH_SCRIPT_PTR_OBJLAST(MTerrainDraped));
    m("bool AddWater(const Map &in dem, const Map &in water, const string &in options = \"\")",FH_SCRIPT_PTR_OBJLAST(MWater));
    m("bool AddBuildings(const Shapes &in buildings, const Map &in dem, const string &in options = \"\")",FH_SCRIPT_PTR_OBJLAST(MBuildings));
    m("bool AddTrees(const Shapes &in trees, const Map &in dem, const string &in options = \"\")",FH_SCRIPT_PTR_OBJLAST(MTrees));
    m("bool AddTreeCover(const Map &in cover, const Map &in dem, const string &in options = \"\")",FH_SCRIPT_PTR_OBJLAST(MTreeCover));
    m("bool AddIsosurface(const Field3D &in field, double value, const string &in options = \"\")",FH_SCRIPT_PTR_OBJLAST(MIsosurface));
    m("bool Save(const string &in file)",FH_SCRIPT_PTR_OBJLAST(MSave));
    m("int Meshes()",FH_SCRIPT_PTR_OBJLAST(MMeshes));
    m("int Triangles()",FH_SCRIPT_PTR_OBJLAST(MTriangles));
    m("Map@+ Surface(const Map &in reference)",FH_SCRIPT_PTR_OBJLAST(MSurfaceRef));
    m("Map@+ Surface(double cell_size)",FH_SCRIPT_PTR_OBJLAST(MSurfaceCell));
    m("Map@+ Base(const Map &in reference)",FH_SCRIPT_PTR_OBJLAST(MBaseRef));
    const char * c = "3D";
    reg("Model3D@ Model3DNew(double exaggeration = 1)",FH_SCRIPT_PTR_FUNCTION(New),c,"A 3D model to build part by part and save as glTF (.glb, .gltf): m.AddTerrain(dem, \"image=photo.tif; max_cells=1000000\"), m.AddTerrainDraped(dem, map), m.AddWater(dem, depth, \"min=0.05; level=false; color=#1f73cc; opacity=0.65\"), m.AddBuildings(polygons, dem, \"height=height; default=8\"), m.AddTrees(points, dem, \"height=12; attribute=height\"), m.AddTreeCover(cover, dem, \"spacing=10; height=12\"), m.AddIsosurface(field, value, \"color=#e4572e; opacity=0.6\"), m.Save(file), m.Surface(reference) (the highest surface as a map), m.Base(reference), m.Meshes(), m.Triangles().");
    reg("Model3D@ Model3DLoad(const string &in file, const string &in options = \"\")",FH_SCRIPT_PTR_FUNCTION(Load),c,"A glTF model (.glb, .gltf). A model of another program is placed with origin_x=; origin_y=; origin_z=; crs=EPSG:xxxx (metres, y up); one made here knows its place. Its Surface gives a surface model on a grid.");
    reg("bool Field3DIsosurfaces(const Field3D &in field, const array<double> &in values, const string &in file, const string &in options = \"\")",FH_SCRIPT_PTR_FUNCTION(Field3DIsosurfaces),c,"The surfaces where a 3D field has values (isosurfaces, marching tetrahedra) into a glTF file, colored from blue to red, the inner ones transparent. Options: exaggeration=; opacity=.");
}

#endif // FH3DSCRIPT_H
