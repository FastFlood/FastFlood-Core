#ifndef FHVECTOREXTRUDE_H
#define FHVECTOREXTRUDE_H

/*
 * Shapes of a vector layer standing up in the 3D view (FHExtrusion): polygons as blocks, lines as walls and points as
 * columns, as high as an attribute (times a scale) or one height for all. The height is above the ground (the blocks
 * stand on the terrain), or an elevation above sea level (the top at that height, the bottom on the ground). The colors
 * are those of the layer: the fill (by attribute when the style colors by one), lines in their line color. A shape with
 * an attribute base_height (m above the ground) floats: its bottom is at that height, with an underside (bridge decks,
 * the faces of structures).
 * The mesh is in web mercator relative to an origin (so it stays exact far from the origin of the projection), made
 * again when the shapes or the settings change, and drawn with the camera and terrain of the 3D view (MapWidget).
 */

#include "../../../common/defines.h"
#if FF_HAS_VISUAL

#include <vector>
#include <string>
#include <memory>
#include <cmath>
#include <algorithm>
#include <limits>
#include <cstdint>
#include <cstdlib>
#include "glad/glad.h"
#include "../../gl/glutil.h"
#include "../maplayerstyle.h"
#include "../../colorgradient.h"
#include "../../../geospatial/shape/shapefile.h"
#include "../../../geospatial/shape/polygon.h"
#include "../../../geospatial/shape/multipolygon.h"
#include "../../../geospatial/shape/line.h"
#include "../../../geospatial/shape/multiline.h"
#include "../../../geospatial/shape/point.h"
#include "../../../geospatial/shape/multipoint.h"
#include "../../../geospatial/geocoordtransform.h"

// the terrain of the 3D view that the shapes stand on (tex 0: flat)
struct FHTerrain3DRef
{
    unsigned int tex = 0;
    double ext[4] = {0,0,1,1};      // minx, miny, maxx, maxy (web mercator)
    float exaggeration = 1.0f;
    float center_height = 0.0f;
};

class FHExtrusion
{
    struct V
    {
        float x, y, h, top;     // relative to the origin (web mercator); the height (m); 1 at the top, 0 at the ground
        float nx, ny, nz;
        float r, g, b;
    };

    std::vector<V> m_V;
    unsigned int m_VAO = 0, m_VBO = 0;
    int m_Count = 0;
    double m_OX = 0.0, m_OY = 0.0;
    float m_Base = 0.0f;               // the base above the ground of the shape being added (0: on the ground)
    bool m_Uploaded = false;
    static inline unsigned int s_Prog = 0;

public:
    std::string m_Key;          // the shapes and settings the mesh was made for

    ~FHExtrusion()
    {
        Release();
    }

    void Release()
    {
        if(m_VBO) glad_glDeleteBuffers(1,&m_VBO);
        if(m_VAO) glad_glDeleteVertexArrays(1,&m_VAO);
        m_VBO = m_VAO = 0;
        m_Count = 0;
        m_Uploaded = false;
    }

    // a key of the shapes and the settings: the mesh is made again when it changes
    static std::string KeyOf(ShapeFile * sf, MapLayerStyle st)
    {
        std::string k = st.m_ExtrudeAttribute + "|" + std::to_string(st.m_ExtrudeHeight) + "|" + std::to_string(st.m_ExtrudeScale) + "|" +
                        std::to_string(st.m_ExtrudeWidth) + "|" + (st.m_ExtrudeAbsolute? "a" : "g") + "|" + st.m_FillStyle.m_AttributeName + "|" +
                        std::to_string(st.m_FillStyle.m_Range.GetMin()) + "|" + std::to_string(st.m_FillStyle.m_Range.GetMax());
        const ColorF & f = st.m_FillStyle.m_Color1;
        const ColorF & l = st.m_LineStyle.m_Color1;
        k += "|" + std::to_string(f.r + 2 * f.g + 4 * f.b) + "|" + std::to_string(l.r + 2 * l.g + 4 * l.b);
        for(size_t i = 0; i < st.m_FillStyle.m_ColorGradient1.m_Gradient_Stops.size() && i < st.m_FillStyle.m_ColorGradient1.m_Gradient_Colors.size(); i++)
        {
            const ColorF & c = st.m_FillStyle.m_ColorGradient1.m_Gradient_Colors[i];
            k += "|" + std::to_string(st.m_FillStyle.m_ColorGradient1.m_Gradient_Stops[i]) + "," + std::to_string(c.r + 2 * c.g + 4 * c.b);
        }
        // the shapes: their number and vertices, so an edit makes it again
        size_t nf = 0, nv = 0;
        if(sf != nullptr)
        {
            for(int li = 0; li < sf->GetLayerCount(); li++)
            {
                ShapeLayer * sl = sf->GetLayer(li);
                nf += (size_t)(sl->GetFeatureCount());
                nv += (size_t)(sl->GetVertexCount(4));
            }
        }
        k += "|" + std::to_string((uintptr_t)(sf)) + "|" + std::to_string(nf) + "|" + std::to_string(nv);
        return k;
    }

