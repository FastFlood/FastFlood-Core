// Structures as tools (model/structures/structures.h): levees, walls, buildings, bridges and imported 3D objects in a
// vector layer of structures; what of them blocks the flow (StructuresToBarriers, StructuresToElevation), their loads
// from the results of a run (StructureLoads) and their 3D model (StructureModel). Imported objects are read from glTF
// (tinygltf, fhmodel3d.cpp) or Wavefront OBJ (tinyobjloader).
//
// The layer of structures: lines (levee, wall, bridge), polygons (building) and points (object) with the attributes
// kind, name, height, width, crest, slope, deck_bottom, deck_thickness, deck_width, pier_spacing, pier_size,
// pier_round, and for objects file, rotation (degrees clockwise from north), scale and z_up (1: the file has z up; else
// y up, as glTF).

#define TINYOBJLOADER_IMPLEMENTATION
// (third-party code: its fast float parser calls a function that is not constexpr from a constexpr one, which newer GCC
// warns about; harmless at run time)
#if defined(__GNUC__) && !defined(__clang__) && __GNUC__ >= 14
    #pragma GCC diagnostic push
    #pragma GCC diagnostic ignored "-Winvalid-constexpr"
#endif
#include "../external/tinyobjloader/tiny_obj_loader.h"
#if defined(__GNUC__) && !defined(__clang__) && __GNUC__ >= 14
    #pragma GCC diagnostic pop
#endif

#include "../common/registry/toolregistry.h"
#include "../model/structures/structures.h"
#include "../algorithms/rasteralgorithms/rasterize.h"
#include "../io/iogdalshape.h"
#include "../io/iogdal.h"
#include "../algorithms/animation/animation.h"
#include "fhmodel3d.h"
#include "fhmodelpieces.h"
#include "fhstructuretools.h"
#include <fstream>
#include <filesystem>
#include <sstream>

// (M_PI is not in standard C++: strict compilers, MinGW with -std=c++20, leave it out of <cmath>)
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

using namespace fhgis;
using namespace fhstruct;

// --- reading 3D objects ---------------------------------------------------------------------------------------------

bool FHReadObjectMesh(const std::string & path, bool z_up, Mesh & m, std::string & err)
{
    m = Mesh();
    std::string ext = std::filesystem::path(path).extension().string();
    for(char & c : ext) c = (char)(std::tolower((unsigned char)(c)));
    std::vector<std::array<float,9>> tris;
    if(ext == ".obj")
    {
        tinyobj::ObjReaderConfig cfg;
        cfg.triangulate = true;
        cfg.vertex_color = false;
        tinyobj::ObjReader rd;
        if(!rd.ParseFromFile(path,cfg)) { err = rd.Error().empty()? "Could not read " + path : rd.Error(); return false; }
        const auto & at = rd.GetAttrib();
        for(const auto & sh : rd.GetShapes())
        {
            size_t off = 0;
            for(size_t f = 0; f < sh.mesh.num_face_vertices.size(); f++)
            {
                int nv = sh.mesh.num_face_vertices[f];
                if(nv == 3)
                {
                    std::array<float,9> t{};
                    for(int k = 0; k < 3; k++)
                    {
                        int vi = sh.mesh.indices[off + (size_t)(k)].vertex_index;
                        for(int d = 0; d < 3; d++) t[(size_t)(3 * k + d)] = at.vertices[(size_t)(3 * vi + d)];
                    }
                    tris.push_back(t);
                }
                off += (size_t)(nv);
            }
        }
    }else if(ext == ".glb" || ext == ".gltf")
    {
        std::vector<FHTriangle3D> t;
        FHGeoRef3D geo;
        if(!FHReadGltf(path,t,geo,err)) return false;
        for(const FHTriangle3D & q : t) { std::array<float,9> a; std::copy(q.p,q.p + 9,a.begin()); tris.push_back(a); }
    }else
    {
        err = "3D objects are read from .obj, .glb or .gltf files";
        return false;
    }
    if(tris.empty()) { err = "No triangles in " + path; return false; }
    // to x east, y north, z up: y up files have x right, y up, z towards the viewer, so north is -z
    for(const auto & t : tris)
    {
        int idx[3];
        for(int k = 0; k < 3; k++)
        {
            double x = t[(size_t)(3 * k)], y = t[(size_t)(3 * k + 1)], z = t[(size_t)(3 * k + 2)];
            idx[k] = z_up? m.V({x,y,z}) : m.V({x,-z,y});
        }
        m.Tri(idx[0],idx[1],idx[2],0);
    }
    m.faces.push_back({"object",2.0});
    return true;
}

// --- the frame: the structures in meters around the elevation --------------------------------------------------------

