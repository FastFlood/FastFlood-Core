#ifndef FHVECTORDRAW_H
#define FHVECTORDRAW_H

/*
 * Drawing of vector data on the map: lines as quads with a width in pixels and smooth (anti-aliased) edges, polygon
 * fills as triangles and points as round dots. Coordinates are stored relative to an origin near the data, so large
 * coordinates (web mercator meters) keep their precision on the gpu.
 * Styles: lines and outlines dashed (a pattern of pixels on and off along the line, continuous over the vertices of a
 * line), polygons filled solid or with a pattern (hatch, cross hatch, dots) over a background, outlines of polygons in
 * their own style, points as icons (built-in SVG icons, SVG files; see fhsvgicons.h).
 */

#include "../../../common/defines.h"

#if FF_HAS_VISUAL

#include <vector>
#include <memory>
#include <cmath>
#include <algorithm>
#include "glad/glad.h"
#include "../../gl/glutil.h"
#include "../../gl/openglmsaarendertarget.h"
#include "../maplayerstyle.h"
#include "../../colorgradient.h"
#include <string>
#include <map>
#include "../../../geospatial/shape/vectorgeometrylist.h"
#include "../../../geospatial/shape/boundingbox.h"
#include "fhsvgicons.h"
#include "fhvectorstyle.h"

class FHVectorDraw
{
    struct Mesh
    {
        GLuint vao = 0, vbo = 0;
        int count = 0;
    };
    Mesh m_Lines, m_Outlines, m_Fills, m_Points;
    double m_OX = 0.0, m_OY = 0.0;
    bool m_Built = false;
    //(the texture of the icon of the points, shared by all drawings with the same icon (the tiles of a large layer), and
    //what it was made from)
    GLuint m_IconTex = 0;
    std::string m_IconKey;
    static GLuint s_LineProg, s_FillProg, s_IconProg;

