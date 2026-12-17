#include "../../common/defines.h"

#if FF_HAS_VISUAL

/*
 * Selection of features of vector layers on the map
 *  - the Select tool (ribbon, key S): a click selects the feature under the cursor in the top vector layer that has one;
 *    Shift or Ctrl (or the add button of the panel, for a finger) and a click adds or removes a feature; dragging a box
 *    selects the features it touches (in the layer of the selection, else the top vector layer); Esc or an empty click
 *    clears the selection
 *  - the selected features are drawn on top of the map (outlines and points in the selection color)
 *  - the panel of the selection: the count, the attribute table of the selected features (sortable, copied as CSV),
 *    zoom to the selection, invert, and the selection as a new layer (a copy of the selected features)
 *  - scripts: MapSelectFeatures, MapSelectedLayer, MapSelectedFeatures, MapSelectionToLayer (uiscriptapi.h)
 * The geometry of the selection is converted to longitude and latitude once, when the selection changes, so that drawing
 * it every frame stays quick.
 */

#include "fhshell.h"
#include "fhui.h"
#include "fhshortcuts.h"
#include "../windowmanager.h"
#include "../uicommands.h"
#include "../layers/geo/mapvectorlayer.h"
#include "../../geospatial/shape/shapefile.h"
#include "../../geospatial/shape/polygon.h"
#include "../../geospatial/shape/multipolygon.h"
#include "../../geospatial/shape/multiline.h"
#include "../../geospatial/shape/multipoint.h"
#include "../../geospatial/shape/line.h"
#include "../../geospatial/shape/point.h"
#include "../../geospatial/geocoordtransform.h"
#include "../../common/registry/datacatalog.h"
#include "imgui.h"
#include <algorithm>
#include <cmath>
#include <sstream>

// the shapes of the first layer of a vector layer on the map (nullptr when it is not a vector layer)
static ShapeLayer * FHShapesOf(const std::shared_ptr<UILayer> & l, ShapeFile ** file = nullptr)
{
    MapVectorLayer * vec = l? dynamic_cast<MapVectorLayer *>(l.get()) : nullptr;
    if(vec == nullptr || !vec->m_VectorDataProvider)
    {
        return nullptr;
    }
    ShapeFile * sf = vec->m_VectorDataProvider->GetShapeFile(0);
    if(sf == nullptr || sf->GetLayerCount() == 0)
    {
        return nullptr;
    }
    if(file != nullptr) *file = sf;
    return sf->GetLayer(0);
}

// the parts of a shape as lines of points (rings of polygons closed), and points
static void FHShapeParts(LSMShape * s, std::vector<std::vector<LSMVector2>> & lines, std::vector<LSMVector2> & points)
{
    if(s == nullptr)
    {
        return;
    }
    auto ring = [&](Ring * r)
    {
        if(r == nullptr) return;
        std::vector<LSMVector2> v;
        for(int i = 0; i < r->GetVertexCount(); i++) v.push_back(r->GetVertex(i));
        if(!v.empty()) v.push_back(v.front());
        lines.push_back(v);
    };
    auto polygon = [&](LSMPolygon * p)
    {
        if(p == nullptr) return;
        ring(p->GetExtRing());
        for(int i = 0; i < p->GetIntRingCount(); i++) ring(p->GetIntRing(i));
    };
    auto line = [&](LSMLine * l)
    {
        if(l == nullptr) return;
        std::vector<LSMVector2> v;
        for(int i = 0; i < l->GetVertexCount(); i++) v.push_back(l->GetVertex(i));
        lines.push_back(v);
    };
    switch(s->GetType())
    {
        case FH_SHAPE_POINT: points.push_back(LSMVector2((float)(((LSMPoint*)(s))->GetX()),(float)(((LSMPoint*)(s))->GetY()))); break;
        case FH_SHAPE_MULTIPOINT:
        {
            LSMMultiPoint * mp = (LSMMultiPoint*)(s);
            for(int i = 0; i < mp->GetPointCount(); i++)
            {
                LSMPoint * p = mp->GetPoint(i);
                if(p) points.push_back(LSMVector2((float)(p->GetX()),(float)(p->GetY())));
            }
            break;
        }
        case FH_SHAPE_LINE: line((LSMLine*)(s)); break;
        case FH_SHAPE_MULTILINE:
        {
            LSMMultiLine * ml = (LSMMultiLine*)(s);
            for(int i = 0; i < ml->GetLineCount(); i++) line(ml->GetLine(i));
            break;
        }
        case FH_SHAPE_POLYGON: polygon((LSMPolygon*)(s)); break;
        case FH_SHAPE_MULTIPOLYGON:
        {
            LSMMultiPolygon * mp = (LSMMultiPolygon*)(s);
            for(int i = 0; i < mp->GetPolygonCount(); i++) polygon(mp->GetPolygon(i));
            break;
        }
        default:
        {
            std::vector<LSMVector2> v;
            for(int i = 0; i < s->GetVertexCount(); i++) v.push_back(s->GetVertex(i));
            if(v.size() == 1) points.push_back(v[0]);
            else if(!v.empty()) lines.push_back(v);
        }
    }
}

