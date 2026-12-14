#include "../../common/defines.h"

#if FF_HAS_VISUAL

/*
 * The source areas of a debris flow drawn on the map: polygons in the layer "Debris sources", each with the depth of
 * its fluid and of its solids and its basal friction angle (0: of the material). The field "sources" of the form of
 * SimulateDebrisFlow draws, lists and edits them; the polygons go to the model as the data "Debris sources" (a GeoJSON
 * in the folder of the runs, loaded into the data catalog whenever they change).
 */

#include "fhshell.h"
#include "fhui.h"
#include "../layers/geo/mapvectorlayer.h"
#include "../../geospatial/shape/shapefile.h"
#include "../../common/registry/clitools.h"
#include "../../common/registry/datacatalog.h"
#include "../../io/iogdalshape.h"
#include "../windowmanager.h"
#include "misc/cpp/imgui_stdlib.h"
#include <filesystem>

struct FHSourceState
{
    bool drawing = false;
    std::vector<std::pair<double,double>> pts;
    double fluid = 1.0, solid = 1.5, friction = 0.0;     // of the next polygon
    int selected = -1;
    std::string target;                                  // the field of the form that gets the sources
};

namespace
{
const char * kSourceLayer = "Debris sources";
const char * kSourceData = "Debris sources";

MapVectorLayer * FHSourceLayer(FFUIWindow * w, bool create)
{
    for(const std::shared_ptr<UILayer> & l : w->Layers())
    {
        if(l && l->GetName() == kSourceLayer)
        {
            MapVectorLayer * v = dynamic_cast<MapVectorLayer *>(l.get());
            if(v != nullptr && v->m_VectorDataProvider && v->m_VectorDataProvider->GetShapeFile(0) != nullptr) return v;
        }
    }
    if(!create) return nullptr;
    ShapeFile * sf = new ShapeFile();
    ShapeLayer * sl = new ShapeLayer();
    sf->AddLayer(sl);
    sf->SetProjection(GeoProjection::GetFromEPSG(4326));
    sl->AddAttribute("name",ATTRIBUTE_TYPE_STRING);
    for(const char * a : {"fluid_depth","solid_depth","friction_angle"}) sl->AddAttribute(a,ATTRIBUTE_TYPE_FLOAT64);
    std::shared_ptr<MapVectorLayer> l = std::make_shared<MapVectorLayer>(sf);
    l->SetName(kSourceLayer);
    l->SetProjection(GeoProjection::GetFromEPSG(4326));
    MapLayerStyle * st = l->GetStyleRP();
    st->m_LineStyle.m_Color1 = ColorF(0.45f,0.27f,0.10f,1.0f);
    st->m_LineStyle.m_Size = 3.0;
    st->m_FillStyle.m_Color1 = ColorF(0.62f,0.42f,0.22f,0.55f);
    w->AddLayer(l);
    return l.get();
}

double FHSrcAttr(ShapeLayer * l, const char * n, int fi, double def)
{
    int i = l->GetAttributeIndex(n);
    if(i < 0) return def;
    std::string v = l->GetAttributeValue(i,fi);
    char * e = nullptr;
    double d = std::strtod(v.c_str(),&e);
    return (v.empty() || e == v.c_str())? def : d;
}
}

FHSourceState & FHShell::SRC()
{
    if(!m_SRC) m_SRC = std::make_shared<FHSourceState>();
    return *m_SRC;
}

