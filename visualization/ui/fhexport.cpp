#include "../../common/defines.h"

#if FF_HAS_VISUAL

/*
 * Export of the map
 *  - as on the screen: the map (with the legend, without the panels) or the whole window, as an image or a PDF
 *  - as a figure: a raster layer drawn again for print, in its own coordinates, in the map view, or in a projection of
 *    the whole world (plate carrée, Mollweide, Robinson, Eckert IV), with a frame, grid lines with their values, a
 *    color bar, a title, a caption, a north arrow and a scale bar, and vector layers on top
 * Images (PNG, JPG, BMP, TGA) with stb_image_write, PDF with PDFGen and SVG (the raster as an image, the rest as lines,
 * areas and text, sharp at any size). The figure is a list of parts that is drawn either with Dear ImGui into a
 * framebuffer (images), into the PDF or into the SVG. Vector layers are drawn in their style on the map: fills and
 * fill patterns, polygons with holes, dashed lines and outlines, and points as dots or SVG icons
 * (layers/geo/fhvectorfigure.h, fhsvgicons.h).
 */

#include "fhshell.h"
#include "fhui.h"
#include "fhgradients.h"
#include "../layers/geo/mapvectorlayer.h"
#include "../layers/geo/maprasterlayer.h"
#include "../../geospatial/shape/shapefile.h"
#include <cmath>
#include <algorithm>
#include <sstream>
#include <filesystem>
#include <atomic>
#include "imgui.h"
#include "imgui_internal.h"
#include "misc/cpp/imgui_stdlib.h"
#include "backends/imgui_impl_opengl3.h"
#include "../../external/glad/include/glad/glad.h"
#include <GLFW/glfw3.h>
#include "../windowmanager.h"
#include "../uicommands.h"
#include "../uiscripthost.h"
#include "../fhunicode.h"
#include "../layers/geo/fhvectorstyle.h"
#include "../layers/geo/fhvectorfigure.h"
#include "fhanimexport.h"
#include "../../io/iogdal.h"
#include <nlohmann/json.hpp>
#include <fstream>
#include "../../util/media/fhgif.h"
#include "../../util/media/fhffmpeg.h"
#include "../../util/platform/generalsettingsmanager.h"
#include "../../geospatial/geocoordtransform.h"
#include "../../geospatial/shape/polygon.h"
#include "../../geospatial/shape/multipolygon.h"
#include "../../geospatial/shape/multiline.h"
#include "../layers/geo/fhvectorfigure.h"
#include "../layers/geo/fhvectorstyle.h"
#include "../layers/geo/fhsvgicons.h"
#include "../fhunicode.h"
#include <map>
#include <fstream>
#include "../../util/platform/openexternal.h"
#include "../../external/nanovg/stb_image_write.h"
// (part of stb_image_write, not in its declarations)
extern "C" unsigned char * stbi_write_png_to_mem(const unsigned char * pixels, int stride_bytes, int x, int y, int n, int * out_len);
#include "../../util/textnumber.h"
extern "C" {
#include "../../external/pdfgen/pdfgen.h"
}

// --- projections of the whole world (longitude and latitude in degrees to x and y, and back) -------------------------

enum class FHFigProj { Data = 0, View, PlateCarree, Mollweide, Robinson, EckertIV };

static const double FHD2R = M_PI/180.0;

// Robinson: the table of the projection (every 5 degrees of latitude)
static const double FHRobX[19] = {1.0000,0.9986,0.9954,0.9900,0.9822,0.9730,0.9600,0.9427,0.9216,0.8962,0.8679,0.8350,0.7986,0.7597,0.7186,0.6732,0.6213,0.5722,0.5322};
static const double FHRobY[19] = {0.0000,0.0620,0.1240,0.1860,0.2480,0.3100,0.3720,0.4340,0.4958,0.5571,0.6176,0.6769,0.7346,0.7903,0.8435,0.8936,0.9394,0.9761,1.0000};

static bool FHProjForward(FHFigProj p, double lon, double lat, double & x, double & y)
{
    double l = lon * FHD2R, f = std::max(-89.9999,std::min(89.9999,lat)) * FHD2R;
    switch(p)
    {
        case FHFigProj::PlateCarree:
            x = l;
            y = f;
            return true;
        case FHFigProj::Mollweide:
        {
            double t = f;
            for(int i = 0; i < 30; i++)
            {
                double d = (2.0 * t + std::sin(2.0 * t) - M_PI * std::sin(f))/(2.0 + 2.0 * std::cos(2.0 * t));
                t -= d;
                if(std::fabs(d) < 1e-10) break;
            }
            x = 2.0 * std::sqrt(2.0)/M_PI * l * std::cos(t);
            y = std::sqrt(2.0) * std::sin(t);
            return true;
        }
        case FHFigProj::EckertIV:
        {
            double t = f/2.0;
            for(int i = 0; i < 30; i++)
            {
                double d = (t + std::sin(t) * std::cos(t) + 2.0 * std::sin(t) - (2.0 + M_PI/2.0) * std::sin(f))/(2.0 * std::cos(t) * (1.0 + std::cos(t)));
                t -= d;
                if(std::fabs(d) < 1e-10) break;
            }
            x = 2.0/std::sqrt(M_PI * (4.0 + M_PI)) * l * (1.0 + std::cos(t));
            y = 2.0 * std::sqrt(M_PI/(4.0 + M_PI)) * std::sin(t);
            return true;
        }
        case FHFigProj::Robinson:
        {
            double a = std::fabs(lat)/5.0;
            int i = std::min(17,(int)(a));
            double tt = a - i;
            double X = FHRobX[i] + (FHRobX[i + 1] - FHRobX[i]) * tt;
            double Y = FHRobY[i] + (FHRobY[i + 1] - FHRobY[i]) * tt;
            x = 0.8487 * X * l;
            y = 1.3523 * Y * (lat < 0.0? -1.0 : 1.0);
            return true;
        }
        default:
            x = lon;
            y = lat;
            return true;
    }
}

static bool FHProjInverse(FHFigProj p, double x, double y, double & lon, double & lat)
{
    switch(p)
    {
        case FHFigProj::PlateCarree:
            lon = x/FHD2R;
            lat = y/FHD2R;
            return std::fabs(lon) <= 180.0 && std::fabs(lat) <= 90.0;
        case FHFigProj::Mollweide:
        {
            double s = y/std::sqrt(2.0);
            if(std::fabs(s) > 1.0) return false;
            double t = std::asin(s);
            double c = std::cos(t);
            if(c < 1e-12) return false;
            double l = M_PI * x/(2.0 * std::sqrt(2.0) * c);
            if(std::fabs(l) > M_PI) return false;
            lat = std::asin((2.0 * t + std::sin(2.0 * t))/M_PI)/FHD2R;
            lon = l/FHD2R;
            return true;
        }
        case FHFigProj::EckertIV:
        {
            double s = y/(2.0 * std::sqrt(M_PI/(4.0 + M_PI)));
            if(std::fabs(s) > 1.0) return false;
            double t = std::asin(s);
            double l = x * std::sqrt(M_PI * (4.0 + M_PI))/(2.0 * (1.0 + std::cos(t)));
            if(std::fabs(l) > M_PI) return false;
            lat = std::asin((t + std::sin(t) * std::cos(t) + 2.0 * std::sin(t))/(2.0 + M_PI/2.0))/FHD2R;
            lon = l/FHD2R;
            return true;
        }
        case FHFigProj::Robinson:
        {
            double Y = std::fabs(y)/1.3523;
            if(Y > 1.0) return false;
            int i = 0;
            while(i < 17 && FHRobY[i + 1] < Y) i++;
            double tt = (Y - FHRobY[i])/std::max(1e-12,FHRobY[i + 1] - FHRobY[i]);
            double a = (i + tt) * 5.0;
            double X = FHRobX[i] + (FHRobX[i + 1] - FHRobX[i]) * tt;
            double l = x/(0.8487 * X);
            if(std::fabs(l) > M_PI) return false;
            lat = a * (y < 0.0? -1.0 : 1.0);
            lon = l/FHD2R;
            return true;
        }
        default:
            lon = x;
            lat = y;
            return true;
    }
}

// the extent of a projection of the world in its own units
static void FHProjExtent(FHFigProj p, double & xmax, double & ymax)
{
    double x,y;
    FHProjForward(p,180.0,0.0,x,y);
    xmax = x;
    FHProjForward(p,0.0,90.0,x,y);
    ymax = y;
}

// --- the parts of a figure ----------------------------------------------------------------------------------------------

struct FHFigPart
{
    enum Kind { Line, Poly, Rect, Fill, Text, Image, Area, Dot, Icon, ClipOn, ClipOff } kind = Line;
    std::vector<ImVec2> pts;
    ImVec2 a, b;
    uint32_t color = 0xff000000;     // ABGR (as Dear ImGui)
    float width = 1.0f;
    bool closed = false;
    std::string text;
    float size = 12.0f;
    int align = 0;                    // 0 left, 1 center, 2 right
    bool bold = false;
    std::vector<std::vector<ImVec2>> rings;   // Area: polygons with holes (even-odd)
    std::vector<float> dash;                  // Line, Poly: pixels on and off (empty: solid)
    uint32_t color2 = 0;                      // Dot: the color of its edge (width: its width; size: the radius)
    std::string icon;                         // Icon: a built-in name, an .svg file or SVG text (text: its color; size: pixels)
};

struct FHFigure
{
    int w = 1600, h = 1000;
    std::vector<FHFigPart> parts;
    std::vector<uint8_t> image;       // rgba of the map frame
    int iw = 0, ih = 0;
    ImVec2 ia, ib;                    // where the image goes
    std::string error;

    void Line(ImVec2 p, ImVec2 q, uint32_t c, float wdt) { FHFigPart f; f.kind = FHFigPart::Line; f.pts = {p,q}; f.color = c; f.width = wdt; parts.push_back(f); }
    void Poly(const std::vector<ImVec2> & p, uint32_t c, float wdt, bool closed = false) { if(p.size() < 2) return; FHFigPart f; f.kind = FHFigPart::Poly; f.pts = p; f.color = c; f.width = wdt; f.closed = closed; parts.push_back(f); }
    void Rect(ImVec2 a, ImVec2 b, uint32_t c, float wdt) { FHFigPart f; f.kind = FHFigPart::Rect; f.a = a; f.b = b; f.color = c; f.width = wdt; parts.push_back(f); }
    void Fill(ImVec2 a, ImVec2 b, uint32_t c) { FHFigPart f; f.kind = FHFigPart::Fill; f.a = a; f.b = b; f.color = c; parts.push_back(f); }
    void Text(ImVec2 p, const std::string & t, float sz, uint32_t c, int align = 0, bool bold = false) { FHFigPart f; f.kind = FHFigPart::Text; f.a = p; f.text = t; f.size = sz; f.color = c; f.align = align; f.bold = bold; parts.push_back(f); }
};

struct FHFigureOptions
{
    std::string layer;
    std::vector<std::string> vectors;
    FHFigProj proj = FHFigProj::Data;
    std::string title, subtitle, caption, legend_label;
    int width = 2000, height = 0;    // height 0: from the shape of the map
    bool grid = true, colorbar = true, north = true, scalebar = true, frame = true;
    double range_min = 0.0, range_max = 0.0;   // 0, 0: of the layer
    float font = 1.0f;               // size of the texts
};

static std::string FHFigNumber(double v)
{
    char b[48];
    double a = std::fabs(v);
    if(a != 0.0 && (a >= 1e6 || a < 1e-3)) std::snprintf(b,sizeof(b),"%.2e",v);
    else if(a >= 100.0) std::snprintf(b,sizeof(b),"%.0f",v);
    else if(a >= 10.0) std::snprintf(b,sizeof(b),"%.1f",v);
    else std::snprintf(b,sizeof(b),"%.3g",v);
    return b;
}

static double FHNiceStep(double span, int n)
{
    double raw = span/std::max(1,n);
    double p = std::pow(10.0,std::floor(std::log10(std::max(1e-300,raw))));
    for(double m : {1.0,2.0,2.5,5.0,10.0})
    {
        if(p * m >= raw) return p * m;
    }
    return p * 10.0;
}

static uint32_t FHABGR(float r, float g, float b, float a = 1.0f)
{
    auto c = [](float v){ return (uint32_t)(std::max(0.0f,std::min(1.0f,v)) * 255.0f + 0.5f); };
    return (c(a) << 24) | (c(b) << 16) | (c(g) << 8) | c(r);
}

