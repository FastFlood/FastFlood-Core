#include "../../common/defines.h"
#include "../../util/platform/fhplatform.h"

#if FF_HAS_VISUAL

/*
 * Measuring on the map, the keyboard shortcuts window and the clipboard of the map
 *  - the measure tool: clicks on the map add points; a line gives the length of each part and the total, an area the
 *    area and the perimeter. Lengths and areas are geodesic: on the WGS84 ellipsoid (the geodesic routines of PROJ,
 *    after Karney), so they are right at any scale and in any projection of the map, unlike lengths in map units.
 *    Enter or a double click ends the line, Backspace removes the last point, Esc stops. The result can be copied or
 *    added as a vector layer (GeoJSON).
 *  - the shortcuts window: the list of fhshortcuts.h, by group
 *  - Ctrl+C on the map: the map as an image on the clipboard (Windows), else the coordinates of the cursor;
 *    Ctrl+V: files (opened), GeoJSON text (a new layer) or coordinates ("51.4, 5.77": the map goes there)
 */

#include "../../common/registry/scenariolink.h"
#include "fhshell.h"
#include "fhui.h"
#include "fhshortcuts.h"
#include "../windowmanager.h"
#include "../uicommands.h"
#include "../../util/platform/fhclipboard.h"
#include "imgui.h"
#include <geodesic.h>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <filesystem>
#include <regex>
#include <chrono>

// --- profile of the top layer -------------------------------------------------------------------------------------------

void FHShell::StartProfileOfTop()
{
    //of the simulation when there is one, else of the top raster layer
    std::string top;
    if(!m_Sim)
    {
        std::vector<std::shared_ptr<UILayer>> ls = m_Window->Layers();
        for(size_t i = ls.size(); i > 0 && top.empty(); i--)
        {
            if(ls[i - 1] && ls[i - 1] != m_Window->m_BaseLayer && ls[i - 1]->IsActive() && ls[i - 1]->GetTypeName() == "rasterlayer")
            {
                top = ls[i - 1]->GetName();
            }
        }
    }
    StartProfile(top);
}

// --- measure ------------------------------------------------------------------------------------------------------------

// the units of the measure tool: metric (m, km, ha, km2) or imperial (ft, mi, acres, mi2)
static bool s_MeasureImperial = false;

// a length (m) as text
static std::string FHMeasureLength(double m)
{
    char b[64];
    if(s_MeasureImperial)
    {
        double ft = m / 0.3048;
        if(ft < 5280.0) std::snprintf(b,sizeof(b),"%.1f ft",ft);
        else std::snprintf(b,sizeof(b),"%.3f mi",ft / 5280.0);
    }else
    {
        if(m < 1000.0) std::snprintf(b,sizeof(b),"%.1f m",m);
        else std::snprintf(b,sizeof(b),"%.3f km",m / 1000.0);
    }
    return std::string(b);
}

// an area (m2) as text
static std::string FHMeasureArea(double a)
{
    char b[64];
    if(s_MeasureImperial)
    {
        double acres = a / 4046.8564224;
        if(acres < 640.0) std::snprintf(b,sizeof(b),"%.2f acres",acres);
        else std::snprintf(b,sizeof(b),"%.3f mi\xc2\xb2",acres / 640.0);
    }else
    {
        if(a < 10000.0) std::snprintf(b,sizeof(b),"%.1f m\xc2\xb2",a);
        else if(a < 1.0e6) std::snprintf(b,sizeof(b),"%.2f ha",a / 10000.0);
        else std::snprintf(b,sizeof(b),"%.3f km\xc2\xb2  (%.0f ha)",a / 1.0e6,a / 10000.0);
    }
    return std::string(b);
}

// the WGS84 ellipsoid
static const geod_geodesic & FHGeod()
{
    static geod_geodesic g;
    static bool init = false;
    if(!init)
    {
        geod_init(&g,6378137.0,1.0 / 298.257223563);
        init = true;
    }
    return g;
}

// the geodesic length (m) between two points (longitude, latitude)
static double FHGeodLength(double lon0, double lat0, double lon1, double lat1)
{
    double s12 = 0.0, a1 = 0.0, a2 = 0.0;
    geod_inverse(&FHGeod(),lat0,lon0,lat1,lon1,&s12,&a1,&a2);
    return s12;
}

