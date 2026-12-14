#include "../../common/defines.h"

#if FF_HAS_VISUAL

/*
 * The view of three-dimensional fields (fhfield3d.h): a window with its own OpenGL rendering (into a framebuffer that
 * the interface shows as an image)
 *  - the edges of the data cube, the ground (shaded relief)
 *  - a horizontal slice at any level (between levels interpolated; terrain following when the levels are above the ground)
 *  - a vertical transect along a line through the field (east-west, north-south or at any angle)
 *  - volume rendering by ray marching on the GPU: every pixel follows its ray through the field and adds up color and
 *    opacity from a transfer function (the color map, with a threshold and opacity), stopped by the ground
 *  - for fields with vectors (u, v, w: the wind of FastWind): arrows on a grid (at the slice or on every level) and
 *    streamlines (fhstreamlines.h) in three dimensions, colored by the speed
 *  - the vertical exaggeration, the range and color map, the camera (drag: rotate, right drag: move, wheel: zoom)
 * Scripts: Field3DShow, Field3DShowVectors, Field3DView (windowmanager.cpp)
 */

#include "fhshell.h"
#include "fhui.h"
#include "../fhfield3d.h"
#include "../fhstreamlines.h"
#include "../../external/glad/include/glad/glad.h"
#include "imgui.h"
#include <array>
#include <cmath>
#include <sstream>
#include <algorithm>

// --- small matrices (column major, as OpenGL) ---------------------------------------------------------------------------

typedef std::array<float,16> FHMat4;

static FHMat4 FHMul(const FHMat4 & a, const FHMat4 & b)
{
    FHMat4 r{};
    for(int c = 0; c < 4; c++)
        for(int rr = 0; rr < 4; rr++)
        {
            float s = 0.0f;
            for(int k = 0; k < 4; k++) s += a[k * 4 + rr] * b[c * 4 + k];
            r[c * 4 + rr] = s;
        }
    return r;
}

static FHMat4 FHPerspective(float fovy, float aspect, float zn, float zf)
{
    float f = 1.0f / std::tan(fovy * 0.5f);
    FHMat4 m{};
    m[0] = f / aspect;
    m[5] = f;
    m[10] = (zf + zn) / (zn - zf);
    m[11] = -1.0f;
    m[14] = 2.0f * zf * zn / (zn - zf);
    return m;
}

static FHMat4 FHLookAt(const float e[3], const float t[3], const float up[3])
{
    float f[3] = {t[0] - e[0],t[1] - e[1],t[2] - e[2]};
    float fl = std::sqrt(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
    for(float & v : f) v /= fl;
    float s[3] = {f[1] * up[2] - f[2] * up[1],f[2] * up[0] - f[0] * up[2],f[0] * up[1] - f[1] * up[0]};
    float sl = std::sqrt(s[0] * s[0] + s[1] * s[1] + s[2] * s[2]);
    for(float & v : s) v /= sl;
    float u[3] = {s[1] * f[2] - s[2] * f[1],s[2] * f[0] - s[0] * f[2],s[0] * f[1] - s[1] * f[0]};
    FHMat4 m{};
    m[0] = s[0]; m[4] = s[1]; m[8] = s[2];
    m[1] = u[0]; m[5] = u[1]; m[9] = u[2];
    m[2] = -f[0]; m[6] = -f[1]; m[10] = -f[2];
    m[12] = -(s[0] * e[0] + s[1] * e[1] + s[2] * e[2]);
    m[13] = -(u[0] * e[0] + u[1] * e[1] + u[2] * e[2]);
    m[14] = f[0] * e[0] + f[1] * e[1] + f[2] * e[2];
    m[15] = 1.0f;
    return m;
}

static bool FHInverse(const FHMat4 & m, FHMat4 & out)
{
    double inv[16], det;
    const float * a = m.data();
    inv[0] = a[5]*a[10]*a[15]-a[5]*a[11]*a[14]-a[9]*a[6]*a[15]+a[9]*a[7]*a[14]+a[13]*a[6]*a[11]-a[13]*a[7]*a[10];
    inv[4] = -a[4]*a[10]*a[15]+a[4]*a[11]*a[14]+a[8]*a[6]*a[15]-a[8]*a[7]*a[14]-a[12]*a[6]*a[11]+a[12]*a[7]*a[10];
    inv[8] = a[4]*a[9]*a[15]-a[4]*a[11]*a[13]-a[8]*a[5]*a[15]+a[8]*a[7]*a[13]+a[12]*a[5]*a[11]-a[12]*a[7]*a[9];
    inv[12] = -a[4]*a[9]*a[14]+a[4]*a[10]*a[13]+a[8]*a[5]*a[14]-a[8]*a[6]*a[13]-a[12]*a[5]*a[10]+a[12]*a[6]*a[9];
    inv[1] = -a[1]*a[10]*a[15]+a[1]*a[11]*a[14]+a[9]*a[2]*a[15]-a[9]*a[3]*a[14]-a[13]*a[2]*a[11]+a[13]*a[3]*a[10];
    inv[5] = a[0]*a[10]*a[15]-a[0]*a[11]*a[14]-a[8]*a[2]*a[15]+a[8]*a[3]*a[14]+a[12]*a[2]*a[11]-a[12]*a[3]*a[10];
    inv[9] = -a[0]*a[9]*a[15]+a[0]*a[11]*a[13]+a[8]*a[1]*a[15]-a[8]*a[3]*a[13]-a[12]*a[1]*a[11]+a[12]*a[3]*a[9];
    inv[13] = a[0]*a[9]*a[14]-a[0]*a[10]*a[13]-a[8]*a[1]*a[14]+a[8]*a[2]*a[13]+a[12]*a[1]*a[10]-a[12]*a[2]*a[9];
    inv[2] = a[1]*a[6]*a[15]-a[1]*a[7]*a[14]-a[5]*a[2]*a[15]+a[5]*a[3]*a[14]+a[13]*a[2]*a[7]-a[13]*a[3]*a[6];
    inv[6] = -a[0]*a[6]*a[15]+a[0]*a[7]*a[14]+a[4]*a[2]*a[15]-a[4]*a[3]*a[14]-a[12]*a[2]*a[7]+a[12]*a[3]*a[6];
    inv[10] = a[0]*a[5]*a[15]-a[0]*a[7]*a[13]-a[4]*a[1]*a[15]+a[4]*a[3]*a[13]+a[12]*a[1]*a[7]-a[12]*a[3]*a[5];
    inv[14] = -a[0]*a[5]*a[14]+a[0]*a[6]*a[13]+a[4]*a[1]*a[14]-a[4]*a[2]*a[13]-a[12]*a[1]*a[6]+a[12]*a[2]*a[5];
    inv[3] = -a[1]*a[6]*a[11]+a[1]*a[7]*a[10]+a[5]*a[2]*a[11]-a[5]*a[3]*a[10]-a[9]*a[2]*a[7]+a[9]*a[3]*a[6];
    inv[7] = a[0]*a[6]*a[11]-a[0]*a[7]*a[10]-a[4]*a[2]*a[11]+a[4]*a[3]*a[10]+a[8]*a[2]*a[7]-a[8]*a[3]*a[6];
    inv[11] = -a[0]*a[5]*a[11]+a[0]*a[7]*a[9]+a[4]*a[1]*a[11]-a[4]*a[3]*a[9]-a[8]*a[1]*a[7]+a[8]*a[3]*a[5];
    inv[15] = a[0]*a[5]*a[10]-a[0]*a[6]*a[9]-a[4]*a[1]*a[10]+a[4]*a[2]*a[9]+a[8]*a[1]*a[6]-a[8]*a[2]*a[5];
    det = a[0]*inv[0]+a[1]*inv[4]+a[2]*inv[8]+a[3]*inv[12];
    if(std::fabs(det) < 1e-20) return false;
    for(int i = 0; i < 16; i++) out[i] = (float)(inv[i] / det);
    return true;
}

// --- the shaders --------------------------------------------------------------------------------------------------------

// shared by the surface and volume shaders: the field, the ground, the levels, the color map
static const char * s_F3DCommon = R"(
uniform sampler3D u_vol;
uniform sampler2D u_ground;
uniform sampler2D u_cmap;
uniform float u_levels[64];
uniform int u_nz;
uniform int u_tf;              // terrain following
uniform float u_scale;         // world units per meter (horizontal)
uniform float u_exag;          // vertical exaggeration
uniform float u_gmin;          // the lowest ground (m), at z = 0
uniform vec2 u_half;           // half the size of the box (world units)
uniform float u_vmin;
uniform float u_vmax;
uniform int u_hasground;
float GroundAt(vec2 uv){ return u_hasground == 1? texture(u_ground,uv).r : u_gmin; }
// the height (m) of a level index (fractional)
float LevelHeight(float k)
{
    int i = int(clamp(floor(k),0.0,float(u_nz - 1)));
    int j = min(i + 1,u_nz - 1);
    float f = clamp(k - float(i),0.0,1.0);
    return mix(u_levels[i],u_levels[j],f);
}
// the level index (fractional) of a height (m above the ground, or above sea level), -1 below the field
float LevelIndex(float h)
{
    if(h < u_levels[0] - 1e-3) return -1.0;
    for(int i = 0; i < 63; i++)
    {
        if(i + 1 >= u_nz) break;
        if(h <= u_levels[i + 1]) return float(i) + (h - u_levels[i]) / max(1e-6,u_levels[i + 1] - u_levels[i]);
    }
    return h <= u_levels[u_nz - 1] + 1e-3? float(u_nz - 1) : -2.0;
}
vec3 WorldOf(vec2 uv, float elev){ return vec3((uv.x * 2.0 - 1.0) * u_half.x,(1.0 - uv.y * 2.0) * u_half.y,(elev - u_gmin) * u_scale * u_exag); }
)";