    static const char * LineVS()
    {
        return R"(#version 330 core
layout(location = 0) in vec2 a;      // start of the segment (relative to the origin)
layout(location = 1) in vec2 b;      // end of the segment
layout(location = 2) in vec2 corner; // x: 0 start, 1 end; y: -1 or 1 side
layout(location = 3) in vec4 vcolor; // color of the feature (alpha below 0: the color of the style)
layout(location = 4) in float dist0; // distance along the line at the start of the segment (map units)
uniform vec2 center;                 // center of the view relative to the origin
uniform vec2 halfsize;               // half the size of the view (map units)
uniform vec2 pixels;                 // size of the target (pixels)
uniform float halfwidth;             // half the line width (pixels), with one pixel for the smooth edge
out float side;
out float along;                     // for points: the distance along (with side: a round dot)
out float lpos;                      // pixels along the line (for dashes)
out vec4 fcolor;
void main()
{
    fcolor = vcolor;
    vec2 na = (a - center)/halfsize;
    vec2 nb = (b - center)/halfsize;
    vec2 sa = na * pixels * 0.5;
    vec2 sb = nb * pixels * 0.5;
    vec2 d = sb - sa;
    float l = length(d);
    vec2 dir = l > 1e-6? d/l : vec2(1.0,0.0);
    vec2 n = vec2(-dir.y,dir.x);
    //(a point is a segment of no length: the full width along it too, made round in the fragment shader)
    float cap = l > 1e-6? 0.5 : 1.0;
    vec2 s = mix(sa,sb,corner.x) + n * corner.y * halfwidth + dir * (corner.x * 2.0 - 1.0) * halfwidth * cap;
    side = corner.y * halfwidth;
    along = (corner.x * 2.0 - 1.0) * halfwidth;
    lpos = dist0 * pixels.x * 0.5 / halfsize.x + corner.x * l + (corner.x * 2.0 - 1.0) * halfwidth * cap;
    gl_Position = vec4(s/(pixels * 0.5),0.0,1.0);
}
)";
    }
    static const char * LineFS()
    {
        return R"(#version 330 core
in float side;
in float along;
in float lpos;
in vec4 fcolor;
uniform vec4 color;
uniform float halfwidth;
uniform float alpha;
uniform int dots;                    // points: round dots with a white edge
uniform vec4 dash;                   // pixels on, off, on, off (all 0: solid)
out vec4 fragcolor;
void main()
{
    float dist = dots != 0? length(vec2(along,side)) : abs(side);
    float a = clamp(halfwidth - dist,0.0,1.0);
    float total = dash.x + dash.y + dash.z + dash.w;
    if(dots == 0 && total > 0.0)
    {
        //(on in the first or third part of the pattern; smooth over a pixel at the ends of a dash)
        float m = mod(lpos,total);
        float e1 = dash.x, s2 = dash.x + dash.y, e2 = s2 + dash.z;
        float on = 0.0;
        if(m < e1) on = clamp(min(m,e1 - m) + 0.5,0.0,1.0);
        else if(dash.z > 0.0 && m >= s2 && m < e2) on = clamp(min(m - s2,e2 - m) + 0.5,0.0,1.0);
        a *= on;
        if(a <= 0.0) discard;
    }
    vec4 c = fcolor.a < 0.0? color : vec4(fcolor.rgb,fcolor.a * alpha);
    if(dots != 0)
    {
        //(a white ring of about 1.5 pixels at the edge)
        float ring = clamp(dist - (halfwidth - 2.5),0.0,1.0);
        c.rgb = mix(c.rgb,vec3(1.0),ring);
    }
    fragcolor = vec4(c.rgb,c.a * a);
}
)";
    }
    static const char * FillVS()
    {
        return R"(#version 330 core
layout(location = 0) in vec2 p;
layout(location = 1) in vec4 vcolor;
uniform vec2 center;
uniform vec2 halfsize;
out vec4 fcolor;
void main()
{
    fcolor = vcolor;
    gl_Position = vec4((p - center)/halfsize,0.0,1.0);
}
)";
    }
    static const char * FillFS()
    {
        return R"(#version 330 core
in vec4 fcolor;
uniform vec4 color;
uniform float alpha;
uniform int pattern;                 // 0 solid, 1 hatch, 2 cross hatch, 3 dots, 4 none
uniform float spacing;               // pixels between the lines or dots of a pattern
uniform float lwidth;                // width of the lines (diameter of the dots) of a pattern (pixels)
uniform float angle;                 // radians
uniform vec4 background;             // behind a pattern
out vec4 fragcolor;
float stripe(vec2 q, float ang)
{
    float u = dot(q,vec2(cos(ang),sin(ang)));
    float d = abs(mod(u + 0.5 * spacing,spacing) - 0.5 * spacing);
    return clamp(0.5 * lwidth - d + 0.5,0.0,1.0);
}
void main()
{
    vec4 c = fcolor.a < 0.0? color : vec4(fcolor.rgb,fcolor.a * alpha);
    if(pattern == 0) { fragcolor = c; return; }
    if(pattern == 4) discard;
    vec2 q = gl_FragCoord.xy;
    float cov = 0.0;
    if(pattern == 1) cov = stripe(q,angle);
    else if(pattern == 2) cov = max(stripe(q,angle),stripe(q,angle + 1.5707963));
    else
    {
        vec2 r = vec2(dot(q,vec2(cos(angle),sin(angle))),dot(q,vec2(-sin(angle),cos(angle))));
        vec2 g = mod(r,spacing) - 0.5 * spacing;
        cov = clamp(0.5 * lwidth - length(g) + 0.5,0.0,1.0);
    }
    vec4 bg = vec4(background.rgb,background.a * alpha);
    vec4 o = mix(bg,vec4(c.rgb,c.a),cov);
    if(o.a <= 0.002) discard;
    fragcolor = o;
}
)";
    }
    static const char * IconVS()
    {
        return R"(#version 330 core
layout(location = 0) in vec2 a;      // the point (relative to the origin)
layout(location = 2) in vec2 corner; // x: 0 or 1; y: -1 or 1
uniform vec2 center;
uniform vec2 halfsize;
uniform vec2 pixels;
uniform float halficon;              // half the size of the icon (pixels)
out vec2 uv;
void main()
{
    vec2 s = (a - center)/halfsize * pixels * 0.5;
    vec2 off = vec2(corner.x * 2.0 - 1.0,corner.y) * halficon;
    uv = vec2(corner.x,0.5 - 0.5 * corner.y);
    gl_Position = vec4((s + off)/(pixels * 0.5),0.0,1.0);
}
)";
    }
    static const char * IconFS()
    {
        return R"(#version 330 core
in vec2 uv;
uniform sampler2D icon;
uniform float alpha;
out vec4 fragcolor;
void main()
{
    vec4 c = texture(icon,uv);
    if(c.a <= 0.003) discard;
    fragcolor = vec4(c.rgb,c.a * alpha);
}
)";
    }

    static void Upload(Mesh & m, const std::vector<float> & data, int stride_floats, const std::vector<int> & layout)
    {
        if(m.vao == 0)
        {
            glad_glGenVertexArrays(1,&m.vao);
            glad_glGenBuffers(1,&m.vbo);
        }
        glad_glBindVertexArray(m.vao);
        glad_glBindBuffer(GL_ARRAY_BUFFER,m.vbo);
        glad_glBufferData(GL_ARRAY_BUFFER,data.size() * sizeof(float),data.empty()? nullptr : data.data(),GL_STATIC_DRAW);
        int off = 0;
        for(size_t i = 0; i < layout.size(); i++)
        {
            glad_glEnableVertexAttribArray((GLuint)(i));
            glad_glVertexAttribPointer((GLuint)(i),layout[i],GL_FLOAT,GL_FALSE,stride_floats * sizeof(float),(void*)(off * sizeof(float)));
            off += layout[i];
        }
        glad_glBindVertexArray(0);
        m.count = (int)(data.size()/std::max(1,stride_floats));
    }

    // a segment as two triangles (6 vertices of a, b, corner, color, distance along the line at a)
    inline void AddSegment(std::vector<float> & v, float ax, float ay, float bx, float by, const ColorF & col, float d0 = 0.0f)
    {
        static const float c[6][2] = {{0,-1},{1,-1},{1,1},{0,-1},{1,1},{0,1}};
        for(int k = 0; k < 6; k++)
        {
            v.insert(v.end(),{ax,ay,bx,by,c[k][0],c[k][1],col.r,col.g,col.b,col.a,d0});
        }
    }

    // the color of a feature from its value (or no color: the style decides)
    static ColorF ValueColor(const std::vector<float> * values, int feature, const ColorGradient * g, double vmin, double vmax)
    {
        if(values == nullptr || g == nullptr || feature < 0 || feature >= (int)(values->size()) || !std::isfinite((*values)[feature]))
        {
            return ColorF(0.0f,0.0f,0.0f,-1.0f);
        }
        float t = (float)(((*values)[feature] - vmin)/std::max(1e-12,vmax - vmin));
        ColorGradient gc = *g;
        return gc.ColorAt(std::max(0.0f,std::min(1.0f,t)));
    }

    // the texture of an icon (made once per icon, size and color, for all drawings; 0: the icon could not be made)
    bool IconTexture(const std::string & icon, int size, const std::string & color)
    {
        std::string key = icon + "|" + std::to_string(size) + "|" + color;
        if(key == m_IconKey) return m_IconTex != 0;
        static std::map<std::string,GLuint> textures;
        auto it = textures.find(key);
        if(it != textures.end())
        {
            m_IconKey = key;
            m_IconTex = it->second;
            return m_IconTex != 0;
        }
        std::vector<unsigned char> rgba;
        std::string err;
        m_IconKey = key;
        m_IconTex = 0;
        if(!FHRasterizeIcon(icon,size,color,rgba,err)) { textures[key] = 0; return false; }
        glad_glGenTextures(1,&m_IconTex);
        textures[key] = m_IconTex;
        glad_glBindTexture(GL_TEXTURE_2D,m_IconTex);
        glad_glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,size,size,0,GL_RGBA,GL_UNSIGNED_BYTE,rgba.data());
        glad_glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
        glad_glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glad_glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
        glad_glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
        glad_glBindTexture(GL_TEXTURE_2D,0);
        return true;
    }