namespace
{
struct Frame
{
    const GeoMapf * dem = nullptr;
    bool geo = false;
    double lon0 = 0, lat0 = 0, kx = 1, ky = 1;
    double cx = 1, cy = 1;           // cell size (m)
    void Init(const GeoMapf * d)
    {
        dem = d;
        geo = Geographic(d);
        lon0 = d->west() + 0.5 * d->nrCols() * d->cellSizeX();
        lat0 = d->north() + 0.5 * d->nrRows() * d->cellSizeY();
        kx = geo? 111320.0 * std::cos(lat0 * M_PI / 180.0) : 1.0; ky = geo? 110540.0 : 1.0;
        cx = std::fabs(d->cellSizeX()) * kx; cy = std::fabs(d->cellSizeY()) * ky;
    }
    // map coordinates (of the elevation) to meters and back
    void ToM(double x, double y, double & mx, double & my) const { mx = geo? (x - lon0) * kx : x; my = geo? (y - lat0) * ky : y; }
    void ToMap(double mx, double my, double & x, double & y) const { x = geo? lon0 + mx / kx : mx; y = geo? lat0 + my / ky : my; }
    // the value of a map on the grid of the elevation at a place in meters (bilinear over the cells with values)
    double At(const GeoMapf * m, double mx, double my, bool & ok) const
    {
        double x, y;
        ToMap(mx,my,x,y);
        double cf = (x - m->west()) / m->cellSizeX() - 0.5, rf = (y - m->north()) / m->cellSizeY() - 0.5;
        int c0 = (int)(std::floor(cf)), r0 = (int)(std::floor(rf));
        double fx = cf - c0, fy = rf - r0, v = 0, w = 0;
        for(int a = 0; a < 2; a++) for(int b = 0; b < 2; b++)
        {
            int r = std::clamp(r0 + a,0,m->nrRows() - 1), c = std::clamp(c0 + b,0,m->nrCols() - 1);
            float q = m->data[r][c];
            if(IsMV(q)) continue;
            double wt = (a? fy : 1.0 - fy) * (b? fx : 1.0 - fx) + 1e-9;
            v += wt * q; w += wt;
        }
        ok = w > 0.0 && rf > -1.0 && cf > -1.0 && rf < m->nrRows() && cf < m->nrCols();
        return w > 0.0? v / w : 0.0;
    }
    Ground GroundFn() const
    {
        const Frame f = *this;
        return [f](double x, double y) { bool ok; double v = f.At(f.dem,x,y,ok); return ok? v : 0.0; };
    }
};

std::string AttrText(ShapeLayer * l, const char * name, int fi, const std::string & def = "")
{
    int i = l->GetAttributeIndex(name);
    if(i < 0) return def;
    std::string v = l->GetAttributeValue(i,fi);
    return v.empty()? def : v;
}
}

std::vector<Structure> FHStructuresOf(ShapeFile * shapes, const GeoMapf * dem, std::string & err, std::vector<std::string> * warnings)
{
    std::vector<Structure> out;
    Frame fr;
    fr.Init(dem);
    bool warped = false;
    ShapeFile * s = LikeMap(shapes,dem,warped);
    Ground g = fr.GroundFn();
    for(int li = 0; li < s->GetLayerCount(); li++)
    {
        ShapeLayer * l = s->GetLayer(li);
        for(int fi = 0; fi < l->GetFeatureCount(); fi++)
        {
            Feature * f = l->GetFeature(fi);
            if(f == nullptr) continue;
            Structure st;
            std::vector<Path> lines;
            std::vector<Poly> polys;
            FeatureLines(f,lines);
            FeaturePolys(f,polys);
            std::string kind = AttrText(l,"kind",fi);
            if(kind.empty()) kind = !polys.empty()? "building" : !lines.empty()? "wall" : "object";
            st.kind = KindOf(kind);
            st.name = AttrText(l,"name",fi,std::string(KindName(st.kind)) + " " + std::to_string(fi + 1));
            st.height = Attribute(l,"height",fi,st.kind == Kind::Building? 6.0 : st.kind == Kind::Levee? 3.0 : 2.0);
            st.width = Attribute(l,"width",fi,0.3);
            st.crest = Attribute(l,"crest",fi,3.0);
            st.slope = Attribute(l,"slope",fi,2.0);
            st.deck_bottom = Attribute(l,"deck_bottom",fi,5.0);
            st.deck_thickness = Attribute(l,"deck_thickness",fi,1.2);
            st.deck_width = Attribute(l,"deck_width",fi,8.0);
            st.pier_spacing = Attribute(l,"pier_spacing",fi,30.0);
            st.pier_size = Attribute(l,"pier_size",fi,1.5);
            st.pier_round = Attribute(l,"pier_round",fi,1.0) > 0.5;
            auto add_path = [&](const Path & p)
            {
                for(const XY & q : p) { double x, y; fr.ToM(q.first,q.second,x,y); st.pts.push_back({x,y}); }
            };
            if(st.kind == Kind::Building)
            {
                if(polys.empty()) { if(warnings) warnings->push_back(st.name + ": a building needs a polygon"); continue; }
                for(const Poly & q : polys) { Structure b = st; b.pts.clear(); st.pts.clear(); add_path(q.outer); b.pts = st.pts; out.push_back(b); }
                continue;
            }
            if(st.kind == Kind::Object)
            {
                double px = 0, py = 0;
                bool have = false;
                for(int k = 0; k < f->GetShapeCount() && !have; k++)
                {
                    LSMShape * sh = f->GetShape(k);
                    if(sh == nullptr) continue;
                    BoundingBox bb = sh->GetBoundingBox();
                    fr.ToM(0.5 * (bb.GetMinX() + bb.GetMaxX()),0.5 * (bb.GetMinY() + bb.GetMaxY()),px,py);
                    have = true;
                }
                std::string file = AttrText(l,"file",fi);
                if(!have || file.empty()) { if(warnings) warnings->push_back(st.name + ": an object needs a point and a file"); continue; }
                Mesh o;
                std::string e;
                if(!FHReadObjectMesh(file,Attribute(l,"z_up",fi,0.0) > 0.5,o,e)) { if(warnings) warnings->push_back(st.name + ": " + e); continue; }
                double rot = Attribute(l,"rotation",fi,0.0) * M_PI / 180.0, sc = Attribute(l,"scale",fi,1.0);
                // the object: its middle at the point, its lowest point on the ground there, turned clockwise
                double x0 = 1e300, x1 = -1e300, y0 = 1e300, y1 = -1e300, z0 = 1e300;
                for(const P3 & p : o.v) { x0 = std::min(x0,p.x); x1 = std::max(x1,p.x); y0 = std::min(y0,p.y); y1 = std::max(y1,p.y); z0 = std::min(z0,p.z); }
                double mx = 0.5 * (x0 + x1), my = 0.5 * (y0 + y1), gz = g(px,py);
                double ca = std::cos(rot), sa = std::sin(rot);
                for(P3 & p : o.v)
                {
                    double x = (p.x - mx) * sc, y = (p.y - my) * sc;
                    p = {px + x * ca + y * sa,py - x * sa + y * ca,gz + (p.z - z0) * sc};
                }
                st.object = o;
                st.pts = {{px,py}};
                out.push_back(st);
                continue;
            }
            if(lines.empty())
            {
                // a polygon given as a levee or wall: its outline
                if(!polys.empty()) { Path p = polys[0].outer; if(!p.empty()) p.push_back(p.front()); lines.push_back(p); }
                else { if(warnings) warnings->push_back(st.name + ": needs a line"); continue; }
            }
            for(const Path & p : lines) { Structure b = st; st.pts.clear(); add_path(p); b.pts = st.pts; out.push_back(b); }
        }
    }
    Free(s,warped);
    if(out.empty()) err = "No structures in the layer (lines: levee, wall, bridge; polygons: building; points with a file: object)";
    return out;
}