static const char * s_F3DSurfaceVS = R"(
layout(location = 0) in vec3 a_pos;    // u, v, level index (-1: the ground)
uniform mat4 u_vp;
uniform int u_mode;                     // 0 ground, 1 slice at u_k, 2 transect (the level of the vertex)
uniform float u_k;
out vec3 v_uvk;
out vec3 v_world;
void main()
{
    vec2 uv = a_pos.xy;
    float k = u_mode == 1? u_k : a_pos.z;
    float g = GroundAt(uv);
    float elev = u_mode == 0? g : (u_tf == 1? g + LevelHeight(k) : LevelHeight(k));
    v_uvk = vec3(uv,k);
    v_world = WorldOf(uv,elev);
    gl_Position = u_vp * vec4(v_world,1.0);
}
)";

static const char * s_F3DSurfaceFS = R"(
in vec3 v_uvk;
in vec3 v_world;
uniform int u_mode;
uniform float u_alpha;
out vec4 o_color;
void main()
{
    vec3 n = normalize(cross(dFdx(v_world),dFdy(v_world)));
    float light = 0.55 + 0.45 * abs(dot(n,normalize(vec3(-0.4,0.5,0.75))));
    if(u_mode == 0)
    {
        o_color = vec4(vec3(0.62,0.60,0.56) * light,1.0);
        return;
    }
    float w = (v_uvk.z + 0.5) / float(u_nz);
    float v = texture(u_vol,vec3(v_uvk.xy,w)).r;
    if(isnan(v)) discard;
    float t = clamp((v - u_vmin) / max(1e-12,u_vmax - u_vmin),0.0,1.0);
    vec3 c = texture(u_cmap,vec2(t,0.5)).rgb;
    o_color = vec4(c * (0.8 + 0.2 * light),u_alpha);
}
)";

static const char * s_F3DLineVS = R"(
layout(location = 0) in vec3 a_pos;
uniform mat4 u_vp;
void main(){ gl_Position = u_vp * vec4(a_pos,1.0); }
)";

static const char * s_F3DLineFS = R"(
uniform vec4 u_color;
out vec4 o_color;
void main(){ o_color = u_color; }
)";

// lines with a color per vertex (the arrows and streamlines of vectors)
static const char * s_F3DCLineVS = R"(
layout(location = 0) in vec3 a_pos;
layout(location = 1) in vec3 a_col;
uniform mat4 u_vp;
out vec3 v_col;
void main(){ v_col = a_col; gl_Position = u_vp * vec4(a_pos,1.0); }
)";

static const char * s_F3DCLineFS = R"(
in vec3 v_col;
out vec4 o_color;
void main(){ o_color = vec4(v_col,1.0); }
)";

static const char * s_F3DVolumeVS = R"(
layout(location = 0) in vec2 a_pos;
out vec2 v_ndc;
void main(){ v_ndc = a_pos; gl_Position = vec4(a_pos,0.0,1.0); }
)";

static const char * s_F3DVolumeFS = R"(
in vec2 v_ndc;
uniform mat4 u_ivp;
uniform sampler2D u_depth;
uniform vec3 u_bmin;
uniform vec3 u_bmax;
uniform float u_opacity;       // opacity per unit of world length
uniform float u_threshold;     // values below (as a fraction of the range) are transparent
uniform int u_steps;
out vec4 o_color;
void main()
{
    vec4 pn = u_ivp * vec4(v_ndc,-1.0,1.0);
    vec4 pf = u_ivp * vec4(v_ndc,1.0,1.0);
    vec3 ro = pn.xyz / pn.w;
    vec3 rd = normalize(pf.xyz / pf.w - ro);
    // the box
    vec3 inv = 1.0 / rd;
    vec3 t0 = (u_bmin - ro) * inv, t1 = (u_bmax - ro) * inv;
    vec3 tmin = min(t0,t1), tmax = max(t0,t1);
    float ta = max(max(tmin.x,tmin.y),max(tmin.z,0.0));
    float tb = min(min(tmax.x,tmax.y),tmax.z);
    if(tb <= ta) discard;
    // the surfaces that were drawn (ground, slices) stop the ray
    vec2 suv = v_ndc * 0.5 + 0.5;
    float d = texture(u_depth,suv).r;
    if(d < 1.0)
    {
        vec4 ps = u_ivp * vec4(v_ndc,d * 2.0 - 1.0,1.0);
        tb = min(tb,length(ps.xyz / ps.w - ro));
    }
    float dt = (tb - ta) / float(u_steps);
    vec4 acc = vec4(0.0);
    for(int i = 0; i < 1024; i++)
    {
        if(i >= u_steps || acc.a > 0.98) break;
        vec3 p = ro + rd * (ta + (float(i) + 0.5) * dt);
        vec2 uv = vec2((p.x / u_half.x + 1.0) * 0.5,(1.0 - p.y / u_half.y) * 0.5);
        float elev = p.z / (u_scale * u_exag) + u_gmin;
        float g = GroundAt(uv);
        if(elev < g) continue;
        float k = LevelIndex(u_tf == 1? elev - g : elev);
        if(k < 0.0) continue;
        float v = texture(u_vol,vec3(uv,(k + 0.5) / float(u_nz))).r;
        if(isnan(v)) continue;
        float t = clamp((v - u_vmin) / max(1e-12,u_vmax - u_vmin),0.0,1.0);
        if(t < u_threshold) continue;
        float a = 1.0 - exp(-u_opacity * dt * (0.25 + t));
        vec3 c = texture(u_cmap,vec2(t,0.5)).rgb;
        acc.rgb += (1.0 - acc.a) * a * c;
        acc.a += (1.0 - acc.a) * a;
    }
    if(acc.a <= 0.001) discard;
    o_color = acc;
}
)";

