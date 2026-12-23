#include "../../common/defines.h"
#include "../../geospatial/genericcrs.h"

#if FF_HAS_VISUAL

/*
 * Tools of the layers of the map
 *  - the menu of a layer (right click, or the dots of its row): style, copy and apply a style, a second layer of the
 *    same data, information (source, size, resolution, coordinate system, extent), export, edit, profile
 *  - the profile along a line that is drawn on the map: the values of a layer, or (with a live simulation) the water
 *    height, velocity and discharge along the line at a time, and the discharge through the line in time
 *  - editing of rasters with brushes (paint, add, subtract, blur, smooth, drag, erase, fill), with undo, written to the
 *    file with GDAL; only the cells under the brush are touched, so it stays quick on large rasters
 *  - editing of vectors: select, move vertices, add points, lines and polygons, remove, attributes
 */

#include "../../util/platform/fhclipboard.h"
#include "../../util/platform/openexternal.h"
#include "fhshell.h"
#include "fhui.h"
#include "fhshortcuts.h"
#include "../layers/geo/mapvectorlayer.h"
#include "../layers/geo/maprasterlayer.h"
#include "../layers/geo/fhimagelayer.h"
#include "../../geospatial/shape/shapefile.h"
#include <cmath>
#include <cfloat>
#include <array>
#include <cstring>
#include <algorithm>
#include <sstream>
#include <fstream>
#include <thread>
#include <filesystem>
#include "implot.h"
#include "misc/cpp/imgui_stdlib.h"
#include "../windowmanager.h"
#include "../uicommands.h"
#include "../uiscripthost.h"
#include "../fhdatasources.h"
#include "fhchart.h"
#include "../../util/platform/generalsettingsmanager.h"
#include "../../util/platform/filedialog.h"
#include "../../geospatial/geocoordtransform.h"
#include "../../io/iogdal.h"
#include "../../io/iogdalshape.h"
#include "../../common/threading/background.h"

// --- state --------------------------------------------------------------------------------------------------------------

// the cells of a raster that a stroke of a brush changed: the values before (for undo) and after (for redo)
struct FHEditPatch
{
    int r0 = 0, c0 = 0, r1 = -1, c1 = -1;      // rows and columns, inclusive (empty when r1 < r0)
    std::vector<float> before, after;
    std::vector<float> weight;                 // of the stroke that is drawn (the largest weight of the brush so far)
    GeoMapf * map = nullptr;                    // of the other bands of an image (extra): their map
    std::vector<FHEditPatch> extra;            // the same stroke in the other bands of an image
    int Rows() const { return r1 - r0 + 1; }
    int Cols() const { return c1 - c0 + 1; }
    bool Empty() const { return r1 < r0 || c1 < c0; }
    size_t Bytes() const
    {
        size_t b = (before.size() + after.size()) * sizeof(float);
        for(const FHEditPatch & e : extra) b += e.Bytes();
        return b;
    }
};

enum class FHBrush { Paint = 0, Add, Subtract, Smooth, Blur, Drag, Erase, Fill, Pick, Magic };

struct FHLayerTools
{
    // menu, information, style
    std::string menu_layer;
    bool info_open = false;
    std::string info_layer;
    bool has_style = false;
    std::shared_ptr<MapLayerStyle> style;
    std::string style_from;
    int style_kind = 0;                  // of what kind of layer: 1 raster, 2 vector, 3 image

    // profile
    bool profile_on = false;
    bool profile_drawing = false;
    std::vector<std::pair<double,double>> profile_pts;      // longitude and latitude
    std::string profile_layer;                              // empty: the simulation (when there is one)
    bool profile_sim = false;
    int profile_tab = 0;                                    // simulation: along the line, through the line
    size_t profile_version = 0;                             // of what the charts were made
    double profile_time = -1.0;
    size_t profile_count = (size_t)(-1);
    std::string profile_made_for;
    FHChart chart_along, chart_through;
    std::string profile_note;
    bool profile_busy = false;
    float profile_height = 300.0f;
    double profile_hover = std::nan("");                    // the distance (m) under the mouse in the chart: a point on the map
    double profile_map_d = std::nan("");                    // the distance (m) of the mouse on the map near the line: a marker in the chart

    // raster editing
    std::string edit_layer;
    FHBrush brush = FHBrush::Paint;
    float radius = 4.0f;                 // cells
    float strength = 1.0f;
    float value = 1.0f;
    bool soft = true;
    bool over_nodata = false;
    bool paint_mv = false;               // the paint brush sets cells to no data (missing value)
    bool stroke_on = false;
    double last_r = 0.0, last_c = 0.0;   // cell position of the last stamp of the stroke
    FHEditPatch stroke;
    std::vector<FHEditPatch> undo, redo;
    bool edit_dirty = false;
    bool edit_confirm_save = false;
    size_t edit_strokes = 0;
    // all the bands of an image (red, green, blue, alpha): the brushes on every band, a color as the value
    std::string edit_image;              // the image layer (empty: one band)
    std::shared_ptr<UILayer> edit_helper; // the band layer made to edit an image (hidden, removed when editing ends)
    std::vector<GeoMapf *> edit_bands;    // its bands in order; the edited map is band edit_band
    int edit_band = 0;
    bool all_bands = true;
    bool image_bytes = false;            // colors from 0 to 255
    std::vector<float> values;           // the value of the brush in every band
    std::vector<FHEditPatch> band_strokes;
    // magic select: the cells like the clicked one (within the tolerance), connected to it or anywhere
    float tolerance = 10.0f;
    bool contiguous = true;
    bool magic_global = false;
    bool magic_ask = false;              // the question before a global selection of a large grid
    int ask_r = -1, ask_c = -1;
    int sel_r0 = 0, sel_c0 = 0, sel_r1 = -1, sel_c1 = -1;
    std::vector<char> sel;               // the selected cells of the rectangle
    size_t sel_count = 0;

    // vector editing
    std::string vedit_layer;
    int vtool = 0;                       // select, move vertices, add point, add line, add polygon
    Feature * vsel = nullptr;
    double * vdrag_x = nullptr;
    double * vdrag_y = nullptr;
    std::vector<std::pair<double,double>> vnew;      // coordinates of the layer
    bool vedit_dirty = false;
    std::vector<std::shared_ptr<ShapeFile>> vundo;
};

FHLayerTools & FHShell::LT()
{
    if(!m_LT)
    {
        m_LT = std::make_shared<FHLayerTools>();
    }
    return *m_LT;
}

std::shared_ptr<UILayer> FHShell::EditHelperLayer()
{
    return m_LT? m_LT->edit_helper : nullptr;
}

void FHShell::LayerToolsRenamed(const std::string & old_name, const std::string & new_name)
{
    FHLayerTools & t = LT();
    if(t.edit_layer == old_name) t.edit_layer = new_name;
    if(t.edit_image == old_name) t.edit_image = new_name;
    if(t.vedit_layer == old_name) t.vedit_layer = new_name;
    if(t.info_layer == old_name) t.info_layer = new_name;
    if(t.profile_layer == old_name) t.profile_layer = new_name;
    if(t.style_from == old_name) t.style_from = new_name;
}

void FHShell::StartRenameLayer(const std::shared_ptr<UILayer> & l)
{
    if(!l) return;
    m_ShowLayers = true;
    m_SelectedLayerUID = l->GetUID();
    m_ScrollToLayer = l->GetUID();
    m_RenameLayerUID = l->GetUID();
    std::snprintf(m_RenameBuf,sizeof(m_RenameBuf),"%s",l->GetName().c_str());
    m_RenameFrames = 3;
}

// --- helpers ------------------------------------------------------------------------------------------------------------

static std::shared_ptr<UILayer> FHLayerNamed(FFUIWindow * w, const std::string & name)
{
    for(const std::shared_ptr<UILayer> & l : w->Layers())
    {
        if(l && l->GetName() == name)
        {
            return l;
        }
    }
    return nullptr;
}

static MapRasterLayer * FHRasterOf(const std::shared_ptr<UILayer> & l)
{
    MapRasterLayer * r = l? dynamic_cast<MapRasterLayer *>(l.get()) : nullptr;
    return (r != nullptr && r->m_RasterDataProvider)? r : nullptr;
}

static MapVectorLayer * FHVectorOf(const std::shared_ptr<UILayer> & l)
{
    MapVectorLayer * v = l? dynamic_cast<MapVectorLayer *>(l.get()) : nullptr;
    return (v != nullptr && v->m_VectorDataProvider)? v : nullptr;
}

static double FHGroundDistance(double lon0, double lat0, double lon1, double lat1)
{
    const double r = 6371008.8, d2r = M_PI/180.0;
    double dlat = (lat1 - lat0) * d2r, dlon = (lon1 - lon0) * d2r;
    double a = std::sin(dlat * 0.5) * std::sin(dlat * 0.5) + std::cos(lat0 * d2r) * std::cos(lat1 * d2r) * std::sin(dlon * 0.5) * std::sin(dlon * 0.5);
    return 2.0 * r * std::asin(std::min(1.0,std::sqrt(a)));
}

static std::string FHLengthText(double m)
{
    char b[64];
    if(m >= 10000.0) std::snprintf(b,sizeof(b),"%.1f km",m/1000.0);
    else if(m >= 1000.0) std::snprintf(b,sizeof(b),"%.2f km",m/1000.0);
    else std::snprintf(b,sizeof(b),"%.0f m",m);
    return b;
}

// the value of a map at a point of its coordinates, between the centers of the cells (NaN outside and at no data)
static double FHSampleMap(GeoMapf * m, double x, double y)
{
    if(m == nullptr)
    {
        return std::nan("");
    }
    double fc = (x - m->west())/m->cellSizeX() - 0.5;
    double fr = (y - m->north())/m->cellSizeY() - 0.5;
    int rows = m->nrRows(), cols = m->nrCols();
    if(fc < -0.5 || fr < -0.5 || fc > cols - 0.5 || fr > rows - 0.5)
    {
        return std::nan("");
    }
    int c0 = std::max(0,std::min(cols - 1,(int)(std::floor(fc))));
    int r0 = std::max(0,std::min(rows - 1,(int)(std::floor(fr))));
    int c1 = std::min(cols - 1,c0 + 1), r1 = std::min(rows - 1,r0 + 1);
    double tx = std::max(0.0,std::min(1.0,fc - c0)), ty = std::max(0.0,std::min(1.0,fr - r0));
    double v[4] = {m->data[r0][c0],m->data[r0][c1],m->data[r1][c0],m->data[r1][c1]};
    double w[4] = {(1 - tx) * (1 - ty),tx * (1 - ty),(1 - tx) * ty,tx * ty};
    float fv[4] = {m->data[r0][c0],m->data[r0][c1],m->data[r1][c0],m->data[r1][c1]};
    double sum = 0.0, ws = 0.0;
    for(int i = 0; i < 4; i++)
    {
        if(!pcr::isMV(fv[i]) && std::isfinite(v[i]))
        {
            sum += v[i] * w[i];
            ws += w[i];
        }
    }
    return ws > 1e-9? sum/ws : std::nan("");
}

// the transformation between a layer and longitude/latitude, made once per layer: making one takes milliseconds, and the
// tools on the map (brush outlines, selections, profiles) transform hundreds of points every frame
static std::shared_ptr<GeoCoordTransformer> FHLayerTransformer(MapGeoLayer * g, size_t uid, bool to_layer)
{
    // by layer and its coordinate system: a large layer gets its coordinate system when its file is open
    static std::map<std::tuple<size_t,bool,std::string>,std::shared_ptr<GeoCoordTransformer>> cache;
    auto key = std::make_tuple(uid,to_layer,g->GetProjection().GetWKT());
    auto it = cache.find(key);
    if(it != cache.end())
    {
        return it->second;
    }
    if(cache.size() > 256)
    {
        cache.clear();
    }
    static GeoProjection wgs84 = GeoProjection::GetFromEPSG(4326);
    std::shared_ptr<GeoCoordTransformer> tr = to_layer? GeoCoordTransformer::GetCoordTransformerSP(wgs84,g->GetProjection()) :
                                                        GeoCoordTransformer::GetCoordTransformerSP(g->GetProjection(),wgs84);
    cache[key] = tr;
    return tr;
}

// a layer without a coordinate system (a photo, a scan, an image of pixels): it is drawn in the coordinates of the map,
// so its coordinates are those of the map
static bool FHLayerHasNoCrs(MapGeoLayer * g)
{
    GeoProjection p = g->GetProjection();
    return !p.IsValid() || p.IsGeneric() || p.GetWKT().empty();
}

bool FHShell::LonLatToLayer(const std::shared_ptr<UILayer> & l, double lon, double lat, double & x, double & y)
{
    MapGeoLayer * g = l? dynamic_cast<MapGeoLayer *>(l.get()) : nullptr;
    x = lon;
    y = lat;
    if(g == nullptr)
    {
        return false;
    }
    if(FHLayerHasNoCrs(g))
    {
        return m_Window->WGS84ToMap(lon,lat,x,y);
    }
    std::shared_ptr<GeoCoordTransformer> tr = FHLayerTransformer(g,l->GetUID(),true);
    if(tr != nullptr)
    {
        tr->Transform(1,&x,&y);
    }
    return std::isfinite(x) && std::isfinite(y) && std::fabs(x) < 1e30 && std::fabs(y) < 1e30;
}

bool FHShell::ViewInLayer(const std::shared_ptr<UILayer> & l, double & x0, double & y0, double & x1, double & y1)
{
    BoundingBox v;
    if(!m_Window->GetViewRegionWGS84(v))
    {
        return false;
    }
    // the edges sampled: a straight edge in longitude and latitude is curved in the coordinates of the layer
    fhvec::Box b;
    for(int i = 0; i <= 4; i++)
    {
        for(int j = 0; j <= 4; j++)
        {
            if(i != 0 && i != 4 && j != 0 && j != 4) continue;
            double x, y;
            if(LonLatToLayer(l,v.GetMinX() + 0.25 * i * (v.GetMaxX() - v.GetMinX()),v.GetMinY() + 0.25 * j * (v.GetMaxY() - v.GetMinY()),x,y)) b.Add(x,y);
        }
    }
    if(!b.Valid())
    {
        return false;
    }
    x0 = b.minx; y0 = b.miny; x1 = b.maxx; y1 = b.maxy;
    return true;
}

bool FHShell::LayerToLonLat(const std::shared_ptr<UILayer> & l, double x, double y, double & lon, double & lat)
{
    MapGeoLayer * g = l? dynamic_cast<MapGeoLayer *>(l.get()) : nullptr;
    lon = x;
    lat = y;
    if(g == nullptr)
    {
        return false;
    }
    if(FHLayerHasNoCrs(g))
    {
        return m_Window->MapToWGS84(x,y,lon,lat);
    }
    std::shared_ptr<GeoCoordTransformer> tr = FHLayerTransformer(g,l->GetUID(),false);
    if(tr != nullptr)
    {
        tr->Transform(1,&lon,&lat);
    }
    return std::isfinite(lon) && std::isfinite(lat) && std::fabs(lon) < 1e30 && std::fabs(lat) < 1e30;
}

void FHShell::StartMapTool(MapTool tool)
{
    StopMapTool();
    m_MapTool = tool;
    // an area is dragged; the others are clicks, between which the map can be dragged as always
    m_Window->GetMapWidget()->SetLeftDragBlocked(tool == MapTool::DrawArea);
}

void FHShell::StopMapTool()
{
    m_MapTool = MapTool::Navigate;
    m_Dragging = false;
    m_Window->GetMapWidget()->SetLeftDragBlocked(false);
}

// --- menu of a layer ----------------------------------------------------------------------------------------------------

void FHShell::DuplicateLayer(const std::shared_ptr<UILayer> & l)
{
    if(!l)
    {
        return;
    }
    std::string base = l->GetName() + " copy";
    std::string name = base;
    for(int k = 2; FHLayerNamed(m_Window,name) != nullptr && k < 100; k++)
    {
        name = base + " " + std::to_string(k);
    }
    std::shared_ptr<UILayer> n;
    if(MapRasterLayer * r = FHRasterOf(l))
    {
        if(r->m_RasterDataProvider->IsMemoryMap())
        {
            std::vector<GeoMapf *> maps = r->m_RasterDataProvider->CopyMapListAtTime(0);
            if(maps.size() == 1 && maps[0] != nullptr)
            {
                n = std::make_shared<MapRasterLayer>(*maps[0]);
            }else if(maps.size() >= 2 && maps[0] != nullptr && maps[1] != nullptr && r->GetStyleRP()->m_IsRasterDualVector)
            {
                n = std::make_shared<MapRasterLayer>(*maps[0],*maps[1]);
            }
            for(GeoMapf * m : maps) delete m;
        }else if(!r->m_RasterDataProvider->GetFiles().empty())
        {
            //the same file again: its own colors, nothing is copied
            n = std::make_shared<MapRasterLayer>(new RasterDataProvider(r->m_RasterDataProvider->GetFiles()));
            n->SetFileNames(r->m_RasterDataProvider->GetFiles());
        }
    }else if(MapVectorLayer * v = FHVectorOf(l))
    {
        if(v->IsLarge())
        {
            // a large file: the same file again, its display cache is shared
            const std::string & path = v->m_VectorDataProvider->GetLarge()->Path();
            n = std::make_shared<MapVectorLayer>(std::make_shared<fhvec::LargeVector>(path));
            n->SetFileNames({path});
        }else if(ShapeFile * sf = v->m_VectorDataProvider->GetShapeFile(0))
        {
            n = std::make_shared<MapVectorLayer>(sf->GetCopy());
        }
    }
    if(!n)
    {
        Message("Duplicate","This kind of layer can not be duplicated",2);
        return;
    }
    n->SetName(name);
    //the same style, the kind of drawing stays that of the new layer
    MapLayerStyle keep = *n->GetStyleRP();
    *n->GetStyleRP() = *l->GetStyleRP();
    n->GetStyleRP()->m_IsRasterDualVector = keep.m_IsRasterDualVector;
    m_Window->AddLayer(n);
    Message("Layer duplicated",name,1);
}

static std::vector<std::shared_ptr<DataItem>> FHImageBands(FFUIWindow * w, const std::string & layer);
static bool FHWriteImage(std::vector<GeoMapf *> bands, const std::string & file, std::string & err);

