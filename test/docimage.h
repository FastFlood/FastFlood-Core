// pictures of maps and shapes for the documentation (test_docimages.cc): panels of rasters (a colour ramp or classes,
// with the relief of the elevation), shapes over the relief, a title above and a colour bar below every panel, the
// inputs left and the results right of an arrow; and the charts of functions (the FHChart of the Charts panel: lines,
// points, bars, areas, bands, a second axis, log axes) in the house style; written as png through GDAL
#ifndef DOCIMAGE_H
#define DOCIMAGE_H

#include <string>
#include <vector>
#include <array>
#include <cmath>
#include <fstream>
#include <algorithm>
#include <functional>
#include <set>
#include <map>
#include "gdal_priv.h"
#include "visualization/fhgisutil.h"
#include "visualization/fhchartdata.h"

#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "external/imgui/imstb_truetype.h"

namespace fhdocimg
{

struct RGB { float r = 1, g = 1, b = 1; };

inline RGB Hex(unsigned int h) { return {((h >> 16) & 255) / 255.0f,((h >> 8) & 255) / 255.0f,(h & 255) / 255.0f}; }
inline RGB Mix(RGB a, RGB b, float t) { return {a.r + (b.r - a.r) * t,a.g + (b.g - a.g) * t,a.b + (b.b - a.b) * t}; }
inline RGB Scale(RGB a, float f) { return {a.r * f,a.g * f,a.b * f}; }

// an image of rgb colours (0 to 1)
struct Image
{
    int w = 0, h = 0;
    std::vector<RGB> px;
    void Init(int iw, int ih, RGB bg) { w = iw; h = ih; px.assign((size_t)(w) * h,bg); }
    void Put(int x, int y, RGB c, float a = 1.0f)
    {
        if(x < 0 || y < 0 || x >= w || y >= h || a <= 0.0f) return;
        RGB & p = px[(size_t)(y) * w + x];
        p = a >= 1.0f? c : Mix(p,c,a);
    }
    void Rect(int x0, int y0, int x1, int y1, RGB c, float a = 1.0f)
    {
        for(int y = std::max(0,y0); y < std::min(h,y1); y++) for(int x = std::max(0,x0); x < std::min(w,x1); x++) Put(x,y,c,a);
    }
    void Frame(int x0, int y0, int x1, int y1, RGB c)
    {
        Rect(x0,y0,x1,y0 + 1,c); Rect(x0,y1 - 1,x1,y1,c); Rect(x0,y0,x0 + 1,y1,c); Rect(x1 - 1,y0,x1,y1,c);
    }
    // a line with smooth edges (width in pixels)
    void Line(double x0, double y0, double x1, double y1, RGB c, double width, float alpha = 1.0f)
    {
        double r = 0.5 * width;
        int xa = (int)(std::floor(std::min(x0,x1) - r - 1)), xb = (int)(std::ceil(std::max(x0,x1) + r + 1));
        int ya = (int)(std::floor(std::min(y0,y1) - r - 1)), yb = (int)(std::ceil(std::max(y0,y1) + r + 1));
        xa = std::max(xa,0); ya = std::max(ya,0); xb = std::min(xb,w - 1); yb = std::min(yb,h - 1);
        double dx = x1 - x0, dy = y1 - y0, l2 = dx * dx + dy * dy;
        for(int y = ya; y <= yb; y++) for(int x = xa; x <= xb; x++)
        {
            double px_ = x + 0.5, py_ = y + 0.5;
            double t = l2 > 0? std::clamp(((px_ - x0) * dx + (py_ - y0) * dy) / l2,0.0,1.0) : 0.0;
            double ex = x0 + t * dx - px_, ey = y0 + t * dy - py_;
            double d = std::sqrt(ex * ex + ey * ey);
            float a = (float)(std::clamp(r + 0.5 - d,0.0,1.0));
            if(a > 0) Put(x,y,c,a * alpha);
        }
    }
    void Disc(double cx, double cy, double r, RGB c, float alpha = 1.0f)
    {
        for(int y = (int)(cy - r - 1); y <= (int)(cy + r + 1); y++) for(int x = (int)(cx - r - 1); x <= (int)(cx + r + 1); x++)
        {
            double d = std::hypot(x + 0.5 - cx,y + 0.5 - cy);
            float a = (float)(std::clamp(r + 0.5 - d,0.0,1.0));
            if(a > 0) Put(x,y,c,a * alpha);
        }
    }
    bool SavePng(const std::string & file) const
    {
        GDALDriver * mem = GetGDALDriverManager()->GetDriverByName("MEM");
        GDALDriver * png = GetGDALDriverManager()->GetDriverByName("PNG");
        if(mem == nullptr || png == nullptr || w <= 0 || h <= 0) return false;
        GDALDataset * d = mem->Create("",w,h,3,GDT_Byte,nullptr);
        if(d == nullptr) return false;
        std::vector<unsigned char> band((size_t)(w) * h);
        bool ok = true;
        for(int b = 0; b < 3; b++)
        {
            for(size_t i = 0; i < band.size(); i++)
            {
                float v = b == 0? px[i].r : (b == 1? px[i].g : px[i].b);
                //(6 bits per colour: the files are much smaller, the difference can not be seen)
                int q = std::clamp((int)(std::lround(v * 63.0f)),0,63);
                band[i] = (unsigned char)((q << 2) | (q >> 4));
            }
            ok = ok && d->GetRasterBand(b + 1)->RasterIO(GF_Write,0,0,w,h,band.data(),w,h,GDT_Byte,0,0) == CE_None;
        }
        char ** opt = CSLSetNameValue(nullptr,"ZLEVEL","9");
        GDALDataset * o = ok? png->CreateCopy(file.c_str(),d,FALSE,opt,nullptr,nullptr) : nullptr;
        CSLDestroy(opt);
        if(o != nullptr) GDALClose(o);
        GDALClose(d);
        //(no .aux.xml next to the picture)
        std::error_code ec;
        std::filesystem::remove(file + ".aux.xml",ec);
        return o != nullptr;
    }
};

// text with a TrueType font (the font of the interface)
class Font
{
public:
    bool Load(const std::string & file)
    {
        std::ifstream f(file,std::ios::binary);
        m_Data.assign(std::istreambuf_iterator<char>(f),std::istreambuf_iterator<char>());
        m_Ok = !m_Data.empty() && stbtt_InitFont(&m_Info,m_Data.data(),stbtt_GetFontOffsetForIndex(m_Data.data(),0)) != 0;
        return m_Ok;
    }
    bool Ok() const { return m_Ok; }
    double Width(const std::string & s, double size) const
    {
        if(!m_Ok) return 0.55 * size * s.size();
        float sc = stbtt_ScaleForPixelHeight(&m_Info,(float)(size));
        double x = 0;
        for(size_t i = 0; i < s.size(); i++)
        {
            int adv = 0, lsb = 0;
            stbtt_GetCodepointHMetrics(&m_Info,(unsigned char)(s[i]),&adv,&lsb);
            x += adv * sc;
            if(i + 1 < s.size()) x += sc * stbtt_GetCodepointKernAdvance(&m_Info,(unsigned char)(s[i]),(unsigned char)(s[i+1]));
        }
        return x;
    }
    // draws text with its baseline at y, returns the width
    double Draw(Image & img, double x, double y, const std::string & s, double size, RGB c) const
    {
        if(!m_Ok) return 0;
        float sc = stbtt_ScaleForPixelHeight(&m_Info,(float)(size));
        double x0 = x;
        for(size_t i = 0; i < s.size(); i++)
        {
            int ch = (unsigned char)(s[i]);
            int adv = 0, lsb = 0;
            stbtt_GetCodepointHMetrics(&m_Info,ch,&adv,&lsb);
            float sx = (float)(x - std::floor(x));
            int bw = 0, bh = 0, ox = 0, oy = 0;
            unsigned char * bm = stbtt_GetCodepointBitmapSubpixel(&m_Info,sc,sc,sx,0.0f,ch,&bw,&bh,&ox,&oy);
            if(bm != nullptr)
            {
                for(int j = 0; j < bh; j++) for(int k = 0; k < bw; k++)
                {
                    img.Put((int)(std::floor(x)) + ox + k,(int)(std::lround(y)) + oy + j,c,bm[j * bw + k] / 255.0f);
                }
                stbtt_FreeBitmap(bm,nullptr);
            }
            x += adv * sc;
            if(i + 1 < s.size()) x += sc * stbtt_GetCodepointKernAdvance(&m_Info,ch,(unsigned char)(s[i+1]));
        }
        return x - x0;
    }
private:
    std::vector<unsigned char> m_Data;
    stbtt_fontinfo m_Info;
    bool m_Ok = false;
};

// colour ramps
inline RGB Ramp(const std::vector<unsigned int> & stops, double t)
{
    t = std::clamp(t,0.0,1.0) * (stops.size() - 1);
    size_t i = std::min((size_t)(t),stops.size() - 2);
    return Mix(Hex(stops[i]),Hex(stops[i+1]),(float)(t - i));
}
inline const std::vector<unsigned int> & RampTerrain() { static std::vector<unsigned int> s = {0x2d6a4f,0x74a557,0xd9c98c,0xb08a5b,0x8c6f5a,0xf1efe9}; return s; }
inline const std::vector<unsigned int> & RampViridis() { static std::vector<unsigned int> s = {0x440154,0x3b528b,0x21918c,0x5ec962,0xfde725}; return s; }
inline const std::vector<unsigned int> & RampWater() { static std::vector<unsigned int> s = {0xf7fbff,0xc6dbef,0x6baed6,0x2171b5,0x08306b}; return s; }
inline const std::vector<unsigned int> & RampHeat() { static std::vector<unsigned int> s = {0xfff5eb,0xfdbe85,0xfd8d3c,0xd94701,0x7f2704}; return s; }
inline const std::vector<unsigned int> & RampCyclic() { static std::vector<unsigned int> s = {0xd7301f,0xfdae61,0xe6d84a,0x66bd63,0x1f9e89,0x3182bd,0x6a51a3,0xc51b7d,0xd7301f}; return s; }
inline const std::vector<unsigned int> & RampGrey() { static std::vector<unsigned int> s = {0x1a1a1a,0x7f7f7f,0xf5f5f5}; return s; }
inline const std::vector<unsigned int> & RampDiverging() { static std::vector<unsigned int> s = {0x2166ac,0x92c5de,0xf7f7f7,0xf4a582,0xb2182b}; return s; }
inline RGB Category(int i)
{
    static const unsigned int c[12] = {0x4e79a7,0xf28e2b,0xe15759,0x76b7b2,0x59a14f,0xedc948,0xb07aa1,0xff9da7,0x9c755f,0x86bcb6,0xd37295,0xbab0ac};
    return Hex(c[((i % 12) + 12) % 12]);
}

// how the values of a map are coloured
struct Style
{
    enum Kind { Continuous, Classes, Binary, Ids, Direction, Empty } kind = Empty;
    double lo = 0, hi = 1;
    bool log = false;
    std::vector<double> classes;
    const std::vector<unsigned int> * ramp = nullptr;