static GLuint FHCompile(const std::vector<const char *> & vs, const std::vector<const char *> & fs, std::string & log)
{
    auto stage = [&log](GLenum type, const std::vector<const char *> & src) -> GLuint
    {
        std::vector<const char *> all = {"#version 330 core\n"};
        all.insert(all.end(),src.begin(),src.end());
        GLuint sh = glCreateShader(type);
        glShaderSource(sh,(GLsizei)(all.size()),all.data(),nullptr);
        glCompileShader(sh);
        GLint ok = 0;
        glGetShaderiv(sh,GL_COMPILE_STATUS,&ok);
        if(!ok)
        {
            char b[4096];
            glGetShaderInfoLog(sh,sizeof(b),nullptr,b);
            log += b;
        }
        return sh;
    };
    GLuint v = stage(GL_VERTEX_SHADER,vs), f = stage(GL_FRAGMENT_SHADER,fs);
    GLuint p = glCreateProgram();
    glAttachShader(p,v);
    glAttachShader(p,f);
    glLinkProgram(p);
    GLint ok = 0;
    glGetProgramiv(p,GL_LINK_STATUS,&ok);
    if(!ok)
    {
        char b[4096];
        glGetProgramInfoLog(p,sizeof(b),nullptr,b);
        log += b;
    }
    glDeleteShader(v);
    glDeleteShader(f);
    return p;
}

// --- color maps ---------------------------------------------------------------------------------------------------------

static const char * s_F3DMaps[] = {"Turbo","Viridis","Inferno","Blue to red","Greys"};

static void FHColorMapAt(int map, float t, float rgb[3])
{
    // control points, linearly interpolated
    static const float turbo[][3] = {{0.19f,0.07f,0.23f},{0.27f,0.43f,0.92f},{0.12f,0.81f,0.83f},{0.36f,0.98f,0.40f},{0.84f,0.91f,0.21f},{0.99f,0.60f,0.16f},{0.85f,0.22f,0.05f},{0.48f,0.02f,0.01f}};
    static const float viridis[][3] = {{0.27f,0.00f,0.33f},{0.28f,0.23f,0.52f},{0.21f,0.41f,0.56f},{0.15f,0.56f,0.55f},{0.21f,0.72f,0.47f},{0.53f,0.83f,0.29f},{0.99f,0.91f,0.14f}};
    static const float inferno[][3] = {{0.00f,0.00f,0.02f},{0.26f,0.04f,0.41f},{0.58f,0.15f,0.40f},{0.87f,0.32f,0.23f},{0.99f,0.65f,0.04f},{0.99f,1.00f,0.64f}};
    static const float bwr[][3] = {{0.02f,0.19f,0.38f},{0.26f,0.58f,0.77f},{0.97f,0.97f,0.97f},{0.84f,0.38f,0.30f},{0.40f,0.00f,0.12f}};
    static const float greys[][3] = {{0.05f,0.05f,0.05f},{0.95f,0.95f,0.95f}};
    const float (*pts)[3] = turbo;
    int n = 8;
    switch(map)
    {
        case 1: pts = viridis; n = 7; break;
        case 2: pts = inferno; n = 6; break;
        case 3: pts = bwr; n = 5; break;
        case 4: pts = greys; n = 2; break;
        default: break;
    }
    float x = std::clamp(t,0.0f,1.0f) * (float)(n - 1);
    int i = std::min(n - 2,(int)(x));
    float f = x - (float)(i);
    for(int c = 0; c < 3; c++) rgb[c] = pts[i][c] * (1.0f - f) + pts[i + 1][c] * f;
}

// --- the view -----------------------------------------------------------------------------------------------------------

struct FHField3DView
{
    std::shared_ptr<FHField3D> field;
    bool uploaded = false;
    // GPU
    GLuint fbo = 0, color = 0, depth = 0;
    int fw = 0, fh = 0;
    GLuint vol = 0, ground = 0, cmap = 0;
    GLuint p_surface = 0, p_line = 0, p_volume = 0;
    GLuint vao_grid = 0, vbo_grid = 0, ibo_grid = 0;
    GLsizei grid_count = 0;
    GLuint vao_tr = 0, vbo_tr = 0, ibo_tr = 0;
    GLsizei tr_count = 0;
    GLuint vao_line = 0, vbo_line = 0;
    GLuint vao_quad = 0, vbo_quad = 0;
    std::string shader_log;
    // settings
    int colormap = 0, cmap_uploaded = -1;
    float vmin = 0.0f, vmax = 1.0f;
    float exag = 5.0f;
    bool show_box = true, show_ground = true;
    bool show_slice = true;
    float slice_k = 0.0f;
    bool show_transect = true;
    int transect_dir = 0;             // 0 east-west, 1 north-south, 2 angle
    float transect_pos = 0.5f, transect_angle = 30.0f;
    int tr_made_dir = -1;
    float tr_made_pos = -1.0f, tr_made_angle = -1.0f;
    bool show_volume = false;
    float opacity = 3.0f, threshold = 0.15f;
    int steps = 192;
    float slice_alpha = 1.0f;
    // vectors (fields with u, v, w)
    bool show_arrows = false, show_streams = false;
    float arrow_spacing = 6.0f, arrow_size = 1.0f;
    int arrow_levels = 0;             // 0 at the slice, 1 every level
    float stream_spacing = 6.0f;
    int stream_levels = 1;            // 0 start at the slice, 1 at every level
    GLuint p_cline = 0, vao_vec = 0, vbo_vec = 0;
    GLsizei vec_count = 0;
    std::string vec_made;             // the settings the vectors were made for
    int stream_lines = 0;
    // camera
    float yaw = 0.6f, pitch = 0.55f, dist = 3.2f;
    float target[3] = {0.0f,0.0f,0.0f};
    bool open = false;
};

static std::shared_ptr<FHField3DView> & F3D()
{
    static std::shared_ptr<FHField3DView> v = std::make_shared<FHField3DView>();
    return v;
}

void FHShell::ShowField3D(std::shared_ptr<FHField3D> f)
{
    FHField3DView & v = *F3D();
    v.field = f;
    v.uploaded = false;
    v.vmin = f->vmin;
    v.vmax = f->vmax;
    v.slice_k = 0.0f;
    v.tr_made_dir = -1;
    v.vec_made.clear();
    v.open = true;
    // an exaggeration that makes the field about a fifth as high as wide
    double top = f->levels.back();
    if(!f->ground.empty() && f->terrain_following)
    {
        float gmin = *std::min_element(f->ground.begin(),f->ground.end()), gmax = *std::max_element(f->ground.begin(),f->ground.end());
        top += gmax - gmin;
    }
    double w = std::max(f->width_m,f->height_m);
    v.exag = (float)(std::clamp(0.2 * w / std::max(1.0,top),1.0,200.0));
}