void FHShell::SetSelection(const std::string & layer, const std::set<int> & features)
{
    // a large layer keeps the features of its working set while they are selected: the indices stay valid
    if(std::shared_ptr<fhvec::LargeVector> p = m_SelPinned.lock()) p->Unpin();
    m_SelPinned.reset();
    if(!features.empty())
    {
        MapVectorLayer * v = dynamic_cast<MapVectorLayer *>(m_Window->GetLayerByName(layer).get());
        if(v != nullptr && v->IsLarge())
        {
            v->m_VectorDataProvider->GetLarge()->Pin();
            m_SelPinned = v->m_VectorDataProvider->GetLarge();
        }
    }
    m_SelLayer = layer;
    m_SelFeatures = features;
    m_SelLines.clear();
    m_SelPoints.clear();
    m_SelBox = BoundingBox();
    m_SelHasBox = false;
    std::shared_ptr<UILayer> l = m_Window->GetLayerByName(layer);
    ShapeLayer * sl = FHShapesOf(l);
    if(sl == nullptr || features.empty())
    {
        if(features.empty()) m_SelLayer = layer;
        return;
    }
    MapGeoLayer * g = dynamic_cast<MapGeoLayer *>(l.get());
    std::shared_ptr<GeoCoordTransformer> tr = g? GeoCoordTransformer::GetCoordTransformerSP(g->GetProjection(),GeoProjection::GetFromEPSG(4326)) : nullptr;
    size_t budget = 400000;      // points of the outlines that are drawn; very large selections are drawn in part
    for(int fi : features)
    {
        Feature * f = fi >= 0 && fi < sl->GetFeatureCount()? sl->GetFeature(fi) : nullptr;
        if(f == nullptr) continue;
        std::vector<std::vector<LSMVector2>> lines;
        std::vector<LSMVector2> points;
        for(int si = 0; si < f->GetShapeCount(); si++)
        {
            FHShapeParts(f->GetShape(si),lines,points);
        }
        auto conv = [&](const LSMVector2 & p)
        {
            double x = p.x, y = p.y;
            if(tr) tr->Transform(1,&x,&y);
            if(!m_SelHasBox)
            {
                m_SelBox = BoundingBox(x,x,y,y);
                m_SelHasBox = true;
            }else
            {
                m_SelBox = BoundingBox(std::min(m_SelBox.GetMinX(),x),std::max(m_SelBox.GetMaxX(),x),std::min(m_SelBox.GetMinY(),y),std::max(m_SelBox.GetMaxY(),y));
            }
            return std::pair<double,double>(x,y);
        };
        for(const auto & ln : lines)
        {
            if(ln.size() > budget) break;
            budget -= ln.size();
            std::vector<std::pair<double,double>> out;
            out.reserve(ln.size());
            for(const LSMVector2 & p : ln) out.push_back(conv(p));
            m_SelLines.push_back(std::move(out));
        }
        for(const LSMVector2 & p : points)
        {
            m_SelPoints.push_back(conv(p));
        }
    }
}