void FHShell::DrawLayerMenu(const std::shared_ptr<UILayer> & l)
{
    if(!l)
    {
        return;
    }
    FHLayerTools & t = LT();
    const FHUI::Palette & c = FHUI::Colors();
    std::string name = l->GetName();
    MapRasterLayer * ras = FHRasterOf(l);
    MapVectorLayer * vec = FHVectorOf(l);
    bool image = dynamic_cast<FHImageLayer *>(l.get()) != nullptr;
    bool live = l == m_Window->m_LiveLayer || l == m_Window->m_LiveVectorLayer;
    FFUIWindow::CogLayer menu_cog;
    bool cog = m_Window->GetCogLayer(name,menu_cog);
    bool tiles = m_Window->m_TileLayers.count(l->GetUID()) > 0;
    // the kind of the layer, for the style that can be copied onto it
    auto kind_of = [](UILayer * x) -> int
    {
        if(x == nullptr || x->GetStyleRP() == nullptr) return 0;
        if(dynamic_cast<FHImageLayer *>(x) != nullptr || x->GetStyleRP()->m_IsRGB) return 3;
        std::string tn = x->GetTypeName();
        if(tn.find("vector") != std::string::npos || tn.find("shape") != std::string::npos) return 2;
        return dynamic_cast<MapRasterLayer *>(x) != nullptr? 1 : 0;
    };
    int kind = kind_of(l.get());
    if(cog) kind = 1;
    std::string file = m_Window->LayerFile(l);

    ImGui::TextColored(c.text_secondary,"%s",name.c_str());
    ImGui::Separator();
    if(ImGui::MenuItem(ICON_LC_WRENCH "  Tools for this data...",FHShortcutKeys("search")))
    {
        // the command palette with the tools that take the data of this layer
        OpenPalette(name);
    }
    // on this layer itself, also when another layer has the same name; the history gets the line of a script
    auto done = [](const std::string & line){ size_t id = GetCommandLog().Add("ui",line); GetCommandLog().Finish(id,true); };
    if(ImGui::BeginMenu(ICON_LC_COLUMNS_2 "  Compare with"))
    {
        // this layer is B, the one chosen A: swipe, or the live difference of two rasters
        for(const std::shared_ptr<UILayer> & o : m_Window->Layers())
        {
            if(!o || o == l || o == m_Window->m_BaseLayer || o->GetName().empty()) continue;
            if(ImGui::MenuItem(o->GetName().c_str()))
            {
                bool rasters = ras != nullptr && FHRasterOf(o) != nullptr;
                StartCompare(o->GetName(),name,rasters? FHCMP_DIFF : FHCMP_SWIPE,name);
            }
        }
        ImGui::EndMenu();
    }
    if(ImGui::MenuItem(ICON_LC_SCAN "  Zoom to layer"))
    {
        m_Window->ZoomToLayer(l);
        done("MapZoomToLayer(" + ScriptQuote(name) + ")");
    }
    bool vis = l->IsActive();
    if(ImGui::MenuItem(vis? ICON_LC_EYE_OFF "  Hide" : ICON_LC_EYE "  Show"))
    {
        l->SetActive(!vis);
        done("MapLayerVisible(" + ScriptQuote(name) + ", " + (vis? "false" : "true") + ")");
    }
    if(ImGui::MenuItem(ICON_LC_PENCIL_LINE "  Rename","F2"))
    {
        StartRenameLayer(l);
    }
    if(ImGui::MenuItem(ICON_LC_ARROW_UP "  Move up","Ctrl+Up"))
    {
        m_Window->MoveLayer(l,1);
        done("MapLayerMove(" + ScriptQuote(name) + ", 1)");
    }
    if(ImGui::MenuItem(ICON_LC_ARROW_DOWN "  Move down","Ctrl+Down"))
    {
        m_Window->MoveLayer(l,-1);
        done("MapLayerMove(" + ScriptQuote(name) + ", -1)");
    }
    ImGui::Separator();
    if(ImGui::MenuItem(ICON_LC_PALETTE "  Style..."))
    {
        //the style of the layer: open under it in the list
        m_StyleWindowLayer = name;
    }
    if(ImGui::MenuItem(ICON_LC_COPY "  Copy style",nullptr,false,kind != 0))
    {
        t.style = std::make_shared<MapLayerStyle>(*l->GetStyleRP());
        t.has_style = true;
        t.style_from = name;
        t.style_kind = kind;
        Message("Style copied","Apply it to another layer of the same kind with its menu",0);
    }
    {
        static const char * kinds[] = {"","raster","vector","image"};
        bool same = t.has_style && t.style && t.style_kind == kind;
        bool can = t.has_style && t.style && t.style_from != name;
        std::string label = std::string(ICON_LC_CLIPBOARD_PASTE "  Apply copied style") + ((can && !same)? "  (opacity only)" : "");
        if(ImGui::MenuItem(label.c_str(),nullptr,false,can))
        {
            MapLayerStyle * st = l->GetStyleRP();
            st->m_transparency = t.style->m_transparency;
            if(same && kind == 1)
            {
                //a raster: colors, range, drawing, shading
                st->m_ColorGradientb1 = t.style->m_ColorGradientb1;
                st->m_Intervalb1 = t.style->m_Intervalb1;
                st->m_Interpolation = t.style->m_Interpolation;
                st->m_IsHS = t.style->m_IsHS;
                st->m_HSAngleHor = t.style->m_HSAngleHor;
                st->m_HSAngleVer = t.style->m_HSAngleVer;
                st->m_ZScale = t.style->m_ZScale;
                st->m_HSMode = t.style->m_HSMode;
                st->m_HSZ = t.style->m_HSZ;
                st->m_RangeFollowView = t.style->m_RangeFollowView;
                st->m_RangeManual = t.style->m_RangeManual;
                st->m_RangePLow = t.style->m_RangePLow;
                st->m_RangePHigh = t.style->m_RangePHigh;
            }else if(same && kind == 2)
            {
                //a vector: lines, fills, outlines, points, 3D
                st->m_PointSize = t.style->m_PointSize;
                st->m_LineStyle = t.style->m_LineStyle;
                st->m_FillStyle = t.style->m_FillStyle;
                st->m_OwnOutline = t.style->m_OwnOutline;
                st->m_OutlineStyle = t.style->m_OutlineStyle;
                st->m_PointIcon = t.style->m_PointIcon;
                st->m_IconColor = t.style->m_IconColor;
                st->m_IconSize = t.style->m_IconSize;
                st->m_Extrude3D = t.style->m_Extrude3D;
                st->m_ExtrudeAttribute = t.style->m_ExtrudeAttribute;
                st->m_ExtrudeHeight = t.style->m_ExtrudeHeight;
                st->m_ExtrudeScale = t.style->m_ExtrudeScale;
                st->m_ExtrudeAbsolute = t.style->m_ExtrudeAbsolute;
                st->m_ExtrudeWidth = t.style->m_ExtrudeWidth;
            }
            if(ras != nullptr)
            {
                ras->m_DoDirectReplaceBufferUpdate = true;
                TerrainLayerEdited(ras->GetName());
            }
            if(vec != nullptr)
            {
                vec->m_DoDirectReplaceBufferUpdate = true;
            }
            if(!same)
            {
                Message("Style applied","The style of " + t.style_from + " is of a " + kinds[std::clamp(t.style_kind,0,3)] + ", this is a " + kinds[std::clamp(kind,0,3)] + ": only the opacity",0);
            }
        }
        if(can && !same && ImGui::IsItemHovered()) FHUI::ShowTooltip(std::string("The copied style is of another kind of layer (") + kinds[std::clamp(t.style_kind,0,3)] + "): only its opacity fits");
    }
    if(ras != nullptr && !live)
    {
        FHTerrain & terr = m_Window->GetMapWidget()->Terrain();
        bool on = terr.source == FHTerrain::Layer && terr.layer == l->GetName();
        if(ImGui::MenuItem(ICON_LC_MOUNTAIN "  Heights of the 3D view",nullptr,on))
        {
            UseLayerAsTerrain(on? std::string() : l->GetName());
        }
        if(ImGui::IsItemHovered()) FHUI::ShowTooltip("This raster as the terrain of the 3D view (an elevation model), also while it is edited; it stays on the map as it is drawn (colors, hillshade)");
    }
    //the tiles of an archive (PMTiles, MBTiles): their borders and z/x/y on the map
    if(tiles)
    {
        bool grid = m_TileGridLayers.count(l->GetUID()) > 0;
        if(ImGui::MenuItem(ICON_LC_GRID_3X3 "  Tile grid (z/x/y)",nullptr,grid))
        {
            if(grid) m_TileGridLayers.erase(l->GetUID()); else m_TileGridLayers.insert(l->GetUID());
        }
        if(ImGui::IsItemHovered()) FHUI::ShowTooltip("The borders of the tiles at the zoom level of the view, with their zoom/column/row (XYZ, rows from the north; for MBTiles also the row as stored, TMS)");
    }
    if(ImGui::MenuItem(ICON_LC_COPY_PLUS "  Duplicate layer",nullptr,false,(ras != nullptr || vec != nullptr) && !live))
    {
        DuplicateLayer(l);
    }
    ImGui::Separator();
    if(ImGui::MenuItem(ICON_LC_INFO "  Information..."))
    {
        t.info_layer = name;
        t.info_open = true;
    }
    if(ImGui::MenuItem(ICON_LC_CHART_SPLINE "  Profile along a line...",nullptr,false,ras != nullptr || image || cog))
    {
        StartProfile(name);
    }
    if(image || (ras != nullptr && !live && !ras->GetStyleRP()->m_IsRasterDualVector))
    {
        if(ImGui::MenuItem(ICON_LC_BRUSH "  Edit values (brushes)..."))
        {
            StartRasterEdit(name);
        }
        if(image && ImGui::IsItemHovered()) FHUI::ShowTooltip("Paint, fill or select colors: the brushes work on all bands of the image at once");
    }
    if(vec != nullptr)
    {
        if(ImGui::MenuItem(ICON_LC_PENCIL "  Edit shapes..."))
        {
            StartVectorEdit(name);
        }
        if(ImGui::MenuItem(ICON_LC_TABLE "  Attribute table..."))
        {
            m_TableData = name;
        }
    }
    ImGui::Separator();
    if(image)
    {
        // an image: its bands as one image file
        if(ImGui::MenuItem(ICON_LC_SAVE "  Save the image as..."))
        {
            std::vector<std::shared_ptr<DataItem>> bands = FHImageBands(m_Window,name);
            std::vector<GeoMapf *> maps;
            for(const auto & b : bands) maps.push_back(b->As<GeoMapf>());
            std::vector<std::string> res = maps.size() >= 3? openFileDialog({{"png","PNG"},{"jpg","JPEG"},{"webp","WebP"},{"tif","GeoTIFF"}},true,false) : std::vector<std::string>();
            if(maps.size() < 3)
            {
                Message("Not saved","The bands of this image are not in the data",2);
            }else if(!res.empty())
            {
                std::string out = res[0], err;
                if(std::filesystem::path(out).extension().empty()) out += ".png";
                if(FHWriteImage(maps,out,err)) Message("Saved",out,1); else Message("Not saved",err,2);
            }
        }
    }
    if(ras != nullptr || vec != nullptr)
    {
        if(ImGui::MenuItem(ICON_LC_SAVE "  Export / save as..."))
        {
            OpenSaveLayerModal(name,vec != nullptr);
        }
        //cloud optimized GeoTIFF and PMTiles: the forms of the tools with this layer as input (its file, or its data)
        if(ImGui::BeginMenu(ICON_LC_LAYERS "  Export as tiles"))
        {
            std::string input = file.empty()? name : file;
            std::string base = (file.empty()? std::filesystem::path(name) : std::filesystem::path(file).replace_extension("")).string();
            if(ras != nullptr && ImGui::MenuItem("Cloud optimized GeoTIFF (COG)..."))
            {
                OpenToolWith("CreateCOG",{{"inputs",input},{"output",base + "_cog.tif"}});
            }
            if(ras != nullptr && ImGui::MenuItem("Raster PMTiles (image tiles)..."))
            {
                OpenToolWith("CreateRasterPMTiles",{{"inputs",input},{"output",base + ".pmtiles"},{"render","colors"}});
            }
            if(vec != nullptr && ImGui::MenuItem("Vector PMTiles (vector tiles)..."))
            {
                OpenToolWith("CreatePMTiles",{{"inputs",input + " | " + std::filesystem::path(base).filename().string()},{"output",base + ".pmtiles"}});
            }
            ImGui::EndMenu();
        }
        if(ImGui::BeginMenu(ICON_LC_WRENCH "  Process"))
        {
            if(ImGui::MenuItem(ICON_LC_GLOBE "  Warp / reproject...")) OpenGeoToolModal(0,name);
            if(ImGui::MenuItem(ICON_LC_SCISSORS "  Clip...")) OpenGeoToolModal(1,name);
            if(ras != nullptr && ImGui::MenuItem(ICON_LC_SCALING "  Resample...")) OpenGeoToolModal(2,name);
            if(vec != nullptr && ImGui::MenuItem(ICON_LC_GRID_3X3 "  Rasterize...")) OpenGeoToolModal(3,name);
            ImGui::EndMenu();
        }
    }else if(cog)
    {
        //a cloud geotiff is read tile by tile: the area in view as data, which can be saved and processed
        if(ImGui::MenuItem(ICON_LC_DOWNLOAD "  Read the view into the data..."))
        {
            m_Window->Command("CogFetch(" + ScriptQuote(menu_cog.url) + ", MapView(), 2048)");
        }
        if(ImGui::IsItemHovered()) FHUI::ShowTooltip("The cells of the area in view (2048 cells across) as a raster in the data and on the map: it can then be saved, exported and processed");
        if(ImGui::MenuItem(ICON_LC_CLIPBOARD "  Copy the address"))
        {
            ImGui::SetClipboardText(menu_cog.url.c_str());
        }
    }
    if(ras == nullptr && vec == nullptr && !image)
    {
        //web layers and tile archives: the map as an image
        if(ImGui::MenuItem(ICON_LC_IMAGE_DOWN "  Export the map as an image..."))
        {
            OpenExport();
        }
        if(tiles && ImGui::MenuItem(ICON_LC_CLIPBOARD "  Copy the address or file"))
        {
            ImGui::SetClipboardText(m_Window->m_TileLayers[l->GetUID()].source.c_str());
        }
    }
    if(ImGui::MenuItem(ICON_LC_FOLDER_OPEN "  Show the file in the folder",nullptr,false,!file.empty()))
    {
        // the file of this layer: also when another layer has the same name
        if(!FHRevealFile(file)) Message("Not shown","The folder could not be opened: " + file,2);
        done("RevealInExplorer(" + ScriptQuote(file) + ")");
    }
    if(ImGui::MenuItem(ICON_LC_CLIPBOARD "  Copy the name"))
    {
        ImGui::SetClipboardText(name.c_str());
    }
    // Windows: the file itself, to paste it in a folder; elsewhere its path
    if(ImGui::MenuItem(ICON_LC_FILE_SYMLINK "  Copy the file",nullptr,false,!file.empty()))
    {
        if(!FHCopyFilesToClipboard({file}))
        {
            ImGui::SetClipboardText(file.c_str());
        }
    }
    ImGui::Separator();
    if(ImGui::MenuItem(ICON_LC_TRASH_2 "  Remove from the map","Delete"))
    {
        RemoveLayerUndoable(l);
    }
}

// --- information of a layer ---------------------------------------------------------------------------------------------

static void FHInfoRow(const char * label, const std::string & value)
{
    const FHUI::Palette & c = FHUI::Colors();
    ImGui::TableNextRow();
    ImGui::TableSetColumnIndex(0);
    ImGui::TextColored(c.text_secondary,"%s",label);
    ImGui::TableSetColumnIndex(1);
    ImGui::PushTextWrapPos(0);
    ImGui::TextUnformatted(value.c_str());
    ImGui::PopTextWrapPos();
    if(ImGui::IsItemClicked(ImGuiMouseButton_Right))
    {
        ImGui::SetClipboardText(value.c_str());
    }
}

static std::string FHNum(double v, int digits = 6)
{
    std::ostringstream o;
    o.precision(digits);
    o << v;
    return o.str();
}