bool FHShell::Field3DSettings(const std::string & settings)
{
    FHField3DView & v = *F3D();
    std::stringstream ss(settings);
    std::string part;
    bool ok = true;
    while(std::getline(ss,part,';'))
    {
        size_t e = part.find('=');
        if(e == std::string::npos) continue;
        auto trim = [](std::string t){ while(!t.empty() && t.front() == ' ') t.erase(t.begin()); while(!t.empty() && t.back() == ' ') t.pop_back(); return t; };
        std::string k = trim(part.substr(0,e)), val = trim(part.substr(e + 1));
        auto on = [&val](){ return val == "on" || val == "true" || val == "1" || val == "yes"; };
        try
        {
            if(k == "slice") { if(val == "off") v.show_slice = false; else { v.show_slice = true; v.slice_k = std::stof(val); } }
            else if(k == "transect") { if(val == "off") v.show_transect = false; else { v.show_transect = true; v.transect_dir = val.rfind("y",0) == 0? 1 : (val.rfind("a",0) == 0? 2 : 0); size_t c = val.find(':'); if(c != std::string::npos) v.transect_pos = std::stof(val.substr(c + 1)); } }
            else if(k == "angle") v.transect_angle = std::stof(val);
            else if(k == "volume") v.show_volume = on();
            else if(k == "opacity") v.opacity = std::stof(val);
            else if(k == "threshold") v.threshold = std::stof(val);
            else if(k == "exaggeration") v.exag = std::stof(val);
            else if(k == "min") v.vmin = std::stof(val);
            else if(k == "max") v.vmax = std::stof(val);
            else if(k == "box") v.show_box = on();
            else if(k == "ground") v.show_ground = on();
            else if(k == "yaw") v.yaw = std::stof(val) * (float)(M_PI) / 180.0f;
            else if(k == "pitch") v.pitch = std::stof(val) * (float)(M_PI) / 180.0f;
            else if(k == "distance") v.dist = std::stof(val);
            else if(k == "colors") { for(int i = 0; i < 5; i++) if(val == s_F3DMaps[i]) v.colormap = i; }
            else if(k == "arrows") { if(val == "off" || val == "false" || val == "0") v.show_arrows = false; else { v.show_arrows = true; if(val == "all") v.arrow_levels = 1; else if(val == "slice") v.arrow_levels = 0; } }
            else if(k == "arrow_spacing") v.arrow_spacing = std::stof(val);
            else if(k == "arrow_size") v.arrow_size = std::stof(val);
            else if(k == "streamlines") { if(val == "off" || val == "false" || val == "0") v.show_streams = false; else { v.show_streams = true; if(val == "all") v.stream_levels = 1; else if(val == "slice") v.stream_levels = 0; } }
            else if(k == "stream_spacing") v.stream_spacing = std::stof(val);
            else if(k == "mode")
            {
                // presets: what the wind result offers as views
                if(val == "slice") { v.show_slice = true; v.show_transect = true; v.show_volume = false; v.show_arrows = false; v.show_streams = false; }
                else if(val == "volume") { v.show_slice = false; v.show_transect = false; v.show_volume = true; v.show_arrows = false; v.show_streams = false; }
                else if(val == "arrows") { v.show_slice = true; v.show_transect = false; v.show_volume = false; v.show_arrows = true; v.arrow_levels = 0; v.show_streams = false; }
                else if(val == "streamlines") { v.show_slice = false; v.show_transect = false; v.show_volume = false; v.show_arrows = false; v.show_streams = true; }
                else ok = false;
            }
            else ok = false;
        }catch(...)
        {
            ok = false;
        }
    }
    return ok;
}

// the GPU resources of a field
static void F3DUpload(FHField3DView & v)
{
    FHField3D & f = *v.field;
    if(v.p_surface == 0)
    {
        v.p_surface = FHCompile({s_F3DCommon,s_F3DSurfaceVS},{s_F3DCommon,s_F3DSurfaceFS},v.shader_log);
        v.p_line = FHCompile({s_F3DLineVS},{s_F3DLineFS},v.shader_log);
        v.p_volume = FHCompile({s_F3DCommon,s_F3DVolumeVS},{s_F3DCommon,s_F3DVolumeFS},v.shader_log);
        v.p_cline = FHCompile({s_F3DCLineVS},{s_F3DCLineFS},v.shader_log);
        glGenVertexArrays(1,&v.vao_vec);
        glGenBuffers(1,&v.vbo_vec);
        glGenTextures(1,&v.vol);
        glGenTextures(1,&v.ground);
        glGenTextures(1,&v.cmap);
        glGenVertexArrays(1,&v.vao_grid);
        glGenBuffers(1,&v.vbo_grid);
        glGenBuffers(1,&v.ibo_grid);
        glGenVertexArrays(1,&v.vao_tr);
        glGenBuffers(1,&v.vbo_tr);
        glGenBuffers(1,&v.ibo_tr);
        glGenVertexArrays(1,&v.vao_line);
        glGenBuffers(1,&v.vbo_line);
        glGenVertexArrays(1,&v.vao_quad);
        glGenBuffers(1,&v.vbo_quad);
        float quad[] = {-1,-1, 1,-1, 1,1, -1,-1, 1,1, -1,1};
        glBindVertexArray(v.vao_quad);
        glBindBuffer(GL_ARRAY_BUFFER,v.vbo_quad);
        glBufferData(GL_ARRAY_BUFFER,sizeof(quad),quad,GL_STATIC_DRAW);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0,2,GL_FLOAT,GL_FALSE,0,nullptr);
    }
    glBindTexture(GL_TEXTURE_3D,v.vol);
    glPixelStorei(GL_UNPACK_ALIGNMENT,1);
    glTexImage3D(GL_TEXTURE_3D,0,GL_R32F,f.nx,f.ny,f.nz,0,GL_RED,GL_FLOAT,f.values.data());
    glTexParameteri(GL_TEXTURE_3D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_3D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_3D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_3D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_3D,GL_TEXTURE_WRAP_R,GL_CLAMP_TO_EDGE);
    std::vector<float> g = f.ground.empty()? std::vector<float>((size_t)(f.nx) * f.ny,0.0f) : f.ground;
    glBindTexture(GL_TEXTURE_2D,v.ground);
    glTexImage2D(GL_TEXTURE_2D,0,GL_R32F,f.nx,f.ny,0,GL_RED,GL_FLOAT,g.data());
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
    //the grid of the ground and the slices
    int gx = std::min(f.nx,256), gy = std::min(f.ny,256);
    std::vector<float> pts;
    for(int r = 0; r < gy; r++)
        for(int c = 0; c < gx; c++)
        {
            pts.push_back(((float)(c) + 0.5f) / (float)(gx));
            pts.push_back(((float)(r) + 0.5f) / (float)(gy));
            pts.push_back(-1.0f);
        }
    std::vector<unsigned> idx;
    for(int r = 0; r + 1 < gy; r++)
        for(int c = 0; c + 1 < gx; c++)
        {
            unsigned a = (unsigned)(r * gx + c);
            idx.insert(idx.end(),{a,a + 1,a + (unsigned)(gx),a + 1,a + (unsigned)(gx) + 1,a + (unsigned)(gx)});
        }
    v.grid_count = (GLsizei)(idx.size());
    glBindVertexArray(v.vao_grid);
    glBindBuffer(GL_ARRAY_BUFFER,v.vbo_grid);
    glBufferData(GL_ARRAY_BUFFER,(GLsizeiptr)(pts.size() * sizeof(float)),pts.data(),GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,v.ibo_grid);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER,(GLsizeiptr)(idx.size() * sizeof(unsigned)),idx.data(),GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,0,nullptr);
    glBindVertexArray(0);
    v.cmap_uploaded = -1;
    v.tr_made_dir = -1;
    v.uploaded = true;
}

