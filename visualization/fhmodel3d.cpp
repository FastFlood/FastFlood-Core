// glTF 2.0 with tinygltf (its implementation is in this file only): writing models made by the 3D export, and reading
// the triangles of models for the import. Images are not decoded (textures are written as PNG files that are made
// elsewhere, and ignored when reading), so stb_image is not needed here.
#include "fhmodel3d.h"
#include <cmath>
#include <cstring>
#include <algorithm>
#include <functional>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include "../external/json/json.hpp"
#define TINYGLTF_IMPLEMENTATION
#define TINYGLTF_NO_INCLUDE_JSON
#define TINYGLTF_NO_STB_IMAGE
#define TINYGLTF_NO_STB_IMAGE_WRITE
#define TINYGLTF_NO_EXTERNAL_IMAGE
#include "../external/tinygltf/tiny_gltf.h"
#ifdef near
#undef near
#endif
#ifdef far
#undef far
#endif

namespace
{

// appends data to the buffer (aligned to 4 bytes) and makes a view of it; returns the index of the view
int AddView(tinygltf::Model & m, const void * data, size_t bytes, int target)
{
    tinygltf::Buffer & b = m.buffers[0];
    while(b.data.size() % 4 != 0) b.data.push_back(0);
    size_t off = b.data.size();
    b.data.resize(off + bytes);
    if(bytes > 0) std::memcpy(b.data.data() + off,data,bytes);
    tinygltf::BufferView v;
    v.buffer = 0;
    v.byteOffset = off;
    v.byteLength = bytes;
    if(target != 0) v.target = target;
    m.bufferViews.push_back(v);
    return (int)(m.bufferViews.size()) - 1;
}

int AddAccessor(tinygltf::Model & m, const std::vector<float> & v, int comps, bool minmax)
{
    tinygltf::Accessor a;
    a.bufferView = AddView(m,v.data(),v.size() * sizeof(float),TINYGLTF_TARGET_ARRAY_BUFFER);
    a.componentType = TINYGLTF_COMPONENT_TYPE_FLOAT;
    a.count = v.size() / (size_t)(comps);
    a.type = comps == 2? TINYGLTF_TYPE_VEC2 : (comps == 3? TINYGLTF_TYPE_VEC3 : TINYGLTF_TYPE_VEC4);
    if(minmax && a.count > 0)
    {
        a.minValues.assign((size_t)(comps),1e300);
        a.maxValues.assign((size_t)(comps),-1e300);
        for(size_t i = 0; i < a.count; i++) for(int k = 0; k < comps; k++)
        {
            double x = v[i * (size_t)(comps) + (size_t)(k)];
            a.minValues[(size_t)(k)] = std::min(a.minValues[(size_t)(k)],x);
            a.maxValues[(size_t)(k)] = std::max(a.maxValues[(size_t)(k)],x);
        }
    }
    m.accessors.push_back(a);
    return (int)(m.accessors.size()) - 1;
}

// a 4 x 4 matrix (column major, as glTF) of a node
void NodeMatrix(const tinygltf::Node & n, double M[16])
{
    if(n.matrix.size() == 16)
    {
        for(int i = 0; i < 16; i++) M[i] = n.matrix[(size_t)(i)];
        return;
    }
    double t[3] = {0,0,0}, s[3] = {1,1,1}, q[4] = {0,0,0,1};
    for(size_t i = 0; i < n.translation.size() && i < 3; i++) t[i] = n.translation[i];
    for(size_t i = 0; i < n.scale.size() && i < 3; i++) s[i] = n.scale[i];
    for(size_t i = 0; i < n.rotation.size() && i < 4; i++) q[i] = n.rotation[i];
    double x = q[0], y = q[1], z = q[2], w = q[3];
    double R[9] = {1 - 2 * (y * y + z * z),2 * (x * y + z * w),2 * (x * z - y * w),
                   2 * (x * y - z * w),1 - 2 * (x * x + z * z),2 * (y * z + x * w),
                   2 * (x * z + y * w),2 * (y * z - x * w),1 - 2 * (x * x + y * y)};
    //(column major: column c has R[c * 3 + r] scaled by s[c])
    for(int c = 0; c < 3; c++)
    {
        for(int r = 0; r < 3; r++) M[c * 4 + r] = R[c * 3 + r] * s[c];
        M[c * 4 + 3] = 0;
    }
    M[12] = t[0]; M[13] = t[1]; M[14] = t[2]; M[15] = 1;
}

void Mul(const double A[16], const double B[16], double C[16])
{
    double T[16];
    for(int c = 0; c < 4; c++) for(int r = 0; r < 4; r++)
    {
        double s = 0;
        for(int k = 0; k < 4; k++) s += A[k * 4 + r] * B[c * 4 + k];
        T[c * 4 + r] = s;
    }
    std::memcpy(C,T,sizeof(T));
}

// the values of an accessor as numbers (any component type, normalized or not), count x components
bool Values(const tinygltf::Model & m, int ai, std::vector<double> & out, int & comps)
{
    if(ai < 0 || ai >= (int)(m.accessors.size())) return false;
    const tinygltf::Accessor & a = m.accessors[(size_t)(ai)];
    comps = tinygltf::GetNumComponentsInType((uint32_t)(a.type));
    int cs = tinygltf::GetComponentSizeInBytes((uint32_t)(a.componentType));
    if(comps <= 0 || cs <= 0) return false;
    out.assign(a.count * (size_t)(comps),0.0);
    if(a.bufferView < 0) return true;
    const tinygltf::BufferView & v = m.bufferViews[(size_t)(a.bufferView)];
    const tinygltf::Buffer & b = m.buffers[(size_t)(v.buffer)];
    size_t stride = v.byteStride > 0? v.byteStride : (size_t)(comps * cs);
    size_t base = v.byteOffset + a.byteOffset;
    for(size_t i = 0; i < a.count; i++) for(int k = 0; k < comps; k++)
    {
        size_t o = base + i * stride + (size_t)(k * cs);
        if(o + (size_t)(cs) > b.data.size()) return false;
        const unsigned char * p = b.data.data() + o;
        double x = 0;
        switch(a.componentType)
        {
            case TINYGLTF_COMPONENT_TYPE_FLOAT: { float f; std::memcpy(&f,p,4); x = f; break; }
            case TINYGLTF_COMPONENT_TYPE_DOUBLE: { double d; std::memcpy(&d,p,8); x = d; break; }
            case TINYGLTF_COMPONENT_TYPE_UNSIGNED_INT: { uint32_t u; std::memcpy(&u,p,4); x = u; break; }
            case TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT: { uint16_t u; std::memcpy(&u,p,2); x = a.normalized? u / 65535.0 : u; break; }
            case TINYGLTF_COMPONENT_TYPE_SHORT: { int16_t u; std::memcpy(&u,p,2); x = a.normalized? std::max(-1.0,u / 32767.0) : u; break; }
            case TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE: { x = a.normalized? p[0] / 255.0 : p[0]; break; }
            case TINYGLTF_COMPONENT_TYPE_BYTE: { int8_t u = (int8_t)(p[0]); x = a.normalized? std::max(-1.0,u / 127.0) : u; break; }
            default: return false;
        }
        out[i * (size_t)(comps) + (size_t)(k)] = x;
    }
    return true;
}

} // namespace