// the figure of a raster layer (and vector layers on it)
bool FHShell::BuildFigure(const FHFigureOptions & o, FHFigure & fig)
{
    std::shared_ptr<UILayer> l;
    for(const std::shared_ptr<UILayer> & x : m_Window->Layers())
    {
        if(x && x->GetName() == o.layer) l = x;
    }
    MapRasterLayer * ras = l? dynamic_cast<MapRasterLayer *>(l.get()) : nullptr;
    if(ras == nullptr || !ras->m_RasterDataProvider)
    {
        fig.error = "Choose a raster layer";
        return false;
    }
    RasterDataProvider * rp = ras->m_RasterDataProvider.get();
    std::unique_ptr<GeoMapf> owned;
    GeoMapf * m = rp->IsMemoryMap()? rp->GetMemoryMap(0) : nullptr;
    if(m == nullptr && !rp->GetFiles().empty())
    {
        //read once from the file (large files: a warning, it can take a while)
        try
        {
            owned.reset(readRaster(rp->GetFiles()[0]));
        }catch(...)
        {
        }
        m = owned.get();
    }
    if(m == nullptr)
    {
        fig.error = "The values of the layer could not be read";
        return false;
    }
    MapLayerStyle * st = ras->GetStyleRP();
    ColorGradient grad = st->m_ColorGradientb1;
    double vmin = o.range_min, vmax = o.range_max;
    if(!(vmax > vmin))
    {
        vmin = st->m_Intervalb1.m_min;
        vmax = st->m_Intervalb1.m_max;
    }
    if(!(vmax > vmin))
    {
        //the range of the values (2 to 98 percent of a sample)
        std::vector<float> sv;
        int step = std::max(1,(int)(std::sqrt((double)(m->nrRows()) * m->nrCols()/250000.0)));
        for(int r = 0; r < m->nrRows(); r += step)
            for(int c = 0; c < m->nrCols(); c += step)
                if(!pcr::isMV(m->data[r][c]) && std::isfinite(m->data[r][c])) sv.push_back(m->data[r][c]);
        if(sv.empty())
        {
            fig.error = "The layer has no values";
            return false;
        }
        std::sort(sv.begin(),sv.end());
        vmin = sv[(size_t)(0.02 * (sv.size() - 1))];
        vmax = sv[(size_t)(0.98 * (sv.size() - 1))];
        if(!(vmax > vmin)) { vmin = sv.front(); vmax = sv.back() > sv.front()? sv.back() : sv.front() + 1.0; }
    }
    GeoProjection lp = ras->GetProjection();
    bool geographic = !lp.IsProjected();
    float fs = std::max(0.5f,o.font) * (float)(o.width)/2000.0f;
    float t_title = 34.0f * fs, t_sub = 22.0f * fs, t_lab = 18.0f * fs, t_small = 15.0f * fs;

    //the frame of the map in the coordinates of the figure, and the coordinates of the map in it
    double X0 = 0, X1 = 1, Y0 = 0, Y1 = 1;      // extent in the coordinates of the drawing (data, web mercator, projection)
    FHFigProj proj = o.proj;
    BoundingBox de(m->west(),m->west() + m->cellSizeX() * m->nrCols(),m->north(),m->north() + m->cellSizeY() * m->nrRows());
    if(proj == FHFigProj::Data)
    {
        X0 = de.GetMinX(); X1 = de.GetMaxX(); Y0 = de.GetMinY(); Y1 = de.GetMaxY();
    }else if(proj == FHFigProj::View)
    {
        BoundingBox v = m_Window->GetMapWidget()->ViewExtent();
        X0 = v.GetMinX(); X1 = v.GetMaxX(); Y0 = v.GetMinY(); Y1 = v.GetMaxY();
    }else
    {
        double xm,ym;
        FHProjExtent(proj,xm,ym);
        X0 = -xm; X1 = xm; Y0 = -ym; Y1 = ym;
    }
    double aspect = (Y1 - Y0)/std::max(1e-12,X1 - X0);
    if(geographic && proj == FHFigProj::Data)
    {
        //degrees: shorter in x away from the equator
        aspect *= 1.0/std::max(0.1,std::cos(0.5 * (Y0 + Y1) * FHD2R));
    }
    float left = 90.0f * fs, right = (o.colorbar? 190.0f : 50.0f) * fs, top = (o.title.empty()? 40.0f : (o.subtitle.empty()? 90.0f : 125.0f)) * fs, bottom = (o.caption.empty()? 70.0f : 105.0f) * fs;
    float mw = (float)(o.width) - left - right;
    float mh = o.height > 0? (float)(o.height) - top - bottom : (float)(mw * aspect);
    if(o.height > 0)
    {
        //the map fits in the given size
        if(mh/mw > aspect) mh = (float)(mw * aspect);
        else mw = (float)(mh/aspect);
    }
    mh = std::max(50.0f,std::min(mh,8000.0f));
    fig.w = o.width;
    fig.h = o.height > 0? o.height : (int)(top + mh + bottom);
    ImVec2 fa(left,top), fb(left + mw,top + mh);
    auto to_fig = [&](double x, double y){ return ImVec2((float)(fa.x + (x - X0)/(X1 - X0) * mw),(float)(fa.y + (Y1 - y)/(Y1 - Y0) * mh)); };

    //the raster: for every pixel of the frame the value at its place
    int iw = std::max(16,(int)(mw)), ih = std::max(16,(int)(mh));
    if((double)(iw) * ih > 40.0e6)
    {
        double f = std::sqrt(40.0e6/((double)(iw) * ih));
        iw = (int)(iw * f); ih = (int)(ih * f);
    }
    fig.iw = iw;
    fig.ih = ih;
    fig.image.assign((size_t)(iw) * ih * 4,0);
    fig.ia = fa;
    fig.ib = fb;
    std::shared_ptr<GeoCoordTransformer> tr;
    if(proj == FHFigProj::View)
    {
        tr = GeoCoordTransformer::GetCoordTransformerSP(GeoProjection::GetFromEPSG(3857),lp);
    }else if(proj != FHFigProj::Data && !(geographic && lp.GetEPSG() == 4326))
    {
        tr = GeoCoordTransformer::GetCoordTransformerSP(GeoProjection::GetFromEPSG(4326),lp);
    }
    //the colors of the gradient in a table
    std::vector<ColorF> lut(256);
    for(int i = 0; i < 256; i++) lut[i] = grad.ColorAt(i/255.0f);
    std::vector<double> xs(iw), ys(iw);
    std::vector<char> ok(iw);
    for(int r = 0; r < ih; r++)
    {
        double y = Y1 - (r + 0.5)/ih * (Y1 - Y0);
        for(int c = 0; c < iw; c++)
        {
            double x = X0 + (c + 0.5)/iw * (X1 - X0);
            ok[c] = 1;
            if(proj == FHFigProj::Data || proj == FHFigProj::View)
            {
                xs[c] = x; ys[c] = y;
            }else
            {
                double lon,lat;
                ok[c] = FHProjInverse(proj,x,y,lon,lat)? 1 : 0;
                xs[c] = lon; ys[c] = lat;
            }
        }
        if(tr != nullptr)
        {
            tr->Transform(iw,xs.data(),ys.data());
        }
        uint8_t * row = &fig.image[(size_t)(r) * iw * 4];
        for(int c = 0; c < iw; c++)
        {
            if(!ok[c]) continue;
            int cc = (int)(std::floor((xs[c] - m->west())/m->cellSizeX()));
            int rr = (int)(std::floor((ys[c] - m->north())/m->cellSizeY()));
            if(rr < 0 || cc < 0 || rr >= m->nrRows() || cc >= m->nrCols()) continue;
            float v = m->data[rr][cc];
            if(pcr::isMV(v) || !std::isfinite(v)) continue;
            float t = (float)((v - vmin)/(vmax - vmin));
            const ColorF & col = lut[std::max(0,std::min(255,(int)(t * 255.0f + 0.5f)))];
            row[c * 4 + 0] = (uint8_t)(std::max(0.0f,std::min(1.0f,col.r)) * 255.0f);
            row[c * 4 + 1] = (uint8_t)(std::max(0.0f,std::min(1.0f,col.g)) * 255.0f);
            row[c * 4 + 2] = (uint8_t)(std::max(0.0f,std::min(1.0f,col.b)) * 255.0f);
            row[c * 4 + 3] = (uint8_t)(std::max(0.0f,std::min(1.0f,col.a * (float)(1.0 - st->m_transparency))) * 255.0f);
        }
    }
    uint32_t black = FHABGR(0.1f,0.1f,0.12f), grey = FHABGR(0.45f,0.47f,0.5f), gridc = FHABGR(0.35f,0.37f,0.4f,0.55f);

    //vector layers in the style of the map: fills with their patterns, then outlines and lines with their dashes,
    //then points as dots or icons (colors from an attribute as on the map), inside the frame of the map; sizes in
    //pixels of the map times ps
    float ps = 0.75f * fs;
    {
        FHFigPart c;
        c.kind = FHFigPart::ClipOn;
        c.a = fa;
        c.b = fb;
        fig.parts.push_back(c);
    }
    size_t budget = 4000000;
    for(const std::string & vn : o.vectors)
    {
        std::shared_ptr<UILayer> vl;
        for(const std::shared_ptr<UILayer> & x : m_Window->Layers()) if(x && x->GetName() == vn) vl = x;
        MapVectorLayer * v = vl? dynamic_cast<MapVectorLayer *>(vl.get()) : nullptr;
        ShapeFile * sf = v != nullptr && v->m_VectorDataProvider? v->m_VectorDataProvider->GetShapeFile(0) : nullptr;
        if(sf == nullptr) continue;
        MapLayerStyle & st = *(v->GetStyleRP());
        float alpha = (float)(1.0 - st.m_transparency);
        GeoProjection vp = v->GetProjection();
        std::shared_ptr<GeoCoordTransformer> vt;
        if(proj == FHFigProj::Data) vt = GeoCoordTransformer::GetCoordTransformerSP(vp,lp);
        else if(proj == FHFigProj::View) vt = GeoCoordTransformer::GetCoordTransformerSP(vp,GeoProjection::GetFromEPSG(3857));
        else vt = GeoCoordTransformer::GetCoordTransformerSP(vp,GeoProjection::GetFromEPSG(4326));

        // a large layer: the features in the frame of the figure, read from its file
        std::unique_ptr<ShapeFile> region;
        if(fhvec::LargeVector * lv = FHLargeOf(v))
        {
            std::shared_ptr<fhvec::Source> src = lv->GetSource();
            std::shared_ptr<GeoCoordTransformer> back;
            if(proj == FHFigProj::Data) back = GeoCoordTransformer::GetCoordTransformerSP(lp,vp);
            else if(proj == FHFigProj::View) back = GeoCoordTransformer::GetCoordTransformerSP(GeoProjection::GetFromEPSG(3857),vp);
            else back = GeoCoordTransformer::GetCoordTransformerSP(GeoProjection::GetFromEPSG(4326),vp);
            fhvec::Box fb;
            for(int i = 0; i <= 8; i++)
            {
                for(int j = 0; j <= 8; j++)
                {
                    double x = X0 + (X1 - X0) * i / 8.0, y = Y0 + (Y1 - Y0) * j / 8.0;
                    if(proj != FHFigProj::Data && proj != FHFigProj::View)
                    {
                        double lon, lat;
                        if(!FHProjInverse(proj,x,y,lon,lat)) continue;
                        x = lon;
                        y = lat;
                    }
                    if(back) back->Transform(1,&x,&y);
                    if(std::isfinite(x) && std::isfinite(y)) fb.Add(x,y);
                }
            }
            bool complete = false;
            if(src && fb.Valid()) region = src->ReadRegion(fb,400000,complete);
            if(!region || !complete)
            {
                Message("Figure",vn + ": more than 400000 features in the frame for a vector figure; zoom in, or export an image",2);
                continue;
            }
            sf = region.get();
        }

        //colors from an attribute of the first layer (as MapVectorLayer draws them)
        std::vector<float> values;
        double avmin = st.m_FillStyle.m_Range.GetMin(), avmax = st.m_FillStyle.m_Range.GetMax();
        const std::string & attr = st.m_FillStyle.m_AttributeName;
        if(!attr.empty() && sf->GetLayerCount() > 0)
        {
            ShapeLayer * sl = sf->GetLayer(0);
            int ai = -1;
            for(int k = 0; k < sl->GetNumberOfAttributes(); k++) if(sl->GetAttributeName(k) == attr) ai = k;
            if(ai >= 0)
            {
                double mn = 1e300, mx = -1e300;
                for(int k = 0; k < sl->GetFeatureCount(); k++)
                {
                    float f = std::numeric_limits<float>::quiet_NaN();
                    TryParseNumber(sl->GetAttributeValue(ai,k), f);
                    values.push_back(f);
                    if(std::isfinite(f)) { mn = std::min(mn,(double)(f)); mx = std::max(mx,(double)(f)); }
                }
                if(!(avmax > avmin) && mx >= mn) { avmin = mn; avmax = mx > mn? mx : mn + 1.0; }
            }
        }
        ColorGradient vgrad = st.m_FillStyle.m_ColorGradient1;
        auto abgr = [&](const ColorF & c, float a_min = 0.0f){ return FHABGR(c.r,c.g,c.b,std::max(a_min,c.a) * alpha); };

        //the geometry of the features in the coordinates of the figure
        struct FeatureParts
        {
            std::vector<std::vector<ImVec2>> rings, lines;
            std::vector<ImVec2> points;
            bool valued = false;
            ColorF color;
        };
        std::vector<FeatureParts> feats;
        auto to_pts = [&](std::vector<double> & px, std::vector<double> & py)
        {
            if(vt != nullptr && !px.empty()) vt->Transform((int)(px.size()),px.data(),py.data());
            std::vector<ImVec2> pts;
            pts.reserve(px.size());
            for(size_t k = 0; k < px.size(); k++)
            {
                double x = px[k], y = py[k];
                if(proj != FHFigProj::Data && proj != FHFigProj::View && !FHProjForward(proj,x,y,x,y)) continue;
                if(!std::isfinite(x) || !std::isfinite(y)) continue;
                pts.push_back(to_fig(x,y));
            }
            budget -= std::min(budget,px.size());
            return pts;
        };
        auto ring_of = [&](Ring * r)
        {
            std::vector<double> px, py;
            for(int k = 0; r != nullptr && k < r->GetVertexCount(); k++) { LSMVector2 q = r->GetVertex(k); px.push_back(q.x); py.push_back(q.y); }
            return to_pts(px,py);
        };
        auto vertices_of = [&](LSMShape * s)
        {
            std::vector<double> px, py;
            for(int k = 0; k < s->GetVertexCount(); k++) { LSMVector2 q = s->GetVertex(k); px.push_back(q.x); py.push_back(q.y); }
            return to_pts(px,py);
        };
        auto polygon_rings = [&](LSMPolygon * p, FeatureParts & fp)
        {
            for(int k = 0; p != nullptr && k < p->GetRingCount(); k++)
            {
                std::vector<ImVec2> r = ring_of(p->GetRing(k));
                if(r.size() >= 3) fp.rings.push_back(std::move(r));
            }
        };
        for(int li = 0; li < sf->GetLayerCount() && budget > 0; li++)
        {
            ShapeLayer * sl = sf->GetLayer(li);
            for(int fi = 0; fi < sl->GetFeatureCount() && budget > 0; fi++)
            {
                Feature * f = sl->GetFeature(fi);
                FeatureParts fp;
                if(li == 0 && fi < (int)(values.size()) && std::isfinite(values[(size_t)(fi)]))
                {
                    float t = (float)((values[(size_t)(fi)] - avmin) / std::max(1e-12,avmax - avmin));
                    fp.color = vgrad.ColorAt(std::max(0.0f,std::min(1.0f,t)));
                    fp.valued = true;
                }
                for(int si = 0; si < f->GetShapeCount(); si++)
                {
                    LSMShape * sh = f->GetShape(si);
                    if(sh == nullptr || sh->GetVertexCount() < 1) continue;
                    switch(sh->GetType())
                    {
                        case FH_SHAPE_POLYGON: polygon_rings(static_cast<LSMPolygon *>(sh),fp); break;
                        case FH_SHAPE_MULTIPOLYGON:
                        {
                            LSMMultiPolygon * mp = static_cast<LSMMultiPolygon *>(sh);
                            for(int k = 0; k < mp->GetPolygonCount(); k++) polygon_rings(mp->GetPolygon(k),fp);
                            break;
                        }
                        case FH_SHAPE_LINE: { std::vector<ImVec2> l = vertices_of(sh); if(l.size() >= 2) fp.lines.push_back(std::move(l)); break; }
                        case FH_SHAPE_MULTILINE:
                        {
                            LSMMultiLine * ml = static_cast<LSMMultiLine *>(sh);
                            for(int k = 0; k < ml->GetLineCount(); k++)
                            {
                                if(ml->GetLine(k) == nullptr) continue;
                                std::vector<ImVec2> l = vertices_of(ml->GetLine(k));
                                if(l.size() >= 2) fp.lines.push_back(std::move(l));
                            }
                            break;
                        }
                        case FH_SHAPE_POINT:
                        case FH_SHAPE_MULTIPOINT: { std::vector<ImVec2> p = vertices_of(sh); fp.points.insert(fp.points.end(),p.begin(),p.end()); break; }
                        case FH_SHAPE_TRIANGLE: { std::vector<ImVec2> r = vertices_of(sh); if(r.size() >= 3) fp.rings.push_back(std::move(r)); break; }
                        default: { std::vector<ImVec2> l = vertices_of(sh); if(l.size() >= 2) fp.lines.push_back(std::move(l)); break; }
                    }
                }
                feats.push_back(std::move(fp));
            }
        }

        //fills: a color, or a pattern over its background
        int pk = st.m_FillStyle.m_PatternKind;
        if(pk == 0 && st.m_FillStyle.m_IsLines) pk = 1;
        if(pk != 4)
        {
            for(const FeatureParts & fp : feats)
            {
                if(fp.rings.empty()) continue;
                ColorF fc = fp.valued? fp.color : st.m_FillStyle.m_Color1;
                FHFigPart area;
                area.kind = FHFigPart::Area;
                area.rings = fp.rings;
                if(pk == 0)
                {
                    area.color = abgr(fc);
                    fig.parts.push_back(area);
                    continue;
                }
                const ColorF & bg = st.m_FillStyle.m_Color2;
                if(bg.a > 0.0f)
                {
                    area.color = abgr(bg);
                    fig.parts.push_back(area);
                }
                std::vector<fhvfig::Ring> rings;
                for(const std::vector<ImVec2> & r : fp.rings)
                {
                    fhvfig::Ring q;
                    for(const ImVec2 & p : r) q.push_back(fhvfig::Pt{p.x,p.y});
                    rings.push_back(std::move(q));
                }
                fhvfig::Pattern pat = fhvfig::PatternOf(rings,pk,std::max(2.0f,(float)(st.m_FillStyle.m_LineSpacing)) * ps,(float)(st.m_FillStyle.m_LineAngle));
                float lw = std::max(0.3f,(float)(st.m_FillStyle.m_LineSize)) * ps;
                for(const auto & l : pat.lines) fig.Line(ImVec2(l.first.x,l.first.y),ImVec2(l.second.x,l.second.y),abgr(fc),lw);
                for(const fhvfig::Pt & d : pat.dots)
                {
                    FHFigPart p;
                    p.kind = FHFigPart::Dot;
                    p.a = ImVec2(d.x,d.y);
                    p.size = 0.5f * lw;
                    p.color = abgr(fc);
                    fig.parts.push_back(p);
                }
            }
        }
        //outlines of polygons, then lines (with their dashes)
        auto stroke = [&](const std::vector<std::vector<ImVec2>> & ls, bool closed, const VectorLineStyle & ls_style, const FeatureParts & fp)
        {
            if(ls_style.m_Size <= 0.0f) return;
            uint32_t c = abgr(fp.valued? fp.color : ls_style.m_Color1);
            std::vector<float> dash;
            for(int d : ls_style.m_Pattern.m_Pattern) dash.push_back((float)(std::max(1,d)) * ps);
            for(const std::vector<ImVec2> & l : ls)
            {
                if(l.size() < 2) continue;
                fig.Poly(l,c,std::max(0.5f,(float)(ls_style.m_Size) * ps),closed);
                fig.parts.back().dash = dash;
            }
        };
        const VectorLineStyle & ol = st.m_OwnOutline? st.m_OutlineStyle : st.m_LineStyle;
        for(const FeatureParts & fp : feats) stroke(fp.rings,true,ol,fp);
        for(const FeatureParts & fp : feats) stroke(fp.lines,false,st.m_LineStyle,fp);
        //points: an icon, or round dots with a white edge (at least 10 pixels, as on the map)
        std::string icon_color;
        ColorF ic;
        if(!st.m_IconColor.empty() && fhvstyle::ColorOf(st.m_IconColor,ic)) icon_color = fhvstyle::Hex(ic);
        float icon_size = (float)(st.m_IconSize > 0? st.m_IconSize : std::max(16.0,2.5 * st.m_PointSize)) * ps;
        float dot = 0.5f * std::max(10.0f,(float)(st.m_PointSize)) * ps;
        for(const FeatureParts & fp : feats)
        {
            for(const ImVec2 & q : fp.points)
            {
                FHFigPart p;
                p.a = q;
                if(!st.m_PointIcon.empty())
                {
                    p.kind = FHFigPart::Icon;
                    p.icon = st.m_PointIcon;
                    p.text = icon_color;
                    p.size = icon_size;
                    p.color = FHABGR(1.0f,1.0f,1.0f,alpha);
                }else
                {
                    p.kind = FHFigPart::Dot;
                    p.size = dot;
                    p.color = abgr(fp.valued? fp.color : st.m_FillStyle.m_Color1,0.95f);
                    p.color2 = FHABGR(1.0f,1.0f,1.0f,alpha);
                    p.width = 1.5f * ps;
                }
                fig.parts.push_back(p);
            }
        }
    }
    {
        FHFigPart c;
        c.kind = FHFigPart::ClipOff;
        fig.parts.push_back(c);
    }

    //grid lines and their values
    if(proj == FHFigProj::Data || proj == FHFigProj::View)
    {
        //lines of longitude and latitude for the map view and geographic data, else of the coordinates of the data
        bool ll = proj == FHFigProj::View || geographic;
        auto merc_lat = [](double y){ return (2.0 * std::atan(std::exp(y/6378137.0)) - M_PI * 0.5)/FHD2R; };
        auto lat_merc = [](double lat){ return 6378137.0 * std::log(std::tan(M_PI * 0.25 + lat * FHD2R * 0.5)); };
        double ax0 = X0, ax1 = X1, ay0 = Y0, ay1 = Y1;
        if(proj == FHFigProj::View)
        {
            ax0 = X0/6378137.0/FHD2R; ax1 = X1/6378137.0/FHD2R; ay0 = merc_lat(Y0); ay1 = merc_lat(Y1);
        }
        double sx = FHNiceStep(ax1 - ax0,5), sy = FHNiceStep(ay1 - ay0,5);
        auto fx = [&](double a){ return proj == FHFigProj::View? a * FHD2R * 6378137.0 : a; };
        auto fy = [&](double a){ return proj == FHFigProj::View? lat_merc(a) : a; };
        auto label = [&](double v, bool is_x)
        {
            if(!ll) return FHFigNumber(v);
            char b[48];
            std::snprintf(b,sizeof(b),"%s%s",FHFigNumber(std::fabs(v)).c_str(),is_x? (v < 0? "\xC2\xB0W" : "\xC2\xB0""E") : (v < 0? "\xC2\xB0S" : "\xC2\xB0N"));
            return std::string(b);
        };
        for(double a = std::ceil(ax0/sx) * sx; a <= ax1 + 1e-9; a += sx)
        {
            ImVec2 p = to_fig(fx(a),Y0), q = to_fig(fx(a),Y1);
            if(o.grid) fig.Line(ImVec2(p.x,fb.y),ImVec2(p.x,fa.y),gridc,0.8f * fs);
            fig.Line(ImVec2(p.x,fb.y),ImVec2(p.x,fb.y + 6.0f * fs),black,1.2f * fs);
            fig.Text(ImVec2(p.x,fb.y + 9.0f * fs),label(a,true),t_small,black,1);
            (void)q;
        }
        for(double a = std::ceil(ay0/sy) * sy; a <= ay1 + 1e-9; a += sy)
        {
            ImVec2 p = to_fig(X0,fy(a));
            if(o.grid) fig.Line(ImVec2(fa.x,p.y),ImVec2(fb.x,p.y),gridc,0.8f * fs);
            fig.Line(ImVec2(fa.x - 6.0f * fs,p.y),ImVec2(fa.x,p.y),black,1.2f * fs);
            fig.Text(ImVec2(fa.x - 9.0f * fs,p.y - t_small * 0.55f),label(a,false),t_small,black,2);
        }
        if(o.frame) fig.Rect(fa,fb,black,1.5f * fs);
        //a scale bar and the north
        if(o.scalebar)
        {
            double mpp;   // meters per unit of x
            if(proj == FHFigProj::View) mpp = std::cos(0.5 * (ay0 + ay1) * FHD2R);
            else if(geographic) mpp = 111320.0 * std::cos(0.5 * (Y0 + Y1) * FHD2R);
            else mpp = lp.GetUnitMultiplier() > 0.0? lp.GetUnitMultiplier() : 1.0;
            double total_m = (X1 - X0) * mpp;
            double bar = FHNiceStep(total_m * 0.25,1);
            float bw = (float)(bar/total_m * mw);
            ImVec2 p0(fa.x + 16.0f * fs,fb.y - 22.0f * fs);
            fig.Fill(ImVec2(p0.x - 6.0f * fs,p0.y - t_small - 10.0f * fs),ImVec2(p0.x + bw + 6.0f * fs,p0.y + 10.0f * fs),FHABGR(1,1,1,0.8f));
            fig.Fill(ImVec2(p0.x,p0.y),ImVec2(p0.x + bw * 0.5f,p0.y + 5.0f * fs),black);
            fig.Rect(ImVec2(p0.x,p0.y),ImVec2(p0.x + bw,p0.y + 5.0f * fs),black,1.0f * fs);
            std::string bl = bar >= 1000.0? FHFigNumber(bar/1000.0) + " km" : FHFigNumber(bar) + " m";
            fig.Text(ImVec2(p0.x + bw * 0.5f,p0.y - t_small - 3.0f * fs),bl,t_small,black,1);
        }
        if(o.north)
        {
            ImVec2 c(fb.x - 30.0f * fs,fa.y + 44.0f * fs);
            float s2 = 16.0f * fs;
            FHFigPart a; a.kind = FHFigPart::Poly; a.closed = true; a.pts = {ImVec2(c.x,c.y - s2),ImVec2(c.x + s2 * 0.55f,c.y + s2 * 0.7f),ImVec2(c.x,c.y + s2 * 0.3f),ImVec2(c.x - s2 * 0.55f,c.y + s2 * 0.7f)}; a.color = black; a.width = 1.5f * fs;
            fig.parts.push_back(a);
            fig.Text(ImVec2(c.x,c.y - s2 - t_lab - 2.0f * fs),"N",t_lab,black,1,true);
        }
    }else
    {
        //the world: meridians and parallels every 30 degrees, and its outline
        if(o.grid)
        {
            for(int lon = -180; lon <= 180; lon += 30)
            {
                std::vector<ImVec2> pts;
                for(int lat = -90; lat <= 90; lat += 2) { double x,y; FHProjForward(proj,lon,lat,x,y); pts.push_back(to_fig(x,y)); }
                fig.Poly(pts,gridc,0.8f * fs);
            }
            for(int lat = -60; lat <= 60; lat += 30)
            {
                std::vector<ImVec2> pts;
                for(int lon = -180; lon <= 180; lon += 2) { double x,y; FHProjForward(proj,lon,lat,x,y); pts.push_back(to_fig(x,y)); }
                fig.Poly(pts,gridc,0.8f * fs);
                double x,y;
                FHProjForward(proj,-180.0,lat,x,y);
                ImVec2 p = to_fig(x,y);
                char b[32];
                std::snprintf(b,sizeof(b),"%d\xC2\xB0%s",std::abs(lat),lat < 0? "S" : (lat > 0? "N" : ""));
                fig.Text(ImVec2(p.x - 6.0f * fs,p.y - t_small * 0.55f),b,t_small,grey,2);
            }
        }
        if(o.frame)
        {
            std::vector<ImVec2> outline;
            for(int lat = -90; lat <= 90; lat += 1) { double x,y; FHProjForward(proj,180.0,lat,x,y); outline.push_back(to_fig(x,y)); }
            for(int lat = 90; lat >= -90; lat -= 1) { double x,y; FHProjForward(proj,-180.0,lat,x,y); outline.push_back(to_fig(x,y)); }
            fig.Poly(outline,black,1.5f * fs,true);
        }
    }

    //the color bar
    if(o.colorbar)
    {
        float bx = fb.x + 40.0f * fs, bw = 26.0f * fs;
        float by0 = fa.y + mh * 0.1f, by1 = fb.y - mh * 0.1f;
        int n = 64;
        for(int i = 0; i < n; i++)
        {
            ColorF c = grad.ColorAt((i + 0.5f)/n);
            float y0 = by1 - (by1 - by0) * (i + 1)/n, y1 = by1 - (by1 - by0) * i/n;
            fig.Fill(ImVec2(bx,y0),ImVec2(bx + bw,y1 + 0.6f),FHABGR(c.r,c.g,c.b,std::max(0.15f,c.a)));
        }
        fig.Rect(ImVec2(bx,by0),ImVec2(bx + bw,by1),black,1.0f * fs);
        double s = FHNiceStep(vmax - vmin,5);
        for(double v = std::ceil(vmin/s) * s; v <= vmax + 1e-9 * s; v += s)
        {
            float y = (float)(by1 - (v - vmin)/(vmax - vmin) * (by1 - by0));
            fig.Line(ImVec2(bx + bw,y),ImVec2(bx + bw + 5.0f * fs,y),black,1.0f * fs);
            fig.Text(ImVec2(bx + bw + 8.0f * fs,y - t_small * 0.55f),FHFigNumber(v),t_small,black,0);
        }
        std::string lab = o.legend_label.empty()? o.layer : o.legend_label;
        fig.Text(ImVec2(bx,by0 - t_lab - 8.0f * fs),lab,t_lab,black,0,true);
    }
    //title, subtitle and caption
    if(!o.title.empty()) fig.Text(ImVec2(left,22.0f * fs),o.title,t_title,black,0,true);
    if(!o.subtitle.empty()) fig.Text(ImVec2(left,22.0f * fs + t_title + 8.0f * fs),o.subtitle,t_sub,grey,0);
    if(!o.caption.empty()) fig.Text(ImVec2(left,(float)(fig.h) - bottom + 48.0f * fs),o.caption,t_small,grey,0);
    return true;
}

