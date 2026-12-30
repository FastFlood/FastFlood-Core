// Guidance in the interface: the notifications (the tasks that run, with progress and cancel, and the messages of the
// session), the undo of style changes, the actions for the data of the selected layer, the card of the results of the
// last run, and what to do in empty panels (see fhshell.h).
#include "../../common/defines.h"

#if FF_HAS_VISUAL

#include "fhseriesview.h"
#include "fhpanelsshared.h"
#include "../../common/threading/fhprogress.h"
#include "fhshortcuts.h"
#include "../layers/geo/fhimagelayer.h"
#include "../layers/geo/mapvectorlayer.h"
#include <ctime>
#include <filesystem>
#include "../fhgisutil.h"
#include "../fhstreamlines.h"
#include "../fhfield3d.h"
#include "fhgradients.h"

// the style of a layer as text and back (fhproject.cpp)
std::string FHStyleText(const MapLayerStyle & st);
bool FHStyleFromText(const std::string & text, MapLayerStyle & st);
// the settings of a run as text values by name (fhshell.cpp)
std::map<std::string,std::string> FHArgsTexts(const ToolArgs & a);

namespace
{
std::string ClockText()
{
    std::time_t t = std::time(nullptr);
    char b[16];
    std::strftime(b,sizeof(b),"%H:%M",std::localtime(&t));
    return b;
}
}

// --- notifications ------------------------------------------------------------------------------------------------------

// where the bell was drawn: a press on it is not a press elsewhere, which closes the list
static ImVec2 s_BellMin(0,0), s_BellMax(0,0);

// the bell of the status bar: the number of tasks that run, or of messages not seen; a click opens the list
void FHShell::DrawNoticesButton(float size)
{
    const FHUI::Palette & c = FHUI::Colors();
    size_t running = FHBackgroundTaskList().size();
    // a file that opens counts once: as its task with progress
    for(const auto & t : FHBackgroundTaskList()) if(t.first == "opening a file") running--;
    running += FHProgressActive().size();
    for(const auto & r : GetToolRunManager().Runs()) if(r->State() == ToolRunState::Running) running++;
    if(m_Sim && m_Sim->Active()) running++;
    std::string t = running > 0? std::to_string(running) : (m_NoticesUnseen > 0? std::to_string(m_NoticesUnseen) : std::string());
    if(size > 0.0f)
    {
        // the bell as a button, with the number on it
        ImVec2 p = ImGui::GetCursorScreenPos();
        const bool clicked = FHUI::IconButton(ICON_LC_BELL,nullptr,m_ShowNotices,size);
        s_BellMin = ImGui::GetItemRectMin();
        s_BellMax = ImGui::GetItemRectMax();
        // (not over the list itself, and for a finger only while it holds the bell: a tap leaves it there)
        if(!m_ShowNotices && (!FHUI::Finger() || ImGui::IsItemActive())) FHUI::Tooltip("Notifications: what runs (with progress and cancel) and the messages of this session");
        if(clicked)
        {
            m_ShowNotices = !m_ShowNotices;
            m_NoticesUnseen = 0;
        }
        if(!t.empty())
        {
            ImFont * f = FHUI::Font(FHUI::FontSmall);
            const float fs = f->LegacySize * 0.9f, r = fs * 0.62f;
            const ImVec2 ts = f->CalcTextSizeA(fs,FLT_MAX,0.0f,t.c_str()), m(p.x + size * 0.72f,p.y + size * 0.28f);
            const float half = std::max(r,ts.x * 0.5f + r * 0.5f);
            ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(m.x - half,m.y - r),ImVec2(m.x + half,m.y + r),ImGui::ColorConvertFloat4ToU32(c.accent),r);
            ImGui::GetWindowDrawList()->AddText(f,fs,ImVec2(m.x - ts.x * 0.5f,m.y - ts.y * 0.5f),IM_COL32_WHITE,t.c_str());
        }
        return;
    }
    ImVec4 col = running > 0? c.accent : (m_NoticesUnseen > 0? c.text : c.text_secondary);
    ImGui::TextColored(col,"%s%s%s",ICON_LC_BELL,t.empty()? "" : " ",t.c_str());
    s_BellMin = ImGui::GetItemRectMin();
    s_BellMax = ImGui::GetItemRectMax();
    if(ImGui::IsItemHovered())
    {
        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        FHUI::Tooltip("Notifications: what runs (with progress and cancel) and the messages of this session");
    }
    if(ImGui::IsItemClicked())
    {
        m_ShowNotices = !m_ShowNotices;
        m_NoticesUnseen = 0;
    }
}