    // the mesh of the shapes (in the coordinate system from) with the settings of the style
    void Build(ShapeFile * sf, GeoProjection from, const MapLayerStyle & st_in)
    {
        MapLayerStyle st = st_in;
        m_V.clear();
        m_Uploaded = false;
        if(sf == nullptr)
        {
            return;
        }
        GeoProjection merc = GeoProjection::GetFromEPSG(3857);
        std::shared_ptr<GeoCoordTransformer> tr;
        if(from.IsValid() && !from.IsGeneric() && !from.IsEqualTo(merc))
        {
            tr = GeoCoordTransformer::GetCoordTransformerSP(from,merc);
        }
        bool origin_set = false;
        auto to_merc = [&](double x, double y, float & ox, float & oy)
        {
            double px = x, py = y;
            if(tr) tr->Transform(1,&px,&py);
            if(!origin_set)
            {
                m_OX = px;
                m_OY = py;
                origin_set = true;
            }
            ox = (float)(px - m_OX);
            oy = (float)(py - m_OY);
        };
        //colors: the fill (by attribute, as on the map), lines in the line color
        ColorGradient grad = st.m_FillStyle.m_ColorGradient1;
        double vmin = st.m_FillStyle.m_Range.GetMin(), vmax = st.m_FillStyle.m_Range.GetMax();
        for(int li = 0; li < sf->GetLayerCount(); li++)
        {
            ShapeLayer * sl = sf->GetLayer(li);
            int ha = st.m_ExtrudeAttribute.empty()? -1 : sl->GetAttributeIndex(st.m_ExtrudeAttribute);
            int ca = st.m_FillStyle.m_AttributeName.empty()? -1 : sl->GetAttributeIndex(st.m_FillStyle.m_AttributeName);
            int ba = sl->GetAttributeIndex("base_height");
            std::vector<double> cvals;
            if(ca >= 0)
            {
                double mn = 1e300, mx = -1e300;
                for(int fi = 0; fi < sl->GetFeatureCount(); fi++)
                {
                    double v = Number(sl->GetAttributeValue(ca,fi));
                    cvals.push_back(v);
                    if(std::isfinite(v)) { mn = std::min(mn,v); mx = std::max(mx,v); }
                }
                if(!(vmax > vmin) && mx >= mn)
                {
                    vmin = mn;
                    vmax = mx > mn? mx : mn + 1.0;
                }
            }
            for(int fi = 0; fi < sl->GetFeatureCount(); fi++)
            {
                double h = st.m_ExtrudeHeight;
                if(ha >= 0)
                {
                    h = Number(sl->GetAttributeValue(ha,fi)) * st.m_ExtrudeScale;
                }
                // no height, or nothing to stand up above the ground: not drawn
                if(!std::isfinite(h) || (!st.m_ExtrudeAbsolute && h <= 0.0))
                {
                    continue;
                }
                ColorF fc = st.m_FillStyle.m_Color1;
                if(ca >= 0 && fi < (int)(cvals.size()) && std::isfinite(cvals[(size_t)(fi)]))
                {
                    fc = grad.ColorAt((float)(std::clamp((cvals[(size_t)(fi)] - vmin)/(vmax - vmin),0.0,1.0)));
                }
                ColorF lc = st.m_LineStyle.m_Color1;
                m_Base = 0.0f;
                if(ba >= 0 && !st.m_ExtrudeAbsolute)
                {
                    double b = Number(sl->GetAttributeValue(ba,fi));
                    if(std::isfinite(b) && b > 0.0 && b < h) m_Base = (float)(b);
                }
                Feature * f = sl->GetFeature(fi);
                if(f == nullptr) continue;
                for(int k = 0; k < f->GetShapeCount(); k++)
                {
                    LSMShape * s = f->GetShape(k);
                    if(s == nullptr) continue;
                    AddShape(s,(float)(h),fc,lc,st.m_ExtrudeWidth,to_merc);
                }
            }
        }
    }

