// the comparison of maps in the interface: the bar over the map (A, B, the way of comparing, the settings of the
// difference and its statistics), the divider of the swipe, the labels of A and B, the panes of the layers, the
// presets of the hazards, and saving the difference as a layer (fhcompare.h, widgets/mapwidgetcompare.cpp)

#include "fhpanelsshared.h"
#include "../layers/geo/maprasterlayer.h"
#include "../../common/threading/background.h"
#include "../fhcompare.h"

bool FHMapValueAt(GeoMapf * m, double lon, double lat, double & v, FFUIWindow * w);

namespace
{
std::string FHCmpNum(double v, int digits = 3)
{
    if(!std::isfinite(v)) return "-";
    char b[64];
    double a = std::fabs(v);
    if(a != 0.0 && (a >= 1e6 || a < 1e-3)) std::snprintf(b,sizeof(b),"%.*e",std::max(1,digits - 1),v);
    else std::snprintf(b,sizeof(b),"%.*g",std::max(2,digits + (a >= 1.0? (int)(std::log10(a)) : 0)),v);
    return b;
}

std::string FHCmpArea(double m2)
{
    if(!std::isfinite(m2)) return "-";
    if(m2 >= 1e6) return FHCmpNum(m2/1e6,3) + " km2";
    if(m2 >= 1e4) return FHCmpNum(m2/1e4,3) + " ha";
    return FHCmpNum(m2,3) + " m2";
}

std::string FHCmpVolume(double m3)
{
    if(!std::isfinite(m3)) return "-";
    double a = std::fabs(m3);
    if(a >= 1e9) return FHCmpNum(m3/1e9,3) + " km3";
    if(a >= 1e6) return FHCmpNum(m3/1e6,3) + " million m3";
    return FHCmpNum(m3,3) + " m3";
}

double FHCmpHaversine(double lon0, double lat0, double lon1, double lat1)
{
    const double R = 6371008.8, d2r = 3.14159265358979323846/180.0;
    double dlat = (lat1 - lat0) * d2r, dlon = (lon1 - lon0) * d2r;
    double a = std::sin(0.5 * dlat) * std::sin(0.5 * dlat) + std::cos(lat0 * d2r) * std::cos(lat1 * d2r) * std::sin(0.5 * dlon) * std::sin(0.5 * dlon);
    return 2.0 * R * std::asin(std::min(1.0,std::sqrt(a)));
}

MapRasterLayer * FHCmpRaster(const std::shared_ptr<UILayer> & l)
{
    MapRasterLayer * r = dynamic_cast<MapRasterLayer *>(l.get());
    if(r == nullptr || r->GetStyleRP() == nullptr || r->GetStyleRP()->m_IsRasterDualVector) return nullptr;
    return r;
}

// the colors of the difference (as FHCOMPARE_DIFF_FS)
ImU32 FHCmpDiverging(float t)
{
    auto mix = [](const float * a, const float * b, float f){ return ImVec4(a[0] + (b[0] - a[0]) * f,a[1] + (b[1] - a[1]) * f,a[2] + (b[2] - a[2]) * f,1.0f); };
    static const float c0[3] = {0.969f,0.969f,0.969f}, r1[3] = {0.957f,0.647f,0.510f}, r2[3] = {0.698f,0.094f,0.169f};
    static const float b1[3] = {0.573f,0.773f,0.871f}, b2[3] = {0.129f,0.400f,0.675f};
    t = std::clamp(t,-1.0f,1.0f);
    ImVec4 c;
    if(t >= 0.0f) c = t < 0.5f? mix(c0,r1,t * 2.0f) : mix(r1,r2,(t - 0.5f) * 2.0f);
    else c = -t < 0.5f? mix(c0,b1,-t * 2.0f) : mix(b1,b2,(-t - 0.5f) * 2.0f);
    return ImGui::ColorConvertFloat4ToU32(c);
}

const ImU32 FHCmpCatColors[5] = {IM_COL32(215,48,31,255),IM_COL32(43,140,190,255),IM_COL32(252,141,89,255),IM_COL32(145,191,219,255),IM_COL32(179,179,179,255)};
const char * FHCmpCatNames[5] = {"newly wet","no longer wet","deeper","shallower","about the same"};
const char * FHCmpDiffNames[5] = {"B - A","Change (%)","Ratio B / A","Categories (wet and dry)","Expression of A and B"};

void FHCmpDone(const std::string & line)
{
    size_t id = GetCommandLog().Add("ui",line);
    GetCommandLog().Finish(id,true);
}
}

// --- starting and stopping ---------------------------------------------------------------------------------------------

void FHShell::StartCompare(const std::string & a, const std::string & b, int mode, const std::string & preset)
{
    Ref<MapWidget> mw = m_Window->GetMapWidget();
    if(!mw) return;
    FHCompareState & st = mw->m_Compare;
    bool was = st.active;
    st.active = true;
    st.a = a;
    st.b = b;
    st.mode = std::clamp(mode,0,3);
    st.pane.clear();
    st.stats = FHCompareStats();
    st.stats_dirty = true;
    st.version++;
    if(!was || !preset.empty()) ComparePreset(preset.empty()? a : preset);
    static const char * modes[] = {"swipe","lens","side","difference"};
    FHCmpDone("MapCompare(" + ScriptQuote(a) + ", " + ScriptQuote(b) + ", " + ScriptQuote(modes[st.mode]) + ")");
}