// --- output ---------------------------------------------------------------------------------------------------------

static bool FHWriteImage(const std::string & path, int w, int h, const std::vector<uint8_t> & rgba, int quality, std::string & err)
{
    std::string ext = std::filesystem::path(path).extension().string();
    std::transform(ext.begin(),ext.end(),ext.begin(),[](unsigned char c){ return (char)(std::tolower(c)); });
    int ok = 0;
    if(ext == ".jpg" || ext == ".jpeg")
    {
        //no transparency: on white
        std::vector<uint8_t> rgb((size_t)(w) * h * 3);
        for(size_t i = 0; i < (size_t)(w) * h; i++)
        {
            float a = rgba[i * 4 + 3]/255.0f;
            for(int k = 0; k < 3; k++) rgb[i * 3 + k] = (uint8_t)(rgba[i * 4 + k] * a + 255.0f * (1.0f - a));
        }
        ok = stbi_write_jpg(path.c_str(),w,h,3,rgb.data(),std::max(10,std::min(100,quality)));
    }else if(ext == ".bmp")
    {
        ok = stbi_write_bmp(path.c_str(),w,h,4,rgba.data());
    }else if(ext == ".tga")
    {
        ok = stbi_write_tga(path.c_str(),w,h,4,rgba.data());
    }else
    {
        ok = stbi_write_png(path.c_str(),w,h,4,rgba.data(),w * 4);
    }
    if(!ok)
    {
        err = "The image could not be written: " + path;
    }
    return ok != 0;
}