// the geodesic area (m2) and perimeter (m) of a polygon (longitude, latitude)
static void FHGeodPolygon(const std::vector<std::pair<double,double>> & pts, double & area, double & perimeter)
{
    area = 0.0;
    perimeter = 0.0;
    if(pts.size() < 3)
    {
        return;
    }
    std::vector<double> lat(pts.size()), lon(pts.size());
    for(size_t i = 0; i < pts.size(); i++)
    {
        lon[i] = pts[i].first;
        lat[i] = pts[i].second;
    }
    geod_polygonarea(&FHGeod(),lat.data(),lon.data(),(int)(pts.size()),&area,&perimeter);
    area = std::fabs(area);
}

void FHShell::StartMeasure(bool area)
{
    StopMapTool();
    m_MeasurePts.clear();
    m_MeasureOn = true;
    m_MeasureDrawing = true;
    m_MeasureArea = area;
    m_MapTool = MapTool::Measure;
    m_Window->GetMapWidget()->SetLeftDragBlocked(true);
}

void FHShell::DrawMeasureTool()
{
    if(!m_MeasureOn)
    {
        return;
    }
    const FHUI::Palette & c = FHUI::Colors();
    float s = FHUI::Scale();
    ImGuiIO & io = ImGui::GetIO();

    //drawing: clicks add points, a double click or Enter ends, Backspace removes the last point
    if(m_MapTool == MapTool::Measure && m_MeasureDrawing)
    {
        if(m_CursorOnMap && !io.WantCaptureMouse && ImGui::IsMouseReleased(ImGuiMouseButton_Left) && !ImGui::IsMouseDragPastThreshold(ImGuiMouseButton_Left,6.0f * s))
        {
            if(m_MeasurePts.empty() || std::fabs(m_MeasurePts.back().first - m_CursorLon) > 1e-12 || std::fabs(m_MeasurePts.back().second - m_CursorLat) > 1e-12)
            {
                m_MeasurePts.push_back({m_CursorLon,m_CursorLat});
            }
        }
        if(ImGui::IsKeyPressed(ImGuiKey_Backspace,true) && !io.WantTextInput && !m_MeasurePts.empty())
        {
            m_MeasurePts.pop_back();
        }
        bool done = (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) && m_CursorOnMap && !io.WantCaptureMouse) ||
                    (ImGui::IsKeyPressed(ImGuiKey_Enter,false) && !io.WantTextInput);
        if(done && m_MeasurePts.size() >= (m_MeasureArea? 3u : 2u))
        {
            m_MeasureDrawing = false;
            StopMapTool();
        }
    }else if(m_MeasureDrawing)
    {
        //the tool was stopped (Esc, another tool): keep what was measured
        m_MeasureDrawing = false;
        if(m_MapTool == MapTool::Navigate)
        {
            m_Window->GetMapWidget()->SetLeftDragBlocked(false);
        }
        if(m_MeasurePts.size() < 2)
        {
            m_MeasureOn = false;
            return;
        }
    }

    //the points, with the cursor as the next point while drawing
    std::vector<std::pair<double,double>> pts = m_MeasurePts;
    if(m_MeasureDrawing && m_CursorOnMap && !pts.empty())
    {
        pts.push_back({m_CursorLon,m_CursorLat});
    }
    double total = 0.0;
    std::vector<double> parts;
    for(size_t i = 1; i < pts.size(); i++)
    {
        parts.push_back(FHGeodLength(pts[i - 1].first,pts[i - 1].second,pts[i].first,pts[i].second));
        total += parts.back();
    }
    double area = 0.0, perimeter = 0.0;
    if(m_MeasureArea)
    {
        FHGeodPolygon(pts,area,perimeter);
    }

    //on the map: the line (or polygon), the points and the length of each part
    ImDrawList * dl = ImGui::GetBackgroundDrawList();
    dl->PushClipRect(m_MapMin,m_MapMax,true);
    std::vector<ImVec2> sp;
    bool all_on = true;
    for(const auto & p : pts)
    {
        ImVec2 q;
        if(LonLatToScreen(p.first,p.second,q))
        {
            sp.push_back(q);
        }else
        {
            all_on = false;
        }
    }
    ImU32 col = ImGui::ColorConvertFloat4ToU32(c.accent);
    ImU32 white = IM_COL32(255,255,255,255);
    if(m_MeasureArea && sp.size() >= 3 && all_on)
    {
        ImVec4 fc = c.accent;
        fc.w = 0.22f;
        dl->AddConcavePolyFilled(sp.data(),(int)(sp.size()),ImGui::ColorConvertFloat4ToU32(fc));
    }
    if(sp.size() >= 2)
    {
        int flags = (m_MeasureArea && sp.size() >= 3)? ImDrawFlags_Closed : 0;
        dl->AddPolyline(sp.data(),(int)(sp.size()),IM_COL32(255,255,255,200),flags,5.0f * s);
        dl->AddPolyline(sp.data(),(int)(sp.size()),col,flags,2.5f * s);
    }
    for(const ImVec2 & q : sp)
    {
        dl->AddCircleFilled(q,5.0f * s,white);
        dl->AddCircleFilled(q,3.0f * s,col);
    }
    // the labels of the parts, when the points are all on the screen
    if(all_on && !m_MeasureArea)
    {
        for(size_t i = 1; i < sp.size() && i - 1 < parts.size(); i++)
        {
            ImVec2 m((sp[i - 1].x + sp[i].x) * 0.5f,(sp[i - 1].y + sp[i].y) * 0.5f);
            std::string t = FHMeasureLength(parts[i - 1]);
            ImVec2 ts = ImGui::CalcTextSize(t.c_str());
            ImVec2 a(m.x - ts.x * 0.5f - 4.0f * s,m.y - ts.y - 10.0f * s);
            dl->AddRectFilled(a,ImVec2(a.x + ts.x + 8.0f * s,a.y + ts.y + 4.0f * s),IM_COL32(20,24,30,200),4.0f * s);
            dl->AddText(ImVec2(a.x + 4.0f * s,a.y + 2.0f * s),white,t.c_str());
        }
    }
    dl->PopClipRect();

    //the panel at the top of the map
    std::string result;
    if(m_MeasureArea)
    {
        result = pts.size() >= 3? "Area " + FHMeasureArea(area) + "   Perimeter " + FHMeasureLength(perimeter) : std::string("Click three or more points");
    }else
    {
        result = pts.size() >= 2? "Distance " + FHMeasureLength(total) : std::string("Click two or more points");
    }
    float left = m_MapMin.x + (m_ShowLayers? m_LayersWidth : 0.0f);
    float right = m_MapMax.x - (DrawerOnSide()? m_DrawerWidth : 0.0f);
    ImGui::SetNextWindowPos(ImVec2((left + right) * 0.5f,m_MapMin.y + 12.0f * s),ImGuiCond_Always,ImVec2(0.5f,0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding,8.0f * s);
    ImGui::Begin("##measure",nullptr,ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize);
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(c.accent,"%s",ICON_LC_RULER);
    ImGui::SameLine();
    ImGui::PushFont(FHUI::Font(FHUI::FontBold));
    ImGui::TextUnformatted("Measure");
    ImGui::PopFont();
    ImGui::SameLine(0,12.0f * s);
    if(ImGui::RadioButton("Distance",!m_MeasureArea))
    {
        StartMeasure(false);
    }
    ImGui::SameLine();
    if(ImGui::RadioButton("Area",m_MeasureArea))
    {
        StartMeasure(true);
    }
    ImGui::SameLine(0,12.0f * s);
    ImGui::SetNextItemWidth(100.0f * s);
    int units = s_MeasureImperial? 1 : 0;
    if(ImGui::Combo("##mu",&units,"Metric\0Imperial\0"))
    {
        s_MeasureImperial = units == 1;
    }
    float bs = ImGui::GetFrameHeight();
    ImGui::SameLine(0,12.0f * s);
    bool has = m_MeasurePts.size() >= (m_MeasureArea? 3u : 2u);
    if(FHUI::IconButton(ICON_LC_COPY,"Copy the result",false,bs) && has)
    {
        ImGui::SetClipboardText(result.c_str());
    }
    ImGui::SameLine(0,4.0f * s);
    if(FHUI::IconButton(ICON_LC_LAYERS,"Add as a vector layer (GeoJSON)",false,bs) && has)
    {
        // a GeoJSON file in the temporary folder, opened as a layer
        std::error_code ec;
        std::filesystem::path dir = std::filesystem::temp_directory_path(ec) / "fasthazard";
        std::filesystem::create_directories(dir,ec);
        long long stamp = (long long)(std::chrono::system_clock::now().time_since_epoch().count() % 1000000000LL);
        std::filesystem::path file = dir / ("measure_" + std::to_string(stamp) + ".geojson");
        std::ofstream f(file);
        f.precision(10);
        f << "{\"type\":\"FeatureCollection\",\"features\":[{\"type\":\"Feature\",\"properties\":{";
        if(m_MeasureArea)
        {
            f << "\"area_m2\":" << area << ",\"perimeter_m\":" << perimeter;
        }else
        {
            f << "\"length_m\":" << total;
        }
        f << "},\"geometry\":{\"type\":\"" << (m_MeasureArea? "Polygon" : "LineString") << "\",\"coordinates\":" << (m_MeasureArea? "[[" : "[");
        for(size_t i = 0; i < m_MeasurePts.size(); i++)
        {
            f << (i > 0? "," : "") << "[" << m_MeasurePts[i].first << "," << m_MeasurePts[i].second << "]";
        }
        if(m_MeasureArea)
        {
            f << ",[" << m_MeasurePts[0].first << "," << m_MeasurePts[0].second << "]";
        }
        f << (m_MeasureArea? "]]" : "]") << "}}]}\n";
        f.close();
        m_Window->Command("OpenFile(" + ScriptQuote(file.string()) + ")");
    }
    ImGui::SameLine(0,4.0f * s);
    if(FHUI::IconButton(ICON_LC_PENCIL_LINE,"Measure again",m_MeasureDrawing,bs))
    {
        StartMeasure(m_MeasureArea);
    }
    ImGui::SameLine(0,4.0f * s);
    bool close = FHUI::IconButton(ICON_LC_X,"Close (Esc)",false,bs);
    ImGui::PushFont(FHUI::Font(FHUI::FontBold));
    ImGui::TextUnformatted(result.c_str());
    ImGui::PopFont();
    if(m_MeasureDrawing)
    {
        ImGui::TextColored(c.text_secondary,"Click on the map to add points; Enter or a double click ends, Backspace removes the last point.");
        // (the same with buttons: a finger has no Enter or Backspace, and a double tap is easily missed)
        bool enough = m_MeasurePts.size() >= (m_MeasureArea? 3u : 2u);
        ImGui::BeginDisabled(!enough);
        if(FHUI::PrimaryButton(ICON_LC_CHECK "  Finish"))
        {
            m_MeasureDrawing = false;
            StopMapTool();
        }
        ImGui::EndDisabled();
        ImGui::SameLine(0,6.0f * s);
        ImGui::BeginDisabled(m_MeasurePts.empty());
        if(FHUI::SecondaryButton(ICON_LC_UNDO_2 "  Remove the last point"))
        {
            m_MeasurePts.pop_back();
        }
        ImGui::EndDisabled();
    }else
    {
        ImGui::TextColored(c.text_secondary,"Geodesic, on the WGS84 ellipsoid.");
    }
    ImGui::End();
    ImGui::PopStyleVar();
    if(close)
    {
        m_MeasureOn = false;
        m_MeasureDrawing = false;
        if(m_MapTool == MapTool::Measure)
        {
            StopMapTool();
        }
    }
}