// the barriers of structures as shapes in the coordinates of the elevation (height above the ground)
ShapeFile * FHStructureBarriers(const std::vector<Structure> & ss, const GeoMapf * dem)
{
    Frame fr;
    fr.Init(dem);
    Ground g = fr.GroundFn();
    ShapeLayer * l = nullptr;
    ShapeFile * out = NewLayer(dem->projectionstring(),{"height"},l);
    l->AddAttribute("name",ATTRIBUTE_TYPE_STRING);
    for(const Structure & s : ss)
    {
        for(const Barrier & b : Barriers(s,g))
        {
            Path p;
            for(const auto & q : b.pts) { double x, y; fr.ToMap(q.first,q.second,x,y); p.push_back({x,y}); }
            int fi = b.polygon? AddPolygon(l,Poly{p,{}}) : AddLine(l,p);
            l->SetFeatureAttribute(fi,"height",b.height);
            l->SetFeatureAttribute(fi,"name",b.name);
        }
    }
    return out;
}

// --- the fields of a run ---------------------------------------------------------------------------------------------

namespace
{
// the wind layers of a run: speed or components per height (FastWind: <base>_vx_<h>m, <base>_vy_<h>m; the wind field
// tool: u_<h>m, v_<h>m), from files in a folder
struct WindLayers
{
    std::vector<double> z;
    std::vector<std::shared_ptr<GeoMapf>> u, v;
    bool Load(const std::string & folder, std::string & err)
    {
        std::map<double,std::pair<std::string,std::string>> f;
        std::error_code ec;
        for(const auto & e : std::filesystem::directory_iterator(folder,ec))
        {
            std::string n = e.path().filename().string(), low = n;
            for(char & c : low) c = (char)(std::tolower((unsigned char)(c)));
            if(e.path().extension() != ".tif") continue;
            auto height = [&](size_t at) { return std::atof(low.c_str() + at); };
            size_t p;
            if((p = low.find("_vx_")) != std::string::npos) f[height(p + 4)].first = e.path().string();
            else if((p = low.find("_vy_")) != std::string::npos) f[height(p + 4)].second = e.path().string();
            else if(low.rfind("u_",0) == 0) f[height(2)].first = e.path().string();
            else if(low.rfind("v_",0) == 0) f[height(2)].second = e.path().string();
        }
        for(auto & kv : f)
        {
            if(kv.second.first.empty() || kv.second.second.empty() || kv.first <= 0.0) continue;
            std::shared_ptr<GeoMapf> a(readRaster(kv.second.first)), b(readRaster(kv.second.second));
            if(!a || !b) continue;
            z.push_back(kv.first); u.push_back(a); v.push_back(b);
        }
        if(z.empty()) { err = "No wind layers (_vx_<h>m and _vy_<h>m, or u_<h>m and v_<h>m) in " + folder; return false; }
        return true;
    }
};

std::string Num(double v, int d = 1) { std::ostringstream o; o.setf(std::ios::fixed); o.precision(d); o << v; return o.str(); }

// a face of the mesh as a panel for the map: its triangles' outline seen from above (vertical faces: a strip along
// their base, as wide as a tenth of their height, at least 0.3 m)
Poly FacePanel(const Mesh & m, int face)
{
    double x0 = 1e300, x1 = -1e300, y0 = 1e300, y1 = -1e300;
    P3 nsum{0,0,0};
    std::vector<P3> pts;
    for(size_t ti = 0; ti < m.t.size(); ti++)
    {
        if(m.face[ti] != face) continue;
        nsum = nsum + m.Normal((int)(ti)) * m.Area((int)(ti));
        for(int k = 0; k < 3; k++) pts.push_back(m.v[(size_t)(m.t[ti][k])]);
    }
    Poly q;
    if(pts.empty()) return q;
    double hn = std::hypot(nsum.x,nsum.y), ln = Len(nsum);
    if(ln > 0 && hn / ln > 0.7)
    {
        // along the face: the extent of its points across its normal
        double nx = nsum.x / hn, ny = nsum.y / hn, tx = -ny, ty = nx;
        double a = 1e300, b = -1e300, off = 0, zmin = 1e300, zmax = -1e300;
        for(const P3 & p : pts) { double s = p.x * tx + p.y * ty; a = std::min(a,s); b = std::max(b,s); off += p.x * nx + p.y * ny; zmin = std::min(zmin,p.z); zmax = std::max(zmax,p.z); }
        off /= pts.size();
        double w = std::max(0.3,0.1 * (zmax - zmin));
        auto P = [&](double s, double o) { return XY(s * tx + o * nx,s * ty + o * ny); };
        q.outer = {P(a,off),P(b,off),P(b,off + w),P(a,off + w)};
        return q;
    }
    for(const P3 & p : pts) { x0 = std::min(x0,p.x); x1 = std::max(x1,p.x); y0 = std::min(y0,p.y); y1 = std::max(y1,p.y); }
    q.outer = {{x0,y0},{x1,y0},{x1,y1},{x0,y1}};
    return q;
}
}