// --- vector output: PDF operators and SVG elements of the parts ---------------------------------------------------------

// the color of a part (ABGR) as r, g, b and alpha from 0 to 1
static void FHColorOf(uint32_t c, float & r, float & g, float & b, float & a)
{
    r = (c & 0xff) / 255.0f;
    g = ((c >> 8) & 0xff) / 255.0f;
    b = ((c >> 16) & 0xff) / 255.0f;
    a = ((c >> 24) & 0xff) / 255.0f;
}

// the icons of a figure as shapes (once per icon, color and size)
static const std::vector<FHIconShape> & FHIconShapesOf(std::map<std::string,std::vector<FHIconShape>> & cache, const FHFigPart & p)
{
    std::string key = p.icon + "|" + p.text + "|" + std::to_string(p.size);
    auto it = cache.find(key);
    if(it == cache.end())
    {
        std::vector<FHIconShape> s;
        std::string err;
        FHIconShapes(p.icon,p.size,p.text,s,err);
        it = cache.emplace(key,std::move(s)).first;
    }
    return it->second;
}

// operators of PDF content
struct FHPdfOps
{
    std::string s;
    void Num(float v)
    {
        char b[32];
        std::snprintf(b,sizeof(b),"%.2f ",v);
        s += b;
    }
    // the color and its transparency (graphics states /GSn for fills and /GSSn for strokes, see pdf_add_content)
    void Color(uint32_t c, bool stroke)
    {
        float r, g, b, a;
        FHColorOf(c,r,g,b,a);
        char t[96];
        std::snprintf(t,sizeof(t),"%.3f %.3f %.3f %s /GS%s%d gs ",r,g,b,stroke? "RG" : "rg",stroke? "S" : "",(int)(std::lround((1.0f - a) * 15.0f)));
        s += t;
    }
    void Point(float x, float y, const char * op) { Num(x); Num(y); s += op; s += " "; }
    void Circle(float cx, float cy, float r)
    {
        const float c = 0.5523f * r;
        Point(cx + r,cy,"m");
        Num(cx + r); Num(cy + c); Num(cx + c); Num(cy + r); Point(cx,cy + r,"c");
        Num(cx - c); Num(cy + r); Num(cx - r); Num(cy + c); Point(cx - r,cy,"c");
        Num(cx - r); Num(cy - c); Num(cx - c); Num(cy - r); Point(cx,cy - r,"c");
        Num(cx + c); Num(cy - r); Num(cx + r); Num(cy - c); Point(cx + r,cy,"c");
        s += "h ";
    }
};

// the parts of a figure that PDFGen has no function for (lines with dashes and transparency, polygons with holes,
// dots, icons, clipping), as PDF operators; false: a part for the functions of PDFGen
static bool FHPdfPart(const FHFigPart & p, float k, float H, std::map<std::string,std::vector<FHIconShape>> & icons, std::string & out)
{
    auto X = [&](float x){ return x * k; };
    auto Y = [&](float y){ return H - y * k; };
    FHPdfOps o;
    switch(p.kind)
    {
        case FHFigPart::Line:
        case FHFigPart::Poly:
        {
            o.s = "q ";
            o.Color(p.color,true);
            o.Num(p.width * k);
            o.s += "w 1 j 0 J ";
            if(!p.dash.empty())
            {
                o.s += "[";
                for(float d : p.dash) o.Num(d * k);
                o.s += "] 0 d ";
            }
            for(size_t i = 0; i < p.pts.size(); i++) o.Point(X(p.pts[i].x),Y(p.pts[i].y),i == 0? "m" : "l");
            if(p.closed && p.pts.size() > 2) o.s += "h ";
            o.s += "S Q";
            break;
        }
        case FHFigPart::Area:
        {
            o.s = "q ";
            o.Color(p.color,false);
            for(const std::vector<ImVec2> & r : p.rings)
            {
                for(size_t i = 0; i < r.size(); i++) o.Point(X(r[i].x),Y(r[i].y),i == 0? "m" : "l");
                o.s += "h ";
            }
            o.s += "f* Q";
            break;
        }
        case FHFigPart::Dot:
        {
            o.s = "q ";
            float r = p.size;
            if((p.color2 >> 24) != 0)
            {
                o.Color(p.color2,false);
                o.Circle(X(p.a.x),Y(p.a.y),r * k);
                o.s += "f ";
                r = std::max(0.5f,p.size - p.width);
            }
            o.Color(p.color,false);
            o.Circle(X(p.a.x),Y(p.a.y),r * k);
            o.s += "f Q";
            break;
        }
        case FHFigPart::Icon:
        {
            float pa = ((p.color >> 24) & 0xff) / 255.0f;
            for(const FHIconShape & sh : FHIconShapesOf(icons,p))
            {
                FHPdfOps path;
                for(size_t q = 0; q < sh.paths.size(); q++)
                {
                    const std::vector<float> & v = sh.paths[q];
                    if(v.size() < 2) continue;
                    path.Point(X(p.a.x + v[0]),Y(p.a.y + v[1]),"m");
                    for(size_t i = 2; i + 5 < v.size(); i += 6)
                    {
                        path.Num(X(p.a.x + v[i])); path.Num(Y(p.a.y + v[i + 1]));
                        path.Num(X(p.a.x + v[i + 2])); path.Num(Y(p.a.y + v[i + 3]));
                        path.Point(X(p.a.x + v[i + 4]),Y(p.a.y + v[i + 5]),"c");
                    }
                    if(sh.closed[q]) path.s += "h ";
                }
                if(sh.fill[3] > 0.0f)
                {
                    o.s += "q ";
                    o.Color(FHABGR(sh.fill[0],sh.fill[1],sh.fill[2],sh.fill[3] * pa),false);
                    o.s += path.s + (sh.evenodd? "f* Q " : "f Q ");
                }
                if(sh.stroke[3] > 0.0f && sh.stroke_width > 0.0f)
                {
                    o.s += "q ";
                    o.Color(FHABGR(sh.stroke[0],sh.stroke[1],sh.stroke[2],sh.stroke[3] * pa),true);
                    o.Num(sh.stroke_width * k);
                    o.s += "w 1 j 1 J " + path.s + "S Q ";
                }
            }
            break;
        }
        case FHFigPart::ClipOn:
            o.s = "q ";
            o.Num(X(p.a.x)); o.Num(Y(p.b.y)); o.Num((p.b.x - p.a.x) * k); o.Num((p.b.y - p.a.y) * k);
            o.s += "re W n";
            break;
        case FHFigPart::ClipOff:
            o.s = "Q";
            break;
        default:
            return false;
    }
    out = o.s;
    return true;
}

// base64 of bytes (images in SVG files)
static std::string FHBase64(const unsigned char * d, size_t n)
{
    static const char * t = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string s;
    s.reserve((n + 2) / 3 * 4);
    for(size_t i = 0; i < n; i += 3)
    {
        uint32_t v = (uint32_t)(d[i]) << 16 | (i + 1 < n? (uint32_t)(d[i + 1]) << 8 : 0) | (i + 2 < n? d[i + 2] : 0);
        s += t[(v >> 18) & 63];
        s += t[(v >> 12) & 63];
        s += i + 1 < n? t[(v >> 6) & 63] : '=';
        s += i + 2 < n? t[v & 63] : '=';
    }
    return s;
}

static std::string FHXml(const std::string & t)
{
    std::string s;
    for(char c : t)
    {
        if(c == '<') s += "&lt;";
        else if(c == '>') s += "&gt;";
        else if(c == '&') s += "&amp;";
        else if(c == '"') s += "&quot;";
        else s += c;
    }
    return s;
}