    bool relief = true;                  // shaded with the relief
    double low_alpha = 1.0;              // the opacity of the lowest class (stream orders: the many small ones faint)
    std::string legend;                  // a text instead of the colour bar
    bool zero_clear = false;             // 0 is the background (pits, streams, heights of buildings): not drawn
    bool shadow = false;                 // a binary map of shadows: 0 dark

    RGB Color(double v) const
    {
        if(kind == Binary && shadow) return v > 0.5? Hex(0xfff3c4) : Hex(0x2a2a3a);
        if(kind == Binary) return v > 0.5? Hex(0x1f6fb5) : Hex(0xf3efe2);
        if(kind == Direction)
        {
            //(drain directions of the numeric keypad: a colour wheel of the 8 directions, pits black)
            static const double ang[10] = {0,225,180,135,270,-1,90,315,0,45};
            int k = (int)(std::lround(v));
            if(k < 1 || k > 9 || k == 5) return Hex(0x111111);
            return Ramp(RampCyclic(),ang[k] / 360.0);
        }
        if(kind == Ids)
        {
            //(numbers of areas: neighbours should differ, the colours go round with a light and a dark variant)
            long long k = (long long)(std::llround(v));
            unsigned long long h = (unsigned long long)(k) * 2654435761ULL;
            RGB c = Category((int)(h % 12));
            int shade = (int)((h >> 8) % 3);
            return shade == 0? c : (shade == 1? Mix(c,Hex(0xffffff),0.35f) : Scale(c,0.75f));
        }
        if(kind == Classes)
        {
            auto it = std::lower_bound(classes.begin(),classes.end(),v - 1e-9);
            return Category((int)(it - classes.begin()));
        }
        double t = 0.5;
        if(hi > lo)
        {
            if(log) t = std::log1p(std::max(0.0,v - lo)) / std::log1p(hi - lo);
            else t = (v - lo) / (hi - lo);
        }
        return Ramp(*ramp,t);
    }
};

inline bool Has(const std::string & s, std::initializer_list<const char *> words)
{
    std::string l = s;
    std::transform(l.begin(),l.end(),l.begin(),[](unsigned char c){ return (char)(std::tolower(c)); });
    for(const char * w : words) if(l.find(w) != std::string::npos) return true;
    return false;
}

inline bool IsInteger(const GeoMapf * m)
{
    for(int r = 0; r < m->nrRows(); r++) for(int c = 0; c < m->nrCols(); c++)
    {
        float x = m->data[r][c];
        if(!fhgis::IsMV(x) && x != std::floor(x)) return false;
    }
    return true;
}

// how a map is coloured; elevation: the range of the elevation of the example (results in that range, such as a filled
// or smoothed elevation, get the colours of the elevation)
inline Style StyleOf(const GeoMapf * m, const std::string & name, double elev_lo = 0, double elev_hi = -1)
{
    Style s;
    std::vector<float> v;
    bool integer = true;
    size_t zeros = 0;
    for(int r = 0; r < m->nrRows(); r++) for(int c = 0; c < m->nrCols(); c++)
    {
        float x = m->data[r][c];
        if(fhgis::IsMV(x)) continue;
        v.push_back(x);
        if(x == 0.0f) zeros++;
        if(integer && x != std::floor(x)) integer = false;
    }
    if(v.empty()) return s;
    bool ldd = Has(name,{"ldd"}) && integer;
    s.shadow = Has(name,{"shadow"});
    //(mostly 0 with a few other values: 0 is the background, the rest is styled; not for a map of 0 and 1)
    std::set<float> all_distinct;
    for(float x : v) { all_distinct.insert(x); if(all_distinct.size() > 13) break; }
    bool binary = integer && all_distinct.size() <= 2 && *all_distinct.begin() >= 0 && *all_distinct.rbegin() <= 1;
    if(!ldd && !binary && zeros > v.size() * 85 / 100 && zeros < v.size())
    {
        std::vector<float> nz;
        for(float x : v) if(x != 0.0f) nz.push_back(x);
        v.swap(nz);
        s.zero_clear = true;
    }
    std::set<float> distinct;
    for(float x : v) { distinct.insert(x); if(distinct.size() > 13) break; }
    if(ldd && *distinct.rbegin() <= 9)
    {
        s.kind = Style::Direction;
        return s;
    }
    if(binary)
    {
        s.kind = Style::Binary;
        return s;
    }
    bool id_name = Has(name,{"unit","basin","catchment","segment","cluster","zone","label","object","region","patch","polygon","path","stream","id"}) && !Has(name,{"share","fraction","area_m","order","width","length","distance"});
    if(integer && distinct.size() > 12 && id_name)
    {
        s.kind = Style::Ids;
        s.legend = "numbers, each its own colour";
        return s;
    }
    if(integer && distinct.size() <= 12 && !Has(name,{"dem","elev","height","heights"}))
    {
        s.kind = Style::Classes;
        s.classes.assign(distinct.begin(),distinct.end());
        if(Has(name,{"order"}) && s.classes.size() > 4) s.low_alpha = 0.2;
        return s;
    }
    s.kind = Style::Continuous;
    std::sort(v.begin(),v.end());
    auto q = [&v](double f) { return (double)(v[std::min(v.size() - 1,(size_t)(f * (v.size() - 1)))]); };
    s.lo = q(0.02); s.hi = q(0.98);
    if(s.hi <= s.lo) { s.lo = v.front(); s.hi = v.back(); }
    if(s.hi <= s.lo) { s.hi = s.lo + 1.0; }
    double med = q(0.5);
    bool skew = s.lo >= 0 && s.hi > 20.0 * std::max(med - s.lo,1e-9);
    if(skew) { s.lo = v.front(); s.hi = q(0.995); }
    double er = elev_hi - elev_lo;
    bool in_range = er > 0 && s.lo >= elev_lo - 0.1 * er && s.hi <= elev_hi + 0.1 * er;
    bool in_elev = in_range && s.hi - s.lo > 0.5 * er;
    bool strong = Has(name,{"dem","elev","dtm","dsm","steep","terrain"}) && !Has(name,{"above","hand","depth","change"});
    bool weak = Has(name,{"filled","monoton","smooth","burn","cut","mosaic","clipped","window","statistic","resample","zonal"}) && !Has(name,{"change","deviation","variance","total"});
    if(Has(name,{"change"}))
    {
        double a = std::max(std::fabs(s.lo),std::fabs(s.hi));
        s.lo = -a; s.hi = a;
        s.ramp = &RampDiverging();
    }else if(Has(name,{"hillshade","shade"}))
    {
        s.ramp = &RampGrey();
        s.relief = false;
    }else if(Has(name,{"aspect","azimuth"}) && !Has(name,{"var","dev"}) && s.lo >= -1 && s.hi <= 361)
    {
        s.lo = 0; s.hi = 360;
        s.ramp = &RampCyclic();
    }else if(strong || (weak && in_range) || in_elev)
    {
        s.ramp = &RampTerrain();
    }else if(s.lo < 0 && s.hi > 0 && std::min(-s.lo,s.hi) > 0.1 * std::max(-s.lo,s.hi))
    {
        double a = std::max(-s.lo,s.hi);
        s.lo = -a; s.hi = a;
        s.ramp = &RampDiverging();
    }else if(Has(name,{"accu","flow","upstream","area","depth","water","rain","wet","twi","discharge","stream","catch","flux","precip","runoff","lake","flood","surface"}))
    {
        s.ramp = &RampWater();
        s.log = skew;
    }else if(Has(name,{"slope","temp","heat","sun","shadow","radiation","global","beam","diffuse","risk","hazard","density","distance","cost","time","length","height","rough","rugged","tri"}))
    {
        s.ramp = &RampHeat();
        s.log = skew;
    }else
    {
        s.ramp = &RampViridis();
        s.log = skew;
    }
    return s;
}

// the relief of an elevation map (0 dark to 1 light) per cell
struct Relief
{
    const GeoMapf * dem = nullptr;
    std::vector<float> hs;
    void Make(const GeoMapf * m)
    {
        dem = m;
        hs.assign((size_t)(m->nrRows()) * m->nrCols(),0.7f);
        double dx = std::fabs(m->cellSizeX()), dy = std::fabs(m->cellSizeY());
        if(fhgis::Geographic(m)) fhgis::CellMeters(m,dx,dy);
        double az = 315.0 * 3.14159265358979 / 180.0, alt = 45.0 * 3.14159265358979 / 180.0;
        auto z = [m](int r, int c) {
            r = std::clamp(r,0,m->nrRows() - 1); c = std::clamp(c,0,m->nrCols() - 1);
            float v = m->data[r][c];
            return fhgis::IsMV(v)? std::nanf("") : v;
        };
        for(int r = 0; r < m->nrRows(); r++) for(int c = 0; c < m->nrCols(); c++)
        {
            float z0 = z(r,c);
            if(std::isnan(z0)) continue;
            auto g = [&](int rr, int cc) { float v = z(rr,cc); return std::isnan(v)? z0 : v; };
            double dzdx = ((g(r-1,c+1) + 2 * g(r,c+1) + g(r+1,c+1)) - (g(r-1,c-1) + 2 * g(r,c-1) + g(r+1,c-1))) / (8.0 * dx);
            double dzdy = ((g(r+1,c-1) + 2 * g(r+1,c) + g(r+1,c+1)) - (g(r-1,c-1) + 2 * g(r-1,c) + g(r-1,c+1))) / (8.0 * dy);
            dzdx *= 2.5; dzdy *= 2.5;
            double slope = std::atan(std::sqrt(dzdx * dzdx + dzdy * dzdy));
            double aspect = std::atan2(dzdy,-dzdx);
            double v = std::cos(alt) * std::cos(slope) + std::sin(alt) * std::sin(slope) * std::cos(az - aspect - 3.14159265358979 / 2.0);
            hs[(size_t)(r) * m->nrCols() + c] = (float)(std::clamp(v,0.0,1.0));
        }
    }
    // the relief at a coordinate (-1: none)
    float At(double x, double y) const
    {
        int r = 0, c = 0;
        if(dem == nullptr || !fhgis::CellOf(dem,x,y,r,c)) return -1.0f;
        return hs[(size_t)(r) * dem->nrCols() + c];
    }
};

// the part of the world a panel shows, and its size in pixels
struct View
{
    double x0 = 0, y0 = 0, x1 = 1, y1 = 1;   // west, south, east, north
    int w = 300, h = 300;
    double PX(double x) const { return (x - x0) / (x1 - x0) * w; }
    double PY(double y) const { return (y1 - y) / (y1 - y0) * h; }
    double X(double px) const { return x0 + (px + 0.5) / w * (x1 - x0); }
    double Y(double py) const { return y1 - (py + 0.5) / h * (y1 - y0); }
};

inline bool ExtentOf(const GeoMapf * m, View & v)
{
    v.x0 = std::min(m->west(),m->west() + m->nrCols() * m->cellSizeX());
    v.x1 = std::max(m->west(),m->west() + m->nrCols() * m->cellSizeX());
    v.y0 = std::min(m->north(),m->north() + m->nrRows() * m->cellSizeY());
    v.y1 = std::max(m->north(),m->north() + m->nrRows() * m->cellSizeY());
    return v.x1 > v.x0 && v.y1 > v.y0;
}
inline bool ExtentOf(ShapeFile * s, View & v)
{
    bool any = false;
    double x0 = 1e300, y0 = 1e300, x1 = -1e300, y1 = -1e300;
    for(int li = 0; li < s->GetLayerCount(); li++) for(int fi = 0; fi < s->GetLayer(li)->GetFeatureCount(); fi++)
    {
        Feature * f = s->GetLayer(li)->GetFeature(fi);
        for(int si = 0; si < f->GetShapeCount(); si++)
        {
            LSMShape * sh = f->GetShape(si);
            if(sh == nullptr) continue;
            BoundingBox b = sh->GetBoundingBox();
            if(!std::isfinite(b.GetMinX()) || !std::isfinite(b.GetMaxY())) continue;
            x0 = std::min(x0,b.GetMinX()); x1 = std::max(x1,b.GetMaxX());
            y0 = std::min(y0,b.GetMinY()); y1 = std::max(y1,b.GetMaxY());
            any = true;
        }
    }
    if(!any) return false;
    double px = std::max(0.06 * (x1 - x0),0.06 * (y1 - y0));
    if(px <= 0) px = 1.0;
    v.x0 = x0 - px; v.x1 = x1 + px; v.y0 = y0 - px; v.y1 = y1 + px;
    return true;
}

// one panel: a map or shapes with a title
struct Panel
{
    std::string title;
    const GeoMapf * map = nullptr;
    ShapeFile * shapes = nullptr;
    ShapeFile * under = nullptr;      // shapes drawn faintly below (the input of a result)
    std::string attribute;            // shapes coloured by this attribute
    bool vertices = false;            // the vertices of lines as dots
    std::map<int,std::string> class_names;   // names of the classes of a map (land use, landforms)
    bool own_view = false;            // drawn in its own extent (another coordinate system)
    int color = 0;                    // the colour of lines and points
    std::string style_name;           // the colours chosen as for a map of this name (empty: the title)
};

// the colours of the features of shapes by an attribute (numbers: a ramp, text: classes); empty: no such attribute
struct AttributeColors
{
    std::vector<RGB> colors;
    std::string legend;
    double lo = 0, hi = 0;
    bool numeric = false;
    std::vector<std::string> names;
};
inline AttributeColors ColorsOf(ShapeFile * s, const std::string & attr)
{
    AttributeColors a;
    if(attr.empty()) return a;
    std::vector<std::string> vals;
    for(int li = 0; li < s->GetLayerCount(); li++)
    {
        ShapeLayer * l = s->GetLayer(li);
        int ai = -1;
        for(int i = 0; i < l->GetNumberOfAttributes(); i++) if(l->GetAttributeName(i) == attr) ai = i;
        for(int fi = 0; fi < l->GetFeatureCount(); fi++) vals.push_back(ai >= 0? l->GetAttributeValue(ai,fi) : std::string());
    }
    bool numeric = !vals.empty();
    std::vector<double> num;
    for(const std::string & x : vals)
    {
        char * end = nullptr;
        double d = std::strtod(x.c_str(),&end);
        if(x.empty() || end == x.c_str() || *end != 0) { numeric = false; break; }
        num.push_back(d);
    }
    std::set<std::string> distinct(vals.begin(),vals.end());
    bool whole = numeric;
    for(double d : num) if(d != std::floor(d)) whole = false;
    if(numeric)
    {
        //(numbers as text without trailing zeros)
        for(std::string & x : vals)
        {
            char b[32];
            std::snprintf(b,32,"%g",std::strtod(x.c_str(),nullptr));
            x = b;
        }
        distinct = std::set<std::string>(vals.begin(),vals.end());
    }
    if(numeric && (distinct.size() > 12 || (!whole && distinct.size() > 2)))
    {
        std::vector<double> sorted = num;
        std::sort(sorted.begin(),sorted.end());
        a.lo = sorted[sorted.size() / 50]; a.hi = sorted[sorted.size() - 1 - sorted.size() / 50];
        if(a.hi <= a.lo) a.hi = a.lo + 1;
        a.numeric = true;
        for(double d : num) a.colors.push_back(Ramp(RampViridis(),(d - a.lo) / (a.hi - a.lo)));
    }else
    {
        a.names.assign(distinct.begin(),distinct.end());
        for(const std::string & x : vals) a.colors.push_back(Category((int)(std::find(a.names.begin(),a.names.end(),x) - a.names.begin())));
    }
    a.legend = attr;
    return a;
}

// draws shapes into a panel: polygons filled per feature (classes, or the colours of an attribute), lines and points;
// faint: in grey, below a result
inline void DrawShapes(Image & img, int ox, int oy, const View & v, ShapeFile * s, int color, const AttributeColors * ac = nullptr, bool faint = false, bool vertices = false)
{
    int nf = 0;
    for(int li = 0; li < s->GetLayerCount(); li++) nf += s->GetLayer(li)->GetFeatureCount();
    int k = 0;
    double ptr = nf > 1000? 1.6 : (nf > 400? 2.2 : (nf > 60? 3.0 : 4.2));
    RGB grey = Hex(0x8a8a8a);
    for(int li = 0; li < s->GetLayerCount(); li++) for(int fi = 0; fi < s->GetLayer(li)->GetFeatureCount(); fi++, k++)
    {
        Feature * f = s->GetLayer(li)->GetFeature(fi);
        bool by_attr = ac != nullptr && k < (int)(ac->colors.size());
        std::vector<fhgis::Poly> polys;
        fhgis::FeaturePolys(f,polys);
        RGB pc = faint? grey : (by_attr? ac->colors[k] : (nf <= 40? Category(k) : Category(color)));
        float fill_a = faint? 0.25f : (nf > 40 && !by_attr? 0.85f : 0.6f);
        for(const fhgis::Poly & q : polys)
        {
            //(even-odd fill of the rings, row by row)
            std::vector<const fhgis::Path *> rings = {&q.outer};
            for(const auto & hl : q.holes) rings.push_back(&hl);
            double ymin = 1e300, ymax = -1e300;
            for(const auto * r : rings) for(const auto & p : *r) { ymin = std::min(ymin,v.PY(p.second)); ymax = std::max(ymax,v.PY(p.second)); }
            int ya = std::max(0,(int)(std::floor(ymin))), yb = std::min(v.h - 1,(int)(std::ceil(ymax)));
            for(int y = ya; y <= yb; y++)
            {
                double yc = y + 0.5;
                std::vector<double> xs;
                for(const auto * r : rings)
                {
                    for(size_t i = 0; i < r->size(); i++)
                    {
                        const auto & a = (*r)[i];
                        const auto & b = (*r)[(i + 1) % r->size()];
                        double ay = v.PY(a.second), by = v.PY(b.second);
                        if((ay <= yc) != (by <= yc))
                        {
                            double t = (yc - ay) / (by - ay);
                            xs.push_back(v.PX(a.first) + t * (v.PX(b.first) - v.PX(a.first)));
                        }
                    }
                }
                std::sort(xs.begin(),xs.end());
                for(size_t i = 0; i + 1 < xs.size(); i += 2)
                {
                    int xa = std::max(0,(int)(std::lround(xs[i]))), xb = std::min(v.w,(int)(std::lround(xs[i+1])));
                    for(int x = xa; x < xb; x++) img.Put(ox + x,oy + y,pc,fill_a);
                }
            }
            //(polygons smaller than a few pixels, such as buildings: a dot keeps them visible)
            {
                double x0 = 1e300, x1 = -1e300, y0 = 1e300, y1 = -1e300;
                for(const auto & p : q.outer) { x0 = std::min(x0,v.PX(p.first)); x1 = std::max(x1,v.PX(p.first)); y0 = std::min(y0,v.PY(p.second)); y1 = std::max(y1,v.PY(p.second)); }
                if(x1 - x0 < 3.5 && y1 - y0 < 3.5) img.Disc(ox + 0.5 * (x0 + x1),oy + 0.5 * (y0 + y1),1.9,faint? grey : Scale(pc,0.85f),faint? 0.5f : 1.0f);
            }
            for(const auto * r : rings)
            {
                for(size_t i = 0; i < r->size(); i++)
                {
                    const auto & a = (*r)[i];
                    const auto & b = (*r)[(i + 1) % r->size()];
                    img.Line(ox + v.PX(a.first),oy + v.PY(a.second),ox + v.PX(b.first),oy + v.PY(b.second),faint? grey : Scale(pc,0.6f),1.0,faint? 0.5f : 1.0f);
                }
            }
        }
        std::vector<fhgis::Path> lines;
        fhgis::FeatureLines(f,lines);
        RGB lc = faint? grey : (by_attr? ac->colors[k] : (nf <= 12? Category(color + k) : Category(color)));
        double lw = faint? 4.0 : (nf > 200? 1.6 : 2.4);
        for(const fhgis::Path & p : lines)
        {
            if(!faint) for(size_t i = 0; i + 1 < p.size(); i++) img.Line(ox + v.PX(p[i].first),oy + v.PY(p[i].second),ox + v.PX(p[i+1].first),oy + v.PY(p[i+1].second),Hex(0xffffff),lw + 1.6,0.8f);
            for(size_t i = 0; i + 1 < p.size(); i++) img.Line(ox + v.PX(p[i].first),oy + v.PY(p[i].second),ox + v.PX(p[i+1].first),oy + v.PY(p[i+1].second),Scale(lc,0.9f),lw,faint? 0.35f : 1.0f);
            if(vertices && !faint) for(const auto & q : p) { img.Disc(ox + v.PX(q.first),oy + v.PY(q.second),3.0,Hex(0xffffff)); img.Disc(ox + v.PX(q.first),oy + v.PY(q.second),2.0,Scale(lc,0.6f)); }
        }
        for(int si = 0; si < f->GetShapeCount(); si++)
        {
            LSMShape * sh = f->GetShape(si);
            if(sh == nullptr) continue;
            std::vector<std::pair<double,double>> pts;
            if(sh->GetType() == FH_SHAPE_POINT) pts.push_back({((LSMPoint *)(sh))->GetX(),((LSMPoint *)(sh))->GetY()});
            else if(sh->GetType() == FH_SHAPE_MULTIPOINT)
            {
                LSMMultiPoint * mp = (LSMMultiPoint *)(sh);
                for(int i = 0; i < mp->GetPointCount(); i++) pts.push_back({mp->GetPoint(i)->GetX(),mp->GetPoint(i)->GetY()});
            }
            RGB c = faint? grey : (by_attr? ac->colors[k] : Category(color));
            for(auto & p : pts)
            {
                double px = ox + v.PX(p.first), py = oy + v.PY(p.second);
                if(px < ox - 5 || py < oy - 5 || px > ox + v.w + 5 || py > oy + v.h + 5) continue;
                if(!faint) img.Disc(px,py,ptr + (ptr > 2? 1.2 : 0.6),Hex(0xffffff));
                img.Disc(px,py,ptr,c,faint? 0.5f : 1.0f);
            }
        }
    }
}

inline bool SameGridAs(const GeoMapf * a, const GeoMapf * b)
{
    return a != nullptr && b != nullptr && a->nrRows() == b->nrRows() && a->nrCols() == b->nrCols() && std::fabs(a->west() - b->west()) < 1e-6 * std::max(1.0,std::fabs(a->west()))
        && std::fabs(a->north() - b->north()) < 1e-6 * std::max(1.0,std::fabs(a->north())) && std::fabs(a->cellSizeX() - b->cellSizeX()) < 1e-9 * std::max(1.0,std::fabs(a->cellSizeX()));
}

// a picture of inputs and results; inputs left of an arrow, results right of it
class Figure
{
public:
    std::vector<Panel> inputs, outputs;
    const GeoMapf * dem = nullptr;            // the elevation for the relief under everything
    const Font * font = nullptr;
    double zoom[4] = {0,0,0,0};              // west, south, east, north of the view (empty: everything)