// --- the tools -------------------------------------------------------------------------------------------------------

void FHRegisterStructureTools()
{
    const std::string cs = "Hazard models/Structures";

    Add("StructuresToBarriers","Structures to barriers",cs,"What of the structures in a layer blocks the flow, as barriers for the hazard models (the -barriers option of FastFlood, FastSlide, FastWind and FastTsunami: lines and polygons with their height above the ground). Levees and walls along their line, buildings over their outline, bridges with their piers only (a short line across the deck for each; the deck is above the flow), imported objects with the parts that stand on the ground. Give file to write a GeoJSON for a run.",
        {"structures","barriers","levee","wall","bridge","pier","building","obstacle","dike","embankment"},
        {ParamData("structures","The structures (lines, polygons, points with a 3D file)","Shapes"),ParamData("dem","The elevation","Map"),ParamFile("file","A GeoJSON file to write (optional)","geojson",true)},
        {ToolOutput("barriers","Shapes","The barriers (height above the ground)")},
        [](ToolContext & ctx)
        {
            ShapeFile * s = NeedShapes(ctx,"structures","structures");
            GeoMapf * dem = s? NeedMap(ctx,"dem","elevation") : nullptr;
            if(dem == nullptr) return false;
            std::vector<std::string> warn;
            std::vector<Structure> ss = FHStructuresOf(s,dem,ctx.error,&warn);
            if(ss.empty()) return false;
            ShapeFile * b = FHStructureBarriers(ss,dem);
            std::string file = ctx.args.GetText("file","");
            if(!file.empty())
            {
                std::error_code ec;
                std::filesystem::remove(file,ec);
                std::unique_ptr<ShapeFile,void(*)(ShapeFile *)> w(VectorWarp(b,GeoProjection::GetFromEPSG(4326)),[](ShapeFile * f) { if(f) { f->Destroy(); delete f; } });
                SaveVector(w? w.get() : b,file,"GeoJSON",false);
            }
            ctx.result_text = std::to_string(b->GetShapeCount()) + " barriers from " + std::to_string(ss.size()) + " structures";
            for(const std::string & w : warn) ctx.result_text += "\n" + w;
            ctx.Output(b,"barriers","Barriers of the structures","StructuresToBarriers");
            return true;
        });

    Add("StructuresToElevation","Structures on the elevation",cs,"The elevation with the structures that block the flow raised on it (as the hazard models do with barriers): levees and walls along their line (every cell the line crosses), buildings over their outline, the piers of bridges (not the deck), the parts of imported objects that stand on the ground. For the dynamic models and tools that take an elevation map.",
        {"structures","burn","elevation","levee","wall","bridge","building","dem","obstacle"},
        {ParamData("structures","The structures","Shapes"),ParamData("dem","The elevation","Map")},
        {ToolOutput("elevation","Map","Elevation with the structures (m)")},
        [](ToolContext & ctx)
        {
            ShapeFile * s = NeedShapes(ctx,"structures","structures");
            GeoMapf * dem = s? NeedMap(ctx,"dem","elevation") : nullptr;
            if(dem == nullptr) return false;
            std::vector<Structure> ss = FHStructuresOf(s,dem,ctx.error,nullptr);
            if(ss.empty()) return false;
            ShapeFile * b = FHStructureBarriers(ss,dem);
            GeoMapf * out = dem->GetCopy();
            Rasterize(out,b,"height",false,0.0,false,false,true);
            size_t n = 0;
            for(int r = 0; r < out->nrRows(); r++) for(int c = 0; c < out->nrCols(); c++) if(!IsMV(out->data[r][c]) && std::fabs(out->data[r][c] - dem->data[r][c]) > 1e-3f) n++;
            b->Destroy(); delete b;
            ctx.result_text = std::to_string(n) + " cells raised by " + std::to_string(ss.size()) + " structures";
            ctx.Output(out,"elevation","Elevation with structures (m)","StructuresToElevation");
            return true;
        });

    Add("StructureLoads","Loads on structures",cs,"Estimated loads of water or wind on the faces of structures, from the results of a run. Water (flood, coastal, tsunami, debris flow): the depth and velocity next to every face (maps of the largest values, or every frame of a dynamic run in its history folder for loads in time): hydrostatic pressure below the surface, the hydrodynamic pressure 0.5 rho Cd u^2 where the flow runs against a face (FEMA P-55, ASCE 7 chapter 5: Cd 2.0 for walls, 1.2 round piers), the uplift of a submerged deck, and per face the impact of one floating object (1000 lb, 0.03 s) as a point load. Wind: the layers of a FastWind run or a wind field (a folder), or a wind speed and direction with a power-law profile; pressure coefficients of a closed building (EN 1991-1-4: +0.8 windward, -0.5 leeward, -0.7 sides and roofs). Per face the force (kN), the largest and mean pressure (kPa), the wetted area; per structure the resultant, the sliding force and the overturning moment about its base. Screening estimates for design, not a structural analysis. Writes a table (CSV) and, with time, the forces of every frame; gltf: the structures as a 3D model colored by the largest pressure.",
        {"loads","forces","pressure","impact","structures","hydrostatic","hydrodynamic","drag","wind load","bridge","pier","levee","building","design","engineering","fema","asce","eurocode"},
        {ParamData("structures","The structures","Shapes"),ParamData("dem","The elevation (of the run)","Map"),
         ParamChoice("load","Load",{"water","wind"},"water"),
         ParamData("depth","Water depth (m; the largest of a run)","Map",true),ParamData("vx","Velocity east (m/s)","Map",true),ParamData("vy","Velocity north (m/s)","Map",true),
         ParamData("speed","Flow speed (m/s; without vx and vy: against every face)","Map",true),
         ParamText("history","A folder of a dynamic run with history.json (frames of depth and velocity): loads in time",""),
         ParamNumber("density","Density of the flow (kg/m3; debris flows 1800 to 2200)",1000.0,900.0,2700.0,"kg/m3"),
         ParamText("wind_folder","A folder with the wind layers of a run (FastWind, WindField)",""),
         ParamNumber("wind_speed","Wind speed at 10 m (m/s; without a folder)",30.0,0.0,120.0,"m/s"),
         ParamNumber("wind_direction","Wind from (degrees from north)",270.0,0.0,360.0),
         ParamNumber("roughness_exponent","Exponent of the wind profile (0.16 open, 0.22 suburbs, 0.3 cities)",0.16,0.05,0.5),
         ParamFile("table","The table of the loads to write (CSV)","csv",true),ParamFile("gltf","A 3D model colored by pressure to write (.glb)","glb;gltf",true)},
        {ToolOutput("faces","Shapes","The faces with their loads")},
        [](ToolContext & ctx)
        {
            ShapeFile * s = NeedShapes(ctx,"structures","structures");
            GeoMapf * dem = s? NeedMap(ctx,"dem","elevation") : nullptr;
            if(dem == nullptr) return false;
            std::vector<std::string> warn;
            std::vector<Structure> ss = FHStructuresOf(s,dem,ctx.error,&warn);
            if(ss.empty()) return false;
            Frame fr;
            fr.Init(dem);
            Ground g = fr.GroundFn();
            bool wind = ctx.args.GetText("load","water") == "wind";
            WaterSettings ws;
            ws.rho = ctx.args.GetNumber("density",1000.0);
            ws.offset = 0.75 * std::max(fr.cx,fr.cy);
            //the meshes, fine enough for the water line and the wind profile
            //(the meshes as built, for the panels on the map and the 3D model, and refined for the loads; the triangles of
            // a refined mesh keep the faces of the mesh they come from)
            std::vector<Mesh> meshes, coarse;
            for(const Structure & st : ss)
            {
                coarse.push_back(Build(st,g));
                double area = 0;
                for(size_t ti = 0; ti < coarse.back().t.size(); ti++) area += coarse.back().Area((int)(ti));
                double len = std::max(std::clamp(0.25 * std::min(fr.cx,fr.cy),0.25,2.0),std::sqrt(2.0 * area / 400000.0));
                meshes.push_back(Refine(coarse.back(),len));
            }
            //the fields: maps of a run, or frames
            std::vector<Series> series(ss.size());
            auto water_of = [&](const GeoMapf * d, const GeoMapf * u, const GeoMapf * v, const GeoMapf * sp) -> WaterField
            {
                return [&fr,d,u,v,sp](double x, double y)
                {
                    WaterSample w;
                    bool ok = false;
                    w.depth = fr.At(d,x,y,ok);
                    if(!ok) return w;
                    w.ok = true;
                    if(u && v) { bool a, b; w.u = fr.At(u,x,y,a); w.v = fr.At(v,x,y,b); }
                    else if(sp)
                    {
                        // a speed without a direction: towards the face, the worst case: given as along the inward normal
                        // by the caller below
                        bool a; w.u = fr.At(sp,x,y,a); w.v = std::nan("");
                    }
                    return w;
                };
            };
            auto run_water = [&](double t, const GeoMapf * d, const GeoMapf * u, const GeoMapf * v, const GeoMapf * sp)
            {
                WaterField wf = water_of(d,u,v,sp);
                for(size_t k = 0; k < ss.size(); k++)
                {
                    Loads L;
                    if(!u && sp)
                    {
                        //the speed against every face: per face, the field with the velocity along its inward normal
                        const Mesh & m = meshes[k];
                        std::vector<FaceLoad> all;
                        L = WaterLoads(m,g,[&](double x, double y) { WaterSample w = wf(x,y); w.u = 0; w.v = 0; return w; },ws);
                        for(size_t fi = 0; fi < m.faces.size(); fi++)
                        {
                            Mesh one;
                            one.faces = m.faces;
                            one.v = m.v;
                            P3 n{0,0,0};
                            for(size_t ti = 0; ti < m.t.size(); ti++) if(m.face[ti] == (int)(fi)) { one.t.push_back(m.t[ti]); one.face.push_back(m.face[ti]); n = n + m.Normal((int)(ti)) * m.Area((int)(ti)); }
                            double hn = std::hypot(n.x,n.y);
                            if(one.t.empty() || hn <= 0.0) continue;
                            Loads lf = WaterLoads(one,g,[&](double x, double y) { WaterSample w = wf(x,y); double sp_ = std::isfinite(w.u)? w.u : 0.0; w.u = -n.x / hn * sp_; w.v = -n.y / hn * sp_; return w; },ws);
                            L.faces[fi] = lf.faces[fi];
                        }
                        double fx = 0, fy = 0, fz = 0;
                        for(const FaceLoad & f : L.faces) { fx += f.fx; fy += f.fy; fz += f.fz; }
                        L.fx = fx; L.fy = fy; L.fz = fz;
                    }else L = WaterLoads(meshes[k],g,wf,ws);
                    series[k].t.push_back(t);
                    series[k].loads.push_back(L);
                }
            };
            std::string history = ctx.args.GetText("history","");
            if(wind)
            {
                std::string folder = ctx.args.GetText("wind_folder","");
                WindField wf;
                WindLayers wl;
                if(!folder.empty())
                {
                    if(!wl.Load(folder,ctx.error)) return false;
                    wf = [&](double x, double y, double z)
                    {
                        // between the layers by height, linear; below the lowest: the lowest
                        size_t i = 0;
                        while(i + 1 < wl.z.size() && wl.z[i + 1] < z) i++;
                        size_t j = std::min(i + 1,wl.z.size() - 1);
                        double f = j == i || z <= wl.z[i]? 0.0 : std::clamp((z - wl.z[i]) / (wl.z[j] - wl.z[i]),0.0,1.0);
                        bool a, b, c, d;
                        double u = (1 - f) * fr.At(wl.u[i].get(),x,y,a) + f * fr.At(wl.u[j].get(),x,y,c);
                        double v = (1 - f) * fr.At(wl.v[i].get(),x,y,b) + f * fr.At(wl.v[j].get(),x,y,d);
                        return WindSample{u,v,0.0,a && b};
                    };
                }else wf = PowerLawWind(ctx.args.GetNumber("wind_speed",30.0),ctx.args.GetNumber("wind_direction",270.0),ctx.args.GetNumber("roughness_exponent",0.16));
                for(size_t k = 0; k < ss.size(); k++) { series[k].t.push_back(0.0); series[k].loads.push_back(WindLoads(meshes[k],g,wf,1.225,0.75 * std::max(fr.cx,fr.cy))); }
            }else if(!history.empty())
            {
                //the frames of a dynamic run: the layers with depth and velocity
                std::ifstream h((std::filesystem::path(history) / "history.json").string());
                if(!h) { ctx.error = "No history.json in " + history; return false; }
                nlohmann::json j;
                try { j = nlohmann::json::parse(h); } catch(...) { ctx.error = "history.json can not be read"; return false; }
                std::vector<std::string> maps = j.value("maps",std::vector<std::string>());
                auto find = [&](std::initializer_list<const char *> keys)
                {
                    for(size_t i = 0; i < maps.size(); i++)
                    {
                        std::string l = maps[i];
                        for(char & c : l) c = (char)(std::tolower((unsigned char)(c)));
                        for(const char * k : keys) if(l.find(k) != std::string::npos) return (int)(i);
                    }
                    return -1;
                };
                int id = find({"depth","height","water"}), iu = find({"vx","velocity x","u "}), iv = find({"vy","velocity y","v "}), is = find({"speed","velocity"});
                if(id < 0) { ctx.error = "The history has no layer of the water depth (" + std::to_string(maps.size()) + " layers)"; return false; }
                std::vector<double> times = j.value("times",std::vector<double>());
                auto frames = j["frames"];
                for(size_t f = 0; f < times.size() && f < frames.size(); f++)
                {
                    auto file = [&](int i) -> std::shared_ptr<GeoMapf> { if(i < 0) return nullptr; std::string n = frames[f][(size_t)(i)].get<std::string>(); if(n.empty()) return nullptr; return std::shared_ptr<GeoMapf>(readRaster((std::filesystem::path(history) / n).string())); };
                    auto d = file(id), u = iu >= 0 && iv >= 0? file(iu) : nullptr, v = iu >= 0 && iv >= 0? file(iv) : nullptr, sp = (iu < 0 || iv < 0) && is >= 0? file(is) : nullptr;
                    if(!d) continue;
                    run_water(times[f],d.get(),u.get(),v.get(),sp.get());
                    ctx.Progress((double)(f + 1) / times.size());
                    if(ctx.Cancelled()) break;
                }
                if(series.empty() || series[0].t.empty()) { ctx.error = "No frame of the history could be read"; return false; }
            }else
            {
                GeoMapf * d = NeedMap(ctx,"depth","water depth");
                if(d == nullptr) return false;
                GeoMapf * u = ctx.args.GetData<GeoMapf>("vx"), * v = ctx.args.GetData<GeoMapf>("vy"), * sp = ctx.args.GetData<GeoMapf>("speed");
                if(!(u && v)) { u = v = nullptr; }
                run_water(0.0,d,u,v,sp);
            }
            //the table, the faces and the report
            ShapeLayer * fl = nullptr;
            ShapeFile * faces = NewLayer(dem->projectionstring(),{"force_kN","fx_kN","fy_kN","fz_kN","p_max_kPa","p_mean_kPa","area_m2","loaded_m2","impact_kN","height","base_height"},fl);
            fl->AddAttribute("structure",ATTRIBUTE_TYPE_STRING);
            fl->AddAttribute("face",ATTRIBUTE_TYPE_STRING);
            std::ostringstream csv, tcsv;
            csv << "structure,face,area_m2,loaded_m2,fx_kN,fy_kN,fz_kN,horizontal_kN,p_max_kPa,p_mean_kPa,impact_kN,time_s\n";
            tcsv << "structure,time_s,fx_kN,fy_kN,fz_kN,horizontal_kN,overturning_kNm\n";
            std::string report;
            FHModel3D model;
            double pmax_all = 1e-9;
            std::vector<Loads> peaks;
            for(size_t k = 0; k < ss.size(); k++) { peaks.push_back(series[k].Peak()); for(const FaceLoad & f : peaks.back().faces) pmax_all = std::max(pmax_all,std::fabs(f.p_max)); }
            for(size_t k = 0; k < ss.size(); k++)
            {
                const Loads & P = peaks[k];
                const Mesh & m = coarse[k];
                double tpeak = 0;
                for(size_t i = 0; i < series[k].loads.size(); i++) if(std::fabs(series[k].loads[i].Horizontal() - P.Horizontal()) < 1e-9) tpeak = series[k].t[i];
                for(size_t fi = 0; fi < P.faces.size(); fi++)
                {
                    const FaceLoad & f = P.faces[fi];
                    csv << '"' << ss[k].name << "\",\"" << f.name << "\"," << Num(f.area,2) << "," << Num(f.wetted,2) << "," << Num(f.fx / 1e3,2) << "," << Num(f.fy / 1e3,2) << ","
                        << Num(f.fz / 1e3,2) << "," << Num(f.Horizontal() / 1e3,2) << "," << Num(f.p_max / 1e3,3) << "," << Num(f.p_mean / 1e3,3) << "," << Num(f.impact / 1e3,2) << "," << Num(tpeak,1) << "\n";
                    std::vector<Poly> panels;
                    {
                        Poly q = FacePanel(m,(int)(fi));
                        if(!q.outer.empty()) panels.push_back(q);
                    }
                    //(a face that is not upright: its triangles as seen from above)
                    {
                        P3 ns{0,0,0};
                        for(size_t ti = 0; ti < m.t.size(); ti++) if(m.face[ti] == (int)(fi)) ns = ns + m.Normal((int)(ti)) * m.Area((int)(ti));
                        double hn = std::hypot(ns.x,ns.y), ln = Len(ns);
                        if(!(ln > 0 && hn / ln > 0.7))
                        {
                            panels.clear();
                            for(size_t ti = 0; ti < m.t.size(); ti++)
                            {
                                if(m.face[ti] != (int)(fi)) continue;
                                Poly q;
                                for(int c = 0; c < 3; c++) q.outer.push_back({m.v[(size_t)(m.t[ti][c])].x,m.v[(size_t)(m.t[ti][c])].y});
                                panels.push_back(q);
                            }
                        }
                    }
                    for(Poly & q : panels)
                    {
                    for(XY & p : q.outer) { double x, y; fr.ToMap(p.first,p.second,x,y); p = {x,y}; }
                    int id = AddPolygon(fl,q);
                    double zmin = 1e300, zmax = -1e300, gx = 0, gy = 0;
                    int n = 0;
                    for(size_t ti = 0; ti < m.t.size(); ti++) if(m.face[ti] == (int)(fi)) for(int c = 0; c < 3; c++) { const P3 & p = m.v[(size_t)(m.t[ti][c])]; zmin = std::min(zmin,p.z); zmax = std::max(zmax,p.z); gx += p.x; gy += p.y; n++; }
                    double gz = n > 0? g(gx / n,gy / n) : 0.0;
                    fl->SetFeatureAttribute(id,"force_kN",std::sqrt(f.fx * f.fx + f.fy * f.fy + f.fz * f.fz) / 1e3);
                    fl->SetFeatureAttribute(id,"fx_kN",f.fx / 1e3); fl->SetFeatureAttribute(id,"fy_kN",f.fy / 1e3); fl->SetFeatureAttribute(id,"fz_kN",f.fz / 1e3);
                    fl->SetFeatureAttribute(id,"p_max_kPa",f.p_max / 1e3); fl->SetFeatureAttribute(id,"p_mean_kPa",f.p_mean / 1e3);
                    fl->SetFeatureAttribute(id,"area_m2",f.area); fl->SetFeatureAttribute(id,"loaded_m2",f.wetted); fl->SetFeatureAttribute(id,"impact_kN",f.impact / 1e3);
                    fl->SetFeatureAttribute(id,"height",std::max(0.1,zmax - gz)); fl->SetFeatureAttribute(id,"base_height",std::max(0.0,zmin - gz));
                    fl->SetFeatureAttribute(id,"structure",ss[k].name); fl->SetFeatureAttribute(id,"face",f.name);
                    }
                }
                for(size_t i = 0; i < series[k].loads.size(); i++)
                {
                    const Loads & L = series[k].loads[i];
                    tcsv << '"' << ss[k].name << "\"," << Num(series[k].t[i],1) << "," << Num(L.fx / 1e3,2) << "," << Num(L.fy / 1e3,2) << "," << Num(L.fz / 1e3,2) << ","
                         << Num(L.Horizontal() / 1e3,2) << "," << Num(L.moment / 1e3,2) << "\n";
                }
                report += ss[k].name + ": " + Num(P.Horizontal() / 1e3,1) + " kN horizontal, " + Num(P.fz / 1e3,1) + " kN vertical, overturning " + Num(P.moment / 1e3,1) + " kNm";
                if(series[k].t.size() > 1) report += " (largest at " + Num(tpeak,0) + " s)";
                report += "\n";
                // the 3D model: every vertex colored by the largest pressure of its faces
                FHMesh3D me;
                me.name = ss[k].name;
                me.double_sided = true;
                for(size_t ti = 0; ti < m.t.size(); ti++)
                {
                    double p = std::fabs(P.faces[(size_t)(m.face[ti])].p_max) / pmax_all;
                    float r = (float)(std::clamp(2.0 * p,0.0,1.0)), gg = (float)(std::clamp(2.0 - 2.0 * p,0.0,1.0)) * 0.8f, b = (float)(std::clamp(1.0 - 3.0 * p,0.0,1.0));
                    for(int c = 0; c < 3; c++)
                    {
                        const P3 & v = m.v[(size_t)(m.t[ti][c])];
                        me.pos.insert(me.pos.end(),{(float)(v.x),(float)(v.z),(float)(-v.y)});
                        me.color.insert(me.color.end(),{r,gg,b,1.0f});
                        me.index.push_back((uint32_t)(me.index.size()));
                    }
                }
                model.meshes.push_back(me);
            }
            std::string table = ctx.args.GetText("table","");
            if(!table.empty())
            {
                std::ofstream o(table);
                o << csv.str();
                if(series[0].t.size() > 1)
                {
                    std::string tt = std::filesystem::path(table).replace_extension("").string() + "_time.csv";
                    std::ofstream ot(tt);
                    ot << tcsv.str();
                }
            }
            std::string gl = ctx.args.GetText("gltf","");
            if(!gl.empty())
            {
                std::string e;
                if(!FHWriteGltf(model,gl,e)) warn.push_back(e);
            }
            ctx.result_text = report + "Estimates for screening, not a structural analysis.";
            for(const std::string & w : warn) ctx.result_text += "\n" + w;
            ctx.Output(faces,"faces",wind? "Wind loads on the faces" : "Water loads on the faces","StructureLoads");
            return true;
        });

    Add("StructureModel","Structures as a 3D model",cs,"The structures of a layer as a 3D model (glTF .glb or Wavefront .obj), standing on the elevation: levees with their slopes, walls, buildings, bridges with deck and piers, imported objects at their place. Coordinates in meters around the middle of the elevation (glTF: east, up, south).",
        {"structures","3d","gltf","obj","export","model","bridge","levee","building"},
        {ParamData("structures","The structures","Shapes"),ParamData("dem","The elevation","Map"),ParamFile("file","The file to write (.glb, .gltf or .obj)","glb;gltf;obj",true)},
        {},
        [](ToolContext & ctx)
        {
            ShapeFile * s = NeedShapes(ctx,"structures","structures");
            GeoMapf * dem = s? NeedMap(ctx,"dem","elevation") : nullptr;
            if(dem == nullptr) return false;
            std::string file = ctx.args.GetText("file","");
            if(file.empty()) { ctx.error = "Give the file to write"; return false; }
            std::vector<Structure> ss = FHStructuresOf(s,dem,ctx.error,nullptr);
            if(ss.empty()) return false;
            Frame fr;
            fr.Init(dem);
            Ground g = fr.GroundFn();
            Mesh all;
            for(const Structure & st : ss) all.Append(Build(st,g));
            if(!FHWriteObjectMesh(all,file,ctx.error)) return false;
            ctx.result_text = std::to_string(all.t.size()) + " triangles of " + std::to_string(ss.size()) + " structures in " + file;
            return true;
        });
}