// the polygons to the model: a GeoJSON in the folder of the runs, loaded as the data "Debris sources"
void FHShell::SourcesChanged()
{
    MapVectorLayer * v = FHSourceLayer(m_Window,false);
    if(v == nullptr) return;
    ShapeFile * sf = v->m_VectorDataProvider->GetShapeFile(0);
    v->m_DoDirectReplaceBufferUpdate = true;
    if(sf != nullptr && sf->GetFeatureCount() > 0) v->SetExtent(sf->GetAndCalcBoundingBox());
    GetDataCatalog().Remove(kSourceData);
    if(sf == nullptr || sf->GetFeatureCount() == 0) return;
    std::error_code ec;
    std::filesystem::path dir = std::filesystem::path(CLIRunRoot()) / "measures";
    std::filesystem::create_directories(dir,ec);
    std::string path = (dir / "debris_sources.geojson").string();
    std::filesystem::remove(path,ec);
    SaveVector(sf,path,"GeoJSON",false);
    if(std::filesystem::exists(path,ec)) GetDataCatalog().Load(path,kSourceData,"Debris flow");
}

void FHShell::AddSource(const std::vector<std::pair<double,double>> & pts)
{
    FHSourceState & a = SRC();
    if(pts.size() < 3) return;
    MapVectorLayer * v = FHSourceLayer(m_Window,true);
    ShapeLayer * sl = v->m_VectorDataProvider->GetShapeFile(0)->GetLayer(0);
    Feature * f = new Feature();
    LSMPolygon * poly = new LSMPolygon();
    Ring * ring = new Ring();
    for(const auto & p : pts) ring->AddVertex(p.first,p.second);
    ring->AddVertex(pts[0].first,pts[0].second);
    poly->SetExtRing(ring);
    f->AddShape(poly);
    int fi = sl->AddFeature(f);
    if(fi < 0) fi = sl->GetFeatureCount() - 1;
    sl->SetFeatureAttribute(fi,std::string("name"),std::string("Source ") + std::to_string(sl->GetFeatureCount()));
    sl->SetFeatureAttribute(fi,std::string("fluid_depth"),a.fluid);
    sl->SetFeatureAttribute(fi,std::string("solid_depth"),a.solid);
    sl->SetFeatureAttribute(fi,std::string("friction_angle"),a.friction);
    a.selected = fi;
    SourcesChanged();
    GetCommandLog().Add("ui","// debris source added",1);
}

// every frame: the polygon being drawn
void FHShell::DrawSourceTool()
{
    if(!m_SRC || !m_SRC->drawing) return;
    FHSourceState & a = *m_SRC;
    float s = FHUI::Scale();
    ImGuiIO & io = ImGui::GetIO();
    if(m_MapTool != MapTool::DrawSource)
    {
        if(a.pts.size() >= 3) AddSource(a.pts);
        a.drawing = false;
        a.pts.clear();
        m_Window->GetMapWidget()->SetLeftDragBlocked(false);
        return;
    }
    if(m_CursorOnMap && !io.WantCaptureMouse && ImGui::IsMouseReleased(ImGuiMouseButton_Left) && !ImGui::IsMouseDragPastThreshold(ImGuiMouseButton_Left,6.0f * s))
    {
        if(a.pts.empty() || std::fabs(a.pts.back().first - m_CursorLon) > 1e-12 || std::fabs(a.pts.back().second - m_CursorLat) > 1e-12) a.pts.push_back({m_CursorLon,m_CursorLat});
    }
    bool done = (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) && m_CursorOnMap && !io.WantCaptureMouse) || (ImGui::IsKeyPressed(ImGuiKey_Enter,false) && !io.WantTextInput);
    if(done && a.pts.size() >= 3)
    {
        AddSource(a.pts);
        a.pts.clear();
    }
    ImDrawList * fg = ImGui::GetBackgroundDrawList();
    fg->PushClipRect(m_MapMin,m_MapMax,true);
    std::vector<ImVec2> sp;
    for(const auto & p : a.pts) { ImVec2 q; if(LonLatToScreen(p.first,p.second,q)) sp.push_back(q); }
    if(m_CursorOnMap && !sp.empty()) sp.push_back(io.MousePos);
    ImU32 col = IM_COL32(115,69,26,255);
    if(sp.size() >= 3) fg->AddConvexPolyFilled(sp.data(),(int)(sp.size()),IM_COL32(158,107,56,90));
    if(sp.size() >= 2)
    {
        std::vector<ImVec2> ring = sp;
        if(sp.size() >= 3) ring.push_back(sp[0]);
        fg->AddPolyline(ring.data(),(int)(ring.size()),IM_COL32(255,255,255,220),0,6.0f * s);
        fg->AddPolyline(ring.data(),(int)(ring.size()),col,0,3.0f * s);
    }
    for(const ImVec2 & q : sp) fg->AddCircleFilled(q,3.5f * s,col);
    fg->PopClipRect();
}