// the parts of a figure as an SVG drawing (sizes in pixels of the figure; the map as an image in it)
static bool FHWriteFigureSVG(const std::string & path, const FHFigure & fig, const std::string & title, std::string & err)
{
    std::ofstream f(path,std::ios::binary);
    if(!f)
    {
        err = "The SVG could not be written: " + path;
        return false;
    }
    auto num = [](float v)
    {
        char b[32];
        std::snprintf(b,sizeof(b),"%.2f",v);
        std::string s = b;
        while(s.back() == '0') s.pop_back();
        if(s.back() == '.') s.pop_back();
        return s == "-0"? std::string("0") : s;
    };
    auto color = [&](uint32_t c, const char * what)
    {
        float r, g, b, a;
        FHColorOf(c,r,g,b,a);
        char t[128];
        std::snprintf(t,sizeof(t)," %s=\"#%02x%02x%02x\"",what,(int)(std::lround(r * 255)),(int)(std::lround(g * 255)),(int)(std::lround(b * 255)));
        std::string s = t;
        if(a < 1.0f) s += std::string(" ") + what + "-opacity=\"" + num(a) + "\"";
        return s;
    };
    auto points = [&](const std::vector<ImVec2> & p)
    {
        std::string s;
        for(const ImVec2 & q : p) s += num(q.x) + "," + num(q.y) + " ";
        if(!s.empty()) s.pop_back();
        return s;
    };
    f << "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n";
    f << "<svg xmlns=\"http://www.w3.org/2000/svg\" xmlns:xlink=\"http://www.w3.org/1999/xlink\" width=\"" << fig.w << "\" height=\"" << fig.h << "\" viewBox=\"0 0 " << fig.w << " " << fig.h << "\">\n";
    f << "<title>" << FHXml(title) << "</title>\n";
    f << "<rect width=\"100%\" height=\"100%\" fill=\"#ffffff\"/>\n";
    if(fig.iw > 0 && fig.ih > 0)
    {
        int len = 0;
        unsigned char * png = stbi_write_png_to_mem(fig.image.data(),fig.iw * 4,fig.iw,fig.ih,4,&len);
        if(png != nullptr && len > 0)
        {
            f << "<image x=\"" << num(fig.ia.x) << "\" y=\"" << num(fig.ia.y) << "\" width=\"" << num(fig.ib.x - fig.ia.x) << "\" height=\"" << num(fig.ib.y - fig.ia.y)
              << "\" preserveAspectRatio=\"none\" style=\"image-rendering:pixelated\" xlink:href=\"data:image/png;base64," << FHBase64(png,(size_t)(len)) << "\"/>\n";
        }
        if(png != nullptr) free(png);
    }
    std::map<std::string,std::vector<FHIconShape>> icons;
    int clips = 0;
    for(const FHFigPart & p : fig.parts)
    {
        switch(p.kind)
        {
            case FHFigPart::Line:
            case FHFigPart::Poly:
            {
                f << "<" << (p.closed && p.pts.size() > 2? "polygon" : "polyline") << " points=\"" << points(p.pts) << "\" fill=\"none\"" << color(p.color,"stroke")
                  << " stroke-width=\"" << num(p.width) << "\" stroke-linejoin=\"round\"";
                if(!p.dash.empty())
                {
                    f << " stroke-dasharray=\"";
                    for(size_t i = 0; i < p.dash.size(); i++) f << (i? "," : "") << num(p.dash[i]);
                    f << "\"";
                }
                f << "/>\n";
                break;
            }
            case FHFigPart::Rect:
                f << "<rect x=\"" << num(p.a.x) << "\" y=\"" << num(p.a.y) << "\" width=\"" << num(p.b.x - p.a.x) << "\" height=\"" << num(p.b.y - p.a.y) << "\" fill=\"none\"" << color(p.color,"stroke") << " stroke-width=\"" << num(p.width) << "\"/>\n";
                break;
            case FHFigPart::Fill:
                f << "<rect x=\"" << num(p.a.x) << "\" y=\"" << num(p.a.y) << "\" width=\"" << num(p.b.x - p.a.x) << "\" height=\"" << num(p.b.y - p.a.y) << "\"" << color(p.color,"fill") << "/>\n";
                break;
            case FHFigPart::Area:
            {
                f << "<path fill-rule=\"evenodd\"" << color(p.color,"fill") << " d=\"";
                for(const std::vector<ImVec2> & r : p.rings) f << "M" << points(r) << "Z";
                f << "\"/>\n";
                break;
            }
            case FHFigPart::Dot:
                if((p.color2 >> 24) != 0)
                {
                    f << "<circle cx=\"" << num(p.a.x) << "\" cy=\"" << num(p.a.y) << "\" r=\"" << num(p.size - 0.5f * p.width) << "\"" << color(p.color,"fill") << color(p.color2,"stroke") << " stroke-width=\"" << num(p.width) << "\"/>\n";
                }else
                {
                    f << "<circle cx=\"" << num(p.a.x) << "\" cy=\"" << num(p.a.y) << "\" r=\"" << num(p.size) << "\"" << color(p.color,"fill") << "/>\n";
                }
                break;
            case FHFigPart::Icon:
            {
                float pa = ((p.color >> 24) & 0xff) / 255.0f;
                f << "<g transform=\"translate(" << num(p.a.x) << "," << num(p.a.y) << ")\">";
                for(const FHIconShape & sh : FHIconShapesOf(icons,p))
                {
                    f << "<path d=\"";
                    for(size_t q = 0; q < sh.paths.size(); q++)
                    {
                        const std::vector<float> & v = sh.paths[q];
                        if(v.size() < 2) continue;
                        f << "M" << num(v[0]) << "," << num(v[1]);
                        for(size_t i = 2; i + 5 < v.size(); i += 6) f << "C" << num(v[i]) << "," << num(v[i + 1]) << " " << num(v[i + 2]) << "," << num(v[i + 3]) << " " << num(v[i + 4]) << "," << num(v[i + 5]);
                        if(sh.closed[q]) f << "Z";
                    }
                    f << "\"";
                    if(sh.fill[3] > 0.0f) f << color(FHABGR(sh.fill[0],sh.fill[1],sh.fill[2],sh.fill[3] * pa),"fill") << (sh.evenodd? " fill-rule=\"evenodd\"" : "");
                    else f << " fill=\"none\"";
                    if(sh.stroke[3] > 0.0f && sh.stroke_width > 0.0f) f << color(FHABGR(sh.stroke[0],sh.stroke[1],sh.stroke[2],sh.stroke[3] * pa),"stroke") << " stroke-width=\"" << num(sh.stroke_width) << "\" stroke-linejoin=\"round\" stroke-linecap=\"round\"";
                    f << "/>";
                }
                f << "</g>\n";
                break;
            }
            case FHFigPart::Text:
            {
                const char * anchor = p.align == 1? "middle" : (p.align == 2? "end" : "start");
                f << "<text x=\"" << num(p.a.x) << "\" y=\"" << num(p.a.y + 0.85f * p.size) << "\" font-family=\"Inter, Helvetica, Arial, sans-serif\" font-size=\"" << num(p.size) << "\""
                  << (p.bold? " font-weight=\"600\"" : "") << " text-anchor=\"" << anchor << "\"" << color(p.color,"fill") << ">" << FHXml(p.text) << "</text>\n";
                break;
            }
            case FHFigPart::ClipOn:
                f << "<clipPath id=\"clip" << clips << "\"><rect x=\"" << num(p.a.x) << "\" y=\"" << num(p.a.y) << "\" width=\"" << num(p.b.x - p.a.x) << "\" height=\"" << num(p.b.y - p.a.y) << "\"/></clipPath>\n";
                f << "<g clip-path=\"url(#clip" << clips << ")\">\n";
                clips++;
                break;
            case FHFigPart::ClipOff:
                f << "</g>\n";
                break;
            default:
                break;
        }
    }
    f << "</svg>\n";
    f.close();
    if(!f)
    {
        err = "The SVG could not be written: " + path;
        return false;
    }
    return true;
}

// the parts of a figure as a PDF (sizes in points: pixels at 150 per inch)
static bool FHWriteFigurePDF(const std::string & path, const FHFigure & fig, const std::string & title, std::string & err)
{
    const float k = 72.0f/150.0f;
    float W = fig.w * k, H = fig.h * k;
    struct pdf_info info;
    std::memset(&info,0,sizeof(info));
    std::snprintf(info.creator,sizeof(info.creator),"FastHazard");
    std::snprintf(info.producer,sizeof(info.producer),"FastHazard");
    std::snprintf(info.title,sizeof(info.title),"%s",title.c_str());
    struct pdf_doc * pdf = pdf_create(W,H,&info);
    if(pdf == nullptr)
    {
        err = "The PDF could not be made";
        return false;
    }
    pdf_set_font(pdf,"Helvetica");
    struct pdf_object * page = pdf_append_page(pdf);
    auto col = [](uint32_t c){ return PDF_ARGB(255 - ((c >> 24) & 0xff),(c & 0xff),((c >> 8) & 0xff),((c >> 16) & 0xff)); };
    auto X = [&](float x){ return x * k; };
    auto Y = [&](float y){ return H - y * k; };
    //the map as an image (white where there is no value)
    if(fig.iw > 0 && fig.ih > 0)
    {
        std::vector<uint8_t> rgb((size_t)(fig.iw) * fig.ih * 3);
        for(size_t i = 0; i < (size_t)(fig.iw) * fig.ih; i++)
        {
            float a = fig.image[i * 4 + 3]/255.0f;
            for(int c = 0; c < 3; c++) rgb[i * 3 + c] = (uint8_t)(fig.image[i * 4 + c] * a + 255.0f * (1.0f - a));
        }
        //as a png (compressed, without loss), else the raw pixels
        int png_len = 0;
        unsigned char * png = stbi_write_png_to_mem(rgb.data(),fig.iw * 3,fig.iw,fig.ih,3,&png_len);
        int pr = -1;
        if(png != nullptr && png_len > 0)
        {
            pr = pdf_add_image_data(pdf,page,X(fig.ia.x),Y(fig.ib.y),(fig.ib.x - fig.ia.x) * k,(fig.ib.y - fig.ia.y) * k,png,(size_t)(png_len));
        }
        if(png != nullptr)
        {
            free(png);
        }
        if(pr < 0)
        {
            pdf_add_rgb24(pdf,page,X(fig.ia.x),Y(fig.ib.y),(fig.ib.x - fig.ia.x) * k,(fig.ib.y - fig.ia.y) * k,rgb.data(),(uint32_t)(fig.iw),(uint32_t)(fig.ih));
        }
    }
    std::map<std::string,std::vector<FHIconShape>> icons;
    for(const FHFigPart & p : fig.parts)
    {
        uint32_t c = col(p.color);
        std::string ops;
        if(FHPdfPart(p,k,H,icons,ops))
        {
            if(!ops.empty()) pdf_add_content(pdf,page,ops.c_str());
            continue;
        }
        switch(p.kind)
        {
            case FHFigPart::Rect:
                pdf_add_rectangle(pdf,page,X(p.a.x),Y(p.b.y),(p.b.x - p.a.x) * k,(p.b.y - p.a.y) * k,p.width * k,c);
                break;
            case FHFigPart::Fill:
                pdf_add_filled_rectangle(pdf,page,X(p.a.x),Y(p.b.y),(p.b.x - p.a.x) * k,(p.b.y - p.a.y) * k,0.0f,c,PDF_TRANSPARENT);
                break;
            case FHFigPart::Text:
            {
                // the standard fonts of PDF know the code page 1252: the letters of Western Europe, the degree sign, the
                //euro; other characters become ?; SVG export keeps all text
                std::string t = fhutf8::ToWinAnsi(p.text);
                float sz = p.size * k;
                float tw = 0.0f;
                pdf_get_font_text_width(pdf,p.bold? "Helvetica-Bold" : "Helvetica",t.c_str(),sz,&tw);
                float x = X(p.a.x) - (p.align == 1? tw * 0.5f : (p.align == 2? tw : 0.0f));
                if(p.bold) pdf_set_font(pdf,"Helvetica-Bold");
                pdf_add_text(pdf,page,t.c_str(),sz,x,Y(p.a.y) - sz * 0.85f,c);
                if(p.bold) pdf_set_font(pdf,"Helvetica");
                break;
            }
            default:
                break;
        }
    }
    int r = pdf_save(pdf,path.c_str());
    if(r < 0)
    {
        int code = 0;
        err = std::string("The PDF could not be written: ") + pdf_get_err(pdf,&code);
    }
    pdf_destroy(pdf);
    return r >= 0;
}

// --- state and the dialog -----------------------------------------------------------------------------------------------

struct FHExportState
{
    bool open = false;
    int mode = 1;                        // 0 as on the screen, 1 figure
    int screen_part = 0;                 // 0 the map, 1 the whole window
    FHFigureOptions fig;
    int proj = 0;
    std::string path;
    int quality = 92;
    //a request: the image is made in the next frames
    int pending = 0;                     // 0 none, 1 figure, 2 screen (hide the panels), 3 screen (capture)
    std::string pending_path;
    std::string status;
    std::atomic<int> done{0};            // for scripts: 1 written, -1 failed
    std::vector<uint8_t> preview;
    unsigned int preview_tex = 0;
    int pw = 0, ph = 0;
};

FHExportState & FHShell::EX()
{
    if(!m_EX)
    {
        m_EX = std::make_shared<FHExportState>();
    }
    return *m_EX;
}

void FHShell::OpenExport()
{
    FHExportState & e = EX();
    e.open = true;
    //the top raster layer and a file in the working folder
    if(e.fig.layer.empty())
    {
        std::vector<std::shared_ptr<UILayer>> ls = m_Window->Layers();
        for(size_t i = ls.size(); i > 0; i--)
        {
            if(ls[i - 1] && dynamic_cast<MapRasterLayer *>(ls[i - 1].get()) != nullptr && ls[i - 1]->IsActive())
            {
                e.fig.layer = ls[i - 1]->GetName();
                break;
            }
        }
    }
    if(e.path.empty())
    {
        std::string wd = GetUIScriptHost().get_working_dir? GetUIScriptHost().get_working_dir() : std::string();
        e.path = (std::filesystem::path(wd.empty()? std::string(".") : wd) / "map.png").string();
    }
}