// the top visible vector layer with a feature at a place (lon, lat); its name and the feature
bool FHShell::PickFeature(double lon, double lat, double tol_deg, const std::string & only, std::string & layer, int & feature)
{
    std::vector<std::shared_ptr<UILayer>> layers = m_Window->Layers();
    for(int i = (int)(layers.size()) - 1; i >= 0; i--)
    {
        std::shared_ptr<UILayer> l = layers[(size_t)(i)];
        if(!l || !l->IsActive() || (!only.empty() && l->GetName() != only)) continue;
        ShapeLayer * sl = FHShapesOf(l);
        if(sl == nullptr) continue;
        double x = lon, y = lat, x2 = lon + tol_deg, y2 = lat;
        LonLatToLayer(l,lon,lat,x,y);
        LonLatToLayer(l,lon + tol_deg,lat,x2,y2);
        double tol = std::hypot(x2 - x,y2 - y);
        if(fhvec::LargeVector * lv = FHLargeOf(l.get())) lv->EnsureAt(x,y,tol);
        LSMVector2 p((float)(x),(float)(y));
        for(int fi = 0; fi < sl->GetFeatureCount(); fi++)
        {
            Feature * f = sl->GetFeature(fi);
            if(f == nullptr) continue;
            for(int si = 0; si < f->GetShapeCount(); si++)
            {
                LSMShape * s = f->GetShape(si);
                if(s != nullptr && s->Contains(p,tol))
                {
                    layer = l->GetName();
                    feature = fi;
                    return true;
                }
            }
        }
    }
    return false;
}

void FHShell::StartSelect()
{
    StopMapTool();
    m_MapTool = MapTool::Select;
    m_SelDragging = false;
    m_Window->GetMapWidget()->SetLeftDragBlocked(true);
}

