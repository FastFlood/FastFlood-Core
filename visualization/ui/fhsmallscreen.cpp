// The frame of the program on a phone or a small window (FHShell::m_FullPage), as in an app: a bar at the top (search,
// 2D or 3D, the notifications, the account), the places of the program at the bottom with their names (the map, its
// layers, the hazards, the runs, the menu), and between them the map or a page. The pages of the hazards and of the menu
// draw the ribbon of a large window with every button as a row (FHUI::RibbonInPage): the name, and what it does, which a
// finger can not ask for by hovering. Nothing is left out, and what is added to the ribbon is here too.
#include "../../common/defines.h"

#if FF_HAS_VISUAL

#include "fhpanelsshared.h"
#include "fhshortcuts.h"
#include "../fhissues.h"

bool FHShell::NavPage() const
{
    return m_Drawer == Drawer::Hazards || m_Drawer == Drawer::Runs || m_Drawer == Drawer::Menu || (m_Drawer == Drawer::None && m_ShowLayers);
}

float FHShell::PageHeight() const
{
    return ImGui::GetIO().DisplaySize.y - (NavPage()? m_StatusHeight : 0.0f);
}

// a bar of the frame across the window, below the pages
static void FHBeginBar(const char * id, float y, float h)
{
    ImGui::SetNextWindowPos(ImVec2(0,y));
    ImGui::SetNextWindowSize(ImVec2(ImGui::GetIO().DisplaySize.x,h));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(0,0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding,0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize,0.0f);
    ImGui::Begin(id,nullptr,ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleVar(3);
}

void FHShell::DrawTopBar()
{
    const FHUI::Palette & c = FHUI::Colors();
    const FHAppConfig & cfg = FHGetAppConfig();
    const float s = FHUI::Scale(), w = ImGui::GetIO().DisplaySize.x, h = m_RibbonHeight, bs = 36.0f * s, y = (h - bs) * 0.5f;
    FHBeginBar("##topbar",0.0f,h);
    ImDrawList * dl = ImGui::GetWindowDrawList();
    dl->AddLine(ImVec2(0,h - 1),ImVec2(w,h - 1),ImGui::ColorConvertFloat4ToU32(c.border));

    // at the right, from the edge: the account, the notifications, the view
    float right = w - 6.0f * s;
    auto button = [&](const char * icon, const char * tip, bool active)
    {
        right -= bs;
        ImGui::SetCursorPos(ImVec2(right,y));
        bool r = FHUI::IconButton(icon,tip,active,bs);
        right -= 2.0f * s;
        return r;
    };
    if(cfg.account)
    {
        const bool in = GetSessionManager().Current().signed_in;
        if(button(in? ICON_LC_CIRCLE_USER : ICON_LC_LOG_IN,in? "Your account" : "Sign in",!in)) ShowDrawer(Drawer::Account);
    }
    right -= bs;
    ImGui::SetCursorPos(ImVec2(right,y));
    DrawNoticesButton(bs);
    right -= 2.0f * s;
    const bool is3d = m_Window->m_Is3D;
    if(button(is3d? ICON_LC_MAP : ICON_LC_BOX,is3d? "2D map" : "3D view",is3d)) m_Window->Command(is3d? "Map3D(false)" : "Map3D(true)");

    // the logo (when there is room), and the search of everything over the rest
    float x = 10.0f * s;
    ImVec2 lsz(0,0);
    ImTextureID logo = cfg.logo.empty()? (ImTextureID)(0) : FHUI::Image(cfg.logo.c_str(),&lsz);
    if(logo != 0 && lsz.y > 0.0f)
    {
        const float lh = 30.0f * s, lw = lh * lsz.x / lsz.y;
        if(right - x - lw > 150.0f * s)
        {
            FHUI::SmoothImages smooth(dl);
            dl->AddImage(logo,ImVec2(x,(h - lh) * 0.5f),ImVec2(x + lw,(h + lh) * 0.5f));
            x += lw + 10.0f * s;
        }
    }
    const float sw = right - x - 6.0f * s;
    ImGui::SetCursorPos(ImVec2(x,y + 2.0f * s));
    const ImVec2 p = ImGui::GetCursorScreenPos(), q(p.x + sw,p.y + bs - 4.0f * s);
    if(ImGui::InvisibleButton("##search",ImVec2(sw,bs - 4.0f * s))) OpenPalette();
    dl->AddRectFilled(p,q,ImGui::GetColorU32(ImGui::IsItemHovered()? ImGuiCol_FrameBgHovered : ImGuiCol_FrameBg),(q.y - p.y) * 0.5f);
    dl->AddRect(p,q,ImGui::ColorConvertFloat4ToU32(c.border),(q.y - p.y) * 0.5f);
    const std::string hint = std::string(ICON_LC_SEARCH "  ") + fhi18n::Text("Search");
    dl->AddText(ImVec2(p.x + 12.0f * s,(p.y + q.y - ImGui::GetFontSize()) * 0.5f),ImGui::ColorConvertFloat4ToU32(c.text_secondary),hint.c_str());
    ImGui::End();
}

void FHShell::DrawNavBar()
{
    const FHUI::Palette & c = FHUI::Colors();
    const FHAppConfig & cfg = FHGetAppConfig();
    const float s = FHUI::Scale(), h = m_StatusHeight, y0 = ImGui::GetIO().DisplaySize.y - h, w = ImGui::GetIO().DisplaySize.x;
    FHBeginBar("##navbar",y0,h);
    ImDrawList * dl = ImGui::GetWindowDrawList();
    dl->AddLine(ImVec2(0,y0),ImVec2(w,y0),ImGui::ColorConvertFloat4ToU32(c.border));

    // a place: everything on top of the map makes room for it; the place shown now, again: back to the map
    auto go = [this](Drawer d, bool layers)
    {
        const bool here = d == Drawer::None? (layers && m_ShowLayers && m_Drawer == Drawer::None) : m_Drawer == d;
        ShowDrawer(Drawer::None);
        m_ShowEditor = m_ShowAgent = m_ShowStart = false;
        m_ShowLayers = layers && !here;
        if(d != Drawer::None && !here) ShowDrawer(d);
    };
    struct Place { const char * icon; std::string label; bool active; std::function<void()> act; };
    const bool covered = m_ShowEditor || m_ShowAgent;
    const size_t running = RunningCount();
    std::vector<Place> places;
    places.push_back({ICON_LC_MAP,"Map",m_Drawer == Drawer::None && !m_ShowLayers && !covered,[&go](){ go(Drawer::None,false); }});
    places.push_back({ICON_LC_LAYERS,"Layers",m_Drawer == Drawer::None && m_ShowLayers && !covered,[&go](){ go(Drawer::None,true); }});
    if(cfg.hazards || cfg.simulation) places.push_back({ICON_LC_ZAP,"Hazards",m_Drawer == Drawer::Hazards || m_Drawer == Drawer::Tool || m_Drawer == Drawer::Simulation,[&go](){ go(Drawer::Hazards,false); }});
    if(cfg.runs) places.push_back({ICON_LC_LIST_CHECKS,running > 0? fhi18n::Text("Runs") + " (" + std::to_string(running) + ")" : std::string("Runs"),m_Drawer == Drawer::Runs,[&go](){ go(Drawer::Runs,false); }});
    places.push_back({ICON_LC_MENU,"Menu",m_Drawer == Drawer::Menu,[&go](){ go(Drawer::Menu,false); }});

    const float pw = w / (float)(places.size());
    ImFont * small = FHUI::Font(FHUI::FontSmall), * large = FHUI::Font(FHUI::FontIconLarge);
    const float is = 20.0f * s;
    for(size_t i = 0; i < places.size(); i++)
    {
        const Place & pl = places[i];
        ImGui::SetCursorPos(ImVec2(pw * (float)(i),1.0f));
        ImGui::PushID((int)(i));
        const bool clicked = ImGui::InvisibleButton("##place",ImVec2(pw,h - 1.0f));
        const float on = FHUI::Anim(ImGui::GetItemID(),pl.active? 1.0f : 0.0f), cx = pw * ((float)(i) + 0.5f);
        ImGui::PopID();
        // the place shown now: its icon on a pill of the soft accent
        const ImVec2 ip(cx,y0 + 5.0f * s + 12.0f * s);
        if(on > 0.01f)
        {
            ImVec4 pill = c.accent_soft;
            pill.w *= on;
            dl->AddRectFilled(ImVec2(ip.x - 24.0f * s,ip.y - 12.0f * s),ImVec2(ip.x + 24.0f * s,ip.y + 12.0f * s),ImGui::ColorConvertFloat4ToU32(pill),12.0f * s);
        }
        const bool busy = pl.icon == std::string(ICON_LC_LIST_CHECKS) && running > 0;
        const ImU32 col = ImGui::ColorConvertFloat4ToU32(pl.active || busy? c.accent : c.text_secondary);
        const ImVec2 sz = large->CalcTextSizeA(is,FLT_MAX,0.0f,pl.icon);
        dl->AddText(large,is,ImVec2(ip.x - sz.x * 0.5f,ip.y - sz.y * 0.5f),col,pl.icon);
        const std::string label = fhi18n::Text(pl.label.c_str());
        const ImVec2 ls = small->CalcTextSizeA(small->LegacySize,FLT_MAX,0.0f,label.c_str());
        dl->AddText(small,small->LegacySize,ImVec2(cx - ls.x * 0.5f,y0 + h - ls.y - 5.0f * s),col,label.c_str());
        if(clicked) pl.act();
    }
    ImGui::End();
}

void FHShell::DrawHazardsPage()
{
    if(!BeginDrawer("Hazards",ICON_LC_ZAP)) { EndDrawer(); return; }
    ImGui::BeginChild("##hazards");
    FHUI::TextSecondary("%s",fhi18n::Tr("Choose a hazard, draw the area on the map and run. The data is found for you."));
    FHUI::RibbonLayoutBegin("Models",0.0f,FHUI::RibbonInPage);
    DrawRibbonModels();
    FHUI::RibbonLayoutEnd();
    ImGui::Spacing();
    ImGui::EndChild();
    EndDrawer();
}

void FHShell::DrawMenuPage()
{
    if(!BeginDrawer("Menu",ICON_LC_MENU)) { EndDrawer(); return; }
    ImGui::BeginChild("##menu");
    const int popups = GImGui->OpenPopupStack.Size;
    FHUI::RibbonPageClicked();           // (forget a click of before)

    // the tabs of the ribbon; the first one, the start of the work, is open
    struct Part { const char * tab; const char * icon; const char * title; };
    static const Part known[] = {{"Home",ICON_LC_MAP,"Project and map"},{"Data",ICON_LC_DATABASE,"Data"},{"Tools",ICON_LC_WRENCH,"Tools"},{"Script",ICON_LC_CODE,"Script"},{"Agent",ICON_LC_SPARKLES,"Agent"}};
    auto draw_tab = [this](const std::string & t)
    {
        FHUI::RibbonLayoutBegin(t,0.0f,FHUI::RibbonInPage);
        DrawRibbonTab(t);
        FHUI::RibbonLayoutEnd();
    };
    const std::vector<std::string> tabs = RibbonTabs();
    for(const std::string & t : tabs)
    {
        if(t == "Models") continue;      // the page of the hazards
        const Part * part = nullptr;
        for(const Part & k : known) if(t == k.tab) part = &k;
        if(!FHUI::BeginSection(("##menu" + t).c_str(),part? part->icon : ICON_LC_BOX,part? part->title : t.c_str(),nullptr,t == "Home")) continue;
        draw_tab(t);
        FHUI::EndSection();
    }
    FHUI::SectionListEnd();
    bool clicked = FHUI::RibbonPageClicked();

    // the program itself
    FHUI::SectionHeader("Program");
    if(FHUI::ActionRow(ICON_LC_SETTINGS,"Settings","Language, size, account, folders, keys of services")) ShowDrawer(Drawer::Settings);
    if(FHUI::ActionRow(ICON_LC_CIRCLE_HELP,"Help","Guides, the hazards and every function, with examples")) { OpenDoc(m_DocKey.empty()? "topic:getting-started" : m_DocKey); clicked = true; }
    if(FHUI::ActionRow(FHUI::IsLight()? ICON_LC_MOON : ICON_LC_SUN,FHUI::IsLight()? "Dark theme" : "Light theme"))
    {
        m_Window->Command(std::string("UITheme(\"") + (FHUI::IsLight()? "dark" : "light") + "\")");
    }
    if(FHUI::ActionRow(ICON_LC_GLOBE,"Coordinate system","Of the map, and of the coordinates that are shown")) ImGui::OpenPopup("##statuscrs");
    DrawCrsPopup();
    const size_t issues = FHIssues::Get().List().size();
    if(issues > 0 && FHUI::ActionRow(ICON_LC_TRIANGLE_ALERT,"Issues","Errors and warnings of this session, with a report",std::to_string(issues).c_str())) { m_ShowIssues = true; clicked = true; }
    if(!FHUI::Touch() && FHUI::ActionRow(ICON_LC_KEYBOARD,"Keyboard shortcuts")) { m_ShowShortcuts = true; clicked = true; }
    ImGui::Spacing();
    ImGui::EndChild();
    EndDrawer();

    // an action that shows on the map closes the menu; one that opened a page went there (Back comes here again), and one
    // with a menu of its own closes with the choice in it
    static bool in_popup = false;
    const bool popup = GImGui->OpenPopupStack.Size > popups;
    const bool chosen = in_popup && GImGui->OpenPopupStack.Size == 0 && ImGui::IsMouseReleased(ImGuiMouseButton_Left);
    in_popup = GImGui->OpenPopupStack.Size > 0 && ImGui::IsWindowHovered(ImGuiHoveredFlags_AnyWindow) && GImGui->HoveredWindow != nullptr && (GImGui->HoveredWindow->RootWindow->Flags & ImGuiWindowFlags_Popup);
    if(m_Drawer == Drawer::Menu && ((clicked && !popup) || chosen)) ShowDrawer(Drawer::None);
}

#endif