// draws a figure into a framebuffer with Dear ImGui and reads it back
static bool FHRenderFigureRGBA(const FHFigure & fig, std::vector<uint8_t> & out, std::string & err)
{
    int W = fig.w, H = fig.h;
    GLint maxs = 0;
    glGetIntegerv(GL_MAX_TEXTURE_SIZE,&maxs);
    if(W > maxs || H > maxs)
    {
        err = "The image is larger than the graphics card can make (" + std::to_string(maxs) + " pixels)";
        return false;
    }
    //the map image as a texture
    GLuint tex = 0;
    glGenTextures(1,&tex);
    glBindTexture(GL_TEXTURE_2D,tex);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
    glPixelStorei(GL_UNPACK_ALIGNMENT,1);
    glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,fig.iw,fig.ih,0,GL_RGBA,GL_UNSIGNED_BYTE,fig.image.data());
    //a framebuffer of the size of the figure
    GLuint fbo = 0, ctex = 0;
    glGenFramebuffers(1,&fbo);
    glGenTextures(1,&ctex);
    glBindTexture(GL_TEXTURE_2D,ctex);
    glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,W,H,0,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);
    glBindFramebuffer(GL_FRAMEBUFFER,fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,ctex,0);
    bool complete = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    if(complete)
    {
        glViewport(0,0,W,H);
        glDisable(GL_SCISSOR_TEST);
        glClearColor(1,1,1,1);
        glClear(GL_COLOR_BUFFER_BIT);
        //the parts as a draw list
        ImDrawList dl(ImGui::GetDrawListSharedData());
        dl._ResetForNewFrame();
        //smooth lines and areas, and more than 65536 points (vertex offsets)
        dl.Flags = ImDrawListFlags_AntiAliasedLines | ImDrawListFlags_AntiAliasedFill | ImDrawListFlags_AllowVtxOffset;
        dl._FringeScale = 1.0f;
        dl._InvFringeScale = 1.0f;
        dl._FringeScaleIsInteger = true;
        ImFont * font = FHUI::Font(FHUI::FontRegular);
        ImFont * bold = FHUI::Font(FHUI::FontBold);
        dl.PushTexture(ImGui::GetIO().Fonts->TexRef);
        dl.PushClipRect(ImVec2(0,0),ImVec2((float)(W),(float)(H)),false);
        dl.AddImage(ImTextureRef((ImTextureID)(intptr_t)(tex)),fig.ia,fig.ib);
        // textures made for the figure: fills of polygons and icons; deleted at the end
        std::vector<GLuint> made;
        auto texture = [&](const std::vector<uint8_t> & px, int w, int h)
        {
            GLuint t = 0;
            glGenTextures(1,&t);
            glBindTexture(GL_TEXTURE_2D,t);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
            glPixelStorei(GL_UNPACK_ALIGNMENT,1);
            glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,px.data());
            made.push_back(t);
            return t;
        };
        std::map<std::string,GLuint> icons;
        ImVec2 clip_a(0,0), clip_b((float)(W),(float)(H));
        for(size_t i = 0; i < fig.parts.size(); i++)
        {
            const FHFigPart & p = fig.parts[i];
            switch(p.kind)
            {
                case FHFigPart::Line:
                case FHFigPart::Poly:
                {
                    if(p.dash.empty())
                    {
                        if(p.kind == FHFigPart::Line) dl.AddLine(p.pts[0],p.pts[1],p.color,std::max(1.0f,p.width));
                        else dl.AddPolyline(p.pts.data(),(int)(p.pts.size()),p.color,p.closed? ImDrawFlags_Closed : 0,std::max(1.0f,p.width));
                        break;
                    }
                    std::vector<fhvfig::Pt> l;
                    for(const ImVec2 & q : p.pts) l.push_back(fhvfig::Pt{q.x,q.y});
                    for(const std::vector<fhvfig::Pt> & d : fhvfig::Dashes(l,p.closed,p.dash))
                    {
                        std::vector<ImVec2> v;
                        for(const fhvfig::Pt & q : d) v.push_back(ImVec2(q.x,q.y));
                        dl.AddPolyline(v.data(),(int)(v.size()),p.color,0,std::max(1.0f,p.width));
                    }
                    break;
                }
                case FHFigPart::Rect: dl.AddRect(p.a,p.b,p.color,0.0f,0,std::max(1.0f,p.width)); break;
                case FHFigPart::Fill: dl.AddRectFilled(p.a,p.b,p.color); break;
                case FHFigPart::ClipOn:
                    clip_a = p.a;
                    clip_b = p.b;
                    dl.PushClipRect(p.a,p.b,true);
                    break;
                case FHFigPart::ClipOff:
                    clip_a = ImVec2(0,0);
                    clip_b = ImVec2((float)(W),(float)(H));
                    dl.PopClipRect();
                    break;
                case FHFigPart::Area:
                {
                    //the polygons that follow each other into one image (the part of the figure they cover), smooth
                    //at the edges and with holes, drawn as one picture
                    size_t j = i;
                    float x0 = 1e30f, y0 = 1e30f, x1 = -1e30f, y1 = -1e30f;
                    while(j < fig.parts.size() && fig.parts[j].kind == FHFigPart::Area)
                    {
                        for(const std::vector<ImVec2> & r : fig.parts[j].rings) for(const ImVec2 & q : r) { x0 = std::min(x0,q.x); y0 = std::min(y0,q.y); x1 = std::max(x1,q.x); y1 = std::max(y1,q.y); }
                        j++;
                    }
                    int ix0 = std::max((int)(clip_a.x),(int)(std::floor(x0))), iy0 = std::max((int)(clip_a.y),(int)(std::floor(y0)));
                    int ix1 = std::min((int)(std::ceil(clip_b.x)),(int)(std::ceil(x1)) + 1), iy1 = std::min((int)(std::ceil(clip_b.y)),(int)(std::ceil(y1)) + 1);
                    if(ix1 > ix0 && iy1 > iy0)
                    {
                        int w = ix1 - ix0, h = iy1 - iy0;
                        std::vector<uint8_t> px((size_t)(w) * h * 4,0);
                        for(size_t k = i; k < j; k++)
                        {
                            const FHFigPart & a = fig.parts[k];
                            std::vector<fhvfig::Ring> rings;
                            for(const std::vector<ImVec2> & r : a.rings)
                            {
                                fhvfig::Ring q;
                                for(const ImVec2 & v : r) q.push_back(fhvfig::Pt{v.x,v.y});
                                rings.push_back(std::move(q));
                            }
                            float c[4] = {(a.color & 0xff) / 255.0f,((a.color >> 8) & 0xff) / 255.0f,((a.color >> 16) & 0xff) / 255.0f,((a.color >> 24) & 0xff) / 255.0f};
                            fhvfig::FillRings(px,w,h,ix0,iy0,rings,c);
                        }
                        fhvfig::Unpremultiply(px);
                        GLuint t = texture(px,w,h);
                        dl.AddImage(ImTextureRef((ImTextureID)(intptr_t)(t)),ImVec2((float)(ix0),(float)(iy0)),ImVec2((float)(ix1),(float)(iy1)));
                    }
                    i = j - 1;
                    break;
                }
                case FHFigPart::Dot:
                {
                    if((p.color2 >> 24) != 0)
                    {
                        dl.AddCircleFilled(p.a,p.size,p.color2);
                        dl.AddCircleFilled(p.a,std::max(0.5f,p.size - p.width),p.color);
                    }else
                    {
                        dl.AddCircleFilled(p.a,std::max(0.5f,p.size),p.color);
                    }
                    break;
                }
                case FHFigPart::Icon:
                {
                    int size = std::max(4,(int)(std::lround(p.size)));
                    std::string key = p.icon + "|" + p.text + "|" + std::to_string(size);
                    auto it = icons.find(key);
                    if(it == icons.end())
                    {
                        std::vector<unsigned char> px;
                        std::string ierr;
                        GLuint t = 0;
                        if(FHRasterizeIcon(p.icon,size,p.text,px,ierr))
                        {
                            t = texture(std::vector<uint8_t>(px.begin(),px.end()),size,size);
                        }
                        it = icons.emplace(key,t).first;
                    }
                    if(it->second != 0)
                    {
                        float hs = 0.5f * (float)(size);
                        dl.AddImage(ImTextureRef((ImTextureID)(intptr_t)(it->second)),ImVec2(p.a.x - hs,p.a.y - hs),ImVec2(p.a.x + hs,p.a.y + hs),ImVec2(0,0),ImVec2(1,1),IM_COL32(255,255,255,(p.color >> 24) & 0xff));
                    }
                    break;
                }
                case FHFigPart::Text:
                {
                    ImFont * f = p.bold? bold : font;
                    ImVec2 ts = f->CalcTextSizeA(p.size,FLT_MAX,0.0f,p.text.c_str());
                    float x = p.a.x - (p.align == 1? ts.x * 0.5f : (p.align == 2? ts.x : 0.0f));
                    dl.AddText(f,p.size,ImVec2(x,p.a.y),p.color,p.text.c_str());
                    break;
                }
                default: break;
            }
        }
        ImDrawData dd;
        dd.Valid = true;
        dd.CmdListsCount = 1;
        dd.CmdLists.push_back(&dl);
        dd.TotalVtxCount = dl.VtxBuffer.Size;
        dd.TotalIdxCount = dl.IdxBuffer.Size;
        dd.DisplayPos = ImVec2(0,0);
        dd.DisplaySize = ImVec2((float)(W),(float)(H));
        dd.FramebufferScale = ImVec2(1,1);
        dd.Textures = &ImGui::GetPlatformIO().Textures;
        ImGui_ImplOpenGL3_RenderDrawData(&dd);
        glBindFramebuffer(GL_FRAMEBUFFER,fbo);
        out.resize((size_t)(W) * H * 4);
        glPixelStorei(GL_PACK_ALIGNMENT,1);
        glReadPixels(0,0,W,H,GL_RGBA,GL_UNSIGNED_BYTE,out.data());
        //rows from the top
        for(int r = 0; r < H/2; r++)
        {
            std::swap_ranges(out.begin() + (size_t)(r) * W * 4,out.begin() + (size_t)(r + 1) * W * 4,out.begin() + (size_t)(H - 1 - r) * W * 4);
        }
        if(!made.empty()) glDeleteTextures((GLsizei)(made.size()),made.data());
    }else
    {
        err = "The framebuffer for the image could not be made";
    }
    glBindFramebuffer(GL_FRAMEBUFFER,0);
    glDeleteFramebuffers(1,&fbo);
    glDeleteTextures(1,&ctex);
    glDeleteTextures(1,&tex);
    return complete;
}

bool FHShell::ExportFigure(const FHFigureOptions & o, const std::string & path, std::string & err)
{
    FHFigure fig;
    if(!BuildFigure(o,fig))
    {
        err = fig.error;
        return false;
    }
    std::error_code ec;
    std::filesystem::path parent = std::filesystem::path(path).parent_path();
    if(!parent.empty()) std::filesystem::create_directories(parent,ec);
    std::string ext = std::filesystem::path(path).extension().string();
    std::transform(ext.begin(),ext.end(),ext.begin(),[](unsigned char c){ return (char)(std::tolower(c)); });
    if(ext == ".pdf")
    {
        return FHWriteFigurePDF(path,fig,o.title.empty()? o.layer : o.title,err);
    }
    if(ext == ".svg")
    {
        return FHWriteFigureSVG(path,fig,o.title.empty()? o.layer : o.title,err);
    }
    std::vector<uint8_t> rgba;
    if(!FHRenderFigureRGBA(fig,rgba,err))
    {
        return false;
    }
    return FHWriteImage(path,fig.w,fig.h,rgba,EX().quality,err);
}

// --- animations ---------------------------------------------------------------------------------------------------------

FHAnimationState & FHAnimation()
{
    static FHAnimationState a;
    return a;
}

// the area of a saved history where its frames have values (a sample of up to 12 frames), in longitude and latitude,
// with a margin; false when there is nothing to fit to
static bool FHFramesExtent(const std::string & dir, int map, BoundingBox & out)
{
    std::filesystem::path hp(dir);
    std::error_code ec;
    if(!std::filesystem::is_directory(hp,ec)) hp = hp.parent_path();
    std::vector<std::vector<std::string>> frames;
    try
    {
        std::ifstream in(hp / "history.json");
        nlohmann::json j;
        in >> j;
        for(const auto & f : j.value("frames",nlohmann::json::array())) frames.push_back(f.get<std::vector<std::string>>());
    }catch(...) { return false; }
    if(frames.empty()) return false;
    double x0 = 1e300, x1 = -1e300, y0 = 1e300, y1 = -1e300, cell = 0.0;
    std::string wkt;
    size_t step = std::max<size_t>(1,frames.size() / 12);
    for(size_t k = 0; k < frames.size(); k += step)
    {
        size_t mi = (size_t)(std::clamp(map,0,(int)(frames[k].size()) - 1));
        if(frames[k].empty()) continue;
        std::unique_ptr<GeoMapf> m(readRaster((hp / frames[k][mi]).string()));
        if(!m) continue;
        if(wkt.empty()) wkt = m->projectionstring();
        cell = std::max(std::fabs(m->cellSizeX()),std::fabs(m->cellSizeY()));
        for(int r = 0; r < m->nrRows(); r++) for(int c = 0; c < m->nrCols(); c++)
        {
            float v = m->data[r][c];
            if(pcr::isMV(v) || !std::isfinite(v) || std::fabs(v) < 0.01f) continue;
            double x = m->west() + (c + 0.5) * m->cellSizeX(), y = m->north() + (r + 0.5) * m->cellSizeY();
            x0 = std::min(x0,x); x1 = std::max(x1,x); y0 = std::min(y0,y); y1 = std::max(y1,y);
        }
    }
    if(x1 < x0) return false;
    // a margin of a quarter of the size, at least 20 cells, so the flow has room around it
    double mx = std::max(0.25 * (x1 - x0),20.0 * cell), my = std::max(0.25 * (y1 - y0),20.0 * cell);
    x0 -= mx; x1 += mx; y0 -= my; y1 += my;
    GeoProjection p = GeoProjection::FromString(wkt);
    if(p.IsValid() && p.IsProjected())
    {
        auto tr = GeoCoordTransformer::GetCoordTransformerSP(p,GeoProjection::GetFromEPSG(4326));
        if(!tr) return false;
        double xs[4] = {x0,x1,x0,x1}, ys[4] = {y0,y0,y1,y1};
        tr->Transform(4,xs,ys);
        out = BoundingBox(std::min(std::min(xs[0],xs[1]),std::min(xs[2],xs[3])),std::max(std::max(xs[0],xs[1]),std::max(xs[2],xs[3])),
                          std::min(std::min(ys[0],ys[1]),std::min(ys[2],ys[3])),std::max(std::max(ys[0],ys[1]),std::max(ys[2],ys[3])));
    }else
    {
        out = BoundingBox(x0,x1,y0,y1);
    }
    return true;
}