public:
    ~FHVectorDraw()
    {
        for(Mesh * m : {&m_Lines,&m_Outlines,&m_Fills,&m_Points})
        {
            if(m->vao != 0)
            {
                glad_glDeleteVertexArrays(1,&m->vao);
                glad_glDeleteBuffers(1,&m->vbo);
            }
        }
    }

    bool IsBuilt() const { return m_Built; }
    // what the colors were made from (attribute, gradient and range), to rebuild when it changes
    std::string m_ColorKey;

    // the memory of the meshes on the gpu (bytes)
    size_t GpuBytes() const
    {
        return sizeof(float) * (size_t)(11 * (m_Lines.count + m_Outlines.count + m_Points.count) + 6 * m_Fills.count);
    }

    // builds the meshes from geometry that is relative to (ox, oy) in the coordinates of the map already (the tiles of
    // large layers: float precision over a tile only, whatever the size of the coordinates)
    void BuildAt(const GLGeometryList & g, double ox, double oy, const std::vector<float> * values = nullptr, const ColorGradient * grad = nullptr, double vmin = 0.0, double vmax = 1.0)
    {
        m_OX = ox;
        m_OY = oy;
        BuildRelative(g,0.0f,0.0f,values,grad,vmin,vmax);
    }

    // builds the meshes from the geometry (coordinates of the map)
    // values: a value for every feature (colors from the gradient between vmin and vmax), or none (the colors of the style)
    void Build(const GLGeometryList & g, const std::vector<float> * values = nullptr, const ColorGradient * grad = nullptr, double vmin = 0.0, double vmax = 1.0)
    {
        //the origin: the first coordinate found
        bool has_origin = false;
        auto origin = [&](float x, float y)
        {
            if(!has_origin && std::isfinite(x) && std::isfinite(y))
            {
                m_OX = x;
                m_OY = y;
                has_origin = true;
            }
        };
        if(!g.Line_Lines_x.empty()) origin(g.Line_Lines_x[0],g.Line_Lines_y[0]);
        if(!g.Polygon_Lines_x.empty()) origin(g.Polygon_Lines_x[0],g.Polygon_Lines_y[0]);
        if(!g.Polygon_Triangles_x.empty()) origin(g.Polygon_Triangles_x[0],g.Polygon_Triangles_y[0]);
        if(!g.PointPoint_x.empty()) origin(g.PointPoint_x[0],g.PointPoint_y[0]);
        BuildRelative(g,(float)(m_OX),(float)(m_OY),values,grad,vmin,vmax);
    }

