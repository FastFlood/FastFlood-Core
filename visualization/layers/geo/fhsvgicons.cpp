// the icons of points: built-in SVG icons and the rasterizer of NanoSVG (its implementation is in this file only)
#include "fhsvgicons.h"
#include <cstring>
#include <cmath>
#include <map>
#include <fstream>
#include <sstream>
#include <algorithm>
#include <filesystem>

#define NANOSVG_IMPLEMENTATION
#define NANOSVGRAST_IMPLEMENTATION
#include "nanosvg/nanosvg.h"
#include "nanosvg/nanosvgrast.h"

namespace
{

// the built-in icons, 24 x 24, with {c} for the main color (and its default)
struct BuiltinIcon { const char * name; const char * color; const char * svg; };

const std::vector<BuiltinIcon> & Builtins()
{
    static const std::vector<BuiltinIcon> v = {
        {"circle","#e4572e","<circle cx='12' cy='12' r='9' fill='{c}' stroke='#ffffff' stroke-width='2'/>"},
        {"square","#e4572e","<rect x='4' y='4' width='16' height='16' rx='1.5' fill='{c}' stroke='#ffffff' stroke-width='2'/>"},
        {"triangle","#e4572e","<path d='M12 3 L21.5 20 L2.5 20 Z' fill='{c}' stroke='#ffffff' stroke-width='2' stroke-linejoin='round'/>"},
        {"diamond","#e4572e","<path d='M12 2 L22 12 L12 22 L2 12 Z' fill='{c}' stroke='#ffffff' stroke-width='2' stroke-linejoin='round'/>"},
        {"star","#f2b134","<path d='M12 2 L14.9 8.6 L22 9.3 L16.6 14 L18.2 21 L12 17.3 L5.8 21 L7.4 14 L2 9.3 L9.1 8.6 Z' fill='{c}' stroke='#ffffff' stroke-width='1.5' stroke-linejoin='round'/>"},
        {"cross","#e4572e","<path d='M5 5 L19 19 M19 5 L5 19' stroke='#ffffff' stroke-width='6' stroke-linecap='round'/><path d='M5 5 L19 19 M19 5 L5 19' stroke='{c}' stroke-width='3.5' stroke-linecap='round'/>"},
        {"pin","#e4572e","<path d='M12 1.5 C7.6 1.5 4.5 4.8 4.5 9 C4.5 14.5 12 22.5 12 22.5 C12 22.5 19.5 14.5 19.5 9 C19.5 4.8 16.4 1.5 12 1.5 Z' fill='{c}' stroke='#ffffff' stroke-width='1.5'/><circle cx='12' cy='9' r='3' fill='#ffffff'/>"},
        {"house","#5b6c8f","<path d='M2.5 11.5 L12 3 L21.5 11.5 L19 11.5 L19 21 L5 21 L5 11.5 Z' fill='{c}' stroke='#ffffff' stroke-width='1.5' stroke-linejoin='round'/><rect x='10' y='14' width='4' height='7' fill='#ffffff'/>"},
        {"tree","#3c8d40","<rect x='10.8' y='13' width='2.4' height='9' fill='#7a5230'/><circle cx='12' cy='9.5' r='7.5' fill='{c}' stroke='#ffffff' stroke-width='1.5'/>"},
        {"drop","#2e86de","<path d='M12 2 C12 2 5 10.2 5 15 A7 7 0 0 0 19 15 C19 10.2 12 2 12 2 Z' fill='{c}' stroke='#ffffff' stroke-width='1.5'/>"},
        {"warning","#f2b134","<path d='M12 2.5 L22 20.5 L2 20.5 Z' fill='{c}' stroke='#333333' stroke-width='1.5' stroke-linejoin='round'/><rect x='11' y='8.5' width='2' height='6.5' rx='1' fill='#222222'/><circle cx='12' cy='17.6' r='1.2' fill='#222222'/>"},
        {"hospital","#d63031","<rect x='3' y='3' width='18' height='18' rx='3' fill='{c}' stroke='#ffffff' stroke-width='1.5'/><path d='M10 6.5 H14 V10 H17.5 V14 H14 V17.5 H10 V14 H6.5 V10 H10 Z' fill='#ffffff'/>"},
        {"fire","#e8590c","<path d='M12 2 C13.5 6 18 8.5 18 14 A6 6 0 0 1 6 14 C6 10.5 8.5 9 9.5 5.5 C10.8 8 12 9.5 12 9.5 C12 9.5 13 6 12 2 Z' fill='{c}' stroke='#ffffff' stroke-width='1.5' stroke-linejoin='round'/>"},
        {"people","#5b6c8f","<circle cx='12' cy='6.5' r='3.5' fill='{c}' stroke='#ffffff' stroke-width='1.2'/><path d='M5 21 C5 14.5 8 11.5 12 11.5 C16 11.5 19 14.5 19 21 Z' fill='{c}' stroke='#ffffff' stroke-width='1.2'/>"},
        {"flag","#d63031","<rect x='5' y='2' width='2' height='20' fill='#333333'/><path d='M7 3 L20 7 L7 11 Z' fill='{c}' stroke='#ffffff' stroke-width='1'/>"},
        {"gauge","#2e86de","<rect x='9' y='2' width='6' height='16' rx='3' fill='#ffffff' stroke='#333333' stroke-width='1.2'/><rect x='10.5' y='8' width='3' height='9' fill='{c}'/><circle cx='12' cy='19' r='3.5' fill='{c}' stroke='#333333' stroke-width='1.2'/>"},
    };
    return v;
}

std::string Lower(std::string s) { for(char & c : s) c = (char)(std::tolower((unsigned char)(c))); return s; }

}