void FHShell::StopCompare()
{
    Ref<MapWidget> mw = m_Window->GetMapWidget();
    if(!mw) return;
    mw->m_Compare.active = false;
    if(m_CompareBlocked)
    {
        mw->SetInteractive(true);
        m_CompareBlocked = false;
    }
    FHCmpDone("MapCompareOff()");
}

// the settings of the difference for a hazard, or from the name of the layer
void FHShell::ComparePreset(const std::string & what)
{
    Ref<MapWidget> mw = m_Window->GetMapWidget();
    if(!mw) return;
    FHCompareState & st = mw->m_Compare;
    std::string n = FHLower(what);
    auto has = [&n](const char * t){ return n.find(t) != std::string::npos; };
    st.diff = FHCMPD_DIFF;
    st.nodata_zero = false;
    st.hide = 0.0f;
    st.auto_range = true;
    st.unit.clear();
    if(n == "flood" || n == "coastal" || has("depth") || has("water height") || has("flood") || has("inundation") || has("whmax"))
    {
        //(water depths: no data is dry; the categories of newly and no longer flooded, deeper and shallower)
        st.diff = n == "flood" || n == "coastal"? FHCMPD_CATEGORIES : FHCMPD_DIFF;
        st.nodata_zero = true;
        st.wet = 0.05f;
        st.hide = 0.02f;
        st.unit = "m";
    }else if(n == "wind" || has("wind") || has("speed") || has("gust"))
    {
        st.diff = FHCMPD_PCT;
        st.hide = 1.0f;
        st.unit = "%";
    }else if(n == "climate")
    {
        st.diff = FHCMPD_PCT;
        st.unit = "%";
    }else if(n == "landslide" || has("safety") || has("fos"))
    {
        st.diff = FHCMPD_DIFF;
        st.hide = 0.02f;
    }else if(n == "heat" || has("utci") || has("wbgt") || has("temperature"))
    {
        st.diff = FHCMPD_DIFF;
        st.hide = 0.1f;
        st.unit = "degrees";
    }else if(n == "risk" || has("risk") || has("damage") || has("exposure") || has("people"))
    {
        st.diff = FHCMPD_DIFF;
        st.nodata_zero = true;
    }
    st.version++;
}

// the comparison of the result of a hazard with another layer (the result card)
void FHShell::CompareResultWith(const std::string & result, const std::string & other)
{
    std::string hz = m_ResultHazard;
    //(two rasters: their difference with the settings of the hazard; else side by side)
    std::shared_ptr<UILayer> la = m_Window->GetLayerByName(result), lb = m_Window->GetLayerByName(other);
    bool rasters = FHCmpRaster(la) != nullptr && FHCmpRaster(lb) != nullptr;
    StartCompare(other,result,rasters? FHCMP_DIFF : FHCMP_SIDE,hz.empty()? result : hz);
}

// --- the bar over the map ---------------------------------------------------------------------------------------------