// the field "sources" of the form: draw polygons on the map, set the depths and friction of each, or use other
// polygons (a vector file or data)
bool FHShell::DrawSourceAreasField(const ToolParam & p, FormField & f)
{
    const FHUI::Palette & c = FHUI::Colors();
    float s = FHUI::Scale();
    FHSourceState & a = SRC();
    a.target = p.name;
    bool changed = false;
    MapVectorLayer * v = FHSourceLayer(m_Window,false);
    ShapeFile * sf = v? v->m_VectorDataProvider->GetShapeFile(0) : nullptr;
    ShapeLayer * sl = sf && sf->GetLayerCount() > 0? sf->GetLayer(0) : nullptr;
    int count = sl? sl->GetFeatureCount() : 0;
    bool drawn = f.text.empty() || f.text == kSourceData;
    FHUI::BeginCard("##sources",ImVec2(0,0));
    // other polygons than the drawn ones: a vector of the catalog
    if(!drawn)
    {
        ImGui::PushTextWrapPos(0);
        ImGui::TextColored(c.text_secondary,"Polygons of %s (attributes fluid_depth, solid_depth, friction_angle; or depth)",f.text.c_str());
        ImGui::PopTextWrapPos();
        if(FHUI::SecondaryButton(ICON_LC_PENCIL "  Draw source areas instead",ImVec2(-1,0)))
        {
            f.text = count > 0? kSourceData : "";
            f.set = count > 0;
            changed = true;
        }
        FHUI::EndCard();
        return changed;
    }
    // what the next polygon gets
    auto num = [&](const char * label, const char * tip, double & val, double mn, double mx, const char * fmt) -> bool
    {
        float x = (float)(val);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(label);
        if(ImGui::IsItemHovered()) FHUI::ShowTooltip(tip);
        ImGui::SameLine(150.0f * s);
        ImGui::SetNextItemWidth(-1);
        ImGui::PushID(label);
        bool ch = ImGui::DragFloat("##v",&x,0.05f,(float)(mn),(float)(mx),fmt);
        ImGui::PopID();
        if(ch) val = x;
        return ch;
    };
    const char * tip_f = "Depth of the water (and mud) of the source, m";
    const char * tip_s = "Depth of the solids (grains, rocks) of the source, m: with the fluid it makes the solid fraction";
    const char * tip_a = "Basal friction angle of the material of this source, degrees; it moves with the material. 0: of the material chosen below";
    bool drawing = a.drawing && m_MapTool == MapTool::DrawSource;
    if(count == 0 || drawing)
    {
        FHUI::TextSecondary(count == 0? "Draw the areas where the material starts:" : "The next area gets:");
        num("Fluid depth",tip_f,a.fluid,0.0,50.0,"%.2f m");
        num("Solid depth",tip_s,a.solid,0.0,50.0,"%.2f m");
        num("Friction angle",tip_a,a.friction,0.0,60.0,a.friction > 0.0? "%.1f deg" : "of the material");
    }
    if(drawing? FHUI::SecondaryButton(ICON_LC_CHECK "  Done",ImVec2(-1,0)) : FHUI::PrimaryButton(ICON_LC_PENCIL "  Draw a source area",ImVec2(-1,0)))
    {
        StopMapTool();
        if(!drawing)
        {
            a.drawing = true;
            a.pts.clear();
            m_MapTool = MapTool::DrawSource;
            m_Window->GetMapWidget()->SetLeftDragBlocked(true);
        }
    }
    if(drawing)
    {
        ImGui::PushTextWrapPos(0);
        FHUI::TextSecondary("Click the corners; a double click (or Enter) closes the area. Esc stops.");
        ImGui::PopTextWrapPos();
    }
    // the areas on the map, each with its values
    if(count > 0)
    {
        int del = -1;
        bool edited = false;
        for(int fi = 0; fi < count; fi++)
        {
            ImGui::PushID(fi);
            double fl = FHSrcAttr(sl,"fluid_depth",fi,0.0), so = FHSrcAttr(sl,"solid_depth",fi,0.0), fr = FHSrcAttr(sl,"friction_angle",fi,0.0);
            std::string nm = sl->GetAttributeIndex("name") >= 0? sl->GetAttributeValue(sl->GetAttributeIndex("name"),fi) : "Source " + std::to_string(fi + 1);
            char line[160];
            std::snprintf(line,sizeof(line),"%s  %s   %.1f + %.1f m%s",ICON_LC_MOUNTAIN,nm.c_str(),fl,so,fr > 0.0? ("  " + std::to_string((int)(std::round(fr))) + " deg").c_str() : "");
            if(ImGui::Selectable(line,a.selected == fi)) a.selected = a.selected == fi? -1 : fi;
            if(a.selected == fi)
            {
                ImGui::Indent(12.0f * s);
                if(num("Fluid depth",tip_f,fl,0.0,50.0,"%.2f m")) { sl->SetFeatureAttribute(fi,std::string("fluid_depth"),fl); edited = true; }
                if(num("Solid depth",tip_s,so,0.0,50.0,"%.2f m")) { sl->SetFeatureAttribute(fi,std::string("solid_depth"),so); edited = true; }
                if(num("Friction angle",tip_a,fr,0.0,60.0,fr > 0.0? "%.1f deg" : "of the material")) { sl->SetFeatureAttribute(fi,std::string("friction_angle"),fr); edited = true; }
                double tot = fl + so;
                FHUI::TextSecondary("Solid fraction %.2f", tot > 0.0? so / tot : 0.0);
                if(FHUI::SecondaryButton(ICON_LC_TRASH_2 "  Remove",ImVec2(-1,0))) del = fi;
                ImGui::Unindent(12.0f * s);
            }
            ImGui::PopID();
        }
        // (the model gets the new values when an edit ends, not at every step of a drag)
        if(ImGui::IsMouseReleased(ImGuiMouseButton_Left) && m_SourcesDirty) { SourcesChanged(); m_SourcesDirty = false; }
        if(edited) m_SourcesDirty = true;
        if(del >= 0)
        {
            sl->RemoveFeature(del);
            a.selected = -1;
            SourcesChanged();
        }
    }
    // the field: the drawn areas, once there are some
    count = sl? sl->GetFeatureCount() : 0;
    bool want = count > 0;
    if(want != (f.text == kSourceData))
    {
        f.text = want? kSourceData : "";
        f.set = want;
        changed = true;
    }
    if(count > 0 && !GetDataCatalog().Find(kSourceData)) SourcesChanged();
    // other polygons: a vector of the catalog
    std::vector<std::shared_ptr<DataItem>> items;
    for(const auto & it : GetDataCatalog().Items()) if(it->TypeName() == p.data_type && it->Name() != kSourceData) items.push_back(it);
    if(!items.empty())
    {
        ImGui::SetNextItemWidth(-1);
        if(ImGui::BeginCombo("##other","Or polygons of other data..."))
        {
            for(const auto & it : items)
            {
                if(ImGui::Selectable((std::string(ICON_LC_SHAPES "  ") + it->Name()).c_str()))
                {
                    f.text = it->Name();
                    f.set = true;
                    changed = true;
                }
            }
            ImGui::EndCombo();
        }
    }
    FHUI::EndCard();
    return changed;
}

#endif