void FHAnimationBegin(const FHAnimationRequest & req)
{
    FHAnimationState & a = FHAnimation();
    a.req = req;
    a.frame = req.first;
    a.written = 0;
    a.wait = 0;
    a.seek_first = true;
    a.cancel = false;
    a.error.clear();
    a.done = 0;
    a.gif.reset();
    a.video.reset();
    a.started = std::chrono::steady_clock::now();
    a.active = true;
}

std::string FHAnimationFFmpeg()
{
    std::string set = GeneralSettingsManager::getInstance().getSetting<std::string>("FFmpegPath","");
    std::string f = FHFindFFmpeg(set);
    // a path in the settings that no longer exists: the one of the system
    return f.empty() && !set.empty()? FHFindFFmpeg() : f;
}

std::string FHAnimationTimeText(double sec)
{
    char b[64];
    long long t = (long long)(std::llround(std::max(0.0,sec)));
    long long d = t / 86400, h = (t / 3600) % 24, m = (t / 60) % 60, s = t % 60;
    if(d > 0) std::snprintf(b,sizeof(b),"%lld d %lld h",d,h);
    else if(t >= 3600) std::snprintf(b,sizeof(b),"%lld:%02lld:%02lld",h,m,s);
    else std::snprintf(b,sizeof(b),"%lld:%02lld",m,s);
    return b;
}

// the map of the screen as RGBA (top row first)
static std::vector<uint8_t> FHReadMapPixels(ImVec2 mn, ImVec2 mx, GLFWwindow * win, int & w, int & h)
{
    int fw = 0, fh = 0;
    glfwGetFramebufferSize(win,&fw,&fh);
    float ratio = (float)(fw) / std::max(1.0f,ImGui::GetIO().DisplaySize.x);
    int x0 = std::max(0,(int)(mn.x * ratio));
    w = std::min(fw - x0,(int)((mx.x - mn.x) * ratio));
    h = std::min(fh,(int)((mx.y - mn.y) * ratio));
    int y0 = std::max(0,fh - (int)(mx.y * ratio));
    std::vector<uint8_t> px((size_t)(std::max(w,0)) * std::max(h,0) * 4);
    if(w <= 0 || h <= 0) return px;
    glBindFramebuffer(GL_FRAMEBUFFER,0);
    glReadBuffer(GL_BACK);
    glPixelStorei(GL_PACK_ALIGNMENT,1);
    glReadPixels(x0,y0,w,h,GL_RGBA,GL_UNSIGNED_BYTE,px.data());
    for(int r = 0; r < h / 2; r++)
    {
        std::swap_ranges(px.begin() + (long)((size_t)(r) * w * 4),px.begin() + (long)((size_t)(r + 1) * w * 4),px.begin() + (long)((size_t)(h - 1 - r) * w * 4));
    }
    for(size_t i = 3; i < px.size(); i += 4) px[i] = 255;
    return px;
}

// smaller by averaging the pixels each new pixel covers (with their fractions), so lines and text stay smooth
static std::vector<uint8_t> FHScaleDown(const std::vector<uint8_t> & px, int w, int h, int ow, int oh)
{
    if(ow == w && oh == h) return px;
    std::vector<uint8_t> out((size_t)(ow) * oh * 4);
    double sx = (double)(w) / ow, sy = (double)(h) / oh;
    for(int y = 0; y < oh; y++)
    {
        double ya = y * sy, yb = ya + sy;
        for(int x = 0; x < ow; x++)
        {
            double xa = x * sx, xb = xa + sx;
            double acc[3] = {0,0,0}, wsum = 0.0;
            for(int yy = (int)(ya); yy < std::min(h,(int)(std::ceil(yb))); yy++)
            {
                double wy = std::min(yb,(double)(yy + 1)) - std::max(ya,(double)(yy));
                for(int xx = (int)(xa); xx < std::min(w,(int)(std::ceil(xb))); xx++)
                {
                    double wgt = wy * (std::min(xb,(double)(xx + 1)) - std::max(xa,(double)(xx)));
                    const uint8_t * p = &px[((size_t)(yy) * w + xx) * 4];
                    acc[0] += wgt * p[0]; acc[1] += wgt * p[1]; acc[2] += wgt * p[2]; wsum += wgt;
                }
            }
            uint8_t * q = &out[((size_t)(y) * ow + x) * 4];
            for(int a = 0; a < 3; a++) q[a] = (uint8_t)(std::clamp(acc[a] / std::max(1e-9,wsum) + 0.5,0.0,255.0));
            q[3] = 255;
        }
    }
    return out;
}

// after the frame was drawn: the export that waits (a figure, the screen, or the next frame of an animation)
void FHShell::FinishExport()
{
    //an animation: the frame on the map now is read, written, and the next one shown
    FHAnimationState & an = FHAnimation();
    if(an.active)
    {
        auto finish = [&](bool ok, const std::string & report)
        {
            std::string err;
            bool closed = an.gif? an.gif->Close(err) : (an.video? an.video->Close(err) : true);
            an.gif.reset();
            an.video.reset();
            ok = ok && closed;
            an.active = false;
            an.done = ok? 1 : -1;
            an.last_path = an.req.path;
            an.last_report = ok? report : (report.empty()? err : report + (err.empty()? "" : ": " + err));
            if(!ok && !an.cancel)
            {
                std::error_code ec;
                std::filesystem::remove(an.req.path,ec);
            }
            Message(ok? "Animation saved" : (an.cancel? "Animation stopped" : "Animation not saved"),ok? an.req.path + " (" + report + ")" : an.last_report,ok? 1 : 2);
            if(ok) GetCommandLog().Add("ui","// animation written to " + an.req.path,1);
        };
        if(an.cancel) { finish(false,"stopped after " + std::to_string(an.written) + " frames"); return; }
        if(an.seek_first)
        {
            an.seek_first = false;
            // the view on the flow: where the frames have values, with room around it
            BoundingBox bb;
            if(an.req.fit && !an.req.history.empty() && FHFramesExtent(an.req.history,an.req.history_map,bb)) m_Window->ZoomToWGS84(bb);
            if(an.req.source == 0) SimulationSeek(an.req.times[an.frame] / 3600.0);
            else m_ArchiveFrame = (int)(an.frame);
            // the map glides to the new view and loads what it shows: the first frame is read once it has settled
            an.wait = 45;
            return;
        }
        if(an.wait > 0) { an.wait--; return; }
        int w = 0, h = 0;
        std::vector<uint8_t> px = FHReadMapPixels(m_MapMin,m_MapMax,m_GLFW,w,h);
        if(w <= 0 || h <= 0) { finish(false,"The map has no size"); return; }
        if(an.written == 0)
        {
            an.out_w = an.req.max_width > 0 && w > an.req.max_width? an.req.max_width : w;
            an.out_h = std::max(2,(int)(std::lround((double)(h) * an.out_w / w)));
            std::string ext = std::filesystem::path(an.req.path).extension().string();
            std::transform(ext.begin(),ext.end(),ext.begin(),[](unsigned char ch){ return (char)(std::tolower(ch)); });
            std::string err;
            if(ext == ".gif")
            {
                an.gif = std::make_unique<FHGifWriter>();
                if(!an.gif->Open(an.req.path,an.out_w,an.out_h,(int)(std::lround(100.0 / std::max(0.5,an.req.fps))),an.req.loop,err)) { finish(false,err); return; }
            }else
            {
                an.video = std::make_unique<FHVideoWriter>();
                an.video->ffmpeg = an.req.ffmpeg.empty()? FHAnimationFFmpeg() : an.req.ffmpeg;
                std::string fmt = ext == ".webm"? "webm" : (ext == ".mov"? "mov" : "mp4");
                if(!an.video->Open(an.req.path,an.out_w,an.out_h,an.req.fps,fmt,an.req.quality,err)) { finish(false,err); return; }
            }
        }
        std::vector<uint8_t> out = FHScaleDown(px,w,h,an.out_w,an.out_h);
        bool ok = an.gif? an.gif->AddFrame(out.data()) : an.video->AddFrame(out.data());
        if(!ok) { finish(false,"A frame could not be written"); return; }
        an.written++;
        size_t next = an.frame + (size_t)(std::max(1,an.req.every));
        if(next > an.req.last || next >= an.req.times.size())
        {
            double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - an.started).count();
            std::error_code ec;
            double kb = (double)(std::filesystem::file_size(an.req.path,ec)) / 1024.0;
            char rep[160];
            std::snprintf(rep,sizeof(rep),"%d frames, %dx%d, %.1f s at %g fps, %.0f kB, made in %.0f s",an.written,an.out_w,an.out_h,
                          an.written / std::max(0.1,an.req.fps),an.req.fps,kb,secs);
            finish(true,rep);
            return;
        }
        an.frame = next;
        if(an.req.source == 0) SimulationSeek(an.req.times[next] / 3600.0);
        else m_ArchiveFrame = (int)(next);
        // the next frame is read from the file and drawn, then read
        an.wait = 2;
        return;
    }
    if(!m_EX || m_EX->pending == 0)
    {
        return;
    }
    FHExportState & e = *m_EX;
    std::string err;
    bool ok = false;
    if(e.pending == 1)
    {
        //the texts of the figure in the sizes it uses: their letters go to the font texture with the next frame
        FHFigure fig;
        if(BuildFigure(e.fig,fig))
        {
            for(const FHFigPart & p : fig.parts)
            {
                if(p.kind == FHFigPart::Text)
                {
                    ImFont * f = FHUI::Font(p.bold? FHUI::FontBold : FHUI::FontRegular);
                    f->CalcTextSizeA(p.size,FLT_MAX,0.0f,p.text.c_str());
                }
            }
        }
        e.pending = 4;
        return;
    }else if(e.pending == 4)
    {
        ok = ExportFigure(e.fig,e.pending_path,err);
        e.pending = 0;
    }else if(e.pending == 2)
    {
        //the panels are hidden in this frame, the next one is read
        e.pending = 3;
        return;
    }else if(e.pending == 3)
    {
        e.pending = 0;
        int fw = 0, fh = 0;
        glfwGetFramebufferSize(m_GLFW,&fw,&fh);
        float ratio = (float)(fw)/std::max(1.0f,ImGui::GetIO().DisplaySize.x);
        int x0 = 0, y0 = 0, w = fw, h = fh;
        if(e.screen_part == 0)
        {
            x0 = (int)(m_MapMin.x * ratio);
            w = (int)((m_MapMax.x - m_MapMin.x) * ratio);
            h = (int)((m_MapMax.y - m_MapMin.y) * ratio);
            y0 = fh - (int)(m_MapMax.y * ratio);
        }
        std::vector<uint8_t> px((size_t)(w) * h * 4);
        glBindFramebuffer(GL_FRAMEBUFFER,0);
        glReadBuffer(GL_BACK);
        glPixelStorei(GL_PACK_ALIGNMENT,1);
        glReadPixels(x0,y0,w,h,GL_RGBA,GL_UNSIGNED_BYTE,px.data());
        for(int r = 0; r < h/2; r++)
        {
            std::swap_ranges(px.begin() + (size_t)(r) * w * 4,px.begin() + (size_t)(r + 1) * w * 4,px.begin() + (size_t)(h - 1 - r) * w * 4);
        }
        for(size_t i = 0; i < px.size(); i += 4) px[i + 3] = 255;
        std::string ext = std::filesystem::path(e.pending_path).extension().string();
        std::transform(ext.begin(),ext.end(),ext.begin(),[](unsigned char c){ return (char)(std::tolower(c)); });
        if(ext == ".pdf" || ext == ".svg")
        {
            FHFigure fig;
            fig.w = w;
            fig.h = h;
            fig.iw = w;
            fig.ih = h;
            fig.image = px;
            fig.ia = ImVec2(0,0);
            fig.ib = ImVec2((float)(w),(float)(h));
            ok = ext == ".svg"? FHWriteFigureSVG(e.pending_path,fig,"Map",err) : FHWriteFigurePDF(e.pending_path,fig,"Map",err);
        }else
        {
            ok = FHWriteImage(e.pending_path,w,h,px,e.quality,err);
        }
    }
    e.done = ok? 1 : -1;
    e.status = ok? "Saved " + e.pending_path : err;
    Message(ok? "Map exported" : "Not exported",ok? e.pending_path : err,ok? 1 : 2);
    if(ok)
    {
        GetCommandLog().Add("ui","// map exported to " + e.pending_path,1);
    }
}

int FHShell::ExportDone() const
{
    return m_EX? m_EX->done.load() : 0;
}

bool FHShell::ExportHidesPanels() const
{
    return FHAnimation().active || (m_EX && (m_EX->pending == 2 || m_EX->pending == 3) && m_EX->screen_part == 0);
}

void FHShell::RequestExport(int mode, const std::string & path)
{
    FHExportState & e = EX();
    e.pending_path = path;
    e.done = 0;
    e.pending = mode == 0? 2 : 1;
}