void FHShell::DrawCompareBar()
{
    Ref<MapWidget> mw = m_Window->GetMapWidget();
    if(!mw || !mw->m_Compare.active) return;
    FHCompareState & st = mw->m_Compare;
    const FHUI::Palette & c = FHUI::Colors();
    float s = FHUI::Scale();
    float right = m_MapMax.x - (m_Drawer != Drawer::None? m_DrawerWidth + 12.0f * s : 0.0f);
    float left = m_MapMin.x + (m_ShowLayers? m_LayersWidth : 0.0f);
    ImGui::SetNextWindowPos(ImVec2(0.5f * (left + right) - 30.0f * s,m_MapMin.y + 12.0f * s),ImGuiCond_Always,ImVec2(0.5f,0.0f));
    ImGui::SetNextWindowSizeConstraints(ImVec2(300.0f * s,0.0f),ImVec2(std::max(320.0f * s,right - left - 120.0f * s),FLT_MAX));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding,10.0f * s);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(10.0f * s,8.0f * s));
    ImGui::Begin("##comparebar",nullptr,ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoFocusOnAppearing);
    std::vector<std::shared_ptr<UILayer>> layers = m_Window->Layers();
    auto pick = [&](const char * id, std::string & cur, const char * letter)
    {
        ImGui::AlignTextToFramePadding();
        ImGui::PushFont(FHUI::Font(FHUI::FontBold));
        ImGui::TextColored(c.accent,"%s",letter);
        ImGui::PopFont();
        ImGui::SameLine(0,4.0f * s);
        ImGui::SetNextItemWidth(170.0f * s);
        bool changed = false;
        if(ImGui::BeginCombo(id,cur.empty()? "(choose a layer)" : cur.c_str()))
        {
            for(int i = (int)(layers.size()) - 1; i >= 0; i--)
            {
                const std::shared_ptr<UILayer> & l = layers[(size_t)(i)];
                if(!l || l == m_Window->m_BaseLayer || l->GetName().empty()) continue;
                bool ras = FHCmpRaster(l) != nullptr;
                std::string label = std::string(ras? ICON_LC_GRID_3X3 : ICON_LC_LAYERS) + "  " + l->GetName();
                if(ImGui::Selectable(label.c_str(),l->GetName() == cur))
                {
                    cur = l->GetName();
                    changed = true;
                }
            }
            ImGui::EndCombo();
        }
        return changed;
    };
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(c.accent,"%s",ICON_LC_COLUMNS_2);
    ImGui::SameLine(0,8.0f * s);
    bool ch = pick("##cmpa",st.a,"A");
    ImGui::SameLine(0,4.0f * s);
    if(FHUI::IconButton(ICON_LC_ARROW_LEFT_RIGHT,"Swap A and B",false,ImGui::GetFrameHeight()))
    {
        std::swap(st.a,st.b);
        ch = true;
    }
    ImGui::SameLine(0,4.0f * s);
    ch = pick("##cmpb",st.b,"B") || ch;
    if(ch)
    {
        st.pane.clear();
        st.stats_dirty = true;
        st.version++;
    }
    ImGui::SameLine(0,12.0f * s);
    static const char * modes[] = {ICON_LC_SPLIT "  Swipe",ICON_LC_SCAN_SEARCH "  Lens",ICON_LC_COLUMNS_2 "  Side by side",ICON_LC_DIFF "  Difference"};
    static const char * tips[] = {"A divider: A on one side, B on the other (drag it; a double click turns it)",
                                  "B in a circle around the cursor, A around it (the wheel with Shift: the size)",
                                  "Two panes that move together: A left, B right; the cursor is shown in both",
                                  "The difference of two rasters, computed live on the GPU every frame (also while a simulation runs)"};
    for(int i = 0; i < 4; i++)
    {
        if(i > 0) ImGui::SameLine(0,3.0f * s);
        if(FHChip(modes[i],st.mode == i,tips[i]) && st.mode != i)
        {
            st.mode = i;
            st.stats_dirty = true;
            st.version++;
        }
    }
    ImGui::SameLine(0,10.0f * s);
    if(st.mode == FHCMP_SWIPE)
    {
        if(FHUI::IconButton(st.vertical? ICON_LC_SQUARE_SPLIT_HORIZONTAL : ICON_LC_SQUARE_SPLIT_VERTICAL,st.vertical? "Divider from left to right (A above, B below)" : "Divider from top to bottom (A left, B right)",false,ImGui::GetFrameHeight()))
        {
            st.vertical = !st.vertical;
        }
        ImGui::SameLine(0,3.0f * s);
    }
    if(FHUI::IconButton(ICON_LC_IMAGE_DOWN,"Export the map as on the screen (with the comparison)",false,ImGui::GetFrameHeight()))
    {
        OpenExport();
    }
    ImGui::SameLine(0,3.0f * s);
    if(FHUI::IconButton(ICON_LC_X,"Stop comparing",false,ImGui::GetFrameHeight()))
    {
        ImGui::End();
        ImGui::PopStyleVar(2);
        StopCompare();
        return;
    }

    if(mw->Is3DView())
    {
        ImGui::TextColored(c.warning,"%s  The comparison is shown in the 2D view",ICON_LC_INFO);
    }
    if(st.mode != FHCMP_DIFF)
    {
        ImGui::PushFont(FHUI::Font(FHUI::FontSmall));
        ImGui::TextColored(c.text_secondary,"A shows A with the other layers, B shows B with them; the A and B buttons in the layer list choose where each other layer is shown.");
        ImGui::PopFont();
    }else
    {
        DrawCompareDifferenceSettings();
    }
    if(!st.note.empty())
    {
        ImGui::TextColored(c.text_secondary,"%s  %s",ICON_LC_INFO,st.note.c_str());
    }
    ImGui::End();
    ImGui::PopStyleVar(2);
}