    // draws the mesh with the camera of the 3D view (mvp, the center of the view cx, cy in web mercator, kscale: web
    // mercator meters to the ground at the center), on the terrain
    void Draw(const float * mvp, double cx, double cy, double kscale, const FHTerrain3DRef & terrain, bool absolute, float alpha)
    {
        if(m_V.empty() && !m_Uploaded)
        {
            return;
        }
        if(!m_Uploaded)
        {
            Upload();
        }
        if(m_Count == 0)
        {
            return;
        }
        if(s_Prog == 0)
        {
            s_Prog = initShadersFromStrings(VS(),FS());
        }
        glad_glUseProgram(s_Prog);
        glad_glUniformMatrix4fv(glad_glGetUniformLocation(s_Prog,"mvp"),1,GL_FALSE,mvp);
        // the origin of the mesh from the center of the view, in double precision
        glad_glUniform2f(glad_glGetUniformLocation(s_Prog,"origin"),(float)(m_OX - cx),(float)(m_OY - cy));
        glad_glUniform2f(glad_glGetUniformLocation(s_Prog,"htrans"),(float)(m_OX - terrain.ext[0]),(float)(terrain.ext[3] - m_OY));
        glad_glUniform2f(glad_glGetUniformLocation(s_Prog,"hsize"),(float)(terrain.ext[2] - terrain.ext[0]),(float)(terrain.ext[3] - terrain.ext[1]));
        glad_glUniform1f(glad_glGetUniformLocation(s_Prog,"kscale"),(float)(kscale));
        glad_glUniform1f(glad_glGetUniformLocation(s_Prog,"hon"),terrain.tex != 0? 1.0f : 0.0f);
        glad_glUniform1f(glad_glGetUniformLocation(s_Prog,"hexag"),terrain.exaggeration);
        glad_glUniform1f(glad_glGetUniformLocation(s_Prog,"hc"),terrain.center_height);
        glad_glUniform1f(glad_glGetUniformLocation(s_Prog,"absolute"),absolute? 1.0f : 0.0f);
        glad_glUniform1f(glad_glGetUniformLocation(s_Prog,"alpha"),alpha);
        glad_glUniform1i(glad_glGetUniformLocation(s_Prog,"htex"),1);
        glad_glActiveTexture(GL_TEXTURE1);
        glad_glBindTexture(GL_TEXTURE_2D,terrain.tex);
        glad_glActiveTexture(GL_TEXTURE0);
        bool blend = alpha < 0.999f;
        if(blend)
        {
            glad_glEnable(GL_BLEND);
            glad_glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
        }
        glad_glBindVertexArray(m_VAO);
        glad_glDrawArrays(GL_TRIANGLES,0,m_Count);
        glad_glBindVertexArray(0);
        if(blend)
        {
            glad_glDisable(GL_BLEND);
        }
        glad_glUseProgram(0);
    }

private:
    static double Number(const std::string & s)
    {
        if(s.empty()) return std::numeric_limits<double>::quiet_NaN();
        char * end = nullptr;
        double v = std::strtod(s.c_str(),&end);
        return (end == s.c_str())? std::numeric_limits<double>::quiet_NaN() : v;
    }

    void Upload()
    {
        if(m_VAO == 0) glad_glGenVertexArrays(1,&m_VAO);
        if(m_VBO == 0) glad_glGenBuffers(1,&m_VBO);
        glad_glBindVertexArray(m_VAO);
        glad_glBindBuffer(GL_ARRAY_BUFFER,m_VBO);
        glad_glBufferData(GL_ARRAY_BUFFER,(GLsizeiptr)(m_V.size() * sizeof(V)),m_V.empty()? nullptr : m_V.data(),GL_STATIC_DRAW);
        glad_glEnableVertexAttribArray(0);
        glad_glVertexAttribPointer(0,4,GL_FLOAT,GL_FALSE,sizeof(V),(void *)(0));
        glad_glEnableVertexAttribArray(1);
        glad_glVertexAttribPointer(1,3,GL_FLOAT,GL_FALSE,sizeof(V),(void *)(4 * sizeof(float)));
        glad_glEnableVertexAttribArray(2);
        glad_glVertexAttribPointer(2,3,GL_FLOAT,GL_FALSE,sizeof(V),(void *)(7 * sizeof(float)));
        glad_glBindVertexArray(0);
        m_Count = (int)(m_V.size());
        m_V.clear();
        m_V.shrink_to_fit();
        m_Uploaded = true;
    }