    bool Render(const std::string & file)
    {
        //the common view: the extent of the first map, otherwise of the shapes (those near the first)
        View common;
        bool have = false;
        for(auto * list : {&inputs,&outputs}) for(Panel & p : *list)
        {
            View e;
            if(p.map == nullptr || !ExtentOf(p.map,e)) continue;
            if(!have) { common = e; have = true; }
            else if(e.x0 < common.x1 && e.x1 > common.x0 && e.y0 < common.y1 && e.y1 > common.y0)
            {
                common.x0 = std::min(common.x0,e.x0); common.y0 = std::min(common.y0,e.y0); common.x1 = std::max(common.x1,e.x1); common.y1 = std::max(common.y1,e.y1);
            }
        }
        if(!have)
        {
            View u; bool any = false;
            for(auto * list : {&inputs,&outputs}) for(Panel & p : *list)
            {
                View e;
                if(p.shapes != nullptr && ExtentOf(p.shapes,e))
                {
                    if(!any) { u = e; any = true; }
                    else if(e.x0 < u.x1 && e.x1 > u.x0 && e.y0 < u.y1 && e.y1 > u.y0) { u.x0 = std::min(u.x0,e.x0); u.y0 = std::min(u.y0,e.y0); u.x1 = std::max(u.x1,e.x1); u.y1 = std::max(u.y1,e.y1); }
                }
            }
            if(!any) return false;
            common = u; have = true;
        }
        if(zoom[2] > zoom[0] && zoom[3] > zoom[1]) { common.x0 = zoom[0]; common.y0 = zoom[1]; common.x1 = zoom[2]; common.y1 = zoom[3]; }
        //panels in another coordinate system (or far away) get their own view
        for(auto * list : {&inputs,&outputs}) for(Panel & p : *list)
        {
            View e;
            bool ok = p.map? ExtentOf(p.map,e) : (p.shapes? ExtentOf(p.shapes,e) : false);
            if(!ok) continue;
            bool overlap = e.x0 < common.x1 && e.x1 > common.x0 && e.y0 < common.y1 && e.y1 > common.y0;
            p.own_view = !overlap;
        }
        Relief relief;
        if(dem != nullptr)
        {
            relief.Make(dem);
            std::vector<float> v;
            for(int r = 0; r < dem->nrRows(); r++) for(int c = 0; c < dem->nrCols(); c++) if(!fhgis::IsMV(dem->data[r][c])) v.push_back(dem->data[r][c]);
            std::sort(v.begin(),v.end());
            if(!v.empty()) { m_ElevLo = v[v.size() / 50]; m_ElevHi = v[v.size() - 1 - v.size() / 50]; }
        }

        const int pw = 300;
        auto size = [&](View & v) {
            double asp = (v.y1 - v.y0) / std::max(1e-12,v.x1 - v.x0);
            v.w = pw; v.h = (int)(std::clamp(pw * asp,150.0,400.0));
            //(the extent is widened so that the cells stay square)
            double want = (double)(v.h) / v.w * (v.x1 - v.x0);
            double cy = 0.5 * (v.y0 + v.y1);
            if(want > v.y1 - v.y0) { v.y0 = cy - 0.5 * want; v.y1 = cy + 0.5 * want; }
            else { double wx = (v.y1 - v.y0) * v.w / v.h, cx = 0.5 * (v.x0 + v.x1); v.x0 = cx - 0.5 * wx; v.x1 = cx + 0.5 * wx; }
        };
        size(common);
        std::vector<View> vin, vout;
        int ph = common.h;
        auto viewOf = [&](const Panel & p) {
            View v = common;
            if(p.own_view) { if(p.map) ExtentOf(p.map,v); else ExtentOf(p.shapes,v); size(v); }
            return v;
        };
        for(Panel & p : inputs) { vin.push_back(viewOf(p)); ph = std::max(ph,vin.back().h); }
        for(Panel & p : outputs) { vout.push_back(viewOf(p)); ph = std::max(ph,vout.back().h); }

        const int margin = 14, gap = 14, title_h = 26, legend_h = 34, arrow_w = 44;
        int W = margin * 2 + (int)(inputs.size() + outputs.size()) * pw + (int)(std::max<size_t>(1,inputs.size() + outputs.size()) - 1) * gap + (inputs.empty()? 0 : arrow_w - gap);
        int H = margin + title_h + ph + legend_h + margin / 2;
        Image img;
        img.Init(W,H,Hex(0xffffff));
        int x = margin;
        int y = margin + title_h;
        for(size_t i = 0; i < inputs.size(); i++)
        {
            DrawPanel(img,x,y,vin[i],inputs[i],relief,false);
            x += pw + gap;
        }
        if(!inputs.empty())
        {
            //the arrow between the inputs and the results
            x += arrow_w - 2 * gap;
            double ax0 = x - arrow_w + gap + 8, ax1 = x + gap - 8, ay = y + 0.5 * ph;
            img.Line(ax0,ay,ax1,ay,Hex(0x555555),2.5);
            img.Line(ax1 - 9,ay - 7,ax1,ay,Hex(0x555555),2.5);
            img.Line(ax1 - 9,ay + 7,ax1,ay,Hex(0x555555),2.5);
            x += gap;
        }
        for(size_t i = 0; i < outputs.size(); i++)
        {
            DrawPanel(img,x,y,vout[i],outputs[i],relief,true);
            x += pw + gap;
        }
        return img.SavePng(file);
    }

private:
    double m_ElevLo = 0, m_ElevHi = -1;