void FHShell::DrawExport()
{
    FHExportState & e = EX();
    const FHUI::Palette & c = FHUI::Colors();
    float s = FHUI::Scale();
    //an animation that is being written: the title and time on the map (they are part of the frames), and over the status
    //bar (not part of them) how far it is, Esc stops it
    FHAnimationState & an = FHAnimation();
    if(an.active)
    {
        ImDrawList * fg = ImGui::GetForegroundDrawList();
        if(an.req.stamp && an.frame < an.req.times.size())
        {
            std::string t = FHAnimationTimeText(an.req.times[an.frame] - an.req.times.front());
            ImFont * fb = FHUI::Font(FHUI::FontBold);
            ImFont * ft = FHUI::Font(FHUI::FontTitle);
            float tsz = ImGui::GetFontSize() * 1.75f, hsz = ImGui::GetFontSize() * 1.0f;
            ImVec2 st = ft->CalcTextSizeA(tsz,FLT_MAX,0.0f,t.c_str());
            ImVec2 sh = an.req.title.empty()? ImVec2(0,0) : fb->CalcTextSizeA(hsz,FLT_MAX,0.0f,an.req.title.c_str());
            float pad = 10.0f * s;
            ImVec2 p0(m_MapMin.x + 14.0f * s,m_MapMin.y + 14.0f * s);
            ImVec2 p1(p0.x + std::max(st.x,sh.x) + 2.0f * pad,p0.y + st.y + (sh.y > 0? sh.y + 2.0f * s : 0.0f) + 2.0f * pad - 2.0f * s);
            fg->AddRectFilled(p0,p1,IM_COL32(255,255,255,225),10.0f * s);
            fg->AddRect(p0,p1,IM_COL32(0,0,0,30),10.0f * s);
            float y = p0.y + pad - 1.0f * s;
            if(sh.y > 0)
            {
                fg->AddText(fb,hsz,ImVec2(p0.x + pad,y),IM_COL32(70,74,82,255),an.req.title.c_str());
                y += sh.y + 2.0f * s;
            }
            fg->AddText(ft,tsz,ImVec2(p0.x + pad,y),IM_COL32(20,22,26,255),t.c_str());
        }
        {
            char b[160];
            int total = an.req.last >= an.req.first? (int)((an.req.last - an.req.first) / (size_t)(std::max(1,an.req.every))) + 1 : 0;
            std::snprintf(b,sizeof(b),ICON_LC_CIRCLE "  Recording the animation: frame %d of %d  \xc2\xb7  Esc stops",an.written + 1,total);
            ImVec2 ts = ImGui::CalcTextSize(b);
            ImVec2 vp = ImGui::GetIO().DisplaySize;
            ImVec2 q0(vp.x * 0.5f - ts.x * 0.5f - 12.0f * s,vp.y - ts.y - 8.0f * s);
            fg->AddRectFilled(q0,ImVec2(q0.x + ts.x + 24.0f * s,vp.y - 2.0f * s),ImGui::GetColorU32(c.error),8.0f * s);
            fg->AddText(ImVec2(q0.x + 12.0f * s,q0.y + 3.0f * s),IM_COL32(255,255,255,255),b);
        }
        if(ImGui::IsKeyPressed(ImGuiKey_Escape,false)) an.cancel = true;
    }
    if(e.open)
    {
        ImGui::OpenPopup("Export the map");
        e.open = false;
    }
    ImGui::SetNextWindowSize(FHUI::FitScreen(ImVec2(560.0f * s,0.0f)),ImGuiCond_Always);
    FHUI::CenterNextWindow();
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(20.0f * s,16.0f * s));
    if(!ImGui::BeginPopupModal("Export the map",nullptr,ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings))
    {
        ImGui::PopStyleVar();
        return;
    }
    if(ImGui::RadioButton("As on the screen",e.mode == 0)) e.mode = 0;
    ImGui::SameLine();
    if(ImGui::RadioButton("Figure for print (a raster layer, axes, color bar, projections)",e.mode == 1)) e.mode = 1;
    ImGui::Separator();
    auto label = [&](const char * t){ ImGui::Spacing(); ImGui::PushFont(FHUI::Font(FHUI::FontSmall)); ImGui::TextColored(c.text_secondary,"%s",t); ImGui::PopFont(); ImGui::SetNextItemWidth(-1); };
    if(e.mode == 0)
    {
        if(ImGui::RadioButton("The map (with the legend, without the panels)",e.screen_part == 0)) e.screen_part = 0;
        if(ImGui::RadioButton("The whole window",e.screen_part == 1)) e.screen_part = 1;
    }else
    {
        label("Raster layer");
        if(ImGui::BeginCombo("##flayer",e.fig.layer.empty()? "(choose)" : e.fig.layer.c_str()))
        {
            for(const std::shared_ptr<UILayer> & l : m_Window->Layers())
            {
                if(l && dynamic_cast<MapRasterLayer *>(l.get()) != nullptr && ImGui::Selectable(l->GetName().c_str(),l->GetName() == e.fig.layer))
                {
                    e.fig.layer = l->GetName();
                }
            }
            ImGui::EndCombo();
        }
        label("Vector layers on it");
        std::string vs;
        for(const std::string & v : e.fig.vectors) vs += (vs.empty()? "" : ", ") + v;
        if(ImGui::BeginCombo("##fvec",vs.empty()? "(none)" : vs.c_str()))
        {
            for(const std::shared_ptr<UILayer> & l : m_Window->Layers())
            {
                if(!l || dynamic_cast<MapVectorLayer *>(l.get()) == nullptr) continue;
                auto it = std::find(e.fig.vectors.begin(),e.fig.vectors.end(),l->GetName());
                bool on = it != e.fig.vectors.end();
                if(ImGui::Selectable(l->GetName().c_str(),on,ImGuiSelectableFlags_NoAutoClosePopups))
                {
                    if(on) e.fig.vectors.erase(it);
                    else e.fig.vectors.push_back(l->GetName());
                }
            }
            ImGui::EndCombo();
        }
        label("Projection");
        static const char * projs[] = {"Coordinates of the layer","The map view (web mercator)","World: plate carr\xC3\xA9""e (longitude, latitude)","World: Mollweide (equal area)","World: Robinson","World: Eckert IV (equal area)"};
        ImGui::Combo("##fproj",&e.proj,projs,6);
        e.fig.proj = (FHFigProj)(e.proj);
        label("Title");
        ImGui::InputText("##ftitle",&e.fig.title);
        label("Subtitle");
        ImGui::InputText("##fsub",&e.fig.subtitle);
        label("Label of the color bar (empty: the name of the layer)");
        ImGui::InputText("##flab",&e.fig.legend_label);
        label("Caption (source, date, ...)");
        ImGui::InputText("##fcap",&e.fig.caption);
        ImGui::Spacing();
        ImGui::Checkbox("Grid",&e.fig.grid);
        ImGui::SameLine();
        ImGui::Checkbox("Color bar",&e.fig.colorbar);
        ImGui::SameLine();
        ImGui::Checkbox("North",&e.fig.north);
        ImGui::SameLine();
        ImGui::Checkbox("Scale bar",&e.fig.scalebar);
        ImGui::SameLine();
        ImGui::Checkbox("Frame",&e.fig.frame);
        float hw = (ImGui::GetContentRegionAvail().x - 8.0f * s) * 0.5f;
        label("Width (pixels) and size of the texts");
        ImGui::SetNextItemWidth(hw);
        ImGui::InputInt("##fw",&e.fig.width,100,500);
        e.fig.width = std::max(400,std::min(12000,e.fig.width));
        ImGui::SameLine(0,8.0f * s);
        ImGui::SetNextItemWidth(hw);
        ImGui::SliderFloat("##ffont",&e.fig.font,0.6f,2.0f,"text %.1f x");
    }
    label("File (.png, .jpg, .bmp, .tga, .pdf or .svg)");
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 96.0f * s);
    ImGui::InputText("##fpath",&e.path);
    ImGui::SameLine();
    if(FHUI::SecondaryButton("Browse...",ImVec2(88.0f * s,0)))
    {
        m_FilePicker.on_confirm = [this](const std::string & p){ EX().path = p; };
        std::filesystem::path cur(e.path);
        m_FilePicker.OpenPicker(FHFileBrowser::Mode::SaveFile,"Export to",cur.parent_path().string(),cur.filename().string(),{{".png","PNG image"},{".jpg","JPEG image"},{".pdf","PDF document"},{".svg","SVG drawing"},{".bmp","Bitmap"},{".tga","TGA"},{"","All files"}});
    }
    m_FilePicker.DrawModal();
    if(!e.status.empty())
    {
        ImGui::PushTextWrapPos(0);
        ImGui::TextColored(e.done < 0? c.error : c.text_secondary,"%s",e.status.c_str());
        ImGui::PopTextWrapPos();
    }
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();
    float bw = 110.0f * s;
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - bw * 2.0f - 8.0f * s);
    if(FHUI::SecondaryButton("Close",ImVec2(bw,0)))
    {
        ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine(0,8.0f * s);
    bool can = !e.path.empty() && (e.mode == 0 || !e.fig.layer.empty());
    ImGui::BeginDisabled(!can);
    if(FHUI::PrimaryButton(ICON_LC_DOWNLOAD "  Export",ImVec2(bw,0)))
    {
        //as a line of script (repeatable)
        std::string opts;
        if(e.mode == 0)
        {
            opts = std::string("screen=") + (e.screen_part == 0? "map" : "window");
        }else
        {
            static const char * pn[] = {"data","view","platecarree","mollweide","robinson","eckert4"};
            std::string vs;
            for(const std::string & v : e.fig.vectors) vs += (vs.empty()? "" : ",") + v;
            opts = "layer=" + e.fig.layer + "; projection=" + pn[e.proj] + "; width=" + std::to_string(e.fig.width) +
                   (e.fig.title.empty()? "" : "; title=" + e.fig.title) + (e.fig.subtitle.empty()? "" : "; subtitle=" + e.fig.subtitle) +
                   (e.fig.legend_label.empty()? "" : "; label=" + e.fig.legend_label) + (e.fig.caption.empty()? "" : "; caption=" + e.fig.caption) +
                   (vs.empty()? "" : "; vectors=" + vs) + (e.fig.grid? "" : "; grid=false") + (e.fig.colorbar? "" : "; colorbar=false") +
                   (e.fig.north? "" : "; north=false") + (e.fig.scalebar? "" : "; scalebar=false") + (e.fig.frame? "" : "; frame=false");
            char b[32];
            std::snprintf(b,sizeof(b),"; font=%.2f",e.fig.font);
            opts += b;
        }
        m_Window->Command("MapExport(" + ScriptQuote(e.path) + ", " + ScriptQuote(opts) + ")");
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndDisabled();
    ImGui::EndPopup();
    ImGui::PopStyleVar();
}

// the options of MapExport (name=value; ...)
bool FHShell::ExportFromScript(const std::string & path, const std::string & options, std::string & err)
{
    FHExportState & e = EX();
    std::map<std::string,std::string> kv;
    std::stringstream ss(options);
    std::string part;
    while(std::getline(ss,part,';'))
    {
        size_t eq = part.find('=');
        if(eq == std::string::npos) continue;
        auto trim = [](std::string t){ size_t a = t.find_first_not_of(" \t"), b = t.find_last_not_of(" \t"); return a == std::string::npos? std::string() : t.substr(a,b - a + 1); };
        std::string k = trim(part.substr(0,eq)), v = trim(part.substr(eq + 1));
        std::transform(k.begin(),k.end(),k.begin(),[](unsigned char ch){ return (char)(std::tolower(ch)); });
        kv[k] = v;
    }
    auto flag = [&](const char * k, bool def){ auto it = kv.find(k); if(it == kv.end()) return def; std::string v = it->second; return !(v == "false" || v == "0" || v == "no"); };
    if(kv.count("screen"))
    {
        e.screen_part = kv["screen"] == "window"? 1 : 0;
        RequestExport(0,path);
        return true;
    }
    FHFigureOptions o;
    o.layer = kv["layer"];
    std::string pr = kv["projection"];
    std::transform(pr.begin(),pr.end(),pr.begin(),[](unsigned char ch){ return (char)(std::tolower(ch)); });
    o.proj = pr == "view"? FHFigProj::View : (pr == "platecarree" || pr == "plate carree" || pr == "equirectangular" || pr == "lonlat"? FHFigProj::PlateCarree : (pr == "mollweide"? FHFigProj::Mollweide : (pr == "robinson"? FHFigProj::Robinson : (pr == "eckert4" || pr == "eckertiv" || pr == "eckert"? FHFigProj::EckertIV : FHFigProj::Data))));
    o.title = kv["title"];
    o.subtitle = kv["subtitle"];
    o.caption = kv["caption"];
    o.legend_label = kv["label"];
    // numbers that are not numbers keep their defaults
    int wh = 0;
    if(kv.count("width") && TryParseNumber(kv["width"],wh)) o.width = std::max(400,std::min(12000,wh));
    if(kv.count("height") && TryParseNumber(kv["height"],wh)) o.height = std::max(0,std::min(12000,wh));
    if(kv.count("font")) TryParseNumber(kv["font"],o.font);
    if(kv.count("min")) TryParseNumber(kv["min"],o.range_min);
    if(kv.count("max")) TryParseNumber(kv["max"],o.range_max);
    if(kv.count("vectors"))
    {
        std::stringstream vs(kv["vectors"]);
        std::string v;
        while(std::getline(vs,v,',')) if(!v.empty()) o.vectors.push_back(v);
    }
    o.grid = flag("grid",true);
    o.colorbar = flag("colorbar",true);
    o.north = flag("north",true);
    o.scalebar = flag("scalebar",true);
    o.frame = flag("frame",true);
    if(o.layer.empty())
    {
        err = "MapExport needs layer=<name of a raster layer> (or screen=map)";
        return false;
    }
    e.fig = o;
    RequestExport(1,path);
    return true;
}

#endif