void FHShell::DrawNotices()
{
    if(!m_ShowNotices) return;
    const FHUI::Palette & c = FHUI::Colors();
    float s = FHUI::Scale();
    ImGuiIO & io = ImGui::GetIO();
    // at the bell: below the bar at the top on a phone, above the status bar in a large window; never wider than the screen
    const float margin = 8.0f * s, w = std::min(380.0f * s,io.DisplaySize.x - 2.0f * margin);
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x - margin,m_FullPage? m_RibbonHeight + margin : io.DisplaySize.y - m_StatusHeight - margin),ImGuiCond_Always,ImVec2(1.0f,m_FullPage? 0.0f : 1.0f));
    ImGui::SetNextWindowSizeConstraints(ImVec2(w,0),ImVec2(w,io.DisplaySize.y * 0.6f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding,10.0f * s);
    bool open = true;
    ImGui::Begin("##notices",&open,ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize);
    ImGui::PopStyleVar();
    ImGui::PushFont(FHUI::Font(FHUI::FontBold));
    ImGui::TextUnformatted(ICON_LC_BELL "  Notifications");
    ImGui::PopFont();
    ImGui::SameLine(w - 2.0f * ImGui::GetFrameHeight() - 14.0f * s);
    if(FHUI::IconButton(ICON_LC_BRUSH_CLEANING,"Clear the messages",false)) m_Notices.clear();
    ImGui::SameLine(0,2.0f * s);
    if(FHUI::IconButton(ICON_LC_X,"Close",false)) open = false;

    // a title with a time after it: a long title wraps, and leaves room for the time
    auto titled = [&](const std::string & title, const std::string & time)
    {
        ImGui::PushTextWrapPos(w - ImGui::GetStyle().WindowPadding.x - ImGui::GetStyle().ItemSpacing.x - ImGui::CalcTextSize(time.c_str()).x);
        ImGui::TextUnformatted(title.c_str());
        ImGui::PopTextWrapPos();
        ImGui::SameLine();
        ImGui::TextColored(c.text_disabled,"%s",time.c_str());
    };

    //what runs: tools and models (progress, cancel, details), the simulation, the work in the background
    bool any = false;
    for(const auto & r : GetToolRunManager().Runs())
    {
        if(r->State() != ToolRunState::Running) continue;
        if(!any) FHUI::SectionHeader("Running");
        any = true;
        ImGui::PushID((int)(r->id));
        std::string st = r->ctx? r->ctx->Status() : std::string();
        float pr = r->ctx? (float)(r->ctx->progress.load()) : 0.0f;
        titled(r->tool_name.empty()? r->tool_id : r->tool_name,FHTimeText(r->Elapsed()));
        float bw = ImGui::GetFrameHeight();
        ImGui::ProgressBar(pr > 0.0f? pr : -1.0f * (float)(ImGui::GetTime()),ImVec2(ImGui::GetContentRegionAvail().x - 2.0f * bw - 8.0f * s,0),st.empty()? nullptr : st.c_str());
        ImGui::SameLine(0,4.0f * s);
        if(FHUI::IconButton(ICON_LC_LIST_CHECKS,"Details",false)) { m_SelectedRun = r->id; ShowDrawer(Drawer::Runs); }
        ImGui::SameLine(0,4.0f * s);
        if(FHUI::IconButton(ICON_LC_SQUARE,"Cancel",false)) m_Window->Command("RunCancel(" + std::to_string(r->id) + ")");
        ImGui::PopID();
    }
    if(m_Sim && m_Sim->Active())
    {
        if(!any) FHUI::SectionHeader("Running");
        any = true;
        ImGui::TextUnformatted(ICON_LC_WAVES "  The live simulation");
        ImGui::SameLine();
        if(ImGui::SmallButton("Open")) ShowDrawer(Drawer::Simulation);
    }
    // work with a progress: a bar, what it does and the time left
    for(const std::shared_ptr<FHProgressTask> & t : FHProgressActive())
    {
        if(!any) FHUI::SectionHeader("Running");
        any = true;
        titled(t->Title(),FHTimeText(t->Elapsed()));
        char pc[16];
        std::snprintf(pc,sizeof(pc),"%.0f %%",100.0 * t->Progress());
        ImGui::ProgressBar((float)(t->Progress()),ImVec2(-1,0),pc);
        std::string text = t->Text(), left = FHProgressLeftText(t->Remaining());
        if(!text.empty() || !left.empty())
        {
            ImGui::PushTextWrapPos(0);
            ImGui::TextColored(c.text_secondary,"%s%s%s",text.c_str(),(!text.empty() && !left.empty())? ", " : "",left.c_str());
            ImGui::PopTextWrapPos();
        }
    }
    for(const auto & t : FHBackgroundTaskList())
    {
        if(t.first == "opening a file") continue;
        if(!any) FHUI::SectionHeader("Running");
        any = true;
        FHUI::Spinner(ImGui::GetFontSize() * 0.35f);
        ImGui::SameLine();
        std::string what = t.first;
        if(!what.empty()) what[0] = (char)(std::toupper((unsigned char)(what[0])));
        ImGui::TextColored(c.text_secondary,"%s  %s",what.c_str(),FHTimeText(t.second).c_str());
    }
    //the messages, the newest first
    FHUI::SectionHeader("Messages");
    if(m_Notices.empty())
    {
        ImGui::TextColored(c.text_disabled,"No messages in this session");
    }
    for(auto it = m_Notices.rbegin(); it != m_Notices.rend(); ++it)
    {
        const char * icon = it->kind == 2? ICON_LC_CIRCLE_ALERT : (it->kind == 1? ICON_LC_CIRCLE_CHECK : ICON_LC_INFO);
        ImVec4 col = it->kind == 2? c.error : (it->kind == 1? c.success : c.accent);
        ImGui::TextColored(col,"%s",icon);
        ImGui::SameLine();
        ImGui::BeginGroup();
        titled(it->title,it->time);
        if(!it->text.empty())
        {
            ImGui::PushTextWrapPos(w - ImGui::GetStyle().WindowPadding.x);
            ImGui::TextColored(c.text_secondary,"%s",it->text.c_str());
            ImGui::PopTextWrapPos();
        }
        ImGui::EndGroup();
    }
    bool outside = ImGui::IsMouseClicked(0) && !ImGui::IsWindowHovered(ImGuiHoveredFlags_RootAndChildWindows | ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
    ImGui::End();
    if(!open || ImGui::IsKeyPressed(ImGuiKey_Escape,false)) m_ShowNotices = false;
    // a click elsewhere closes it, but not the click on the bell that opened it
    const float slop = 6.0f * s;
    const bool bell = io.MousePos.x >= s_BellMin.x - slop && io.MousePos.x <= s_BellMax.x + slop && io.MousePos.y >= s_BellMin.y - slop && io.MousePos.y <= s_BellMax.y + slop;
    if(outside && !bell) m_ShowNotices = false;
}

// --- undo of style changes ----------------------------------------------------------------------------------------------

// a change of the style of a layer in the history of commands, as the line of a script that does the same: the
// opacity, the range or the drawing with their own functions, anything else as the part of the style that changed
// (MapLayerStyle with JSON). Not when a command made the change (it is in the history already).
static void FHLogStyleChange(const std::string & name, const std::string & before, const std::string & after)
{
    nlohmann::json b, a;
    try { b = nlohmann::json::parse(before); a = nlohmann::json::parse(after); } catch(...) { return; }
    if(!a.is_object() || !b.is_object()) return;
    nlohmann::json diff = nlohmann::json::object();
    for(auto it = a.begin(); it != a.end(); ++it)
    {
        if(!b.contains(it.key()) || b[it.key()] != it.value()) diff[it.key()] = it.value();
    }
    if(diff.empty()) return;
    // a command of the last seconds on this layer: it made the change
    std::string q = ScriptQuote(name);
    std::vector<CommandEntry> recent = GetCommandLog().Entries();
    auto now = std::chrono::system_clock::now();
    for(size_t k = 0; k < recent.size() && k < 6; k++)
    {
        const CommandEntry & e = recent[recent.size() - 1 - k];
        if(now - e.time > std::chrono::seconds(3)) break;
        if(e.command.rfind("Map",0) == 0 && e.command.find(q) != std::string::npos && e.command.rfind("MapLayerStyle(",0) != 0) return;
    }
    auto only = [&](std::initializer_list<const char *> keys)
    {
        for(auto it = diff.begin(); it != diff.end(); ++it)
        {
            bool in = false;
            for(const char * k : keys) if(it.key() == k) in = true;
            if(!in) return false;
        }
        return true;
    };
    // a range that follows the view, and the adaptive terrain view, change by themselves when the map moves
    bool follows = a.value("range_follow_view",false) || (a.contains("hillshade") && a["hillshade"].is_object() && a["hillshade"].value("mode",0) == 3);
    if(follows)
    {
        bool same_switches = !diff.contains("hillshade") || (b.contains("hillshade") && b["hillshade"].is_object() &&
                             b["hillshade"].value("mode",0) == a["hillshade"].value("mode",0) && b["hillshade"].value("on",false) == a["hillshade"].value("on",false));
        if(only({"min","max","range_manual","hillshade"}) && same_switches) return;
    }
    auto num = [](double v){ char t[64]; std::snprintf(t,sizeof(t),"%.6g",v); return std::string(t); };
    std::string line;
    if(only({"transparency"}))
    {
        line = "MapLayerOpacity(" + q + ", " + num(1.0 - a.value("transparency",0.0)) + ")";
    }else if(only({"min","max","range_manual"}) && a.value("max",0.0) > a.value("min",0.0))
    {
        line = "MapLayerRange(" + q + ", " + num(a.value("min",0.0)) + ", " + num(a.value("max",0.0)) + ")";
    }else if(only({"interpolation"}))
    {
        int ip = a.value("interpolation",0);
        line = "MapLayerInterpolation(" + q + ", \"" + std::string(ip == 2? "bicubic" : (ip == 1? "linear" : "nearest")) + "\")";
    }else
    {
        line = "MapLayerStyle(" + q + ", " + ScriptQuote(diff.dump()) + ")";
    }
    GetCommandLog().Add("ui",line,1);
}

// every frame: a style that changed (and is not being dragged or typed now) is a step that can be undone
void FHShell::TrackStyles()
{
    // while a slider or a field is used, the change is not finished
    if(ImGui::IsAnyItemActive()) return;
    std::set<std::string> seen;
    for(const auto & l : m_Window->Layers())
    {
        if(!l || l == m_Window->m_BaseLayer || l->GetStyleRP() == nullptr) continue;
        std::string name = l->GetName();
        seen.insert(name);
        std::string now = FHStyleText(*l->GetStyleRP());
        auto it = m_StyleLast.find(name);
        if(it == m_StyleLast.end())
        {
            m_StyleLast[name] = now;
        }else if(it->second != now)
        {
            FHLogStyleChange(name,it->second,now);
            m_LastStyleChange = ImGui::GetTime();
            m_StyleUndo.push_back({name,it->second});
            if(m_StyleUndo.size() > 100) m_StyleUndo.erase(m_StyleUndo.begin());
            m_StyleRedo.clear();
            it->second = now;
        }
    }
    // layers that are gone
    for(auto it = m_StyleLast.begin(); it != m_StyleLast.end();)
    {
        if(seen.count(it->first) == 0) it = m_StyleLast.erase(it); else ++it;
    }
}

static bool FHApplyStyle(FFUIWindow * w, std::map<std::string,std::string> & last, const std::string & layer, const std::string & style)
{
    std::shared_ptr<UILayer> l = w->GetLayerByName(layer);
    if(!l || l->GetStyleRP() == nullptr) return false;
    if(!FHStyleFromText(style,*l->GetStyleRP())) return false;
    if(MapRasterLayer * rl = dynamic_cast<MapRasterLayer *>(l.get())) rl->m_DoDirectReplaceBufferUpdate = true;
    last[layer] = style;
    return true;
}

void FHShell::UndoStyle()
{
    // the last thing done was removing a layer: it comes back
    if(!m_RemovedLayers.empty() && m_RemovedLayers.back().time >= m_LastStyleChange && RestoreRemovedLayer())
    {
        return;
    }
    while(!m_StyleUndo.empty())
    {
        auto step = m_StyleUndo.back();
        m_StyleUndo.pop_back();
        std::string cur = m_StyleLast.count(step.first)? m_StyleLast[step.first] : std::string();
        if(FHApplyStyle(m_Window,m_StyleLast,step.first,step.second))
        {
            m_StyleRedo.push_back({step.first,cur});
            Message("Undone","The style of " + step.first + " (Ctrl+Y: again)",0);
            return;
        }
    }
    Message("Nothing to undo","No style changes of the layers",0);
}

void FHShell::RedoStyle()
{
    while(!m_StyleRedo.empty())
    {
        auto step = m_StyleRedo.back();
        m_StyleRedo.pop_back();
        std::string cur = m_StyleLast.count(step.first)? m_StyleLast[step.first] : std::string();
        if(FHApplyStyle(m_Window,m_StyleLast,step.first,step.second))
        {
            m_StyleUndo.push_back({step.first,cur});
            return;
        }
    }
}

// --- actions for the data of a layer ------------------------------------------------------------------------------------

// a few actions that fit the data of the layer, as chips under it, and the palette with all tools for it
void FHShell::DrawLayerActions(const std::shared_ptr<UILayer> & l)
{
    if(!l) return;
    const FHUI::Palette & c = FHUI::Colors();
    float s = FHUI::Scale();
    std::string name = l->GetName();
    std::shared_ptr<DataItem> di = GetDataCatalog().Find(name);
    DataKind kind = di? di->Kind() : DataKind::Other;
    struct Chip { const char * label; const char * tip; std::function<void()> f; bool on = false; };
    FHTerrain & terr_now = m_Window->GetMapWidget()->Terrain();
    bool is_terrain = terr_now.source == FHTerrain::Layer && terr_now.layer == name;
    std::vector<Chip> chips;
    if(kind == DataKind::Raster)
    {
        chips = {
            // the shading of this layer itself is the Hillshade switch of its style; the 3D heights: the mountain of its row
            {ICON_LC_MOUNTAIN_SNOW "  Hillshade map","The terrain lit from the north-west, as a new raster (the switch Hillshade above shades this layer itself)",[this, name](){ OpenToolWith("TerrainHillshade",{{"dem",name}}); }},
            {ICON_LC_TRIANGLE_RIGHT "  Slope","The steepness of the terrain, as a new raster",[this, name](){ OpenToolWith("TerrainSlope",{{"dem",name}}); }},
            {ICON_LC_CHART_LINE "  Profile","The values along a line you draw",[this, name](){ StartProfile(name); }},
            {ICON_LC_PAINT_BUCKET "  Fill gaps","Missing cells filled from the cells around them",[this, name](){ OpenToolWith("FillMissing",{{"map",name}}); }},
        };
    }else if(dynamic_cast<FHImageLayer *>(l.get()) != nullptr)
    {
        //an image (a photo, a scan, a png): in its own colors
        chips = {
            {ICON_LC_BRUSH "  Edit colors","Paint, fill or select colors on all bands of the image at once",[this, name](){ StartRasterEdit(name); }},
            {ICON_LC_CHART_LINE "  Profile","The red, green and blue along a line you draw",[this, name](){ StartProfile(name); }},
        };
    }else if(kind == DataKind::Vector)
    {
        chips = {
            {ICON_LC_TABLE "  Table","The attributes of the features",[this, name](){ m_TableData = name; }},
            {ICON_LC_DROPLET "  Raster values","A value of a map for every feature, as an attribute",[this, name](){ OpenToolWith("RasterValuesToShapes",{{"shapes",name}}); }},
            {ICON_LC_CIRCLE_DASHED "  Buffer","The area around the features",[this, name](){ OpenToolWith("Buffer",{{"shapes",name}}); }},
            {ICON_LC_SQUARE_DASHED_MOUSE_POINTER "  Select","Select features of this layer on the map",[this](){ StartSelect(); }},
        };
    }else if(FHLargeOf(l.get()) != nullptr)
    {
        //a large vector file (read as needed)
        chips = {
            {ICON_LC_TABLE "  Table","The attributes of the features (read from the file as needed)",[this, name](){ m_TableData = name; }},
            {ICON_LC_SQUARE_DASHED_MOUSE_POINTER "  Select","Select features of this layer on the map",[this](){ StartSelect(); }},
        };
    }else
    {
        FFUIWindow::CogLayer cl;
        if(m_Window->GetCogLayer(name,cl))
        {
            std::string url = cl.url;
            chips = {
                {ICON_LC_DOWNLOAD "  Read the view","The cells of the area in view as a raster in the data: to save, export or process",[this, url](){ m_Window->Command("CogFetch(" + ScriptQuote(url) + ", MapView(), 2048)"); }},
                {ICON_LC_CHART_LINE "  Profile","The values along a line you draw",[this, name](){ StartProfile(name); }},
            };
        }
    }
    (void)(is_terrain);
    for(size_t i = 0; i < chips.size(); i++)
    {
        // as many as fit on a line, the rest on the next
        ImVec2 sz = ImGui::CalcTextSize(chips[i].label);
        float need = sz.x + 20.0f * s;
        if(i > 0)
        {
            float x = ImGui::GetItemRectMax().x + 4.0f * s - ImGui::GetWindowPos().x;
            if(x + need < ImGui::GetWindowContentRegionMax().x) ImGui::SameLine(0,4.0f * s);
        }
        if(FHChip(chips[i].label,chips[i].on,chips[i].tip)) chips[i].f();
    }
    //everything else for this data: the palette with the tools that take it
    if(!chips.empty())
    {
        float need = ImGui::CalcTextSize(ICON_LC_WRENCH "  More tools...").x + 20.0f * s;
        float x = ImGui::GetItemRectMax().x + 4.0f * s - ImGui::GetWindowPos().x;
        if(x + need < ImGui::GetWindowContentRegionMax().x) ImGui::SameLine(0,4.0f * s);
    }
    if(FHChip(ICON_LC_WRENCH "  More tools...",false,"All tools that take this data (the command palette, Ctrl+K)")) OpenPalette(name);
    (void)(c);
}

// --- the results of the hazard models -----------------------------------------------------------------------------------
//
// What each output of a hazard model is (its role), which layers show when the run is done, and the controls of the card
// of the results for each hazard:
//  - flood (and coastal): the flood depth on, the flow velocity as arrows on top (from the x and y velocity), the other
//    maps (velocity, discharge, arrival) in the layers to switch on; the river network, the boundary conditions and the
//    culverts above the maps, off, in clear styles
//  - wind: the wind speed at 6 m on (or the nearest layer), the speed, gust and pressure of every height in the layers;
//    the card chooses what and at which height, arrows or streamlines on the map, and the 3D views (slices, arrows,
//    streamlines, volume)
//  - landslide: the runout height on, the factor of safety and the deposits to switch on
//  - other hazards: the first result on, as other tools

// the height of a layer in a name: "Wind speed 6m (m/s)", "u_12m", "wind_speed_2m_50m" (the last), -1 without
static float FHResultHeight(const std::string & name)
{
    float h = -1.0f;
    for(size_t i = 0; i < name.size(); i++)
    {
        if(!std::isdigit((unsigned char)(name[i])) || (i > 0 && (std::isdigit((unsigned char)(name[i - 1])) || name[i - 1] == '.'))) continue;
        size_t j = i;
        while(j < name.size() && (std::isdigit((unsigned char)(name[j])) || name[j] == '.')) j++;
        bool metre = j < name.size() && name[j] == 'm' && (j + 1 >= name.size() || !std::isalpha((unsigned char)(name[j + 1])));
        bool sep = i == 0 || name[i - 1] == ' ' || name[i - 1] == '_';
        if(metre && sep) h = (float)(std::atof(name.substr(i,j - i).c_str()));
        i = j;
    }
    return h;
}

void FHShell::ClassifyResults(const std::string & tool_id, ToolContext * ctx, size_t key)
{
    if(m_ResultItemsFor == key && key != 0) return;
    m_ResultItemsFor = key;
    m_ResultItems.clear();
    // only the hazard models: the automatic tools, the models with all their options, the wind field
    const ToolInfo * ti = GetToolRegistry().Find(tool_id);
    std::string cat = ti? ti->category : std::string();
    bool model = cat.rfind("AutoHazard",0) == 0 || cat.rfind("Hazard models",0) == 0;
    m_ResultHazard = model? FHHazardOfTool(tool_id) : std::string();
    if(ctx == nullptr || m_ResultHazard.empty()) return;
    for(const auto & o : ctx->Outputs())
    {
        if(!o || (o->Kind() != DataKind::Raster && o->Kind() != DataKind::Vector)) continue;
        ResultItem it;
        it.name = o->Name();
        it.kind = o->Kind();
        std::string ln = FHLower(o->Name());
        bool input = o->GetMeta("input","") == "1";
        auto has = [&ln](const char * t){ return ln.find(t) != std::string::npos; };
        if(input)
        {
            it.role = (has("elevation") && !has("channel"))? "elevation" : "input";
        }else if(o->Kind() == DataKind::Vector)
        {
            it.role = (has("river") || has("channel") || has("network"))? "rivers" : (has("boundary")? "bcond" : (has("culvert")? "culverts" : "shapes"));
        }else if(m_ResultHazard == "flood" || m_ResultHazard == "coastal")
        {
            if(has("velocity x") || has("velocity_x") || has("vx")) it.role = "vx";
            else if(has("velocity y") || has("velocity_y") || has("vy")) it.role = "vy";
            else if(has("water height") || has("flood depth") || has("water depth") || has("maximum water") || has("hmax")) it.role = "depth";
            else if(has("velocity")) it.role = "velocity";
            else if(has("discharge")) it.role = "discharge";
            else if(has("arrival")) it.role = "arrival";
            else it.role = "other";
        }else if(m_ResultHazard == "wind")
        {
            it.height = FHResultHeight(o->Name());
            // FastWind: "Wind velocity vx 6m"; the wind field tool: u_6m, v_6m, w_6m
            if(has(" vx ") || has("_vx_") || ln.rfind("u_",0) == 0) it.role = "u";
            else if(has(" vy ") || has("_vy_") || ln.rfind("v_",0) == 0) it.role = "v";
            else if(has(" vz ") || has("_vz_") || ln.rfind("w_",0) == 0) it.role = "w";
            else if(has("gust")) it.role = "gust";
            else if(has("pressure")) it.role = "pressure";
            else if(has("speed") || has("vtot") || has("velocity")) it.role = "speed";
            else it.role = "other";
        }else if(m_ResultHazard == "tsunami")
        {
            // the coastal grid first; the maps of the ocean grid are there to look at, not the main ones
            if(has("ocean")) it.role = has("elevation")? "input" : "other";
            else if(has("wave height")) it.role = "wave";
            else if(has("inundation")) it.role = "depth";
            else if(has("speed") || has("velocity")) it.role = "velocity";
            else if(has("arrival")) it.role = "arrival";
            else if(has("initial")) it.role = "initial";
            else if(has("elevation")) it.role = "elevation";
            else it.role = "other";
        }else if(m_ResultHazard == "landslide")
        {
            if(has("safety") || has("fos")) it.role = "safety";
            else if(has("deposit")) it.role = "deposit";
            else if(has("height") || has("hmax") || has("runout")) it.role = "runout";
            else it.role = "other";
        }else
        {
            it.role = "other";
        }
        m_ResultItems.push_back(it);
    }
    //the height of the wind to show: 6 m, else the nearest
    if(m_ResultHazard == "wind")
    {
        float best = -1.0f;
        for(const ResultItem & it : m_ResultItems)
        {
            if(it.role != "speed" || it.height <= 0.0f) continue;
            if(best < 0.0f || std::fabs(it.height - 6.0f) < std::fabs(best - 6.0f)) best = it.height;
        }
        m_ResultWindHeight = best > 0.0f? best : 6.0f;
        m_ResultWindVar = "speed";
    }
}

// the colors of a result of a hazard by what it is: the classes of UTCI, WBGT, Lden, SPEI and the factor of safety, the
// Beaufort scale of the wind; other indices in a ramp of their kind (the flood maps keep the colors the map gives them)
void FHShell::ApplyHazardStyle(const std::string & name)
{
    std::shared_ptr<UILayer> l = m_Window->GetLayerByName(name);
    if(!l || l->GetStyleRP() == nullptr) return;
    std::string ln = FHLower(name);
    auto has = [&ln](const char * t){ return ln.find(t) != std::string::npos; };
    const std::string & hz = m_ResultHazard;
    std::string g;
    if(has("utci")) g = "UTCI";
    else if(has("wbgt")) g = "WBGT";
    else if(hz == "heat" && (has("temperature") || has("tair") || has("air temp"))) g = "Temperature";
    else if(has("lden") || has("lnight") || has("noise")) g = "Noise";
    else if(has("spei")) g = "SPEI";
    else if(hz == "drought") g = "Drought";
    else if(hz == "wildfire") g = (has("risk") || has("exposure"))? "Risk" : "Fire danger";
    else if(hz == "hail") g = (has("damage") || has("risk"))? "Risk" : "Hail";
    else if(hz == "erosion") g = "Erosion";
    else if(hz == "landslide") g = (has("safety") || has("fos"))? "Factor of safety" : "Debris";
    else if(hz == "wind") g = has("pressure")? "Pressure" : "Wind";
    else if(hz == "tsunami") g = has("arrival")? "Arrival" : (has("speed") || has("velocity"))? "Velocity" : has("initial")? "Difference" : has("elevation")? "" : "Tsunami";
    else if(has("risk") || has("damage") || has("exposure")) g = "Risk";
    const FHGradientPreset * p = g.empty()? nullptr : FHFindGradient(g);
    if(p == nullptr) return;
    double mn = 0.0, mx = 0.0;
    MapLayerStyle * st = l->GetStyleRP();
    st->m_ColorGradientb1 = FHGradientOf(*p,&mn,&mx);
    if(p->absolute)
    {
        st->m_Intervalb1.m_min = mn;
        st->m_Intervalb1.m_max = mx;
    }
}

// the result item of a role (and a height for the wind), or nullptr
template<class T> static const T * FHResultFind(const std::vector<T> & items, const std::string & role, float height = -2.0f)
{
    for(const auto & it : items)
    {
        if(it.role == role && (height < -1.5f || std::fabs(it.height - height) < 0.01f)) return &it;
    }
    return nullptr;
}

// the layers of a hazard run on the map as they make sense for it; false when the hazard has no presentation of its own
bool FHShell::PresentHazardResults(const std::string & tool_id, ToolContext * ctx, size_t key, int & shown)
{
    m_ResultItemsFor = 0;
    ClassifyResults(tool_id,ctx,key);
    const std::string hz = m_ResultHazard;
    if(hz.empty()) return false;
    //the main layer of the hazard: the flood depth, the wind speed at 6 m, the runout; other hazards their first map
    const ResultItem * main = nullptr;
    if(hz == "flood" || hz == "coastal") main = FHResultFind(m_ResultItems,"depth");
    else if(hz == "tsunami") { main = FHResultFind(m_ResultItems,"wave"); if(main == nullptr) main = FHResultFind(m_ResultItems,"depth"); }
    else if(hz == "wind")
    {
        main = FHResultFind(m_ResultItems,"speed",m_ResultWindHeight);
        // the wind field tool has no speed: its gust
        if(main == nullptr)
        {
            for(const ResultItem & it : m_ResultItems) if(it.role == "gust" && it.height > 0.0f && (main == nullptr || std::fabs(it.height - 6.0f) < std::fabs(main->height - 6.0f))) main = &it;
            if(main != nullptr) { m_ResultWindVar = "gust"; m_ResultWindHeight = main->height; }
        }
    }
    else if(hz == "landslide") { main = FHResultFind(m_ResultItems,"runout"); if(main == nullptr) main = FHResultFind(m_ResultItems,"safety"); }
    if(main == nullptr)
    {
        for(const ResultItem & it : m_ResultItems) if(it.kind == DataKind::Raster && it.role != "input" && it.role != "elevation") { main = &it; break; }
    }
    if(main == nullptr) return false;
    m_ResultArrowLayer.clear();
    m_ResultStreamLayer.clear();
    std::vector<std::shared_ptr<UILayer>> vectors;
    // the rasters first, then the shapes above them; the components of vectors stay in the data only (they show as
    //arrows), the inputs the model prepared are in the layers, off
    for(int pass = 0; pass < 2; pass++)
    {
        for(const ResultItem & it : m_ResultItems)
        {
            bool vec = it.kind == DataKind::Vector;
            if((pass == 0) == vec) continue;
            if(it.role == "vx" || it.role == "vy" || it.role == "u" || it.role == "v" || it.role == "w") continue;
            // the wind: the speed, gust and pressure of the heights of the layers, without the one of the base name
            if(hz == "wind" && it.height < 0.0f && it.role != "other") continue;
            std::shared_ptr<DataItem> d = GetDataCatalog().Find(it.name);
            if(!d) continue;
            bool is_main = &it == main;
            m_Window->ShowData(d,is_main);
            std::shared_ptr<UILayer> l = m_Window->GetLayerByName(it.name);
            if(!l) continue;
            l->SetActive(is_main);
            if(!vec && hz != "flood" && hz != "coastal") ApplyHazardStyle(it.name);
            shown++;
            if(vec)
            {
                // clear styles: the rivers blue, the boundary conditions and culverts as marked points
                MapLayerStyle * st = l->GetStyleRP();
                if(st != nullptr)
                {
                    if(it.role == "rivers") { st->m_LineStyle.m_Color1 = ColorF(0.12,0.42,0.86,1.0); st->m_LineStyle.m_Size = 2.5f; }
                    else if(it.role == "bcond") { st->m_FillStyle.m_Color1 = ColorF(0.95,0.45,0.10,1.0); st->m_PointSize = 9.0; }
                    else if(it.role == "culverts") { st->m_FillStyle.m_Color1 = ColorF(0.55,0.20,0.75,1.0); st->m_LineStyle.m_Color1 = ColorF(0.55,0.20,0.75,1.0); st->m_LineStyle.m_Size = 3.0f; st->m_PointSize = 7.0; }
                }
                vectors.push_back(l);
            }
        }
    }
    // the shapes above the maps
    for(auto & l : vectors) m_Window->MoveLayer(l,100000);
    //the terrain under it all: a soft grey hillshade of the elevation of the run, semi-transparent over the background,
    //in the adaptive view (its shading follows the relief in view, so a flat delta and a steep valley both read)
    [&]()
    {
        // the elevation the model prepared, else the elevation map the run was given
        std::string name;
        for(const ResultItem & it : m_ResultItems) if(it.role == "elevation" && it.kind == DataKind::Raster) { name = it.name; break; }
        if(name.empty() && ctx != nullptr)
        {
            for(const char * k : {"dem","elevation","d_dem"})
            {
                std::string v = ctx->args.GetText(k,"");
                if(!v.empty() && GetDataCatalog().Find(v) && GetDataCatalog().Find(v)->As<GeoMapf>()) { name = v; break; }
            }
        }
        if(name.empty()) return;
        std::shared_ptr<DataItem> d = GetDataCatalog().Find(name);
        if(!d) return;
        std::shared_ptr<UILayer> l = m_Window->GetLayerByName(name);
        if(!l) { m_Window->ShowData(d,false); l = m_Window->GetLayerByName(name); }
        if(!l || l->GetStyleRP() == nullptr || !l->IsHillshadeAble()) return;
        MapLayerStyle * st = l->GetStyleRP();
        // grey: the colors are the hazard's; light enough that the results stay the first thing seen
        // a light grey ramp: the shadows mid grey, the lit slopes white, so the terrain reads without darkening the map
    {
        ColorGradient gr;
        gr.m_Gradient_Stops = {0.0f,1.0f};
        gr.m_Gradient_Colors = {ColorF(0.42f,0.43f,0.45f,1.0f),ColorF(1.0f,1.0f,1.0f,1.0f)};
        st->m_ColorGradientb1 = gr;
    }
        st->m_HSMode = 3;
        st->m_HSAngleHor = 315.0;
        st->m_HSAngleVer = 45.0;
        st->m_transparency = 0.55f;
        l->SetHillshade(true);
        l->SetActive(true);
        m_Window->MoveLayer(l,-100000);
    }();
    //the flow velocity of a flood as arrows on top
    if((hz == "flood" || hz == "coastal") && FHResultFind(m_ResultItems,"vx") && FHResultFind(m_ResultItems,"vy"))
    {
        ResultFloodArrows(true);
        if(!m_ResultArrowLayer.empty()) shown++;
    }
    return true;
}

void FHShell::ResultFloodArrows(bool on)
{
    if(!m_ResultArrowLayer.empty())
    {
        if(std::shared_ptr<UILayer> l = m_Window->GetLayerByName(m_ResultArrowLayer)) m_Window->RemoveLayer(l);
        m_ResultArrowLayer.clear();
    }
    if(!on) return;
    const ResultItem * ix = FHResultFind(m_ResultItems,"vx"), * iy = FHResultFind(m_ResultItems,"vy");
    std::shared_ptr<DataItem> dx = ix? GetDataCatalog().Find(ix->name) : nullptr, dy = iy? GetDataCatalog().Find(iy->name) : nullptr;
    GeoMapf * mx = dx? dx->As<GeoMapf>() : nullptr, * my = dy? dy->As<GeoMapf>() : nullptr;
    if(mx == nullptr || my == nullptr) return;
    // arrows only where it is flooded: 10 cm or more of the depth of the run, as the flooded area of the card, so the
    // flow of the flood is seen, not the thin sheet flow on the slopes
    GeoMapf wx = *mx, wy = *my;
    const ResultItem * idp = FHResultFind(m_ResultItems,"depth");
    std::shared_ptr<DataItem> dd = idp? GetDataCatalog().Find(idp->name) : nullptr;
    const GeoMapf * md = dd? dd->As<GeoMapf>() : nullptr;
    // the depth of the cells under each velocity cell, by their coordinates: the model may write the velocity on a
    // coarser grid than the depth; the deepest of them counts, so an arrow stays where part of its cell is flooded
    if(md != nullptr)
    {
        double ddx = md->cellSizeX(), ddy = md->cellSizeY();
        for(int r = 0; r < wx.nrRows(); r++) for(int k = 0; k < wx.nrCols(); k++)
        {
            double x0 = wx.west() + k * wx.cellSizeX(), x1 = x0 + wx.cellSizeX();
            double y0 = wx.north() + r * wx.cellSizeY(), y1 = y0 + wx.cellSizeY();
            int c0 = (int)(std::floor((std::min(x0,x1) - md->west()) / std::fabs(ddx) + 1e-6));
            int c1 = (int)(std::ceil((std::max(x0,x1) - md->west()) / std::fabs(ddx) - 1e-6)) - 1;
            double top = md->north();
            int r0 = (int)(std::floor((ddy < 0? top - std::max(y0,y1) : std::min(y0,y1) - top) / std::fabs(ddy) + 1e-6));
            int r1 = (int)(std::ceil((ddy < 0? top - std::min(y0,y1) : std::max(y0,y1) - top) / std::fabs(ddy) - 1e-6)) - 1;
            float hmax = -1.0f;
            for(int rr = std::max(0,r0); rr <= std::min(md->nrRows() - 1,r1); rr++)
                for(int cc = std::max(0,c0); cc <= std::min(md->nrCols() - 1,c1); cc++)
                {
                    float h = md->data[rr][cc];
                    if(!pcr::isMV(h) && std::isfinite(h)) hmax = std::max(hmax,h);
                }
            if(hmax < 0.1f) { pcr::setMV(wx.data[r][k]); pcr::setMV(wy.data[r][k]); }
        }
    }
    mx = &wx; my = &wy;
    std::string name = "Flow velocity (arrows)";
    for(int k = 2; m_Window->GetLayerByName(name) && k < 100; k++) name = "Flow velocity (arrows) " + std::to_string(k);
    m_Window->AddVectorFieldLayer(mx,my,name);
    m_ResultArrowLayer = name;
}

// the wind layer of a variable (speed, gust, pressure) at a height on, the other wind layers off
void FHShell::ResultWindShow(const std::string & var, float height)
{
    m_ResultWindVar = var;
    m_ResultWindHeight = height;
    for(const ResultItem & it : m_ResultItems)
    {
        if(it.role != "speed" && it.role != "gust" && it.role != "pressure") continue;
        std::shared_ptr<UILayer> l = m_Window->GetLayerByName(it.name);
        bool want = it.role == var && std::fabs(it.height - height) < 0.01f;
        if(!l && want)
        {
            if(std::shared_ptr<DataItem> d = GetDataCatalog().Find(it.name)) { m_Window->ShowData(d,false); l = m_Window->GetLayerByName(it.name); ApplyHazardStyle(it.name); }
        }
        if(l) l->SetActive(want);
    }
    // the arrows and streamlines follow the height
    if(!m_ResultArrowLayer.empty()) ResultWindArrows(true);
    if(!m_ResultStreamLayer.empty()) ResultWindStreamlines(true);
}

void FHShell::ResultWindArrows(bool on)
{
    if(!m_ResultArrowLayer.empty())
    {
        if(std::shared_ptr<UILayer> l = m_Window->GetLayerByName(m_ResultArrowLayer)) m_Window->RemoveLayer(l);
        m_ResultArrowLayer.clear();
    }
    if(!on) return;
    const ResultItem * iu = FHResultFind(m_ResultItems,"u",m_ResultWindHeight), * iv = FHResultFind(m_ResultItems,"v",m_ResultWindHeight);
    std::shared_ptr<DataItem> du = iu? GetDataCatalog().Find(iu->name) : nullptr, dv = iv? GetDataCatalog().Find(iv->name) : nullptr;
    GeoMapf * mu = du? du->As<GeoMapf>() : nullptr, * mv = dv? dv->As<GeoMapf>() : nullptr;
    if(mu == nullptr || mv == nullptr)
    {
        Message("No wind directions","The run has no velocity components (vxyzout) of this height",2);
        return;
    }
    char nm[64];
    std::snprintf(nm,sizeof(nm),"Wind %gm (arrows)",m_ResultWindHeight);
    m_Window->AddVectorFieldLayer(mu,mv,nm);
    m_ResultArrowLayer = nm;
}

void FHShell::ResultWindStreamlines(bool on)
{
    if(!m_ResultStreamLayer.empty())
    {
        if(std::shared_ptr<UILayer> l = m_Window->GetLayerByName(m_ResultStreamLayer)) m_Window->RemoveLayer(l);
        m_ResultStreamLayer.clear();
    }
    if(!on) return;
    const ResultItem * iu = FHResultFind(m_ResultItems,"u",m_ResultWindHeight), * iv = FHResultFind(m_ResultItems,"v",m_ResultWindHeight);
    std::shared_ptr<DataItem> du = iu? GetDataCatalog().Find(iu->name) : nullptr, dv = iv? GetDataCatalog().Find(iv->name) : nullptr;
    GeoMapf * mu = du? du->As<GeoMapf>() : nullptr, * mv = dv? dv->As<GeoMapf>() : nullptr;
    if(mu == nullptr || mv == nullptr)
    {
        Message("No wind directions","The run has no velocity components (vxyzout) of this height",2);
        return;
    }
    // the Streamlines tool, so the lines are data as any other: to style, save or export
    char args[1024];
    std::snprintf(args,sizeof(args),"vx=%s; vy=%s; spacing=%d",iu->name.c_str(),iv->name.c_str(),std::max(4,std::max(mu->nrRows(),mu->nrCols()) / 60));
    FHStreamOptions o;
    o.spacing = std::max(4,std::max(mu->nrRows(),mu->nrCols()) / 60);
    o.min_speed = 0.01;
    std::vector<FHStreamline> lines = FHStreamlines2D(mu,mv,o);
    ShapeLayer * sl = nullptr;
    ShapeFile * sf = fhgis::NewLayer(mu->projectionstring(),{"speed_mean","speed_max"},sl);
    for(const FHStreamline & ln : lines)
    {
        fhgis::Path p;
        double sum = 0.0, mx = 0.0;
        for(size_t i = 0; i < ln.x.size(); i++) { p.push_back({ln.x[i],ln.y[i]}); sum += ln.speed[i]; mx = std::max(mx,(double)(ln.speed[i])); }
        int f = fhgis::AddLine(sl,p);
        if(f < 0) continue;
        sl->SetFeatureAttribute(f,"speed_mean",sum / std::max<size_t>(1,ln.x.size()));
        sl->SetFeatureAttribute(f,"speed_max",mx);
    }
    char nm[64];
    std::snprintf(nm,sizeof(nm),"Wind %gm (streamlines)",m_ResultWindHeight);
    std::shared_ptr<DataItem> d = GetDataCatalog().Add(sf,nm,"Results","Streamlines of the wind at " + std::to_string((int)(m_ResultWindHeight)) + " m (" + args + ")");
    if(!d) return;
    m_Window->ShowData(d,false);
    if(std::shared_ptr<UILayer> l = m_Window->GetLayerByName(d->Name()))
    {
        MapLayerStyle * st = l->GetStyleRP();
        if(st != nullptr) { st->m_LineStyle.m_Color1 = ColorF(0.10,0.10,0.12,0.85); st->m_LineStyle.m_Size = 1.4f; }
        m_Window->MoveLayer(l,100000);
    }
    m_ResultStreamLayer = d->Name();
}

// the wind of the run in the 3D view: the speed of every height, with the vectors when the run has them
void FHShell::ResultWind3D(const std::string & title, const std::string & mode)
{
    std::map<float,const ResultItem *> sp, uu, vv, ww;
    const ResultItem * elev = nullptr;
    for(const ResultItem & it : m_ResultItems)
    {
        if(it.role == "elevation") elev = &it;
        if(it.height <= 0.0f) continue;
        if(it.role == "speed") sp[it.height] = &it;
        else if(it.role == "u") uu[it.height] = &it;
        else if(it.role == "v") vv[it.height] = &it;
        else if(it.role == "w") ww[it.height] = &it;
    }
    std::vector<std::shared_ptr<DataItem>> keep;
    auto map_of = [&](const ResultItem * it) -> const GeoMapf *
    {
        std::shared_ptr<DataItem> d = it? GetDataCatalog().Find(it->name) : nullptr;
        if(d) keep.push_back(d);
        return d? d->As<GeoMapf>() : nullptr;
    };
    std::vector<const GeoMapf *> ms, um, vm, wm;
    std::vector<double> hs;
    bool vectors = true, has_w = true;
    for(const auto & kv : sp)
    {
        const GeoMapf * m = map_of(kv.second);
        if(m == nullptr) continue;
        hs.push_back(kv.first);
        ms.push_back(m);
        const GeoMapf * a = map_of(uu.count(kv.first)? uu[kv.first] : nullptr), * b = map_of(vv.count(kv.first)? vv[kv.first] : nullptr), * c = map_of(ww.count(kv.first)? ww[kv.first] : nullptr);
        if(a == nullptr || b == nullptr) vectors = false;
        if(c == nullptr) has_w = false;
        um.push_back(a); vm.push_back(b); wm.push_back(c);
    }
    if(ms.size() < 2)
    {
        Message("3D view","The run has the wind of fewer than two heights",2);
        return;
    }
    auto f = std::make_shared<FHField3D>();
    f->name = title.empty()? std::string("Wind") : title;
    std::string err;
    const GeoMapf * g = map_of(elev);
    bool ok = vectors? FHField3DFromVectorMaps(um,vm,has_w? wm : std::vector<const GeoMapf *>(),ms,hs,g,true,*f,err) : FHField3DFromMaps(ms,hs,g,true,*f,err);
    if(!ok)
    {
        Message("3D view",err,2);
        return;
    }
    ShowField3D(f);
    if(!vectors && (mode == "arrows" || mode == "streamlines"))
    {
        Message("3D view","The run has no velocity components (vxyzout): only the speed is shown",1);
        Field3DSettings("mode=slice; colors=Turbo");
        return;
    }
    Field3DSettings("mode=" + mode + "; colors=Turbo");
}

// the controls of the card for the results of a hazard
void FHShell::DrawResultHazard(const std::string & tool_id, ToolContext * ctx, size_t key, const std::string & title)
{
    const FHUI::Palette & c = FHUI::Colors();
    float s = FHUI::Scale();
    ClassifyResults(tool_id,ctx,key);
    const std::string hz = m_ResultHazard;
    if(hz.empty()) return;
    //the layers of the run: a click switches one on or off
    auto toggle_row = [&](const std::string & name, const std::string & label, const char * icon)
    {
        std::shared_ptr<UILayer> l = m_Window->GetLayerByName(name);
        bool on = l && l->IsActive();
        ImGui::PushID(name.c_str());
        if(FHChip((std::string(icon) + "  " + label).c_str(),on,on? "On the map: click to hide" : "Click to show on the map"))
        {
            if(!l)
            {
                if(std::shared_ptr<DataItem> d = GetDataCatalog().Find(name)) { m_Window->ShowData(d,false); l = m_Window->GetLayerByName(name); if(hz != "flood" && hz != "coastal") ApplyHazardStyle(name); }
            }
            if(l) l->SetActive(!on);
        }
        ImGui::PopID();
    };
    auto chips_wrap = [&](float need)
    {
        float x = ImGui::GetItemRectMax().x + 4.0f * s - ImGui::GetWindowPos().x;
        if(x + need < 360.0f * s) ImGui::SameLine(0,4.0f * s);
    };
    auto short_label = [](const ResultItem & it)
    {
        std::string t = it.name.substr(0,it.name.find(" ("));
        return t.size() > 28? t.substr(0,26) + "..." : t;
    };
    if(hz == "wind")
    {
        //what and at which height
        ImGui::TextColored(c.text_secondary,"%s","Show");
        ImGui::SameLine();
        const char * vars[] = {"speed","gust","pressure"};
        const char * labels[] = {"Speed","Gust","Pressure"};
        for(int i = 0; i < 3; i++)
        {
            bool any = false;
            for(const ResultItem & it : m_ResultItems) any = any || (it.role == vars[i] && it.height > 0.0f);
            if(!any) continue;
            ImGui::SameLine(0,4.0f * s);
            if(FHChip(labels[i],m_ResultWindVar == vars[i],"")) ResultWindShow(vars[i],m_ResultWindHeight);
        }
        std::set<float> heights;
        for(const ResultItem & it : m_ResultItems) if(it.role == m_ResultWindVar && it.height > 0.0f) heights.insert(it.height);
        ImGui::TextColored(c.text_secondary,"%s","Height");
        for(float h : heights)
        {
            char b[32];
            std::snprintf(b,sizeof(b),"%gm",h);
            ImGui::SameLine(0,4.0f * s);
            ImGui::PushID((int)(h * 10.0f));
            if(FHChip(b,std::fabs(m_ResultWindHeight - h) < 0.01f,"The wind at this height above the ground")) ResultWindShow(m_ResultWindVar,h);
            ImGui::PopID();
            if(ImGui::GetCursorPosX() > 330.0f * s) ImGui::NewLine();
        }
        //on the map: arrows and streamlines of the height
        bool has_vec = FHResultFind(m_ResultItems,"u",m_ResultWindHeight) && FHResultFind(m_ResultItems,"v",m_ResultWindHeight);
        ImGui::BeginDisabled(!has_vec);
        ImGui::TextColored(c.text_secondary,"%s","On the map");
        ImGui::SameLine();
        bool arrows = !m_ResultArrowLayer.empty() && m_Window->GetLayerByName(m_ResultArrowLayer);
        if(FHChip(ICON_LC_MOVE_UP_RIGHT "  Arrows",arrows,"The direction and speed of the wind at this height as arrows")) ResultWindArrows(!arrows);
        ImGui::SameLine(0,4.0f * s);
        bool streams = !m_ResultStreamLayer.empty() && m_Window->GetLayerByName(m_ResultStreamLayer);
        if(FHChip(ICON_LC_WIND "  Streamlines",streams,"Lines that follow the wind at this height (the Streamlines tool)")) ResultWindStreamlines(!streams);
        ImGui::EndDisabled();
        if(!has_vec && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) FHUI::ShowTooltip("The run did not write the velocity components (vxyzout)");
        //in 3D
        ImGui::TextColored(c.text_secondary,"%s","In 3D");
        ImGui::SameLine();
        if(FHChip(ICON_LC_LAYERS_2 "  Slices",false,"Horizontal slice and vertical transect of the wind speed")) ResultWind3D(title,"slice");
        ImGui::SameLine(0,4.0f * s);
        if(FHChip(ICON_LC_BOX "  Volume",false,"Volume rendering of the wind speed")) ResultWind3D(title,"volume");
        ImGui::BeginDisabled(!has_vec);
        if(FHChip(ICON_LC_MOVE_UP_RIGHT "  3D arrows",false,"Arrows of the wind in three dimensions, at a level you choose")) ResultWind3D(title,"arrows");
        ImGui::SameLine(0,4.0f * s);
        if(FHChip(ICON_LC_WIND "  3D streamlines",false,"Streamlines of the wind in three dimensions")) ResultWind3D(title,"streamlines");
        ImGui::EndDisabled();
        ImGui::Spacing();
        return;
    }
    //the other hazards: the layers to switch on and off
    ImGui::PushFont(FHUI::Font(FHUI::FontSmall));
    ImGui::TextColored(c.text_secondary,"%s","On the map");
    ImGui::PopFont();
    bool first = true;
    for(const ResultItem & it : m_ResultItems)
    {
        if(it.role == "vx" || it.role == "vy" || it.role == "input" || it.role == "elevation") continue;
        const char * icon = it.kind == DataKind::Vector? (it.role == "rivers"? ICON_LC_WAVES : ICON_LC_MAP_PIN) : ICON_LC_GRID_3X3;
        std::string label = short_label(it);
        float need = ImGui::CalcTextSize(label.c_str()).x + 60.0f * s;
        if(!first) chips_wrap(need);
        first = false;
        toggle_row(it.name,label,icon);
    }
    if((hz == "flood" || hz == "coastal") && FHResultFind(m_ResultItems,"vx") && FHResultFind(m_ResultItems,"vy"))
    {
        bool arrows = !m_ResultArrowLayer.empty() && m_Window->GetLayerByName(m_ResultArrowLayer);
        std::shared_ptr<UILayer> al = arrows? m_Window->GetLayerByName(m_ResultArrowLayer) : nullptr;
        bool on = al && al->IsActive();
        chips_wrap(170.0f * s);
        if(FHChip(ICON_LC_MOVE_UP_RIGHT "  Flow arrows",on,"The direction and speed of the peak flow, as arrows where there is water"))
        {
            if(!al) ResultFloodArrows(true);
            else al->SetActive(!on);
        }
    }
    // the terrain under the results: the hillshade of the run
    {
        std::string ename;
        for(const ResultItem & it : m_ResultItems) if(it.role == "elevation" && it.kind == DataKind::Raster) { ename = it.name; break; }
        std::shared_ptr<UILayer> el = ename.empty()? nullptr : m_Window->GetLayerByName(ename);
        if(el)
        {
            bool on = el->IsActive();
            chips_wrap(110.0f * s);
            ImGui::PushID("terrain");
            if(FHChip(ICON_LC_MOUNTAIN "  Terrain",on,"The relief of the area, shaded under the results")) el->SetActive(!on);
            ImGui::PopID();
        }
    }
    ImGui::Spacing();
}

// --- the card of the results of the last run ----------------------------------------------------------------------------

// the key figures of the results of a hazard run, once per run: what a reader wants first (how much is flooded, how
// deep, how fast), as tiles; for a flood also the flooded area by depth class
namespace
{
struct FHFigure { std::string value, label, tip; };
struct FHDepthClass { std::string label; double area = 0.0; ImVec4 color; };
struct FHFigures
{
    size_t key = (size_t)(-1);
    std::vector<FHFigure> tiles;
    std::vector<FHDepthClass> classes;
    double class_total = 0.0;
    std::string folder;
    std::vector<std::pair<std::string,std::string>> files;   // name, path
};
FHFigures & FHResultFigures() { static FHFigures f; return f; }

std::string FHAreaText(double m2)
{
    char b[48];
    if(m2 < 1.0e4) std::snprintf(b,sizeof(b),"%.0f m\xc2\xb2",m2);
    else if(m2 < 1.0e6) std::snprintf(b,sizeof(b),"%.3g ha",m2 / 1.0e4);
    else std::snprintf(b,sizeof(b),"%.3g km\xc2\xb2",m2 / 1.0e6);
    return b;
}
std::string FHNumText(double v, const char * unit)
{
    char b[48];
    std::snprintf(b,sizeof(b),std::fabs(v) >= 100.0? "%.0f %s" : "%.2g %s",v,unit);
    return b;
}
// the cells of a map: the largest value, the area above a value (m2), the area of a cell
struct FHMapStats { double max = 0.0, mean = 0.0; size_t n = 0; double cell = 0.0; };
FHMapStats FHStatsOf(GeoMapf * m)
{
    FHMapStats st;
    if(m == nullptr) return st;
    st.cell = std::fabs(m->CellSizeXApproximateMeters() * m->CellSizeYApproximateMeters());
    double sum = 0.0;
    bool first = true;
    for(int r = 0; r < m->nrRows(); r++) for(int k = 0; k < m->nrCols(); k++)
    {
        float v = m->data[r][k];
        if(pcr::isMV(v) || !std::isfinite(v)) continue;
        if(first || v > st.max) st.max = v;
        first = false;
        sum += v; st.n++;
    }
    st.mean = st.n > 0? sum / (double)(st.n) : 0.0;
    return st;
}
double FHAreaAbove(GeoMapf * m, double t, double cell)
{
    if(m == nullptr) return 0.0;
    size_t n = 0;
    for(int r = 0; r < m->nrRows(); r++) for(int k = 0; k < m->nrCols(); k++)
    {
        float v = m->data[r][k];
        if(!pcr::isMV(v) && std::isfinite(v) && v >= t) n++;
    }
    return (double)(n) * cell;
}
}

void FHShell::DrawResultCard()
{
    m_ResultDockHeight = 0.0f;
    if(!m_ResultCard) return;
    //the results of a run of a tool, or of the live simulation when it is done
    std::shared_ptr<ToolRun> run;
    ToolContext * ctx = nullptr;
    std::string tool_id, title;
    double elapsed = 0.0;
    size_t key = 0;
    bool sim = m_ResultSimCard;
    if(sim)
    {
        if(!m_Sim || !m_SimCtx) { m_ResultCard = false; return; }
        ctx = m_SimCtx.get();
        tool_id = m_Sim->TypeId();
        const ToolInfo * ti = GetToolRegistry().Find(tool_id);
        title = ti && !ti->name.empty()? ti->name : tool_id;
        elapsed = m_SimSnap.time;
        key = FH_RESULT_SIM_KEY;
    }else
    {
        if(m_ResultRun == 0) return;
        for(const auto & rr : GetToolRunManager().Runs()) if(rr->id == m_ResultRun) run = rr;
        if(!run || !run->ctx) { m_ResultCard = false; return; }
        ctx = run->ctx.get();
        tool_id = run->tool_id;
        title = run->tool_name.empty()? run->tool_id : run->tool_name;
        elapsed = run->Elapsed();
        key = run->id;
    }
    const FHUI::Palette & c = FHUI::Colors();
    float s = FHUI::Scale();
    //the numbers of the outputs, once per run: the range and the mean of maps, the count of features
    if(m_ResultLinesFor != key)
    {
        m_ResultLinesFor = key;
        m_ResultLines.clear();
        m_ResultFade = 1.0f;
        m_ResultCardMore = false;
        for(const auto & o : ctx->Outputs())
        {
            if(o->GetMeta("input","") == "1") continue;
            ResultLine line;
            line.name = o->Name();
            line.kind = FHKindIcon(o->Kind());
            if(GeoMapf * m = o->As<GeoMapf>())
            {
                double mn = 1e300, mx = -1e300, sum = 0.0;
                size_t n = 0;
                for(int r = 0; r < m->nrRows(); r++) for(int k = 0; k < m->nrCols(); k++)
                {
                    float v = m->data[r][k];
                    if(pcr::isMV(v) || !std::isfinite(v)) continue;
                    mn = std::min(mn,(double)(v)); mx = std::max(mx,(double)(v)); sum += v; n++;
                }
                char b[160];
                if(n > 0) std::snprintf(b,sizeof(b),"%.3g to %.3g, mean %.3g",mn,mx,sum / (double)(n));
                else std::snprintf(b,sizeof(b),"no values");
                line.text = b;
            }else if(ShapeFile * sf = o->As<ShapeFile>())
            {
                int nf = 0;
                for(int i = 0; i < sf->GetLayerCount(); i++) nf += sf->GetLayer(i)->GetFeatureCount();
                line.text = std::to_string(nf) + (nf == 1? " feature" : " features");
            }else
            {
                line.text = o->TypeName();
            }
            m_ResultLines.push_back(line);
            if(m_ResultLines.size() >= 5) break;
        }
    }
    //the key figures and the files of a hazard run (once per run)
    ClassifyResults(tool_id,ctx,key);
    FHFigures & fig = FHResultFigures();
    if(fig.key != key)
    {
        fig = FHFigures();
        fig.key = key;
        auto map_of = [&](const char * role) -> GeoMapf *
        {
            const ResultItem * it = nullptr;
            for(const ResultItem & r : m_ResultItems) if(r.role == role && r.kind == DataKind::Raster) { it = &r; break; }
            std::shared_ptr<DataItem> d = it? GetDataCatalog().Find(it->name) : nullptr;
            return d? d->As<GeoMapf>() : nullptr;
        };
        const std::string & hz = m_ResultHazard;
        if(hz == "flood" || hz == "coastal")
        {
            if(GeoMapf * dm = map_of("depth"))
            {
                FHMapStats st = FHStatsOf(dm);
                fig.tiles.push_back({FHAreaText(FHAreaAbove(dm,0.1,st.cell)),"flooded","The area with 10 cm of water or more"});
                fig.tiles.push_back({FHNumText(st.max,"m"),"deepest","The largest water height of the run"});
                // the flooded area by depth: the classes of the flood maps
                const double edges[] = {0.1,0.3,1.0,2.0,1e30};
                const char * labels[] = {"0.1\xe2\x80\x93" "0.3 m","0.3\xe2\x80\x93" "1 m","1\xe2\x80\x93" "2 m","> 2 m"};
                const ImVec4 cols[] = {ImVec4(0.67f,0.85f,0.98f,1.0f),ImVec4(0.30f,0.62f,0.93f,1.0f),ImVec4(0.10f,0.36f,0.80f,1.0f),ImVec4(0.05f,0.16f,0.52f,1.0f)};
                for(int i = 0; i < 4; i++)
                {
                    double a = FHAreaAbove(dm,edges[i],st.cell) - (i < 3? FHAreaAbove(dm,edges[i + 1],st.cell) : 0.0);
                    fig.classes.push_back({labels[i],a,cols[i]});
                    fig.class_total += a;
                }
            }
            if(GeoMapf * vm = map_of("velocity")) fig.tiles.push_back({FHNumText(FHStatsOf(vm).max,"m/s"),"fastest","The largest flow velocity of the run"});
            if(GeoMapf * qm = map_of("discharge")) fig.tiles.push_back({FHNumText(FHStatsOf(qm).max,"m\xc2\xb3/s"),"peak flow","The largest discharge of the run (the main river)"});
        }else if(hz == "tsunami")
        {
            if(GeoMapf * wm = map_of("wave"))
            {
                FHMapStats st = FHStatsOf(wm);
                fig.tiles.push_back({FHNumText(st.max,"m"),"highest wave","The largest height of the sea surface above the still level"});
            }
            if(GeoMapf * dm = map_of("depth"))
            {
                FHMapStats st = FHStatsOf(dm);
                fig.tiles.push_back({FHAreaText(FHAreaAbove(dm,0.1,st.cell)),"inundated","The land under 10 cm of water or more"});
                fig.tiles.push_back({FHNumText(st.max,"m"),"deepest on land","The largest depth of water on the land"});
                const double edges[] = {0.1,0.5,2.0,5.0,1e30};
                const char * labels[] = {"0.1\xe2\x80\x93" "0.5 m","0.5\xe2\x80\x93" "2 m","2\xe2\x80\x93" "5 m","> 5 m"};
                const ImVec4 cols[] = {ImVec4(0.73f,0.90f,0.99f,1.0f),ImVec4(0.22f,0.74f,0.97f,1.0f),ImVec4(0.96f,0.62f,0.04f,1.0f),ImVec4(0.86f,0.15f,0.15f,1.0f)};
                for(int i = 0; i < 4; i++)
                {
                    double a = FHAreaAbove(dm,edges[i],st.cell) - (i < 3? FHAreaAbove(dm,edges[i + 1],st.cell) : 0.0);
                    fig.classes.push_back({labels[i],a,cols[i]});
                    fig.class_total += a;
                }
            }
            if(GeoMapf * am = map_of("arrival"))
            {
                // the first arrival on the land: the arrival where the inundation is, else anywhere
                GeoMapf * dm = map_of("depth");
                double first = 1e30;
                for(int r = 0; r < am->nrRows(); r++) for(int k = 0; k < am->nrCols(); k++)
                {
                    float v = am->data[r][k];
                    if(pcr::isMV(v) || !std::isfinite(v)) continue;
                    bool land = dm != nullptr && r < dm->nrRows() && k < dm->nrCols() && !pcr::isMV(dm->data[r][k]) && std::isfinite(dm->data[r][k]);
                    if(dm == nullptr || land) first = std::min(first,(double)(v));
                }
                if(first < 1e29) fig.tiles.push_back({FHNumText(first,"min"),"first arrival","The time from the event to the first water on the land"});
            }
        }else if(hz == "landslide")
        {
            if(GeoMapf * fm = map_of("safety"))
            {
                FHMapStats st = FHStatsOf(fm);
                // unstable: a factor of safety below 1
                size_t n = 0;
                for(int r = 0; r < fm->nrRows(); r++) for(int k = 0; k < fm->nrCols(); k++) { float v = fm->data[r][k]; if(!pcr::isMV(v) && std::isfinite(v) && v < 1.0f) n++; }
                fig.tiles.push_back({FHAreaText((double)(n) * st.cell),"unstable","The area with a factor of safety below 1"});
            }
            if(GeoMapf * rm = map_of("runout"))
            {
                FHMapStats st = FHStatsOf(rm);
                fig.tiles.push_back({FHAreaText(FHAreaAbove(rm,0.1,st.cell)),"runout","The area the slides reach, 10 cm deep or more"});
                fig.tiles.push_back({FHNumText(st.max,"m"),"deepest","The deepest deposit of the runout"});
            }
        }else if(hz == "wind")
        {
            const ResultItem * sp = nullptr;
            for(const ResultItem & r : m_ResultItems) if((r.role == "speed" || r.role == "gust") && std::fabs(r.height - m_ResultWindHeight) < 0.01f) { sp = &r; break; }
            std::shared_ptr<DataItem> d = sp? GetDataCatalog().Find(sp->name) : nullptr;
            if(GeoMapf * wm = d? d->As<GeoMapf>() : nullptr)
            {
                FHMapStats st = FHStatsOf(wm);
                char h[32];
                std::snprintf(h,sizeof(h),"at %gm",m_ResultWindHeight);
                fig.tiles.push_back({FHNumText(st.max,"m/s"),std::string("strongest ") + h,"The strongest wind at this height above the ground"});
                fig.tiles.push_back({FHNumText(st.mean,"m/s"),"mean","The mean wind at this height"});
                fig.tiles.push_back({FHAreaText(FHAreaAbove(wm,25.0,st.cell)),"above 25 m/s","The area with a wind of 25 m/s (storm, damage to trees and roofs) or more"});
            }
        }else if(!hz.empty())
        {
            for(const ResultItem & r : m_ResultItems)
            {
                if(r.kind != DataKind::Raster || r.role == "input" || r.role == "elevation") continue;
                std::shared_ptr<DataItem> d = GetDataCatalog().Find(r.name);
                GeoMapf * m = d? d->As<GeoMapf>() : nullptr;
                if(m == nullptr) continue;
                FHMapStats st = FHStatsOf(m);
                std::string unit, nm = r.name;
                size_t up = nm.find(" (");
                if(up != std::string::npos && nm.back() == ')') { unit = nm.substr(up + 2,nm.size() - up - 3); nm = nm.substr(0,up); }
                fig.tiles.push_back({FHNumText(st.max,unit.c_str()),"highest","The largest value of " + r.name});
                fig.tiles.push_back({FHNumText(st.mean,unit.c_str()),"mean","The mean of " + r.name});
                break;
            }
        }
        // the files of the run and their folder
        for(const auto & o : ctx->Outputs())
        {
            std::string f = o->GetMeta("file",""), dir = o->GetMeta("run_dir","");
            if(fig.folder.empty() && !dir.empty()) fig.folder = dir;
            if(!f.empty()) fig.files.push_back({o->Name(),f});
        }
    }
    //at the bottom left of the map; on a phone (where the panels are pages), docked to the bottom of the map and compact:
    //as wide as the map, its header, key figures and the depths; the rest a tap away, at most 40% of the map high (it
    //scrolls). What else is at the bottom of the map goes above it (MapBottom)
    const bool docked = m_FullPage;
    if(docked)
    {
        float mw = m_MapMax.x - m_MapMin.x, mh = m_MapMax.y - m_MapMin.y;
        ImGui::SetNextWindowPos(ImVec2(m_MapMin.x,m_MapMax.y),ImGuiCond_Always,ImVec2(0.0f,1.0f));
        ImGui::SetNextWindowSizeConstraints(ImVec2(mw,0),ImVec2(mw,std::max(110.0f * s,(m_ResultCardMore? 0.4f : 0.3f) * mh)));
    }else
    {
        float x = m_MapMin.x + LayersOnSide() + 12.0f * s;
        ImGui::SetNextWindowPos(ImVec2(x,m_MapMax.y - 12.0f * s),ImGuiCond_Always,ImVec2(0.0f,1.0f));
        ImGui::SetNextWindowSizeConstraints(ImVec2(300.0f * s,0),ImVec2(380.0f * s,FLT_MAX));
    }
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding,docked? 0.0f : 10.0f * s);
    if(docked) ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(12.0f * s,8.0f * s));
    ImGui::Begin("##resultcard",nullptr,(docked? ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse : ImGuiWindowFlags_NoDecoration) |
                 ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoFocusOnAppearing);
    ImGui::PopStyleVar(docked? 2 : 1);
    if(docked) m_ResultDockHeight = ImGui::GetWindowHeight();
    //the header: the hazard (its picture and name), what ran and how long it took
    {
        std::string hz_name = m_ResultHazard.empty()? title : FHHazardLabel(m_ResultHazard);
        if(!hz_name.empty()) hz_name[0] = (char)(std::toupper((unsigned char)(hz_name[0])));
        ImTextureID img = m_ResultHazard.empty()? (ImTextureID)(0) : FHUI::HazardImage(m_ResultHazard == "landslide"? "slide" : m_ResultHazard);
        float ih = ImGui::GetTextLineHeight() * (docked? 1.8f : 2.2f);
        if(img)
        {
            FHUI::ImageItem(img,ImVec2(ih,ih));
            ImGui::SameLine(0,10.0f * s);
        }
        else { ImGui::TextColored(c.success,"%s",ICON_LC_CIRCLE_CHECK); ImGui::SameLine(); }
        ImGui::BeginGroup();
        ImGui::PushFont(FHUI::Font(docked? FHUI::FontBold : FHUI::FontTitle));
        ImGui::TextUnformatted(hz_name.c_str());
        ImGui::PopFont();
        std::string sub = (m_ResultHazard.empty()? std::string() : title + "  \xc2\xb7  ") + (sim? "simulated " + FHTimeText(elapsed) : "done in " + FHTimeText(elapsed));
        ImGui::PushFont(FHUI::Font(FHUI::FontSmall));
        ImGui::TextColored(c.text_secondary,"%s",sub.c_str());
        ImGui::PopFont();
        ImGui::EndGroup();
        float bw = ImGui::GetFrameHeight();
        ImGui::SameLine(ImGui::GetWindowWidth() - (docked? 2.0f * bw + 14.0f * s : bw + 10.0f * s));
        if(docked)
        {
            if(FHUI::IconButton(m_ResultCardMore? ICON_LC_CHEVRON_DOWN : ICON_LC_CHEVRON_UP,m_ResultCardMore? "Less" : "More: the layers, controls and files of the results",false)) m_ResultCardMore = !m_ResultCardMore;
            ImGui::SameLine(0,4.0f * s);
        }
        if(FHUI::IconButton(ICON_LC_X,"Close",false)) m_ResultCard = false;
    }
    //the key figures, as tiles
    if(!fig.tiles.empty())
    {
        ImGui::Spacing();
        float avail = docked? ImGui::GetContentRegionAvail().x : std::max(ImGui::GetContentRegionAvail().x,300.0f * s);
        int n = (int)(std::min<size_t>(fig.tiles.size(),docked && avail < 400.0f * s? 3 : 4));
        float gap = 6.0f * s, tw = (avail - gap * (float)(n - 1)) / (float)(n), th = ImGui::GetTextLineHeight() * (docked? 2.4f : 2.9f);
        ImDrawList * dl = ImGui::GetWindowDrawList();
        for(int i = 0; i < n; i++)
        {
            if(i > 0) ImGui::SameLine(0,gap);
            ImVec2 p0 = ImGui::GetCursorScreenPos();
            dl->AddRectFilled(p0,ImVec2(p0.x + tw,p0.y + th),ImGui::GetColorU32(c.surface_hover),8.0f * s);
            ImGui::BeginGroup();
            ImGui::SetCursorScreenPos(ImVec2(p0.x + 8.0f * s,p0.y + (docked? 3.0f : 5.0f) * s));
            ImGui::PushFont(FHUI::Font(docked? FHUI::FontBold : FHUI::FontTitle));
            ImGui::TextUnformatted(fig.tiles[(size_t)(i)].value.c_str());
            ImGui::PopFont();
            ImGui::SetCursorScreenPos(ImVec2(p0.x + 8.0f * s,ImGui::GetCursorScreenPos().y - 2.0f * s));
            ImGui::PushFont(FHUI::Font(FHUI::FontSmall));
            ImGui::TextColored(c.text_secondary,"%s",fig.tiles[(size_t)(i)].label.c_str());
            ImGui::PopFont();
            ImGui::SetCursorScreenPos(p0);
            ImGui::Dummy(ImVec2(tw,th));
            ImGui::EndGroup();
            FHUI::Tooltip(fig.tiles[(size_t)(i)].tip.c_str());
        }
    }
    //a flood: the flooded area by depth, a bar that is also the legend of the depths
    if(fig.class_total > 0.0)
    {
        ImGui::Spacing();
        float avail = ImGui::GetContentRegionAvail().x, bh = 8.0f * s;
        ImVec2 p0 = ImGui::GetCursorScreenPos();
        ImDrawList * dl = ImGui::GetWindowDrawList();
        float xx = p0.x;
        dl->AddRectFilled(p0,ImVec2(p0.x + avail,p0.y + bh),ImGui::GetColorU32(c.surface_hover),bh * 0.5f);
        for(size_t i = 0; i < fig.classes.size(); i++)
        {
            float w = (float)(fig.classes[i].area / fig.class_total) * avail;
            if(w <= 0.0f) continue;
            ImDrawFlags fl = (i == 0? ImDrawFlags_RoundCornersLeft : 0) | (xx + w >= p0.x + avail - 0.5f? ImDrawFlags_RoundCornersRight : 0);
            dl->AddRectFilled(ImVec2(xx,p0.y),ImVec2(xx + w,p0.y + bh),ImGui::GetColorU32(fig.classes[i].color),fl? bh * 0.5f : 0.0f,fl? fl : ImDrawFlags_RoundCornersNone);
            xx += w;
        }
        ImGui::Dummy(ImVec2(avail,bh));
        FHUI::Tooltip("The flooded area by water depth");
        ImGui::PushFont(FHUI::Font(FHUI::FontSmall));
        for(size_t i = 0; i < fig.classes.size(); i++)
        {
            if(i > 0) ImGui::SameLine(0,10.0f * s);
            ImVec2 q = ImGui::GetCursorScreenPos();
            float r = 3.5f * s;
            dl->AddCircleFilled(ImVec2(q.x + r,q.y + ImGui::GetTextLineHeight() * 0.5f),r,ImGui::GetColorU32(fig.classes[i].color));
            ImGui::Dummy(ImVec2(2.0f * r + 3.0f * s,ImGui::GetTextLineHeight()));
            ImGui::SameLine(0,0);
            ImGui::TextColored(c.text_secondary,"%s",fig.classes[i].label.c_str());
            FHUI::Tooltip((FHAreaText(fig.classes[i].area) + " with " + fig.classes[i].label + " of water").c_str());
        }
        ImGui::PopFont();
    }
    // docked: the rest a tap away (the chevron in the header)
    if(docked && !m_ResultCardMore)
    {
        ImGui::End();
        return;
    }
    ImGui::Spacing();
    //the outputs: a click shows the layer; a hazard model: its own controls (layers on and off, arrows, the wind at a
    //height, its 3D views)
    std::string first_layer;
    ClassifyResults(tool_id,ctx,key);
    bool hazard_view = !m_ResultHazard.empty();
    if(hazard_view)
    {
        DrawResultHazard(tool_id,ctx,key,title);
        // compare: the layer of the run that is shown
        for(const ResultItem & it : m_ResultItems)
        {
            if(it.kind != DataKind::Raster) continue;
            std::shared_ptr<UILayer> l = m_Window->GetLayerByName(it.name);
            if(l && l->IsActive()) { first_layer = it.name; break; }
        }
    }
    for(const ResultLine & line : (hazard_view? std::vector<ResultLine>() : m_ResultLines))
    {
        bool on_map = m_Window->GetLayerByName(line.name) != nullptr;
        if(on_map && first_layer.empty()) first_layer = line.name;
        if(FHUI::ListRow(line.kind.c_str(),line.name.c_str(),line.text.c_str(),false) && on_map)
        {
            m_Window->Command("MapZoomToLayer(" + ScriptQuote(line.name) + ")");
        }
    }
    //the opacity of the shown result: to see what is under it (the terrain, an earlier run, the background)
    std::shared_ptr<UILayer> top = first_layer.empty()? nullptr : m_Window->GetLayerByName(first_layer);
    if(top && top->GetStyleRP() != nullptr)
    {
        ImGui::PushFont(FHUI::Font(FHUI::FontSmall));
        ImGui::TextColored(c.text_secondary,"%s","Opacity");
        ImGui::PopFont();
        ImGui::SameLine(70.0f * s);
        ImGui::SetNextItemWidth(-1);
        int pc = (int)(std::lround(m_ResultFade * 100.0f));
        if(ImGui::SliderInt("##fade",&pc,0,100,"%d%%"))
        {
            m_ResultFade = (float)(pc) / 100.0f;
            top->GetStyleRP()->m_transparency = 1.0f - m_ResultFade;
        }
        FHUI::Tooltip(("How much of " + first_layer + " covers what is under it").c_str());
    }
    //the files of the run: where they are, each a click from the file explorer
    if(!fig.files.empty())
    {
        ImGui::Spacing();
        std::string folder_name = fig.folder.empty()? std::string() : fhutf8::PathText(fhutf8::U8Path(fig.folder).filename());
        std::string lbl = std::string(ICON_LC_FOLDER "  ") + std::to_string(fig.files.size()) + (fig.files.size() == 1? " file" : " files") +
                          (folder_name.empty()? std::string() : "  \xc2\xb7  " + folder_name) + "##resfiles";
        bool open = ImGui::TreeNodeEx(lbl.c_str(),ImGuiTreeNodeFlags_SpanAvailWidth);
        if(!fig.folder.empty()) FHUI::Tooltip(("Saved in " + fig.folder).c_str());
        if(open)
        {
            ImGui::PushFont(FHUI::Font(FHUI::FontSmall));
            if(!fig.folder.empty())
            {
                ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + 330.0f * s);
                ImGui::TextColored(c.text_disabled,"%s",fig.folder.c_str());
                ImGui::PopTextWrapPos();
            }
            for(const auto & f : fig.files)
            {
                std::string fn = fhutf8::PathText(fhutf8::U8Path(f.second).filename());
                ImGui::PushID(f.second.c_str());
                if(ImGui::Selectable("##file",false,ImGuiSelectableFlags_None,ImVec2(0,ImGui::GetTextLineHeight())))
                {
                    m_Window->Command("RevealInExplorer(" + ScriptQuote(f.second) + ")");
                }
                FHUI::Tooltip((f.first + "\n" + f.second + "\n(click: show in the file explorer)").c_str());
                ImGui::SameLine(4.0f * s);
                std::string nm = f.first.size() > 34? f.first.substr(0,32) + "\xe2\x80\xa6" : f.first;
                ImGui::TextUnformatted(nm.c_str());
                ImGui::SameLine(std::max(ImGui::GetCursorPosX() + 8.0f * s,ImGui::GetWindowContentRegionMax().x - ImGui::CalcTextSize(fn.c_str()).x));
                ImGui::TextColored(c.text_disabled,"%s",fn.c_str());
                ImGui::PopID();
            }
            ImGui::PopFont();
            if(!fig.folder.empty() && FHChip(ICON_LC_FOLDER_OPEN "  Open the folder",false,"The folder of the run in the file explorer"))
            {
                m_Window->Command("RevealInExplorer(" + ScriptQuote(fig.folder) + ")");
            }
            ImGui::TreePop();
        }
    }
    //looking closer, the same for every result: zoom, a profile along a line, the difference with another layer, and for a
    //simulation its time series; the values at a point are a right click
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();
    if(!first_layer.empty())
    {
        if(FHChip(ICON_LC_SCAN "  Zoom to",false,"The map zooms to the result")) m_Window->Command("MapZoomToLayer(" + ScriptQuote(first_layer) + ")");
        ImGui::SameLine(0,4.0f * s);
        if(FHChip(ICON_LC_CHART_SPLINE "  Profile",false,"The values of the shown result along a line you draw")) StartProfile(first_layer);
        ImGui::SameLine(0,4.0f * s);
        //compare with another layer (an earlier run, another scenario): the difference with the settings of the hazard
        if(FHChip(ICON_LC_COLUMNS_2 "  Compare",false,"The difference with another layer (an earlier run, with or without a measure, another climate), computed live: for floods newly and no longer flooded, deeper and shallower")) ImGui::OpenPopup("##cmpresult");
        FHUI::CapNextWindow();
        if(ImGui::BeginPopup("##cmpresult"))
        {
            ImGui::TextColored(c.text_secondary,"Compare %s with",first_layer.c_str());
            ImGui::Separator();
            int nother = 0;
            for(const std::shared_ptr<UILayer> & o : m_Window->Layers())
            {
                if(!o || o == m_Window->m_BaseLayer || o->GetName().empty() || o->GetName() == first_layer) continue;
                nother++;
                if(ImGui::MenuItem(o->GetName().c_str())) CompareResultWith(first_layer,o->GetName());
            }
            if(nother == 0) ImGui::TextColored(c.text_disabled,"No other layers on the map (run again with other settings)");
            ImGui::EndPopup();
        }
        if(sim) ImGui::SameLine(0,4.0f * s);
    }
    //the runs of this model next to each other, when there are more
    {
        size_t same = 0;
        for(const auto & o : GetToolRunManager().Runs()) if(o->tool_id == tool_id && o->State() == ToolRunState::Done) same++;
        if(same > 1)
        {
            FHChipSameLine(4.0f * s,"mm Scenarios");
            if(FHChip(ICON_LC_GIT_COMPARE_ARROWS "  Scenarios",false,"This run next to the other runs of the model: a slider between them, and what it means in numbers")) ShowDrawer(Drawer::Scenarios);
        }
    }
    //a dynamic run that wrote its frames (history.json in its folder): play it on the map, and from there an animation
    {
        std::string hist;
        for(const char * k : {"folder","frames_folder"})
        {
            std::string f = ctx->args.GetText(k,"");
            if(f.empty()) continue;
            std::error_code ec;
            std::filesystem::path hp = std::filesystem::path(f) / "history.json";
            if(!std::filesystem::path(f).is_absolute() && !fig.folder.empty()) hp = std::filesystem::path(fig.folder) / f / "history.json";
            if(std::filesystem::exists(hp,ec)) { hist = hp.string(); break; }
        }
        if(!hist.empty())
        {
            if(!first_layer.empty()) FHChipSameLine(4.0f * s,"mm Play");
            if(FHChip(ICON_LC_PLAY "  Play",false,"The frames of the run on the map, with a player; from there an animation (GIF, MP4)"))
            {
                std::string rep;
                if(!OpenSimHistory(hist,rep)) Message("Play",rep,2);
            }
        }
    }
    if(sim)
    {
        if(FHChip(ICON_LC_CHART_LINE "  Time series",false,"The water height, velocity and discharge in time at a point, the discharge through a line, the water balance (the simulation panel)")) ShowDrawer(Drawer::Simulation);
    }
    //the numbers the run reported (the water balance, the hydrology: fhseriesview.h), closed: one tap away
    {
        std::vector<ToolSeries> series = ctx->Series();
        for(const ToolSeries & t : series)
        {
            std::string note = t.rows.size() > 1? std::to_string(t.rows.size()) + " steps" : std::string();
            if(FHUI::BeginSection(("##series" + t.name).c_str(),ICON_LC_DROPLETS,t.name.c_str(),note.empty()? nullptr : note.c_str(),false,
                                  "What came in, went out and stayed: the numbers of the run"))
            {
                FHDrawToolSeries(t.name.c_str(),t,130.0f * s);
                FHUI::EndSection();
            }
        }
    }
    //what can be done with it
    if(FHChip(ICON_LC_REFRESH_CW "  Run again\xe2\x80\xa6",false,"The form of the tool with the settings of this run, to change and run again"))
    {
        std::map<std::string,std::string> values;
        for(const auto & kv : FHArgsTexts(ctx->args)) values[kv.first] = kv.second;
        OpenToolWith(tool_id,values);
    }
    ImGui::SameLine(0,4.0f * s);
    if(FHChip(ICON_LC_IMAGE_DOWN "  Export",false,"The map as an image or a PDF figure")) OpenExport();
    ImGui::SameLine(0,4.0f * s);
    if(FHChip(ICON_LC_CODE "  As script",false,"The line of script that runs it again, in the editor"))
    {
        std::string a;
        for(const auto & kv : FHArgsTexts(ctx->args)) if(kv.second.find(';') == std::string::npos) a += (a.empty()? "" : "; ") + kv.first + "=" + kv.second;
        OpenScript("","// " + title + ", as it ran\n" + "array<string>@ results = RunTool(" + ScriptQuote(tool_id) + ", " + ScriptQuote(a) + ");\n");
    }
    ImGui::PushFont(FHUI::Font(FHUI::FontSmall));
    ImGui::TextColored(c.text_disabled,"%s","Right click on the map: the values there");
    ImGui::PopFont();
    ImGui::End();
}