void FHShell::DrawCompareDifferenceSettings()
{
    Ref<MapWidget> mw = m_Window->GetMapWidget();
    FHCompareState & st = mw->m_Compare;
    const FHUI::Palette & c = FHUI::Colors();
    float s = FHUI::Scale();
    bool ch = false;
    ImGui::SetNextItemWidth(190.0f * s);
    if(ImGui::BeginCombo("##cmpdiff",FHCmpDiffNames[std::clamp(st.diff,0,4)]))
    {
        for(int i = 0; i < 5; i++)
        {
            if(ImGui::Selectable(FHCmpDiffNames[i],st.diff == i)) { st.diff = i; ch = true; }
        }
        ImGui::EndCombo();
    }
    ImGui::SameLine(0,8.0f * s);
    if(st.diff == FHCMPD_EXPR)
    {
        ImGui::SetNextItemWidth(220.0f * s);
        if(ImGui::InputText("##cmpexpr",&st.expr)) ch = true;
        FHUI::Tooltip("A and B, numbers, + - * / ^, < > <= >= == !=, && || !, c ? x : y, abs sqrt log log10 exp floor ceil round sign min max pow clamp. For example: A > 0.3 && B < 0.3, max(A, B), (B - A) / A");
        ImGui::SameLine(0,8.0f * s);
    }
    if(st.diff == FHCMPD_CATEGORIES)
    {
        ImGui::SetNextItemWidth(110.0f * s);
        if(ImGui::DragFloat("##cmpwet",&st.wet,0.005f,0.0f,1e6f,"wet from %.3g")) ch = true;
        FHUI::Tooltip("A cell is wet (flooded) from this value (for water depths in m)");
        ImGui::SameLine(0,8.0f * s);
    }
    ImGui::SetNextItemWidth(110.0f * s);
    if(ImGui::DragFloat("##cmphide",&st.hide,0.005f,0.0f,1e9f,"hide < %.3g")) ch = true;
    FHUI::Tooltip("Changes smaller than this are not shown (noise); in percent for the change in percent");
    ImGui::SameLine(0,8.0f * s);
    if(st.diff != FHCMPD_CATEGORIES)
    {
        if(ImGui::Checkbox("Auto range",&st.auto_range)) ch = true;
        if(!st.auto_range)
        {
            ImGui::SameLine(0,4.0f * s);
            ImGui::SetNextItemWidth(90.0f * s);
            if(ImGui::DragFloat("##cmprange",&st.range,0.01f * std::max(0.01f,st.range),1e-6f,1e12f,"+- %.3g")) ch = true;
        }
        ImGui::SameLine(0,8.0f * s);
    }
    if(ImGui::Checkbox("No data = 0",&st.nodata_zero)) ch = true;
    FHUI::Tooltip("Cells without a value count as 0 (dry), as for water depths: water where there was none is a change");
    ImGui::SameLine(0,8.0f * s);
    ImGui::SetNextItemWidth(80.0f * s);
    ImGui::SliderFloat("##cmpop",&st.opacity,0.1f,1.0f,"opacity %.2f");
    ImGui::SameLine(0,8.0f * s);
    if(FHUI::SecondaryButton(ICON_LC_SAVE "  Save as layer"))
    {
        std::string err;
        if(!CompareSaveLayer(err)) Message("Compare",err,2);
    }
    FHUI::Tooltip("The difference on the grid of A, for the whole raster (not only the view), as a new layer");
    if(ch)
    {
        st.stats_dirty = true;
        st.version++;
    }
    if(st.diff == FHCMPD_EXPR && !st.expr_err.empty())
    {
        ImGui::TextColored(c.error,"%s  %s",ICON_LC_CIRCLE_ALERT,st.expr_err.c_str());
    }

    //the legend and the statistics of the view
    ImDrawList * dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    float lw = 200.0f * s, lh = 10.0f * s;
    std::string unit = st.diff == FHCMPD_PCT? std::string("%") : (st.diff == FHCMPD_RATIO? std::string("") : st.unit);
    if(st.diff == FHCMPD_CATEGORIES)
    {
        float x = p.x;
        for(int k = 0; k < 5; k++)
        {
            dl->AddRectFilled(ImVec2(x,p.y + 2.0f * s),ImVec2(x + lh,p.y + 2.0f * s + lh),FHCmpCatColors[k],2.0f * s);
            ImGui::SetCursorScreenPos(ImVec2(x + lh + 4.0f * s,p.y - 2.0f * s));
            ImGui::TextUnformatted(FHCmpCatNames[k]);
            x += lh + 12.0f * s + ImGui::CalcTextSize(FHCmpCatNames[k]).x;
        }
        ImGui::SetCursorScreenPos(ImVec2(p.x,p.y + lh + 8.0f * s));
    }else
    {
        int n = 48;
        for(int i = 0; i < n; i++)
        {
            float t0 = -1.0f + 2.0f * i/n;
            dl->AddRectFilled(ImVec2(p.x + lw * i/n,p.y + 2.0f * s),ImVec2(p.x + lw * (i + 1)/n + 1.0f,p.y + 2.0f * s + lh),FHCmpDiverging(t0 + 1.0f/n));
        }
        double center = st.diff == FHCMPD_RATIO? 1.0 : 0.0;
        std::string lo = FHCmpNum(center - st.range), hi = "+" + FHCmpNum(st.range);
        if(st.diff == FHCMPD_RATIO) hi = FHCmpNum(center + st.range);
        std::string title = std::string(FHCmpDiffNames[std::clamp(st.diff,0,4)]) + (unit.empty()? "" : " (" + unit + ")");
        ImGui::SetCursorScreenPos(ImVec2(p.x,p.y + lh + 4.0f * s));
        ImGui::PushFont(FHUI::Font(FHUI::FontSmall));
        ImGui::TextColored(c.text_secondary,"%s",lo.c_str());
        ImGui::SameLine(lw * 0.5f - ImGui::CalcTextSize(title.c_str()).x * 0.5f + (p.x - ImGui::GetWindowPos().x));
        ImGui::TextUnformatted(title.c_str());
        ImGui::SameLine(lw - ImGui::CalcTextSize(hi.c_str()).x + (p.x - ImGui::GetWindowPos().x));
        ImGui::TextColored(c.text_secondary,"%s",hi.c_str());
        ImGui::PopFont();
        //(the histogram of the change in view, next to the legend)
        if(st.stats.valid && !st.stats.hist.empty())
        {
            std::vector<float> h(st.stats.hist.begin(),st.stats.hist.end());
            ImGui::SetCursorScreenPos(ImVec2(p.x + lw + 14.0f * s,p.y - 2.0f * s));
            ImGui::PushStyleColor(ImGuiCol_FrameBg,ImVec4(0,0,0,0));
            ImGui::PushStyleColor(ImGuiCol_PlotHistogram,c.accent);
            ImGui::PlotHistogram("##cmphist",h.data(),(int)(h.size()),0,nullptr,0.0f,FLT_MAX,ImVec2(140.0f * s,lh + 22.0f * s));
            ImGui::PopStyleColor(2);
            FHUI::Tooltip("The change in view: how many pixels have which change (from the lower to the upper end of the legend)");
            ImGui::SetCursorScreenPos(ImVec2(p.x,p.y + lh + 26.0f * s));
        }
    }
    //the numbers: the areas from the pixels on the screen
    if(st.stats.valid)
    {
        double lon0,lat0,lon1,lat1,lon2,lat2;
        float ratio = std::max(0.1f,m_Window->pixelRatio());
        ImVec2 mc(0.5f * (m_MapMin.x + m_MapMax.x),0.5f * (m_MapMin.y + m_MapMax.y));
        double px_m2 = std::nan("");
        if(ScreenToLonLat(mc,lon0,lat0) && ScreenToLonLat(ImVec2(mc.x + 100.0f * ratio,mc.y),lon1,lat1) && ScreenToLonLat(ImVec2(mc.x,mc.y + 100.0f * ratio),lon2,lat2))
        {
            double dx = FHCmpHaversine(lon0,lat0,lon1,lat1)/100.0, dy = FHCmpHaversine(lon0,lat0,lon2,lat2)/100.0;
            px_m2 = dx * dy;
        }
        const FHCompareStats & r = st.stats;
        std::vector<std::string> items;
        if(st.diff == FHCMPD_CATEGORIES)
        {
            for(int k = 0; k < 4; k++) items.push_back(std::string(FHCmpCatNames[k]) + " " + FHCmpArea((double)(r.cat[k]) * px_m2));
        }else
        {
            items.push_back(std::string(ICON_LC_TRENDING_UP) + " larger " + FHCmpArea((double)(r.n_up) * px_m2));
            items.push_back(std::string(ICON_LC_TRENDING_DOWN) + " smaller " + FHCmpArea((double)(r.n_down) * px_m2));
            if(r.n > 0) items.push_back("mean " + FHCmpNum(r.sum/(double)(r.n)) + (unit.empty()? "" : " " + unit));
            items.push_back("max +" + FHCmpNum(r.max_up) + " / " + FHCmpNum(r.max_down));
        }
        if(st.unit == "m" && (st.diff == FHCMPD_DIFF || st.diff == FHCMPD_CATEGORIES) && std::isfinite(px_m2))
        {
            items.push_back("volume " + std::string(r.sum >= 0.0? "+" : "") + FHCmpVolume(r.sum * px_m2));
        }
        ImGui::PushFont(FHUI::Font(FHUI::FontSmall));
        for(size_t i = 0; i < items.size(); i++)
        {
            if(i > 0) ImGui::SameLine(0,14.0f * s);
            ImGui::TextUnformatted(items[i].c_str());
        }
        ImGui::SameLine(0,14.0f * s);
        ImGui::TextColored(c.text_disabled,"(in view)");
        ImGui::PopFont();
    }
}