bool FHShell::ViewCenter(double & lon, double & lat)
{
    BoundingBox v;
    if(!m_Window->GetViewRegionWGS84(v))
    {
        return false;
    }
    lon = 0.5 * (v.GetMinX() + v.GetMaxX());
    lat = 0.5 * (v.GetMinY() + v.GetMaxY());
    return true;
}

// --- keyboard shortcuts -------------------------------------------------------------------------------------------------

void FHShell::DrawShortcuts()
{
    if(!m_ShowShortcuts)
    {
        return;
    }
    const FHUI::Palette & c = FHUI::Colors();
    float s = FHUI::Scale();
    ImGuiIO & io = ImGui::GetIO();
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f,io.DisplaySize.y * 0.5f),ImGuiCond_Appearing,ImVec2(0.5f,0.5f));
    ImGui::SetNextWindowSize(FHUI::FitScreen(ImVec2(620.0f * s,560.0f * s)),ImGuiCond_Appearing);
    if(ImGui::Begin(ICON_LC_KEYBOARD "  Keyboard shortcuts###shortcuts",&m_ShowShortcuts,ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings))
    {
        std::string group;
        bool open = false;
        for(const FHShortcut & sc : FHShortcuts())
        {
            if(group != sc.group)
            {
                if(open)
                {
                    ImGui::EndTable();
                }
                group = sc.group;
                ImGui::Spacing();
                ImGui::PushFont(FHUI::Font(FHUI::FontBold));
                ImGui::TextColored(c.accent,"%s",sc.group);
                ImGui::PopFont();
                open = ImGui::BeginTable(sc.group,2,ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit);
                if(open)
                {
                    ImGui::TableSetupColumn("keys",ImGuiTableColumnFlags_WidthFixed,170.0f * s);
                    ImGui::TableSetupColumn("what",ImGuiTableColumnFlags_WidthStretch);
                }
            }
            if(open)
            {
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::PushFont(FHUI::Font(FHUI::FontBold));
                ImGui::TextUnformatted(sc.keys);
                ImGui::PopFont();
                ImGui::TableNextColumn();
                ImGui::TextWrapped("%s",sc.what);
            }
        }
        if(open)
        {
            ImGui::EndTable();
        }
    }
    ImGui::End();
}