bool FHWriteGltf(const FHModel3D & mod, const std::string & path, std::string & err)
{
    tinygltf::Model m;
    m.asset.version = "2.0";
    m.asset.generator = mod.generator;
    m.buffers.resize(1);
    //the place of the model
    tinygltf::Value::Object ex;
    ex["crs"] = tinygltf::Value(mod.geo.crs);
    tinygltf::Value::Array origin = {tinygltf::Value(mod.geo.x0),tinygltf::Value(mod.geo.y0),tinygltf::Value(mod.geo.z0)};
    ex["origin"] = tinygltf::Value(origin);
    ex["exaggeration"] = tinygltf::Value(mod.geo.exaggeration);
    ex["geographic"] = tinygltf::Value(mod.geo.geographic);
    tinygltf::Value::Array scale = {tinygltf::Value(mod.geo.mx),tinygltf::Value(mod.geo.my)};
    ex["metres_per_unit"] = tinygltf::Value(scale);
    ex["axes"] = tinygltf::Value(std::string("x east, y up, z south (metres from the origin)"));
    tinygltf::Value::Object root;
    root["fasthazard"] = tinygltf::Value(ex);
    m.asset.extras = tinygltf::Value(root);
    tinygltf::Scene scene;
    scene.name = "FastHazard";
    for(const FHMesh3D & me : mod.meshes)
    {
        if(me.pos.empty() || me.index.empty()) continue;
        tinygltf::Primitive p;
        p.mode = TINYGLTF_MODE_TRIANGLES;
        p.attributes["POSITION"] = AddAccessor(m,me.pos,3,true);
        if(me.normal.size() == me.pos.size()) p.attributes["NORMAL"] = AddAccessor(m,me.normal,3,false);
        if(me.color.size() / 4 == me.pos.size() / 3) p.attributes["COLOR_0"] = AddAccessor(m,me.color,4,false);
        bool tex = !me.png.empty() && me.uv.size() / 2 == me.pos.size() / 3;
        if(tex) p.attributes["TEXCOORD_0"] = AddAccessor(m,me.uv,2,false);
        tinygltf::Accessor ia;
        ia.bufferView = AddView(m,me.index.data(),me.index.size() * sizeof(uint32_t),TINYGLTF_TARGET_ELEMENT_ARRAY_BUFFER);
        ia.componentType = TINYGLTF_COMPONENT_TYPE_UNSIGNED_INT;
        ia.count = me.index.size();
        ia.type = TINYGLTF_TYPE_SCALAR;
        m.accessors.push_back(ia);
        p.indices = (int)(m.accessors.size()) - 1;
        tinygltf::Material mat;
        mat.name = me.name;
        mat.pbrMetallicRoughness.baseColorFactor = {me.base[0],me.base[1],me.base[2],me.base[3]};
        mat.pbrMetallicRoughness.roughnessFactor = me.roughness;
        mat.pbrMetallicRoughness.metallicFactor = me.metallic;
        mat.doubleSided = me.double_sided;
        if(me.blend) mat.alphaMode = "BLEND";
        if(tex)
        {
            tinygltf::Image img;
            img.name = me.name + " texture";
            img.mimeType = "image/png";
            img.bufferView = AddView(m,me.png.data(),me.png.size(),0);
            m.images.push_back(img);
            tinygltf::Sampler s;
            s.magFilter = TINYGLTF_TEXTURE_FILTER_LINEAR;
            s.minFilter = TINYGLTF_TEXTURE_FILTER_LINEAR_MIPMAP_LINEAR;
            s.wrapS = TINYGLTF_TEXTURE_WRAP_CLAMP_TO_EDGE;
            s.wrapT = TINYGLTF_TEXTURE_WRAP_CLAMP_TO_EDGE;
            m.samplers.push_back(s);
            tinygltf::Texture t;
            t.source = (int)(m.images.size()) - 1;
            t.sampler = (int)(m.samplers.size()) - 1;
            m.textures.push_back(t);
            mat.pbrMetallicRoughness.baseColorTexture.index = (int)(m.textures.size()) - 1;
        }
        m.materials.push_back(mat);
        p.material = (int)(m.materials.size()) - 1;
        tinygltf::Mesh mesh;
        mesh.name = me.name;
        mesh.primitives.push_back(p);
        m.meshes.push_back(mesh);
        tinygltf::Node n;
        n.name = me.name;
        n.mesh = (int)(m.meshes.size()) - 1;
        m.nodes.push_back(n);
        scene.nodes.push_back((int)(m.nodes.size()) - 1);
    }
    if(scene.nodes.empty()) { err = "The model has nothing in it"; return false; }
    m.scenes.push_back(scene);
    m.defaultScene = 0;
    std::string ext = path.size() > 4? path.substr(path.size() - 4) : "";
    std::transform(ext.begin(),ext.end(),ext.begin(),[](unsigned char c){ return (char)(std::tolower(c)); });
    tinygltf::TinyGLTF g;
    if(!g.WriteGltfSceneToFile(&m,path,true,true,ext != ".glb",ext == ".glb"))
    {
        err = "The model could not be written to " + path;
        return false;
    }
    return true;
}