// --- on the map: the divider, the labels, the cursor in the other pane ---------------------------------------------------

void FHShell::DrawCompareOverlay()
{
    Ref<MapWidget> mw = m_Window->GetMapWidget();
    if(!mw) return;
    FHCompareState & st = mw->m_Compare;
    bool drawn = st.active && !mw->Is3DView();
    if(!drawn)
    {
        if(m_CompareBlocked)
        {
            mw->SetInteractive(true);
            m_CompareBlocked = false;
        }
        return;
    }
    const FHUI::Palette & c = FHUI::Colors();
    float s = FHUI::Scale();
    ImGuiIO & io = ImGui::GetIO();
    float ratio = std::max(0.1f,m_Window->pixelRatio());
    float mw_w = m_MapMax.x - m_MapMin.x, mw_h = m_MapMax.y - m_MapMin.y;
    ImDrawList * dl = ImGui::GetBackgroundDrawList();
    dl->PushClipRect(m_MapMin,m_MapMax,true);
    auto tag = [&](ImVec2 at, const char * letter, const std::string & name, bool right_aligned)
    {
        std::string t = std::string(letter) + "  " + name;
        ImVec2 ts = ImGui::CalcTextSize(t.c_str());
        float pad = 6.0f * s;
        ImVec2 a(right_aligned? at.x - ts.x - 2.0f * pad : at.x,at.y);
        dl->AddRectFilled(a,ImVec2(a.x + ts.x + 2.0f * pad,a.y + ts.y + 2.0f * pad * 0.7f),IM_COL32(15,23,42,200),6.0f * s);
        dl->AddText(ImVec2(a.x + pad,a.y + pad * 0.7f),IM_COL32(255,255,255,255),t.c_str());
    };
    float top = m_MapMin.y + 64.0f * s;
    float left_x = m_MapMin.x + (m_ShowLayers? m_LayersWidth : 0.0f) + 12.0f * s;
    float right_x = m_MapMax.x - (m_Drawer != Drawer::None? m_DrawerWidth + 12.0f * s : 0.0f) - 60.0f * s;
    if(st.mode == FHCMP_DIFF)
    {
        dl->PopClipRect();
        return;
    }
    bool handle_active = false;
    if(st.mode == FHCMP_SWIPE)
    {
        float split = std::clamp(st.split,0.0f,1.0f);
        if(st.vertical)
        {
            float x = m_MapMin.x + split * mw_w;
            tag(ImVec2(std::max(left_x,x - 12.0f * s),top),"A",st.a,true);
            tag(ImVec2(std::min(right_x,x + 12.0f * s),top),"B",st.b,false);
        }else
        {
            float y = m_MapMin.y + split * mw_h;
            tag(ImVec2(left_x,std::max(top,y - 40.0f * s)),"A",st.a,false);
            tag(ImVec2(left_x,y + 12.0f * s),"B",st.b,false);
        }
        //the handle: a window along the divider that takes the mouse
        float hw = 18.0f * s;
        ImVec2 hp = st.vertical? ImVec2(m_MapMin.x + split * mw_w - 0.5f * hw,m_MapMin.y) : ImVec2(m_MapMin.x,m_MapMin.y + split * mw_h - 0.5f * hw);
        ImVec2 hs = st.vertical? ImVec2(hw,mw_h) : ImVec2(mw_w,hw);
        ImGui::SetNextWindowPos(hp);
        ImGui::SetNextWindowSize(hs);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(0,0));
        ImGui::Begin("##cmphandle",nullptr,ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoBringToFrontOnFocus);
        ImGui::InvisibleButton("##cmpdrag",hs);
        bool hov = ImGui::IsItemHovered();
        handle_active = ImGui::IsItemActive();
        if(hov || handle_active) ImGui::SetMouseCursor(st.vertical? ImGuiMouseCursor_ResizeEW : ImGuiMouseCursor_ResizeNS);
        if(hov && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) st.vertical = !st.vertical;
        if(handle_active)
        {
            st.split = st.vertical? std::clamp((io.MousePos.x - m_MapMin.x)/std::max(1.0f,mw_w),0.01f,0.99f) : std::clamp((io.MousePos.y - m_MapMin.y)/std::max(1.0f,mw_h),0.01f,0.99f);
        }
        if(hov) FHUI::Tooltip("Drag to move the divider, double click to turn it");
        ImGui::End();
        ImGui::PopStyleVar();
        //(the knob in the middle of the divider)
        ImVec2 kc = st.vertical? ImVec2(m_MapMin.x + split * mw_w,m_MapMin.y + 0.5f * mw_h) : ImVec2(m_MapMin.x + 0.5f * mw_w,m_MapMin.y + split * mw_h);
        float kr = 14.0f * s;
        dl->AddCircleFilled(kc,kr,IM_COL32(255,255,255,245));
        dl->AddCircle(kc,kr,ImGui::ColorConvertFloat4ToU32(c.accent),0,2.0f * s);
        ImU32 ac = ImGui::ColorConvertFloat4ToU32(c.accent);
        float a = 5.0f * s;
        if(st.vertical)
        {
            dl->AddTriangleFilled(ImVec2(kc.x - 2.0f * s - a,kc.y),ImVec2(kc.x - 2.0f * s,kc.y - a),ImVec2(kc.x - 2.0f * s,kc.y + a),ac);
            dl->AddTriangleFilled(ImVec2(kc.x + 2.0f * s + a,kc.y),ImVec2(kc.x + 2.0f * s,kc.y - a),ImVec2(kc.x + 2.0f * s,kc.y + a),ac);
        }else
        {
            dl->AddTriangleFilled(ImVec2(kc.x,kc.y - 2.0f * s - a),ImVec2(kc.x - a,kc.y - 2.0f * s),ImVec2(kc.x + a,kc.y - 2.0f * s),ac);
            dl->AddTriangleFilled(ImVec2(kc.x,kc.y + 2.0f * s + a),ImVec2(kc.x - a,kc.y + 2.0f * s),ImVec2(kc.x + a,kc.y + 2.0f * s),ac);
        }
    }else if(st.mode == FHCMP_LENS)
    {
        //(the lens follows the cursor on the map; Shift with the wheel changes its size)
        if(m_CursorOnMap)
        {
            st.lens_x = (io.MousePos.x - m_MapMin.x)/ratio;
            st.lens_y = (io.MousePos.y - m_MapMin.y)/ratio;
            if(io.KeyShift && io.MouseWheel != 0.0f)
            {
                st.lens_r = std::clamp(st.lens_r * (io.MouseWheel > 0.0f? 1.15f : 1.0f/1.15f),30.0f,1200.0f);
            }
        }
        tag(ImVec2(left_x,top),"A",st.a,false);
        if(st.lens_x >= 0.0f)
        {
            ImVec2 lc(m_MapMin.x + st.lens_x * ratio,m_MapMin.y + st.lens_y * ratio);
            tag(ImVec2(lc.x + st.lens_r * ratio * 0.72f,lc.y - st.lens_r * ratio * 0.72f - 24.0f * s),"B",st.b,false);
        }
    }else if(st.mode == FHCMP_SIDE)
    {
        float mid = m_MapMin.x + 0.5f * mw_w;
        tag(ImVec2(left_x,top),"A",st.a,false);
        tag(ImVec2(mid + 12.0f * s,top),"B",st.b,false);
        //the cursor at the same place in the other pane
        if(m_CursorOnMap)
        {
            ImVec2 m = io.MousePos;
            ImVec2 g(m.x < mid? m.x + 0.5f * mw_w : m.x - 0.5f * mw_w,m.y);
            float r = 9.0f * s;
            dl->AddLine(ImVec2(g.x - r,g.y),ImVec2(g.x + r,g.y),IM_COL32(255,255,255,230),3.0f * s);
            dl->AddLine(ImVec2(g.x,g.y - r),ImVec2(g.x,g.y + r),IM_COL32(255,255,255,230),3.0f * s);
            dl->AddLine(ImVec2(g.x - r,g.y),ImVec2(g.x + r,g.y),ImGui::ColorConvertFloat4ToU32(c.accent),1.5f * s);
            dl->AddLine(ImVec2(g.x,g.y - r),ImVec2(g.x,g.y + r),ImGui::ColorConvertFloat4ToU32(c.accent),1.5f * s);
        }
    }
    dl->PopClipRect();
    //(dragging the divider does not move the map)
    if(handle_active && !m_CompareBlocked)
    {
        mw->SetInteractive(false);
        m_CompareBlocked = true;
    }else if(!handle_active && m_CompareBlocked)
    {
        mw->SetInteractive(true);
        m_CompareBlocked = false;
    }
}