void FHShell::DrawLayerInfo()
{
    FHLayerTools & t = LT();
    float s = FHUI::Scale();
    if(t.info_open)
    {
        ImGui::OpenPopup("Layer information");
        t.info_open = false;
    }
    ImGui::SetNextWindowSize(FHUI::FitScreen(ImVec2(560.0f * s,0.0f)),ImGuiCond_Appearing);
    FHUI::CenterNextWindow();
    bool open = true;
    if(!ImGui::BeginPopupModal("Layer information",&open,ImGuiWindowFlags_NoCollapse))
    {
        return;
    }
    std::shared_ptr<UILayer> l = FHLayerNamed(m_Window,t.info_layer);
    if(!l)
    {
        ImGui::TextUnformatted("The layer is not on the map any more.");
    }else if(ImGui::BeginTable("##info",2,ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_RowBg))
    {
        ImGui::TableSetupColumn("##k",ImGuiTableColumnFlags_WidthFixed,150.0f * s);
        ImGui::TableSetupColumn("##v",ImGuiTableColumnFlags_WidthStretch);
        FHInfoRow("Name",l->GetName());
        MapRasterLayer * ras = FHRasterOf(l);
        MapVectorLayer * vec = FHVectorOf(l);
        FFUIWindow::CogLayer cog;
        bool is_cog = m_Window->GetCogLayer(l->GetName(),cog);
        FHInfoRow("Kind",ras != nullptr? (ras->GetStyleRP()->m_IsRasterDualVector? "Raster, two bands as arrows" : "Raster") : (vec != nullptr? "Vector" : (is_cog? "Cloud optimized raster (read in tiles)" : l->GetTypeName())));
        std::string file = GetUIScriptHost().layer_file? GetUIScriptHost().layer_file(l->GetName()) : std::string();
        FHInfoRow("Source",file.empty()? std::string("In memory (not saved to a file)") : file);
        if(!file.empty() && file.find("://") == std::string::npos)
        {
            std::error_code ec;
            uintmax_t sz = std::filesystem::file_size(file,ec);
            if(!ec)
            {
                char b[64];
                std::snprintf(b,sizeof(b),sz > 1024 * 1024? "%.1f MB" : "%.0f kB",sz > 1024 * 1024? sz/1048576.0 : sz/1024.0);
                FHInfoRow("File size",b);
            }
        }
        if(std::shared_ptr<DataItem> di = GetDataCatalog().Find(l->GetName()))
        {
            if(!di->Description().empty()) FHInfoRow("Description",di->Description());
            if(!di->Category().empty()) FHInfoRow("From",di->Category());
        }
        MapGeoLayer * g = dynamic_cast<MapGeoLayer *>(l.get());
        if(g != nullptr)
        {
            GeoProjection p = g->GetProjection();
            int epsg = p.GetEPSG();
            FHInfoRow("Coordinate system",p.GetName() + (epsg > 0? "  (EPSG:" + std::to_string(epsg) + ")" : ""));
            FHInfoRow("Units",p.IsProjected()? p.GetUnitName() : std::string("degrees"));
            BoundingBox e = g->GetExtent();
            FHInfoRow("Extent","x " + FHNum(e.GetMinX(),10) + " to " + FHNum(e.GetMaxX(),10) + "\ny " + FHNum(e.GetMinY(),10) + " to " + FHNum(e.GetMaxY(),10));
            double lon0,lat0,lon1,lat1;
            if(LayerToLonLat(l,e.GetMinX(),e.GetMinY(),lon0,lat0) && LayerToLonLat(l,e.GetMaxX(),e.GetMaxY(),lon1,lat1))
            {
                FHInfoRow("Extent (WGS84)",FHNum(std::min(lon0,lon1),8) + " to " + FHNum(std::max(lon0,lon1),8) + " E\n" + FHNum(std::min(lat0,lat1),8) + " to " + FHNum(std::max(lat0,lat1),8) + " N");
                double wm = FHGroundDistance(lon0,0.5 * (lat0 + lat1),lon1,0.5 * (lat0 + lat1));
                double hm = FHGroundDistance(lon0,lat0,lon0,lat1);
                FHInfoRow("Size on the ground",FHLengthText(wm) + " by " + FHLengthText(hm));
            }
        }
        if(ras != nullptr)
        {
            RasterDataProvider * rp = ras->m_RasterDataProvider.get();
            int nx = rp->GetTotalSizeX(0), ny = rp->GetTotalSizeY(0);
            FHInfoRow("Cells",std::to_string(nx) + " columns by " + std::to_string(ny) + " rows  (" + FHNum((double)(nx) * ny/1.0e6,4) + " million)");
            FHInfoRow("Cell size",FHNum(std::fabs(rp->GetCellSizeX(0)),8) + " by " + FHNum(std::fabs(rp->GetCellSizeY(0)),8));
            FHInfoRow("Bands",std::to_string(rp->GetBandCount()));
            FHInfoRow("In memory",rp->IsMemoryMap()? "Yes" : "No, read from the file for the view");
            if(GeoMapf * m = rp->IsMemoryMap()? rp->GetMemoryMap(0) : nullptr)
            {
                //the values: of at most a million cells (a regular sample of larger maps)
                double mn = 1e300, mx = -1e300, sum = 0.0;
                size_t n = 0, nodata = 0, seen = 0;
                int step = std::max(1,(int)(std::sqrt((double)(m->nrRows()) * m->nrCols()/1.0e6)));
                for(int r = 0; r < m->nrRows(); r += step)
                {
                    for(int cc = 0; cc < m->nrCols(); cc += step)
                    {
                        float v = m->data[r][cc];
                        seen++;
                        if(pcr::isMV(v) || !std::isfinite(v))
                        {
                            nodata++;
                            continue;
                        }
                        mn = std::min(mn,(double)(v));
                        mx = std::max(mx,(double)(v));
                        sum += v;
                        n++;
                    }
                }
                if(n > 0)
                {
                    FHInfoRow("Values",FHNum(mn) + " to " + FHNum(mx) + ", mean " + FHNum(sum/n) + (step > 1? "  (sample)" : ""));
                }
                FHInfoRow("No data",FHNum(100.0 * nodata/std::max<size_t>(1,seen),3) + " %");
            }
        }
        if(is_cog)
        {
            FHInfoRow("Bands",std::to_string(cog.bands));
        }
        if(fhvec::LargeVector * lv = FHLargeOf(vec))
        {
            std::shared_ptr<fhvec::Source> src = lv->GetSource();
            fhvec::Status st = lv->GetStatus();
            if(src)
            {
                const fhvec::Info & in = src->GetInfo();
                FHInfoRow("Features",std::to_string(in.features) + " (large file: read from disk as needed" + (in.converted? ", from a GeoPackage copy" : "") + ")");
                std::string at;
                for(size_t i = 0; i < in.fields.size(); i++) at += (i > 0? ", " : "") + in.fields[i].name;
                FHInfoRow("Attributes",at.empty()? std::string("none") : at);
                FHInfoRow("In memory",std::to_string(lv->GetWorkingSet()->GetFeatureCount()) + " features around the view" + (lv->IsEditing()? " (being edited)" : ""));
                FHInfoRow("Changes saved",src->CanUpdate()? "into the file itself" : "as a new file (this format can not be changed in place)");
            }
            char pc[32];
            std::snprintf(pc,sizeof(pc),"%.0f %%",100.0 * st.progress);
            FHInfoRow("Display cache",st.state == fhvec::Status::Ready? (st.rebuilding? "updating, " + std::string(pc) : std::string("ready")) :
                                      st.state == fhvec::Status::Failed? "failed: " + st.message : "being made, " + std::string(pc) + (st.message.empty()? "" : " (" + st.message + ")"));
        }else if(vec != nullptr)
        {
            if(ShapeFile * sf = vec->m_VectorDataProvider->GetShapeFile(0))
            {
                FHInfoRow("Features",std::to_string(sf->GetFeatureCount()) + " in " + std::to_string(sf->GetLayerCount()) + (sf->GetLayerCount() == 1? " layer" : " layers"));
                FHInfoRow("Shapes",std::to_string(sf->GetShapeCount()));
                if(sf->GetLayerCount() > 0 && sf->GetLayer(0) != nullptr)
                {
                    ShapeLayer * sl = sf->GetLayer(0);
                    std::string at;
                    for(int i = 0; i < sl->GetNumberOfAttributes(); i++)
                    {
                        at += (i > 0? ", " : "") + sl->GetAttributeName(i);
                    }
                    FHInfoRow("Attributes",at.empty()? std::string("none") : at);
                }
            }
        }
        ImGui::EndTable();
        FHUI::TextSecondary("Right click on a value copies it.");
    }
    ImGui::Spacing();
    if(FHUI::SecondaryButton("Close",ImVec2(120.0f * s,0)))
    {
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

// --- profile ------------------------------------------------------------------------------------------------------------

// the bands of an image written as an image file, by its extension: PNG, JPEG, WebP, BMP (bytes, values outside 0 to
// 255 clipped; JPEG without alpha) or GeoTIFF (the values as they are). A georeferenced image keeps its place (GeoTIFF
// inside the file, the others with a world file); an image of pixels (no coordinate system) is written as pixels
static bool FHWriteImage(std::vector<GeoMapf *> bands, const std::string & file, std::string & err)
{
    if(bands.empty() || bands[0] == nullptr)
    {
        err = "No bands";
        return false;
    }
    std::string ext = std::filesystem::path(file).extension().string();
    std::transform(ext.begin(),ext.end(),ext.begin(),::tolower);
    std::string drv = ext == ".png"? "PNG" : ext == ".jpg" || ext == ".jpeg"? "JPEG" : ext == ".webp"? "WEBP" : ext == ".bmp"? "BMP" :
                      ext == ".tif" || ext == ".tiff"? "GTiff" : "";
    if(drv.empty())
    {
        err = "Save the image as .png, .jpg, .webp, .bmp or .tif";
        return false;
    }
    GDALDriver * out_drv = GetGDALDriverManager()->GetDriverByName(drv.c_str());
    GDALDriver * mem = GetGDALDriverManager()->GetDriverByName("MEM");
    if(out_drv == nullptr || mem == nullptr)
    {
        err = "This program can not write " + drv + " files";
        return false;
    }
    bool bytes = drv != "GTiff";
    if(drv == "JPEG" && bands.size() > 3) bands.resize(3);
    GeoMapf * m0 = bands[0];
    int w = m0->nrCols(), h = m0->nrRows(), nb = (int)(bands.size());
    GDALDataset * ds = mem->Create("",w,h,nb,bytes? GDT_Byte : GDT_Float32,nullptr);
    if(ds == nullptr)
    {
        err = "The image could not be made";
        return false;
    }
    std::vector<float> row((size_t)(w));
    std::vector<unsigned char> brow((size_t)(w));
    for(int b = 0; b < nb; b++)
    {
        GDALRasterBand * rb = ds->GetRasterBand(b + 1);
        if(!bytes) rb->SetNoDataValue(-FLT_MAX);
        for(int r = 0; r < h; r++)
        {
            for(int c = 0; c < w; c++)
            {
                float v = bands[(size_t)(b)]->data[r][c];
                bool mv = pcr::isMV(v) || !std::isfinite(v);
                if(bytes) brow[(size_t)(c)] = mv? 0 : (unsigned char)(std::lround(std::max(0.0f,std::min(255.0f,v))));
                else row[(size_t)(c)] = mv? -FLT_MAX : v;
            }
            CPLErr e = bytes? rb->RasterIO(GF_Write,0,r,w,1,brow.data(),w,1,GDT_Byte,0,0) : rb->RasterIO(GF_Write,0,r,w,1,row.data(),w,1,GDT_Float32,0,0);
            (void)(e);
        }
        if(nb >= 3) rb->SetColorInterpretation(b == 0? GCI_RedBand : b == 1? GCI_GreenBand : b == 2? GCI_BlueBand : GCI_AlphaBand);
    }
    // an image of pixels, as an image without a place was opened: no coordinates
    std::string wkt = m0->projectionstring();
    bool pixels = IsGenericCRSName(wkt) && m0->west() == 0.0 && m0->cellSizeX() == 1.0 && std::fabs(m0->cellSizeY()) == 1.0;
    if(!pixels)
    {
        double gt[6] = {m0->west(),m0->cellSizeX(),0.0,m0->north(),0.0,m0->cellSizeY()};
        ds->SetGeoTransform(gt);
        if(!IsGenericCRSName(wkt)) ds->SetProjection(wkt.c_str());
    }
    std::vector<const char *> opts;
    if(drv == "JPEG") opts.push_back("QUALITY=95");
    if(drv == "WEBP") opts.push_back("QUALITY=95");
    if(drv == "GTiff") opts.push_back("COMPRESS=DEFLATE");
    if(!pixels && drv != "GTiff") opts.push_back("WORLDFILE=YES");
    opts.push_back(nullptr);
    GDALDataset * outds = out_drv->CreateCopy(file.c_str(),ds,FALSE,const_cast<char **>(opts.data()),nullptr,nullptr);
    GDALClose(ds);
    if(outds == nullptr)
    {
        err = "The file could not be written: " + file;
        return false;
    }
    GDALClose(outds);
    return true;
}

// the bands of an image layer in the data catalog, in the order of the bands: the data the layer was made of (also when
// the layer was renamed, or the same file was opened twice), else by the name of the image (meta image)
static std::vector<std::shared_ptr<DataItem>> FHImageBands(FFUIWindow * w, const std::string & layer)
{
    std::vector<std::shared_ptr<DataItem>> bands;
    std::shared_ptr<UILayer> l = w? FHLayerNamed(w,layer) : nullptr;
    if(FHImageLayer * im = l? dynamic_cast<FHImageLayer *>(l.get()) : nullptr)
    {
        for(const GeoMapf * src : im->Sources())
        {
            for(const auto & it : GetDataCatalog().Items())
            {
                if(it && it->As<GeoMapf>() == src) { bands.push_back(it); break; }
            }
        }
        if(bands.size() == im->Sources().size() && !bands.empty())
        {
            return bands;
        }
        bands.clear();
    }
    for(const auto & it : GetDataCatalog().Items()) if(it && it->GetMeta("image","") == layer && it->As<GeoMapf>()) bands.push_back(it);
    std::sort(bands.begin(),bands.end(),[](const auto & a, const auto & b) { return std::atoi(a->GetMeta("band","0").c_str()) < std::atoi(b->GetMeta("band","0").c_str()); });
    return bands;
}

void FHShell::StartProfile(const std::string & layer)
{
    FHLayerTools & t = LT();
    StopMapTool();
    t.profile_on = true;
    t.profile_drawing = true;
    t.profile_pts.clear();
    t.profile_layer = layer;
    t.profile_sim = layer.empty() && m_Sim != nullptr;
    t.profile_made_for.clear();
    t.profile_count = (size_t)(-1);
    t.chart_along = FHChart();
    t.chart_through = FHChart();
    m_MapTool = MapTool::Profile;
    m_Window->GetMapWidget()->SetLeftDragBlocked(true);
}

// the points along the line where the values are taken: n evenly spaced, with their distance from the start (m)
static void FHProfileSamples(const std::vector<std::pair<double,double>> & pts, int n, std::vector<double> & lon, std::vector<double> & lat, std::vector<double> & dist)
{
    lon.clear();
    lat.clear();
    dist.clear();
    if(pts.size() < 2)
    {
        return;
    }
    std::vector<double> seg(pts.size(),0.0);
    double total = 0.0;
    for(size_t i = 1; i < pts.size(); i++)
    {
        total += FHGroundDistance(pts[i - 1].first,pts[i - 1].second,pts[i].first,pts[i].second);
        seg[i] = total;
    }
    if(!(total > 0.0))
    {
        return;
    }
    size_t k = 1;
    for(int i = 0; i < n; i++)
    {
        double d = total * i/(double)(n - 1);
        while(k + 1 < pts.size() && seg[k] < d)
        {
            k++;
        }
        double f = seg[k] > seg[k - 1]? (d - seg[k - 1])/(seg[k] - seg[k - 1]) : 0.0;
        lon.push_back(pts[k - 1].first + (pts[k].first - pts[k - 1].first) * f);
        lat.push_back(pts[k - 1].second + (pts[k].second - pts[k - 1].second) * f);
        dist.push_back(d);
    }
}

// the point at a distance (m) along the line
static bool FHProfileAt(const std::vector<std::pair<double,double>> & pts, double d, double & lon, double & lat)
{
    if(pts.size() < 2 || !std::isfinite(d))
    {
        return false;
    }
    double done = 0.0;
    for(size_t i = 1; i < pts.size(); i++)
    {
        double l = FHGroundDistance(pts[i - 1].first,pts[i - 1].second,pts[i].first,pts[i].second);
        if(d <= done + l || i + 1 == pts.size())
        {
            double f = l > 0.0? std::clamp((d - done)/l,0.0,1.0) : 0.0;
            lon = pts[i - 1].first + (pts[i].first - pts[i - 1].first) * f;
            lat = pts[i - 1].second + (pts[i].second - pts[i - 1].second) * f;
            return true;
        }
        done += l;
    }
    return false;
}

void FHShell::UpdateProfile()
{
    FHLayerTools & t = LT();
    if(t.profile_pts.size() < 2 || t.profile_drawing)
    {
        return;
    }
    std::string key;
    {
        std::ostringstream o;
        o.precision(10);
        for(const auto & p : t.profile_pts) o << p.first << "," << p.second << ";";
        o << t.profile_layer << "|" << (t.profile_sim? 1 : 0);
        // comparing: the other layer is in the profile too
        if(Ref<MapWidget> kmw = m_Window->GetMapWidget())
        {
            if(kmw->m_Compare.active) o << "|cmp|" << kmw->m_Compare.a << "|" << kmw->m_Compare.b << "|" << kmw->m_Compare.nodata_zero;
        }
        key = o.str();
    }
    if(t.profile_sim && m_Sim)
    {
        //the simulation: along the line at the time that is shown, and through the line in time
        double hours = m_SimSeek >= 0.0? m_SimSeek : m_SimSnap.time/3600.0;
        size_t count = m_Sim->HistoryCount();
        bool pts_changed = key != t.profile_made_for;
        bool time_changed = std::fabs(hours - t.profile_time) > 1e-9;
        bool more = count != t.profile_count;
        if(!pts_changed && !time_changed && !more)
        {
            return;
        }
        std::shared_ptr<GeoMapf> h = m_Sim->HistoryFrame("Water height",hours * 3600.0);
        std::shared_ptr<GeoMapf> vx = m_Sim->HistoryFrame("Velocity X",hours * 3600.0);
        std::shared_ptr<GeoMapf> vy = m_Sim->HistoryFrame("Velocity Y",hours * 3600.0);
        if(!h)
        {
            t.profile_note = "No frames of the simulation yet";
            return;
        }
        //about one sample per cell, at most 600
        double total = 0.0;
        for(size_t i = 1; i < t.profile_pts.size(); i++)
        {
            total += FHGroundDistance(t.profile_pts[i - 1].first,t.profile_pts[i - 1].second,t.profile_pts[i].first,t.profile_pts[i].second);
        }
        double dx = std::max(0.01,h->CellSizeXApproximateMeters());
        int n = std::max(20,std::min(600,(int)(total/dx) + 1));
        std::vector<double> lon,lat,dist;
        FHProfileSamples(t.profile_pts,n,lon,lat,dist);
        if(lon.empty())
        {
            return;
        }
        //the samples in the coordinates of the maps, and the normal of the line (to the left of its direction)
        std::shared_ptr<GeoCoordTransformer> tr = GeoCoordTransformer::GetCoordTransformerSP(GeoProjection::GetFromEPSG(4326),h->GetProjection());
        std::vector<double> x(n), y(n), nx(n,0.0), ny(n,0.0);
        for(int i = 0; i < n; i++)
        {
            x[i] = lon[i];
            y[i] = lat[i];
            if(tr != nullptr)
            {
                BoundingBox b = tr->Transform(BoundingBox(lon[i],lon[i],lat[i],lat[i]));
                x[i] = b.GetMinX();
                y[i] = b.GetMinY();
            }
        }
        for(int i = 0; i < n; i++)
        {
            int a = std::max(0,i - 1), b = std::min(n - 1,i + 1);
            double tx = x[b] - x[a], ty = y[b] - y[a];
            double len = std::sqrt(tx * tx + ty * ty);
            if(len > 0.0)
            {
                nx[i] = -ty/len;
                ny[i] = tx/len;
            }
        }
        double ds = total/(double)(n - 1);
        //the velocity of the maps: x to the east, y down the rows (to the south when the rows go south)
        double ysign = h->cellSizeY() < 0.0? -1.0 : 1.0;
        auto through = [&](GeoMapf * fh, GeoMapf * fx, GeoMapf * fy, std::vector<double> * q_along, std::vector<double> * h_along, std::vector<double> * v_along)
        {
            double Q = 0.0;
            for(int i = 0; i < n; i++)
            {
                double hh = FHSampleMap(fh,x[i],y[i]);
                double ux = fx != nullptr? FHSampleMap(fx,x[i],y[i]) : std::nan("");
                double uy = fy != nullptr? FHSampleMap(fy,x[i],y[i]) : std::nan("");
                if(!std::isfinite(hh)) hh = 0.0;
                if(!std::isfinite(ux)) ux = 0.0;
                if(!std::isfinite(uy)) uy = 0.0;
                uy *= ysign;
                double qn = hh * (ux * nx[i] + uy * ny[i]);          // m2/s through the line
                double w = (i == 0 || i == n - 1)? 0.5 : 1.0;
                Q += qn * ds * w;
                if(q_along) q_along->push_back(qn);
                if(h_along) h_along->push_back(hh);
                if(v_along) v_along->push_back(std::sqrt(ux * ux + uy * uy));
            }
            return Q;
        };
        std::vector<double> qa,ha,va;
        double Qnow = through(h.get(),vx.get(),vy.get(),&qa,&ha,&va);
        FHChart ca;
        ca.title = "Along the line at " + FHNum(hours,4) + " h";
        ca.xlabel = "Distance (m)";
        ca.ylabel = "Water height (m)";
        ca.y2label = "Velocity (m/s), discharge per m (m2/s)";
        FHChartSeries & s1 = ca.Add("Water height",dist,ha,FHChartKind::Area);
        s1.unit = "m";
        FHChartSeries & s2 = ca.Add("Velocity",dist,va,FHChartKind::Line);
        s2.unit = "m/s";
        s2.y2 = true;
        FHChartSeries & s3 = ca.Add("Discharge through the line per m",dist,qa,FHChartKind::Line);
        s3.unit = "m2/s";
        s3.y2 = true;
        ca.note = "Discharge through the line now: " + FHNum(Qnow,5) + " m3/s (positive: to the left of the drawing direction)";
        t.chart_along = ca;

        if(pts_changed || more)
        {
            //through the line in time: every frame that is kept
            std::vector<double> times = m_Sim->HistoryTimes();
            std::vector<double> th, Q, V;
            double vol = 0.0, tprev = 0.0, qprev = 0.0;
            bool first = true;
            for(double ts : times)
            {
                std::shared_ptr<GeoMapf> fh = m_Sim->HistoryFrame("Water height",ts);
                std::shared_ptr<GeoMapf> fx = m_Sim->HistoryFrame("Velocity X",ts);
                std::shared_ptr<GeoMapf> fy = m_Sim->HistoryFrame("Velocity Y",ts);
                if(!fh)
                {
                    continue;
                }
                double q = through(fh.get(),fx.get(),fy.get(),nullptr,nullptr,nullptr);
                if(!first)
                {
                    vol += 0.5 * (q + qprev) * (ts - tprev);
                }
                first = false;
                tprev = ts;
                qprev = q;
                th.push_back(ts/3600.0);
                Q.push_back(q);
                V.push_back(vol);
            }
            FHChart ct;
            ct.title = "Through the line";
            ct.xlabel = "Time (h)";
            ct.ylabel = "Discharge (m3/s)";
            ct.y2label = "Volume (m3)";
            FHChartSeries & q1 = ct.Add("Discharge",th,Q,FHChartKind::Area);
            q1.unit = "m3/s";
            FHChartSeries & q2 = ct.Add("Volume that passed",th,V,FHChartKind::Line);
            q2.unit = "m3";
            q2.y2 = true;
            double qmax = 0.0, tmax = 0.0;
            for(size_t i = 0; i < Q.size(); i++)
            {
                if(std::fabs(Q[i]) > std::fabs(qmax))
                {
                    qmax = Q[i];
                    tmax = th[i];
                }
            }
            ct.note = "Peak " + FHNum(qmax,5) + " m3/s at " + FHNum(tmax,4) + " h, " + FHNum(vol,6) + " m3 in total; from the frames that are kept (" + std::to_string(th.size()) + ")";
            t.chart_through = ct;
            t.profile_count = count;
        }
        t.profile_made_for = key;
        t.profile_time = hours;
        t.profile_note.clear();
        return;
    }

    //a layer
    if(key == t.profile_made_for || t.profile_busy)
    {
        return;
    }
    std::shared_ptr<UILayer> l = FHLayerNamed(m_Window,t.profile_layer);
    if(!l)
    {
        t.profile_note = "Choose a layer";
        return;
    }
    t.profile_made_for = key;
    std::string lname = l->GetName();
    MapRasterLayer * ras = FHRasterOf(l);
    FFUIWindow::CogLayer cog;
    bool is_cog = ras == nullptr && m_Window->GetCogLayer(lname,cog);
    double total = 0.0;
    for(size_t i = 1; i < t.profile_pts.size(); i++)
    {
        total += FHGroundDistance(t.profile_pts[i - 1].first,t.profile_pts[i - 1].second,t.profile_pts[i].first,t.profile_pts[i].second);
    }
    if(dynamic_cast<FHImageLayer *>(l.get()) != nullptr)
    {
        //an image: every band along the line, a line each (red, green, blue, alpha for 3 or 4 bands)
        std::vector<std::shared_ptr<DataItem>> bands = FHImageBands(m_Window,lname);
        FHChart ch;
        ch.title = lname;
        ch.xlabel = "Distance (m)";
        ch.ylabel = "Value";
        size_t count = 0;
        if(!bands.empty())
        {
            const GeoMapf * b0 = bands[0]->As<GeoMapf>();
            double cell_m = 30.0, lon0, lat0, lon1, lat1;
            double w = b0->west(), e = b0->west() + b0->nrCols() * b0->cellSizeX(), y0 = b0->north();
            if(LayerToLonLat(l,w,y0,lon0,lat0) && LayerToLonLat(l,e,y0,lon1,lat1)) cell_m = std::max(0.001,FHGroundDistance(lon0,lat0,lon1,lat1)/std::max(1,b0->nrCols()));
            int n = std::max(20,std::min(2000,(int)(total/cell_m) + 1));
            std::vector<double> lon,lat,dist;
            FHProfileSamples(t.profile_pts,n,lon,lat,dist);
            std::vector<double> xs(lon.size()), ys(lon.size());
            for(size_t i = 0; i < lon.size(); i++) LonLatToLayer(l,lon[i],lat[i],xs[i],ys[i]);
            static const char * rgba[] = {"red","green","blue","alpha"};
            static const uint32_t cols[] = {0xE0524AFF,0x3FA34DFF,0x3B7DD8FF,0x888888FF};
            bool named = bands.size() == 3 || bands.size() == 4;
            for(size_t b = 0; b < bands.size(); b++)
            {
                GeoMapf * m = const_cast<GeoMapf *>(bands[b]->As<GeoMapf>());
                std::vector<double> dd, val;
                for(size_t i = 0; i < xs.size(); i++)
                {
                    double v = FHSampleMap(m,xs[i],ys[i]);
                    if(std::isfinite(v)) { dd.push_back(dist[i]); val.push_back(v); }
                }
                count += val.size();
                FHChartSeries & se = ch.Add(named? std::string(rgba[b]) : "band " + std::to_string(b + 1),dd,val,FHChartKind::Line);
                if(named) se.color = cols[b];
            }
            ch.note = FHLengthText(total) + ", " + std::to_string(bands.size()) + " bands";
        }
        t.chart_along = ch;
        t.profile_note = bands.empty()? "The bands of this image are not in the data" : (count == 0? "The line is outside the image" : "");
    }else if(ras != nullptr)
    {
        RasterDataProvider * rp = ras->m_RasterDataProvider.get();
        GeoMapf * mem = rp->IsMemoryMap()? rp->GetMemoryMap(0) : nullptr;
        double lon0,lat0,lon1,lat1;
        //the size of a cell on the ground, for the number of samples
        BoundingBox e = ras->GetExtent();
        double cell_m = 30.0;
        if(LayerToLonLat(l,e.GetMinX(),e.GetMinY(),lon0,lat0) && LayerToLonLat(l,e.GetMaxX(),e.GetMinY(),lon1,lat1))
        {
            cell_m = std::max(0.001,FHGroundDistance(lon0,lat0,lon1,lat1)/std::max(1,rp->GetTotalSizeX(0)));
        }
        int n = std::max(20,std::min(mem != nullptr? 2000 : 400,(int)(total/cell_m) + 1));
        std::vector<double> lon,lat,dist,val,dd;
        FHProfileSamples(t.profile_pts,n,lon,lat,dist);
        for(size_t i = 0; i < lon.size(); i++)
        {
            double x,y;
            LonLatToLayer(l,lon[i],lat[i],x,y);
            double v = std::nan("");
            if(mem != nullptr)
            {
                v = FHSampleMap(mem,x,y);
            }else
            {
                BoundingBox ex = ras->GetExtent();
                if(x >= ex.GetMinX() && x <= ex.GetMaxX() && y >= ex.GetMinY() && y <= ex.GetMaxY())
                {
                    v = rp->GetValueAtLocation(LSMVector2((float)(x),(float)(y)),FH_RASTER_SAMPLE_NEAREST,0);
                    if(pcr::isMV((float)(v)) || std::fabs(v) > 1e30) v = std::nan("");
                }
            }
            if(std::isfinite(v))
            {
                dd.push_back(dist[i]);
                val.push_back(v);
            }
        }
        FHChart ch;
        ch.title = lname;
        ch.xlabel = "Distance (m)";
        ch.ylabel = lname;
        ch.Add(lname,dd,val,FHChartKind::Area);
        //comparing this layer: the other layer of the comparison along the same line, and B - A (right axis)
        Ref<MapWidget> pmw = m_Window->GetMapWidget();
        if(pmw && pmw->m_Compare.active && (lname == pmw->m_Compare.a || lname == pmw->m_Compare.b))
        {
            const FHCompareState & cs = pmw->m_Compare;
            std::string other = lname == cs.a? cs.b : cs.a;
            std::shared_ptr<UILayer> ol = FHLayerNamed(m_Window,other);
            MapRasterLayer * oras = ol? FHRasterOf(ol) : nullptr;
            GeoMapf * omem = (oras && oras->m_RasterDataProvider && oras->m_RasterDataProvider->IsMemoryMap())? oras->m_RasterDataProvider->GetMemoryMap(0) : nullptr;
            if(omem != nullptr)
            {
                std::vector<double> od,ov,ddf,vdf;
                for(size_t i = 0; i < lon.size(); i++)
                {
                    double x,y,xs,ys;
                    LonLatToLayer(ol,lon[i],lat[i],x,y);
                    LonLatToLayer(l,lon[i],lat[i],xs,ys);
                    double v = FHSampleMap(omem,x,y);
                    double own = mem != nullptr? FHSampleMap(mem,xs,ys) : std::nan("");
                    if(cs.nodata_zero)
                    {
                        if(!std::isfinite(v)) v = 0.0;
                        if(!std::isfinite(own)) own = 0.0;
                    }
                    if(std::isfinite(v)) { od.push_back(dist[i]); ov.push_back(v); }
                    if(std::isfinite(v) && std::isfinite(own))
                    {
                        double a = lname == cs.a? own : v, b = lname == cs.a? v : own;
                        ddf.push_back(dist[i]);
                        vdf.push_back(b - a);
                    }
                }
                ch.Add(other,od,ov,FHChartKind::Line);
                FHChartSeries & sd = ch.Add("B - A",ddf,vdf,FHChartKind::Line);
                sd.y2 = true;
                sd.color = 0xD7301FFF;
                ch.y2label = "B - A";
                ch.title = "A: " + cs.a + "   B: " + cs.b;
            }
        }
        if(!val.empty())
        {
            double mn = *std::min_element(val.begin(),val.end()), mx = *std::max_element(val.begin(),val.end());
            ch.note = FHLengthText(total) + ", " + std::to_string(val.size()) + " values from " + FHNum(mn) + " to " + FHNum(mx);
        }
        t.chart_along = ch;
        t.profile_note = val.empty()? "The line is outside the layer (or all no data)" : "";
    }else if(is_cog)
    {
        //read tile by tile from its source: in the background
        std::vector<double> lon,lat,dist;
        FHProfileSamples(t.profile_pts,120,lon,lat,dist);
        t.profile_busy = true;
        t.profile_note = "Reading the values...";
        FFUIWindow * w = m_Window;
        std::shared_ptr<FHLayerTools> keep = m_LT;
        FHRunInBackground([w, keep, lname, lon, lat, dist, total, key]()
        {
            std::vector<double> dd,val;
            for(size_t i = 0; i < lon.size(); i++)
            {
                double v = 0.0;
                if(w->CogValueAt(lname,lon[i],lat[i],v) && std::isfinite(v))
                {
                    dd.push_back(dist[i]);
                    val.push_back(v);
                }
            }
            UIPost([keep, lname, dd, val, total, key]()
            {
                keep->profile_busy = false;
                if(keep->profile_made_for != key)
                {
                    //another line was drawn meanwhile
                    keep->profile_made_for.clear();
                    return;
                }
                FHChart ch;
                ch.title = lname;
                ch.xlabel = "Distance (m)";
                ch.ylabel = lname;
                ch.Add(lname,dd,val,FHChartKind::Area);
                ch.note = FHLengthText(total) + ", " + std::to_string(val.size()) + " values";
                keep->chart_along = ch;
                keep->profile_note = val.empty()? "No values along the line" : "";
            });
        },"a lookup along a layer");
    }else
    {
        t.profile_note = "This layer has no values to take a profile of";
    }
}

void FHShell::DrawProfile()
{
    FHLayerTools & t = LT();
    const FHUI::Palette & c = FHUI::Colors();
    float s = FHUI::Scale();
    if(!t.profile_on)
    {
        return;
    }
    ImGuiIO & io = ImGui::GetIO();
    //drawing: clicks add points, a double click or Enter ends the line
    if(m_MapTool == MapTool::Profile && t.profile_drawing)
    {
        if(m_CursorOnMap && !io.WantCaptureMouse && ImGui::IsMouseReleased(ImGuiMouseButton_Left) && !ImGui::IsMouseDragPastThreshold(ImGuiMouseButton_Left,6.0f * s))
        {
            if(t.profile_pts.empty() || std::fabs(t.profile_pts.back().first - m_CursorLon) > 1e-12 || std::fabs(t.profile_pts.back().second - m_CursorLat) > 1e-12)
            {
                t.profile_pts.push_back({m_CursorLon,m_CursorLat});
            }
        }
        bool done = (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) && m_CursorOnMap && !io.WantCaptureMouse) ||
                    (ImGui::IsKeyPressed(ImGuiKey_Enter,false) && !io.WantTextInput);
        if(done && t.profile_pts.size() >= 2)
        {
            t.profile_drawing = false;
            StopMapTool();
        }
    }else if(t.profile_drawing)
    {
        //the tool was stopped (Esc): keep a line of two or more points
        t.profile_drawing = false;
        m_Window->GetMapWidget()->SetLeftDragBlocked(false);
        if(t.profile_pts.size() < 2)
        {
            t.profile_on = false;
            return;
        }
    }

    //the line on the map
    ImDrawList * fg = ImGui::GetBackgroundDrawList();
    fg->PushClipRect(m_MapMin,m_MapMax,true);
    std::vector<ImVec2> sp;
    for(const auto & p : t.profile_pts)
    {
        ImVec2 q;
        if(LonLatToScreen(p.first,p.second,q))
        {
            sp.push_back(q);
        }
    }
    if(t.profile_drawing && m_CursorOnMap && !sp.empty())
    {
        sp.push_back(io.MousePos);
    }
    ImU32 col = ImGui::ColorConvertFloat4ToU32(c.accent), white = IM_COL32(255,255,255,255);
    if(sp.size() >= 2)
    {
        fg->AddPolyline(sp.data(),(int)(sp.size()),IM_COL32(255,255,255,200),0,5.0f * s);
        fg->AddPolyline(sp.data(),(int)(sp.size()),col,0,2.5f * s);
    }
    for(size_t i = 0; i < sp.size(); i++)
    {
        fg->AddCircleFilled(sp[i],5.5f * s,white);
        fg->AddCircleFilled(sp[i],3.5f * s,col);
    }
    if(sp.size() >= 2)
    {
        fg->AddText(ImVec2(sp.front().x + 8.0f * s,sp.front().y - 20.0f * s),white,"A");
        fg->AddText(ImVec2(sp.back().x + 8.0f * s,sp.back().y - 20.0f * s),white,"B");
    }
    //the mouse on the map near the line: its distance along the line, a marker in the chart
    t.profile_map_d = std::nan("");
    if(!t.profile_drawing && m_CursorOnMap && !io.WantCaptureMouse && sp.size() == t.profile_pts.size() && sp.size() >= 2)
    {
        double best = 1e30, done = 0.0, at = 0.0;
        for(size_t i = 1; i < sp.size(); i++)
        {
            double l = FHGroundDistance(t.profile_pts[i - 1].first,t.profile_pts[i - 1].second,t.profile_pts[i].first,t.profile_pts[i].second);
            ImVec2 a = sp[i - 1], b = sp[i], m = io.MousePos;
            double vx = b.x - a.x, vy = b.y - a.y, L2 = vx * vx + vy * vy;
            double f = L2 > 0.0? std::clamp(((m.x - a.x) * vx + (m.y - a.y) * vy)/L2,0.0,1.0) : 0.0;
            double px = a.x + vx * f - m.x, py = a.y + vy * f - m.y, dd = px * px + py * py;
            if(dd < best) { best = dd; at = done + f * l; }
            done += l;
        }
        if(best < (14.0 * s) * (14.0 * s))
        {
            t.profile_map_d = at;
        }
    }
    fg->PopClipRect();

    UpdateProfile();

    //the panel at the bottom of the map
    float left = m_MapMin.x + LayersOnSide() + 12.0f * s;
    float right = m_MapMax.x - (DrawerOnSide()? m_DrawerWidth : 0.0f) - 12.0f * s;
    float w = std::max(360.0f * s,std::min(900.0f * s,right - left));
    float h = std::min(t.profile_height * s,(m_MapMax.y - m_MapMin.y) * 0.6f);
    ImGui::SetNextWindowPos(ImVec2(left,MapBottom() - 12.0f * s),ImGuiCond_Always,ImVec2(0.0f,1.0f));
    ImGui::SetNextWindowSize(ImVec2(w,h));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding,8.0f * s);
    ImGui::Begin("##profile",nullptr,ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(c.accent,"%s",ICON_LC_CHART_SPLINE);
    ImGui::SameLine();
    ImGui::PushFont(FHUI::Font(FHUI::FontBold));
    ImGui::TextUnformatted("Profile");
    ImGui::PopFont();
    ImGui::SameLine(0,14.0f * s);
    //what the profile is of: the simulation, or a layer
    std::string cur = t.profile_sim? std::string("Live simulation") : (t.profile_layer.empty()? std::string("(choose a layer)") : t.profile_layer);
    ImGui::SetNextItemWidth(220.0f * s);
    if(ImGui::BeginCombo("##pof",cur.c_str()))
    {
        if(m_Sim && ImGui::Selectable("Live simulation",t.profile_sim))
        {
            t.profile_sim = true;
            t.profile_made_for.clear();
            t.profile_count = (size_t)(-1);
        }
        for(const std::shared_ptr<UILayer> & l : m_Window->Layers())
        {
            if(!l || l == m_Window->m_BaseLayer)
            {
                continue;
            }
            FFUIWindow::CogLayer cg;
            if(FHRasterOf(l) == nullptr && dynamic_cast<FHImageLayer *>(l.get()) == nullptr && !m_Window->GetCogLayer(l->GetName(),cg))
            {
                continue;
            }
            if(ImGui::Selectable(l->GetName().c_str(),!t.profile_sim && l->GetName() == t.profile_layer))
            {
                t.profile_sim = false;
                t.profile_layer = l->GetName();
                t.profile_made_for.clear();
            }
        }
        ImGui::EndCombo();
    }
    if(t.profile_sim && m_Sim)
    {
        ImGui::SameLine(0,10.0f * s);
        if(ImGui::RadioButton("Along the line",t.profile_tab == 0)) t.profile_tab = 0;
        ImGui::SameLine();
        if(ImGui::RadioButton("Through the line",t.profile_tab == 1)) t.profile_tab = 1;
    }
    float bs = ImGui::GetFrameHeight();
    ImGui::SameLine(ImGui::GetWindowWidth() - 3.0f * bs - 22.0f * s);
    if(FHUI::IconButton(ICON_LC_PENCIL_LINE,"Draw another line",t.profile_drawing,bs))
    {
        std::string layer = t.profile_layer;
        bool sim = t.profile_sim;
        StartProfile(layer);
        t.profile_sim = sim;
    }
    ImGui::SameLine(0,4.0f * s);
    if(FHUI::IconButton(t.profile_height > 400.0f? ICON_LC_MINIMIZE_2 : ICON_LC_MAXIMIZE_2,"Larger or smaller",false,bs))
    {
        t.profile_height = t.profile_height > 400.0f? 300.0f : 520.0f;
    }
    ImGui::SameLine(0,4.0f * s);
    if(FHUI::IconButton(ICON_LC_X,"Close",false,bs))
    {
        t.profile_on = false;
        if(m_MapTool == MapTool::Profile)
        {
            StopMapTool();
        }
    }
    if(t.profile_drawing)
    {
        ImGui::TextColored(c.text_secondary,"Click on the map for the points of the line, a double click (or Enter) ends it.");
        // (the same with buttons, for a finger)
        ImGui::BeginDisabled(t.profile_pts.size() < 2);
        if(FHUI::PrimaryButton(ICON_LC_CHECK "  Finish the line"))
        {
            t.profile_drawing = false;
            StopMapTool();
        }
        ImGui::EndDisabled();
        ImGui::SameLine(0,6.0f * s);
        ImGui::BeginDisabled(t.profile_pts.empty());
        if(FHUI::SecondaryButton(ICON_LC_UNDO_2 "  Remove the last point"))
        {
            t.profile_pts.pop_back();
        }
        ImGui::EndDisabled();
    }else
    {
        if(t.profile_sim && m_Sim)
        {
            //the time, the same as of the map
            std::vector<double> times = m_Sim->HistoryTimes();
            double tmax = times.empty()? 0.0 : times.back()/3600.0;
            float hv = (float)(m_SimSeek >= 0.0? m_SimSeek : m_SimSnap.time/3600.0);
            bool livef = m_SimSeek < 0.0;
            if(ImGui::Checkbox("Live##plive",&livef))
            {
                m_SimSeek = livef? -1.0 : hv;
            }
            ImGui::SameLine();
            ImGui::SetNextItemWidth(-1);
            if(ImGui::SliderFloat("##ptime",&hv,0.0f,(float)(std::max(0.001,tmax)),"%.2f h"))
            {
                m_SimSeek = hv;
            }
        }
        if(!t.profile_note.empty())
        {
            ImGui::TextColored(c.text_secondary,"%s",t.profile_note.c_str());
        }
        t.profile_hover = std::nan("");
        bool along = !(t.profile_sim && t.profile_tab == 1);
        const FHChart & ch = along? t.chart_along : t.chart_through;
        if(!ch.series.empty())
        {
            // along the line: the chart and the map follow each other: the mouse in the chart is a point on the map, the
            //mouse on the map near the line a marker in the chart
            FHChartOptions o;
            if(along)
            {
                o.hover_x = &t.profile_hover;
                o.mark_x = t.profile_map_d;
            }
            FHDrawChart(along? "##pchart" : "##pchart_through",ch,std::max(120.0f * s,ImGui::GetContentRegionAvail().y - (ch.note.empty()? 4.0f : 28.0f) * s),o);
            if(!along) t.profile_hover = std::nan("");
        }
    }
    ImGui::End();
    ImGui::PopStyleVar();

    //the point of the chart under the mouse on the map, with its value
    double hlon, hlat;
    ImVec2 hp;
    if(!t.profile_drawing && std::isfinite(t.profile_hover) && FHProfileAt(t.profile_pts,t.profile_hover,hlon,hlat) && LonLatToScreen(hlon,hlat,hp))
    {
        ImDrawList * dl = ImGui::GetForegroundDrawList();
        dl->PushClipRect(m_MapMin,m_MapMax,true);
        dl->AddCircleFilled(hp,9.0f * s,IM_COL32(255,255,255,235));
        dl->AddCircleFilled(hp,6.0f * s,col);
        dl->AddCircle(hp,13.0f * s,col,0,1.5f * s);
        std::string label = FHLengthText(t.profile_hover);
        for(const FHChartSeries & se : t.chart_along.series)
        {
            for(size_t i = 0; i < se.x.size() && i < se.y.size(); i++)
            {
                if(se.x[i] == t.profile_hover) { label += "   " + FHChartNumber(se.y[i]); break; }
            }
            break;
        }
        ImVec2 ts = ImGui::CalcTextSize(label.c_str()), tp(hp.x + 16.0f * s,hp.y - ts.y - 10.0f * s);
        dl->AddRectFilled(ImVec2(tp.x - 6.0f * s,tp.y - 3.0f * s),ImVec2(tp.x + ts.x + 6.0f * s,tp.y + ts.y + 3.0f * s),IM_COL32(15,23,42,200),4.0f * s);
        dl->AddText(tp,white,label.c_str());
        dl->PopClipRect();
    }
}

// --- editing of rasters -------------------------------------------------------------------------------------------------

void FHShell::StartRasterEdit(const std::string & layer)
{
    FHLayerTools & t = LT();
    std::shared_ptr<UILayer> l = FHLayerNamed(m_Window,layer);
    //an image (its colors): its first band as a raster layer (hidden), the brushes on all its bands
    if(l && dynamic_cast<FHImageLayer *>(l.get()) != nullptr)
    {
        std::vector<std::shared_ptr<DataItem>> bands = FHImageBands(m_Window,layer);
        if(bands.empty())
        {
            Message("Edit","The bands of this image are not in the data",2);
            return;
        }
        std::shared_ptr<UILayer> bl = FHLayerNamed(m_Window,bands[0]->Name());
        if(!bl)
        {
            // a layer for the editing only: hidden, not in the list, removed when the editing ends
            m_Window->ShowData(bands[0],false);
            bl = FHLayerNamed(m_Window,bands[0]->Name());
            if(bl) bl->SetActive(false);
            if(t.edit_helper && t.edit_helper != bl) m_Window->RemoveLayer(t.edit_helper);
            t.edit_helper = bl;
        }
        if(!bl)
        {
            Message("Edit","The image could not be edited",2);
            return;
        }
        StartRasterEdit(bands[0]->Name());
        // the image and its bands as this layer has them: also when the layer was renamed, or its bands have no name of
        //the image, as the colors of a raster of several bands
        if(t.edit_layer == bands[0]->Name())
        {
            GeoMapf * m0 = bands[0]->As<GeoMapf>();
            bool same = bands.size() >= 2;
            for(const auto & b : bands) if(b->As<GeoMapf>()->nrRows() != m0->nrRows() || b->As<GeoMapf>()->nrCols() != m0->nrCols()) same = false;
            if(same)
            {
                t.edit_image = layer;
                t.edit_bands.clear();
                for(const auto & b : bands) t.edit_bands.push_back(b->As<GeoMapf>());
                t.edit_band = 0;
                if(t.values.size() != t.edit_bands.size())
                {
                    t.image_bytes = bands[0]->GetMeta("range","") == "0 255";
                    t.values.assign(t.edit_bands.size(),t.image_bytes? 255.0f : 1.0f);
                    if(t.image_bytes) t.tolerance = 30.0f;
                }
                t.all_bands = true;
            }
        }
        return;
    }
    MapRasterLayer * ras = FHRasterOf(l);
    if(ras == nullptr)
    {
        Message("Edit","This layer is not a raster",2);
        return;
    }
    RasterDataProvider * rp = ras->m_RasterDataProvider.get();
    if(!rp->IsMemoryMap())
    {
        //the cells in memory (once): editing needs them
        double cells = (double)(rp->GetTotalSizeX(0)) * rp->GetTotalSizeY(0);
        if(cells > 1.2e9)
        {
            Message("Edit","This raster is too large to edit in memory (" + FHNum(cells/1e6,4) + " million cells); clip it first",2);
            return;
        }
        if(!rp->SetInMemory())
        {
            Message("Edit","The raster could not be read into memory",2);
            return;
        }
    }
    if(rp->GetMemoryMap(0) == nullptr)
    {
        Message("Edit","The raster has no values in memory",2);
        return;
    }
    StopMapTool();
    t.edit_layer = layer;
    t.undo.clear();
    t.redo.clear();
    t.stroke = FHEditPatch();
    t.stroke_on = false;
    t.edit_dirty = false;
    t.edit_strokes = 0;
    //a band of an image: the brushes on all its bands (the image shows the edits)
    t.edit_image.clear();
    t.edit_bands.clear();
    t.band_strokes.clear();
    t.sel.clear();
    t.sel_count = 0;
    t.sel_r1 = -1;
    if(std::shared_ptr<DataItem> di = GetDataCatalog().Find(layer))
    {
        std::string img = di->GetMeta("image","");
        std::vector<std::shared_ptr<DataItem>> bands;
        if(!img.empty()) for(const auto & it : GetDataCatalog().Items()) if(it && it->GetMeta("image","") == img && it->As<GeoMapf>()) bands.push_back(it);
        std::sort(bands.begin(),bands.end(),[](const auto & a, const auto & b) { return std::atoi(a->GetMeta("band","0").c_str()) < std::atoi(b->GetMeta("band","0").c_str()); });
        GeoMapf * m0 = rp->GetMemoryMap(0);
        bool same = bands.size() >= 2;
        for(const auto & b : bands) if(b->As<GeoMapf>()->nrRows() != m0->nrRows() || b->As<GeoMapf>()->nrCols() != m0->nrCols()) same = false;
        if(same)
        {
            t.edit_image = img;
            t.image_bytes = di->GetMeta("range","") == "0 255";
            for(size_t b = 0; b < bands.size(); b++)
            {
                t.edit_bands.push_back(bands[b]->As<GeoMapf>());
                if(bands[b]->Name() == layer) t.edit_band = (int)(b);
            }
            t.values.assign(t.edit_bands.size(),t.image_bytes? 255.0f : 1.0f);
            t.all_bands = true;
            if(t.image_bytes) t.tolerance = 30.0f;
        }
    }
    //a value to start with: the middle of the colors
    MapLayerStyle * st = ras->GetStyleRP();
    if(st->m_Intervalb1.m_max > st->m_Intervalb1.m_min)
    {
        t.value = (float)(0.5 * (st->m_Intervalb1.m_min + st->m_Intervalb1.m_max));
    }
    m_MapTool = MapTool::EditRaster;
    m_Window->GetMapWidget()->SetLeftDragBlocked(true);
}

// the patch covers the rectangle (grown with a margin, the cells before the stroke are kept)
static void FHPatchCover(FHEditPatch & p, GeoMapf * m, int r0, int c0, int r1, int c1)
{
    r0 = std::max(0,r0); c0 = std::max(0,c0);
    r1 = std::min(m->nrRows() - 1,r1); c1 = std::min(m->nrCols() - 1,c1);
    if(r1 < r0 || c1 < c0)
    {
        return;
    }
    if(!p.Empty() && r0 >= p.r0 && r1 <= p.r1 && c0 >= p.c0 && c1 <= p.c1)
    {
        return;
    }
    FHEditPatch n;
    int margin = std::max(8,std::max(r1 - r0,c1 - c0));
    n.r0 = std::max(0,(p.Empty()? r0 : std::min(p.r0,r0)) - margin);
    n.c0 = std::max(0,(p.Empty()? c0 : std::min(p.c0,c0)) - margin);
    n.r1 = std::min(m->nrRows() - 1,(p.Empty()? r1 : std::max(p.r1,r1)) + margin);
    n.c1 = std::min(m->nrCols() - 1,(p.Empty()? c1 : std::max(p.c1,c1)) + margin);
    n.before.resize((size_t)(n.Rows()) * n.Cols());
    n.weight.assign((size_t)(n.Rows()) * n.Cols(),0.0f);
    for(int r = n.r0; r <= n.r1; r++)
    {
        float * dst = &n.before[(size_t)(r - n.r0) * n.Cols()];
        if(!p.Empty() && r >= p.r0 && r <= p.r1)
        {
            //the part that was covered: the values before the stroke and its weights; the rest is still as before
            for(int c = n.c0; c <= n.c1; c++)
            {
                if(c >= p.c0 && c <= p.c1)
                {
                    size_t k = (size_t)(r - p.r0) * p.Cols() + (c - p.c0);
                    dst[c - n.c0] = p.before[k];
                    n.weight[(size_t)(r - n.r0) * n.Cols() + (c - n.c0)] = p.weight[k];
                }else
                {
                    dst[c - n.c0] = m->data[r][c];
                }
            }
        }else
        {
            std::memcpy(dst,&m->data[r][n.c0],sizeof(float) * n.Cols());
        }
    }
    p = std::move(n);
}

// the distance of a cell to the center of the brush relative to its radius (cr, cc: the center in cells, fractions):
// the cells with a center within the radius are under the brush, and the cell under the center always is (a brush of
// one cell changes exactly the cell under the cursor)
static double FHBrushCellDistance(int r, int c, double cr, double cc, double R)
{
    if(r == (int)(std::floor(cr)) && c == (int)(std::floor(cc)))
    {
        return 0.0;
    }
    if(R <= 0.5)
    {
        // the smallest brush: only that cell
        return 2.0;
    }
    return std::sqrt((r + 0.5 - cr) * (r + 0.5 - cr) + (c + 0.5 - cc) * (c + 0.5 - cc))/R;
}

// one stamp of the brush at a cell position (fractions of cells), (dr,dc): the movement since the last stamp
static void FHBrushStamp(FHLayerTools & t, GeoMapf * m, double cr, double cc, double dr, double dc)
{
    double R = std::max(0.5,(double)(t.radius));
    int r0 = (int)(std::floor(cr - R)), r1 = (int)(std::ceil(cr + R));
    int c0 = (int)(std::floor(cc - R)), c1 = (int)(std::ceil(cc + R));
    int pad = (t.brush == FHBrush::Blur || t.brush == FHBrush::Smooth)? 2 : (t.brush == FHBrush::Drag? (int)(std::ceil(std::max(std::fabs(dr),std::fabs(dc)))) + 1 : 0);
    FHPatchCover(t.stroke,m,r0 - pad,c0 - pad,r1 + pad,c1 + pad);
    FHEditPatch & p = t.stroke;
    if(p.Empty())
    {
        return;
    }
    r0 = std::max(r0,p.r0); r1 = std::min(r1,p.r1);
    c0 = std::max(c0,p.c0); c1 = std::min(c1,p.c1);
    if(r1 < r0 || c1 < c0)
    {
        return;
    }
    auto weight = [&](int r, int c) -> float
    {
        double d = FHBrushCellDistance(r,c,cr,cc,R);
        if(d > 1.0)
        {
            return 0.0f;
        }
        if(!t.soft)
        {
            return 1.0f;
        }
        double f = 1.0 - d * d;
        return (float)(f * f);
    };
    float strength = std::max(0.0f,std::min(1.0f,t.strength));
    if(t.brush == FHBrush::Paint || t.brush == FHBrush::Add || t.brush == FHBrush::Subtract || t.brush == FHBrush::Erase || t.brush == FHBrush::Fill)
    {
        //from the values before the stroke and the largest weight so far: going over a cell twice in one stroke does
        //not add twice
        for(int r = r0; r <= r1; r++)
        {
            for(int c = c0; c <= c1; c++)
            {
                float w = weight(r,c);
                if(w <= 0.0f)
                {
                    continue;
                }
                size_t k = (size_t)(r - p.r0) * p.Cols() + (c - p.c0);
                p.weight[k] = std::max(p.weight[k],w * strength);
                float W = p.weight[k];
                float o = p.before[k];
                bool mv = pcr::isMV(o) || !std::isfinite(o);
                float & v = m->data[r][c];
                switch(t.brush)
                {
                    case FHBrush::Paint:
                        if(t.paint_mv)
                        {
                            if(W > 0.5f) pcr::setMV(v);
                        }else if(mv)
                        {
                            if(t.over_nodata && W > 0.5f) v = t.value;
                        }else
                        {
                            v = o + (t.value - o) * W;
                        }
                        break;
                    case FHBrush::Add:
                        if(!mv) v = o + t.value * W;
                        break;
                    case FHBrush::Subtract:
                        if(!mv) v = o - t.value * W;
                        break;
                    case FHBrush::Erase:
                        if(W > 0.5f) pcr::setMV(v);
                        break;
                    case FHBrush::Fill:
                        if(mv && W > 0.0f) v = t.value;
                        break;
                    default:
                        break;
                }
            }
        }
        return;
    }
    //the brushes that work on the values as they are now: from a copy of the cells around the brush
    int wr0 = std::max(p.r0,r0 - pad), wr1 = std::min(p.r1,r1 + pad), wc0 = std::max(p.c0,c0 - pad), wc1 = std::min(p.c1,c1 + pad);
    int wrn = wr1 - wr0 + 1, wcn = wc1 - wc0 + 1;
    std::vector<float> src((size_t)(wrn) * wcn);
    for(int r = wr0; r <= wr1; r++)
    {
        std::memcpy(&src[(size_t)(r - wr0) * wcn],&m->data[r][wc0],sizeof(float) * wcn);
    }
    auto at = [&](int r, int c, float & out) -> bool
    {
        if(r < wr0 || r > wr1 || c < wc0 || c > wc1)
        {
            return false;
        }
        out = src[(size_t)(r - wr0) * wcn + (c - wc0)];
        return !pcr::isMV(out) && std::isfinite(out);
    };
    if(t.brush == FHBrush::Smooth)
    {
        //toward the mean under the brush (flattens)
        double sum = 0.0, ws = 0.0;
        for(int r = r0; r <= r1; r++)
        {
            for(int c = c0; c <= c1; c++)
            {
                float w = weight(r,c), v;
                if(w > 0.0f && at(r,c,v))
                {
                    sum += v * w;
                    ws += w;
                }
            }
        }
        if(ws <= 0.0)
        {
            return;
        }
        float mean = (float)(sum/ws);
        for(int r = r0; r <= r1; r++)
        {
            for(int c = c0; c <= c1; c++)
            {
                float w = weight(r,c) * strength * 0.35f, v;
                if(w > 0.0f && at(r,c,v))
                {
                    m->data[r][c] = v + (mean - v) * w;
                }
            }
        }
    }else if(t.brush == FHBrush::Blur)
    {
        //the mean of the cell and its neighbours (two cells around): softens edges, keeps the shape
        for(int r = r0; r <= r1; r++)
        {
            for(int c = c0; c <= c1; c++)
            {
                float w = weight(r,c) * strength, v;
                if(w <= 0.0f || !at(r,c,v))
                {
                    continue;
                }
                double sum = 0.0, ws = 0.0;
                for(int dr2 = -2; dr2 <= 2; dr2++)
                {
                    for(int dc2 = -2; dc2 <= 2; dc2++)
                    {
                        float nv;
                        if(at(r + dr2,c + dc2,nv))
                        {
                            double gw = std::exp(-(dr2 * dr2 + dc2 * dc2)/3.0);
                            sum += nv * gw;
                            ws += gw;
                        }
                    }
                }
                if(ws > 0.0)
                {
                    m->data[r][c] = v + ((float)(sum/ws) - v) * w;
                }
            }
        }
    }else if(t.brush == FHBrush::Drag)
    {
        //the values move along with the brush (smudge)
        for(int r = r0; r <= r1; r++)
        {
            for(int c = c0; c <= c1; c++)
            {
                float w = weight(r,c) * strength, v;
                if(w <= 0.0f || !at(r,c,v))
                {
                    continue;
                }
                double sr = r - dr, sc = c - dc;
                int ir = (int)(std::floor(sr)), ic = (int)(std::floor(sc));
                double fr = sr - ir, fc = sc - ic;
                float a,b,cc2,d;
                if(at(ir,ic,a) && at(ir,ic + 1,b) && at(ir + 1,ic,cc2) && at(ir + 1,ic + 1,d))
                {
                    float sv = (float)((a * (1 - fc) + b * fc) * (1 - fr) + (cc2 * (1 - fc) + d * fc) * fr);
                    m->data[r][c] = v + (sv - v) * w;
                }
            }
        }
    }
}

static void FHPatchApply(GeoMapf * m, const FHEditPatch & p, bool after)
{
    // the other bands of an image first
    for(const FHEditPatch & e : p.extra)
    {
        if(e.map != nullptr) FHPatchApply(e.map,e,after);
    }
    const std::vector<float> & v = after? p.after : p.before;
    if(p.Empty() || v.size() != (size_t)(p.Rows()) * p.Cols())
    {
        return;
    }
    for(int r = p.r0; r <= p.r1 && r < m->nrRows(); r++)
    {
        std::memcpy(&m->data[r][p.c0],&v[(size_t)(r - p.r0) * p.Cols()],sizeof(float) * p.Cols());
    }
}

// one stamp of the brush on the edited map, and on the other bands of its image (with the value of each band)
static void FHStampAll(FHLayerTools & t, GeoMapf * m, double cr, double cc, double dr, double dc)
{
    bool multi = !t.edit_image.empty() && t.all_bands && t.edit_bands.size() > 1;
    float keep = t.value;
    if(multi && t.edit_band < (int)(t.values.size())) t.value = t.values[(size_t)(t.edit_band)];
    FHBrushStamp(t,m,cr,cc,dr,dc);
    if(multi)
    {
        if(t.band_strokes.size() != t.edit_bands.size()) t.band_strokes.assign(t.edit_bands.size(),FHEditPatch());
        for(size_t b = 0; b < t.edit_bands.size(); b++)
        {
            if((int)(b) == t.edit_band) continue;
            std::swap(t.stroke,t.band_strokes[b]);
            t.value = b < t.values.size()? t.values[b] : keep;
            FHBrushStamp(t,t.edit_bands[b],cr,cc,dr,dc);
            std::swap(t.stroke,t.band_strokes[b]);
        }
    }
    t.value = keep;
}

// the bands that magic select and the image use: the edited map (as it is now) in the place of its band
static std::vector<GeoMapf *> FHEditBands(FHLayerTools & t, GeoMapf * m)
{
    if(t.edit_image.empty() || !t.all_bands || t.edit_bands.size() < 2) return {m};
    std::vector<GeoMapf *> b = t.edit_bands;
    if(t.edit_band >= 0 && t.edit_band < (int)(b.size())) b[(size_t)(t.edit_band)] = m;
    return b;
}

// magic select: the cells within the tolerance of the value (of the color: the distance over the bands) of the cell
// (r, c), connected to it or anywhere; in a window of 1025 x 1025 cells around it, or (global) the whole grid
static void FHMagicSelect(FHLayerTools & t, GeoMapf * m, int r, int c, bool global)
{
    std::vector<GeoMapf *> bands = FHEditBands(t,m);
    int R = m->nrRows(), C = m->nrCols();
    const int L = 512;
    t.sel_r0 = global? 0 : std::max(0,r - L); t.sel_r1 = global? R - 1 : std::min(R - 1,r + L);
    t.sel_c0 = global? 0 : std::max(0,c - L); t.sel_c1 = global? C - 1 : std::min(C - 1,c + L);
    int nr = t.sel_r1 - t.sel_r0 + 1, nc = t.sel_c1 - t.sel_c0 + 1;
    t.sel.assign((size_t)(nr) * nc,0);
    t.sel_count = 0;
    std::vector<float> v0(bands.size());
    bool mv0 = false;
    for(size_t b = 0; b < bands.size(); b++) { v0[b] = bands[b]->data[r][c]; if(pcr::isMV(v0[b]) || !std::isfinite(v0[b])) mv0 = true; }
    double tol2 = (double)(t.tolerance) * t.tolerance;
    // a cell without data selects the cells without data
    auto like = [&](int rr, int cc) -> bool
    {
        bool mv = false;
        double d2 = 0.0;
        for(size_t b = 0; b < bands.size(); b++)
        {
            float v = bands[b]->data[rr][cc];
            if(pcr::isMV(v) || !std::isfinite(v)) { mv = true; break; }
            double d = (double)(v) - v0[b];
            d2 += d * d;
        }
        return mv0? mv : (!mv && d2 <= tol2);
    };
    if(!t.contiguous)
    {
        for(int rr = t.sel_r0; rr <= t.sel_r1; rr++) for(int cc = t.sel_c0; cc <= t.sel_c1; cc++)
        {
            if(like(rr,cc)) { t.sel[(size_t)(rr - t.sel_r0) * nc + (cc - t.sel_c0)] = 1; t.sel_count++; }
        }
        return;
    }
    std::vector<int> stack;
    stack.push_back((r - t.sel_r0) * nc + (c - t.sel_c0));
    t.sel[(size_t)(stack.back())] = 1;
    while(!stack.empty())
    {
        int k = stack.back();
        stack.pop_back();
        t.sel_count++;
        int rr = k / nc, cc = k % nc;
        const int dr[4] = {-1,1,0,0}, dcs[4] = {0,0,-1,1};
        for(int i = 0; i < 4; i++)
        {
            int r2 = rr + dr[i], c2 = cc + dcs[i];
            if(r2 < 0 || c2 < 0 || r2 >= nr || c2 >= nc) continue;
            size_t j = (size_t)(r2) * nc + c2;
            if(t.sel[j] || !like(r2 + t.sel_r0,c2 + t.sel_c0)) continue;
            t.sel[j] = 1;
            stack.push_back((int)(j));
        }
    }
}

void FHShell::DrawRasterEdit()
{
    FHLayerTools & t = LT();
    const FHUI::Palette & c = FHUI::Colors();
    float s = FHUI::Scale();
    if(t.edit_layer.empty())
    {
        return;
    }
    std::shared_ptr<UILayer> l = FHLayerNamed(m_Window,t.edit_layer);
    MapRasterLayer * ras = FHRasterOf(l);
    GeoMapf * m = ras != nullptr && ras->m_RasterDataProvider->IsMemoryMap()? ras->m_RasterDataProvider->GetMemoryMap(0) : nullptr;
    if(m == nullptr)
    {
        //the layer was removed
        t.edit_layer.clear();
        if(t.edit_helper)
        {
            m_Window->RemoveLayer(t.edit_helper);
            t.edit_helper.reset();
        }
        if(m_MapTool == MapTool::EditRaster) StopMapTool();
        return;
    }
    ImGuiIO & io = ImGui::GetIO();
    bool tool_on = m_MapTool == MapTool::EditRaster;
    bool multi = !t.edit_image.empty() && t.all_bands && t.edit_bands.size() > 1;
    // the colors of the image after its bands were edited
    auto update_image = [&]()
    {
        if(t.edit_image.empty()) return;
        if(std::shared_ptr<UILayer> il = FHLayerNamed(m_Window,t.edit_image))
        {
            if(FHImageLayer * im = dynamic_cast<FHImageLayer *>(il.get()))
            {
                std::vector<GeoMapf *> b = t.edit_bands;
                if(t.edit_band >= 0 && t.edit_band < (int)(b.size())) b[(size_t)(t.edit_band)] = m;
                im->Update(b);
            }
        }
    };
    auto end_stroke = [&]()
    {
        if(!t.stroke_on)
        {
            return;
        }
        t.stroke_on = false;
        FHEditPatch & p = t.stroke;
        // the stroke in the other bands of the image: kept whole, with the values after it
        std::vector<FHEditPatch> extra;
        for(size_t b = 0; b < t.band_strokes.size(); b++)
        {
            FHEditPatch & q = t.band_strokes[b];
            if(q.Empty() || b >= t.edit_bands.size()) continue;
            FHEditPatch e;
            e.r0 = q.r0; e.r1 = q.r1; e.c0 = q.c0; e.c1 = q.c1;
            e.map = t.edit_bands[b];
            e.before = std::move(q.before);
            e.after.resize(e.before.size());
            for(int r = e.r0; r <= e.r1; r++) std::memcpy(&e.after[(size_t)(r - e.r0) * e.Cols()],&e.map->data[r][e.c0],sizeof(float) * e.Cols());
            extra.push_back(std::move(e));
        }
        t.band_strokes.clear();
        if(!extra.empty() && p.Empty())
        {
            FHEditPatch u;
            u.extra = std::move(extra);
            t.undo.push_back(std::move(u));
            t.redo.clear();
            t.edit_dirty = true;
            t.edit_strokes++;
        }
        if(!p.Empty())
        {
            //only the rows and columns that changed are kept
            int rr0 = p.r1 + 1, rr1 = p.r0 - 1, cc0 = p.c1 + 1, cc1 = p.c0 - 1;
            for(int r = p.r0; r <= p.r1; r++)
            {
                for(int cc = p.c0; cc <= p.c1; cc++)
                {
                    float a = p.before[(size_t)(r - p.r0) * p.Cols() + (cc - p.c0)], b = m->data[r][cc];
                    if(std::memcmp(&a,&b,sizeof(float)) != 0)
                    {
                        rr0 = std::min(rr0,r); rr1 = std::max(rr1,r);
                        cc0 = std::min(cc0,cc); cc1 = std::max(cc1,cc);
                    }
                }
            }
            if(rr1 < rr0 && !extra.empty())
            {
                // only the other bands changed
                FHEditPatch u;
                u.extra = std::move(extra);
                t.undo.push_back(std::move(u));
                t.redo.clear();
                t.edit_dirty = true;
                t.edit_strokes++;
            }
            if(rr1 >= rr0 && cc1 >= cc0)
            {
                FHEditPatch u;
                u.extra = std::move(extra);
                u.r0 = rr0; u.r1 = rr1; u.c0 = cc0; u.c1 = cc1;
                u.before.resize((size_t)(u.Rows()) * u.Cols());
                u.after.resize(u.before.size());
                for(int r = rr0; r <= rr1; r++)
                {
                    std::memcpy(&u.before[(size_t)(r - rr0) * u.Cols()],&p.before[(size_t)(r - p.r0) * p.Cols() + (cc0 - p.c0)],sizeof(float) * u.Cols());
                    std::memcpy(&u.after[(size_t)(r - rr0) * u.Cols()],&m->data[r][cc0],sizeof(float) * u.Cols());
                }
                t.undo.push_back(std::move(u));
                t.redo.clear();
                t.edit_dirty = true;
                t.edit_strokes++;
                //at most about 400 MB of steps back
                size_t bytes = 0;
                for(const FHEditPatch & q : t.undo) bytes += q.Bytes();
                while(bytes > (size_t)(400) * 1024 * 1024 && t.undo.size() > 1)
                {
                    bytes -= t.undo.front().Bytes();
                    t.undo.erase(t.undo.begin());
                }
            }
        }
        t.stroke = FHEditPatch();
        update_image();
    };

    //the selection of magic select on the map: its cells lightly filled (when large enough on the screen), else its frame
    if(t.sel_count > 0 && t.sel_r1 >= t.sel_r0)
    {
        ImDrawList * fg = ImGui::GetBackgroundDrawList();
        fg->PushClipRect(m_MapMin,m_MapMax,true);
        auto corner = [&](int r, int cc, ImVec2 & q) -> bool
        {
            double lon,lat;
            return LayerToLonLat(l,m->west() + cc * m->cellSizeX(),m->north() + r * m->cellSizeY(),lon,lat) && LonLatToScreen(lon,lat,q);
        };
        ImVec2 a0, a1;
        bool big = corner(t.sel_r0,t.sel_c0,a0) && corner(t.sel_r0 + 1,t.sel_c0 + 1,a1) && std::fabs(a1.x - a0.x) >= 3.0f * s;
        int nc = t.sel_c1 - t.sel_c0 + 1;
        ImU32 fill = IM_COL32(37,99,235,90), edge = IM_COL32(255,255,255,220);
        if(big && t.sel_count <= 60000)
        {
            for(int r = t.sel_r0; r <= t.sel_r1; r++) for(int cc = t.sel_c0; cc <= t.sel_c1; cc++)
            {
                if(!t.sel[(size_t)(r - t.sel_r0) * nc + (cc - t.sel_c0)]) continue;
                ImVec2 p00, p01, p11, p10;
                if(corner(r,cc,p00) && corner(r,cc + 1,p01) && corner(r + 1,cc + 1,p11) && corner(r + 1,cc,p10))
                {
                    if(p11.x < m_MapMin.x || p00.x > m_MapMax.x || std::max(p00.y,p11.y) < m_MapMin.y || std::min(p00.y,p11.y) > m_MapMax.y) continue;
                    fg->AddQuadFilled(p00,p01,p11,p10,fill);
                }
            }
        }else
        {
            // the frame of the cells that are selected
            int r0 = t.sel_r1, r1 = t.sel_r0, c0 = t.sel_c1, c1 = t.sel_c0;
            for(int r = t.sel_r0; r <= t.sel_r1; r++) for(int cc = t.sel_c0; cc <= t.sel_c1; cc++) if(t.sel[(size_t)(r - t.sel_r0) * nc + (cc - t.sel_c0)]) { r0 = std::min(r0,r); r1 = std::max(r1,r); c0 = std::min(c0,cc); c1 = std::max(c1,cc); }
            ImVec2 q0, q1, q2, q3;
            if(r1 >= r0 && corner(r0,c0,q0) && corner(r0,c1 + 1,q1) && corner(r1 + 1,c1 + 1,q2) && corner(r1 + 1,c0,q3))
            {
                fg->AddQuadFilled(q0,q1,q2,q3,IM_COL32(37,99,235,40));
                fg->AddQuad(q0,q1,q2,q3,edge,1.5f * s);
            }
        }
        fg->PopClipRect();
    }
    if(t.magic_ask)
    {
        ImGui::OpenPopup("Select over the whole grid?###magicask");
        t.magic_ask = false;
    }
    if(ImGui::BeginPopupModal("Select over the whole grid?###magicask",nullptr,ImGuiWindowFlags_AlwaysAutoResize))
    {
        double cells = (double)(m->nrRows()) * m->nrCols();
        ImGui::PushTextWrapPos(420.0f * s);
        ImGui::TextUnformatted(("This grid has " + FHNum(cells / 1e6,4) + " million cells. A selection over all of them can take very long and needs much memory; near the click (512 cells around it) is quick.").c_str());
        ImGui::PopTextWrapPos();
        if(FHUI::PrimaryButton("Near the click"))
        {
            if(t.ask_r >= 0) FHMagicSelect(t,m,t.ask_r,t.ask_c,false);
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if(FHUI::SecondaryButton("The whole grid anyway"))
        {
            if(t.ask_r >= 0) FHMagicSelect(t,m,t.ask_r,t.ask_c,true);
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if(FHUI::SecondaryButton("Cancel")) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }

    //the brush on the map
    double lx = 0.0, ly = 0.0;
    bool on = tool_on && m_CursorOnMap && !io.WantCaptureMouse && LonLatToLayer(l,m_CursorLon,m_CursorLat,lx,ly);
    double fc = on? (lx - m->west())/m->cellSizeX() : 0.0;
    double fr = on? (ly - m->north())/m->cellSizeY() : 0.0;
    if(on)
    {
        //the outline of the brush: the exact cells it changes (their outline, the cells lightly filled) when they are
        //large enough on the screen, else a circle
        ImDrawList * fg = ImGui::GetBackgroundDrawList();
        fg->PushClipRect(m_MapMin,m_MapMax,true);
        bool cells_drawn = false;
        {
            double R = std::max(0.5,(double)(t.radius));
            int r0 = (int)(std::floor(fr - R)), r1 = (int)(std::ceil(fr + R));
            int c0 = (int)(std::floor(fc - R)), c1 = (int)(std::ceil(fc + R));
            int nr = r1 - r0 + 1, nc = c1 - c0 + 1;
            // the screen positions of the cell corners around the brush
            auto corner = [&](int r, int c, ImVec2 & q) -> bool
            {
                double lon,lat;
                return LayerToLonLat(l,m->west() + c * m->cellSizeX(),m->north() + r * m->cellSizeY(),lon,lat) && LonLatToScreen(lon,lat,q);
            };
            ImVec2 qa, qb;
            if(nr * nc <= 4096 && corner(r0,c0,qa) && corner(r0 + 1,c0 + 1,qb) && std::fabs(qb.x - qa.x) >= 4.0f * s)
            {
                std::vector<ImVec2> pts((size_t)(nr + 1) * (nc + 1));
                std::vector<char> okp(pts.size(),0);
                for(int r = 0; r <= nr; r++)
                    for(int c = 0; c <= nc; c++)
                        okp[(size_t)(r) * (nc + 1) + c] = corner(r0 + r,c0 + c,pts[(size_t)(r) * (nc + 1) + c]);
                auto in = [&](int r, int c) -> bool
                {
                    if(r < r0 || c < c0 || r > r1 || c > c1 || r < 0 || c < 0 || r >= m->nrRows() || c >= m->nrCols()) return false;
                    return FHBrushCellDistance(r,c,fr,fc,R) <= 1.0;
                };
                auto P = [&](int r, int c) -> const ImVec2 & { return pts[(size_t)(r - r0) * (nc + 1) + (c - c0)]; };
                auto OK = [&](int r, int c) -> bool { return okp[(size_t)(r - r0) * (nc + 1) + (c - c0)] != 0; };
                for(int r = r0; r <= r1; r++)
                {
                    for(int c = c0; c <= c1; c++)
                    {
                        if(!in(r,c) || !OK(r,c) || !OK(r + 1,c + 1) || !OK(r,c + 1) || !OK(r + 1,c)) continue;
                        fg->AddQuadFilled(P(r,c),P(r,c + 1),P(r + 1,c + 1),P(r + 1,c),IM_COL32(255,255,255,40));
                        // the edges to cells outside the brush: the outline
                        auto edge = [&](const ImVec2 & a, const ImVec2 & b)
                        {
                            fg->AddLine(a,b,IM_COL32(0,0,0,170),3.0f * s);
                            fg->AddLine(a,b,IM_COL32(255,255,255,240),1.5f * s);
                        };
                        if(!in(r - 1,c)) edge(P(r,c),P(r,c + 1));
                        if(!in(r + 1,c)) edge(P(r + 1,c),P(r + 1,c + 1));
                        if(!in(r,c - 1)) edge(P(r,c),P(r + 1,c));
                        if(!in(r,c + 1)) edge(P(r,c + 1),P(r + 1,c + 1));
                    }
                }
                cells_drawn = true;
            }
        }
        std::vector<ImVec2> ring;
        for(int i = 0; i <= 40; i++)
        {
            double a = 2.0 * M_PI * i/40.0;
            double x = m->west() + (fc + std::cos(a) * t.radius) * m->cellSizeX();
            double y = m->north() + (fr + std::sin(a) * t.radius) * m->cellSizeY();
            double lon,lat;
            ImVec2 q;
            if(LayerToLonLat(l,x,y,lon,lat) && LonLatToScreen(lon,lat,q))
            {
                ring.push_back(q);
            }
        }
        if(ring.size() > 2 && !cells_drawn)
        {
            fg->AddPolyline(ring.data(),(int)(ring.size()),IM_COL32(0,0,0,160),0,3.0f * s);
            fg->AddPolyline(ring.data(),(int)(ring.size()),IM_COL32(255,255,255,235),0,1.5f * s);
        }
        fg->PopClipRect();

        bool inside = fc >= -t.radius && fr >= -t.radius && fc <= m->nrCols() + t.radius && fr <= m->nrRows() + t.radius;
        if(ImGui::IsMouseClicked(ImGuiMouseButton_Left) && inside)
        {
            int ir = (int)(std::floor(fr)), ic = (int)(std::floor(fc));
            bool in_grid = ir >= 0 && ic >= 0 && ir < m->nrRows() && ic < m->nrCols();
            if(t.brush == FHBrush::Pick || io.KeyAlt)
            {
                //the value under the cursor becomes the value of the brush (of every band of an image: its color)
                if(in_grid && !pcr::isMV(m->data[ir][ic]))
                {
                    t.value = m->data[ir][ic];
                    if(multi)
                    {
                        std::vector<GeoMapf *> b = FHEditBands(t,m);
                        t.values.resize(b.size());
                        for(size_t k2 = 0; k2 < b.size(); k2++) if(!pcr::isMV(b[k2]->data[ir][ic])) t.values[k2] = b[k2]->data[ir][ic];
                    }
                    if(t.brush == FHBrush::Pick) t.brush = FHBrush::Paint;
                }
            }else if(t.brush == FHBrush::Magic)
            {
                //the selection; over the whole of a large grid only after the question (it can take long)
                if(in_grid)
                {
                    double cells = (double)(m->nrRows()) * m->nrCols();
                    if(t.magic_global && cells > 4.0e6)
                    {
                        t.magic_ask = true;
                        t.ask_r = ir;
                        t.ask_c = ic;
                    }else
                    {
                        FHMagicSelect(t,m,ir,ic,t.magic_global);
                    }
                }
            }else
            {
                t.stroke_on = true;
                t.stroke = FHEditPatch();
                t.last_r = fr;
                t.last_c = fc;
                t.band_strokes.clear();
                FHStampAll(t,m,fr,fc,0.0,0.0);
                ras->m_DoDirectReplaceBufferUpdate = true; TerrainLayerEdited(ras->GetName());
            }
        }else if(t.stroke_on && ImGui::IsMouseDown(ImGuiMouseButton_Left))
        {
            //stamps along the movement, close enough for a smooth line
            double dr = fr - t.last_r, dc = fc - t.last_c;
            double dist = std::sqrt(dr * dr + dc * dc);
            double step = std::max(0.5,t.radius * (t.brush == FHBrush::Drag? 0.2 : 0.3));
            if(dist >= step)
            {
                int n = std::min(400,(int)(dist/step));
                for(int i = 1; i <= n; i++)
                {
                    double pr = t.last_r + dr * i/(double)(n), pc = t.last_c + dc * i/(double)(n);
                    FHStampAll(t,m,pr,pc,dr/n,dc/n);
                }
                t.last_r = fr;
                t.last_c = fc;
                ras->m_DoDirectReplaceBufferUpdate = true; TerrainLayerEdited(ras->GetName());
            }else if(t.brush == FHBrush::Smooth || t.brush == FHBrush::Blur)
            {
                //these keep working while the brush is held in place
                FHStampAll(t,m,fr,fc,0.0,0.0);
                ras->m_DoDirectReplaceBufferUpdate = true; TerrainLayerEdited(ras->GetName());
            }
        }
        //the size of the brush with the wheel and ctrl, or the [ and ] keys
        if(!io.WantTextInput)
        {
            if(ImGui::IsKeyPressed(ImGuiKey_LeftBracket)) t.radius = std::max(0.5f,t.radius/1.25f);
            if(ImGui::IsKeyPressed(ImGuiKey_RightBracket)) t.radius = std::min(500.0f,t.radius * 1.25f);
        }
    }
    if(t.stroke_on && !ImGui::IsMouseDown(ImGuiMouseButton_Left))
    {
        end_stroke();
    }
    auto undo = [&]()
    {
        if(t.undo.empty()) return;
        FHPatchApply(m,t.undo.back(),false);
        t.redo.push_back(std::move(t.undo.back()));
        t.undo.pop_back();
        update_image();
        ras->m_DoDirectReplaceBufferUpdate = true; TerrainLayerEdited(ras->GetName());
        t.edit_dirty = true;
    };
    auto redo = [&]()
    {
        if(t.redo.empty()) return;
        FHPatchApply(m,t.redo.back(),true);
        t.undo.push_back(std::move(t.redo.back()));
        t.redo.pop_back();
        update_image();
        ras->m_DoDirectReplaceBufferUpdate = true; TerrainLayerEdited(ras->GetName());
        t.edit_dirty = true;
    };
    if(tool_on && io.KeyCtrl && !io.WantTextInput && !t.stroke_on)
    {
        if(ImGui::IsKeyPressed(ImGuiKey_Z,true) && !io.KeyShift) undo();
        if(ImGui::IsKeyPressed(ImGuiKey_Y,true) || (io.KeyShift && ImGui::IsKeyPressed(ImGuiKey_Z,true))) redo();
    }

    //the panel
    float left = m_MapMin.x + LayersOnSide() + 12.0f * s;
    ImGui::SetNextWindowPos(ImVec2(left,m_MapMin.y + 12.0f * s),ImGuiCond_Appearing);
    ImGui::SetNextWindowSize(FHUI::FitScreen(ImVec2(300.0f * s,0.0f)));
    FHUI::CapNextWindow();
    bool open = true;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding,8.0f * s);
    ImGui::Begin("Edit raster###rasteredit",&open,ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize);
    ImGui::TextColored(c.text_secondary,"%s",t.edit_layer.c_str());
    if(!tool_on)
    {
        if(FHUI::PrimaryButton(ICON_LC_BRUSH "  Continue editing",ImVec2(-1,0)))
        {
            StopMapTool();
            m_MapTool = MapTool::EditRaster;
            m_Window->GetMapWidget()->SetLeftDragBlocked(true);
        }
    }
    struct BrushInfo { FHBrush b; const char * icon; const char * name; const char * tip; };
    static const BrushInfo brushes[] = {
        {FHBrush::Paint,ICON_LC_BRUSH,"Paint","Sets the cells to the value"},
        {FHBrush::Add,ICON_LC_PLUS,"Add","Adds the value (once per stroke, less at the soft edge)"},
        {FHBrush::Subtract,ICON_LC_MINUS,"Subtract","Subtracts the value"},
        {FHBrush::Smooth,ICON_LC_WAVES,"Smooth","Toward the mean under the brush (flattens)"},
        {FHBrush::Blur,ICON_LC_DROPLET,"Blur","Softens differences between neighbours"},
        {FHBrush::Drag,ICON_LC_HAND,"Drag","Moves the values along with the brush"},
        {FHBrush::Erase,ICON_LC_ERASER,"Erase","Sets the cells to no data"},
        {FHBrush::Fill,ICON_LC_PAINT_BUCKET,"Fill","Gives cells without data the value"},
        {FHBrush::Pick,ICON_LC_PIPETTE,"Pick","Takes the value of a cell (also Alt + click with any brush)"},
        {FHBrush::Magic,ICON_LC_WAND_SPARKLES,"Magic select","Selects the cells like the clicked one (within the tolerance), then fill them or make them no data"}
    };
    float bw = ImGui::GetFrameHeight() * 1.25f;
    int k = 0;
    for(const BrushInfo & b : brushes)
    {
        if(k % 5 != 0) ImGui::SameLine(0,4.0f * s);
        if(FHUI::IconButton(b.icon,(std::string(b.name) + ": " + b.tip).c_str(),t.brush == b.b,bw))
        {
            t.brush = b.b;
        }
        k++;
    }
    for(const BrushInfo & b : brushes)
    {
        if(b.b == t.brush)
        {
            ImGui::PushFont(FHUI::Font(FHUI::FontBold));
            ImGui::TextUnformatted(b.name);
            ImGui::PopFont();
            ImGui::SameLine();
            ImGui::PushTextWrapPos(0);
            ImGui::TextColored(c.text_secondary,"%s",b.tip);
            ImGui::PopTextWrapPos();
        }
    }
    if(!t.edit_image.empty())
    {
        std::string l2 = "All " + std::to_string(t.edit_bands.size()) + " bands of " + t.edit_image;
        if(ImGui::Checkbox(l2.c_str(),&t.all_bands)) { t.sel.clear(); t.sel_count = 0; t.sel_r1 = -1; }
        FHUI::Tooltip("The brushes, the value and magic select work on every band of the image (its colors); off: only this band");
    }
    double cell_m = m->CellSizeXApproximateMeters();
    if(t.brush == FHBrush::Magic)
    {
        //magic select: the tolerance, connected or anywhere, near the click or the whole grid
        ImGui::TextColored(c.text_secondary,multi? "Tolerance (distance of the colors)" : "Tolerance (difference of the values)");
        ImGui::SetNextItemWidth(-1);
        ImGui::DragFloat("##tol",&t.tolerance,t.image_bytes? 0.5f : 0.01f * std::max(1e-6f,std::fabs(t.value)) + 0.001f,0.0f,1e9f,"%.4g");
        ImGui::Checkbox("Connected cells only",&t.contiguous);
        FHUI::Tooltip("On: the cells that touch the clicked one (through cells like it), as a flood fill; off: every cell like it");
        ImGui::Checkbox("The whole grid",&t.magic_global);
        double cells = (double)(m->nrRows()) * m->nrCols();
        FHUI::Tooltip(cells > 4.0e6? "Off: within 512 cells of the click (quick). On: the whole grid, which on a grid this large can be very slow; it asks first" : "Off: within 512 cells of the click. On: the whole grid");
        if(t.sel_count > 0)
        {
            ImGui::TextColored(c.text_secondary,"%s cells selected",FHNum((double)(t.sel_count),6).c_str());
            float hw2 = (ImGui::GetContentRegionAvail().x - 6.0f * s) * 0.5f;
            // the selected cells as one step back
            auto apply = [&](bool to_mv)
            {
                std::vector<GeoMapf *> bands = FHEditBands(t,m);
                int nc = t.sel_c1 - t.sel_c0 + 1;
                FHEditPatch u;
                for(size_t b = 0; b < bands.size(); b++)
                {
                    FHEditPatch e;
                    e.r0 = t.sel_r0; e.r1 = t.sel_r1; e.c0 = t.sel_c0; e.c1 = t.sel_c1;
                    e.map = bands[b];
                    e.before.resize((size_t)(e.Rows()) * e.Cols());
                    for(int r = e.r0; r <= e.r1; r++) std::memcpy(&e.before[(size_t)(r - e.r0) * e.Cols()],&bands[b]->data[r][e.c0],sizeof(float) * e.Cols());
                    float v = (multi && b < t.values.size())? t.values[b] : t.value;
                    for(int r = e.r0; r <= e.r1; r++) for(int cc = e.c0; cc <= e.c1; cc++)
                    {
                        if(!t.sel[(size_t)(r - t.sel_r0) * nc + (cc - t.sel_c0)]) continue;
                        if(to_mv) pcr::setMV(bands[b]->data[r][cc]); else bands[b]->data[r][cc] = v;
                    }
                    e.after.resize(e.before.size());
                    for(int r = e.r0; r <= e.r1; r++) std::memcpy(&e.after[(size_t)(r - e.r0) * e.Cols()],&bands[b]->data[r][e.c0],sizeof(float) * e.Cols());
                    if(bands[b] == m)
                    {
                        e.map = nullptr;
                        e.extra = std::move(u.extra);
                        u = std::move(e);
                    }else
                    {
                        u.extra.push_back(std::move(e));
                    }
                }
                t.undo.push_back(std::move(u));
                t.redo.clear();
                t.edit_dirty = true;
                t.edit_strokes++;
                ras->m_DoDirectReplaceBufferUpdate = true; TerrainLayerEdited(ras->GetName());
                update_image();
            };
            if(FHUI::SecondaryButton(ICON_LC_PAINT_BUCKET "  Fill",ImVec2(hw2,0))) apply(false);
            FHUI::Tooltip(multi? "The selected cells get the color below" : "The selected cells get the value below");
            ImGui::SameLine(0,6.0f * s);
            if(FHUI::SecondaryButton(ICON_LC_ERASER "  No data",ImVec2(hw2,0))) apply(true);
            if(FHUI::SecondaryButton(ICON_LC_LAYERS "  As a mask map",ImVec2(hw2,0)))
            {
                //the selection as a map of 1 (selected) and 0, in the data
                GeoMapf * mk = m->GetCopy0();
                int nc = t.sel_c1 - t.sel_c0 + 1;
                for(int r = t.sel_r0; r <= t.sel_r1; r++) for(int cc = t.sel_c0; cc <= t.sel_c1; cc++) if(t.sel[(size_t)(r - t.sel_r0) * nc + (cc - t.sel_c0)]) mk->data[r][cc] = 1.0f;
                std::string n = GetDataCatalog().UniqueName(t.edit_layer + " selection");
                if(std::shared_ptr<DataItem> it = GetDataCatalog().Add<GeoMapf>(mk,n,"Selections","The cells of a magic selection of " + t.edit_layer,""))
                {
                    m_Window->ShowData(it,false);
                }
            }
            ImGui::SameLine(0,6.0f * s);
            if(FHUI::SecondaryButton(ICON_LC_X "  Clear",ImVec2(hw2,0))) { t.sel.clear(); t.sel_count = 0; t.sel_r1 = -1; }
        }else
        {
            ImGui::PushTextWrapPos(0);
            ImGui::TextColored(c.text_secondary,"Click a cell to select the cells like it.");
            ImGui::PopTextWrapPos();
        }
    }
    ImGui::BeginDisabled(t.brush == FHBrush::Magic);
    ImGui::TextColored(c.text_secondary,"Brush size");
    ImGui::SetNextItemWidth(-1);
    char fmt[64];
    std::snprintf(fmt,sizeof(fmt),"%%.1f cells  (%s)",FHLengthText(2.0 * t.radius * cell_m).c_str());
    ImGui::SliderFloat("##radius",&t.radius,0.5f,300.0f,fmt,ImGuiSliderFlags_Logarithmic);
    FHUI::Tooltip("The radius of the brush in cells; the keys [ and ] make it smaller and larger");
    ImGui::EndDisabled();
    bool has_value = t.brush == FHBrush::Paint || t.brush == FHBrush::Add || t.brush == FHBrush::Subtract || t.brush == FHBrush::Fill || t.brush == FHBrush::Pick || t.brush == FHBrush::Magic;
    if(has_value && multi)
    {
        //the value of every band: a color for an image of bytes, else a number per band
        ImGui::TextColored(c.text_secondary,t.image_bytes? "Color" : "Values of the bands");
        if(t.values.size() < t.edit_bands.size()) t.values.resize(t.edit_bands.size(),0.0f);
        if(t.image_bytes && t.values.size() >= 3)
        {
            float col[4] = {t.values[0] / 255.0f,t.values[1] / 255.0f,t.values[2] / 255.0f,t.values.size() >= 4? t.values[3] / 255.0f : 1.0f};
            ImGui::SetNextItemWidth(-1);
            bool ch = t.values.size() >= 4? ImGui::ColorEdit4("##col",col,ImGuiColorEditFlags_AlphaBar) : ImGui::ColorEdit3("##col",col);
            if(ch) for(size_t b = 0; b < t.values.size() && b < 4; b++) t.values[b] = std::round(std::clamp(col[b],0.0f,1.0f) * 255.0f);
        }else
        {
            for(size_t b = 0; b < t.values.size(); b++)
            {
                ImGui::PushID((int)(b));
                ImGui::SetNextItemWidth(-1);
                std::string f2 = "band " + std::to_string(b + 1) + ": %.6g";
                ImGui::InputFloat("##bv",&t.values[b],0.0f,0.0f,f2.c_str());
                ImGui::PopID();
            }
        }
    }else if(has_value)
    {
        bool no_value = t.brush == FHBrush::Paint && t.paint_mv;
        ImGui::TextColored(c.text_secondary,"Value");
        ImGui::SetNextItemWidth(-1);
        ImGui::BeginDisabled(no_value);
        ImGui::InputFloat("##value",&t.value,0.0f,0.0f,no_value? "no data" : "%.6g");
        ImGui::EndDisabled();
        if(t.brush == FHBrush::Paint)
        {
            ImGui::Checkbox("Paint no data (missing value)",&t.paint_mv);
            FHUI::Tooltip("The brush sets the cells to no data (a missing value), as the eraser does");
        }
    }
    if(t.brush != FHBrush::Erase && t.brush != FHBrush::Fill && t.brush != FHBrush::Pick)
    {
        ImGui::TextColored(c.text_secondary,"Strength");
        ImGui::SetNextItemWidth(-1);
        ImGui::SliderFloat("##strength",&t.strength,0.02f,1.0f,"%.2f");
    }
    ImGui::Checkbox("Soft edge",&t.soft);
    if(t.brush == FHBrush::Paint && !t.paint_mv)
    {
        ImGui::SameLine();
        ImGui::Checkbox("Also over cells without data",&t.over_nodata);
        FHUI::Tooltip("Painting also gives cells that have no data the value");
    }
    ImGui::Separator();
    float hw = (ImGui::GetContentRegionAvail().x - 6.0f * s) * 0.5f;
    ImGui::BeginDisabled(t.undo.empty());
    if(FHUI::SecondaryButton(ICON_LC_UNDO_2 "  Undo",ImVec2(hw,0))) undo();
    ImGui::EndDisabled();
    ImGui::SameLine(0,6.0f * s);
    ImGui::BeginDisabled(t.redo.empty());
    if(FHUI::SecondaryButton(ICON_LC_REDO_2 "  Redo",ImVec2(hw,0))) redo();
    ImGui::EndDisabled();
    std::string file = GetUIScriptHost().layer_file? GetUIScriptHost().layer_file(t.edit_layer) : std::string();
    bool local = !file.empty() && file.find("://") == std::string::npos;
    auto to_catalog = [&]()
    {
        //the data of the catalog with this name gets the edited values (tools and scripts use that)
        if(std::shared_ptr<DataItem> di = GetDataCatalog().Find(t.edit_layer))
        {
            GeoMapf * cm = di->As<GeoMapf>();
            if(cm != nullptr && cm != m && cm->nrRows() == m->nrRows() && cm->nrCols() == m->nrCols())
            {
                for(int r = 0; r < m->nrRows(); r++)
                {
                    std::memcpy(cm->data[r],m->data[r],sizeof(float) * m->nrCols());
                }
            }
        }
        m_LegendRanges.erase(t.edit_layer);
    };
    if(local)
    {
        if(FHUI::PrimaryButton(ICON_LC_SAVE "  Save to the file",ImVec2(-1,0)))
        {
            t.edit_confirm_save = true;
            ImGui::OpenPopup("Overwrite the file?");
        }
        FHUI::Tooltip(file.c_str());
    }
    // an image: all its bands as one image file, PNG, JPEG, ... as it was opened
    bool editing_image = !t.edit_image.empty() && t.edit_bands.size() >= 3;
    auto image_bands = [&]()
    {
        std::vector<GeoMapf *> b = t.edit_bands;
        if(t.edit_band >= 0 && t.edit_band < (int)(b.size())) b[(size_t)(t.edit_band)] = m;
        return b;
    };
    if(FHUI::SecondaryButton(ICON_LC_SAVE_ALL "  Save as...",ImVec2(-1,0)))
    {
        to_catalog();
        if(editing_image)
        {
            std::vector<std::string> res = openFileDialog({{"png","PNG"},{"jpg","JPEG"},{"webp","WebP"},{"tif","GeoTIFF"}},true,false);
            if(!res.empty())
            {
                std::string out = res[0], err;
                if(std::filesystem::path(out).extension().empty()) out += ".png";
                if(FHWriteImage(image_bands(),out,err))
                {
                    t.edit_dirty = false;
                    Message("Saved",out,1);
                }else
                {
                    Message("Not saved",err,2);
                }
            }
        }else
        {
            OpenSaveLayerModal(t.edit_layer,false);
            t.edit_dirty = false;
        }
    }
    FHUI::CenterNextWindow();
    if(ImGui::BeginPopupModal("Overwrite the file?",nullptr,ImGuiWindowFlags_AlwaysAutoResize))
    {
        ImGui::PushTextWrapPos(420.0f * s);
        ImGui::TextUnformatted("The edited values are written over the file:");
        ImGui::TextColored(c.text_secondary,"%s",file.c_str());
        ImGui::PopTextWrapPos();
        ImGui::Spacing();
        if(FHUI::PrimaryButton("Overwrite",ImVec2(140.0f * s,0)))
        {
            to_catalog();
            std::string ext = std::filesystem::path(file).extension().string();
            std::transform(ext.begin(),ext.end(),ext.begin(),::tolower);
            std::string drv = ext == ".asc"? "AAIGrid" : (ext == ".map"? "PCRaster" : (ext == ".img"? "HFA" : "GTiff"));
            // an image: all its bands in its own format; a raster: its values
            std::string werr;
            int rc = editing_image? (FHWriteImage(image_bands(),file,werr)? 0 : 1) : writeRaster(*m,file,drv,0,true);
            if(rc == 0)
            {
                t.edit_dirty = false;
                Message("Saved",file,1);
                GetCommandLog().Add("ui","// edited values of " + t.edit_layer + " saved to " + file,1);
            }else
            {
                Message("Not saved","The file could not be written: " + file,2);
            }
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if(FHUI::SecondaryButton("Cancel",ImVec2(120.0f * s,0)))
        {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    ImGui::TextColored(t.edit_dirty? c.warning : c.text_secondary,"%s",t.edit_dirty? "Changes not saved" : (t.edit_strokes > 0? "Saved" : "Left button: brush. Right button or wheel: move the map."));
    ImGui::End();
    ImGui::PopStyleVar();
    if(!open)
    {
        end_stroke();
        to_catalog();
        if(t.edit_dirty)
        {
            Message("Editing closed","The changes are on the map and in the data, not in a file yet (Save as in the menu of the layer)",0);
        }
        t.edit_layer.clear();
        if(t.edit_helper)
        {
            m_Window->RemoveLayer(t.edit_helper);
            t.edit_helper.reset();
        }
        t.undo.clear();
        t.redo.clear();
        if(m_MapTool == MapTool::EditRaster)
        {
            StopMapTool();
        }
    }
}

// --- editing of vectors -------------------------------------------------------------------------------------------------

void FHShell::StartVectorEdit(const std::string & layer)
{
    FHLayerTools & t = LT();
    std::shared_ptr<UILayer> l = FHLayerNamed(m_Window,layer);
    MapVectorLayer * vec = FHVectorOf(l);
    if(vec == nullptr || vec->m_VectorDataProvider->GetShapeFile(0) == nullptr)
    {
        Message("Edit","The shapes of this layer are not in memory",2);
        return;
    }
    // a large layer: the features of the view are read into memory and edited there
    if(fhvec::LargeVector * lv = FHLargeOf(vec))
    {
        double x0, y0, x1, y1;
        std::string err;
        if(!ViewInLayer(l,x0,y0,x1,y1) || !lv->BeginEdit(fhvec::Box(x0,y0,x1,y1),err))
        {
            Message("Edit",err.empty()? std::string("Zoom in to the area to edit") : err,2);
            return;
        }
    }
    StopMapTool();
    t.vedit_layer = layer;
    t.vsel = nullptr;
    t.vdrag_x = nullptr;
    t.vdrag_y = nullptr;
    t.vnew.clear();
    t.vundo.clear();
    t.vedit_dirty = false;
    t.vtool = 0;
    m_MapTool = MapTool::EditVector;
    m_Window->GetMapWidget()->SetLeftDragBlocked(true);
}

void FHShell::DrawVectorEdit()
{
    FHLayerTools & t = LT();
    const FHUI::Palette & c = FHUI::Colors();
    float s = FHUI::Scale();
    if(t.vedit_layer.empty())
    {
        return;
    }
    std::shared_ptr<UILayer> l = FHLayerNamed(m_Window,t.vedit_layer);
    MapVectorLayer * vec = FHVectorOf(l);
    ShapeFile * sf = vec != nullptr? vec->m_VectorDataProvider->GetShapeFile(0) : nullptr;
    if(sf == nullptr)
    {
        t.vedit_layer.clear();
        if(m_MapTool == MapTool::EditVector) StopMapTool();
        return;
    }
    if(sf->GetLayerCount() == 0)
    {
        sf->AddLayer(new ShapeLayer());
    }
    ShapeLayer * sl = sf->GetLayer(0);
    ImGuiIO & io = ImGui::GetIO();
    bool tool_on = m_MapTool == MapTool::EditVector;
    auto changed = [&]()
    {
        vec->m_DoDirectReplaceBufferUpdate = true;
        // a large layer keeps the extent of its file; its shapes in memory are a part of it
        if(!vec->IsLarge()) vec->SetExtent(sf->GetAndCalcBoundingBox());
        t.vedit_dirty = true;
    };
    auto snapshot = [&]()
    {
        //a copy before a change (undo), at most 20 and only of data that is not huge
        if(sf->GetVertexCount() < 2000000)
        {
            t.vundo.push_back(std::shared_ptr<ShapeFile>(sf->GetCopy()));
            if(t.vundo.size() > 20) t.vundo.erase(t.vundo.begin());
        }
    };
    //a feature of the selection is still there?
    if(t.vsel != nullptr && sl->HasFeature(t.vsel) < 0)
    {
        t.vsel = nullptr;
    }

    double lx = 0.0, ly = 0.0;
    bool on = tool_on && m_CursorOnMap && !io.WantCaptureMouse && LonLatToLayer(l,m_CursorLon,m_CursorLat,lx,ly);
    //the size of some pixels in the coordinates of the layer (to hit points and lines)
    double tol = 0.0;
    if(on)
    {
        double lon2,lat2,x2,y2;
        if(ScreenToLonLat(ImVec2(io.MousePos.x + 8.0f * s * FHUI::HitScale(),io.MousePos.y),lon2,lat2) && LonLatToLayer(l,lon2,lat2,x2,y2))
        {
            tol = std::sqrt((x2 - lx) * (x2 - lx) + (y2 - ly) * (y2 - ly));
        }
    }
    auto finish_new = [&]()
    {
        size_t need = t.vtool == 3? 2 : 3;
        if(t.vnew.size() >= need)
        {
            snapshot();
            Feature * f = new Feature();
            if(t.vtool == 3)
            {
                LSMLine * line = new LSMLine();
                for(const auto & p : t.vnew) line->AddVertex(p.first,p.second);
                f->AddShape(line);
            }else
            {
                LSMPolygon * poly = new LSMPolygon();
                Ring * ring = new Ring();
                for(const auto & p : t.vnew) ring->AddVertex(p.first,p.second);
                ring->AddVertex(t.vnew[0].first,t.vnew[0].second);
                poly->SetExtRing(ring);
                f->AddShape(poly);
            }
            sl->AddFeature(f);
            t.vsel = f;
            changed();
        }
        t.vnew.clear();
    };
    if(on)
    {
        bool click = ImGui::IsMouseReleased(ImGuiMouseButton_Left) && !ImGui::IsMouseDragPastThreshold(ImGuiMouseButton_Left,6.0f * s);
        if(t.vtool == 0 && click)
        {
            std::vector<Feature *> hit = sl->GetFeaturesAt(LSMVector2((float)(lx),(float)(ly)),tol);
            t.vsel = hit.empty()? nullptr : hit[0];
        }else if(t.vtool == 1)
        {
            //move a vertex: the closest one of the selected feature (or of any feature) within some pixels
            if(ImGui::IsMouseClicked(ImGuiMouseButton_Left))
            {
                t.vdrag_x = nullptr;
                t.vdrag_y = nullptr;
                double best = tol * 1.5;
                for(int i = 0; i < sl->GetFeatureCount(); i++)
                {
                    Feature * f = sl->GetFeature(i);
                    if(f == nullptr || (t.vsel != nullptr && f != t.vsel))
                    {
                        continue;
                    }
                    for(int j = 0; j < f->GetShapeCount(); j++)
                    {
                        double * px = nullptr, * py = nullptr;
                        LSMVector2 v = f->GetShape(j)->GetClosestVertexP(LSMVector2((float)(lx),(float)(ly)),&px,&py);
                        if(px == nullptr || py == nullptr)
                        {
                            continue;
                        }
                        double d = std::sqrt((*px - lx) * (*px - lx) + (*py - ly) * (*py - ly));
                        if(d < best)
                        {
                            best = d;
                            t.vdrag_x = px;
                            t.vdrag_y = py;
                            t.vsel = f;
                        }
                        (void)v;
                    }
                }
                if(t.vdrag_x != nullptr)
                {
                    snapshot();
                }
            }else if(ImGui::IsMouseDown(ImGuiMouseButton_Left) && t.vdrag_x != nullptr && t.vdrag_y != nullptr)
            {
                *t.vdrag_x = lx;
                *t.vdrag_y = ly;
                changed();
            }
        }else if(t.vtool == 2 && click)
        {
            snapshot();
            Feature * f = new Feature();
            f->AddShape(new LSMPoint(lx,ly));
            sl->AddFeature(f);
            t.vsel = f;
            changed();
        }else if((t.vtool == 3 || t.vtool == 4) && click)
        {
            if(ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
            {
                finish_new();
            }else
            {
                t.vnew.push_back({lx,ly});
            }
        }
    }
    if(!ImGui::IsMouseDown(ImGuiMouseButton_Left))
    {
        t.vdrag_x = nullptr;
        t.vdrag_y = nullptr;
    }
    if(tool_on && !io.WantTextInput)
    {
        if(ImGui::IsKeyPressed(ImGuiKey_Enter,false))
        {
            finish_new();
        }
        if(ImGui::IsKeyPressed(ImGuiKey_Delete,false) && t.vsel != nullptr)
        {
            snapshot();
            sl->RemoveFeature(t.vsel);
            t.vsel = nullptr;
            changed();
        }
    }

    //on the map: the selected feature and the shape that is drawn
    ImDrawList * fg = ImGui::GetBackgroundDrawList();
    fg->PushClipRect(m_MapMin,m_MapMax,true);
    ImU32 col = ImGui::ColorConvertFloat4ToU32(c.accent);
    auto to_screen = [&](double x, double y, ImVec2 & q)
    {
        double lon,lat;
        return LayerToLonLat(l,x,y,lon,lat) && LonLatToScreen(lon,lat,q);
    };
    if(t.vsel != nullptr)
    {
        for(int j = 0; j < t.vsel->GetShapeCount(); j++)
        {
            LSMShape * sh = t.vsel->GetShape(j);
            int n = std::min(4000,sh->GetVertexCount());
            std::vector<ImVec2> pts;
            for(int i = 0; i < n; i++)
            {
                LSMVector2 v = sh->GetVertex(i);
                ImVec2 q;
                if(to_screen(v.x,v.y,q))
                {
                    pts.push_back(q);
                }
            }
            if(pts.size() >= 2)
            {
                fg->AddPolyline(pts.data(),(int)(pts.size()),IM_COL32(255,255,255,220),0,4.5f * s);
                fg->AddPolyline(pts.data(),(int)(pts.size()),col,0,2.0f * s);
            }
            if(pts.size() <= 600)
            {
                for(const ImVec2 & q : pts)
                {
                    fg->AddCircleFilled(q,4.5f * s,IM_COL32(255,255,255,255));
                    fg->AddCircleFilled(q,3.0f * s,col);
                }
            }
        }
    }
    if(!t.vnew.empty())
    {
        std::vector<ImVec2> pts;
        for(const auto & p : t.vnew)
        {
            ImVec2 q;
            if(to_screen(p.first,p.second,q)) pts.push_back(q);
        }
        if(on) pts.push_back(io.MousePos);
        if(t.vtool == 4 && pts.size() > 2) pts.push_back(pts[0]);
        if(pts.size() >= 2)
        {
            fg->AddPolyline(pts.data(),(int)(pts.size()),IM_COL32(255,255,255,220),0,4.5f * s);
            fg->AddPolyline(pts.data(),(int)(pts.size()),col,0,2.0f * s);
        }
        for(const ImVec2 & q : pts) fg->AddCircleFilled(q,3.5f * s,col);
    }
    fg->PopClipRect();

    //the panel
    float left = m_MapMin.x + LayersOnSide() + 12.0f * s;
    ImGui::SetNextWindowPos(ImVec2(left,m_MapMin.y + 12.0f * s),ImGuiCond_Appearing);
    ImGui::SetNextWindowSize(FHUI::FitScreen(ImVec2(320.0f * s,0.0f)));
    FHUI::CapNextWindow();
    bool open = true;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding,8.0f * s);
    ImGui::Begin("Edit shapes###vectoredit",&open,ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize);
    fhvec::LargeVector * lv = FHLargeOf(vec);
    if(lv != nullptr)
    {
        ImGui::TextColored(c.text_secondary,"%s  (%d features in memory, of %lld)",t.vedit_layer.c_str(),sl->GetFeatureCount(),(long long)(vec->m_VectorDataProvider->GetFeatureCount()));
        if(FHUI::SecondaryButton(ICON_LC_SCAN "  Load the features in view",ImVec2(-1,0)))
        {
            double x0, y0, x1, y1;
            std::string err;
            if(!ViewInLayer(l,x0,y0,x1,y1) || !lv->EnsureRegion(fhvec::Box(x0,y0,x1,y1),fhvec::WORK_FEATURES,err))
            {
                Message("Edit",err.empty()? std::string("Zoom in to the area to edit") : err,2);
            }
            vec->m_DoDirectReplaceBufferUpdate = true;
        }
        FHUI::Tooltip("Large file: the features of the view are edited in memory; moving the map does not add others");
    }else
    {
        ImGui::TextColored(c.text_secondary,"%s  (%d features)",t.vedit_layer.c_str(),sl->GetFeatureCount());
    }
    if(!tool_on)
    {
        if(FHUI::PrimaryButton(ICON_LC_PENCIL "  Continue editing",ImVec2(-1,0)))
        {
            StopMapTool();
            m_MapTool = MapTool::EditVector;
            m_Window->GetMapWidget()->SetLeftDragBlocked(true);
        }
    }
    struct VTool { const char * icon; const char * name; const char * tip; };
    static const VTool tools[] = {
        {ICON_LC_MOUSE_POINTER_2,"Select","Click a shape to select it; Delete removes it"},
        {ICON_LC_MOVE,"Move points","Drag a point of the selected shape (or of any shape when none is selected)"},
        {ICON_LC_MAP_PIN,"Add point","Click adds a point"},
        {ICON_LC_SPLINE,"Add line","Click the points of the line, a double click or Enter ends it"},
        {ICON_LC_PENTAGON,"Add polygon","Click the corners of the polygon, a double click or Enter closes it"}
    };
    float bw = ImGui::GetFrameHeight() * 1.25f;
    for(int i = 0; i < 5; i++)
    {
        if(i > 0) ImGui::SameLine(0,4.0f * s);
        if(FHUI::IconButton(tools[i].icon,(std::string(tools[i].name) + ": " + tools[i].tip).c_str(),t.vtool == i,bw))
        {
            t.vtool = i;
            t.vnew.clear();
        }
    }
    ImGui::PushTextWrapPos(0);
    ImGui::TextColored(c.text_secondary,"%s",tools[std::max(0,std::min(4,t.vtool))].tip);
    ImGui::PopTextWrapPos();
    //a line or polygon being drawn: ended or shortened with buttons too (a finger has no Enter, a double tap is easily missed)
    if((t.vtool == 3 || t.vtool == 4) && !t.vnew.empty())
    {
        ImGui::BeginDisabled(t.vnew.size() < (t.vtool == 3? 2u : 3u));
        if(FHUI::PrimaryButton(t.vtool == 3? ICON_LC_CHECK "  Finish the line" : ICON_LC_CHECK "  Close the polygon"))
        {
            finish_new();
        }
        ImGui::EndDisabled();
        ImGui::SameLine(0,6.0f * s);
        if(FHUI::SecondaryButton(ICON_LC_UNDO_2 "  Remove the last point"))
        {
            t.vnew.pop_back();
        }
    }
    if(t.vsel != nullptr)
    {
        ImGui::Separator();
        int fi = sl->GetIndexOfFeature(t.vsel);
        ImGui::PushFont(FHUI::Font(FHUI::FontBold));
        ImGui::Text("Feature %d",fi + 1);
        ImGui::PopFont();
        ImGui::SameLine();
        ImGui::TextColored(c.text_secondary,"%d points",(int)(t.vsel->GetVertexCount()));
        //the attributes of the feature
        int na = sl->GetNumberOfAttributes();
        if(na > 0 && fi >= 0 && ImGui::BeginTable("##attrs",2,ImGuiTableFlags_SizingStretchProp))
        {
            for(int a = 0; a < na && a < 60; a++)
            {
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::AlignTextToFramePadding();
                ImGui::TextColored(c.text_secondary,"%s",sl->GetAttributeName(a).c_str());
                ImGui::TableSetColumnIndex(1);
                std::string v = sl->GetAttributeValue(a,fi);
                ImGui::PushID(a);
                ImGui::SetNextItemWidth(-1);
                if(ImGui::InputText("##a",&v,ImGuiInputTextFlags_EnterReturnsTrue) || ImGui::IsItemDeactivatedAfterEdit())
                {
                    sl->SetFeatureAttribute(fi,a,v);
                    changed();
                }
                ImGui::PopID();
            }
            ImGui::EndTable();
        }
        if(FHUI::SecondaryButton(ICON_LC_TRASH_2 "  Remove the feature",ImVec2(-1,0)))
        {
            snapshot();
            sl->RemoveFeature(t.vsel);
            t.vsel = nullptr;
            changed();
        }
    }
    ImGui::Separator();
    ImGui::BeginDisabled(t.vundo.empty());
    if(FHUI::SecondaryButton(ICON_LC_UNDO_2 "  Undo",ImVec2(-1,0)))
    {
        sf->CopyFrom(t.vundo.back().get(),true);
        t.vundo.pop_back();
        t.vsel = nullptr;
        t.vdrag_x = nullptr;
        t.vdrag_y = nullptr;
        sl = sf->GetLayerCount() > 0? sf->GetLayer(0) : nullptr;
        changed();
    }
    ImGui::EndDisabled();
    if(FHUI::SecondaryButton(ICON_LC_TABLE "  Attribute table",ImVec2(-1,0)))
    {
        m_TableData = t.vedit_layer;
    }
    std::string file = GetUIScriptHost().layer_file? GetUIScriptHost().layer_file(t.vedit_layer) : std::string();
    bool local = !file.empty() && file.find("://") == std::string::npos;
    std::shared_ptr<fhvec::Source> lsrc = lv != nullptr? lv->GetSource() : nullptr;
    if(lv != nullptr)
    {
        // a large file: only what changed is written, into the file itself
        bool can = lsrc && lsrc->CanUpdate();
        ImGui::BeginDisabled(!can);
        if(FHUI::PrimaryButton(ICON_LC_SAVE "  Save the changes to the file",ImVec2(-1,0)))
        {
            std::string sum, err;
            if(lv->SaveEdits(sum,err))
            {
                t.vedit_dirty = false;
                Message("Saved",sum,1);
            }else
            {
                Message("Not saved",err,2);
            }
        }
        ImGui::EndDisabled();
        FHUI::Tooltip(can? file.c_str() : "This format can not be changed in place: save as a new file (GeoPackage)");
    }else if(local && FHUI::PrimaryButton(ICON_LC_SAVE "  Save to the file",ImVec2(-1,0)))
    {
        ImGui::OpenPopup("Overwrite the vector file?");
    }
    if(lv == nullptr && local) FHUI::Tooltip(file.c_str());
    if(FHUI::SecondaryButton(ICON_LC_SAVE_ALL "  Save as...",ImVec2(-1,0)))
    {
        OpenSaveLayerModal(t.vedit_layer,true);
        t.vedit_dirty = false;
    }
    if(lv != nullptr) FHUI::Tooltip("A copy of the whole file (changes that are not saved yet are not in it)");
    FHUI::CenterNextWindow();
    if(ImGui::BeginPopupModal("Overwrite the vector file?",nullptr,ImGuiWindowFlags_AlwaysAutoResize))
    {
        ImGui::PushTextWrapPos(420.0f * s);
        ImGui::TextUnformatted("The edited shapes are written over the file:");
        ImGui::TextColored(c.text_secondary,"%s",file.c_str());
        ImGui::PopTextWrapPos();
        ImGui::Spacing();
        if(FHUI::PrimaryButton("Overwrite",ImVec2(140.0f * s,0)))
        {
            SaveVector(sf,file);
            t.vedit_dirty = false;
            Message("Saved",file,1);
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if(FHUI::SecondaryButton("Cancel",ImVec2(120.0f * s,0)))
        {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    ImGui::TextColored(t.vedit_dirty? c.warning : c.text_secondary,"%s",t.vedit_dirty? "Changes not saved" : "Right button or wheel: move the map.");
    ImGui::End();
    ImGui::PopStyleVar();
    // a large layer with changes that are not in the file: save or throw them away before closing
    bool finish = !open;
    if(finish && lv != nullptr && lv->HasChanges())
    {
        ImGui::OpenPopup("Unsaved changes###vlargeclose");
        finish = false;
    }
    FHUI::CenterNextWindow();
    if(ImGui::BeginPopupModal("Unsaved changes###vlargeclose",nullptr,ImGuiWindowFlags_AlwaysAutoResize))
    {
        ImGui::PushTextWrapPos(420.0f * s);
        ImGui::TextUnformatted("The changes to the shapes are not in the file yet.");
        ImGui::PopTextWrapPos();
        ImGui::Spacing();
        if(FHUI::PrimaryButton("Save",ImVec2(120.0f * s,0)))
        {
            std::string sum, err;
            if(lv != nullptr && lv->SaveEdits(sum,err))
            {
                Message("Saved",sum,1);
                finish = true;
            }else
            {
                Message("Not saved",err,2);
            }
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if(FHUI::SecondaryButton("Discard",ImVec2(120.0f * s,0)))
        {
            // the features are read again: a selection of their indices goes
            if(m_SelLayer == t.vedit_layer) SetSelection("",{});
            finish = true;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if(FHUI::SecondaryButton("Cancel",ImVec2(120.0f * s,0)))
        {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    if(finish)
    {
        if(lv != nullptr)
        {
            lv->EndEdit();
            vec->m_DoDirectReplaceBufferUpdate = true;
        }
        t.vedit_layer.clear();
        t.vsel = nullptr;
        t.vnew.clear();
        t.vundo.clear();
        if(m_MapTool == MapTool::EditVector)
        {
            StopMapTool();
        }
    }
}

void FHShell::ShowProfile(const std::string & layer, double lon0, double lat0, double lon1, double lat1)
{
    StartProfile(layer);
    FHLayerTools & t = LT();
    t.profile_pts = {{lon0,lat0},{lon1,lat1}};
    t.profile_drawing = false;
    StopMapTool();
}

void FHShell::EditLayer(const std::string & layer)
{
    std::shared_ptr<UILayer> l = FHLayerNamed(m_Window,layer);
    if(FHVectorOf(l) != nullptr)
    {
        StartVectorEdit(layer);
    }else
    {
        StartRasterEdit(layer);
    }
}

// --- web layers ---------------------------------------------------------------------------------------------------------

// the vector tiles the user added (settings PMTilesSources: name|address|height attribute;...)
static std::vector<std::array<std::string,3>> FHPMTilesList()
{
    std::vector<std::array<std::string,3>> list;
    std::stringstream ss(GeneralSettingsManager::getInstance().getSetting<std::string>("PMTilesSources",""));
    std::string line;
    while(std::getline(ss,line,';'))
    {
        std::stringstream ls(line);
        std::array<std::string,3> e;
        std::getline(ls,e[0],'|');
        std::getline(ls,e[1],'|');
        std::getline(ls,e[2],'|');
        if(!e[0].empty() && !e[1].empty()) list.push_back(e);
    }
    return list;
}

static void FHPMTilesSave(const std::vector<std::array<std::string,3>> & list)
{
    std::string v;
    for(const auto & e : list) v += (v.empty()? "" : ";") + e[0] + "|" + e[1] + "|" + e[2];
    GeneralSettingsManager::getInstance().setSetting<std::string>("PMTilesSources",v);
}

// the web layers the user added before (settings WebLayers: kind|name|address;...), kind t (tiles) or w (wms)
static std::vector<std::array<std::string,3>> FHWebList()
{
    std::vector<std::array<std::string,3>> list;
    std::stringstream ss(GeneralSettingsManager::getInstance().getSetting<std::string>("WebLayers",""));
    std::string line;
    while(std::getline(ss,line,';'))
    {
        std::stringstream ls(line);
        std::array<std::string,3> e;
        std::getline(ls,e[0],'|');
        std::getline(ls,e[1],'|');
        std::getline(ls,e[2],'|');
        if(!e[1].empty() && !e[2].empty()) list.push_back(e);
    }
    return list;
}

static void FHWebSave(const std::vector<std::array<std::string,3>> & list)
{
    std::string v;
    for(const auto & e : list) v += (v.empty()? "" : ";") + e[0] + "|" + e[1] + "|" + e[2];
    GeneralSettingsManager::getInstance().setSetting<std::string>("WebLayers",v);
}

static std::string FHClean(std::string v)
{
    v.erase(std::remove_if(v.begin(),v.end(),[](char ch){ return ch == '|' || ch == ';'; }),v.end());
    return v;
}

void FHShell::DrawWebLayerAdd()
{
    const FHUI::Palette & c = FHUI::Colors();
    float s = FHUI::Scale();
    float w = std::min(380.0f * s,ImGui::GetIO().DisplaySize.x - 80.0f * s);
    ImGui::PushFont(FHUI::Font(FHUI::FontBold));
    ImGui::TextUnformatted("Add a web layer");
    ImGui::PopFont();
    ImGui::TextColored(c.text_secondary,"Shown above the background, below your data");
    ImGui::Spacing();
    if(ImGui::RadioButton("Map tiles",m_WebKind == 0)) m_WebKind = 0;
    ImGui::SameLine();
    if(ImGui::RadioButton("WMS",m_WebKind == 1)) m_WebKind = 1;
    ImGui::SameLine();
    if(ImGui::RadioButton("Vector tiles (PMTiles)",m_WebKind == 2)) m_WebKind = 2;
    ImGui::Separator();

    //the ones added before, a click shows them again
    if(m_WebKind == 2)
    {
        std::vector<std::array<std::string,3>> list = FHPMTilesList();
        int remove = -1;
        for(size_t i = 0; i < list.size(); i++)
        {
            ImGui::PushID((int)(i));
            if(ImGui::Selectable((std::string(ICON_LC_LAYERS "  ") + list[i][0]).c_str(),false,0,ImVec2(w - ImGui::GetFrameHeight() - 6.0f * s,0)))
            {
                m_Window->Command("AddPMTilesLayer(" + ScriptQuote(list[i][1]) + ", " + ScriptQuote(list[i][0]) + (list[i][2].empty()? std::string() : ", " + ScriptQuote(list[i][2])) + ")");
                ImGui::CloseCurrentPopup();
            }
            FHUI::Tooltip((list[i][1] + (list[i][2].empty()? std::string() : "\nHeight from: " + list[i][2])).c_str());
            ImGui::SameLine();
            if(ImGui::SmallButton(ICON_LC_X)) remove = (int)(i);
            ImGui::PopID();
        }
        if(remove >= 0)
        {
            list.erase(list.begin() + remove);
            FHPMTilesSave(list);
        }
        ImGui::SetNextItemWidth(w);
        ImGui::InputTextWithHint("##pmname","Name (Buildings)",&m_WebName);
        ImGui::SetNextItemWidth(w);
        ImGui::InputTextWithHint("##pmurl","https://.../buildings.pmtiles, a .mbtiles file, or a file",&m_WebUrl);
        ImGui::SetNextItemWidth(w);
        ImGui::InputTextWithHint("##pmh","Height attribute (optional)",&m_WebHeight);
        FHUI::Tooltip("The attribute with the height of the shapes in meters: buildings stand on the terrain in the 3D view. Empty: found by its name (height, render_height, building:height, ...)");
        ImGui::BeginDisabled(m_WebUrl.empty());
        if(FHUI::PrimaryButton("Add and show",ImVec2(w,0)))
        {
            std::string nm = FHClean(m_WebName.empty()? std::filesystem::path(m_WebUrl).stem().string() : m_WebName);
            list = FHPMTilesList();
            list.push_back({nm,FHClean(m_WebUrl),FHClean(m_WebHeight)});
            FHPMTilesSave(list);
            m_Window->Command("AddPMTilesLayer(" + ScriptQuote(m_WebUrl) + ", " + ScriptQuote(nm) + (m_WebHeight.empty()? std::string() : ", " + ScriptQuote(m_WebHeight)) + ")");
            m_WebName.clear();
            m_WebUrl.clear();
            m_WebHeight.clear();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndDisabled();
        return;
    }

    std::vector<std::array<std::string,3>> list = FHWebList();
    std::string kind = m_WebKind == 0? "t" : "w";
    int remove = -1;
    for(size_t i = 0; i < list.size(); i++)
    {
        if(list[i][0] != kind)
        {
            continue;
        }
        ImGui::PushID((int)(i));
        if(ImGui::Selectable((std::string(ICON_LC_GLOBE "  ") + list[i][1]).c_str(),false,0,ImVec2(w - ImGui::GetFrameHeight() - 6.0f * s,0)))
        {
            m_Window->Command("AddTileLayer(" + ScriptQuote(list[i][2]) + ", " + ScriptQuote(list[i][1]) + ")");
            ImGui::CloseCurrentPopup();
        }
        FHUI::Tooltip(list[i][2].c_str());
        ImGui::SameLine();
        if(ImGui::SmallButton(ICON_LC_X)) remove = (int)(i);
        ImGui::PopID();
    }
    if(remove >= 0)
    {
        list.erase(list.begin() + remove);
        FHWebSave(list);
    }
    ImGui::SetNextItemWidth(w);
    ImGui::InputTextWithHint("##wname",m_WebKind == 0? "Name (try esri, google, carto, osm)" : "Name",&m_WebName);
    std::string url;
    if(m_WebKind == 0)
    {
        //the known servers that match the name
        if(!m_WebName.empty())
        {
            std::string q = m_WebName;
            std::transform(q.begin(),q.end(),q.begin(),[](unsigned char ch){ return (char)(std::tolower(ch)); });
            std::vector<BaseMapInfo> known = GetBaseMapPresets();
            for(const BaseMapInfo & b : GetBaseMaps())
            {
                if(b.id.rfind("custom",0) != 0) known.push_back(b);
            }
            int shown = 0;
            for(const BaseMapInfo & b : known)
            {
                std::string t = b.title + " " + b.id;
                std::transform(t.begin(),t.end(),t.begin(),[](unsigned char ch){ return (char)(std::tolower(ch)); });
                if(t.find(q) == std::string::npos || b.title == m_WebName || shown >= 8)
                {
                    continue;
                }
                shown++;
                if(ImGui::Selectable((std::string(ICON_LC_MAP "  ") + b.title).c_str(),false,ImGuiSelectableFlags_NoAutoClosePopups,ImVec2(w,0)))
                {
                    m_WebName = b.title;
                    m_WebUrl = b.url;
                }
                FHUI::Tooltip((b.url + (b.terms.empty()? std::string() : "\n" + b.terms)).c_str());
            }
        }
        ImGui::SetNextItemWidth(w);
        ImGui::InputTextWithHint("##wurl","https://.../{z}/{x}/{y}.png",&m_WebUrl);
        FHUI::Tooltip("{z} {x} {y} of the tiles; {-y} for TMS (rows from the south), {s} for the servers a, b, c, {q} for a quadkey (Bing)");
        url = m_WebUrl;
    }else
    {
        ImGui::SetNextItemWidth(w);
        ImGui::InputTextWithHint("##wmsbase","https://.../wms (the address of the service)",&m_WebWmsBase);
        ImGui::SetNextItemWidth(w);
        ImGui::InputTextWithHint("##wmslayers","Layers (comma separated)",&m_WebWmsLayers);
        if(!m_WebWmsBase.empty() && !m_WebWmsLayers.empty())
        {
            if(m_WebWmsBase.find("{bbox-epsg-3857}") != std::string::npos)
            {
                url = m_WebWmsBase;
            }else
            {
                //a GetMap request per tile of 256 pixels in web mercator
                url = m_WebWmsBase + (m_WebWmsBase.find('?') == std::string::npos? "?" : "&") +
                      "SERVICE=WMS&VERSION=1.1.1&REQUEST=GetMap&FORMAT=image/png&TRANSPARENT=true&STYLES=&SRS=EPSG:3857&WIDTH=256&HEIGHT=256&LAYERS=" +
                      m_WebWmsLayers + "&BBOX={bbox-epsg-3857}";
            }
        }
        FHUI::TextSecondary("Asked as images of 256 pixels in web mercator (EPSG:3857); the service has to offer that.");
    }
    bool ok = url.find("{bbox-epsg-3857}") != std::string::npos || url.find("{q}") != std::string::npos ||
              (url.find("{z}") != std::string::npos && url.find("{x}") != std::string::npos && (url.find("{y}") != std::string::npos || url.find("{-y}") != std::string::npos));
    ImGui::BeginDisabled(!ok);
    if(FHUI::PrimaryButton("Add and show",ImVec2(w,0)))
    {
        std::string nm = FHClean(m_WebName.empty()? std::string(m_WebKind == 0? "Map tiles" : "WMS") : m_WebName);
        list = FHWebList();
        list.push_back({kind,nm,FHClean(url)});
        FHWebSave(list);
        m_Window->Command("AddTileLayer(" + ScriptQuote(url) + ", " + ScriptQuote(nm) + ")");
        m_WebName.clear();
        m_WebUrl.clear();
        m_WebWmsBase.clear();
        m_WebWmsLayers.clear();
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndDisabled();
    if(!ok && !url.empty())
    {
        ImGui::TextColored(c.error,"The address needs {z}, {x} and {y}");
    }
}

// --- every frame --------------------------------------------------------------------------------------------------------

void FHShell::DrawLayerTools()
{
    DrawAdaptationTool();
    DrawStructureTool();
    DrawSourceTool();
    if(!m_LT)
    {
        return;
    }
    FHLayerTools & t = *m_LT;
    //a tool that was stopped from outside (Esc): the left button moves the map again
    if(m_MapTool != MapTool::Profile && m_MapTool != MapTool::EditRaster && m_MapTool != MapTool::EditVector && m_MapTool != MapTool::DrawMeasure && m_MapTool != MapTool::DrawStructure && m_MapTool != MapTool::DrawSource &&
       m_MapTool != MapTool::Measure && m_MapTool != MapTool::Select)
    {
        m_Window->GetMapWidget()->SetLeftDragBlocked(false);
    }
    DrawLayerInfo();
    if(t.profile_on)
    {
        DrawProfile();
    }
    if(!t.edit_layer.empty())
    {
        DrawRasterEdit();
    }
    if(!t.vedit_layer.empty())
    {
        DrawVectorEdit();
    }
}

#endif