// the mesh of the transect: a band along a line through the field, from the lowest to the highest level
static void F3DMakeTransect(FHField3DView & v)
{
    FHField3D & f = *v.field;
    float u0, v0, u1, v1;
    if(v.transect_dir == 0) { u0 = 0.0f; u1 = 1.0f; v0 = v1 = v.transect_pos; }
    else if(v.transect_dir == 1) { v0 = 0.0f; v1 = 1.0f; u0 = u1 = v.transect_pos; }
    else
    {
        // a line at an angle through the point at the position along the east-west middle line, clipped to the box
        float a = v.transect_angle * (float)(M_PI) / 180.0f;
        float cx = v.transect_pos, cy = 0.5f, dx = std::cos(a), dy = -std::sin(a);
        float tlo = -10.0f, thi = 10.0f;
        auto clip = [&](float p, float d)
        {
            if(std::fabs(d) < 1e-6f) return;
            float ta = (0.0f - p) / d, tb = (1.0f - p) / d;
            tlo = std::max(tlo,std::min(ta,tb));
            thi = std::min(thi,std::max(ta,tb));
        };
        clip(cx,dx);
        clip(cy,dy);
        u0 = cx + dx * tlo; v0 = cy + dy * tlo; u1 = cx + dx * thi; v1 = cy + dy * thi;
    }
    int ncol = 256, nrow = std::max(2,(f.nz - 1) * 6 + 1);
    std::vector<float> pts;
    for(int r = 0; r < nrow; r++)
        for(int c = 0; c < ncol; c++)
        {
            float t = (float)(c) / (float)(ncol - 1);
            pts.push_back(u0 + (u1 - u0) * t);
            pts.push_back(v0 + (v1 - v0) * t);
            pts.push_back((float)(f.nz - 1) * (float)(r) / (float)(nrow - 1));
        }
    std::vector<unsigned> idx;
    for(int r = 0; r + 1 < nrow; r++)
        for(int c = 0; c + 1 < ncol; c++)
        {
            unsigned a = (unsigned)(r * ncol + c);
            idx.insert(idx.end(),{a,a + 1,a + (unsigned)(ncol),a + 1,a + (unsigned)(ncol) + 1,a + (unsigned)(ncol)});
        }
    v.tr_count = (GLsizei)(idx.size());
    glBindVertexArray(v.vao_tr);
    glBindBuffer(GL_ARRAY_BUFFER,v.vbo_tr);
    glBufferData(GL_ARRAY_BUFFER,(GLsizeiptr)(pts.size() * sizeof(float)),pts.data(),GL_DYNAMIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,v.ibo_tr);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER,(GLsizeiptr)(idx.size() * sizeof(unsigned)),idx.data(),GL_DYNAMIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,0,nullptr);
    glBindVertexArray(0);
    v.tr_made_dir = v.transect_dir;
    v.tr_made_pos = v.transect_pos;
    v.tr_made_angle = v.transect_angle;
}

// the arrows and streamlines of a field with vectors, as colored lines in the coordinates of the view (made again when
// their settings, the slice, the exaggeration or the range change)
static void F3DMakeVectors(FHField3DView & v, float scale, float hx, float hy, float gmin)
{
    FHField3D & f = *v.field;
    std::ostringstream sig;
    sig << v.show_arrows << v.show_streams << v.arrow_spacing << v.arrow_size << v.arrow_levels << v.stream_spacing << v.stream_levels
        << (v.arrow_levels == 0 || v.stream_levels == 0? v.slice_k : -1.0f) << v.exag << v.vmin << v.vmax << v.colormap << f.nx << f.ny << f.nz << (const void *)(&f);
    if(sig.str() == v.vec_made) return;
    v.vec_made = sig.str();
    std::vector<float> buf;   // x, y, z, r, g, b per vertex
    v.stream_lines = 0;
    if(f.HasVectors() && (v.show_arrows || v.show_streams))
    {
        const int NX = f.nx, NY = f.ny, NZ = f.nz;
        auto ground = [&](double c, double r) -> float
        {
            if(f.ground.empty()) return gmin;
            int ci = std::clamp((int)(c),0,NX - 1), ri = std::clamp((int)(r),0,NY - 1);
            return f.ground[(size_t)(ri) * NX + ci];
        };
        auto level_h = [&](double k) -> float
        {
            int i = std::clamp((int)(std::floor(k)),0,NZ - 1), j = std::min(NZ - 1,i + 1);
            float t = (float)(std::clamp(k - i,0.0,1.0));
            return f.levels[(size_t)(i)] + (f.levels[(size_t)(j)] - f.levels[(size_t)(i)]) * t;
        };
        // the place of a column, row and level in the view
        auto world = [&](double c, double r, double k, float * p)
        {
            float elev = f.terrain_following? ground(c,r) + level_h(k) : level_h(k);
            p[0] = (float)((c / NX * 2.0 - 1.0) * hx);
            p[1] = (float)((1.0 - r / NY * 2.0) * hy);
            p[2] = (elev - gmin) * scale * v.exag;
        };
        auto color = [&](float sp, float * rgb)
        {
            float t = (sp - v.vmin) / std::max(1e-6f,v.vmax - v.vmin);
            FHColorMapAt(v.colormap,std::clamp(t,0.0f,1.0f),rgb);
        };
        auto push = [&](const float * p, const float * rgb) { buf.insert(buf.end(),{p[0],p[1],p[2],rgb[0],rgb[1],rgb[2]}); };
        const double cw = f.CellWidth(), ch = f.CellHeight();
        const double rsign = f.dy < 0.0? -1.0 : 1.0;
        const bool has_w = f.w.size() == f.u.size();
        //arrows: on a grid every arrow_spacing cells, at the slice (interpolated between its levels) or on every level
        if(v.show_arrows)
        {
            std::vector<double> ks;
            if(v.arrow_levels == 0) ks.push_back(std::clamp((double)(v.slice_k),0.0,(double)(NZ - 1)));
            else for(int k = 0; k < NZ; k++) ks.push_back(k);
            double sp = std::max(1.0f,v.arrow_spacing);
            float smax = std::max(1e-6f,v.vmax);
            for(double kz : ks)
            {
                int k0 = std::clamp((int)(std::floor(kz)),0,NZ - 1), k1 = std::min(NZ - 1,k0 + 1);
                float tk = (float)(kz - k0);
                for(double r = sp * 0.5; r < NY; r += sp)
                {
                    for(double c = sp * 0.5; c < NX; c += sp)
                    {
                        int ci = (int)(c), ri = (int)(r);
                        size_t i0 = ((size_t)(k0) * NY + ri) * NX + ci, i1 = ((size_t)(k1) * NY + ri) * NX + ci;
                        if(!std::isfinite(f.values[i0]) || !std::isfinite(f.values[i1])) continue;
                        float uu = f.u[i0] + (f.u[i1] - f.u[i0]) * tk, vv = f.v[i0] + (f.v[i1] - f.v[i0]) * tk;
                        float ww = has_w? f.w[i0] + (f.w[i1] - f.w[i0]) * tk : 0.0f;
                        float spd = std::sqrt(uu * uu + vv * vv + ww * ww);
                        if(!(spd > 1e-6f)) continue;
                        // the direction in the view: the horizontal in cells, the vertical in levels of the exaggerated height
                        float a[3], b[3];
                        world(c,r,kz,a);
                        double len_cells = sp * 0.85 * v.arrow_size * (0.25 + 0.75 * std::min(1.0f,spd / smax));
                        double dc = uu / spd * len_cells, dr = rsign * vv / spd * len_cells;
                        // the vertical part: meters, shown with the exaggeration
                        double dzm = ww / spd * len_cells * cw;
                        world(c + dc,r + dr,kz,b);
                        b[2] += (float)(dzm * scale * v.exag);
                        float col[3];
                        color(spd,col);
                        push(a,col); push(b,col);
                        // the head: two short lines back from the tip, across in the horizontal
                        float dx = b[0] - a[0], dy = b[1] - a[1], dz = b[2] - a[2];
                        float L = std::sqrt(dx * dx + dy * dy + dz * dz);
                        if(L <= 0.0f) continue;
                        float hl = L * 0.3f;
                        float ux = dx / L, uy = dy / L, uz = dz / L;
                        float px = -uy, py = ux;
                        float pl = std::sqrt(px * px + py * py);
                        if(pl < 1e-6f) { px = 1.0f; py = 0.0f; pl = 1.0f; }
                        px /= pl; py /= pl;
                        for(int sgn = -1; sgn <= 1; sgn += 2)
                        {
                            float hpt[3] = {b[0] - ux * hl + sgn * px * hl * 0.5f,b[1] - uy * hl + sgn * py * hl * 0.5f,b[2] - uz * hl};
                            push(b,col); push(hpt,col);
                        }
                    }
                }
            }
        }
        //streamlines: traced in three dimensions from seeds at the slice or on every level
        if(v.show_streams)
        {
            FHStreamOptions o;
            o.spacing = std::max(1.0f,v.stream_spacing);
            o.step = 0.4;
            o.min_speed = 1e-3;
            o.min_length = 2.0;
            o.max_lines = 6000;
            std::vector<float> seeds;
            if(v.stream_levels == 0) seeds.push_back(std::clamp(v.slice_k,0.0f,(float)(NZ - 1)));
            std::vector<FHStreamline> lines = FHStreamlines3D(f,o,seeds);
            v.stream_lines = (int)(lines.size());
            for(const FHStreamline & l : lines)
            {
                for(size_t i = 1; i < l.x.size(); i++)
                {
                    float a[3], b[3], ca[3], cb[3];
                    world(l.x[i - 1],l.y[i - 1],l.z[i - 1],a);
                    world(l.x[i],l.y[i],l.z[i],b);
                    color(l.speed[i - 1],ca);
                    color(l.speed[i],cb);
                    push(a,ca); push(b,cb);
                }
            }
        }
    }
    v.vec_count = (GLsizei)(buf.size() / 6);
    glBindVertexArray(v.vao_vec);
    glBindBuffer(GL_ARRAY_BUFFER,v.vbo_vec);
    glBufferData(GL_ARRAY_BUFFER,(GLsizeiptr)(buf.size() * sizeof(float)),buf.empty()? nullptr : buf.data(),GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,6 * sizeof(float),nullptr);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1,3,GL_FLOAT,GL_FALSE,6 * sizeof(float),(void *)(3 * sizeof(float)));
    glBindVertexArray(0);
}