private:
    // the meshes from geometry minus (ox, oy)
    void BuildRelative(const GLGeometryList & g, float ox, float oy, const std::vector<float> * values, const ColorGradient * grad, double vmin, double vmax)
    {
        auto ok = [](float a, float b, float c, float d){ return std::isfinite(a) && std::isfinite(b) && std::isfinite(c) && std::isfinite(d); };

        //lines and the outlines of polygons: segments, with the distance along the line (it continues where a segment
        //starts at the end of the previous one of the same feature)
        auto segments = [&](const std::vector<float> & x, const std::vector<float> & y, const std::vector<int> & idx, Mesh & mesh)
        {
            std::vector<float> lines;
            float dist = 0.0f;
            int lastf = -2;
            float lx = NAN, ly = NAN;
            for(size_t i = 0; i + 1 < x.size() && i + 1 < y.size(); i += 2)
            {
                if(ok(x[i],y[i],x[i+1],y[i+1]))
                {
                    int f = i < idx.size()? idx[i] : -1;
                    if(f != lastf || x[i] != lx || y[i] != ly) dist = 0.0f;
                    AddSegment(lines,x[i] - ox,y[i] - oy,x[i+1] - ox,y[i+1] - oy,ValueColor(values,f,grad,vmin,vmax),dist);
                    dist += std::hypot(x[i+1] - x[i],y[i+1] - y[i]);
                    lastf = f; lx = x[i+1]; ly = y[i+1];
                }
            }
            Upload(mesh,lines,11,{2,2,2,4,1});
        };
        segments(g.Line_Lines_x,g.Line_Lines_y,g.Line_Lines_index,m_Lines);
        segments(g.Polygon_Lines_x,g.Polygon_Lines_y,g.Polygon_Lines_index,m_Outlines);

        std::vector<float> fills;
        const std::vector<float> & tx = g.Polygon_Triangles_x;
        const std::vector<float> & ty = g.Polygon_Triangles_y;
        for(size_t i = 0; i + 2 < tx.size() && i + 2 < ty.size(); i += 3)
        {
            if(ok(tx[i],ty[i],tx[i+1],ty[i+1]) && std::isfinite(tx[i+2]) && std::isfinite(ty[i+2]))
            {
                int f = i < g.Polygon_Triangles_index.size()? g.Polygon_Triangles_index[i] : -1;
                ColorF c = ValueColor(values,f,grad,vmin,vmax);
                for(int k = 0; k < 3; k++)
                {
                    fills.insert(fills.end(),{tx[i+k] - ox,ty[i+k] - oy,c.r,c.g,c.b,c.a});
                }
            }
        }
        Upload(m_Fills,fills,6,{2,4});

        //points: a zero length segment, drawn with round width (or an icon)
        std::vector<float> pts;
        for(size_t i = 0; i < g.PointPoint_x.size() && i < g.PointPoint_y.size(); i++)
        {
            float x = g.PointPoint_x[i] - ox, y = g.PointPoint_y[i] - oy;
            if(std::isfinite(x) && std::isfinite(y))
            {
                AddSegment(pts,x,y,x,y,ColorF(0.0f,0.0f,0.0f,-1.0f));
            }
        }
        Upload(m_Points,pts,11,{2,2,2,4,1});
        m_Built = true;
    }