bool FHWriteObjectMesh(const Mesh & m, const std::string & file, std::string & err)
{
    std::string ext = std::filesystem::path(file).extension().string();
    for(char & c : ext) c = (char)(std::tolower((unsigned char)(c)));
    if(ext == ".obj")
    {
        std::ofstream o(file);
        if(!o) { err = "Could not write " + file; return false; }
        o << "# FastHazard structures (x east, y up, z south; meters)\n";
        for(const P3 & p : m.v) o << "v " << p.x << " " << p.z << " " << -p.y << "\n";
        int cur = -1;
        for(size_t i = 0; i < m.t.size(); i++)
        {
            if(m.face[i] != cur) { cur = m.face[i]; std::string n = m.faces[(size_t)(cur)].name; for(char & c : n) if(c == ' ') c = '_'; o << "g " << n << "\n"; }
            o << "f " << m.t[i][0] + 1 << " " << m.t[i][1] + 1 << " " << m.t[i][2] + 1 << "\n";
        }
        return true;
    }
    FHModel3D model;
    FHMesh3D me;
    me.name = "structures";
    for(const P3 & p : m.v) me.pos.insert(me.pos.end(),{(float)(p.x),(float)(p.z),(float)(-p.y)});
    for(const auto & t : m.t) me.index.insert(me.index.end(),{(uint32_t)(t[0]),(uint32_t)(t[1]),(uint32_t)(t[2])});
    me.base[0] = 0.75f; me.base[1] = 0.72f; me.base[2] = 0.68f;
    model.meshes.push_back(me);
    return FHWriteGltf(model,file,err);
}