    // a wall from a to b (both sides are drawn), from the ground to the height h
    void Wall(float ax, float ay, float bx, float by, float h, const ColorF & c)
    {
        float dx = bx - ax, dy = by - ay;
        float len = std::sqrt(dx * dx + dy * dy);
        if(len <= 0.0f) return;
        float nx = dy/len, ny = -dx/len;
        // walls a little darker than the roofs
        float r = c.r * 0.85f, g = c.g * 0.85f, b = c.b * 0.85f;
        // the bottom: the ground, or the base above it
        float bh = m_Base > 0.0f? m_Base : h, bw = m_Base > 0.0f? 0.5f : 0.0f;
        m_V.push_back({ax,ay,bh,bw,nx,ny,0.0f,r,g,b});
        m_V.push_back({bx,by,bh,bw,nx,ny,0.0f,r,g,b});
        m_V.push_back({bx,by,h,1.0f,nx,ny,0.0f,r,g,b});
        m_V.push_back({ax,ay,bh,bw,nx,ny,0.0f,r,g,b});
        m_V.push_back({bx,by,h,1.0f,nx,ny,0.0f,r,g,b});
        m_V.push_back({ax,ay,h,1.0f,nx,ny,0.0f,r,g,b});
    }

    template<typename F>
    void Ring_(Ring * ring, float h, const ColorF & c, F & to_merc)
    {
        if(ring == nullptr) return;
        double * v = ring->GetVertexData();
        int nv = ring->GetVertexCount();
        if(nv < 2) return;
        std::vector<float> p((size_t)(nv) * 2);
        for(int i = 0; i < nv; i++) to_merc(v[2 * i],v[2 * i + 1],p[(size_t)(2 * i)],p[(size_t)(2 * i + 1)]);
        for(int i = 0; i < nv; i++)
        {
            int j = (i + 1) % nv;
            Wall(p[(size_t)(2 * i)],p[(size_t)(2 * i + 1)],p[(size_t)(2 * j)],p[(size_t)(2 * j + 1)],h,c);
        }
    }

    template<typename F>
    void Polygon_(LSMPolygon * sp, float h, const ColorF & c, F & to_merc)
    {
        if(sp == nullptr || sp->GetExtRing() == nullptr || sp->GetExtRing()->GetVertexCount() < 3) return;
        Ring_(sp->GetExtRing(),h,c,to_merc);
        for(int i = 0; i < sp->GetIntRingCount(); i++) Ring_(sp->GetIntRing(i),h,c,to_merc);
        //the roof: the triangles of the polygon at the height
        LSMMultiPolygon * mp = sp->Triangulate();
        if(mp == nullptr) return;
        for(int ti = 0; ti < mp->GetPolygonCount(); ti++)
        {
            LSMPolygon * tri = mp->GetPolygon(ti);
            Ring * r = tri? tri->GetExtRing() : nullptr;
            if(r == nullptr || r->GetVertexCount() < 3) continue;
            double * tv = r->GetVertexData();
            for(int k = 0; k < 3; k++)
            {
                float x = 0.0f, y = 0.0f;
                to_merc(tv[2 * k],tv[2 * k + 1],x,y);
                m_V.push_back({x,y,h,1.0f,0.0f,0.0f,1.0f,c.r,c.g,c.b});
            }
            // a floating shape: its underside
            if(m_Base > 0.0f)
            {
                for(int k = 2; k >= 0; k--)
                {
                    float x = 0.0f, y = 0.0f;
                    to_merc(tv[2 * k],tv[2 * k + 1],x,y);
                    m_V.push_back({x,y,m_Base,0.5f,0.0f,0.0f,-1.0f,c.r * 0.7f,c.g * 0.7f,c.b * 0.7f});
                }
            }
        }
        mp->Destroy();
        delete mp;
    }

    // a column of width w (m) at a point: four walls and a top
    void Column(float x, float y, float h, float w, const ColorF & c)
    {
        float d = 0.5f * std::max(0.1f,w);
        float xs[4] = {x - d,x + d,x + d,x - d}, ys[4] = {y - d,y - d,y + d,y + d};
        for(int i = 0; i < 4; i++)
        {
            int j = (i + 1) % 4;
            Wall(xs[i],ys[i],xs[j],ys[j],h,c);
        }
        int t[6] = {0,1,2,0,2,3};
        for(int i : t) m_V.push_back({xs[i],ys[i],h,1.0f,0.0f,0.0f,1.0f,c.r,c.g,c.b});
    }