// --- the clipboard of the map -------------------------------------------------------------------------------------------

void FHShell::CopyMap(bool coordinates_only)
{
    if(!coordinates_only)
    {
        //the map as an image where the clipboard takes images (fhplatform.h): the pixels of the map area of the window
        // taken after this frame is drawn
        if(fhplatform::Caps().screenshots_to_clipboard)
        {
            ImVec2 sc = ImGui::GetIO().DisplayFramebufferScale;
            m_Window->ScreenshotRect(":clipboard",m_MapMin.x * sc.x,m_MapMin.y * sc.y,(m_MapMax.x - m_MapMin.x) * sc.x,(m_MapMax.y - m_MapMin.y) * sc.y);
            Message("Copied","The map is on the clipboard as an image",1);
            return;
        }
    }
    if(!m_CursorOnMap)
    {
        return;
    }
    char b[96];
    std::snprintf(b,sizeof(b),"%.6f, %.6f",m_CursorLat,m_CursorLon);
    ImGui::SetClipboardText(b);
    Message("Copied",std::string("Coordinates ") + b + " (latitude, longitude)",1);
}

void FHShell::PasteOnMap()
{
    const char * ct = ImGui::GetClipboardText();
    std::string text = ct? std::string(ct) : std::string();
    //a link to a scenario of fastflood.org (or fasthazard://open?modelid=): shown, to run it here
    if(fhlink::IsLink(text))
    {
        OpenScenarioLink(text,"pasted");
        return;
    }
    //files: open them
    std::vector<std::string> files = FHPastedFiles(text);
    if(!files.empty())
    {
        for(const std::string & f : files)
        {
            m_Window->Command("OpenFile(" + ScriptQuote(f) + ")");
        }
        return;
    }
    //GeoJSON text: a new layer
    size_t first = text.find_first_not_of(" \t\r\n");
    if(first != std::string::npos && text[first] == '{' && text.find("\"type\"") != std::string::npos)
    {
        std::error_code ec;
        std::filesystem::path dir = std::filesystem::temp_directory_path(ec) / "fasthazard";
        std::filesystem::create_directories(dir,ec);
        long long stamp = (long long)(std::chrono::system_clock::now().time_since_epoch().count() % 1000000000LL);
        std::filesystem::path file = dir / ("pasted_" + std::to_string(stamp) + ".geojson");
        std::ofstream f(file,std::ios::binary);
        f << text;
        f.close();
        m_Window->Command("OpenFile(" + ScriptQuote(file.string()) + ")");
        return;
    }
    //coordinates: "lat, lon" (as Ctrl+C gives and most map sites); the order is swapped when the first can not be a
    //latitude
    static const std::regex re("^\\s*\\(?\\s*(-?[0-9]+(?:\\.[0-9]+)?)\\s*[,; ]\\s*(-?[0-9]+(?:\\.[0-9]+)?)\\s*\\)?\\s*$");
    std::smatch m;
    if(std::regex_match(text,m,re))
    {
        double a = std::stod(m[1].str());
        double b = std::stod(m[2].str());
        double lat = a, lon = b;
        if(std::fabs(a) > 90.0 && std::fabs(b) <= 90.0)
        {
            lat = b;
            lon = a;
        }
        if(std::fabs(lat) <= 90.0 && std::fabs(lon) <= 180.0)
        {
            double d = 0.005;
            char cmd[256];
            std::snprintf(cmd,sizeof(cmd),"MapZoom(Region(%.8f,%.8f,%.8f,%.8f))",lon - d,lon + d,lat - d,lat + d);
            m_Window->Command(cmd);
            return;
        }
    }
    Message("Paste","The clipboard has no files, GeoJSON or coordinates",0);
}

#endif
