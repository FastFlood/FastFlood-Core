#ifndef FHPY_RENDER_H
#define FHPY_RENDER_H

/*
 * Pictures of maps and shapes for the Python module (fasthazard.plot): rasters in a colour gradient of the application
 * (or a table of colours from Python, such as a matplotlib colormap), with the relief of an elevation model, shapes over
 * them (one colour or by an attribute), a title and a colour bar. Drawn on the processor (no window or graphics card is
 * needed: also in a notebook on a server), with the drawing of the pictures of the documentation (test/docimage.h).
 * The layers are drawn in the coordinate system of the view: maps and shapes in another one are reprojected.
 */

#include <string>
#include <vector>
#include <array>
#include <cmath>
#include <memory>
#include <algorithm>
#include "test/docimage.h"
#include "visualization/ui/fhgradients.h"
#include "geospatial/geocoordtransform.h"
#include "algorithms/rasteralgorithms/vectorwarp.h"

namespace fhpy
{

using fhdocimg::RGB;

// a raster in the picture
struct RenderMap
{
    const GeoMapf * map = nullptr;
    std::string cmap;                                  // a gradient of the application (empty: by the values)
    std::vector<std::array<float,4>> lut;              // or a table of colours (rgba 0 to 1, low to high)
    double vmin = std::nan(""), vmax = std::nan("");   // the range of the colours (NaN: 2 to 98 % of the values)
    float opacity = 1.0f;
    bool shade = true;                                 // shaded with the relief (when there is one)
};

// shapes in the picture
struct RenderShapes
{
    ShapeFile * shapes = nullptr;
    std::string attribute;                             // coloured by this attribute (empty: one colour)
    bool has_color = false;
    RGB color;
};

struct RenderOptions
{
    int width = 800;
    int height = 0;                                    // 0: from the shape of the area
    std::string title;
    bool colorbar = true;
    bool has_bounds = false;
    double bounds[4] = {0,0,0,0};                      // west, south, east, north in the coordinates of the view
    std::string crs;                                   // the coordinate system of the view (empty: of the first layer)
    const GeoMapf * relief = nullptr;                   // the elevation for the relief under everything
    std::string font;                                  // a TrueType font for the texts
    std::string label;                                 // the text at the colour bar (a unit)
};

struct Rendered
{
    int w = 0, h = 0;
    std::vector<unsigned char> rgba;
    std::string error;
};

// the colour of a value between 0 and 1 in a gradient or a table
inline bool ColorOf(const RenderMap & l, const ColorGradient * g, double t, RGB & c, float & a)
{
    t = std::clamp(t,0.0,1.0);
    if(!l.lut.empty())
    {
        double f = t * (double)(l.lut.size() - 1);
        size_t i = std::min((size_t)(f),l.lut.size() - 1), j = std::min(i + 1,l.lut.size() - 1);
        float u = (float)(f - (double)(i));
        const std::array<float,4> & p = l.lut[i];
        const std::array<float,4> & q = l.lut[j];
        c = {p[0] + (q[0] - p[0]) * u,p[1] + (q[1] - p[1]) * u,p[2] + (q[2] - p[2]) * u};
        a = p[3] + (q[3] - p[3]) * u;
        return true;
    }
    if(g != nullptr)
    {
        ColorF cf = const_cast<ColorGradient *>(g)->ColorAt((float)(t));
        c = {cf.r,cf.g,cf.b};
        a = cf.a;
        return true;
    }
    c = fhdocimg::Ramp(fhdocimg::RampViridis(),t);
    a = 1.0f;
    return true;
}

// the range of the values of a map: 2 to 98 % of a sample
inline bool RangeOf(const GeoMapf * m, double & lo, double & hi)
{
    std::vector<float> v;
    int step = std::max(1,(int)(std::sqrt((double)(m->nrRows()) * m->nrCols()/250000.0)));
    for(int r = 0; r < m->nrRows(); r += step)
    {
        for(int c = 0; c < m->nrCols(); c += step)
        {
            float x = m->data[r][c];
            if(!pcr::isMV(x) && std::isfinite(x)) v.push_back(x);
        }
    }
    if(v.empty()) return false;
    std::sort(v.begin(),v.end());
    lo = v[(size_t)(0.02 * (double)(v.size() - 1))];
    hi = v[(size_t)(0.98 * (double)(v.size() - 1))];
    if(!(hi > lo))
    {
        lo = v.front();
        hi = v.back() > v.front()? v.back() : v.front() + 1.0;
    }
    return true;
}

// the extent of a map in another coordinate system (its corners and edges transformed)
inline bool ExtentIn(const GeoMapf * m, const std::shared_ptr<GeoCoordTransformer> & tr, double & x0, double & y0, double & x1, double & y1)
{
    fhdocimg::View v;
    if(!fhdocimg::ExtentOf(m,v)) return false;
    if(!tr)
    {
        x0 = v.x0; y0 = v.y0; x1 = v.x1; y1 = v.y1;
        return true;
    }
    std::vector<double> xs, ys;
    for(int i = 0; i <= 10; i++)
    {
        double f = i/10.0;
        xs.push_back(v.x0 + f * (v.x1 - v.x0)); ys.push_back(v.y0);
        xs.push_back(v.x0 + f * (v.x1 - v.x0)); ys.push_back(v.y1);
        xs.push_back(v.x0); ys.push_back(v.y0 + f * (v.y1 - v.y0));
        xs.push_back(v.x1); ys.push_back(v.y0 + f * (v.y1 - v.y0));
    }
    tr->Transform((int)(xs.size()),xs.data(),ys.data());
    x0 = 1e300; y0 = 1e300; x1 = -1e300; y1 = -1e300;
    for(size_t i = 0; i < xs.size(); i++)
    {
        if(!std::isfinite(xs[i]) || !std::isfinite(ys[i])) continue;
        x0 = std::min(x0,xs[i]); x1 = std::max(x1,xs[i]);
        y0 = std::min(y0,ys[i]); y1 = std::max(y1,ys[i]);
    }
    return x1 > x0 && y1 > y0;
}

inline std::string Num(double v)
{
    char b[32];
    double a = std::fabs(v);
    if(a != 0 && (a >= 1e5 || a < 1e-2)) std::snprintf(b,32,"%.3g",v);
    else if(a >= 100) std::snprintf(b,32,"%.0f",v);
    else if(a >= 10) std::snprintf(b,32,"%.1f",v);
    else std::snprintf(b,32,"%.2f",v);
    return b;
}

// a projection from a text, or invalid
inline bool ProjOf(const std::string & s, GeoProjection & p)
{
    if(s.empty()) return false;
    p = GeoProjection::FromUserInput(s);
    return p.IsValid() && !p.IsGeneric();
}

// the picture of the layers
inline Rendered Render(std::vector<RenderMap> maps, std::vector<RenderShapes> shapes, const RenderOptions & o)
{
    Rendered out;
    if(maps.empty() && shapes.empty())
    {
        out.error = "Nothing to draw";
        return out;
    }
    //the coordinate system of the view: as asked, else of the first map, else of the first shapes
    GeoProjection view;
    bool has_view = ProjOf(o.crs,view);
    if(!has_view && !maps.empty()) has_view = ProjOf(maps[0].map->projectionstring(),view);
    if(!has_view && !shapes.empty())
    {
        view = shapes[0].shapes->GetProjection();
        has_view = view.IsValid() && !view.IsGeneric();
    }
    auto to_view = [&](const GeoProjection & from) -> std::shared_ptr<GeoCoordTransformer>
    {
        GeoProjection f = from;
        if(!has_view || !f.IsValid() || f.IsGeneric() || f.IsEqualTo(view)) return nullptr;
        return GeoCoordTransformer::GetCoordTransformerSP(f,view);
    };
    auto from_view = [&](const GeoProjection & to) -> std::shared_ptr<GeoCoordTransformer>
    {
        GeoProjection t = to;
        if(!has_view || !t.IsValid() || t.IsGeneric() || t.IsEqualTo(view)) return nullptr;
        return GeoCoordTransformer::GetCoordTransformerSP(view,t);
    };
    auto map_proj = [](const GeoMapf * m)
    {
        GeoProjection p;
        ProjOf(m->projectionstring(),p);
        return p;
    };
    //shapes in the coordinates of the view (copies, deleted at the end)
    std::vector<std::unique_ptr<ShapeFile,void(*)(ShapeFile *)>> warped;
    for(RenderShapes & s : shapes)
    {
        std::shared_ptr<GeoCoordTransformer> tr = to_view(s.shapes->GetProjection());
        if(tr)
        {
            ShapeFile * w = VectorWarp(s.shapes,view);
            if(w != nullptr)
            {
                warped.emplace_back(w,[](ShapeFile * f){ f->Destroy(); delete f; });
                s.shapes = w;
            }
        }
    }
    //the area: as asked, else all layers
    fhdocimg::View v;
    if(o.has_bounds && o.bounds[2] > o.bounds[0] && o.bounds[3] > o.bounds[1])
    {
        v.x0 = o.bounds[0]; v.y0 = o.bounds[1]; v.x1 = o.bounds[2]; v.y1 = o.bounds[3];
    }else
    {
        bool any = false;
        double X0 = 1e300, Y0 = 1e300, X1 = -1e300, Y1 = -1e300;
        for(const RenderMap & l : maps)
        {
            double a, b, c, d;
            if(ExtentIn(l.map,to_view(map_proj(l.map)),a,b,c,d))
            {
                X0 = std::min(X0,a); Y0 = std::min(Y0,b); X1 = std::max(X1,c); Y1 = std::max(Y1,d);
                any = true;
            }
        }
        if(!any)
        {
            for(const RenderShapes & s : shapes)
            {
                fhdocimg::View e;
                if(fhdocimg::ExtentOf(s.shapes,e))
                {
                    X0 = std::min(X0,e.x0); Y0 = std::min(Y0,e.y0); X1 = std::max(X1,e.x1); Y1 = std::max(Y1,e.y1);
                    any = true;
                }
            }
        }
        if(!any)
        {
            out.error = "The layers have no extent";
            return out;
        }
        v.x0 = X0; v.y0 = Y0; v.x1 = X1; v.y1 = Y1;
    }
    //the size: the width asked, the height from the shape of the area (square cells)
    v.w = std::clamp(o.width,32,16384);
    double aspect = (v.y1 - v.y0)/std::max(1e-300,v.x1 - v.x0);
    v.h = o.height > 0? o.height : (int)(std::lround(v.w * aspect));
    v.h = std::clamp(v.h,16,16384);
    {
        //(the area widened so the cells stay square)
        double want = (double)(v.h)/v.w * (v.x1 - v.x0);
        double cy = 0.5 * (v.y0 + v.y1), cx = 0.5 * (v.x0 + v.x1);
        if(want > v.y1 - v.y0) { v.y0 = cy - 0.5 * want; v.y1 = cy + 0.5 * want; }
        else { double wx = (v.y1 - v.y0) * v.w/v.h; v.x0 = cx - 0.5 * wx; v.x1 = cx + 0.5 * wx; }
    }
    fhdocimg::Font font;
    bool has_font = !o.font.empty() && font.Load(o.font);
    double fs = std::max(11.0,v.w/50.0);
    int title_h = (!o.title.empty() && has_font)? (int)(fs * 2.0) : 0;
    bool bar = o.colorbar && !maps.empty() && has_font;
    int bar_h = bar? (int)(fs * 2.6) : 0;
    int margin = has_font? (int)(fs * 0.7) : 0;
    fhdocimg::Image img;
    img.Init(v.w + 2 * margin,v.h + title_h + bar_h + margin * ((title_h > 0? 1 : 0) + 1),fhdocimg::Hex(0xffffff));
    int ox = margin, oy = title_h + margin;
    //the relief: of the elevation asked, in the coordinates of the view
    std::vector<float> relief((size_t)(v.w) * v.h,-1.0f);
    if(o.relief != nullptr)
    {
        fhdocimg::Relief rl;
        rl.Make(o.relief);
        std::shared_ptr<GeoCoordTransformer> tr = from_view(map_proj(o.relief));
        std::vector<double> xs((size_t)(v.w)), ys((size_t)(v.w));
        for(int y = 0; y < v.h; y++)
        {
            for(int x = 0; x < v.w; x++) { xs[(size_t)(x)] = v.X(x); ys[(size_t)(x)] = v.Y(y); }
            if(tr) tr->Transform(v.w,xs.data(),ys.data());
            for(int x = 0; x < v.w; x++) relief[(size_t)(y) * v.w + x] = rl.At(xs[(size_t)(x)],ys[(size_t)(x)]);
        }
    }
    fhdocimg::Image pi;
    pi.Init(v.w,v.h,fhdocimg::Hex(0xf4f4f2));
    for(int y = 0; y < v.h; y++)
    {
        for(int x = 0; x < v.w; x++)
        {
            float h = relief[(size_t)(y) * v.w + x];
            if(h >= 0.0f) pi.Put(x,y,fhdocimg::Scale(fhdocimg::Hex(0xffffff),0.62f + 0.38f * h));
        }
    }
    //the maps, first one lowest
    for(RenderMap & l : maps)
    {
        if(!(l.vmax > l.vmin))
        {
            double lo = 0, hi = 1;
            if(!RangeOf(l.map,lo,hi)) continue;
            if(!std::isfinite(l.vmin)) l.vmin = lo;
            if(!std::isfinite(l.vmax)) l.vmax = hi;
            if(!(l.vmax > l.vmin)) l.vmax = l.vmin + 1.0;
        }
        ColorGradient grad;
        const ColorGradient * g = nullptr;
        if(l.lut.empty() && !l.cmap.empty())
        {
            if(const FHGradientPreset * p = FHFindGradient(l.cmap))
            {
                grad = FHGradientOf(*p);
                g = &grad;
            }
        }
        std::shared_ptr<GeoCoordTransformer> tr = from_view(map_proj(l.map));
        std::vector<double> xs((size_t)(v.w)), ys((size_t)(v.w));
        for(int y = 0; y < v.h; y++)
        {
            for(int x = 0; x < v.w; x++) { xs[(size_t)(x)] = v.X(x); ys[(size_t)(x)] = v.Y(y); }
            if(tr) tr->Transform(v.w,xs.data(),ys.data());
            for(int x = 0; x < v.w; x++)
            {
                int r = 0, c = 0;
                if(!fhgis::CellOf(l.map,xs[(size_t)(x)],ys[(size_t)(x)],r,c)) continue;
                float val = l.map->data[r][c];
                if(pcr::isMV(val) || !std::isfinite(val)) continue;
                RGB cc;
                float a = 1.0f;
                ColorOf(l,g,(val - l.vmin)/(l.vmax - l.vmin),cc,a);
                a *= l.opacity;
                float h = relief[(size_t)(y) * v.w + x];
                if(l.shade && h >= 0.0f) cc = fhdocimg::Scale(cc,0.72f + 0.38f * h);
                pi.Put(x,y,cc,a);
            }
        }
    }
    //the shapes over them
    for(const RenderShapes & s : shapes)
    {
        fhdocimg::AttributeColors ac = fhdocimg::ColorsOf(s.shapes,s.attribute);
        if(ac.colors.empty() && s.has_color)
        {
            //(one colour for all: as the colours of an attribute)
            int nf = 0;
            for(int li = 0; li < s.shapes->GetLayerCount(); li++) nf += s.shapes->GetLayer(li)->GetFeatureCount();
            ac.colors.assign((size_t)(nf),s.color);
        }
        fhdocimg::DrawShapes(pi,0,0,v,s.shapes,0,ac.colors.empty()? nullptr : &ac,false,false);
    }
    for(int y = 0; y < v.h; y++) for(int x = 0; x < v.w; x++) img.Put(ox + x,oy + y,pi.px[(size_t)(y) * v.w + x]);
    img.Frame(ox - 1,oy - 1,ox + v.w + 1,oy + v.h + 1,fhdocimg::Hex(0xb8b8b8));
    //the title
    RGB text = fhdocimg::Hex(0x222222), soft = fhdocimg::Hex(0x555555);
    if(title_h > 0)
    {
        std::string t = o.title;
        while(t.size() > 3 && font.Width(t,fs * 1.2) > v.w) t = t.substr(0,t.size() - 4) + "...";
        font.Draw(img,ox,margin + fs * 1.25,t,fs * 1.2,text);
    }
    //the colour bar of the first map
    if(bar)
    {
        const RenderMap & l = maps[0];
        ColorGradient grad;
        const ColorGradient * g = nullptr;
        if(l.lut.empty() && !l.cmap.empty())
        {
            if(const FHGradientPreset * p = FHFindGradient(l.cmap)) { grad = FHGradientOf(*p); g = &grad; }
        }
        std::string a = Num(l.vmin), b = Num(l.vmax);
        if(!o.label.empty()) b += " " + o.label;
        double ts = fs * 0.95;
        double wa = font.Width(a,ts), wb = font.Width(b,ts);
        int by = oy + v.h + (int)(fs * 0.8);
        int bx0 = ox + (int)(wa) + (int)(fs * 0.6), bx1 = ox + v.w - (int)(wb) - (int)(fs * 0.6);
        int bh = (int)(fs * 0.8);
        for(int x = bx0; x < bx1; x++)
        {
            RGB cc;
            float al = 1.0f;
            ColorOf(l,g,(double)(x - bx0)/std::max(1.0,(double)(bx1 - bx0 - 1)),cc,al);
            img.Rect(x,by,x + 1,by + bh,cc,std::max(al,0.15f));
        }
        img.Frame(bx0 - 1,by - 1,bx1 + 1,by + bh + 1,fhdocimg::Hex(0xb8b8b8));
        font.Draw(img,ox,by + bh,a,ts,soft);
        font.Draw(img,ox + v.w - wb,by + bh,b,ts,soft);
    }
    out.w = img.w;
    out.h = img.h;
    out.rgba.resize((size_t)(out.w) * out.h * 4);
    for(size_t i = 0; i < img.px.size(); i++)
    {
        out.rgba[4 * i + 0] = (unsigned char)(std::clamp((int)(std::lround(img.px[i].r * 255.0f)),0,255));
        out.rgba[4 * i + 1] = (unsigned char)(std::clamp((int)(std::lround(img.px[i].g * 255.0f)),0,255));
        out.rgba[4 * i + 2] = (unsigned char)(std::clamp((int)(std::lround(img.px[i].b * 255.0f)),0,255));
        out.rgba[4 * i + 3] = 255;
    }
    return out;
}

} // namespace fhpy

#endif // FHPY_RENDER_H