// the button of a layer in the layer list: in which pane it is shown (both, only A, only B)
void FHShell::DrawCompareLayerChip(const std::shared_ptr<UILayer> & l, float size)
{
    Ref<MapWidget> mw = m_Window->GetMapWidget();
    if(!mw || !l) return;
    FHCompareState & st = mw->m_Compare;
    if(!st.active || st.mode == FHCMP_DIFF) return;
    int pane = l->GetName() == st.a? 1 : (l->GetName() == st.b? 2 : st.PaneOf(l->GetUID()));
    const char * label = pane == 1? "A" : (pane == 2? "B" : "AB");
    ImGui::SameLine(0,2.0f * FHUI::Scale());
    bool fixed = l->GetName() == st.a || l->GetName() == st.b;
    ImGui::PushID("cmppane");
    if(FHUI::IconButton(label,fixed? "This layer is compared (A or B)" : "Shown in: both (AB), only A, only B (click to change)",pane != 0,size) && !fixed)
    {
        st.pane[l->GetUID()] = (pane + 1) % 3;
    }
    ImGui::PopID();
}

// --- saving the difference --------------------------------------------------------------------------------------------

// the comparison of two maps on the grid of A (B sampled at the centers of the cells of A, in its own projection):
// the difference, change, ratio, categories or expression of the settings (the saved layer, LayerExpression)
GeoMapf * FHCompareComputeMap(const std::shared_ptr<GeoMapf> & ca, const std::shared_ptr<GeoMapf> & cb, const FHCompareState & st, const FHExpr * ex,
                             size_t * cat, size_t & n, double & sum, double & mx)
{
    for(int k = 0; k < 5; k++) cat[k] = 0;
    n = 0;
    sum = 0.0;
    mx = 0.0;
    GeoMapf * out = ca->GetCopy0();
    int rows = ca->nrRows(), cols = ca->nrCols();
    GeoProjection pa = GeoProjection::FromString(ca->projectionstring()), pb = GeoProjection::FromString(cb->projectionstring());
    bool same_grid = rows == cb->nrRows() && cols == cb->nrCols() && std::fabs(ca->west() - cb->west()) < 1e-9 && std::fabs(ca->north() - cb->north()) < 1e-9 &&
                     std::fabs(ca->cellSizeX() - cb->cellSizeX()) < 1e-12 && std::fabs(ca->cellSizeY() - cb->cellSizeY()) < 1e-12;
    bool same_proj = !pa.IsValid() || !pb.IsValid() || pa.IsEqualTo(pb);
    std::shared_ptr<GeoCoordTransformer> tr = same_proj? nullptr : GeoCoordTransformer::GetCoordTransformerSP(pa,pb);
    auto bval = [&](int r, int c) -> double
    {
        if(same_grid)
        {
            float v = cb->data[r][c];
            return pcr::isMV(v)? std::nan("") : (double)(v);
        }
        double x = ca->west() + (c + 0.5) * ca->cellSizeX(), y = ca->north() + (r + 0.5) * ca->cellSizeY();
        if(tr)
        {
            BoundingBox b = tr->Transform(BoundingBox(x,x,y,y));
            x = b.GetMinX();
            y = b.GetMinY();
        }
        double fc = std::floor((x - cb->west())/cb->cellSizeX()), fr = std::floor((y - cb->north())/cb->cellSizeY());
        if(!(fr >= 0.0 && fc >= 0.0 && fr < cb->nrRows() && fc < cb->nrCols())) return std::nan("");
        float v = cb->data[(int)(fr)][(int)(fc)];
        return pcr::isMV(v)? std::nan("") : (double)(v);
    };
    for(int r = 0; r < rows; r++)
    {
        for(int c = 0; c < cols; c++)
        {
            float av = ca->data[r][c];
            double a = pcr::isMV(av)? std::nan("") : (double)(av);
            double b = bval(r,c);
            bool na = !std::isfinite(a), nb = !std::isfinite(b);
            pcr::setMV(out->data[r][c]);
            if(na && nb) continue;
            if(st.nodata_zero || st.diff == FHCMPD_CATEGORIES) { if(na) { a = 0.0; na = false; } if(nb) { b = 0.0; nb = false; } }
            double v = std::nan("");
            if(st.diff == FHCMPD_CATEGORIES)
            {
                bool wa = a >= st.wet, wb = b >= st.wet;
                if(!wa && !wb) continue;
                double d = b - a;
                int k = (!wa && wb)? 0 : ((wa && !wb)? 1 : (d > st.hide? 2 : (d < -st.hide? 3 : 4)));
                cat[k]++;
                v = k + 1;
                sum += d;
                n++;
            }else
            {
                if(na || nb) continue;
                if(st.diff == FHCMPD_PCT) v = std::fabs(a) < 1e-9? std::nan("") : (b - a)/std::fabs(a) * 100.0;
                else if(st.diff == FHCMPD_RATIO) v = std::fabs(a) < 1e-9? std::nan("") : b/a;
                else if(st.diff == FHCMPD_EXPR) v = ex? ex->Eval(a,b) : std::nan("");
                else v = b - a;
                if(!std::isfinite(v)) continue;
                double d = v - (st.diff == FHCMPD_RATIO? 1.0 : 0.0);
                sum += d;
                n++;
                mx = std::max(mx,std::fabs(d));
            }
            out->data[r][c] = (float)(v);
        }
    }
    return out;
}