// renders the field into the framebuffer of the view (w x h pixels)
static void F3DRender(FHField3DView & v, int w, int h)
{
    FHField3D & f = *v.field;
    if(!v.uploaded) F3DUpload(v);
    if(v.cmap_uploaded != v.colormap)
    {
        unsigned char px[256 * 4];
        for(int i = 0; i < 256; i++)
        {
            float rgb[3];
            FHColorMapAt(v.colormap,(float)(i) / 255.0f,rgb);
            for(int c = 0; c < 3; c++) px[i * 4 + c] = (unsigned char)(rgb[c] * 255.0f);
            px[i * 4 + 3] = 255;
        }
        glBindTexture(GL_TEXTURE_2D,v.cmap);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,256,1,0,GL_RGBA,GL_UNSIGNED_BYTE,px);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
        v.cmap_uploaded = v.colormap;
    }
    if(v.show_transect && (v.tr_made_dir != v.transect_dir || v.tr_made_pos != v.transect_pos || v.tr_made_angle != v.transect_angle))
    {
        F3DMakeTransect(v);
    }
    //the framebuffer
    if(v.fbo == 0 || v.fw != w || v.fh != h)
    {
        if(v.fbo == 0)
        {
            glGenFramebuffers(1,&v.fbo);
            glGenTextures(1,&v.color);
            glGenTextures(1,&v.depth);
        }
        glBindTexture(GL_TEXTURE_2D,v.color);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glBindTexture(GL_TEXTURE_2D,v.depth);
        glTexImage2D(GL_TEXTURE_2D,0,GL_DEPTH_COMPONENT24,w,h,0,GL_DEPTH_COMPONENT,GL_UNSIGNED_INT,nullptr);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
        v.fw = w;
        v.fh = h;
    }
    glBindFramebuffer(GL_FRAMEBUFFER,v.fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,v.color,0);
    glFramebufferTexture2D(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_TEXTURE_2D,v.depth,0);
    glViewport(0,0,w,h);
    glClearColor(0.10f,0.12f,0.15f,1.0f);
    glClearDepth(1.0);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDepthMask(GL_TRUE);
    glDisable(GL_CULL_FACE);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_BLEND);

    //the box: world units, the larger side 2
    float scale = (float)(2.0 / std::max(f.width_m,f.height_m));
    float hx = (float)(f.width_m) * scale * 0.5f, hy = (float)(f.height_m) * scale * 0.5f;
    float gmin = 0.0f, gmax = 0.0f;
    if(!f.ground.empty())
    {
        gmin = *std::min_element(f.ground.begin(),f.ground.end());
        gmax = *std::max_element(f.ground.begin(),f.ground.end());
    }
    float top_elev = f.terrain_following? gmax + f.levels.back() : std::max(gmax,f.levels.back());
    float bottom_elev = f.terrain_following || !f.ground.empty()? gmin : std::min(0.0f,f.levels.front());
    if(f.ground.empty() && !f.terrain_following) gmin = bottom_elev;
    float ztop = (top_elev - gmin) * scale * v.exag;
    float zbot = (bottom_elev - gmin) * scale * v.exag;
    //the camera
    float eye[3] = {v.target[0] + v.dist * std::cos(v.pitch) * std::sin(v.yaw),v.target[1] - v.dist * std::cos(v.pitch) * std::cos(v.yaw),v.target[2] + ztop * 0.3f + v.dist * std::sin(v.pitch)};
    float tgt[3] = {v.target[0],v.target[1],v.target[2] + ztop * 0.3f};
    float up[3] = {0.0f,0.0f,1.0f};
    FHMat4 vp = FHMul(FHPerspective(0.75f,(float)(w) / (float)(std::max(1,h)),0.01f,100.0f),FHLookAt(eye,tgt,up));
    FHMat4 ivp{};
    FHInverse(vp,ivp);

    auto common = [&](GLuint p)
    {
        glUseProgram(p);
        glUniform1i(glGetUniformLocation(p,"u_vol"),0);
        glUniform1i(glGetUniformLocation(p,"u_ground"),1);
        glUniform1i(glGetUniformLocation(p,"u_cmap"),2);
        std::vector<float> lv(64,0.0f);
        for(int i = 0; i < f.nz && i < 64; i++) lv[(size_t)(i)] = f.levels[(size_t)(i)];
        glUniform1fv(glGetUniformLocation(p,"u_levels"),64,lv.data());
        glUniform1i(glGetUniformLocation(p,"u_nz"),f.nz);
        glUniform1i(glGetUniformLocation(p,"u_tf"),f.terrain_following? 1 : 0);
        glUniform1f(glGetUniformLocation(p,"u_scale"),scale);
        glUniform1f(glGetUniformLocation(p,"u_exag"),v.exag);
        glUniform1f(glGetUniformLocation(p,"u_gmin"),gmin);
        glUniform2f(glGetUniformLocation(p,"u_half"),hx,hy);
        glUniform1f(glGetUniformLocation(p,"u_vmin"),v.vmin);
        glUniform1f(glGetUniformLocation(p,"u_vmax"),v.vmax);
        glUniform1i(glGetUniformLocation(p,"u_hasground"),f.ground.empty()? 0 : 1);
        glUniformMatrix4fv(glGetUniformLocation(p,"u_vp"),1,GL_FALSE,vp.data());
    };
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_3D,v.vol);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D,v.ground);
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D,v.cmap);

    //the ground, the slice and the transect
    common(v.p_surface);
    if(v.show_ground)
    {
        glUniform1i(glGetUniformLocation(v.p_surface,"u_mode"),0);
        glUniform1f(glGetUniformLocation(v.p_surface,"u_alpha"),1.0f);
        glBindVertexArray(v.vao_grid);
        glDrawElements(GL_TRIANGLES,v.grid_count,GL_UNSIGNED_INT,nullptr);
    }
    if(v.show_slice)
    {
        glUniform1i(glGetUniformLocation(v.p_surface,"u_mode"),1);
        glUniform1f(glGetUniformLocation(v.p_surface,"u_k"),std::clamp(v.slice_k,0.0f,(float)(f.nz - 1)));
        glUniform1f(glGetUniformLocation(v.p_surface,"u_alpha"),1.0f);
        glBindVertexArray(v.vao_grid);
        glDrawElements(GL_TRIANGLES,v.grid_count,GL_UNSIGNED_INT,nullptr);
    }
    if(v.show_transect && v.tr_count > 0)
    {
        glUniform1i(glGetUniformLocation(v.p_surface,"u_mode"),2);
        glUniform1f(glGetUniformLocation(v.p_surface,"u_alpha"),1.0f);
        glBindVertexArray(v.vao_tr);
        glDrawElements(GL_TRIANGLES,v.tr_count,GL_UNSIGNED_INT,nullptr);
    }
    //the edges of the cube
    if(v.show_box)
    {
        float b[8][3] = {{-hx,-hy,zbot},{hx,-hy,zbot},{hx,hy,zbot},{-hx,hy,zbot},{-hx,-hy,ztop},{hx,-hy,ztop},{hx,hy,ztop},{-hx,hy,ztop}};
        int e[12][2] = {{0,1},{1,2},{2,3},{3,0},{4,5},{5,6},{6,7},{7,4},{0,4},{1,5},{2,6},{3,7}};
        std::vector<float> lines;
        for(auto & ed : e) for(int k = 0; k < 2; k++) for(int c = 0; c < 3; c++) lines.push_back(b[ed[k]][c]);
        glUseProgram(v.p_line);
        glUniformMatrix4fv(glGetUniformLocation(v.p_line,"u_vp"),1,GL_FALSE,vp.data());
        glUniform4f(glGetUniformLocation(v.p_line,"u_color"),0.85f,0.88f,0.92f,1.0f);
        glBindVertexArray(v.vao_line);
        glBindBuffer(GL_ARRAY_BUFFER,v.vbo_line);
        glBufferData(GL_ARRAY_BUFFER,(GLsizeiptr)(lines.size() * sizeof(float)),lines.data(),GL_DYNAMIC_DRAW);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,0,nullptr);
        glDrawArrays(GL_LINES,0,24);
    }
    //the arrows and streamlines of the vectors (before the volume: they stop its rays as the slices do)
    if((v.show_arrows || v.show_streams) && f.HasVectors() && v.p_cline != 0)
    {
        F3DMakeVectors(v,scale,hx,hy,gmin);
        if(v.vec_count > 0)
        {
            glUseProgram(v.p_cline);
            glUniformMatrix4fv(glGetUniformLocation(v.p_cline,"u_vp"),1,GL_FALSE,vp.data());
            glBindVertexArray(v.vao_vec);
            glDrawArrays(GL_LINES,0,v.vec_count);
        }
    }
    //the volume: rays through the field, stopped by what was drawn (the depth, read as a texture: detached from the
    //framebuffer while it is read)
    if(v.show_volume)
    {
        glFramebufferTexture2D(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_TEXTURE_2D,0,0);
        glDisable(GL_DEPTH_TEST);
        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE,GL_ONE_MINUS_SRC_ALPHA);
        common(v.p_volume);
        glActiveTexture(GL_TEXTURE3);
        glBindTexture(GL_TEXTURE_2D,v.depth);
        glUniform1i(glGetUniformLocation(v.p_volume,"u_depth"),3);
        glUniformMatrix4fv(glGetUniformLocation(v.p_volume,"u_ivp"),1,GL_FALSE,ivp.data());
        glUniform3f(glGetUniformLocation(v.p_volume,"u_bmin"),-hx,-hy,zbot);
        glUniform3f(glGetUniformLocation(v.p_volume,"u_bmax"),hx,hy,ztop);
        glUniform1f(glGetUniformLocation(v.p_volume,"u_opacity"),v.opacity);
        glUniform1f(glGetUniformLocation(v.p_volume,"u_threshold"),v.threshold);
        glUniform1i(glGetUniformLocation(v.p_volume,"u_steps"),std::clamp(v.steps,16,1024));
        glBindVertexArray(v.vao_quad);
        glDrawArrays(GL_TRIANGLES,0,6);
        glBindTexture(GL_TEXTURE_2D,0);
        glActiveTexture(GL_TEXTURE0);
        glDisable(GL_BLEND);
    }
    // the state of the interface again
    glBindVertexArray(0);
    glUseProgram(0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_3D,0);
    glBindTexture(GL_TEXTURE_2D,0);
    glBindFramebuffer(GL_FRAMEBUFFER,0);
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
}