std::vector<std::string> FHIconNames()
{
    std::vector<std::string> n;
    for(const BuiltinIcon & b : Builtins()) n.push_back(b.name);
    return n;
}

std::string FHIconSvg(const std::string & name, const std::string & color)
{
    for(const BuiltinIcon & b : Builtins())
    {
        if(Lower(name) != b.name) continue;
        std::string body = b.svg;
        std::string c = color.empty()? std::string(b.color) : color;
        for(size_t p = body.find("{c}"); p != std::string::npos; p = body.find("{c}",p + c.size())) body.replace(p,3,c);
        //(single quotes to double quotes: NanoSVG reads both, but some readers only the latter)
        std::replace(body.begin(),body.end(),'\'','"');
        return "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"24\" height=\"24\" viewBox=\"0 0 24 24\">" + body + "</svg>";
    }
    return "";
}

// the SVG text of an icon: a built-in name, an .svg file or SVG text
static bool FHIconText(const std::string & icon, const std::string & color, std::string & svg, std::string & err)
{
    svg = FHIconSvg(icon,color);
    if(!svg.empty()) return true;
    if(icon.find("<svg") != std::string::npos) { svg = icon; return true; }
    std::ifstream f(icon,std::ios::binary);
    if(!f) { err = "No icon " + icon + " (a built-in name, an .svg file or SVG text)"; return false; }
    std::stringstream ss;
    ss << f.rdbuf();
    svg = ss.str();
    return true;
}

// the parsed image of an icon (nullptr: an error)
static NSVGimage * FHParseIcon(const std::string & icon, const std::string & color, std::string & err)
{
    std::string svg;
    if(!FHIconText(icon,color,svg,err)) return nullptr;
    //(NanoSVG changes the text while it reads it)
    std::vector<char> text(svg.begin(),svg.end());
    text.push_back(0);
    NSVGimage * img = nsvgParse(text.data(),"px",96.0f);
    if(img == nullptr || img->width <= 0 || img->height <= 0)
    {
        if(img) nsvgDelete(img);
        err = "The SVG of " + icon.substr(0,60) + " can not be read";
        return nullptr;
    }
    return img;
}

bool FHRasterizeIcon(const std::string & icon, int size, const std::string & color, std::vector<unsigned char> & rgba, std::string & err)
{
    size = std::max(4,std::min(size,512));
    NSVGimage * img = FHParseIcon(icon,color,err);
    if(img == nullptr) return false;
    NSVGrasterizer * r = nsvgCreateRasterizer();
    rgba.assign((size_t)(size) * size * 4,0);
    //(the image fits the square, centered)
    float scale = (float)(size) / std::max(img->width,img->height);
    float tx = 0.5f * (size - img->width * scale), ty = 0.5f * (size - img->height * scale);
    nsvgRasterize(r,img,tx,ty,scale,rgba.data(),size,size,size * 4);
    nsvgDeleteRasterizer(r);
    nsvgDelete(img);
    return true;
}

bool FHIconShapes(const std::string & icon, float size, const std::string & color, std::vector<FHIconShape> & shapes, std::string & err)
{
    shapes.clear();
    NSVGimage * img = FHParseIcon(icon,color,err);
    if(img == nullptr) return false;
    //(as the rasterizer: the image fits the square, centered; here around 0, 0)
    float scale = size / std::max(img->width,img->height);
    float tx = -0.5f * img->width * scale, ty = -0.5f * img->height * scale;
    auto paint = [](const NSVGpaint & p, float opacity, float out[4])
    {
        unsigned int c = 0;
        if(p.type == NSVG_PAINT_COLOR) c = p.color;
        else if((p.type == NSVG_PAINT_LINEAR_GRADIENT || p.type == NSVG_PAINT_RADIAL_GRADIENT) && p.gradient != nullptr && p.gradient->nstops > 0) c = p.gradient->stops[0].color;
        else return;
        out[0] = (c & 0xff) / 255.0f;
        out[1] = ((c >> 8) & 0xff) / 255.0f;
        out[2] = ((c >> 16) & 0xff) / 255.0f;
        out[3] = ((c >> 24) & 0xff) / 255.0f * opacity;
    };
    for(NSVGshape * sh = img->shapes; sh != nullptr; sh = sh->next)
    {
        if(!(sh->flags & NSVG_FLAGS_VISIBLE)) continue;
        FHIconShape s;
        paint(sh->fill,sh->opacity,s.fill);
        paint(sh->stroke,sh->opacity,s.stroke);
        s.stroke_width = sh->strokeWidth * scale;
        s.evenodd = sh->fillRule == NSVG_FILLRULE_EVENODD;
        for(NSVGpath * p = sh->paths; p != nullptr; p = p->next)
        {
            if(p->npts < 1) continue;
            std::vector<float> v;
            v.reserve((size_t)(p->npts) * 2);
            for(int i = 0; i < p->npts; i++)
            {
                v.push_back(p->pts[i * 2] * scale + tx);
                v.push_back(p->pts[i * 2 + 1] * scale + ty);
            }
            s.paths.push_back(std::move(v));
            s.closed.push_back(p->closed != 0);
        }
        if(!s.paths.empty()) shapes.push_back(std::move(s));
    }
    nsvgDelete(img);
    return true;
}