bool FHShell::CompareSaveLayer(std::string & err, std::string * made)
{
    Ref<MapWidget> mw = m_Window->GetMapWidget();
    if(!mw) { err = "No map"; return false; }
    FHCompareState st = mw->m_Compare;
    std::shared_ptr<DataItem> da = GetDataCatalog().Find(st.a), db = GetDataCatalog().Find(st.b);
    GeoMapf * ma = da? da->As<GeoMapf>() : nullptr;
    GeoMapf * mb = db? db->As<GeoMapf>() : nullptr;
    if(ma == nullptr || mb == nullptr)
    {
        err = "The difference can be saved for two rasters of the data of this session (A and B)";
        return false;
    }
    std::shared_ptr<FHExpr> ex;
    if(st.diff == FHCMPD_EXPR)
    {
        ex = std::make_shared<FHExpr>();
        if(!ex->Parse(st.expr,err)) { err = "The expression is not valid: " + err; return false; }
    }
    //(copies: the data may change or be removed while this runs)
    std::shared_ptr<GeoMapf> ca(ma->GetCopy()), cb(mb->GetCopy());
    std::string name;
    {
        static const char * what[] = {"Difference","Change (%)","Ratio","Change categories","Expression"};
        std::string base = std::string(what[std::clamp(st.diff,0,4)]) + " " + st.b + " - " + st.a;
        if(st.diff == FHCMPD_RATIO) base = "Ratio " + st.b + " / " + st.a;
        name = base;
        for(int k = 2; GetDataCatalog().Find(name); k++) name = base + " " + std::to_string(k);
    }
    if(made) *made = name;
    FFUIWindow * w = m_Window;
    FHShell * shell = this;
    Message("Compare","Computing " + name + "...",0);
    FHRunInBackground([w, shell, ca, cb, st, ex, name]()
    {
        size_t cat[5];
        size_t n = 0;
        double sum = 0.0, mx = 0.0;
        GeoMapf * out = FHCompareComputeMap(ca,cb,st,ex.get(),cat,n,sum,mx);
        UIPost([w, shell, out, st, name, cat, n, sum, mx]()
        {
            std::string desc = "The comparison of " + st.b + " with " + st.a;
            if(st.diff == FHCMPD_CATEGORIES) desc += ": 1 newly wet, 2 no longer wet, 3 deeper, 4 shallower, 5 about the same (wet from " + FHCmpNum(st.wet) + ")";
            else if(st.diff == FHCMPD_EXPR) desc += ": " + st.expr;
            std::shared_ptr<DataItem> d = GetDataCatalog().Add(out,name,"Results",desc);
            if(!d) return;
            if(st.diff == FHCMPD_CATEGORIES) d->SetMeta("classes","1=newly wet;2=no longer wet;3=deeper;4=shallower;5=about the same");
            w->ShowData(d,false);
            std::shared_ptr<UILayer> l = w->GetLayerByName(name);
            if(l && l->GetStyleRP() != nullptr && st.diff != FHCMPD_CATEGORIES)
            {
                //(a diverging style around 0, or 1 for the ratio)
                const FHGradientPreset * p = FHFindGradient("Difference");
                MapLayerStyle * ls = l->GetStyleRP();
                double mn = 0.0, mxv = 0.0;
                if(p) ls->m_ColorGradientb1 = FHGradientOf(*p,&mn,&mxv);
                double c0 = st.diff == FHCMPD_RATIO? 1.0 : 0.0, r = mx > 0.0? mx : 1.0;
                if(st.auto_range && st.stats.valid && st.stats.p98 > 0.0) r = st.stats.p98;
                if(!st.auto_range) r = st.range;
                ls->m_Intervalb1.m_min = c0 - r;
                ls->m_Intervalb1.m_max = c0 + r;
                ls->m_RangeManual = true;
            }
            std::string text = name + " is in the layers";
            if(st.diff == FHCMPD_CATEGORIES) text += " (newly wet " + std::to_string(cat[0]) + " cells, no longer wet " + std::to_string(cat[1]) + ")";
            else if(n > 0) text += " (mean " + FHCmpNum(sum/(double)(n)) + ")";
            shell->Message("Compare",text,1);
        });
        (void)mx;
    },"the difference of two maps");
    FHCmpDone("MapCompareSave()");
    return true;
}