// --- empty panels -------------------------------------------------------------------------------------------------------

// the example data of the program on the map (data/examples/data): an elevation model of a valley, a river, roads and
// buildings, to try tools and models on
void FHShell::LoadExampleData()
{
    std::string dir = FHUI::DataFolder().empty()? std::string() : (std::filesystem::path(FHUI::DataFolder()) / "examples" / "data").string();
    std::error_code ec;
    if(dir.empty() || !std::filesystem::is_directory(dir,ec))
    {
        Message("No example data","The folder data/examples/data is not there",2);
        return;
    }
    for(const char * f : {"valley_dem.tif","river.geojson","roads.geojson","buildings.geojson"})
    {
        std::string p = (std::filesystem::path(dir) / f).string();
        if(std::filesystem::exists(p,ec)) m_Window->Command("OpenFile(" + ScriptQuote(p) + ")");
    }
    m_Window->Command("MapZoomToData()");
}

// the list of layers without layers: the ways to get some
void FHShell::DrawEmptyLayers()
{
    ImGui::Spacing();
    ImGui::PushFont(FHUI::Font(FHUI::FontBold));
    ImGui::TextUnformatted(fhi18n::Tr("No layers yet"));
    ImGui::PopFont();
    ImGui::PushTextWrapPos(0);
    FHUI::TextSecondary("%s",fhi18n::Tr("Everything on the map is listed here. Start with one of these:"));
    ImGui::PopTextWrapPos();
    ImGui::Spacing();
    DrawDataStarts();
}

// the ways to get the first data on the map: in the panels that are still empty
void FHShell::DrawDataStarts()
{
    const FHAppConfig & cfg = FHGetAppConfig();
    if(FHUI::ActionRow(ICON_LC_FOLDER_OPEN,"Open data","Maps, shapes or tables of your own",nullptr,true)) AskOpenData();
    if(cfg.datasets && FHUI::ActionRow(ICON_LC_CLOUD_DOWNLOAD,"Datasets for an area","Elevation, land use, soils, population and more",nullptr,true)) ShowDrawer(Drawer::Sources);
    if(FHUI::ActionRow(ICON_LC_FLASK_CONICAL,"The example data","A small valley to try the tools on",nullptr,true)) LoadExampleData();
}

#endif