bool FHReadGltf(const std::string & path, std::vector<FHTriangle3D> & tris, FHGeoRef3D & geo, std::string & err)
{
    tinygltf::Model m;
    tinygltf::TinyGLTF g;
    //(images are not needed: their data is left out)
    g.SetImageLoader([](tinygltf::Image *, const int, std::string *, std::string *, int, int, const unsigned char *, int, void *){ return true; },nullptr);
    std::string warn;
    std::string ext = path.size() > 4? path.substr(path.size() - 4) : "";
    std::transform(ext.begin(),ext.end(),ext.begin(),[](unsigned char c){ return (char)(std::tolower(c)); });
    bool ok = ext == ".glb"? g.LoadBinaryFromFile(&m,&err,&warn,path) : g.LoadASCIIFromFile(&m,&err,&warn,path);
    if(!ok)
    {
        if(err.empty()) err = "The model could not be read: " + path;
        return false;
    }
    //the place, when the model was made here
    geo.known = false;
    if(m.asset.extras.IsObject() && m.asset.extras.Has("fasthazard"))
    {
        const tinygltf::Value & ex = m.asset.extras.Get("fasthazard");
        auto num = [](const tinygltf::Value & v){ return v.IsNumber()? v.GetNumberAsDouble() : (v.IsInt()? (double)(v.GetNumberAsInt()) : 0.0); };
        if(ex.Has("crs") && ex.Get("crs").IsString()) geo.crs = ex.Get("crs").Get<std::string>();
        if(ex.Has("origin") && ex.Get("origin").IsArray() && ex.Get("origin").ArrayLen() >= 3)
        {
            geo.x0 = num(ex.Get("origin").Get(0)); geo.y0 = num(ex.Get("origin").Get(1)); geo.z0 = num(ex.Get("origin").Get(2));
            geo.known = true;
        }
        if(ex.Has("exaggeration")) geo.exaggeration = std::max(1e-6,num(ex.Get("exaggeration")));
        if(ex.Has("geographic") && ex.Get("geographic").IsBool()) geo.geographic = ex.Get("geographic").Get<bool>();
        if(ex.Has("metres_per_unit") && ex.Get("metres_per_unit").IsArray() && ex.Get("metres_per_unit").ArrayLen() >= 2)
        {
            geo.mx = num(ex.Get("metres_per_unit").Get(0)); geo.my = num(ex.Get("metres_per_unit").Get(1));
        }
    }
    //the triangles of the meshes of the nodes of the scene, with the transforms of the nodes
    std::function<void(int,const double *)> visit = [&](int ni, const double * parent)
    {
        if(ni < 0 || ni >= (int)(m.nodes.size())) return;
        const tinygltf::Node & n = m.nodes[(size_t)(ni)];
        double L[16], M[16];
        NodeMatrix(n,L);
        Mul(parent,L,M);
        if(n.mesh >= 0 && n.mesh < (int)(m.meshes.size()))
        {
            for(const tinygltf::Primitive & p : m.meshes[(size_t)(n.mesh)].primitives)
            {
                if(p.mode != TINYGLTF_MODE_TRIANGLES && p.mode != -1) continue;
                auto it = p.attributes.find("POSITION");
                if(it == p.attributes.end()) continue;
                std::vector<double> pos, idx;
                int cp = 0, ci = 0;
                if(!Values(m,it->second,pos,cp) || cp != 3) continue;
                size_t nv = pos.size() / 3;
                std::vector<size_t> id;
                if(p.indices >= 0 && Values(m,p.indices,idx,ci)) for(double x : idx) id.push_back((size_t)(x));
                else for(size_t i = 0; i < nv; i++) id.push_back(i);
                std::vector<float> w(nv * 3);
                for(size_t i = 0; i < nv; i++)
                {
                    double x = pos[i * 3], y = pos[i * 3 + 1], z = pos[i * 3 + 2];
                    w[i * 3] = (float)(M[0] * x + M[4] * y + M[8] * z + M[12]);
                    w[i * 3 + 1] = (float)(M[1] * x + M[5] * y + M[9] * z + M[13]);
                    w[i * 3 + 2] = (float)(M[2] * x + M[6] * y + M[10] * z + M[14]);
                }
                for(size_t t = 0; t + 2 < id.size(); t += 3)
                {
                    if(id[t] >= nv || id[t + 1] >= nv || id[t + 2] >= nv) continue;
                    FHTriangle3D tr;
                    for(int k = 0; k < 3; k++) for(int c = 0; c < 3; c++) tr.p[k * 3 + c] = w[id[t + (size_t)(k)] * 3 + (size_t)(c)];
                    tris.push_back(tr);
                }
            }
        }
        for(int c : n.children) visit(c,M);
    };
    const double I[16] = {1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
    int si = m.defaultScene >= 0? m.defaultScene : 0;
    if(si < (int)(m.scenes.size())) for(int n : m.scenes[(size_t)(si)].nodes) visit(n,I);
    else for(size_t n = 0; n < m.nodes.size(); n++) visit((int)(n),I);
    if(tris.empty()) { err = "The model has no triangles"; return false; }
    return true;
}