    std::string Num(double v) const
    {
        char b[32];
        double a = std::fabs(v);
        if(a != 0 && (a >= 1e5 || a < 1e-2)) std::snprintf(b,32,"%.2g",v);
        else if(a >= 100) std::snprintf(b,32,"%.0f",v);
        else if(a >= 10) std::snprintf(b,32,"%.1f",v);
        else std::snprintf(b,32,"%.2f",v);
        return b;
    }

    void DrawPanel(Image & img, int ox, int oy, const View & v, const Panel & p, const Relief & relief, bool result)
    {
        RGB text = Hex(0x222222), soft = Hex(0x666666);
        //title
        if(font != nullptr)
        {
            std::string t = p.title;
            while(t.size() > 3 && font->Width(t,15) > v.w) t = t.substr(0,t.size() - 4) + "...";
            font->Draw(img,ox,oy - 9,t,15,result? Hex(0x0b4f8a) : text);
        }
        Image pi;
        pi.Init(v.w,v.h,Hex(0xffffff));
        bool relief_here = !p.own_view && relief.dem != nullptr;
        //the background: the relief in grey
        for(int y = 0; y < v.h; y++) for(int x = 0; x < v.w; x++)
        {
            float h = relief_here? relief.At(v.X(x),v.Y(y)) : -1.0f;
            pi.Put(x,y,h >= 0? Scale(Hex(0xffffff),0.62f + 0.38f * h) : Hex(0xf4f4f2));
        }
        Style st;
        if(p.map != nullptr)
        {
            st = StyleOf(p.map,p.style_name.empty()? p.title : p.style_name,m_ElevLo,m_ElevHi);
            //(shaded with the relief only on the grid of the elevation: a coarser map shows its own cells)
            bool shade = relief_here && st.relief && SameGridAs(p.map,relief.dem);
            //the cells: colours per pixel, sparse maps (streams, pits) drawn a pixel wider
            std::vector<RGB> col((size_t)(v.w) * v.h);
            std::vector<float> alpha((size_t)(v.w) * v.h,0.0f);
            size_t fg = 0, all = 0;
            for(int y = 0; y < v.h; y++) for(int x = 0; x < v.w; x++)
            {
                int r = 0, c = 0;
                if(!fhgis::CellOf(p.map,v.X(x),v.Y(y),r,c)) continue;
                all++;
                float val = p.map->data[r][c];
                if(fhgis::IsMV(val) || st.kind == Style::Empty) continue;
                if(st.zero_clear && val == 0.0f) continue;
                RGB cc = st.Color(val);
                float a = 1.0f;
                if(st.kind == Style::Binary && st.shadow) a = val < 0.5? 0.6f : 0.0f;
                else if(st.kind == Style::Binary && val < 0.5) a = 0.3f;
                if(st.kind == Style::Classes && st.low_alpha < 1.0 && st.classes.size() > 3 && val < st.classes[st.classes.size() - 3]) a = (float)(st.low_alpha);
                if(a <= 0.0f) continue;
                if(shade) { float h = relief.At(v.X(x),v.Y(y)); if(h >= 0) cc = Scale(cc,0.72f + 0.38f * h); }
                col[(size_t)(y) * v.w + x] = cc;
                alpha[(size_t)(y) * v.w + x] = a;
                if(a >= 0.99f) fg++;
            }
            bool sparse = all > 0 && fg > 0 && fg < all / 30;
            for(int y = 0; y < v.h; y++) for(int x = 0; x < v.w; x++)
            {
                size_t i = (size_t)(y) * v.w + x;
                if(alpha[i] > 0) pi.Put(x,y,col[i],alpha[i]);
            }
            if(sparse)
            {
                for(int y = 0; y < v.h; y++) for(int x = 0; x < v.w; x++)
                {
                    size_t i = (size_t)(y) * v.w + x;
                    if(alpha[i] < 0.99f) continue;
                    for(int dy = -1; dy <= 1; dy++) for(int dx = -1; dx <= 1; dx++)
                    {
                        int xx = x + dx, yy = y + dy;
                        if(xx < 0 || yy < 0 || xx >= v.w || yy >= v.h) continue;
                        if(alpha[(size_t)(yy) * v.w + xx] < 0.99f) pi.Put(xx,yy,col[i]);
                    }
                }
            }
        }
        AttributeColors ac;
        if(p.under != nullptr)
        {
            DrawShapes(pi,0,0,v,p.under,0,nullptr,true);
        }
        if(p.shapes != nullptr)
        {
            ac = ColorsOf(p.shapes,p.attribute);
            DrawShapes(pi,0,0,v,p.shapes,p.color,ac.colors.empty()? nullptr : &ac,false,p.vertices);
        }
        //(drawn apart and copied: shapes stay inside the panel)
        for(int y = 0; y < v.h; y++) for(int x = 0; x < v.w; x++) img.Put(ox + x,oy + y,pi.px[(size_t)(y) * v.w + x]);
        img.Frame(ox - 1,oy - 1,ox + v.w + 1,oy + v.h + 1,Hex(0xb8b8b8));
        //legend
        if(font == nullptr) return;
        int ly = oy + v.h + 8;
        if(p.map != nullptr && st.kind == Style::Direction)
        {
            //(the drain directions: the colours of the compass directions)
            static const std::pair<int,const char *> dirs[9] = {{8,"N"},{9,"NE"},{6,"E"},{3,"SE"},{2,"S"},{1,"SW"},{4,"W"},{7,"NW"},{5,"pit"}};
            double lx = ox;
            for(const auto & d : dirs)
            {
                double need = 14 + font->Width(d.second,11) + 6;
                if(lx + need > ox + v.w) break;
                img.Rect((int)(lx),ly + 1,(int)(lx) + 10,ly + 11,st.Color(d.first));
                font->Draw(img,lx + 13,ly + 10,d.second,11,soft);
                lx += need;
            }
        }else if(p.map != nullptr && (st.kind == Style::Classes || st.kind == Style::Binary) && !p.class_names.empty())
        {
            //(names of the classes, on two lines when needed)
            std::vector<double> cl = st.kind == Style::Binary? std::vector<double>{0,1} : st.classes;
            double lx = ox;
            int line = 0;
            for(double c : cl)
            {
                auto it = p.class_names.find((int)(std::lround(c)));
                std::string s = it != p.class_names.end()? it->second : Num(c);
                double need = 14 + font->Width(s,11) + 8;
                if(lx + need > ox + v.w) { if(line == 1) break; line++; lx = ox; }
                int yy = ly + line * 14;
                img.Rect((int)(lx),yy + 1,(int)(lx) + 10,yy + 11,st.Color(c));
                font->Draw(img,lx + 13,yy + 10,s,11,soft);
                lx += need;
            }
        }else if(p.map != nullptr && !st.legend.empty())
        {
            font->Draw(img,ox,ly + 10,st.legend,12,soft);
        }else if(p.map != nullptr && st.kind == Style::Continuous)
        {
            std::string a = Num(st.lo), b = Num(st.hi);
            double wa = font->Width(a,12), wb = font->Width(b,12);
            int bx0 = ox + (int)(wa) + 8, bx1 = ox + v.w - (int)(wb) - 8;
            for(int x = bx0; x < bx1; x++)
            {
                double t = (x - bx0) / std::max(1.0,(double)(bx1 - bx0 - 1));
                double val = st.log? st.lo + std::expm1(t * std::log1p(st.hi - st.lo)) : st.lo + t * (st.hi - st.lo);
                img.Rect(x,ly,x + 1,ly + 10,st.Color(val));
            }
            font->Draw(img,ox,ly + 10,a,12,soft);
            font->Draw(img,ox + v.w - wb,ly + 10,b,12,soft);
        }else if(p.map != nullptr && (st.kind == Style::Classes || st.kind == Style::Binary))
        {
            std::vector<double> cl = st.kind == Style::Binary? std::vector<double>{0,1} : st.classes;
            double lx = ox;
            for(double c : cl)
            {
                std::string s = Num(c);
                if(c == std::floor(c)) s = std::to_string((long long)(c));
                double need = 16 + font->Width(s,12) + 10;
                if(lx + need > ox + v.w) break;
                img.Rect((int)(lx),ly,(int)(lx) + 11,ly + 11,st.Color(c));
                font->Draw(img,lx + 15,ly + 10,s,12,soft);
                lx += need;
            }
        }else if(p.shapes != nullptr)
        {
            int nf = 0;
            for(int li = 0; li < p.shapes->GetLayerCount(); li++) nf += p.shapes->GetLayer(li)->GetFeatureCount();
            std::string t = std::to_string(nf) + (nf == 1? " shape" : " shapes");
            if(!ac.colors.empty())
            {
                t += ", colour: " + ac.legend;
                if(ac.numeric) t += " " + Num(ac.lo) + " to " + Num(ac.hi);
                else if(ac.names.size() <= 6) { t += " ("; for(size_t i = 0; i < ac.names.size(); i++) t += (i? ", " : "") + ac.names[i]; t += ")"; }
            }
            while(t.size() > 4 && font->Width(t,12) > v.w) t = t.substr(0,t.size() - 4) + "...";
            font->Draw(img,ox,ly + 10,t,12,soft);
        }
    }
};

// --- charts --------------------------------------------------------------------------------------------------------------

// the colours of the series: the house style (blue, orange, navy, sky, steel), then the categories
inline RGB SeriesColor(size_t i, uint32_t own)
{
    if(own != 0) return Hex(own >> 8);
    static const unsigned int c[] = {0x2d729f,0xff6600,0x0e2a4e,0x2a97de,0x8aa3ba,0x6fa6d2,0xd94701,0x3f7baa};
    return Hex(c[i % (sizeof(c) / sizeof(c[0]))]);
}

// "nice" ticks of an axis: steps of 1, 2 or 5 times a power of ten; on a log axis the powers of ten (and 2 and 5 between
// them when there are few)
inline std::vector<double> AxisTicks(double lo, double hi, bool log, int want = 6)
{
    std::vector<double> t;
    if(!(hi > lo)) { t.push_back(lo); return t; }
    if(log)
    {
        int a = (int)(std::floor(std::log10(lo))), b = (int)(std::ceil(std::log10(hi)));
        bool fine = b - a <= 2;
        for(int k = a; k <= b; k++) for(double m : fine? std::vector<double>{1,2,5} : std::vector<double>{1})
        {
            double v = m * std::pow(10.0,k);
            if(v >= lo * 0.999 && v <= hi * 1.001) t.push_back(v);
        }
        return t;
    }
    double raw = (hi - lo) / std::max(1,want), p = std::pow(10.0,std::floor(std::log10(raw))), f = raw / p;
    double step = (f < 1.5? 1 : (f < 3.5? 2 : (f < 7.5? 5 : 10))) * p;
    for(double v = std::ceil(lo / step - 1e-9) * step; v <= hi + 1e-9 * step; v += step) t.push_back(std::fabs(v) < 1e-12 * step? 0.0 : v);
    return t;
}

inline std::string TickText(double v)
{
    char b[32];
    double a = std::fabs(v);
    if(a != 0 && (a >= 1e6 || a < 1e-3)) std::snprintf(b,32,"%.0e",v);
    else if(a >= 1000 || v == std::floor(v)) std::snprintf(b,32,"%.0f",v);
    else if(a >= 10) std::snprintf(b,32,"%.1f",v);
    else if(a >= 1) std::snprintf(b,32,"%.2g",v);
    else std::snprintf(b,32,"%.2g",v);
    std::string s = b;
    if(s.find('.') != std::string::npos && s.find('e') == std::string::npos) { while(s.back() == '0') s.pop_back(); if(s.back() == '.') s.pop_back(); }
    return s;
}

// draws a chart (as the Charts panel shows it) to a png: the title above, the legend under it, the plot with its axes,
// the labels of the axes and the note under the plot
inline bool RenderChart(const FHChart & ch, const Font & font, const std::string & file, int W = 760, int H = 400)
{
    const RGB navy = Hex(0x0e2a4e), text = Hex(0x222222), soft = Hex(0x666666), grid = Hex(0xe3e9ef), axis = Hex(0x9aa7b4);
    bool y2 = false;
    for(const FHChartSeries & s : ch.series) if(s.y2 && !s.y.empty()) y2 = true;
    //the ranges of the axes (from the data, the bands and the reference lines)
    double x0 = INFINITY, x1 = -INFINITY, a0 = INFINITY, a1 = -INFINITY, b0 = INFINITY, b1 = -INFINITY;
    bool anybar = ch.bars;
    for(const FHChartSeries & s : ch.series)
    {
        if(s.kind == FHChartKind::Bars) anybar = true;
        for(size_t i = 0; i < s.x.size() && i < s.y.size(); i++)
        {
            double x = s.x[i];
            if(!std::isfinite(x) || (ch.logx && x <= 0)) continue;
            x0 = std::min(x0,x); x1 = std::max(x1,x);
            for(double y : {s.y[i],i < s.lo.size()? s.lo[i] : NAN,i < s.hi.size()? s.hi[i] : NAN})
            {
                if(!std::isfinite(y) || (ch.logy && y <= 0)) continue;
                if(s.y2) { b0 = std::min(b0,y); b1 = std::max(b1,y); } else { a0 = std::min(a0,y); a1 = std::max(a1,y); }
            }
        }
    }
    for(const FHChartLine & l : ch.lines) if(std::isfinite(l.y)) { if(l.y2) { b0 = std::min(b0,l.y); b1 = std::max(b1,l.y); } else { a0 = std::min(a0,l.y); a1 = std::max(a1,l.y); } }
    if(!std::isfinite(x0) || !std::isfinite(a0)) return false;
    auto pad = [](double & lo, double & hi, bool log, bool zero) {
        if(log) { if(!(hi > lo)) { lo /= 2; hi *= 2; } lo /= 1.15; hi *= 1.15; return; }
        if(!(hi > lo)) { double d = std::fabs(lo) > 0? 0.5 * std::fabs(lo) : 1.0; lo -= d; hi += d; }
        double d = 0.06 * (hi - lo);
        if(zero && lo >= 0 && lo < 0.35 * hi) lo = 0; else lo -= d;
        hi += d;
    };
    //(bars stand on zero; a category axis gets half a bar of room at both ends)
    pad(a0,a1,ch.logy,true);
    if(y2) pad(b0,b1,ch.logy,true);
    if(anybar || !ch.ticks.empty())
    {
        double step = INFINITY;
        if(!ch.series.empty()) for(size_t i = 1; i < ch.series[0].x.size(); i++) step = std::min(step,std::fabs(ch.series[0].x[i] - ch.series[0].x[i - 1]));
        if(!std::isfinite(step) || step <= 0) step = x1 > x0? (x1 - x0) / 10 : 1;
        x0 -= 0.6 * step; x1 += 0.6 * step;
    }else if(!ch.logx && !(x1 > x0)) { x0 -= 1; x1 += 1; }
    //the layout
    std::vector<size_t> shown;
    for(size_t i = 0; i < ch.series.size(); i++) if(!ch.series[i].y.empty()) shown.push_back(i);
    bool legend = shown.size() > 1 || !ch.lines.empty();
    bool axis_labels = !ch.ylabel.empty() || (y2 && !ch.y2label.empty());
    int top = 14 + (ch.title.empty()? 0 : 26) + (legend? 22 : 0) + (axis_labels? 20 : 0);
    int left = 74, right = y2? 74 : 26, bottom = 52 + (ch.note.empty()? 0 : 22);
    int pw = W - left - right, ph = H - top - bottom;
    if(pw < 100 || ph < 80) return false;
    Image img;
    img.Init(W,H,Hex(0xffffff));
    auto X = [&](double x) { return left + (ch.logx? (std::log10(x) - std::log10(x0)) / (std::log10(x1) - std::log10(x0)) : (x - x0) / (x1 - x0)) * pw; };
    auto Ya = [&](double y, bool second) {
        double lo = second? b0 : a0, hi = second? b1 : a1;
        double t = ch.logy? (std::log10(y) - std::log10(lo)) / (std::log10(hi) - std::log10(lo)) : (y - lo) / (hi - lo);
        return top + (1.0 - t) * ph;
    };
    //title and legend
    if(!ch.title.empty()) font.Draw(img,left,14 + 17,ch.title,17,navy);
    if(legend)
    {
        double lx = left;
        int ly = top - 12 - (axis_labels? 20 : 0);
        for(size_t k = 0; k < shown.size(); k++)
        {
            const FHChartSeries & s = ch.series[shown[k]];
            RGB c = SeriesColor(k,s.color);
            std::string name = s.name + (s.y2 && y2? " (right)" : "");
            double need = 26 + font.Width(name,12) + 14;
            if(lx + need > W - right) break;
            if(s.kind == FHChartKind::Bars || ch.bars) img.Rect((int)(lx),ly - 9,(int)(lx) + 16,ly + 1,c);
            else if(s.kind == FHChartKind::Points) img.Disc(lx + 8,ly - 4,3.2,c);
            else img.Line(lx,ly - 4,lx + 18,ly - 4,c,2.6);
            font.Draw(img,lx + 23,ly,name,12,text);
            lx += need;
        }
        for(const FHChartLine & l : ch.lines)
        {
            if(l.label.empty()) continue;
            double need = 26 + font.Width(l.label,12) + 14;
            if(lx + need > W - right) break;
            for(int d = 0; d < 18; d += 6) img.Line(lx + d,ly - 4,lx + d + 3.5,ly - 4,Hex(0xff6600),1.8);
            font.Draw(img,lx + 23,ly,l.label,12,text);
            lx += need;
        }
    }
    //grid and ticks
    std::vector<double> ty = AxisTicks(a0,a1,ch.logy);
    for(double v : ty)
    {
        double y = Ya(v,false);
        if(y < top - 0.5 || y > top + ph + 0.5) continue;
        img.Line(left,y,left + pw,y,grid,1.0);
        std::string s = TickText(v);
        font.Draw(img,left - 8 - font.Width(s,12),y + 4,s,12,soft);
    }
    if(y2)
    {
        for(double v : AxisTicks(b0,b1,ch.logy))
        {
            double y = Ya(v,true);
            if(y < top - 0.5 || y > top + ph + 0.5) continue;
            img.Line(left + pw,y,left + pw + 5,y,axis,1.0);
            font.Draw(img,left + pw + 8,y + 4,TickText(v),12,soft);
        }
    }
    std::vector<std::pair<double,std::string>> tx;
    if(!ch.ticks.empty() && !ch.series.empty())
    {
        const std::vector<double> & xs = ch.series[0].x;
        size_t every = std::max<size_t>(1,(size_t)(std::ceil(ch.ticks.size() * 60.0 / pw)));
        for(size_t i = 0; i < xs.size() && i < ch.ticks.size(); i += every) tx.push_back({xs[i],ch.ticks[i]});
    }else for(double v : AxisTicks(x0,x1,ch.logx,7)) tx.push_back({v,TickText(v)});
    for(auto & t : tx)
    {
        double x = X(t.first);
        if(x < left - 0.5 || x > left + pw + 0.5) continue;
        img.Line(x,top,x,top + ph,grid,1.0);
        std::string s = t.second;
        while(s.size() > 3 && font.Width(s,12) > 90) s = s.substr(0,s.size() - 4) + "...";
        font.Draw(img,x - 0.5 * font.Width(s,12),top + ph + 17,s,12,soft);
    }
    //the series: bands, areas and bars first, then lines and points
    std::vector<size_t> bar_series;
    for(size_t k = 0; k < shown.size(); k++) if(ch.series[shown[k]].kind == FHChartKind::Bars || ch.bars) bar_series.push_back(k);
    double bar_step = INFINITY;
    for(size_t k : bar_series) { const std::vector<double> & xs = ch.series[shown[k]].x; for(size_t i = 1; i < xs.size(); i++) bar_step = std::min(bar_step,std::fabs(X(xs[i]) - X(xs[i - 1]))); }
    if(!std::isfinite(bar_step)) bar_step = pw / 10.0;
    double group = 0.8 * bar_step, bw = group / std::max<size_t>(1,bar_series.size());
    for(int pass = 0; pass < 2; pass++) for(size_t k = 0; k < shown.size(); k++)
    {
        const FHChartSeries & s = ch.series[shown[k]];
        RGB c = SeriesColor(k,s.color);
        bool second = s.y2 && y2;
        bool bars = s.kind == FHChartKind::Bars || ch.bars;
        auto ok = [&](size_t i) { return i < s.x.size() && i < s.y.size() && std::isfinite(s.x[i]) && std::isfinite(s.y[i]) && !(ch.logx && s.x[i] <= 0) && !(ch.logy && s.y[i] <= 0); };
        if(pass == 0)
        {
            //(the uncertainty band)
            if(!s.lo.empty() && s.lo.size() == s.y.size() && s.hi.size() == s.y.size())
            {
                for(size_t i = 1; i < s.x.size(); i++)
                {
                    if(!ok(i) || !ok(i - 1) || !std::isfinite(s.lo[i]) || !std::isfinite(s.hi[i]) || !std::isfinite(s.lo[i - 1]) || !std::isfinite(s.hi[i - 1])) continue;
                    double xa = X(s.x[i - 1]), xb = X(s.x[i]);
                    for(int px = (int)(std::floor(std::min(xa,xb))); px <= (int)(std::ceil(std::max(xa,xb))); px++)
                    {
                        double t = xb != xa? std::clamp((px + 0.5 - xa) / (xb - xa),0.0,1.0) : 0.0;
                        double lo = s.lo[i - 1] + t * (s.lo[i] - s.lo[i - 1]), hi = s.hi[i - 1] + t * (s.hi[i] - s.hi[i - 1]);
                        if(ch.logy && lo <= 0) continue;
                        img.Rect(px,(int)(Ya(hi,second)),px + 1,(int)(Ya(lo,second)),c,0.18f);
                    }
                }
            }
            if(s.kind == FHChartKind::Area)
            {
                double base = Ya(ch.logy? (second? b0 : a0) : std::max(second? b0 : a0,0.0),second);
                for(size_t i = 1; i < s.x.size(); i++)
                {
                    if(!ok(i) || !ok(i - 1)) continue;
                    double xa = X(s.x[i - 1]), xb = X(s.x[i]);
                    for(int px = (int)(std::floor(std::min(xa,xb))); px <= (int)(std::ceil(std::max(xa,xb))); px++)
                    {
                        double t = xb != xa? std::clamp((px + 0.5 - xa) / (xb - xa),0.0,1.0) : 0.0;
                        double y = Ya(s.y[i - 1] + t * (s.y[i] - s.y[i - 1]),second);
                        img.Rect(px,(int)(std::min(y,base)),px + 1,(int)(std::max(y,base)),c,0.28f);
                    }
                }
            }
            if(bars)
            {
                size_t slot = std::find(bar_series.begin(),bar_series.end(),k) - bar_series.begin();
                double base = Ya(ch.logy? (second? b0 : a0) : std::clamp(0.0,second? b0 : a0,second? b1 : a1),second);
                for(size_t i = 0; i < s.x.size(); i++)
                {
                    if(!ok(i)) continue;
                    double cx = X(s.x[i]) - 0.5 * group + (slot + 0.5) * bw, y = Ya(s.y[i],second);
                    img.Rect((int)(std::lround(cx - 0.5 * bw + 1)),(int)(std::lround(std::min(y,base))),(int)(std::lround(cx + 0.5 * bw - 1)),(int)(std::lround(std::max(y,base))),c,0.9f);
                }
            }
            continue;
        }
        if(bars) continue;
        if(s.kind == FHChartKind::Points)
        {
            size_t n = s.x.size();
            double r = n > 2000? 1.6 : (n > 300? 2.2 : 3.2);
            float a = n > 2000? 0.35f : (n > 300? 0.6f : 0.95f);
            for(size_t i = 0; i < n; i++) if(ok(i)) img.Disc(X(s.x[i]),Ya(s.y[i],second),r,c,a);
            continue;
        }
        for(size_t i = 1; i < s.x.size(); i++) if(ok(i) && ok(i - 1)) img.Line(X(s.x[i - 1]),Ya(s.y[i - 1],second),X(s.x[i]),Ya(s.y[i],second),c,2.4);
        if(s.x.size() <= 30) for(size_t i = 0; i < s.x.size(); i++) if(ok(i)) img.Disc(X(s.x[i]),Ya(s.y[i],second),2.6,c);
    }
    //reference lines (dashed, orange) with their labels
    for(const FHChartLine & l : ch.lines)
    {
        if(!std::isfinite(l.y) || (ch.logy && l.y <= 0)) continue;
        double y = Ya(l.y,l.y2 && y2);
        for(double x = left; x < left + pw; x += 10) img.Line(x,y,std::min(x + 6,(double)(left + pw)),y,Hex(0xff6600),1.8);
    }
    //the frame of the plot, the labels of the axes and the note
    img.Line(left,top + ph,left + pw,top + ph,axis,1.2);
    img.Line(left,top,left,top + ph,axis,1.2);
    if(y2) img.Line(left + pw,top,left + pw,top + ph,axis,1.2);
    if(!ch.xlabel.empty()) font.Draw(img,left + 0.5 * pw - 0.5 * font.Width(ch.xlabel,13),top + ph + 38,ch.xlabel,13,text);
    std::string yl = ch.ylabel, y2l = ch.y2label;
    if(!yl.empty()) font.Draw(img,8,top - 6,yl,12,text);
    if(y2 && !y2l.empty()) font.Draw(img,W - 8 - font.Width(y2l,12),top - 6,y2l,12,text);
    if(!ch.note.empty())
    {
        std::string n = ch.note;
        while(n.size() > 4 && font.Width(n,12) > W - 2 * left) n = n.substr(0,n.size() - 4) + "...";
        font.Draw(img,left,H - 10,n,12,soft);
    }
    img.Frame(0,0,W,H,Hex(0xdde3ea));
    return img.SavePng(file);
}

} // namespace fhdocimg

#endif // DOCIMAGE_H