public:

    // draws into the target, view is the extent of the map that the target shows
    void Draw(std::shared_ptr<GLMSAARenderTarget> target, const BoundingBox & view, const MapLayerStyle & st)
    {
        if(!m_Built || !target)
        {
            return;
        }
        if(s_LineProg == 0)
        {
            s_LineProg = initShadersFromStrings(LineVS(),LineFS());
            s_FillProg = initShadersFromStrings(FillVS(),FillFS());
            s_IconProg = initShadersFromStrings(IconVS(),IconFS());
        }
        target->SetPrimaryAsTarget();
        glad_glViewport(0,0,target->GetWidth(),target->GetHeight());
        glad_glDisable(GL_DEPTH_TEST);
        glad_glEnable(GL_BLEND);
        glad_glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
        float cx = (float)(0.5 * (view.GetMinX() + view.GetMaxX()) - m_OX);
        float cy = (float)(0.5 * (view.GetMinY() + view.GetMaxY()) - m_OY);
        float hx = (float)(0.5 * std::fabs(view.GetSizeX()));
        float hy = (float)(0.5 * std::fabs(view.GetSizeY()));
        float alpha = (float)(1.0 - st.m_transparency);

        if(m_Fills.count > 0 && st.m_FillStyle.m_PatternKind != 4)
        {
            glad_glUseProgram(s_FillProg);
            glad_glUniform2f(glad_glGetUniformLocation(s_FillProg,"center"),cx,cy);
            glad_glUniform2f(glad_glGetUniformLocation(s_FillProg,"halfsize"),hx,hy);
            const ColorF & c = st.m_FillStyle.m_Color1;
            glad_glUniform4f(glad_glGetUniformLocation(s_FillProg,"color"),c.r,c.g,c.b,c.a * alpha);
            glad_glUniform1f(glad_glGetUniformLocation(s_FillProg,"alpha"),alpha);
            glad_glUniform1i(glad_glGetUniformLocation(s_FillProg,"pattern"),(st.m_FillStyle.m_PatternKind == 0 && st.m_FillStyle.m_IsLines)? 1 : std::max(0,std::min(4,st.m_FillStyle.m_PatternKind)));
            glad_glUniform1f(glad_glGetUniformLocation(s_FillProg,"spacing"),std::max(2.0f,st.m_FillStyle.m_LineSpacing));
            glad_glUniform1f(glad_glGetUniformLocation(s_FillProg,"lwidth"),std::max(0.3f,st.m_FillStyle.m_LineSize));
            glad_glUniform1f(glad_glGetUniformLocation(s_FillProg,"angle"),st.m_FillStyle.m_LineAngle * 3.14159265f / 180.0f);
            const ColorF & b = st.m_FillStyle.m_Color2;
            glad_glUniform4f(glad_glGetUniformLocation(s_FillProg,"background"),b.r,b.g,b.b,b.a);
            glad_glBindVertexArray(m_Fills.vao);
            glad_glDrawArrays(GL_TRIANGLES,0,m_Fills.count);
        }
        auto lines = [&](Mesh & m, const ColorF & c, float width, const std::vector<int> & pattern, int dots = 0)
        {
            if(m.count == 0 || width <= 0.0f)
            {
                return;
            }
            glad_glUseProgram(s_LineProg);
            glad_glUniform2f(glad_glGetUniformLocation(s_LineProg,"center"),cx,cy);
            glad_glUniform2f(glad_glGetUniformLocation(s_LineProg,"halfsize"),hx,hy);
            glad_glUniform2f(glad_glGetUniformLocation(s_LineProg,"pixels"),(float)(target->GetWidth()),(float)(target->GetHeight()));
            glad_glUniform1f(glad_glGetUniformLocation(s_LineProg,"halfwidth"),0.5f * std::max(0.5f,width) + 0.5f);
            glad_glUniform4f(glad_glGetUniformLocation(s_LineProg,"color"),c.r,c.g,c.b,c.a * alpha);
            glad_glUniform1f(glad_glGetUniformLocation(s_LineProg,"alpha"),alpha);
            glad_glUniform1i(glad_glGetUniformLocation(s_LineProg,"dots"),dots);
            float d[4] = {0,0,0,0};
            for(size_t k = 0; k < pattern.size() && k < 4; k++) d[k] = (float)(std::max(0,pattern[k]));
            glad_glUniform4f(glad_glGetUniformLocation(s_LineProg,"dash"),d[0],d[1],d[2],d[3]);
            glad_glBindVertexArray(m.vao);
            glad_glDrawArrays(GL_TRIANGLES,0,m.count);
        };
        static const std::vector<int> solid;
        const VectorLineStyle & ol = st.m_OwnOutline? st.m_OutlineStyle : st.m_LineStyle;
        lines(m_Outlines,ol.m_Color1,ol.m_Size,ol.m_Pattern.m_Pattern);
        lines(m_Lines,st.m_LineStyle.m_Color1,st.m_LineStyle.m_Size,st.m_LineStyle.m_Pattern.m_Pattern);
        //points: an icon, or round dots (at least 10 pixels, so a few points stand out on a map)
        bool icon = false;
        if(m_Points.count > 0 && !st.m_PointIcon.empty())
        {
            int size = (int)(std::lround(st.m_IconSize > 0? st.m_IconSize : std::max(16.0,2.5 * st.m_PointSize)));
            std::string color;
            ColorF ic;
            if(!st.m_IconColor.empty() && fhvstyle::ColorOf(st.m_IconColor,ic)) color = fhvstyle::Hex(ic);
            //(the texture at twice the size, for sharp edges on screens with more pixels)
            if(IconTexture(st.m_PointIcon,2 * size,color) && m_IconTex != 0)
            {
                icon = true;
                glad_glUseProgram(s_IconProg);
                glad_glUniform2f(glad_glGetUniformLocation(s_IconProg,"center"),cx,cy);
                glad_glUniform2f(glad_glGetUniformLocation(s_IconProg,"halfsize"),hx,hy);
                glad_glUniform2f(glad_glGetUniformLocation(s_IconProg,"pixels"),(float)(target->GetWidth()),(float)(target->GetHeight()));
                glad_glUniform1f(glad_glGetUniformLocation(s_IconProg,"halficon"),0.5f * (float)(size));
                glad_glUniform1f(glad_glGetUniformLocation(s_IconProg,"alpha"),alpha);
                glad_glActiveTexture(GL_TEXTURE0);
                glad_glBindTexture(GL_TEXTURE_2D,m_IconTex);
                glad_glUniform1i(glad_glGetUniformLocation(s_IconProg,"icon"),0);
                glad_glBindVertexArray(m_Points.vao);
                glad_glDrawArrays(GL_TRIANGLES,0,m_Points.count);
                glad_glBindTexture(GL_TEXTURE_2D,0);
            }
        }
        if(!icon)
        {
            ColorF pc = st.m_FillStyle.m_Color1;
            pc.a = std::max(pc.a,0.95f);
            lines(m_Points,pc,std::max(10.0f,(float)(st.m_PointSize)),solid,1);
        }
        glad_glBindVertexArray(0);
        glad_glUseProgram(0);
    }
};

inline GLuint FHVectorDraw::s_LineProg = 0;
inline GLuint FHVectorDraw::s_FillProg = 0;
inline GLuint FHVectorDraw::s_IconProg = 0;

#endif // FF_HAS_VISUAL
#endif // FHVECTORDRAW_H