void FHShell::DrawSelection()
{
    const FHUI::Palette & c = FHUI::Colors();
    float s = FHUI::Scale();
    ImGuiIO & io = ImGui::GetIO();

    //the tool: clicks and boxes
    if(m_MapTool == MapTool::Select)
    {
        bool add = io.KeyShift || io.KeyCtrl || m_SelAdd;
        if(m_CursorOnMap && !io.WantCaptureMouse && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
        {
            m_SelDragging = true;
            m_SelDragStart = io.MousePos;
        }
        if(m_SelDragging && ImGui::IsMouseReleased(ImGuiMouseButton_Left))
        {
            m_SelDragging = false;
            ImVec2 a = m_SelDragStart, b = io.MousePos;
            bool box = std::fabs(a.x - b.x) > 6.0f * s || std::fabs(a.y - b.y) > 6.0f * s;
            std::set<int> sel = add? m_SelFeatures : std::set<int>();
            std::string layer = m_SelLayer;
            if(!box)
            {
                double tol_deg = 0.0001;
                BoundingBox v;
                if(m_Window->GetViewRegionWGS84(v)) tol_deg = 5.0 * FHUI::HitScale() * (v.GetMaxX() - v.GetMinX())/std::max(100.0f,m_MapMax.x - m_MapMin.x);
                std::string hit;
                int fi = -1;
                if(PickFeature(m_CursorLon,m_CursorLat,tol_deg,add? m_SelLayer : std::string(),hit,fi))
                {
                    if(hit != layer) sel.clear();
                    layer = hit;
                    if(add && sel.count(fi)) sel.erase(fi);
                    else sel.insert(fi);
                }else if(!add)
                {
                    sel.clear();
                }
                SetSelection(layer,sel);
            }else
            {
                //the box in the layer of the selection, else the top visible vector layer
                std::shared_ptr<UILayer> l = m_SelLayer.empty()? nullptr : m_Window->GetLayerByName(m_SelLayer);
                if(!FHShapesOf(l) || !l->IsActive())
                {
                    l = nullptr;
                    std::vector<std::shared_ptr<UILayer>> ls = m_Window->Layers();
                    for(size_t i = ls.size(); i > 0 && !l; i--)
                    {
                        if(ls[i - 1] && ls[i - 1]->IsActive() && FHShapesOf(ls[i - 1])) l = ls[i - 1];
                    }
                }
                ShapeLayer * sl = FHShapesOf(l);
                if(sl != nullptr)
                {
                    if(l->GetName() != m_SelLayer) sel.clear();
                    std::vector<double> xs, ys;
                    ImVec2 corners[4] = {a,ImVec2(b.x,a.y),b,ImVec2(a.x,b.y)};
                    for(const ImVec2 & q : corners)
                    {
                        double lon = 0.0, lat = 0.0, x = 0.0, y = 0.0;
                        ScreenToLonLat(q,lon,lat);
                        LonLatToLayer(l,lon,lat,x,y);
                        xs.push_back(x);
                        ys.push_back(y);
                    }
                    // a large layer: the features of the box are read from its file first
                    if(fhvec::LargeVector * lv = FHLargeOf(l.get()))
                    {
                        fhvec::Box bb;
                        for(size_t k = 0; k < xs.size(); k++) bb.Add(xs[k],ys[k]);
                        std::string err;
                        if(!lv->EnsureRegion(bb,100000,err)) Message("Select",err,2);
                    }
                    for(Feature * f : sl->GetOverlappingFeatures(xs,ys))
                    {
                        int fi = sl->GetIndexOfFeature(f);
                        if(fi >= 0) sel.insert(fi);
                    }
                    SetSelection(l->GetName(),sel);
                }
            }
        }
        if(m_SelDragging)
        {
            ImDrawList * dl = ImGui::GetForegroundDrawList();
            ImVec4 fc = c.accent;
            fc.w = 0.15f;
            dl->AddRectFilled(m_SelDragStart,io.MousePos,ImGui::ColorConvertFloat4ToU32(fc));
            dl->AddRect(m_SelDragStart,io.MousePos,ImGui::ColorConvertFloat4ToU32(c.accent),0.0f,0,1.5f * s);
        }
    }else
    {
        m_SelDragging = false;
    }

    //the layer of the selection was removed
    if(!m_SelLayer.empty() && !m_SelFeatures.empty() && !m_Window->GetLayerByName(m_SelLayer))
    {
        SetSelection("",{});
    }
    if(m_SelFeatures.empty())
    {
        return;
    }

    //the selected features on the map
    ImDrawList * dl = ImGui::GetBackgroundDrawList();
    dl->PushClipRect(m_MapMin,m_MapMax,true);
    ImU32 sel_col = IM_COL32(255,214,0,255), halo = IM_COL32(0,0,0,170);
    std::vector<ImVec2> sp;
    for(const auto & ln : m_SelLines)
    {
        sp.clear();
        for(const auto & p : ln)
        {
            ImVec2 q;
            if(LonLatToScreen(p.first,p.second,q)) sp.push_back(q);
        }
        if(sp.size() >= 2)
        {
            dl->AddPolyline(sp.data(),(int)(sp.size()),halo,0,4.5f * s);
            dl->AddPolyline(sp.data(),(int)(sp.size()),sel_col,0,2.5f * s);
        }
    }
    for(const auto & p : m_SelPoints)
    {
        ImVec2 q;
        if(LonLatToScreen(p.first,p.second,q))
        {
            dl->AddCircle(q,7.0f * s,halo,0,4.0f * s);
            dl->AddCircle(q,7.0f * s,sel_col,0,2.0f * s);
        }
    }
    dl->PopClipRect();

    //the panel of the selection, at the bottom of the map
    std::shared_ptr<UILayer> l = m_Window->GetLayerByName(m_SelLayer);
    ShapeLayer * sl = FHShapesOf(l);
    if(sl == nullptr)
    {
        return;
    }
    float left = m_MapMin.x + (m_ShowLayers? m_LayersWidth : 0.0f) + 12.0f * s;
    float right = m_MapMax.x - (DrawerOnSide()? m_DrawerWidth : 0.0f) - 12.0f * s;
    float w = std::max(360.0f * s,std::min(1000.0f * s,right - left));
    float h = m_SelTable? std::min(300.0f * s,(m_MapMax.y - m_MapMin.y) * 0.5f) : ImGui::GetFrameHeightWithSpacing() + 18.0f * s;
    ImGui::SetNextWindowPos(ImVec2(left,m_MapMax.y - 12.0f * s),ImGuiCond_Always,ImVec2(0.0f,1.0f));
    ImGui::SetNextWindowSize(ImVec2(w,h));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding,8.0f * s);
    ImGui::Begin("##selection",nullptr,ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(ImVec4(1.0f,0.84f,0.0f,1.0f),"%s",ICON_LC_SQUARE_DASHED_MOUSE_POINTER);
    ImGui::SameLine();
    ImGui::PushFont(FHUI::Font(FHUI::FontBold));
    ImGui::Text("%d of %d selected",(int)(m_SelFeatures.size()),sl->GetFeatureCount());
    ImGui::PopFont();
    ImGui::SameLine();
    ImGui::TextColored(c.text_secondary,"in %s",m_SelLayer.c_str());
    float bs = ImGui::GetFrameHeight();
    ImGui::SameLine(ImGui::GetWindowWidth() - 7.0f * (bs + 4.0f * s) - 14.0f * s);
    if(FHUI::IconButton(ICON_LC_TABLE,"Attribute table of the selection",m_SelTable,bs))
    {
        m_SelTable = !m_SelTable;
    }
    ImGui::SameLine(0,4.0f * s);
    if(FHUI::IconButton(ICON_LC_SCAN,"Zoom to the selection",false,bs) && m_SelHasBox)
    {
        double dx = std::max(1e-4,(m_SelBox.GetMaxX() - m_SelBox.GetMinX()) * 0.1), dy = std::max(1e-4,(m_SelBox.GetMaxY() - m_SelBox.GetMinY()) * 0.1);
        m_Window->ZoomToWGS84(BoundingBox(m_SelBox.GetMinX() - dx,m_SelBox.GetMaxX() + dx,m_SelBox.GetMinY() - dy,m_SelBox.GetMaxY() + dy));
    }
    ImGui::SameLine(0,4.0f * s);
    if(FHUI::IconButton(ICON_LC_FLIP_HORIZONTAL_2,"Invert the selection",false,bs))
    {
        std::set<int> inv;
        for(int i = 0; i < sl->GetFeatureCount(); i++) if(!m_SelFeatures.count(i)) inv.insert(i);
        SetSelection(m_SelLayer,inv);
    }
    ImGui::SameLine(0,4.0f * s);
    if(FHUI::IconButton(ICON_LC_COPY,"Copy the attributes as CSV",false,bs))
    {
        std::ostringstream o;
        o << "feature";
        for(int a = 0; a < sl->GetNumberOfAttributes(); a++) o << "," << sl->GetAttributeName(a);
        o << "\n";
        for(int fi : m_SelFeatures)
        {
            o << fi;
            for(int a = 0; a < sl->GetNumberOfAttributes(); a++)
            {
                std::string v = sl->GetAttributeValue(a,fi);
                if(v.find(',') != std::string::npos || v.find('"') != std::string::npos)
                {
                    std::string q;
                    for(char ch : v) { if(ch == '"') q += "\"\""; else q.push_back(ch); }
                    v = "\"" + q + "\"";
                }
                o << "," << v;
            }
            o << "\n";
        }
        ImGui::SetClipboardText(o.str().c_str());
        Message("Copied",std::to_string(m_SelFeatures.size()) + " rows of attributes",1);
    }
    ImGui::SameLine(0,4.0f * s);
    if(FHUI::IconButton(ICON_LC_LAYERS_2,"The selection as a new layer",false,bs))
    {
        std::string made = SelectionToLayer("");
        if(!made.empty()) Message("New layer",made,1);
    }
    ImGui::SameLine(0,4.0f * s);
    if(FHUI::IconButton(ICON_LC_MOUSE_POINTER_2,FHTip("Select more (click, Shift+click, drag a box)","select").c_str(),m_MapTool == MapTool::Select,bs))
    {
        if(m_MapTool == MapTool::Select) StopMapTool();
        else StartSelect();
    }
    ImGui::SameLine(0,4.0f * s);
    if(FHUI::IconButton(ICON_LC_SQUARE_PLUS,"Add to the selection: a click or a box adds features, as with Shift (for a finger, which has no Shift)",m_SelAdd,bs))
    {
        m_SelAdd = !m_SelAdd;
    }
    ImGui::SameLine(0,4.0f * s);
    if(FHUI::IconButton(ICON_LC_X,"Clear the selection (Esc)",false,bs))
    {
        SetSelection(m_SelLayer,{});
    }
    if(m_SelTable)
    {
        int na = sl->GetNumberOfAttributes();
        int cols = std::min(60,na) + 1;
        if(ImGui::BeginTable("##seltable",cols,ImGuiTableFlags_ScrollX | ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg | ImGuiTableFlags_Borders | ImGuiTableFlags_Resizable | ImGuiTableFlags_SizingFixedFit,ImVec2(-1.0f,-1.0f)))
        {
            ImGui::TableSetupScrollFreeze(1,1);
            ImGui::TableSetupColumn("#");
            for(int a = 0; a < cols - 1; a++) ImGui::TableSetupColumn(sl->GetAttributeName(a).c_str());
            ImGui::TableHeadersRow();
            int shown = 0;
            int remove = -1;
            for(int fi : m_SelFeatures)
            {
                if(++shown > 2000) break;
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::PushID(fi);
                if(ImGui::SmallButton(ICON_LC_X)) remove = fi;
                ImGui::SameLine();
                ImGui::Text("%d",fi);
                ImGui::PopID();
                for(int a = 0; a < cols - 1; a++)
                {
                    ImGui::TableNextColumn();
                    ImGui::TextUnformatted(sl->GetAttributeValue(a,fi).c_str());
                }
            }
            ImGui::EndTable();
            if(remove >= 0)
            {
                std::set<int> sel = m_SelFeatures;
                sel.erase(remove);
                SetSelection(m_SelLayer,sel);
            }
        }
    }
    ImGui::End();
    ImGui::PopStyleVar();
}

std::string FHShell::SelectionToLayer(const std::string & name_in)
{
    std::shared_ptr<UILayer> l = m_Window->GetLayerByName(m_SelLayer);
    ShapeFile * sf = nullptr;
    ShapeLayer * sl = FHShapesOf(l,&sf);
    if(sl == nullptr || sf == nullptr || m_SelFeatures.empty())
    {
        return "";
    }
    //a copy of the file with the features that are not selected removed (from the back, so the indices stay right)
    ShapeFile * out = sf->GetCopy();
    if(out == nullptr || out->GetLayerCount() == 0)
    {
        delete out;
        return "";
    }
    ShapeLayer * ol = out->GetLayer(0);
    for(int fi = ol->GetFeatureCount() - 1; fi >= 0; fi--)
    {
        if(!m_SelFeatures.count(fi)) ol->RemoveFeature(fi);
    }
    std::string nm = GetDataCatalog().UniqueName(name_in.empty()? m_SelLayer + " selection" : name_in);
    std::shared_ptr<DataItem> it = GetDataCatalog().Add<ShapeFile>(out,nm,"Processing",std::to_string(m_SelFeatures.size()) + " selected features of " + m_SelLayer);
    if(!it)
    {
        return "";
    }
    m_Window->ShowData(it);
    return nm;
}

#endif