    template<typename F>
    void AddShape(LSMShape * s, float h, const ColorF & fc, const ColorF & lc, double width, F & to_merc)
    {
        switch(s->GetType())
        {
            case FH_SHAPE_POLYGON:
                Polygon_((LSMPolygon *)(s),h,fc,to_merc);
                break;
            case FH_SHAPE_MULTIPOLYGON:
            {
                LSMMultiPolygon * mp = (LSMMultiPolygon *)(s);
                for(int i = 0; i < mp->GetPolygonCount(); i++) Polygon_(mp->GetPolygon(i),h,fc,to_merc);
                break;
            }
            case FH_SHAPE_LINE:
            case FH_SHAPE_MULTILINE:
            {
                std::vector<LSMLine *> lines;
                if(s->GetType() == FH_SHAPE_LINE) lines.push_back((LSMLine *)(s));
                else for(int i = 0; i < ((LSMMultiLine *)(s))->GetLineCount(); i++) lines.push_back(((LSMMultiLine *)(s))->GetLine(i));
                for(LSMLine * l : lines)
                {
                    if(l == nullptr) continue;
                    double * v = l->GetVertexData();
                    int nv = l->GetVertexCount();
                    float px = 0.0f, py = 0.0f;
                    for(int i = 0; i < nv; i++)
                    {
                        float x = 0.0f, y = 0.0f;
                        to_merc(v[2 * i],v[2 * i + 1],x,y);
                        if(i > 0) Wall(px,py,x,y,h,lc);
                        px = x;
                        py = y;
                    }
                }
                break;
            }
            case FH_SHAPE_POINT:
            {
                LSMPoint * p = (LSMPoint *)(s);
                float x = 0.0f, y = 0.0f;
                to_merc(p->GetX(),p->GetY(),x,y);
                Column(x,y,h,(float)(width),fc);
                break;
            }
            case FH_SHAPE_MULTIPOINT:
            {
                LSMMultiPoint * mp = (LSMMultiPoint *)(s);
                for(int i = 0; i < mp->GetPointCount(); i++)
                {
                    LSMPoint * p = mp->GetPoint(i);
                    if(p == nullptr) continue;
                    float x = 0.0f, y = 0.0f;
                    to_merc(p->GetX(),p->GetY(),x,y);
                    Column(x,y,h,(float)(width),fc);
                }
                break;
            }
            default:
                break;
        }
    }

    static const char * VS()
    {
        return R"(#version 330 core
layout(location = 0) in vec4 pos;     // x, y (from the origin, web mercator), height, top (1), ground (0) or the height above the ground (0.5)
layout(location = 1) in vec3 nrm;
layout(location = 2) in vec3 col;
uniform mat4 mvp;
uniform vec2 origin;      // the origin of the mesh from the center of the view
uniform vec2 htrans;      // the origin from the west and north edges of the heights
uniform vec2 hsize;       // the size of the area of the heights
uniform float kscale;
uniform sampler2D htex;   // the heights of the terrain (m)
uniform float hon;
uniform float hexag;
uniform float hc;         // the height at the center of the view
uniform float absolute;   // the height is an elevation above sea level (else above the ground)
out vec3 vNrm;
out vec3 vCol;
const float R = 6378137.0;
void main()
{
    float ground = 0.0;
    vec2 huv = vec2((htrans.x + pos.x)/hsize.x,(htrans.y - pos.y)/hsize.y);
    if(hon > 0.5 && huv.x >= 0.0 && huv.x <= 1.0 && huv.y >= 0.0 && huv.y <= 1.0)
    {
        ground = (texture(htex,huv).r - hc) * hexag;
    }
    float ex = hon > 0.5? max(1.0,hexag) : 1.0;
    float top = absolute > 0.5? (pos.z - hc) * ex : ground + pos.z * ex;
    float z = pos.w > 0.75? top : (pos.w > 0.25? ground + pos.z * ex : ground);
    vec3 p = vec3((pos.x + origin.x) * kscale,(pos.y + origin.y) * kscale,z/R);
    vNrm = nrm;
    vCol = col;
    gl_Position = mvp * vec4(p,1.0);
}
)";
    }

    static const char * FS()
    {
        return R"(#version 330 core
in vec3 vNrm;
in vec3 vCol;
uniform float alpha;
out vec4 FragColor;
void main()
{
    vec3 L = normalize(vec3(-0.45,0.45,0.8));
    vec3 n = normalize(vNrm);
    float diff = 0.55 + 0.45 * abs(dot(n,L));
    FragColor = vec4(vCol * diff,alpha);
}
)";
    }
};

#endif // FF_HAS_VISUAL
#endif // FHVECTOREXTRUDE_H