// the values of A, B and their difference at a place (the probe)
bool FHShell::CompareProbe(double lon, double lat, std::vector<std::pair<std::string,std::string>> & out)
{
    Ref<MapWidget> mw = m_Window->GetMapWidget();
    if(!mw || !mw->m_Compare.active) return false;
    const FHCompareState & st = mw->m_Compare;
    std::shared_ptr<DataItem> da = GetDataCatalog().Find(st.a), db = GetDataCatalog().Find(st.b);
    GeoMapf * ma = da? da->As<GeoMapf>() : nullptr;
    GeoMapf * mb = db? db->As<GeoMapf>() : nullptr;
    if(ma == nullptr && mb == nullptr) return false;
    double a = std::nan(""), b = std::nan("");
    bool ha = ma != nullptr && FHMapValueAt(ma,lon,lat,a,m_Window);
    bool hb = mb != nullptr && FHMapValueAt(mb,lon,lat,b,m_Window);
    out.push_back({"A: " + st.a,ha? FHCmpNum(a,5) : std::string("no value")});
    out.push_back({"B: " + st.b,hb? FHCmpNum(b,5) : std::string("no value")});
    if(st.nodata_zero) { if(!ha) { a = 0.0; ha = ma != nullptr; } if(!hb) { b = 0.0; hb = mb != nullptr; } }
    if(ha && hb)
    {
        out.push_back({"B - A",FHCmpNum(b - a,5) + (st.unit == "m"? " m" : "")});
        if(std::fabs(a) > 1e-9) out.push_back({"change",FHCmpNum((b - a)/std::fabs(a) * 100.0,4) + " %"});
        if(st.diff == FHCMPD_EXPR)
        {
            FHExpr e;
            std::string err;
            if(e.Parse(st.expr,err)) out.push_back({st.expr,FHCmpNum(e.Eval(a,b),5)});
        }
    }
    return true;
}