void FHShell::DrawField3D()
{
    FHField3DView & v = *F3D();
    if(!v.open || !v.field)
    {
        return;
    }
    FHField3D & f = *v.field;
    const FHUI::Palette & c = FHUI::Colors();
    float s = FHUI::Scale();
    ImGuiIO & io = ImGui::GetIO();
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f,io.DisplaySize.y * 0.5f),ImGuiCond_Appearing,ImVec2(0.5f,0.5f));
    ImGui::SetNextWindowSize(FHUI::FitScreen(ImVec2(1000.0f * s,640.0f * s)),ImGuiCond_Appearing);
    std::string title = std::string(ICON_LC_BOX "  3D field: ") + f.name + "###field3d";
    if(!ImGui::Begin(title.c_str(),&v.open,ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings))
    {
        ImGui::End();
        return;
    }
    //the settings
    ImGui::BeginChild("##f3dset",ImVec2(270.0f * s,-1.0f),true);
    ImGui::TextColored(c.text_secondary,"%d x %d cells, %d levels (%.0f to %.0f m%s)",f.nx,f.ny,f.nz,f.levels.front(),f.levels.back(),f.terrain_following? " above the ground" : "");
    ImGui::SeparatorText("Values");
    ImGui::SetNextItemWidth(-1.0f);
    ImGui::Combo("##cmap",&v.colormap,s_F3DMaps,5);
    // the color bar
    {
        ImVec2 p = ImGui::GetCursorScreenPos();
        float bw = ImGui::GetContentRegionAvail().x, bh = 12.0f * s;
        ImDrawList * dl = ImGui::GetWindowDrawList();
        for(int i = 0; i < 64; i++)
        {
            float rgb[3];
            FHColorMapAt(v.colormap,(float)(i) / 63.0f,rgb);
            dl->AddRectFilled(ImVec2(p.x + bw * (float)(i) / 64.0f,p.y),ImVec2(p.x + bw * (float)(i + 1) / 64.0f + 1.0f,p.y + bh),IM_COL32((int)(rgb[0] * 255),(int)(rgb[1] * 255),(int)(rgb[2] * 255),255));
        }
        ImGui::Dummy(ImVec2(bw,bh));
    }
    ImGui::SetNextItemWidth(120.0f * s);
    ImGui::DragFloat("Minimum",&v.vmin,(f.vmax - f.vmin) * 0.005f);
    ImGui::SetNextItemWidth(120.0f * s);
    ImGui::DragFloat("Maximum",&v.vmax,(f.vmax - f.vmin) * 0.005f);
    if(ImGui::SmallButton("Full range")) { v.vmin = f.vmin; v.vmax = f.vmax; }
    ImGui::SeparatorText("Slice");
    ImGui::Checkbox("Horizontal slice",&v.show_slice);
    ImGui::SetNextItemWidth(-1.0f);
    float hk = v.slice_k;
    int i0 = (int)(std::floor(hk)), i1 = std::min(f.nz - 1,i0 + 1);
    float hm = f.levels[(size_t)(i0)] + (f.levels[(size_t)(i1)] - f.levels[(size_t)(i0)]) * (hk - (float)(i0));
    char lbl[64];
    std::snprintf(lbl,sizeof(lbl),"%.1f m",hm);
    ImGui::SliderFloat("##slicek",&v.slice_k,0.0f,(float)(f.nz - 1),lbl);
    ImGui::SeparatorText("Transect");
    ImGui::Checkbox("Vertical transect",&v.show_transect);
    ImGui::RadioButton("East-west",&v.transect_dir,0);
    ImGui::SameLine();
    ImGui::RadioButton("North-south",&v.transect_dir,1);
    ImGui::SameLine();
    ImGui::RadioButton("Angle",&v.transect_dir,2);
    ImGui::SetNextItemWidth(-1.0f);
    ImGui::SliderFloat("##trpos",&v.transect_pos,0.0f,1.0f,"position %.2f");
    if(v.transect_dir == 2)
    {
        ImGui::SetNextItemWidth(-1.0f);
        ImGui::SliderFloat("##trang",&v.transect_angle,-90.0f,90.0f,"%.0f degrees");
    }
    if(f.HasVectors())
    {
        ImGui::SeparatorText("Vectors");
        ImGui::Checkbox("Arrows",&v.show_arrows);
        if(v.show_arrows)
        {
            ImGui::RadioButton("At the slice##ar",&v.arrow_levels,0);
            ImGui::SameLine();
            ImGui::RadioButton("Every level##ar",&v.arrow_levels,1);
            ImGui::SetNextItemWidth(-1.0f);
            ImGui::SliderFloat("##arsp",&v.arrow_spacing,1.0f,40.0f,"every %.0f cells");
            ImGui::SetNextItemWidth(-1.0f);
            ImGui::SliderFloat("##arsz",&v.arrow_size,0.2f,4.0f,"size %.1f");
        }
        ImGui::Checkbox("Streamlines",&v.show_streams);
        if(v.show_streams)
        {
            ImGui::RadioButton("From the slice##st",&v.stream_levels,0);
            ImGui::SameLine();
            ImGui::RadioButton("Every level##st",&v.stream_levels,1);
            ImGui::SetNextItemWidth(-1.0f);
            ImGui::SliderFloat("##stsp",&v.stream_spacing,2.0f,40.0f,"%.0f cells apart");
            ImGui::TextColored(c.text_disabled,"%d lines, colored by the speed",v.stream_lines);
        }
    }
    ImGui::SeparatorText("Volume");
    ImGui::Checkbox("Volume rendering",&v.show_volume);
    ImGui::SetNextItemWidth(-1.0f);
    ImGui::SliderFloat("##opac",&v.opacity,0.1f,40.0f,"opacity %.1f",ImGuiSliderFlags_Logarithmic);
    ImGui::SetNextItemWidth(-1.0f);
    ImGui::SliderFloat("##thr",&v.threshold,0.0f,0.95f,"threshold %.2f");
    ImGui::SetNextItemWidth(-1.0f);
    ImGui::SliderInt("##steps",&v.steps,32,768,"%d steps");
    ImGui::SeparatorText("View");
    ImGui::SetNextItemWidth(-1.0f);
    ImGui::SliderFloat("##exag",&v.exag,1.0f,200.0f,"exaggeration %.1fx",ImGuiSliderFlags_Logarithmic);
    ImGui::Checkbox("Box",&v.show_box);
    ImGui::SameLine();
    ImGui::Checkbox("Ground",&v.show_ground);
    if(ImGui::SmallButton("Reset the camera")) { v.yaw = 0.6f; v.pitch = 0.55f; v.dist = 3.2f; v.target[0] = v.target[1] = v.target[2] = 0.0f; }
    ImGui::TextColored(c.text_secondary,"Drag: rotate, right drag: move, wheel: zoom");
    if(!v.shader_log.empty())
    {
        ImGui::TextColored(c.error,"Shaders: %s",v.shader_log.substr(0,400).c_str());
    }
    ImGui::EndChild();
    ImGui::SameLine();
    //the view
    ImVec2 avail = ImGui::GetContentRegionAvail();
    ImVec2 sc = io.DisplayFramebufferScale;
    int w = std::max(64,(int)(avail.x * sc.x)), h = std::max(64,(int)(avail.y * sc.y));
    F3DRender(v,w,h);
    ImGui::Image((ImTextureID)(intptr_t)(v.color),avail,ImVec2(0,1),ImVec2(1,0));
    if(ImGui::IsItemHovered())
    {
        if(ImGui::IsMouseDragging(ImGuiMouseButton_Left))
        {
            v.yaw += io.MouseDelta.x * 0.008f;
            v.pitch = std::clamp(v.pitch + io.MouseDelta.y * 0.008f,-0.1f,1.55f);
        }
        if(ImGui::IsMouseDragging(ImGuiMouseButton_Right))
        {
            float k = v.dist * 0.0016f;
            v.target[0] -= (std::cos(v.yaw) * io.MouseDelta.x - std::sin(v.yaw) * io.MouseDelta.y) * k;
            v.target[1] -= (std::sin(v.yaw) * io.MouseDelta.x + std::cos(v.yaw) * io.MouseDelta.y) * k;
        }
        if(io.MouseWheel != 0.0f)
        {
            v.dist = std::clamp(v.dist * std::pow(0.9f,io.MouseWheel),0.2f,20.0f);
        }
    }
    ImGui::End();
}

#endif
