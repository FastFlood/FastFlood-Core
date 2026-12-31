#include "../../common/defines.h"
#include "../../util/platform/fhplatform.h"
#include "../../geospatial/genericcrs.h"

#if FF_HAS_VISUAL

#include "fhi18n.h"
#include "fhshell.h"
#include "fhchartspanel.h"
#include "../fhdatasources.h"
#include "../../util/platform/openexternal.h"
#include "fhui.h"
#include "../fhissues.h"
// (fhpanelsform.cpp) the name of a hazard as the buttons show it; the open dialog for data
std::string FHHazardLabel(std::string shortname);
std::vector<std::string> FHOpenDataFiles();
#include <cmath>
#include <chrono>
#include <set>
#include <thread>
#include <algorithm>
#include <utility>
#include <sstream>
#include <filesystem>
#include <fstream>
#include "implot.h"
#include "imgui_internal.h"
#include "misc/cpp/imgui_stdlib.h"
#include "backends/imgui_impl_glfw.h"
#include "backends/imgui_impl_opengl3.h"
#include "TextEditor.h"
#include "../windowmanager.h"
#include "../uicommands.h"
#include "../../util/platform/fhpasswordmanager.h"
#include "../uiscripthost.h"
#include "fhchartspanel.h"
#include "../../util/session.h"
#include "../../util/platform/filedialog.h"
#include <atomic>
#if defined(__EMSCRIPTEN__)
#include <emscripten/emscripten.h>
#endif
#include "../../common/registry/clitools.h"
std::string FHHazardOfTool(const std::string & tool_id);
#include "../../common/registry/simhistory.h"
#include "../../io/datasetio.h"
#include "../fhstations.h"
#include "../layers/geo/mapvectorlayer.h"
#include "../layers/geo/mappmtileslayer.h"
#include "fhshortcuts.h"
#include "fhcredentials.h"
#include <ctime>
#include "fhcrs.h"
#include "../../geospatial/geocoordtransform.h"
#include "../../common/threading/background.h"
#include "../../common/threading/fhprogress.h"
#include "../../common/fhcache.h"
#include "../fhframepacing.h"
#include "fhrecent.h"

// --- setup ------------------------------------------------------------------------------------------------------------

// the scale of the interface from the screen the window is on (defined below)
float FHScreenUIScale(GLFWwindow * win);

FHShell::FHShell(FFUIWindow * window, GLFWwindow * glfw, NVGcontext * nvg) : m_Window(window), m_GLFW(glfw), m_NVG(nvg)
{
    // the back of the device or the browser (uicommands.h)
    GetBackReceiver() = [this](bool go) { return go? Back() : CanGoBack(); };
    fhpasswords::Filled() = [this](const std::string & user, const std::string & password, const std::string &)
    {
        UIPost([this, user, password]() { SignInFromStore(user,password); });
    };
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImPlot::CreateContext();
    ImGuiIO & io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.ConfigWindowsMoveFromTitleBarOnly = true;
    //a mistake in the interface code is logged, it does not stop the program
    io.ConfigErrorRecoveryEnableAssert = false;
    io.ConfigErrorRecoveryEnableDebugLog = true;
    // no red box of ImGui on the screen that can not be closed: the log is enough
    io.ConfigErrorRecoveryEnableTooltip = false;

    //the scale of the interface from the pixel density of the screen the window is on (96 dpi is 1); followed when the
    //window moves to another screen (Frame)
    m_Scale = FHScreenUIScale(glfw);
    m_RibbonPinned = GeneralSettingsManager::getInstance().getSetting<std::string>("RibbonPinned","0") == "1";
    FHUI::SetImageContext(nvg);
    //the size of the interface chosen in the settings, on top of the size of the monitor
    // a touch screen, as the page says: FH_TOUCH=1, wasm/app/index.html; larger by default, and fingers get room
    bool touch = fhplatform::Env("FH_TOUCH") == "1";
    try
    {
        m_UserScale = std::stof(GeneralSettingsManager::getInstance().getSetting<std::string>("InterfaceSize",touch? "1.05" : "0.75"));
    }catch(...)
    {
        m_UserScale = touch? 1.05f : 0.75f;
    }
    m_UserScale = std::max(0.5f,std::min(2.0f,m_UserScale));
    FHUI::Init(m_Scale * m_UserScale,FHUI::SavedThemeIsLight());
    //the remembered credentials of services (Copernicus) into the services
    FHCredentialsLoad();

    ImGui_ImplGlfw_InitForOpenGL(glfw,false);
#if defined(__EMSCRIPTEN__)
    ImGui_ImplOpenGL3_Init("#version 300 es");   // (WebGL 2: GL ES 3, IMGUI_IMPL_OPENGL_ES3 in cmake/Emscripten.cmake)
#else
    ImGui_ImplOpenGL3_Init("#version 330");
#endif

    ImPlotStyle & ps = ImPlot::GetStyle();
    ps.PlotPadding = ImVec2(8,8);

    m_DrawerWidth = 390.0f * m_Scale * m_UserScale;
    m_EditorWidth = 560.0f * m_Scale * m_UserScale;
    m_LayersWidth = 300.0f * m_Scale * m_UserScale;
    m_ShowStart = GeneralSettingsManager::getInstance().getSetting<std::string>("ShowStartPage","1") == "1";

    //the key and session token of the account are passed to the models and data downloads
    GetSessionManager().AddListener([](const UserSession & u)
    {
        std::string key = u.cli_key;
        std::string tok = u.token;
        bool signed_in = u.signed_in;
        UIPost([key, tok, signed_in]()
        {
            if(!signed_in)
            {
                GetCommandLineSettings().key.clear();
                GetCommandLineSettings().token.clear();
                return;
            }
            if(!key.empty())
            {
                GetCommandLineSettings().key = key;
            }
            if(!tok.empty())
            {
                GetCommandLineSettings().token = tok;
            }
        });
    });
    const FHAppConfig & cfg = FHGetAppConfig();
    m_ShowStart = m_ShowStart && cfg.start_page;
    if(cfg.account)
    {
        RestoreSession();
    }
    //the built in modules, then the panels of the modules open with FHShowPanel (and the script function UIPanel)
    FHRegisterChartsModule();
    FHShowPanelFunction() = [this](const std::string & id){ return ShowPanel(id); };
    for(const FHModule & m : FHModules())
    {
        if(m.on_start)
        {
            m.on_start();
        }
    }
    m_Initialized = true;
    // the caches kept in bounds: the limits of the settings, then old files and the files beyond the limits go, see fhcache.h
    for(const fhcache::Kind & k : fhcache::Kinds())
    {
        std::string v = GeneralSettingsManager::getInstance().getSetting<std::string>("CacheLimitMB_" + k.key,"");
        try { if(!v.empty()) fhcache::SetLimitMB(k.key,std::stoull(v)); } catch(...) {}
    }
    fhcache::RequestTrim();
}

// the scale of the interface from the pixel density of the screen with the middle of the window (else the main screen),
// 96 dpi is 1, in steps of a quarter, 1 - 3
float FHScreenUIScale(GLFWwindow * win)
{
    // FH_SCREEN_SCALE=1.75: the scale of a screen of 168 dpi (to check the layout at the scale of another screen)
    std::string forced = fhplatform::Env("FH_SCREEN_SCALE");
    if(!forced.empty())
    {
        try { return std::max(0.5f,std::min(4.0f,std::stof(forced))); } catch(...) {}
    }
    GLFWmonitor * mon = glfwGetPrimaryMonitor();
    if(win != nullptr)
    {
        int wx = 0, wy = 0, ww = 0, wh = 0;
        glfwGetWindowPos(win,&wx,&wy);
        glfwGetWindowSize(win,&ww,&wh);
        int cx = wx + ww / 2, cy = wy + wh / 2;
        int n = 0;
        GLFWmonitor ** ms = glfwGetMonitors(&n);
        for(int i = 0; i < n; i++)
        {
            int mx = 0, my = 0;
            glfwGetMonitorPos(ms[i],&mx,&my);
            const GLFWvidmode * md = glfwGetVideoMode(ms[i]);
            if(md != nullptr && cx >= mx && cy >= my && cx < mx + md->width && cy < my + md->height)
            {
                mon = ms[i];
                break;
            }
        }
    }
    float xs = 1.0f;
    if(mon != nullptr)
    {
        int mm_w = 0, mm_h = 0;
        glfwGetMonitorPhysicalSize(mon,&mm_w,&mm_h);
        const GLFWvidmode * mode = glfwGetVideoMode(mon);
        if(mode != nullptr && mm_w > 50)
        {
            float dpi = mode->width/(mm_w/25.4f);
            xs = std::round(dpi/96.0f * 4.0f)/4.0f;
        }
    }
    return std::max(1.0f,std::min(3.0f,xs));
}

FHShell::~FHShell()
{
    GetBackReceiver() = nullptr;
    fhpasswords::Filled() = nullptr;
    if(m_Sim)
    {
        m_Sim->Stop();
    }
    if(m_Initialized)
    {
        ImGui_ImplOpenGL3_Shutdown();
        ImGui_ImplGlfw_Shutdown();
        ImPlot::DestroyContext();
        ImGui::DestroyContext();
    }
}

void FHShell::SetLightTheme(bool light)
{
    FHUI::SetTheme(light);
    FHRequestFrames(0.3);        // (the window around the panels, and the map, follow in the next frame)
    GeneralSettingsManager::getInstance().setSetting<std::string>("Theme",light? "light" : "dark");
    for(EditorTab & t : m_EditorTabs)
    {
        t.editor->SetPalette(light? TextEditor::GetLightPalette() : TextEditor::GetDarkPalette());
    }
}

void FHShell::SetRibbonPinned(bool pinned)
{
    m_RibbonPinned = pinned;
    m_RibbonOpen = false;
    GeneralSettingsManager::getInstance().setSetting<std::string>("RibbonPinned",pinned? "1" : "0");
}

bool FHShell::IsLightTheme() const
{
    return FHUI::IsLight();
}

void FHShell::MapRect(int & x, int & y, int & w, int & h) const
{
    x = (int)m_MapMin.x;
    y = (int)m_MapMin.y;
    w = (int)std::max(1.0f,m_MapMax.x - m_MapMin.x);
    h = (int)std::max(1.0f,m_MapMax.y - m_MapMin.y);
}

// --- input --------------------------------------------------------------------------------------------------------------

// whether a drag on the map ended because a second finger came down (wasm/app/touch.js says so before it lets the button
// of the first one go); asking forgets it
static bool g_FHDragCancelled = false;
static bool FHDragCancelled()
{
    return std::exchange(g_FHDragCancelled,false);
}
#if defined(__EMSCRIPTEN__)
extern "C" EMSCRIPTEN_KEEPALIVE void fhDragCancel()
{
    g_FHDragCancelled = true;
}
#endif

void FHShell::OnMouseMove(double x, double y)
{
    ImGui_ImplGlfw_CursorPosCallback(m_GLFW,x,y);
    ImVec2 p((float)x,(float)y);
    m_CursorOnMap = p.x >= m_MapMin.x && p.y >= m_MapMin.y && p.x < m_MapMax.x && p.y < m_MapMax.y && !m_WantMouse;
    if(m_CursorOnMap)
    {
        ScreenToLonLat(p,m_CursorLon,m_CursorLat);
    }
    if(m_Dragging)
    {
        m_DragEnd = p;
    }
}

void FHShell::OnMouseButton(int button, int action, int mods)
{
    ImGui_ImplGlfw_MouseButtonCallback(m_GLFW,button,action,mods);
    double cx = 0.0, cy = 0.0;
    glfwGetCursorPos(m_GLFW,&cx,&cy);
    ImVec2 p((float)cx,(float)cy);
    bool on_map = p.x >= m_MapMin.x && p.y >= m_MapMin.y && p.x < m_MapMax.x && p.y < m_MapMax.y;
    //right click (without dragging) on the map: the menu of that place
    if(button == GLFW_MOUSE_BUTTON_RIGHT)
    {
        if(action == GLFW_PRESS && on_map && !m_WantMouse)
        {
            m_ContextDown = true;
            m_ContextPress = p;
        }else if(action == GLFW_RELEASE && m_ContextDown)
        {
            m_ContextDown = false;
            if(std::fabs(p.x - m_ContextPress.x) < 4.0f && std::fabs(p.y - m_ContextPress.y) < 4.0f && ScreenToLonLat(p,m_ContextLon,m_ContextLat))
            {
                m_ContextPending = true;
            }
        }
        return;
    }
    //a left click (without dragging) on a feature with a card (river network, boundary conditions)
    if(button == GLFW_MOUSE_BUTTON_LEFT && m_MapTool == MapTool::Navigate)
    {
        if(action == GLFW_PRESS && on_map && !m_WantMouse)
        {
            m_LeftDown = true;
            m_LeftPress = p;
        }else if(action == GLFW_RELEASE && m_LeftDown)
        {
            m_LeftDown = false;
            double lon,lat;
            if(std::fabs(p.x - m_LeftPress.x) < 4.0f && std::fabs(p.y - m_LeftPress.y) < 4.0f && ScreenToLonLat(p,lon,lat))
            {
                FeatureClickAt(lon,lat);
            }
        }
        return;
    }
    if(button != GLFW_MOUSE_BUTTON_LEFT)
    {
        return;
    }
    if(action == GLFW_PRESS && on_map && !m_WantMouse)
    {
        m_Dragging = true;
        m_DragStart = p;
        m_DragEnd = p;
        ScreenToLonLat(p,m_DragStartLon,m_DragStartLat);
        FHDragCancelled();
    }else if(action == GLFW_RELEASE && m_Dragging)
    {
        m_Dragging = false;
        m_DragEnd = p;
        // (a second finger came down: the two move the map, what the first one began is not meant)
        if(FHDragCancelled()) return;
        const bool click = std::fabs(m_DragEnd.x - m_DragStart.x) <= 4 && std::fabs(m_DragEnd.y - m_DragStart.y) <= 4;
        if(m_MapTool == MapTool::DrawArea)
        {
            // (a click or a line is no area: the tool waits for one)
            const double lon0 = m_DragStartLon, lat0 = m_DragStartLat;
            double lon1,lat1;
            LonLatToScreen(lon0,lat0,m_DragStart);
            if(std::fabs(m_DragEnd.x - m_DragStart.x) <= 4 || std::fabs(m_DragEnd.y - m_DragStart.y) <= 4 || !ScreenToLonLat(m_DragEnd,lon1,lat1)) return;
            BoundingBox b(std::min(lon0,lon1),std::max(lon0,lon1),std::min(lat0,lat1),std::max(lat0,lat1));
            m_Area = b;
            m_ShowArea = true;
            if(m_DrawTarget == kCreateDataTarget)
            {
                CreateDataAreaDrawn(b);
                m_DrawTarget.clear();
            }else if(m_Form && !m_DrawTarget.empty())
            {
                ToolForm & target_form = (m_Form->form_tab == 1 && m_Form->custom_form)? *m_Form->custom_form : *m_Form;
                FormField & f = target_form.fields[m_DrawTarget];
                f.region = b;
                f.has_region = true;
                f.set = true;
            }
            StopMapTool();
        }else if(!click)
        {
            // (the map was dragged)
        }else if(m_MapTool == MapTool::PickPoint)
        {
            double lon,lat;
            if(ScreenToLonLat(p,lon,lat) && m_Form && !m_PickTarget.empty())
            {
                ToolForm & target_form = (m_Form->form_tab == 1 && m_Form->custom_form)? *m_Form->custom_form : *m_Form;
                // a point as two numbers (name_x, name_y): in the coordinates of the elevation model of the form (else
                // longitude and latitude), and the pick ends
                if(m_PickTarget.size() > 2 && m_PickTarget.compare(m_PickTarget.size() - 2,2,"_x") == 0)
                {
                    std::string base = m_PickTarget.substr(0,m_PickTarget.size() - 2);
                    double x = lon, y = lat;
                    for(const char * dn : {"dem","elevation","map"})
                    {
                        auto it = target_form.fields.find(dn);
                        if(it == target_form.fields.end() || it->second.text.empty()) continue;
                        std::shared_ptr<DataItem> di = GetDataCatalog().Find(it->second.text);
                        GeoMapf * m = di? di->As<GeoMapf>() : nullptr;
                        if(m == nullptr) continue;
                        GeoProjection to = m->GetProjection();
                        if(!IsGenericCRSName(to.GetWKT()))
                        {
                            std::shared_ptr<GeoCoordTransformer> tr = GeoCoordTransformer::GetCoordTransformerSP(GeoProjection::GetFromEPSG(4326),to);
                            double tx = lon, ty = lat;
                            if(tr && tr->Transform(1,&tx,&ty) >= 0 && std::isfinite(tx) && std::isfinite(ty)) { x = tx; y = ty; }
                        }
                        break;
                    }
                    char bx[64], by[64];
                    std::snprintf(bx,sizeof(bx),"%.3f",x);
                    std::snprintf(by,sizeof(by),"%.3f",y);
                    target_form.fields[base + "_x"].text = bx;
                    target_form.fields[base + "_x"].set = true;
                    target_form.fields[base + "_y"].text = by;
                    target_form.fields[base + "_y"].set = true;
                    StopMapTool();
                    m_PickTarget.clear();
                    return;
                }
                FormField & f = target_form.fields[m_PickTarget];
                ShapePoint pt;
                pt.lon = lon;
                pt.lat = lat;
                f.shape_points.push_back(pt);
                f.set = true;
            }
        }else if(m_MapTool == MapTool::Probe && m_ProbeClimate)
        {
            double lon,lat;
            if(ScreenToLonLat(p,lon,lat))
            {
                ClimateAt(lon,lat);
            }
        }else if(m_MapTool == MapTool::Probe && !m_ProbeSource.empty())
        {
            double lon,lat;
            if(ScreenToLonLat(p,lon,lat))
            {
                SourceValuesAt(m_ProbeSource,lon,lat);
            }
        }else if(m_MapTool == MapTool::Probe)
        {
            double lon,lat;
            if(ScreenToLonLat(p,lon,lat))
            {
                std::ostringstream o;
                o.precision(8);
                o << "TimeSeries(" << lon << ", " << lat << ")";
                m_Window->Command(o.str());
            }
        }
    }
}

void FHShell::OnScroll(double x, double y)
{
    ImGui_ImplGlfw_ScrollCallback(m_GLFW,x,y);
}

void FHShell::OnKey(int key, int action, int mods)
{
    ImGui_ImplGlfw_KeyCallback(m_GLFW,key,0,action,mods);
    if(key == GLFW_KEY_ESCAPE && action == GLFW_PRESS)
    {
        if(m_MapTool != MapTool::Navigate) StopMapTool();
    }
}

void FHShell::OnChar(unsigned int c)
{
    ImGui_ImplGlfw_CharCallback(m_GLFW,c);
}

// --- coordinates ----------------------------------------------------------------------------------------------------

bool FHShell::ScreenToLonLat(const ImVec2 & p, double & lon, double & lat)
{
    Ref<MapWidget> mw = m_Window->GetMapWidget();
    if(!mw)
    {
        return false;
    }
    const float ratio = m_Window->InterfacePerWidgetPixel();
    double x,y;
    if(!mw->ScreenToMapView((p.x - m_MapMin.x)/ratio,(p.y - m_MapMin.y)/ratio,x,y))
    {
        return false;
    }
    return m_Window->MapToWGS84(x,y,lon,lat);
}

bool FHShell::LonLatToScreen(double lon, double lat, ImVec2 & p)
{
    Ref<MapWidget> mw = m_Window->GetMapWidget();
    double x,y,px,py;
    if(!mw || !m_Window->WGS84ToMap(lon,lat,x,y) || !mw->MapToScreenView(x,y,px,py))
    {
        return false;
    }
    const float ratio = m_Window->InterfacePerWidgetPixel();
    p = ImVec2(m_MapMin.x + (float)(px * ratio),m_MapMin.y + (float)(py * ratio));
    return true;
}

// the tiles of the layers of tile archives with the grid on: the borders of the tiles at the zoom level of the view (as
// the vector tiles choose it: 256 pixels per tile nearest to the pixels of the screen, within the levels of the
// archive), and their zoom/column/row (rows from the north, XYZ; MBTiles store rows from the south, TMS) when they are
// large enough on the screen
void FHShell::DrawTileGrids()
{
    if(m_TileGridLayers.empty() || !m_Window || !m_Window->GetMapWidget())
    {
        return;
    }
    BoundingBox view;
    if(!m_Window->GetViewRegionWGS84(view))
    {
        return;
    }
    const double R = 6378137.0, PI = 3.14159265358979323846, E = 20037508.342789;
    auto merc_x = [&](double lon){ return lon * PI / 180.0 * R; };
    auto merc_y = [&](double lat){ double l = std::max(-85.05112878,std::min(85.05112878,lat)) * PI / 180.0; return R * std::log(std::tan(PI * 0.25 + 0.5 * l)); };
    auto lon_of = [&](double x){ return x / R * 180.0 / PI; };
    auto lat_of = [&](double y){ return (2.0 * std::atan(std::exp(y / R)) - PI / 2.0) * 180.0 / PI; };
    double vx0 = merc_x(std::max(-180.0,view.GetMinX())), vx1 = merc_x(std::min(180.0,view.GetMaxX()));
    double vy0 = merc_y(view.GetMinY()), vy1 = merc_y(view.GetMaxY());
    float px_w = m_MapMax.x - m_MapMin.x;
    if(!(vx1 > vx0) || !(vy1 > vy0) || px_w < 10.0f)
    {
        return;
    }
    ImDrawList * dl = ImGui::GetBackgroundDrawList();
    dl->PushClipRect(m_MapMin,m_MapMax,true);
    float s = FHUI::Scale();
    for(const std::shared_ptr<UILayer> & l : m_Window->Layers())
    {
        if(!l || !l->IsActive() || m_TileGridLayers.count(l->GetUID()) == 0)
        {
            continue;
        }
        //vector tiles (PMTiles): exactly the tiles the layer draws now
        std::vector<std::tuple<int,long long,long long>> tiles;
        MapPMTilesLayer * pml = dynamic_cast<MapPMTilesLayer *>(l.get());
        auto it = m_Window->m_TileLayers.find(l->GetUID());
        if(pml == nullptr && it == m_Window->m_TileLayers.end())
        {
            continue;
        }
        FHTileLayerInfo ti_pm;
        ti_pm.vector = true;
        ti_pm.kind = "PMTiles";
        const FHTileLayerInfo & ti = it != m_Window->m_TileLayers.end()? it->second : ti_pm;
        if(pml != nullptr)
        {
            for(const auto & t : pml->NeededTiles()) tiles.push_back({std::get<0>(t),(long long)(std::get<1>(t)),(long long)(std::get<2>(t))});
            if(tiles.size() > 4096) continue;
        }else
        {
        //the zoom level of the view
        double res = (vx1 - vx0) / (double)(px_w / m_Window->InterfacePerWidgetPixel());
        int z = ti.min_zoom;
        double best = 1e300;
        for(int tz = ti.min_zoom; tz <= std::min(ti.max_zoom,30); tz++)
        {
            double tile_px = 2.0 * E / ((double)(1u << tz) * 256.0);
            double d = std::max(res / tile_px,tile_px / std::max(1e-12,res));
            if(d < best) { best = d; z = tz; }
        }
        long long n = 1ll << z;
        double size = 2.0 * E / (double)(n);
        //the tiles of the view within the area of the archive
        double x0 = std::max(vx0,ti.west), x1 = std::min(vx1,ti.east), y0 = std::max(vy0,ti.south), y1 = std::min(vy1,ti.north);
        if(!(x1 > x0) || !(y1 > y0))
        {
            continue;
        }
        long long c0 = std::max(0ll,(long long)(std::floor((x0 + E) / size))), c1 = std::min(n - 1,(long long)(std::floor((x1 + E) / size)));
        long long r0 = std::max(0ll,(long long)(std::floor((E - y1) / size))), r1 = std::min(n - 1,(long long)(std::floor((E - y0) / size)));
        long long count = (c1 - c0 + 1) * (r1 - r0 + 1);
        if(count <= 0 || count > 4096)
        {
            continue;
        }
        for(long long r = r0; r <= r1; r++) for(long long cc = c0; cc <= c1; cc++) tiles.push_back({z,cc,r});
        }
        ImU32 line_dark = IM_COL32(0,0,0,150), line = ti.vector? IM_COL32(255,196,0,230) : IM_COL32(0,210,255,230);
        {
            for(const auto & t : tiles)
            {
                int z = std::get<0>(t);
                long long c = std::get<1>(t), r = std::get<2>(t);
                long long n = 1ll << z;
                double size = 2.0 * E / (double)(n);
                double tx0 = -E + c * size, tx1 = tx0 + size, ty1 = E - r * size, ty0 = ty1 - size;
                ImVec2 q[4];
                if(!LonLatToScreen(lon_of(tx0),lat_of(ty1),q[0]) || !LonLatToScreen(lon_of(tx1),lat_of(ty1),q[1]) ||
                   !LonLatToScreen(lon_of(tx1),lat_of(ty0),q[2]) || !LonLatToScreen(lon_of(tx0),lat_of(ty0),q[3]))
                {
                    continue;
                }
                dl->AddPolyline(q,4,line_dark,ImDrawFlags_Closed,3.0f * s);
                dl->AddPolyline(q,4,line,ImDrawFlags_Closed,1.2f * s);
                //the id in small text in the top left corner (x/y/z), when the tile is large enough for it
                float wpx = std::fabs(q[1].x - q[0].x), hpx = std::fabs(q[3].y - q[0].y);
                if(wpx < 48.0f * s || hpx < 16.0f * s)
                {
                    continue;
                }
                char id[64];
                std::snprintf(id,sizeof(id),"x%lld y%lld z%d",c,r,z);
                char tms[48];
                std::snprintf(tms,sizeof(tms),"TMS row %lld",n - 1 - r);
                ImFont * font = ImGui::GetFont();
                float fs = std::max(9.0f * s,ImGui::GetFontSize() * 0.78f);
                ImVec2 a = font->CalcTextSizeA(fs,1e30f,0.0f,id), b = font->CalcTextSizeA(fs,1e30f,0.0f,tms);
                if(a.x + 8.0f * s > wpx) continue;
                bool two = hpx > 40.0f * s && ti.kind == "MBTiles";
                ImVec2 tl(std::min(q[0].x,q[1].x) + 3.0f * s,std::min(q[0].y,q[3].y) + 3.0f * s);
                float bw = std::max(a.x,two? b.x : 0.0f) + 6.0f * s, bh = a.y + (two? b.y : 0.0f) + 3.0f * s;
                dl->AddRectFilled(tl,ImVec2(tl.x + bw,tl.y + bh),IM_COL32(0,0,0,150),2.0f * s);
                dl->AddText(font,fs,ImVec2(tl.x + 3.0f * s,tl.y + 1.5f * s),IM_COL32(255,255,255,240),id);
                if(two)
                {
                    dl->AddText(font,fs,ImVec2(tl.x + 3.0f * s,tl.y + 1.5f * s + a.y),IM_COL32(200,200,200,230),tms);
                }
            }
        }
    }
    dl->PopClipRect();
}

// the settings of a run as text values by name (an area as west south east north)
std::map<std::string,std::string> FHArgsTexts(const ToolArgs & a)
{
    std::map<std::string,std::string> r;
    for(const auto & kv : a.All())
    {
        if(const BoundingBox * b = std::any_cast<BoundingBox>(&kv.second))
        {
            std::ostringstream o;
            o.precision(8);
            o << b->GetMinX() << " " << b->GetMinY() << " " << b->GetMaxX() << " " << b->GetMaxY();
            r[kv.first] = o.str();
        }else
        {
            std::string v = a.GetText(kv.first,"");
            if(!v.empty()) r[kv.first] = v;
        }
    }
    return r;
}

std::string FHShell::RegionText(const BoundingBox & b)
{
    std::ostringstream o;
    o.precision(8);
    o << b.GetMinX() << " " << b.GetMinY() << " " << b.GetMaxX() << " " << b.GetMaxY();
    return o.str();
}

static double FHHaversine(double lon0, double lat0, double lon1, double lat1)
{
    const double r = 6371000.0;
    double p0 = lat0 * M_PI/180.0, p1 = lat1 * M_PI/180.0;
    double dp = (lat1 - lat0) * M_PI/180.0, dl = (lon1 - lon0) * M_PI/180.0;
    double a = std::sin(dp/2) * std::sin(dp/2) + std::cos(p0) * std::cos(p1) * std::sin(dl/2) * std::sin(dl/2);
    return 2.0 * r * std::atan2(std::sqrt(a),std::sqrt(1.0 - a));
}

static std::string FHDistanceText(double m)
{
    std::ostringstream o;
    o.setf(std::ios::fixed);
    if(m >= 10000.0)
    {
        o.precision(0);
        o << m/1000.0 << " km";
    }else if(m >= 1000.0)
    {
        o.precision(1);
        o << m/1000.0 << " km";
    }else
    {
        o.precision(0);
        o << m << " m";
    }
    return o.str();
}

std::string FHShell::SizeText(const BoundingBox & b)
{
    double cy = (b.GetMinY() + b.GetMaxY()) * 0.5;
    double w = FHHaversine(b.GetMinX(),cy,b.GetMaxX(),cy);
    double h = FHHaversine(b.GetMinX(),b.GetMinY(),b.GetMinX(),b.GetMaxY());
    return FHDistanceText(w) + " x " + FHDistanceText(h);
}

// --- messages -----------------------------------------------------------------------------------------------------------

void FHShell::Message(const std::string & title, const std::string & text, int kind)
{
    Toast t;
    t.title = title;
    t.text = text;
    t.kind = kind;
    t.until = ImGui::GetCurrentContext() != nullptr? ImGui::GetTime() + (kind == 2? 10.0 : 5.0) : 5.0;
    m_Toasts.push_back(t);
    while(m_Toasts.size() > 5)
    {
        m_Toasts.pop_front();
    }
    // and in the notifications, the last 50
    {
        Notice n;
        n.title = title;
        n.text = text;
        n.kind = kind;
        std::time_t tt = std::time(nullptr);
        char b[16];
        std::strftime(b,sizeof(b),"%H:%M",std::localtime(&tt));
        n.time = b;
        m_Notices.push_back(n);
        while(m_Notices.size() > 50) m_Notices.pop_front();
        if(!m_ShowNotices) m_NoticesUnseen++;
    }
    GetCommandLog().Message("system",title + (text.empty()? "" : ": " + text));
    if(kind == 2 && !m_SuppressIssue)
    {
        FHReportIssue(2,"interface",title,text);
    }
}

// --- the frame ----------------------------------------------------------------------------------------------------------

#if defined(__EMSCRIPTEN__)
// the Back key of a phone: the page calls fhBack (wasm/app/index.html, the Android app), the shell acts in its next frame
static std::atomic<bool> g_FHBack{false};
extern "C" EMSCRIPTEN_KEEPALIVE void fhBack()
{
    g_FHBack = true;
}

// two fingers on the map (wasm/app/touch.js): what they did since the last frame, added up; the page calls this on its
// own thread, between the frames, which apply it to the map (MapWidget::TouchGesture)
struct FHGesture
{
    bool any = false;
    double x = 0.0, y = 0.0, dx = 0.0, dy = 0.0, scale = 1.0, rotate = 0.0;
};
static FHGesture g_FHGesture;
extern "C" EMSCRIPTEN_KEEPALIVE void fhGesture(double x, double y, double dx, double dy, double scale, double rotate)
{
    FHGesture & g = g_FHGesture;
    g.any = true;
    g.x = x;
    g.y = y;
    g.dx += dx;
    g.dy += dy;
    g.scale *= scale;
    g.rotate += rotate;
}
#endif

void FHShell::Frame()
{
    if(!m_Initialized)
    {
        return;
    }
    // the window moved to a screen with another pixel density: the interface follows, checked twice a second
    {
        static double last_check = -1.0;
        double t = ImGui::GetTime();
        if(t - last_check > 0.5)
        {
            last_check = t;
            float s = FHScreenUIScale(m_GLFW);
            if(std::fabs(s - m_Scale) > 1e-3f)
            {
                m_Scale = s;
                m_RescalePending = true;
            }
        }
    }
    if(m_RescalePending)
    {
        m_RescalePending = false;
        float old = FHUI::Scale();
        FHUI::Init(m_Scale * m_UserScale,FHUI::IsLight());
        float f = FHUI::Scale()/std::max(0.1f,old);
        m_DrawerWidth *= f;
        m_EditorWidth *= f;
        m_LayersWidth *= f;
        GeneralSettingsManager::getInstance().setSetting<std::string>("InterfaceSize",std::to_string(m_UserScale));
    }
#if defined(__EMSCRIPTEN__)
    // the files chosen in the picker of the browser (it hands them over later, util/platform/filedialog.h): to the
    // function of the dialog that asked for them, else opened as data
    // the Back key of a phone (fhBack, from the page): an open menu or dialog closes (Escape), else the open panel, else
    // Escape (the welcome, a tool of the map)
    // two fingers: on the map they move it, on a panel of the interface they scroll it
    if(g_FHGesture.any)
    {
        FHGesture g = g_FHGesture;
        g_FHGesture = FHGesture();
        Ref<MapWidget> mw = m_Window? m_Window->GetMapWidget() : Ref<MapWidget>();
        if(ImGui::GetIO().WantCaptureMouse)
        {
            ImGui::GetIO().AddMouseWheelEvent((float)(g.dx/40.0),(float)(g.dy/40.0));
        }else if(mw)
        {
            nanogui::Vector2i o = mw->absolutePosition();
            mw->TouchGesture(g.x - o[0],g.y - o[1],g.dx,g.dy,g.scale,g.rotate);
        }
    }
    if(g_FHBack.exchange(false))
    {
        ImGuiIO & bio = ImGui::GetIO();
        if(!ImGui::IsPopupOpen("",ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel) && m_Drawer != Drawer::None)
        {
            m_Drawer = Drawer::None;
        }else
        {
            bio.AddKeyEvent(ImGuiKey_Escape,true);
            bio.AddKeyEvent(ImGuiKey_Escape,false);
        }
    }
    // the files written to the paths of save dialogs: handed to the person once written (a download, or the "save as"
    // of Android)
    FHFileDialogDownloads();
    for(FHFileDialogPick & pick : FHFileDialogTake())
    {
        if(pick.then)
        {
            pick.then(pick.files);
        }else
        {
            for(const std::string & f : pick.files)
            {
                m_Window->Command("OpenFile(" + ScriptQuote(f) + ")");
            }
        }
    }
#endif
    // every 30 seconds the files that are open, which the trims keep; every 5 minutes a trim of the caches
    {
        static auto last_open = std::chrono::steady_clock::now();
        static auto last_trim = std::chrono::steady_clock::now();
        auto t = std::chrono::steady_clock::now();
        if(t - last_open > std::chrono::seconds(30))
        {
            last_open = t;
            std::set<std::string> use;
            if(m_Window)
            {
                for(const std::shared_ptr<UILayer> & l : m_Window->Layers())
                {
                    if(!l) continue;
                    for(const std::string & f : l->GetFileNames()) if(!f.empty()) use.insert(fhcache::Norm(f));
                }
            }
            for(const std::shared_ptr<DataItem> & it : GetDataCatalog().Items())
            {
                if(it && !it->Source().empty()) use.insert(fhcache::Norm(it->Source()));
            }
            fhcache::SetOpenFiles(use);
        }
        if(t - last_trim > std::chrono::minutes(5))
        {
            last_trim = t;
            fhcache::RequestTrim();
        }
    }
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    // a double tap of a finger lands a little further from the first than a double click of the mouse, and a little later
    {
        ImGuiIO & io = ImGui::GetIO();
        const bool finger = FHUI::Finger();
        io.MouseDoubleClickMaxDist = (finger? 24.0f : 6.0f) * FHUI::Scale();
        io.MouseDoubleClickTime = finger? 0.40f : 0.30f;
    }
    ImGui::NewFrame();
    // an exception while drawing is reported and the interface recovers: the windows that were open are closed
    ImGuiErrorRecoveryState recovery;
    ImGui::ErrorRecoveryStoreState(&recovery);
    try
    {
        FrameContents();
    }catch(const std::exception & e)
    {
        ImGui::ErrorRecoveryTryToRecoverState(&recovery);
        ReportFrameError(e.what());
    }catch(...)
    {
        ImGui::ErrorRecoveryTryToRecoverState(&recovery);
        ReportFrameError("an unknown error");
    }
    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    FinishExport();
}

// the desktop around the window while models run (fhdesktopui.cpp)
void FHDesktopFrame(GLFWwindow * win, bool sim_running);

// the windows of a frame (between NewFrame and Render)
void FHShell::FrameContents()
{
    FHDesktopFrame(m_GLFW,m_Sim && m_Sim->Active());
    if(FHGetAppConfig().account)
    {
        CheckSession();
    }
    for(const FHModule & m : FHModules())
    {
        if(m.on_frame)
        {
            m.on_frame();
        }
    }

    ImGuiIO & io = ImGui::GetIO();
    float s = FHUI::Scale();
    LayoutForScreen();
    // (a small screen: the bar at the top and the places at the bottom, fhsmallscreen.cpp)
    if(m_FullPage) m_RibbonOpen = false;
    m_RibbonHeight = m_FullPage? 46.0f * s : TabHeight() + (m_RibbonPinned? RibbonBodyHeight() + PanelGap() : 0.0f);
    m_StatusHeight = (m_FullPage? 52.0f : (m_Small? 24.0f : 28.0f)) * s;
    LayoutPanels();
    if(Ref<MapWidget> mw = m_Window->GetMapWidget()) mw->SetTurnAllowed(m_MapTool == MapTool::Navigate && !mw->m_Compare.active);
    // (the pages a panel came from: only while it is a page)
    if(m_Drawer == Drawer::None || !m_FullPage) m_DrawerBack.clear();
    TouchScroll();

    UpdateRuns();
    UpdateSimulation();
    //the heights of the 3D view when they were not chosen: Copernicus 30 m with the account, else the open terrain
    if(m_Window && m_Window->GetMapWidget())
    {
        FHTerrain & terr = m_Window->GetMapWidget()->Terrain();
        if(terr.source_auto && terr.source != FHTerrain::Off && terr.source != FHTerrain::Layer)
        {
            int want = GetSessionManager().Current().signed_in? FHTerrain::Copernicus : FHTerrain::Open;
            if(terr.source != want) terr.source = want;
        }
        //a raster as the heights: made again when its data was replaced (a tool wrote it again)
        if(terr.source == FHTerrain::Layer)
        {
            std::shared_ptr<DataItem> di = GetDataCatalog().Find(terr.layer);
            const void * p = di? (const void *)(di->As<GeoMapf>()) : nullptr;
            if(p != m_TerrainLayerData)
            {
                m_TerrainLayerData = p;
                terr.Invalidate();
            }
        }
    }

    if(m_FullPage)
    {
        DrawTopBar();
        DrawNavBar();
    }else
    {
        // (the pages of a small screen: their contents are in the ribbon here)
        if(m_Drawer == Drawer::Hazards || m_Drawer == Drawer::Menu) ShowDrawer(Drawer::None);
        DrawRibbon();
        DrawStatusBar();
        // (what the ribbon opened or closed has its place in this frame)
        LayoutPanels();
        // the map as a card too, as the panels beside it
        FHUI::RoundCorners(ImGui::GetBackgroundDrawList(),m_MapMin,m_MapMax,10.0f * s,FHUI::Colors().background);
    }
    // an export of the map as on the screen: one frame without the panels
    bool clean = ExportHidesPanels();
    // a page over the screen (a panel or the layers on a small screen): what is on the map is under it, not drawn
    const bool page = m_FullPage && !PageHidden() && (m_Drawer != Drawer::None || m_ShowLayers || m_ShowEditor || m_ShowAgent);
    const bool map_ui = !clean && !page;
    if(m_ShowEditor && !clean)
    {
        DrawEditor();
    }
    if(m_ShowAgent && !clean)
    {
        DrawAgent();
    }
    if(map_ui)
    {
        DrawMapControls();
    }
    // the comparison: its labels and divider also in an export as on the screen, its bar not
    DrawCompareOverlay();
    if(map_ui)
    {
        DrawCompareBar();
    }
    if(m_ShowLegend && !page)
    {
        DrawLegend();
    }
    // (the layers as a page under the page of a panel: not drawn)
    if(m_ShowLayers && !clean && !(m_FullPage && m_Drawer != Drawer::None))
    {
        DrawLayers();
    }
    if(m_Drawer != Drawer::None && !clean)
    {
        DrawDrawer();
    }
    DrawExport();
    DrawLayerStyleWindow();
    DrawSaveLayerModal();
    DrawProjectDialog();
    DrawGeoToolModal();
    DrawCreateDataModal();
    m_FilePicker.DrawModal();
    DrawProbeTable();
    if(m_ShowSeries && !page)
    {
        DrawTimeSeries();
    }
    if(!page)
    {
        DrawLayerTools();
        DrawMeasureTool();
        DrawSelection();
    }
    DrawServices();
    DrawOpenData();
    DrawWeather();
    DrawPortfolio();
    DrawArchivePlayer();
    DrawField3D();
    DrawShortcuts();
    DrawPalette();
    DrawStructure();
    if(map_ui) DrawNotices();
    if(map_ui) DrawResultCard();
    else m_ResultDockHeight = 0.0f;
    TrackStyles();
    UpdateRecent();
    DrawDocs();
    DrawIssues();
    DrawErrorPopup();
    if(!m_CrashChecked)
    {
        m_CrashChecked = true;
        CheckCrashReports();
    }
    if(m_ShowSourceChart && !page)
    {
        DrawSourceChart();
    }
    if(m_ShowStart && FHGetAppConfig().start_page && !clean)
    {
        DrawStart();
    }
    DrawMapContextMenu();
    if(!page) DrawFeatureCard();
    if(!m_TableData.empty())
    {
        DrawAttributeTable();
    }
    if(!clean)
    {
        DrawToasts();
    }
    DrawScriptTrust();
    DrawScenarioOpen();
    DrawWeatherOverlay();
    if(!clean)
    {
        DrawTileGrids();
    }
    MapInput();
    //F1 outside the editor: the help of the open tool or panel
    if(!m_ShowEditor && !io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_F1,false))
    {
        OpenDoc(m_Drawer == Drawer::Tool && !m_DrawerHelp.empty()? m_DrawerHelp : (m_Drawer == Drawer::Adaptation? std::string("topic:adaptation") : m_DocKey));
    }

    m_WantMouse = io.WantCaptureMouse;
    m_WantKeyboard = io.WantCaptureKeyboard || io.WantTextInput;
#if defined(__EMSCRIPTEN__)
    // the back of the browser closes the pages of a small screen (wasm/app/back.js keeps an entry in the history of the
    // page while one is open); on a large screen it leaves the page, as before
    {
        int page_back = m_FullPage && CanGoBack()? 1 : 0;
        if(page_back != m_PageBackState)
        {
            m_PageBackState = page_back;
            EM_ASM({ if(window.fhBackState) window.fhBackState($0); },page_back);
        }
    }
#endif

    //popups, menus and dialogs stay inside the window (one that opens near an edge, or grows, is moved back in)
    {
        ImGuiContext & g = *ImGui::GetCurrentContext();
        const ImGuiViewport * vp = ImGui::GetMainViewport();
        float m = 6.0f * FHUI::Scale();
        for(ImGuiWindow * w : g.Windows)
        {
            if(w == nullptr || !w->Active || w->Hidden || (w->Flags & ImGuiWindowFlags_Tooltip) || (w->Flags & ImGuiWindowFlags_ChildWindow))
            {
                continue;
            }
            if(!(w->Flags & (ImGuiWindowFlags_Popup | ImGuiWindowFlags_Modal)))
            {
                continue;
            }
            ImVec2 p = w->Pos;
            ImVec2 sz = w->Size;
            if(p.x + sz.x > vp->Pos.x + vp->Size.x - m) p.x = vp->Pos.x + vp->Size.x - m - sz.x;
            if(p.y + sz.y > vp->Pos.y + vp->Size.y - m) p.y = vp->Pos.y + vp->Size.y - m - sz.y;
            if(p.x < vp->Pos.x + m) p.x = vp->Pos.x + m;
            if(p.y < vp->Pos.y + m) p.y = vp->Pos.y + m;
            if(p.x != w->Pos.x || p.y != w->Pos.y)
            {
                ImGui::SetWindowPos(w,p,ImGuiCond_Always);
            }
        }
    }

}

// the panels beside the map as they are open: the layers at its left, the drawer, the agent and the script editor at its
// right, and the map between them. The map keeps some room, whatever the widths they were dragged to
void FHShell::LayoutPanels()
{
    const ImVec2 d = ImGui::GetIO().DisplaySize;
    const float s = FHUI::Scale(), gap = PanelGap();
    const float y0 = m_RibbonHeight, y1 = std::max(m_RibbonHeight + 50.0f,d.y - m_StatusHeight);
    float x0 = gap, x1 = std::max(100.0f,d.x - gap);
    if(m_FullPage)
    {
        m_LayersRect = m_DrawerRect = ImRect(0.0f,0.0f,d.x,PageHeight());
        m_EditorRect = m_AgentRect = ImRect(0.0f,y0,d.x,y1);
    }else
    {
        auto at_right = [&](bool shown, float & width, float least, float most, ImRect & r)
        {
            if(!shown) return;
            width = std::max(least * s,std::min(width,most));
            r = ImRect(x1 - width,y0,x1,y1);
            x1 -= width + gap;
        };
        at_right(m_ShowEditor,m_EditorWidth,300.0f,d.x * 0.7f,m_EditorRect);
        at_right(m_ShowAgent,m_AgentWidth,320.0f,d.x * 0.5f,m_AgentRect);
        at_right(m_Drawer != Drawer::None,m_DrawerWidth,280.0f,(x1 - x0) * 0.6f,m_DrawerRect);
        if(m_ShowLayers)
        {
            m_LayersWidth = std::max(220.0f * s,std::min(m_LayersWidth,(x1 - x0) * 0.7f));
            m_LayersRect = ImRect(x0,y0,x0 + m_LayersWidth,y1);
            x0 += m_LayersWidth + gap;
        }
    }
    m_LayoutSize = d;
    m_MapMin = ImVec2(x0,y0);
    m_MapMax = ImVec2(std::max(x0 + 100.0f,x1),y1);
}

void FHShell::BeginPanel(const char * id, const ImRect & place, const ImVec2 & padding, ImGuiWindowFlags flags)
{
    ImGui::SetNextWindowPos(place.Min);
    ImGui::SetNextWindowSize(place.GetSize());
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,padding);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding,m_FullPage? 0.0f : 10.0f * FHUI::Scale());
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize,0.0f);
    ImGui::Begin(id,nullptr,ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | flags);
    ImGui::PopStyleVar(3);
}

// the left edge of the panel being drawn: dragged, the panel gets wider or narrower (LayoutPanels keeps it in bounds)
void FHShell::PanelEdge(float & width)
{
    if(m_FullPage) return;
    const ImVec2 before = ImGui::GetCursorPos();
    ImGui::SetCursorPos(ImVec2(0,0));
    ImGui::InvisibleButton("##edge",ImVec2(5.0f * FHUI::Scale(),ImGui::GetWindowHeight()));
    if(ImGui::IsItemHovered() || ImGui::IsItemActive()) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
    if(ImGui::IsItemActive()) width -= ImGui::GetIO().MouseDelta.x;
    ImGui::SetCursorPos(before);
}

// --- ribbon -------------------------------------------------------------------------------------------------------------

// the icon of a hazard in a menu (its picture is on the buttons)
static const char * FHHazardIcon(const std::string & id)
{
    static const std::vector<std::pair<const char *,const char *>> icons = {
        {"flood",ICON_LC_WAVES},{"slide",ICON_LC_MOUNTAIN_SNOW},{"wind",ICON_LC_WIND},{"heat",ICON_LC_THERMOMETER_SUN},{"hail",ICON_LC_CLOUD_HAIL},
        {"drought",ICON_LC_SUN},{"tsunami",ICON_LC_WAVES},{"coast",ICON_LC_ANCHOR},{"wave",ICON_LC_ANCHOR},{"noise",ICON_LC_VOLUME_2},{"fire",ICON_LC_FLAME},{"erosion",ICON_LC_MOUNTAIN}};
    std::string l = id;
    std::transform(l.begin(),l.end(),l.begin(),[](unsigned char ch){ return (char)(std::tolower(ch)); });
    for(const auto & i : icons) if(l.find(i.first) != std::string::npos) return i.second;
    return ICON_LC_ZAP;
}

static const char * FHCategoryIcon(const std::string & c)
{
    std::string l = c;
    std::transform(l.begin(),l.end(),l.begin(),[](unsigned char ch){ return (char)(std::tolower(ch)); });
    if(l.find("experimental") != std::string::npos) return ICON_LC_FLASK_CONICAL;
    if(l.find("autohazard") != std::string::npos) return ICON_LC_ZAP;
    if(l.find("hazard") != std::string::npos) return ICON_LC_TRIANGLE_ALERT;
    if(l.find("terrain") != std::string::npos || l.find("dem") != std::string::npos) return ICON_LC_MOUNTAIN;
    if(l.find("hydro") != std::string::npos || l.find("flow") != std::string::npos || l.find("flood") != std::string::npos) return ICON_LC_DROPLETS;
    if(l.find("vector") != std::string::npos || l.find("shape") != std::string::npos) return ICON_LC_SHAPES;
    if(l.find("raster") != std::string::npos || l.find("map") != std::string::npos) return ICON_LC_GRID_3X3;
    if(l.find("geo") != std::string::npos || l.find("projection") != std::string::npos) return ICON_LC_GLOBE;
    if(l.find("data") != std::string::npos || l.find("download") != std::string::npos) return ICON_LC_DATABASE;
    if(l.find("table") != std::string::npos) return ICON_LC_TABLE;
    if(l.find("math") != std::string::npos || l.find("stat") != std::string::npos) return ICON_LC_SIGMA;
    if(l.find("image") != std::string::npos) return ICON_LC_IMAGE;
    if(l.find("simul") != std::string::npos) return ICON_LC_ACTIVITY;
    if(l.find("interface") != std::string::npos) return ICON_LC_APP_WINDOW;
    if(l.find("model") != std::string::npos) return ICON_LC_CPU;
    return ICON_LC_BOX;
}

void FHShell::DrawRibbon()
{
    const FHUI::Palette & c = FHUI::Colors();
    ImGuiIO & io = ImGui::GetIO();
    float s = FHUI::Scale();
    ImGui::SetNextWindowPos(ImVec2(0,0));
    ImGui::SetNextWindowSize(ImVec2(io.DisplaySize.x,TabHeight()));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(0,0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding,0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize,0.0f);
    ImGui::PushStyleColor(ImGuiCol_WindowBg,c.background);
    ImGui::Begin("##ribbon",nullptr,ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollWithMouse);
    ImDrawList * dl = ImGui::GetWindowDrawList();
    float tab_h = TabHeight();

    //logo (or the name of the program)
    const FHAppConfig & cfg = FHGetAppConfig();
    ImVec2 lsz(0,0);
    ImTextureID logo = cfg.logo.empty()? (ImTextureID)(0) : FHUI::ThemeImage(cfg.logo,&lsz);
    float lx = 12.0f * s;
    if(logo != 0 && lsz.y > 0)
    {
        float h = tab_h - 8.0f * s;
        float w = h * lsz.x/lsz.y;
        FHUI::DrawImage(dl,logo,ImVec2(lx,4.0f * s),ImVec2(w,h));
        lx += w + 12.0f * s;
    }else
    {
        ImGui::PushFont(FHUI::Font(FHUI::FontTitle));
        dl->AddText(ImVec2(lx,(tab_h - ImGui::GetFontSize()) * 0.5f),ImGui::ColorConvertFloat4ToU32(c.text),cfg.name.c_str());
        lx += ImGui::CalcTextSize(cfg.name.c_str()).x + 16.0f * s;
        ImGui::PopFont();
    }

    //tabs, in a menu when the window is narrow
    std::vector<std::string> tab_names = RibbonTabs();
    std::vector<const char *> tabs;
    for(const std::string & t : tab_names)
    {
        tabs.push_back(t.c_str());
    }
    float x = lx + 8.0f * s;
    ImGui::PushFont(FHUI::Font(FHUI::FontBold));
    float tabs_w = 0.0f;
    for(const char * t : tabs)
    {
        tabs_w += ImGui::CalcTextSize(fhi18n::Text(t).c_str()).x + 24.0f * s;
    }
    // the room up to the buttons at the right (their left edge of the last frame, else the estimate)
    float right_left = m_TopRightLeft > 0.0f? m_TopRightLeft : io.DisplaySize.x - RibbonRightWidth();
    m_Compact = x + tabs_w + (io.DisplaySize.x - right_left) + 16.0f * s > io.DisplaySize.x;
    if(m_Compact)
    {
        // the name of the tab when it fits before the buttons at the right, else the menu icon alone
        float room = right_left - x - 10.0f * s;
        std::string full = std::string(ICON_LC_MENU) + " " + fhi18n::Text(m_Tab.c_str()) + " " + ICON_LC_CHEVRON_DOWN;
        float fw = ImGui::CalcTextSize(full.c_str()).x + ImGui::GetStyle().FramePadding.x * 2.0f;
        std::string label = (fw <= room? full : std::string(ICON_LC_MENU) + " " + ICON_LC_CHEVRON_DOWN) + "###tabmenu";
        ImGui::SetCursorPos(ImVec2(x,(tab_h - ImGui::GetFrameHeight()) * 0.5f));
        if(ImGui::Button(label.c_str()))
        {
            ImGui::OpenPopup("##tabmenu");
        }
        FHUI::Tooltip(fhi18n::Text(m_Tab.c_str()).c_str());
        FHUI::CapNextWindow();
        // (the top row has no padding: the menu has its own)
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(8.0f * s,8.0f * s));
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,ImVec2(8.0f * s,4.0f * s));
        bool tab_menu = ImGui::BeginPopup("##tabmenu");
        ImGui::PopStyleVar(2);
        if(tab_menu)
        {
            for(const char * t : tabs)
            {
                if(ImGui::MenuItem(fhi18n::Label(t).c_str(),nullptr,m_Tab == t)) OpenRibbon(t);
            }
            // a narrow window: the theme, the shortcuts, the settings and the help are here, not in the top row
            if(TopRowNarrow())
            {
                ImGui::Separator();
                if(ImGui::MenuItem(FHUI::IsLight()? ICON_LC_MOON "  Dark theme" : ICON_LC_SUN "  Light theme"))
                {
                    m_Window->Command(std::string("UITheme(\"") + (FHUI::IsLight()? "dark" : "light") + "\")");
                }
                if(ImGui::MenuItem(ICON_LC_KEYBOARD "  Keyboard shortcuts",nullptr,m_ShowShortcuts))
                {
                    m_ShowShortcuts = !m_ShowShortcuts;
                }
                if(ImGui::MenuItem(ICON_LC_SETTINGS "  Settings",nullptr,m_Drawer == Drawer::Settings)) ToggleDrawer(Drawer::Settings);
                if(ImGui::MenuItem(ICON_LC_CIRCLE_HELP "  Help",nullptr,m_ShowDocs)) ToggleDocs();
            }
            ImGui::EndPopup();
        }
    }
    for(const char * t : tabs)
    {
        if(m_Compact)
        {
            break;
        }
        std::string tt = fhi18n::Text(t);
        ImVec2 ts = ImGui::CalcTextSize(tt.c_str());
        float w = ts.x + 24.0f * s;
        ImGui::SetCursorPos(ImVec2(x,0));
        const bool active = m_Tab == t && (m_RibbonPinned || m_RibbonOpen);
        // a click opens the buttons of the tab over the map (again: closes them), a double click keeps them open
        if(ImGui::InvisibleButton(t,ImVec2(w,tab_h)))
        {
            if(m_RibbonOpen && active) m_RibbonOpen = false;
            else OpenRibbon(t);
        }
        const bool hov = ImGui::IsItemHovered();
        if(hov && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
        {
            SetRibbonPinned(!m_RibbonPinned);
            ImGui::ClearActiveID();
        }
        if(active || hov) dl->AddRectFilled(ImVec2(x + 2.0f * s,6.0f * s),ImVec2(x + w - 2.0f * s,tab_h - 6.0f * s),ImGui::ColorConvertFloat4ToU32(active? c.surface_pushed : c.surface),7.0f * s);
        dl->AddText(ImVec2(x + 12.0f * s,(tab_h - ts.y) * 0.5f),ImGui::ColorConvertFloat4ToU32(active || hov? c.text : c.text_secondary),tt.c_str());
        x += w;
    }
    ImGui::PopFont();

    DrawRibbonRight();

    ImGui::End();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(3);

    if(m_RibbonPinned || m_RibbonOpen) DrawRibbonBody();
}

void FHShell::OpenRibbon(const std::string & tab)
{
    SelectTab(tab);
    m_RibbonOpen = !m_RibbonPinned;
}

//the buttons of the tab: the groups that fit, the others in the "More" menu at the right (FHUI::RibbonLayoutBegin);
//the same drawing code makes both, so every tab (also those of modules) works this way
void FHShell::DrawRibbonBody()
{
    const FHUI::Palette & c = FHUI::Colors();
    ImGuiIO & io = ImGui::GetIO();
    const float s = FHUI::Scale();
    const bool over = !m_RibbonPinned;               // over the map and the panels, until something is chosen
    const ImVec2 p(PanelGap(),TabHeight()), size(io.DisplaySize.x - 2.0f * PanelGap(),RibbonBodyHeight());
    ImGui::PushStyleColor(ImGuiCol_WindowBg,over? c.raised : c.surface);
    BeginPanel("##ribbonbody",ImRect(p,ImVec2(p.x + size.x,p.y + size.y)),ImVec2(0,0),ImGuiWindowFlags_NoScrollWithMouse | (over? 0 : ImGuiWindowFlags_NoBringToFrontOnFocus));
    if(over && ImGui::IsWindowAppearing()) ImGui::BringWindowToDisplayFront(ImGui::GetCurrentWindow());
    // the ribbon never scrolls: focusing a field or a keyboard move to a button outside it shifted the whole ribbon
    ImGui::SetScrollX(0.0f);
    ImGui::SetScrollY(0.0f);

    // at the right edge: kept open or not, and closed
    const float bs = (m_Small? 20.0f : 28.0f) * s, edge_w = bs + 10.0f * s;
    ImGui::SetCursorPos(ImVec2(size.x - bs - 5.0f * s,(m_Small? 2.0f : 8.0f) * s));
    if(FHUI::IconButton(over? ICON_LC_PIN : ICON_LC_PIN_OFF,over? "Keep the ribbon open (Ctrl+F1, or a double click on a tab)" : "Open the ribbon only when it is needed (Ctrl+F1)",false,bs)) SetRibbonPinned(over);
    if(over)
    {
        ImGui::SetCursorPos(ImVec2(size.x - bs - 5.0f * s,size.y - bs - (m_Small? 2.0f : 8.0f) * s));
        if(FHUI::IconButton(ICON_LC_X,"Close (Esc)",false,bs)) m_RibbonOpen = false;
    }

    const float top = (m_Small? 6.0f : 7.0f) * s;
    ImGui::SetCursorPos(ImVec2(12.0f * s,top));
    FHUI::SetRibbonArea(true);
    FHUI::RibbonLayoutBegin(m_Tab,size.x - edge_w - 12.0f * s,FHUI::RibbonInRibbon);
    DrawRibbonTab(m_Tab);
    if(FHUI::RibbonLayoutEnd())
    {
        //the "More" button at the right, with the groups that do not fit
        ImGui::SetCursorPos(ImVec2(size.x - edge_w - FHUI::RibbonMoreWidth(),top));
        if(FHUI::RibbonButton(ICON_LC_CHEVRONS_RIGHT,"More",ImGui::IsPopupOpen("##ribbonmore"),"The buttons that do not fit in the window"))
        {
            ImGui::OpenPopup("##ribbonmore");
        }
        ImGui::SetNextWindowPos(ImVec2(p.x + size.x,p.y + size.y),ImGuiCond_Always,ImVec2(1.0f,0.0f));
        FHUI::CapNextWindow();
        // at most the window wide: the buttons wrap (FHUI::RibbonButton in the menu)
        float menu_w = io.DisplaySize.x - 16.0f * s;
        ImGui::SetNextWindowSizeConstraints(ImVec2(0,0),ImVec2(menu_w,io.DisplaySize.y * 0.8f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(12.0f * s,10.0f * s));
        bool more_open = ImGui::BeginPopup("##ribbonmore");
        ImGui::PopStyleVar();
        if(more_open)
        {
            FHUI::RibbonLayoutBegin(m_Tab,menu_w - ImGui::GetStyle().WindowPadding.x,FHUI::RibbonInMenu);
            int popups = GImGui->OpenPopupStack.Size;
            DrawRibbonTab(m_Tab);
            FHUI::RibbonLayoutEnd();
            // closed after a click on a button, unless the button opened a menu of its own
            if(ImGui::IsMouseReleased(ImGuiMouseButton_Left) && ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows) && GImGui->OpenPopupStack.Size == popups)
            {
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
    }
    FHUI::SetRibbonArea(false);
    ImGui::End();
    ImGui::PopStyleColor();

    // over the map it closes once something was chosen (a button, or an entry of a menu), and with a click beside it;
    // not while a menu of it is open, or a field is typed in
    const bool popup = GImGui->OpenPopupStack.Size > 0;
    if(over && !popup)
    {
        const bool inside = ImGui::IsMouseHoveringRect(p,ImVec2(p.x + size.x,p.y + size.y),false), tabs = io.MousePos.y < p.y;
        const bool chosen = inside && ImGui::IsMouseReleased(ImGuiMouseButton_Left) && GImGui->ActiveIdPreviousFrame != 0 && GImGui->ActiveId == 0;
        const bool beside = !inside && !tabs && (m_RibbonHadPopup || ImGui::IsMouseClicked(ImGuiMouseButton_Left) || ImGui::IsMouseClicked(ImGuiMouseButton_Right));
        if(chosen || beside) m_RibbonOpen = false;
    }
    m_RibbonHadPopup = popup;
}

void FHShell::DrawRibbonTab(const std::string & tab)
{
    if(tab == "Home") DrawRibbonHome();
    else if(tab == "Models") DrawRibbonModels();
    else if(tab == "Tools") DrawRibbonTools();
    else if(tab == "Data") DrawRibbonData();
    else if(tab == "Reference") DrawRibbonReference();
    else if(tab == "Script") DrawRibbonScript();
    else if(tab == "Agent") DrawRibbonAgent();
    else
    {
        // a tab of a module
        for(const FHModule & m : FHModules())
            for(const FHRibbonTab & t : m.tabs)
                if(t.name == tab && t.draw) t.draw();
    }
}

// the tabs of the ribbon: the built in ones the program has (FHAppConfig), and those of the modules
std::vector<std::string> FHShell::RibbonTabs() const
{
    const FHAppConfig & cfg = FHGetAppConfig();
    std::vector<std::string> t = {"Home"};
    if(cfg.hazards) t.push_back("Models");
    t.push_back("Data");
    t.push_back("Tools");
    for(const FHModule & m : FHModules())
    {
        for(const FHRibbonTab & r : m.tabs)
        {
            if(std::find(t.begin(),t.end(),r.name) == t.end()) t.push_back(r.name);
        }
    }
    // (the reference of the script language: in the Script tab, a tab of its own only without that one)
    if(cfg.reference && !cfg.scripting) t.push_back("Reference");
    if(cfg.scripting) t.push_back("Script");
    if(cfg.scripting) t.push_back("Agent");
    return t;
}

void FHShell::SelectTab(const std::string & t)
{
    // (the reference is part of the Script tab, RibbonTabs)
    if(t == "Reference" && FHGetAppConfig().scripting) { m_Tab = "Script"; m_RefKind = "functions"; ShowDrawer(Drawer::Reference); return; }
    m_Tab = t;
    if(m_Tab == "Agent")
    {
        m_ShowAgent = true;
    }
    if(m_Tab == "Script")
    {
        m_ShowEditor = true;
        if(m_EditorTabs.empty())
        {
            OpenScript("");
        }
    }
}

// a window too narrow for the theme and the shortcuts in the top row (they are in the menu of the tabs)
bool FHShell::TopRowNarrow() const
{
    return ImGui::GetIO().DisplaySize.x < 640.0f * FHUI::Scale();
}

float FHShell::RibbonRightWidth()
{
    ImGuiIO & io = ImGui::GetIO();
    float s = FHUI::Scale();
    float bs = 30.0f * s;
    float w = 12.0f * s + 120.0f * s + 5.0f * (bs + 4.0f * s) + 12.0f * s;
    if(io.DisplaySize.x < 1000.0f * s)
    {
        w = 12.0f * s + (TopRowNarrow()? 3.0f : 7.0f) * (bs + 4.0f * s);
    }else
    {
        w += std::min(320.0f * s,std::max(140.0f * s,io.DisplaySize.x * 0.18f)) + 12.0f * s;
    }
    return w + 16.0f * s;
}

void FHShell::DrawRibbonRight()
{
    ImGuiIO & io = ImGui::GetIO();
    float s = FHUI::Scale();
    float tab_h = TabHeight();
    float bs = 30.0f * s;
    float right = io.DisplaySize.x - 12.0f * s;

    //account (not in programs without the account)
    if(FHGetAppConfig().account)
    {
        UserSession user = GetSessionManager().Current();
        std::string acc = user.signed_in? (std::string(ICON_LC_CIRCLE_USER) + "  " + user.username) : std::string(ICON_LC_LOG_IN) + "  Sign in";
        if(io.DisplaySize.x < 1000.0f * s)
        {
            acc = user.signed_in? std::string(ICON_LC_CIRCLE_USER) : std::string(ICON_LC_LOG_IN);
        }
        ImGui::PushFont(FHUI::Font(FHUI::FontBold));
        float aw = ImGui::CalcTextSize(acc.c_str()).x + 24.0f * s;
        right -= aw;
        ImGui::SetCursorPos(ImVec2(right,(tab_h - bs) * 0.5f));
        bool signed_in = user.signed_in;
        if(!signed_in)
        {
            if(FHUI::PrimaryButton(acc.c_str(),ImVec2(aw,bs)))
            {
                ShowDrawer(Drawer::Account);
            }
        }else
        {
            if(ImGui::Button(acc.c_str(),ImVec2(aw,bs)))
            {
                ShowDrawer(Drawer::Account);
            }
        }
        ImGui::PopFont();
    }

    // from the right: help, settings, the layers, the theme and the keyboard shortcuts (on a narrow window all but the
    // layers in the menu of the tabs)
    auto button = [&](const char * icon, const std::string & tip, bool active)
    {
        right -= bs + 4.0f * s;
        ImGui::SetCursorPos(ImVec2(right,(tab_h - bs) * 0.5f));
        return FHUI::IconButton(icon,tip.c_str(),active,bs);
    };
    const bool narrow = TopRowNarrow();
    right -= 4.0f * s;
    if(!narrow && button(ICON_LC_CIRCLE_HELP,"Guides, the hazards and every function, with examples (F1)",m_ShowDocs)) ToggleDocs();
    if(!narrow && button(ICON_LC_SETTINGS,"Settings of the program",m_Drawer == Drawer::Settings)) ToggleDrawer(Drawer::Settings);
    if(button(ICON_LC_LAYERS,FHTip("The layers on the map","layers"),m_ShowLayers)) m_ShowLayers = !m_ShowLayers;
    if(!narrow && button(FHUI::IsLight()? ICON_LC_MOON : ICON_LC_SUN,FHUI::IsLight()? "Dark theme" : "Light theme",false))
    {
        m_Window->Command(std::string("UITheme(\"") + (FHUI::IsLight()? "dark" : "light") + "\")");
    }
    if(!narrow && button(ICON_LC_KEYBOARD,FHTip("Keyboard shortcuts","shortcuts"),m_ShowShortcuts)) m_ShowShortcuts = !m_ShowShortcuts;

    //search (an icon on narrow windows)
    if(io.DisplaySize.x < 1000.0f * s)
    {
        if(button(ICON_LC_SEARCH,FHTip("Search everything","search"),m_PaletteOpen)) OpenPalette();
        m_TopRightLeft = right;
        return;
    }
    float sw = std::min(320.0f * s,std::max(140.0f * s,io.DisplaySize.x * 0.18f));
    right -= sw + 12.0f * s;
    ImGui::SetCursorPos(ImVec2(right,(tab_h - ImGui::GetFrameHeight()) * 0.5f));
    // the search of everything: a click or typing opens the command palette with what was typed
    std::string hint = std::string("Search everything   ") + FHShortcutKeys("search");
    FHUI::SearchField("##globalsearch",m_GlobalSearch,hint.c_str(),sw);
    m_TopRightLeft = right;
    if(ImGui::IsItemActivated() || !m_GlobalSearch.empty())
    {
        OpenPalette();
        m_PaletteQuery = m_GlobalSearch;
        m_GlobalSearch.clear();
        ImGui::ClearActiveID();
    }
}

// a menu that opens from the ribbon: the ribbon itself has no padding, the menu gets its own
static bool FHBeginRibbonPopup(const char * id)
{
    const float s = FHUI::Scale();
    FHUI::CapNextWindow();
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(10.0f * s,8.0f * s));
    const bool open = ImGui::BeginPopup(id);
    ImGui::PopStyleVar();
    if(!open) return false;
    // (room to aim: ended by FHEndRibbonPopup)
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,ImVec2(8.0f * s,(FHUI::Touch()? 14.0f : 9.0f) * s));
    return true;
}
static void FHEndRibbonPopup()
{
    ImGui::PopStyleVar();
    ImGui::EndPopup();
}

// an entry of a ribbon menu (empty label: a separator)
struct FHRibbonItem
{
    const char * icon;
    std::string label;
    std::string tip;
    std::function<void()> act;
    bool active = false;
    bool enabled = true;
};

static void FHMenuItems(const std::vector<FHRibbonItem> & items)
{
    for(const FHRibbonItem & it : items)
    {
        if(it.label.empty()) { ImGui::Separator(); continue; }
        if(ImGui::MenuItem((std::string(it.icon) + "  " + it.label).c_str(),nullptr,it.active,it.enabled) && it.act) it.act();
        if(!it.tip.empty() && ImGui::IsItemHovered()) FHUI::Tooltip(it.tip.c_str());
    }
}

// a ribbon button with a menu of related actions below it
static void FHRibbonMenu(const char * icon, const char * label, const char * tip, const char * id, const std::vector<FHRibbonItem> & items, bool active = false)
{
    bool any = active;
    for(const FHRibbonItem & it : items) any = any || it.active;
    if(FHUI::RibbonInPageNow())
    {
        // the menu of a phone: its entries in place, below its row
        ImGuiStorage * st = ImGui::GetStateStorage();
        const ImGuiID key = ImGui::GetID(id);
        bool open = st->GetBool(key,false);
        if(FHUI::ActionRow(icon,label,tip,open? ICON_LC_CHEVRON_UP : ICON_LC_CHEVRON_DOWN)) st->SetBool(key,open = !open);
        if(!open) return;
        ImGui::Indent(18.0f * FHUI::Scale());
        for(const FHRibbonItem & it : items)
        {
            if(!it.label.empty() && FHUI::RibbonButton(it.icon,it.label.c_str(),it.active,it.tip.c_str(),it.enabled) && it.act) it.act();
        }
        ImGui::Unindent(18.0f * FHUI::Scale());
        return;
    }
    if(FHUI::RibbonButton(icon,(std::string(label) + " " ICON_LC_CHEVRON_DOWN).c_str(),any || ImGui::IsPopupOpen(id),tip)) ImGui::OpenPopup(id);
    ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
    ImGui::SetNextWindowPos(ImVec2(a.x,b.y + 2.0f),ImGuiCond_Appearing);
    if(FHBeginRibbonPopup(id))
    {
        FHMenuItems(items);
        FHEndRibbonPopup();
    }
}

// the dynamic models (those of this build): debris flows, landslide runout, coastal waves, the RANS wind; then the
// experimental ones (multi-hazard, gusts) with their flask
static std::vector<FHRibbonItem> FHDynamicModelItems(const std::function<void(const char *)> & open, const std::function<bool(const char *)> & active)
{
    struct Entry { const char * icon; const char * id; const char * label; const char * tip; };
    static const Entry established[] = {
        {ICON_LC_MOUNTAIN,"SimulateDebrisFlow","Debris flow","Debris flows, mudflows, rock avalanches and lahars from a release or an inflow: the dynamic multiphase model (on the GPU when there is one)"},
        {ICON_LC_MOUNTAIN_SNOW,"SimulateLandslideDynamic","Landslide runout","The dynamic runout of the landslides of FastSlide: the cells under a factor of safety fail and run out"},
        {ICON_LC_SHIP,"SimulateCoastalWaves","Coastal waves","Surge, tide and waves running up the coast (dispersive, Boussinesq-type)"},
        {ICON_LC_WIND,"SimulateWindRANS","Wind field (RANS)","The steady wind over terrain and buildings with k-epsilon turbulence: the dynamic mode of FastWind (also fastwind -dynamic)"},
    };
    static const Entry experimental[] = {
        {ICON_LC_FLASK_CONICAL,"ExperimentalMultiHazard","Multi-hazard (experimental)","Rain, landslides, debris flows, wind, trees, boulders, logs and cars in one live model"},
        {ICON_LC_TORNADO,"ExperimentalWindGusts","Wind gusts, LES (experimental)","Gusts with a lattice Boltzmann large-eddy simulation nested in the RANS wind field"},
    };
    std::vector<FHRibbonItem> v;
    for(const Entry & e : established)
        if(GetToolRegistry().Find(e.id)) v.push_back({e.icon,e.label,e.tip,[open,e](){ open(e.id); },active(e.id)});
    bool sep = false;
    for(const Entry & e : experimental)
    {
        if(!GetToolRegistry().Find(e.id)) continue;
        if(!sep && !v.empty()) { v.push_back({"","","",nullptr}); sep = true; }
        v.push_back({e.icon,e.label,e.tip,[open,e](){ open(e.id); },active(e.id)});
    }
    return v;
}

void FHShell::AskOpenData()
{
    for(const std::string & f : FHOpenDataFiles()) m_Window->Command("OpenFile(" + ScriptQuote(f) + ")");
}

// the data to get for an area: what most work needs first (datasets, elevation, climate, weather, stations), then the
// catalogs and services for a specific source
std::vector<FHRibbonItem> FHShell::OnlineDataItems(bool common, bool sources)
{
    const FHAppConfig & cfg = FHGetAppConfig();
    std::vector<FHRibbonItem> v;
    if(common)
    {
        if(cfg.datasets) v.push_back({ICON_LC_CLOUD_DOWNLOAD,"Datasets for an area","Elevation, land use, soils, population, discharge, rainfall and climate data of FastHazard",[this](){ ToggleDrawer(Drawer::Sources); },m_Drawer == Drawer::Sources});
        v.push_back({ICON_LC_MOUNTAIN,"Elevation","The FastFlood elevation model for an area: global elevation with national lidar blended in, optional terrain filter, river enforcement, hydrological cut and fill",[this](){ OpenTool("FastFloodElevation"); },m_Drawer == Drawer::Tool && m_DrawerHelp == "FastFloodElevation"});
        if(cfg.climate) v.push_back({ICON_LC_THERMOMETER,"Climate","The climate of a place (monthly normals, evaporation, aridity), extremes and climate change: wind (12 directions), heat, hail, river discharge, rainfall IDF and design storms",[this](){ ToggleDrawer(Drawer::Climate); },m_Drawer == Drawer::Climate});
        v.push_back({ICON_LC_CLOUD_SUN,"Weather","The forecast of the coming days on the map: rain, wind (moving) and temperature, with a timeline to play it and the forecast of a place",[this](){ m_WeatherOpen = !m_WeatherOpen; },m_WeatherOpen});
        v.push_back({ICON_LC_RADIO_TOWER,"Stations","Measuring stations on the map: rainfall (IDF curves), river discharge (return periods), heat and wind; click a station for its charts",[this](){ m_OpenStationsMenu = true; }});
    }
    if(common && sources) v.push_back({"","","",nullptr});
    if(sources)
    {
        v.push_back({ICON_LC_SATELLITE,"Satellites and catalogs (STAC)","Sentinel-1/2, Landsat, DEMs, ... from Planetary Computer, Earth Search, Copernicus Data Space and your own STAC catalogs",[this](){ OpenOpenData(0); },m_OpenDataOpen && m_OpenDataTab == 0});
        v.push_back({ICON_LC_CLOUD,"AWS open data","The Registry of Open Data on AWS and public S3 buckets",[this](){ OpenOpenData(1); },m_OpenDataOpen && m_OpenDataTab == 1});
        v.push_back({ICON_LC_CLOUD_RAIN,"Raw forecast fields (ECMWF, GFS)","Any field of the latest open forecasts for the area, as maps",[this](){ OpenOpenData(2); },m_OpenDataOpen && m_OpenDataTab == 2});
        v.push_back({ICON_LC_ACTIVITY,"Live sensors","River levels, discharge, groundwater and more: SensorThings, Environment Agency, PEGELONLINE, USGS",[this](){ OpenOpenData(3); },m_OpenDataOpen && m_OpenDataTab == 3});
        v.push_back({ICON_LC_SERVER,"Web services (WMS, WMTS, WFS, ArcGIS)","Map, image and feature services as layers",[this](){ m_ServicesOpen = true; },m_ServicesOpen});
    }
    return v;
}

// the menu of the stations, asked for by an entry of a menu above (OnlineDataItems)
void FHShell::DrawStationsMenuWhenAsked()
{
    if(m_OpenStationsMenu)
    {
        m_OpenStationsMenu = false;
        ImGui::OpenPopup("##stations");
    }
    DrawStationsMenu();
}

std::vector<FHRibbonItem> FHShell::MapToolItems()
{
    std::vector<FHRibbonItem> tools;
    tools.push_back({ICON_LC_SQUARE_DASHED,"Draw area",FHTip("Draw an area on the map (used by the models; again: stop drawing)","drawarea"),[this](){ if(m_MapTool == MapTool::DrawArea) { StopMapTool(); return; } StartMapTool(MapTool::DrawArea); m_DrawTarget.clear(); },m_MapTool == MapTool::DrawArea});
    tools.push_back({ICON_LC_MOUSE_POINTER_2,"Select",FHTip("Select features of vector layers: click, Shift+click to add, drag a box; then their attributes, zoom, a new layer","select"),[this](){ if(m_MapTool == MapTool::Select) StopMapTool(); else StartSelect(); },m_MapTool == MapTool::Select});
    tools.push_back({ICON_LC_RULER,"Measure",FHTip("Measure distances and areas on the map (geodesic, on the ellipsoid)","measure"),[this](){ if(m_MapTool == MapTool::Measure) StopMapTool(); else StartMeasure(false); },m_MapTool == MapTool::Measure});
    tools.push_back({ICON_LC_CHART_SPLINE,"Profile",FHTip("Draw a line on the map for a profile of a layer (elevation, water height, ...) or of the live simulation","profile"),[this](){ StartProfileOfTop(); },m_MapTool == MapTool::Profile});
    tools.push_back({});
    tools.push_back({ICON_LC_BOX,"3D view",FHTip("Tilts the map, or lays it flat again. By hand: drag the map with the right mouse button, or up with two fingers","view3d"),[this](){ Toggle3D(); },m_Window->m_Is3D});
    return tools;
}

std::vector<FHRibbonItem> FHShell::CompareItems()
{
    //compare: the two layers on top (B the upper one) as a swipe, or the runs of a model
    Ref<MapWidget> cmw = m_Window->GetMapWidget();
    bool on = cmw && cmw->m_Compare.active;
    std::vector<FHRibbonItem> ways;
    ways.push_back({ICON_LC_LAYERS_2,"Two layers","The two layers on top: swipe, lens, side by side, or their difference computed live (layer menu: Compare with...); again: stop",[this,on]()
    {
        if(on)
        {
            StopCompare();
            return;
        }
        std::vector<std::string> top;
        std::vector<std::shared_ptr<UILayer>> ls = m_Window->Layers();
        for(int i = (int)(ls.size()) - 1; i >= 0 && top.size() < 2; i--)
        {
            const std::shared_ptr<UILayer> & l = ls[(size_t)(i)];
            if(l && l != m_Window->m_BaseLayer && l->IsActive() && !l->GetName().empty()) top.push_back(l->GetName());
        }
        StartCompare(top.size() > 1? top[1] : std::string(),top.empty()? std::string() : top[0],FHCMP_SWIPE);
    },on && m_Drawer != Drawer::Scenarios});
    ways.push_back({ICON_LC_GIT_COMPARE_ARROWS,"Scenarios","The runs of a model next to each other: with and without a dike, today and 2050. A slider between them, and what it means in numbers",[this]()
    {
        ToggleDrawer(Drawer::Scenarios);
    },m_Drawer == Drawer::Scenarios});
    return ways;
}

// the start of the work, in its order: a project and data, a hazard, the map. What a tab has in full (data, models) is
// here only as its first step, so this tab stays short
void FHShell::DrawRibbonHome()
{
    const FHAppConfig & cfg = FHGetAppConfig();
    FHUI::RibbonGroupBegin();
    {
        const bool saved = !m_Window->m_ProjectFile.empty();
        std::vector<FHRibbonItem> project;
        project.push_back({ICON_LC_FOLDER_KANBAN,"Open a project",FHTip("Open a project (.fhproj): layers, styles, view and scripts","openproject"),[this](){ OpenProjectDialog(2); }});
        project.push_back({ICON_LC_SAVE_ALL,"Save the project",FHTip(saved? ("Save the project " + m_Window->m_ProjectFile).c_str() : "Save the map as a project","saveproject"),[this](){ OpenProjectDialog(1); }});
        project.push_back({"","","",nullptr});
        // a scenario shared on the hazard web tools of fastflood.org (Share there, then its link here): fetched, shown,
        // run here with the data of the program (fhscenariolink.cpp)
        project.push_back({ICON_LC_LINK,"Open a shared simulation","Open a simulation shared on the hazard web tools of fastflood.org: paste its link (or its id), see what it is, and run it here with the global data",[this](){ AskScenarioLink(); }});
        if(cfg.start_page) project.push_back({ICON_LC_HOUSE,"Start page","The first steps, the last session and what was opened recently",[this](){ m_ShowStart = true; }});
        FHRibbonMenu(ICON_LC_FOLDER_KANBAN,"Project","Open or save the map with its layers and styles; the start page","##projectmenu",project);
    }
    if(FHUI::RibbonButton(ICON_LC_FOLDER_OPEN,"Open data",false,FHTip("Open rasters, vectors and tables (any format GDAL reads)","open").c_str())) AskOpenData();
    FHRibbonMenu(ICON_LC_GLOBE,"Get data","Data for an area from the web: elevation, land use, climate, weather, stations, satellites and services","##online",OnlineDataItems(true,true));
    DrawStationsMenuWhenAsked();
    FHUI::RibbonGroupEnd("Start");

    // (on a phone the hazards and the runs have a page of their own, one tap away)
    if((cfg.hazards || cfg.simulation || cfg.runs) && !FHUI::RibbonInPageNow())
    {
        FHUI::RibbonGroupBegin();
        if(cfg.hazards)
        {
            std::vector<FHRibbonItem> hazards;
            for(const CommandLineProgram & prog : GetCommandLinePrograms())
            {
                std::string id = "AutoHazard" + prog.name.substr(prog.name.rfind("Fast",0) == 0? 4 : 0);
                if(GetToolRegistry().Find(id) != nullptr) hazards.push_back({FHHazardIcon(prog.id),FHHazardLabel(prog.name),prog.description,[this,id](){ OpenTool(id); },m_Drawer == Drawer::Tool && m_DrawerHelp == id});
            }
            FHRibbonMenu(ICON_LC_ZAP,"Hazard map","Map a hazard for any area: choose the hazard, draw the area, run. The data is found for you","##hazardmenu",hazards);
        }
        if(cfg.simulation && FHUI::RibbonButton(ICON_LC_WAVES,"Flood live",m_Drawer == Drawer::Simulation,"Dynamic flood simulation, watch the water flow"))
        {
            OpenTool("SimulateFullFlood",true);
        }
        if(cfg.runs) DrawRunsButton();
        FHUI::RibbonGroupEnd("Hazards");
    }

    FHUI::RibbonGroupBegin();
    if(FHUI::RibbonButton(ICON_LC_MAP,"Basemap",false,"Background map"))
    {
        ImGui::OpenPopup("basemap");
    }
    if(FHBeginRibbonPopup("basemap"))
    {
        DrawBaseMapMenu();
        FHEndRibbonPopup();
    }
    if(FHUI::RibbonButton(ICON_LC_SCAN,"Zoom to data",false,FHTip("Show all data on the map","zoomdata").c_str()))
    {
        m_Window->Command("MapZoomToData()");
    }
    if(FHUI::RibbonButton(ICON_LC_IMAGE_DOWN,"Export",false,FHTip("The map as an image or PDF: as on the screen, or a figure for print with axes, color bar and projections of the world","export").c_str()))
    {
        OpenExport();
    }
    FHRibbonMenu(ICON_LC_PENCIL_RULER,"Map tools","Draw an area, select features, measure, profiles","##maptools",MapToolItems());
    FHRibbonMenu(ICON_LC_COLUMNS_2,"Compare","Compare two layers, or the runs of a model as scenarios","##compare",CompareItems());
    FHUI::RibbonGroupEnd("Map");

    //the groups of the modules
    for(const FHModule & m : FHModules())
    {
        if(m.home)
        {
            ImGui::PushID(m.id.c_str());
            FHUI::RibbonGroupBegin();
            m.home();
            FHUI::RibbonGroupEnd(m.home_group.empty()? m.id.c_str() : m.home_group.c_str());
            ImGui::PopID();
        }
    }
    // (Layers, Settings and Help: always there, in the top row, DrawRibbonRight)
}

void FHShell::DrawRunsButton()
{
    const size_t running = RunningCount();
    const std::string label = running > 0? "Runs (" + std::to_string(running) + ")" : "Runs";
    if(FHUI::RibbonButton(ICON_LC_LIST_CHECKS,label.c_str(),m_Drawer == Drawer::Runs,"Tools and models that run or ran: progress, log and results"))
    {
        ToggleDrawer(Drawer::Runs);
    }
}

size_t FHShell::RunningCount() const
{
    size_t n = m_Sim && m_Sim->Active()? 1 : 0;
    for(const auto & r : GetToolRunManager().Runs()) if(r->State() == ToolRunState::Running) n++;
    return n;
}

void FHShell::ToggleDrawer(Drawer d)
{
    ShowDrawer(m_Drawer == d? Drawer::None : d);
}

void FHShell::Toggle3D()
{
    m_Window->Set3D(!m_Window->m_Is3D,true);
}

void FHShell::ToggleDocs()
{
    if(m_ShowDocs) m_ShowDocs = false;
    else OpenDoc(m_DocKey.empty()? "topic:getting-started" : m_DocKey);
}

void FHShell::DrawRibbonModels()
{
    FHUI::RibbonGroupBegin();
    for(const CommandLineProgram & p : GetCommandLinePrograms())
    {
        std::string id = "AutoHazard" + p.name.substr(p.name.rfind("Fast",0) == 0? 4 : 0);
        const ToolInfo * t = GetToolRegistry().Find(id);
        if(t == nullptr)
        {
            continue;
        }
        std::string label = FHHazardLabel(p.name);
        ImTextureID img = FHUI::HazardImage(p.id);
        bool active = m_Drawer == Drawer::Tool && m_Form && m_Form->tool.id == id;
        bool clicked = img != 0? FHUI::RibbonImageButton(img,label.c_str(),active,p.description.c_str()) : FHUI::RibbonButton(FHCategoryIcon(p.category),label.c_str(),active,p.description.c_str());
        if(clicked)
        {
            OpenTool(id);
        }
    }
    FHUI::RibbonGroupEnd("Hazard maps");

    FHUI::RibbonGroupBegin();
    if(FHGetAppConfig().simulation && FHUI::RibbonButton(ICON_LC_WAVES,"Flood live",m_Drawer == Drawer::Simulation,"Dynamic flood simulation, watch the water flow over time"))
    {
        OpenTool("SimulateFullFlood",true);
    }
    // the other dynamic models: their own buttons here, the experimental ones in a menu with a flask
    if(FHGetAppConfig().simulation)
    {
        auto open = [this](const char * id){ OpenTool(id); };
        auto act = [this](const char * id){ return m_Drawer == Drawer::Tool && m_DrawerHelp == id; };
        std::vector<FHRibbonItem> dyn = FHDynamicModelItems(open,act), exper;
        bool past = false;
        for(const FHRibbonItem & it : dyn)
        {
            if(it.label.empty()) { past = true; continue; }
            if(past) { exper.push_back(it); continue; }
            if(FHUI::RibbonButton(it.icon,it.label.c_str(),it.active,it.tip.c_str())) it.act();
        }
        if(!exper.empty()) FHRibbonMenu(ICON_LC_FLASK_CONICAL,"Experimental","Experimental dynamic models: the multi-hazard model and the gusts (their names and results may still change)","##experimentalmodels",exper);
    }
    FHUI::RibbonGroupEnd("Live simulations");

    FHUI::RibbonGroupBegin();
    if(FHUI::RibbonButton(ICON_LC_SLIDERS_HORIZONTAL,"Own data",false,"Your own elevation model, rainfall and boundary conditions, and any option of the model"))
    {
        ImGui::OpenPopup("allopts");
    }
    if(FHBeginRibbonPopup("allopts"))
    {
        for(const CommandLineProgram & p : GetCommandLinePrograms())
        {
            // the names of the hazards as on their buttons, with the program
            std::string item = FHHazardLabel(p.name) + "   (" + p.name + ")";
            if(ImGui::MenuItem(item.c_str()))
            {
                //the hazard form on its custom tab (the full tool when the model has no automatic hazard)
                OpenTool("Run" + p.name);
            }
            if(ImGui::IsItemHovered()) FHUI::ShowTooltip(p.description);
        }
        FHEndRibbonPopup();
    }
    if(FHUI::RibbonButton(ICON_LC_SHIELD,"Adaptation",m_Drawer == Drawer::Adaptation,"Measures (levees, retention, green roofs, forest, ...) on the map, used by the next runs; with indicative costs"))
    {
        ToggleDrawer(Drawer::Adaptation);
        if(m_Form)
        {
            std::string hz = FHHazardOfTool(m_Form->tool.id);
            if(!hz.empty()) SetAdaptationHazard(hz);
        }
    }
    if(FHUI::RibbonButton(ICON_LC_BRIDGE,"Structures",m_Drawer == Drawer::Structures,"Levees, walls, buildings, bridges and 3D objects: the models flow around them, and their loads from the results"))
    {
        ToggleDrawer(Drawer::Structures);
    }
    // the programs of the hazard models: not where programs can not be started, the browser
    if(fhplatform::Caps().run_programs && FHUI::RibbonButton(ICON_LC_SETTINGS_2,"Model setup",false,"Folder of the model programs, folder for runs, cores"))
    {
        OpenTool("SetHazardSettings");
    }
    FHUI::RibbonGroupEnd("Set up yourself");

    const FHAppConfig & cfg = FHGetAppConfig();
    FHUI::RibbonGroupBegin();
    if(cfg.runs && !FHUI::RibbonInPageNow()) DrawRunsButton();
    if(cfg.simulation && FHUI::RibbonButton(ICON_LC_HISTORY,"History",m_ArchiveOpen,"Play back a saved simulation history (Save history in the panel of a simulation)"))
    {
        openFileDialogThen({{"json","Simulation history (history.json)"},{"*","All files"}},false,[this](const std::vector<std::string> & f)
        {
            m_Window->Command("SimulationHistoryOpen(" + ScriptQuote(f[0]) + ")");
        });
    }
    if((cfg.hazards || cfg.simulation) && FHUI::RibbonButton(ICON_LC_BRIEFCASE,"Portfolio",m_PortfolioOpen,"Hazard and damage for a list of addresses or assets, kept as portfolio projects to return to"))
    {
        m_PortfolioOpen = !m_PortfolioOpen;
    }
    FHUI::RibbonGroupEnd("Results");
}

void FHShell::DrawRibbonTools()
{
    float s = FHUI::Scale();
    //categories (first level), the most used first
    std::vector<std::string> cats;
    std::map<std::string,int> counts;
    for(const ToolInfo * t : GetToolRegistry().All())
    {
        std::string top = t->category.substr(0,t->category.find('/'));
        if(top.empty()) top = "Other";
        if(counts[top]++ == 0)
        {
            cats.push_back(top);
        }
    }
    std::sort(cats.begin(),cats.end(),[&](const std::string & a, const std::string & b){ return counts[a] > counts[b]; });
    // (on a phone the search is at the top of its menu, for everything)
    if(!FHUI::RibbonInPageNow())
    {
    FHUI::RibbonGroupBegin();
    ImGui::BeginGroup();
    ImGui::Dummy(ImVec2(1,4.0f * s));
    bool typed = FHUI::SearchField("##toolsearch",m_ToolSearch,"Find a tool",220.0f * s);
    if(m_RibbonOpen && ImGui::IsItemActivated())
    {
        // the ribbon is over the panels: the search goes on in the list of tools, the ribbon out of its way
        m_ToolCategory.clear();
        m_FocusToolSearch = true;
        m_RibbonOpen = false;
        ShowDrawer(Drawer::ToolList);
    }else if(typed)
    {
        m_ToolCategory.clear();
        m_DrawerKeepFocus = m_Drawer != Drawer::ToolList;
        ShowDrawer(Drawer::ToolList);
    }
    //Enter: the list of the tools found again (it was closed, or a tool was opened), and when it shows, the best tool
    if(ImGui::IsItemDeactivated() && (ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter)))
    {
        std::vector<const ToolInfo *> found = m_ToolSearch.empty()? std::vector<const ToolInfo *>() : GetToolRegistry().Search(m_ToolSearch);
        if(m_Drawer == Drawer::ToolList && m_ToolCategory.empty() && !found.empty())
        {
            OpenTool(found[0]->id);
        }else
        {
            m_ToolCategory.clear();
            ShowDrawer(Drawer::ToolList);
        }
    }
    FHUI::Tooltip("Type to find a tool; Enter shows the list again, Enter once more opens the first tool");
    ImGui::PushFont(FHUI::Font(FHUI::FontSmall));
    ImGui::TextDisabled("%d tools", (int)GetToolRegistry().All().size());
    ImGui::PopFont();
    ImGui::EndGroup();
    ImGui::SameLine(0,8.0f * s);
    FHUI::RibbonGroupEnd("Search");
    }
    FHUI::RibbonGroupBegin();
    {
        auto tool = [this](const char * id){ return [this, id](){ OpenTool(id); }; };
        auto act = [this](const char * id){ return m_Drawer == Drawer::Tool && m_DrawerHelp == id; };
        std::vector<FHRibbonItem> rv;
        rv.push_back({ICON_LC_GLOBE,"Warp / reproject","Reproject/warp a raster or vector layer to another CRS or grid",[this](){ OpenGeoToolModal(0); }});
        rv.push_back({ICON_LC_SCISSORS,"Clip","Clip/cut a raster or vector layer to a region or map view",[this](){ OpenGeoToolModal(1); }});
        rv.push_back({ICON_LC_SCALING,"Resample","Resample a raster layer to a finer or coarser grid",[this](){ OpenGeoToolModal(2); }});
        rv.push_back({ICON_LC_GRID_3X3,"Rasterize","Rasterize a vector layer onto a target raster grid",[this](){ OpenGeoToolModal(3); }});
        rv.push_back({"","","",nullptr});
        rv.push_back({ICON_LC_TABLE,"Values from a class table","Land use classes to roughness (or any classes or ranges to values) through a table",tool("ReclassifyByTable"),act("ReclassifyByTable")});
        rv.push_back({ICON_LC_TAGS,"Names of classes","Names of the classes of a map, shown under the mouse",tool("SetClassNames"),act("SetClassNames")});
        rv.push_back({ICON_LC_LAYERS,"Cloud optimized GeoTIFF","One COG of many rasters, of any size",tool("CreateCOG"),act("CreateCOG")});
        rv.push_back({ICON_LC_MAP,"PMTiles (vector or raster)","Tiles for web maps",tool("CreatePMTiles"),act("CreatePMTiles")});
        FHRibbonMenu(ICON_LC_GLOBE,"Raster & vector","Warp, clip, resample, rasterize, class tables, COG and PMTiles","##rastervector",rv);
        std::vector<FHRibbonItem> tr;
        tr.push_back({ICON_LC_WAVES,"Burn streams","Streams cut into the elevation (your lines or the global rivers), falling monotonically",tool("BurnStreams"),act("BurnStreams")});
        tr.push_back({ICON_LC_BUILDING,"Raise buildings","Buildings raised in the elevation (footprints with heights, or gridded building heights)",tool("RaiseBuildings"),act("RaiseBuildings")});
        tr.push_back({ICON_LC_EYE,"Viewshed","What can be seen from observers",tool("Viewshed"),act("Viewshed")});
        tr.push_back({ICON_LC_SUN,"Sky view factor and openness","The visible part of the sky, positive and negative openness",tool("SkyViewFactor"),act("SkyViewFactor")});
        tr.push_back({ICON_LC_CLOUD_RAIN,"Design storm (Chicago)","A design storm from the rainfall statistics of a place, or your own IDF parameters",tool("DesignStorm"),act("DesignStorm")});
        FHRibbonMenu(ICON_LC_MOUNTAIN,"Terrain","Conditioning of elevation models, visibility and design storms","##terrainmenu",tr);
        std::vector<FHRibbonItem> nw;
        nw.push_back({ICON_LC_ROUTE,"Fastest route","The fastest route over roads, around roads a hazard blocks",tool("Route"),act("Route")});
        nw.push_back({ICON_LC_TIMER,"Travel time (service areas)","The time from origins (hospitals, fire stations) to every road",tool("TravelTime"),act("TravelTime")});
        nw.push_back({ICON_LC_SIREN,"Evacuation to shelters","Every person or building to the nearest reachable shelter, with the route and the time",tool("Evacuation"),act("Evacuation")});
        FHRibbonMenu(ICON_LC_ROUTE,"Networks","Routes, travel times and evacuation over roads","##networks",nw);
        std::vector<FHRibbonItem> stt;
        stt.push_back({ICON_LC_CHART_COLUMN,"Statistics","Statistics and a histogram of a map or of an attribute of shapes",tool("Statistics"),act("Statistics")});
        stt.push_back({ICON_LC_CHART_SCATTER,"Correlation","Two maps or attributes compared: correlation, regression, RMSE, bias, Nash-Sutcliffe",tool("Correlation"),act("Correlation")});
        stt.push_back({ICON_LC_LAYOUT_GRID,"Zonal statistics","Statistics of a map per zone (a zone map or polygons)",tool("ZonalStatistics"),act("ZonalStatistics")});
        stt.push_back({ICON_LC_SIGMA,"Rescale","Standardize or rescale a map: z-score, min-max, percentiles, percentile rank",tool("Standardize"),act("Standardize")});
        stt.push_back({ICON_LC_SPLINE,"Interpolate","Interpolate points, lines or grid cells to a grid; fill missing values",tool("Interpolate"),act("Interpolate")});
        stt.push_back({"","","",nullptr});
        stt.push_back({ICON_LC_TARGET,"Calibrate a model","The parameters of a tool or model that fit observations best",tool("Calibrate"),act("Calibrate")});
        FHRibbonMenu(ICON_LC_CHART_COLUMN,"Statistics","Statistics, correlation, zonal statistics, rescaling, interpolation and calibration","##statsmenu",stt);
        std::vector<FHRibbonItem> ml;
        ml.push_back({ICON_LC_BRAIN,"Train a model","Random forest, boosted trees, logistic/linear regression or a neural network on maps, with spatial cross validation",tool("TrainModel"),act("TrainModel")});
        ml.push_back({ICON_LC_SPARKLES,"Predict with a model","A map from a trained model",tool("PredictModel"),act("PredictModel")});
        ml.push_back({ICON_LC_CPU,"Deep learning (PyTorch)","U-Net and other networks with the Python and PyTorch of this computer",tool("TorchTrain"),act("TorchTrain")});
        FHRibbonMenu(ICON_LC_BRAIN,"Machine learning","Learn values, susceptibility or classes from maps","##mlmenu",ml);
    }
    FHUI::RibbonGroupEnd("Common tools");
    FHUI::RibbonGroupBegin();
    if(FHUI::RibbonButton(ICON_LC_WRENCH,"All tools",m_Drawer == Drawer::ToolList && m_ToolCategory.empty(),"Every tool in a list, by category; the pinned and recent ones first"))
    {
        m_ToolCategory.clear();
        m_ToolSearch.clear();
        ToggleDrawer(Drawer::ToolList);
    }
    // the categories by name, without those that say the same as a menu of the common tools or as the Models tab, and
    // without the ones that say nothing (they are in the list of all tools)
    {
        static const std::set<std::string> elsewhere = {"Terrain","Statistics","Tools","Script","Geo","Other","Hazard","AutoHazard","Hazard models","Experimental"};
        cats.erase(std::remove_if(cats.begin(),cats.end(),[](const std::string & cat){ return elsewhere.count(cat) > 0; }),cats.end());
    }
    //in the ribbon as many categories as fit (at least one; the others are in the list of tools), in the "More" menu all
    //of them, five per row. (The width comes from the ribbon, not from the cursor: measured outside the window or in a
    //menu that is still small, the cursor gave all categories or none, and the ribbon flipped between the two.)
    bool in_menu = FHUI::RibbonInMenuNow();
    float avail = FHUI::RibbonGroupAvail();
    float used = 0.0f;
    int shown = 0;
    for(const std::string & cat : cats)
    {
        if(!in_menu && shown > 0 && used > avail - 140.0f * s)
        {
            break;
        }
        if(in_menu && shown > 0 && shown % 5 == 0)
        {
            ImGui::NewLine();
        }
        float x0 = ImGui::GetCursorPosX();
        bool active = m_Drawer == Drawer::ToolList && m_ToolCategory == cat;
        if(FHUI::RibbonButton(FHCategoryIcon(cat),cat.c_str(),active,(std::to_string(counts[cat]) + " tools").c_str()))
        {
            ShowToolCategory(cat);
        }
        used += std::max(0.0f,ImGui::GetCursorPosX() - x0);
        shown++;
    }
    FHUI::RibbonGroupEnd("By category");
}

void FHShell::DrawRibbonData()
{
    FHUI::RibbonGroupBegin();
    if(FHUI::RibbonButton(ICON_LC_FOLDER_OPEN,"Open data",false,FHTip("Open rasters, vectors, images, tile archives and tables","open").c_str())) AskOpenData();
    if(FHUI::RibbonButton(ICON_LC_FOLDER,"Files",m_Drawer == Drawer::Files,"Browse folders and files on disk, open data/scripts, set script working directory"))
    {
        ToggleDrawer(Drawer::Files);
    }
    if(FHUI::RibbonButton(ICON_LC_DATABASE,"Loaded data",m_Drawer == Drawer::Catalog,FHTip("All data of this session: show, inspect, save in any format","catalog").c_str()))
    {
        ToggleDrawer(Drawer::Catalog);
    }
    FHUI::RibbonGroupEnd("Your data");
    FHUI::RibbonGroupBegin();
    for(const FHRibbonItem & it : OnlineDataItems(true,false))
    {
        if(FHUI::RibbonButton(it.icon,it.label.c_str(),it.active,it.tip.c_str())) it.act();
    }
    FHRibbonMenu(ICON_LC_GLOBE,"More sources","Satellites, open data catalogs, forecast fields, live sensors and web services","##moresources",OnlineDataItems(false,true));
    DrawStationsMenuWhenAsked();
    FHUI::RibbonGroupEnd("From the web, for an area");
    // new data from scratch, with the system, extent and cells of other data, the map view or an area dragged on the map
    FHUI::RibbonGroupBegin();
    if(FHUI::RibbonButton(ICON_LC_GRID_3X3,"Raster",false,"Create a raster: a grid of cells with one value, to edit or use as an input"))
    {
        OpenCreateData(0);
    }
    if(FHUI::RibbonButton(ICON_LC_PEN_TOOL,"Vector",false,"Create a vector layer of points, lines or polygons with attributes, to draw in"))
    {
        OpenCreateData(1);
    }
    if(FHUI::RibbonButton(ICON_LC_BOX,"3D field",false,"Create a 3D field: values on levels above the ground or at heights, shown in the 3D view"))
    {
        OpenCreateData(2);
    }
    FHUI::RibbonGroupEnd("New, empty");
    // what can be done with the data selected in the panel of the loaded data: only while something is selected there
    if(m_SelectedData.empty()) return;
    FHUI::RibbonGroupBegin();
    if(FHUI::RibbonButton(ICON_LC_SAVE,"Save",false,"Save the selected data in a file (any format)",!m_SelectedData.empty()))
    {
        SaveData(m_SelectedData);
    }
    if(FHUI::RibbonButton(ICON_LC_MAP_PIN,"Show on map",false,"Show the selected data as a layer",!m_SelectedData.empty()))
    {
        m_Window->Command("MapShow(" + ScriptQuote(m_SelectedData) + ")");
    }
    if(FHUI::RibbonButton(ICON_LC_TRASH_2,"Remove",false,"Remove the selected data from the session (asks first: data without a file is gone)",!m_SelectedData.empty()))
    {
        ImGui::OpenPopup("Remove the data?##ribbon");
    }
    FHUI::CenterNextWindow();
    if(ImGui::BeginPopupModal("Remove the data?##ribbon",nullptr,ImGuiWindowFlags_AlwaysAutoResize))
    {
        float s = FHUI::Scale();
        std::shared_ptr<DataItem> di = GetDataCatalog().Find(m_SelectedData);
        bool file = di && !di->Source().empty();
        ImGui::PushTextWrapPos(380.0f * s);
        ImGui::TextUnformatted(("Remove " + m_SelectedData + " from the data of this session?").c_str());
        ImGui::TextColored(FHUI::Colors().text_secondary,"%s",file? "Its file stays: it can be opened again." : "It has no file: save it first to keep it.");
        ImGui::PopTextWrapPos();
        ImGui::Spacing();
        if(FHUI::PrimaryButton("Remove",ImVec2(120.0f * s,0)))
        {
            m_Window->Command("DataRemove(" + ScriptQuote(m_SelectedData) + ")");
            m_SelectedData.clear();
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if(FHUI::SecondaryButton("Cancel",ImVec2(120.0f * s,0)) || ImGui::IsKeyPressed(ImGuiKey_Escape,false)) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    FHUI::RibbonGroupEnd("Selected");
}

void FHShell::DrawRibbonReference()
{
    FHUI::RibbonGroupBegin();
    if(FHUI::RibbonButton(ICON_LC_SQUARE_FUNCTION,"Functions",m_Drawer == Drawer::Reference && m_RefKind == "functions","Every function of the scripting language"))
    {
        m_RefKind = "functions";
        m_RefDetail.clear();
        ShowDrawer(Drawer::Reference);
    }
    if(FHUI::RibbonButton(ICON_LC_BRACES,"Types",m_Drawer == Drawer::Reference && m_RefKind == "types","The types of data (Map, Shapes, Table, Region, ...)"))
    {
        m_RefKind = "types";
        m_RefDetail.clear();
        ShowDrawer(Drawer::Reference);
    }
    if(FHUI::RibbonButton(ICON_LC_WRENCH,"Tool functions",m_Drawer == Drawer::Reference && m_RefKind == "tools","Every tool with its parameters"))
    {
        m_RefKind = "tools";
        m_RefDetail.clear();
        ShowDrawer(Drawer::Reference);
    }
    if(FHUI::RibbonButton(ICON_LC_FILE_CODE,"Example",false,"An example script with the main functions"))
    {
        OpenScript("",std::string("// FastHazard script example\n")
                   + "// Every tool is a function: ToolSearch(\"flood\") lists them, ToolHelp(\"AutoHazardFlood\") explains one.\n"
                   + "void main()\n{\n"
                   + "    // the area of the map view, in longitude and latitude\n"
                   + "    Region area = MapView();\n"
                   + "    Print(\"Map view: \" + area.XMin() + \", \" + area.YMin());\n\n"
                   + "    // tools for floods\n"
                   + "    array<string>@ tools = ToolSearch(\"flood\");\n"
                   + "    for(uint i = 0; i < tools.length(); i++)\n    {\n        Print(tools[i]);\n    }\n\n"
                   + "    // automatic flood hazard for the area (runs the FastFlood model, adds the results)\n"
                   + "    // Map@ wh = AutoHazardFlood(area, \"flashflood\", 100.0, \"medium\");\n"
                   + "    // DataAdd(\"water height\", wh, \"Results\");\n"
                   + "    // MapShow(\"water height\");\n"
                   + "}\n");
        SelectTab("Script");
    }
    FHUI::RibbonGroupEnd("Learn");
}

void FHShell::DrawRibbonScript()
{
    EditorTab * tab = ActiveEditor();
    FHUI::RibbonGroupBegin();
    if(FHUI::RibbonButton(ICON_LC_FILE_PLUS,"New"))
    {
        OpenScript("");
    }
    if(FHUI::RibbonButton(ICON_LC_FOLDER_OPEN,"Open"))
    {
        openFileDialogThen({{"as","AngelScript"},{"txt","Text"},{"*","All files"}},false,[this](const std::vector<std::string> & res)
        {
            OpenScript(res[0]);
        });
    }
    //the example scripts (data/examples/scripts/<category>/*.as, with example data in data/examples/data): a submenu per
    //category, each script opened in the editor with the working folder set to its folder so its file names work; the
    //scripts are plain files too (the last item opens their folder), and run without a window with fhscript
    if(FHUI::RibbonButton(ICON_LC_BOOK_OPEN,"Examples",false,"Example scripts by category: terrain, hydrology, flood models (live FlowDynamic, rapid FastFlood), statistics, classification, machine learning, data downloads, hazard models, animation"))
    {
        ImGui::OpenPopup("##examples");
    }
    if(FHBeginRibbonPopup("##examples"))
    {
        std::string dir = FHUI::DataFolder().empty()? std::string() : (std::filesystem::path(FHUI::DataFolder()) / "examples" / "scripts").string();
        //the first comment line of a script: what it does
        auto about_of = [](const std::filesystem::path & p)
        {
            std::ifstream f(p);
            std::string line, about;
            while(std::getline(f,line))
            {
                if(line.rfind("//",0) == 0)
                {
                    about = line.substr(2);
                    while(!about.empty() && (about[0] == ' ' || about[0] == '/')) about.erase(0,1);
                    if(!about.empty() && about.back() == '\r') about.pop_back();
                    break;
                }
            }
            return about;
        };
        //the scripts of a folder, sorted (path, first comment line)
        auto scripts_in = [&about_of](const std::filesystem::path & d)
        {
            std::vector<std::pair<std::string,std::string>> items;
            std::error_code ec;
            for(const auto & e : std::filesystem::directory_iterator(d,ec))
            {
                if(e.is_regular_file(ec) && e.path().extension() == ".as")
                {
                    items.push_back({e.path().string(),about_of(e.path())});
                }
            }
            std::sort(items.begin(),items.end());
            return items;
        };
        auto item = [this](const std::pair<std::string,std::string> & it)
        {
            // the number in front of the name only sorts the scripts
            std::string name = std::filesystem::path(it.first).stem().string();
            size_t us = name.find('_');
            if(us != std::string::npos && us > 0 && std::all_of(name.begin(),name.begin() + (long)(us),[](char c){ return c >= '0' && c <= '9'; }))
            {
                name = name.substr(us + 1);
            }
            std::replace(name.begin(),name.end(),'_',' ');
            if(ImGui::MenuItem(name.c_str()))
            {
                OpenScript(it.first);
                if(GetUIScriptHost().set_working_dir)
                {
                    GetUIScriptHost().set_working_dir(std::filesystem::path(it.first).parent_path().string());
                }
            }
            if(!it.second.empty() && ImGui::IsItemHovered())
            {
                FHUI::ShowTooltip(it.second);
            }
        };
        std::error_code ec;
        if(dir.empty() || !std::filesystem::is_directory(dir,ec))
        {
            ImGui::TextUnformatted("No example scripts found (data/examples/scripts)");
        }else
        {
            std::vector<std::filesystem::path> cats;
            for(const auto & e : std::filesystem::directory_iterator(dir,ec))
            {
                if(e.is_directory(ec)) cats.push_back(e.path());
            }
            std::sort(cats.begin(),cats.end());
            //a fixed order for the known categories (from simple to specialised), the others after them
            const std::vector<std::string> order = {"Basics","Terrain","Hydrology","Flood models","Hazard models","Dynamic models","Vectors","Statistics","Imagery and classification","Machine learning","Data and downloads","Animation"};
            std::stable_sort(cats.begin(),cats.end(),[&order](const std::filesystem::path & a, const std::filesystem::path & b)
            {
                auto ia = std::find(order.begin(),order.end(),a.filename().string()), ib = std::find(order.begin(),order.end(),b.filename().string());
                return ia < ib;
            });
            for(const std::filesystem::path & c : cats)
            {
                std::vector<std::pair<std::string,std::string>> items = scripts_in(c);
                if(items.empty()) continue;
                if(ImGui::BeginMenu(c.filename().string().c_str()))
                {
                    for(const auto & it : items) item(it);
                    ImGui::EndMenu();
                }
            }
            //scripts directly in the folder (your own, for example)
            for(const auto & it : scripts_in(dir)) item(it);
            ImGui::Separator();
            if(fhplatform::Caps().real_files && ImGui::MenuItem("Open the folder of the examples"))
            {
                m_Window->Command("RevealInExplorer(" + ScriptQuote(dir) + ")");
            }
        }
        FHEndRibbonPopup();
    }
    if(FHUI::RibbonButton(ICON_LC_SAVE,"Save",false,FHTip("Save the script","save").c_str(),tab != nullptr))
    {
        SaveActiveScript(false);
    }
    if(FHUI::RibbonButton(ICON_LC_SAVE_ALL,"Save as",false,nullptr,tab != nullptr))
    {
        SaveActiveScript(true);
    }
    if(FHUI::RibbonButton(ICON_LC_WAND_SPARKLES,"Format",false,FHTip("Indent the script","format").c_str(),tab != nullptr))
    {
        FormatActiveScript();
    }
    FHUI::RibbonGroupEnd("File");
    FHUI::RibbonGroupBegin();
    if(FHUI::RibbonButton(ICON_LC_PLAY,"Run",false,"Run the script (F5)",tab != nullptr))
    {
        RunActiveScript();
    }
    if(FHUI::RibbonButton(ICON_LC_TERMINAL,"Console",m_Drawer == Drawer::Console))
    {
        ToggleDrawer(Drawer::Console);
    }
    if(FHUI::RibbonButton(ICON_LC_FOLDER,"Files",m_Drawer == Drawer::Files,"Browse files and set script working directory"))
    {
        ToggleDrawer(Drawer::Files);
    }
    FHUI::RibbonGroupEnd("Run");
    FHUI::RibbonGroupBegin();
    if(FHUI::RibbonButton(ICON_LC_PANEL_RIGHT,"Editor",m_ShowEditor,"Show or hide the editor"))
    {
        m_ShowEditor = !m_ShowEditor;
        if(m_ShowEditor && m_EditorTabs.empty())
        {
            OpenScript("");
        }
    }
    FHUI::RibbonGroupEnd("View");
    if(FHGetAppConfig().reference) DrawRibbonReference();
}

// --- status bar ---------------------------------------------------------------------------------------------------------

// the coordinate system of the map, and the one the coordinates of the cursor are also shown in ("##statuscrs")
void FHShell::DrawCrsPopup()
{
    const FHUI::Palette & c = FHUI::Colors();
    float s = FHUI::Scale();
    FHUI::CapNextWindow(0.96f);
    if(ImGui::BeginPopup("##statuscrs"))
    {
        //the system of the map itself
        ImGui::PushFont(FHUI::Font(FHUI::FontBold));
        ImGui::TextUnformatted("Coordinate system of the map");
        ImGui::PopFont();
        ImGui::TextColored(c.text_secondary,"Layers, background maps and web layers are reprojected to it");
        {
            double vlon0 = NAN, vlat0 = NAN;
            ViewCenter(vlon0,vlat0);
            if(m_MapCrsEdit.empty()) m_MapCrsEdit = m_Window->m_MapCrs;
            FHCrsPicker("##mapcrs",m_MapCrsEdit,vlon0,vlat0,300.0f * s);
            ImGui::SameLine();
            if(FHUI::PrimaryButton("Apply") && !m_MapCrsEdit.empty())
            {
                m_Window->Command("MapSetCrs(" + ScriptQuote(m_MapCrsEdit) + ")");
            }
            if(ImGui::SmallButton("Web mercator (EPSG:3857)"))
            {
                m_MapCrsEdit = "EPSG:3857";
                m_Window->Command("MapSetCrs(\"EPSG:3857\")");
            }
            ImGui::SameLine();
            if(ImGui::SmallButton("Of the selected layer"))
            {
                // the system of the top raster or vector layer that is not a web layer
                std::vector<std::shared_ptr<UILayer>> ls = m_Window->Layers();
                for(size_t i = ls.size(); i > 0; i--)
                {
                    MapGeoLayer * g = dynamic_cast<MapGeoLayer *>(ls[i - 1].get());
                    if(g == nullptr || ls[i - 1] == m_Window->m_BaseLayer || ls[i - 1]->GetTypeName() == "webrasterlayer" || ls[i - 1]->GetTypeName().find("tile") != std::string::npos) continue;
                    GeoProjection p = g->GetProjection();
                    std::string w = p.GetWKT();
                    if(IsGenericCRSName(w)) continue;
                    m_MapCrsEdit = w;
                    m_Window->Command("MapSetCrs(" + ScriptQuote(w) + ")");
                    break;
                }
            }
        }
        ImGui::Separator();
        ImGui::TextUnformatted("Coordinates of the cursor also in:");
        double vlon = NAN, vlat = NAN;
        ViewCenter(vlon,vlat);
        FHCrsPicker("##scrs",m_StatusCrs,vlon,vlat,360.0f * s);
        if(!m_StatusCrsName.empty())
        {
            ImGui::TextColored(c.text_secondary,"%s",m_StatusCrsName.c_str());
        }
        if(ImGui::SmallButton("None"))
        {
            m_StatusCrs.clear();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}

void FHShell::DrawStatusBar()
{
    const FHUI::Palette & c = FHUI::Colors();
    ImGuiIO & io = ImGui::GetIO();
    float s = FHUI::Scale();
    ImGui::SetNextWindowPos(ImVec2(0,io.DisplaySize.y - m_StatusHeight));
    ImGui::SetNextWindowSize(ImVec2(io.DisplaySize.x,m_StatusHeight));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(12.0f * s,0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding,0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize,0.0f);
    ImGui::PushStyleColor(ImGuiCol_WindowBg,c.background);
    ImGui::Begin("##status",nullptr,ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus);
    ImGui::PushFont(FHUI::Font(FHUI::FontSmall));
    float ty = (m_StatusHeight - ImGui::GetFontSize()) * 0.5f;
    // the right of the bar (the running tasks and the bell) is kept free: the items at the left are shown while they fit
    const size_t running = RunningCount();
    std::string running_text = running == 0? std::string() : std::to_string(running) + (running == 1? " task running" : " tasks running");
    float bell_w = ImGui::CalcTextSize(ICON_LC_BELL " 00").x;
    float reserved = bell_w + 14.0f * s + (running > 0? ImGui::CalcTextSize(running_text.c_str()).x + ImGui::GetFontSize() + 40.0f * s : 0.0f);
    float left_limit = io.DisplaySize.x - reserved - 16.0f * s;
    auto fits = [&](float w) { return ImGui::GetItemRectMax().x + 24.0f * s + w <= left_limit; };
    ImGui::SetCursorPos(ImVec2(12.0f * s,ty));
    char buf[128];
    std::snprintf(buf,sizeof(buf),"%s  %.5f%s  %.5f%s",ICON_LC_CROSSHAIR,std::fabs(m_CursorLat),m_CursorLat >= 0? "\xC2\xB0N" : "\xC2\xB0S",std::fabs(m_CursorLon),m_CursorLon >= 0? "\xC2\xB0""E" : "\xC2\xB0W");
    ImGui::TextColored(c.text_secondary,"%s",buf);
    ImGui::SameLine(0,24.0f * s);
    //the cursor in another coordinate system (chosen with a click on the name of the system of the map)
    if(!m_StatusCrs.empty() && m_CursorOnMap)
    {
        if(m_StatusCrsFor != m_StatusCrs)
        {
            m_StatusCrsFor = m_StatusCrs;
            GeoProjection to = GeoProjection::FromUserInput(m_StatusCrs);
            m_StatusTr = GeoCoordTransformer::GetCoordTransformerSP(GeoProjection::GetFromEPSG(4326),to);
            m_StatusCrsName = FHCrsName(m_StatusCrs);
        }
        double x = m_CursorLon, y = m_CursorLat;
        if(m_StatusTr && m_StatusTr->Transform(1,&x,&y) >= 0 && std::isfinite(x) && std::isfinite(y))
        {
            ImGui::SameLine(0,16.0f * s);
            ImGui::TextColored(c.text_secondary,"%s  %.2f  %.2f",m_StatusCrs.c_str(),x,y);
        }
    }
    std::string crs = m_Window->GetMapWidget()->GetProjection().GetName();
    std::string crs_text = std::string(ICON_LC_GLOBE) + "  " + (crs.empty()? std::string("WGS 84") : crs);
    bool crs_shown = fits(ImGui::CalcTextSize(crs_text.c_str()).x);
    if(crs_shown)
    {
        ImGui::SameLine(0,24.0f * s);
        ImGui::TextColored(c.text_secondary,"%s",crs_text.c_str());
    }
    if(crs_shown && ImGui::IsItemHovered())
    {
        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        FHUI::ShowTooltip("Show the coordinates of the cursor in another coordinate system");
    }
    if(crs_shown && ImGui::IsItemClicked())
    {
        ImGui::OpenPopup("##statuscrs");
    }
    DrawCrsPopup();

    //problems of the session (errors red, warnings orange; click: the issues window)
    {
        int ne = 0, nw = 0;
        FHIssues::Get().Unseen(ne,nw);
        size_t total = FHIssues::Get().List().size();
        std::string t = ne + nw > 0? std::to_string(ne + nw) + (ne + nw == 1? " issue" : " issues") : std::to_string(total) + " seen";
        std::string it = std::string(ICON_LC_TRIANGLE_ALERT) + "  " + t;
        if(total > 0 && fits(ImGui::CalcTextSize(it.c_str()).x))
        {
            ImGui::SameLine(0,24.0f * s);
            ImVec4 col = ne > 0? c.error : (nw > 0? c.warning : c.text_disabled);
            ImGui::TextColored(col,"%s",it.c_str());
            if(ImGui::IsItemHovered())
            {
                ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
                FHUI::Tooltip("Errors and warnings of this session; click for the list and a report");
            }
            if(ImGui::IsItemClicked())
            {
                m_ShowIssues = true;
            }
        }
    }

    //last command
    std::vector<CommandEntry> entries = GetCommandLog().Entries();
    if(!entries.empty())
    {
        const CommandEntry & e = entries.back();
        std::string t = e.command.empty()? (e.output.empty()? std::string() : e.output.back()) : e.command;
        // as much of it as fits (cut on whole characters, with an ellipsis)
        std::string pre = std::string(e.state == 2? ICON_LC_CIRCLE_ALERT : ICON_LC_CHEVRON_RIGHT) + "  ";
        float room = left_limit - ImGui::GetItemRectMax().x - 24.0f * s - ImGui::CalcTextSize(pre.c_str()).x;
        if(ImGui::CalcTextSize(t.c_str()).x > room)
        {
            while(!t.empty() && ImGui::CalcTextSize((t + "...").c_str()).x > room)
            {
                t.pop_back();
                while(!t.empty() && (((unsigned char)(t.back())) & 0xC0) == 0x80) t.pop_back();
                if(!t.empty() && ((unsigned char)(t.back())) >= 0xC0) t.pop_back();
            }
            if(!t.empty()) t += "...";
        }
        if(!t.empty() && room > 40.0f * s)
        {
            ImGui::SameLine(0,24.0f * s);
            ImGui::TextColored(e.state == 2? c.error : c.text_disabled,"%s%s",pre.c_str(),t.c_str());
            if(ImGui::IsItemClicked())
            {
                ShowDrawer(Drawer::Console);
            }
        }
    }

    //the notifications (the bell, at the right edge)
    {
        ImGui::SameLine(io.DisplaySize.x - bell_w - 14.0f * s);
        ImGui::SetCursorPosY((m_StatusHeight - ImGui::GetFontSize()) * 0.5f);
        DrawNoticesButton();
    }
    if(running > 0)
    {
        const std::string & t = running_text;
        float tw = ImGui::CalcTextSize(t.c_str()).x;
        ImGui::SameLine(io.DisplaySize.x - tw - 40.0f * s - bell_w - 16.0f * s);
        ImGui::SetCursorPosY((m_StatusHeight - ImGui::GetFontSize()) * 0.5f);
        FHUI::Spinner(ImGui::GetFontSize() * 0.45f);
        ImGui::SameLine();
        ImGui::TextColored(c.accent,"%s",t.c_str());
        if(ImGui::IsItemClicked())
        {
            ShowDrawer(Drawer::Runs);
        }
    }
    ImGui::PopFont();
    ImGui::End();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(3);
}

// --- map controls -------------------------------------------------------------------------------------------------------

void FHShell::DrawBaseMapPopup()
{
    if(!FHBeginRibbonPopup("##bgpick")) return;
    ImGui::PushFont(FHUI::Font(FHUI::FontBold));
    ImGui::TextUnformatted("Background map");
    ImGui::PopFont();
    ImGui::Separator();
    DrawBaseMapMenu();
    FHEndRibbonPopup();
}

// what is done on the map most, one click away also while the ribbon is closed: a menu under the zoom buttons
void FHShell::DrawMapToolsMenu()
{
    if(!FHBeginRibbonPopup("##maptoolsmenu")) return;
    std::vector<FHRibbonItem> items = MapToolItems();
    if(m_ShowArea) items.insert(items.begin() + 1,{ICON_LC_X,"Clear the area","Remove the drawn area from the map (Esc)",[this](){ ClearArea(); }});
    items.push_back({ICON_LC_SCAN,"Zoom to data",FHTip("Show all data on the map","zoomdata"),[this](){ m_Window->Command("MapZoomToData()"); }});
    for(FHRibbonItem & way : CompareItems())
    {
        way.label = "Compare: " + way.label;
        items.push_back(way);
    }
    items.push_back({});
    items.push_back({ICON_LC_IMAGE_DOWN,"Export the map",FHTip("The map as an image or PDF: as on the screen, or a figure for print with axes, color bar and projections of the world","export"),[this](){ OpenExport(); }});
    FHMenuItems(items);
    FHEndRibbonPopup();
}

// the compass of a tilted or turned map, a button of the map: its needle points to the north, a click lays the map flat
// again
void FHShell::DrawCompass(float size)
{
    const FHUI::Palette & c = FHUI::Colors();
    const bool clicked = FHUI::IconButton("","Back to the flat map, the north up",false,size);
    const ImVec2 a = ImGui::GetItemRectMin(), m(a.x + 0.5f * size,a.y + 0.5f * size);
    const double b = m_Window->GetMapWidget()->GetBearing() * M_PI/180.0;
    const ImVec2 north(-(float)(std::sin(b)),-(float)(std::cos(b))), side(-north.y,north.x);
    auto half = [&](float length, const ImVec4 & color)
    {
        const float w = 0.13f * size;
        ImGui::GetWindowDrawList()->AddTriangleFilled(ImVec2(m.x + length * north.x,m.y + length * north.y),ImVec2(m.x + w * side.x,m.y + w * side.y),ImVec2(m.x - w * side.x,m.y - w * side.y),ImGui::ColorConvertFloat4ToU32(color));
    };
    half(0.34f * size,c.accent);
    half(-0.34f * size,c.text_disabled);
    if(clicked) m_Window->Set3D(false,true);
}

void FHShell::ClearArea()
{
    m_ShowArea = false;
    m_Area = BoundingBox();
    if(!m_Form) return;
    // the forms that use it have no area either
    for(ToolForm * form : {m_Form.get(),m_Form->custom_form.get()})
    {
        if(!form) continue;
        for(const ToolParam & p : form->tool.params)
        {
            auto it = form->fields.find(p.name);
            if(p.type == ParamType::Region && it != form->fields.end()) it->second.has_region = it->second.set = false;
        }
    }
}

// the cross at the top right corner of the drawn area
void FHShell::DrawAreaCross(const ImVec2 & corner)
{
    const float s = FHUI::Scale(), bs = 24.0f * s;
    if(!ImRect(m_MapMin,m_MapMax).Contains(corner)) return;
    // (inside the map, also when the area ends at its edge)
    ImGui::SetNextWindowPos(ImVec2(std::min(corner.x + 8.0f * s,m_MapMax.x - bs - 4.0f * s),std::max(corner.y - bs - 4.0f * s,m_MapMin.y + 4.0f * s)));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(0,0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowMinSize,ImVec2(bs,bs));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding,6.0f * s);
    ImGui::Begin("##areacross",nullptr,ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoBringToFrontOnFocus);
    ImGui::PopStyleVar(3);
    if(FHUI::IconButton(ICON_LC_X,"Remove the drawn area from the map (Esc)",false,bs)) ClearArea();
    ImGui::End();
}

void FHShell::DrawMapControls()
{
    const FHUI::Palette & c = FHUI::Colors();
    float s = FHUI::Scale();
    ImDrawList * fg = ImGui::GetBackgroundDrawList();
    float right = m_MapMax.x;
    ImU32 card = ImGui::ColorConvertFloat4ToU32(c.surface);

    //zoom buttons (top right of the map, as on the website)
    float bs = 32.0f * s;
    ImGui::SetNextWindowPos(ImVec2(right - bs - 12.0f * s,m_MapMin.y + 12.0f * s));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(0,0));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,ImVec2(0,0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding,8.0f * s);
    ImGui::Begin("##zoom",nullptr,ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoFocusOnAppearing);
    Ref<MapWidget> mw = m_Window->GetMapWidget();
    if(FHUI::IconButton(ICON_LC_PLUS,"Zoom in",false,bs))
    {
        mw->ZoomAt(0.5,mw->size()[0] * 0.5,mw->size()[1] * 0.5,true);
    }
    if(FHUI::IconButton(ICON_LC_MINUS,"Zoom out",false,bs))
    {
        mw->ZoomAt(2.0,mw->size()[0] * 0.5,mw->size()[1] * 0.5,true);
    }
    if(FHUI::IconButton(ICON_LC_HOUSE,"World",false,bs))
    {
        m_Window->ZoomToWorld();
    }
    // (only while the map is tilted or turned)
    if(m_Window->m_Is3D) DrawCompass(bs);
    //the background map, as in web maps
    if(FHUI::IconButton(ICON_LC_MAP,"Background map",false,bs))
    {
        ImGui::OpenPopup("##bgpick");
    }
    // (on a small screen the tools are in the menu page)
    if(!m_FullPage && FHUI::IconButton(ICON_LC_PENCIL_RULER,"Map tools: draw an area, select, measure, profile, compare, export",m_MapTool != MapTool::Navigate || ImGui::IsPopupOpen("##maptoolsmenu"),bs))
    {
        ImGui::OpenPopup("##maptoolsmenu");
    }
    ImGui::End();
    ImGui::PopStyleVar(3);
    // (their menus: with the spacing of a menu, not that of the buttons)
    ImGui::Begin("##zoom");
    DrawBaseMapPopup();
    DrawMapToolsMenu();
    ImGui::End();

    //scale bar (bottom left)
    double lon0,lat0,lon1,lat1;
    ImVec2 a(m_MapMin.x + 20.0f * s,MapBottom() - 20.0f * s);
    float probe = 100.0f * s;
    if(ScreenToLonLat(ImVec2(a.x,a.y),lon0,lat0) && ScreenToLonLat(ImVec2(a.x + probe,a.y),lon1,lat1))
    {
        double m = FHHaversine(lon0,lat0,lon1,lat1);
        if(m > 0.0 && std::isfinite(m))
        {
            //a round length close to 100 pixels
            double target = m;
            double p10 = std::pow(10.0,std::floor(std::log10(target)));
            double nice = p10;
            for(double f : {1.0,2.0,5.0,10.0})
            {
                if(p10 * f <= target)
                {
                    nice = p10 * f;
                }
            }
            float len = (float)(probe * nice/m);
            std::string t = FHDistanceText(nice);
            ImGui::PushFont(FHUI::Font(FHUI::FontSmall));
            ImVec2 ts = ImGui::CalcTextSize(t.c_str());
            ImVec2 bmin(a.x - 6.0f * s,a.y - ts.y - 10.0f * s);
            ImVec2 bmax(a.x + std::max(len,ts.x) + 6.0f * s,a.y + 4.0f * s);
            fg->AddRectFilled(bmin,bmax,ImGui::ColorConvertFloat4ToU32(ImVec4(c.surface.x,c.surface.y,c.surface.z,0.85f)),4.0f * s);
            fg->AddText(ImVec2(a.x,bmin.y + 2.0f * s),ImGui::ColorConvertFloat4ToU32(c.text),t.c_str());
            ImU32 lc = ImGui::ColorConvertFloat4ToU32(c.text);
            fg->AddLine(ImVec2(a.x,a.y),ImVec2(a.x + len,a.y),lc,2.0f * s);
            fg->AddLine(ImVec2(a.x,a.y),ImVec2(a.x,a.y - 5.0f * s),lc,2.0f * s);
            fg->AddLine(ImVec2(a.x + len,a.y),ImVec2(a.x + len,a.y - 5.0f * s),lc,2.0f * s);
            ImGui::PopFont();
        }
    }

    //attribution (bottom right)
    {
        std::string att = m_Window->m_BaseAttribution;
        if(!att.empty())
        {
            ImGui::PushFont(FHUI::Font(FHUI::FontSmall));
            // on one line right of the scale bar when it fits there, else above the scale bar across the map
            ImFont * f = ImGui::GetFont();
            float beside = right - m_MapMin.x - 200.0f * s;
            float one = ImGui::CalcTextSize(att.c_str()).x;
            float wrap = one <= beside? 0.0f : std::max(120.0f * s,right - m_MapMin.x - 32.0f * s);
            ImVec2 ts = f->CalcTextSizeA(ImGui::GetFontSize(),FLT_MAX,wrap,att.c_str());
            float lift = one <= beside? 0.0f : 46.0f * s;
            ImVec2 p(right - ts.x - 10.0f * s,MapBottom() - ts.y - 6.0f * s - lift);
            fg->AddRectFilled(ImVec2(p.x - 6.0f * s,p.y - 2.0f * s),ImVec2(p.x + ts.x + 6.0f * s,p.y + ts.y + 2.0f * s),ImGui::ColorConvertFloat4ToU32(ImVec4(c.surface.x,c.surface.y,c.surface.z,0.75f)),3.0f * s);
            fg->AddText(f,ImGui::GetFontSize(),p,ImGui::ColorConvertFloat4ToU32(c.text_secondary),att.c_str(),nullptr,wrap);
            ImGui::PopFont();
        }
    }

    //the area of the current form or the drawn area
    if(m_ShowArea || m_Dragging)
    {
        ImVec2 p0,p1;
        bool ok = false;
        if(m_Dragging && m_MapTool == MapTool::DrawArea)
        {
            LonLatToScreen(m_DragStartLon,m_DragStartLat,m_DragStart);
            p0 = m_DragStart;
            p1 = m_DragEnd;
            ok = true;
        }else
        {
            BoundingBox b = m_Area;
            bool view3d = m_Window->GetMapWidget() && m_Window->GetMapWidget()->Is3DView();
            if(m_Form)
            {
                const ToolForm & active_form = (m_Form->form_tab == 1 && m_Form->custom_form)? *m_Form->custom_form : *m_Form;
                for(const ToolParam & p : active_form.tool.params)
                {
                    if(p.type == ParamType::Region)
                    {
                        auto it = active_form.fields.find(p.name);
                        if(it != active_form.fields.end() && it->second.has_region)
                        {
                            b = it->second.region;
                        }
                    }
                }
            }
            ok = LonLatToScreen(b.GetMinX(),b.GetMaxY(),p0) && LonLatToScreen(b.GetMaxX(),b.GetMinY(),p1);
            ImVec2 corner;
            if(LonLatToScreen(b.GetMaxX(),b.GetMaxY(),corner)) DrawAreaCross(corner);
            if(view3d)
            {
                //in 3D: the area draped over the terrain, a fill of small parts and the outline along the ground
                const int n = 24;
                ImU32 fillc = ImGui::ColorConvertFloat4ToU32(ImVec4(c.accent.x,c.accent.y,c.accent.z,0.15f));
                ImU32 linec = ImGui::ColorConvertFloat4ToU32(c.accent);
                auto pt = [&](int i, int j, ImVec2 & q)
                {
                    double lon = b.GetMinX() + (b.GetMaxX() - b.GetMinX()) * i/n;
                    double lat = b.GetMinY() + (b.GetMaxY() - b.GetMinY()) * j/n;
                    return LonLatToScreen(lon,lat,q);
                };
                fg->PushClipRect(m_MapMin,m_MapMax,true);
                for(int j = 0; j < n; j++)
                {
                    for(int i = 0; i < n; i++)
                    {
                        ImVec2 q0,q1,q2,q3;
                        if(pt(i,j,q0) && pt(i + 1,j,q1) && pt(i + 1,j + 1,q2) && pt(i,j + 1,q3))
                        {
                            fg->AddQuadFilled(q0,q1,q2,q3,fillc);
                        }
                    }
                }
                for(int side = 0; side < 4; side++)
                {
                    std::vector<ImVec2> line;
                    for(int k = 0; k <= n; k++)
                    {
                        int i = side == 0? k : (side == 1? n : (side == 2? n - k : 0));
                        int j = side == 0? 0 : (side == 1? k : (side == 2? n : n - k));
                        ImVec2 q;
                        if(pt(i,j,q))
                        {
                            line.push_back(q);
                        }else if(line.size() > 1)
                        {
                            fg->AddPolyline(line.data(),(int)(line.size()),linec,0,2.0f * s);
                            line.clear();
                        }
                    }
                    if(line.size() > 1) fg->AddPolyline(line.data(),(int)(line.size()),linec,0,2.0f * s);
                }
                fg->PopClipRect();
                ok = false;
            }
        }
        if(ok)
        {
            ImVec2 mn(std::min(p0.x,p1.x),std::min(p0.y,p1.y)), mx(std::max(p0.x,p1.x),std::max(p0.y,p1.y));
            fg->PushClipRect(m_MapMin,m_MapMax,true);
            fg->AddRectFilled(mn,mx,ImGui::ColorConvertFloat4ToU32(ImVec4(c.accent.x,c.accent.y,c.accent.z,0.15f)));
            fg->AddRect(mn,mx,ImGui::ColorConvertFloat4ToU32(c.accent),0.0f,0,2.0f * s);
            float hs = 4.0f * s;
            for(const ImVec2 & corner : {mn,mx,ImVec2(mn.x,mx.y),ImVec2(mx.x,mn.y)})
            {
                fg->AddRectFilled(ImVec2(corner.x - hs,corner.y - hs),ImVec2(corner.x + hs,corner.y + hs),card);
                fg->AddRect(ImVec2(corner.x - hs,corner.y - hs),ImVec2(corner.x + hs,corner.y + hs),ImGui::ColorConvertFloat4ToU32(c.accent),0.0f,0,1.5f * s);
            }
            fg->PopClipRect();
        }
    }

    //manually placed shape/boundary-condition points for the active form
    if(m_Form)
    {
        const ToolForm & active_form = (m_Form->form_tab == 1 && m_Form->custom_form)? *m_Form->custom_form : *m_Form;
        fg->PushClipRect(m_MapMin,m_MapMax,true);
        for(const auto & kv : active_form.fields)
        {
            for(size_t i = 0; i < kv.second.shape_points.size(); i++)
            {
                ImVec2 sp;
                if(LonLatToScreen(kv.second.shape_points[i].lon,kv.second.shape_points[i].lat,sp))
                {
                    float r = 7.0f * s;
                    fg->AddCircleFilled(sp,r,ImGui::ColorConvertFloat4ToU32(c.accent));
                    fg->AddCircle(sp,r,card,0,2.0f * s);
                    std::string idx = std::to_string(i + 1);
                    ImVec2 ts = ImGui::CalcTextSize(idx.c_str());
                    fg->AddText(ImVec2(sp.x - ts.x * 0.5f,sp.y - ts.y * 0.5f),card,idx.c_str());
                }
            }
        }
        fg->PopClipRect();
    }

    //hint while a map tool is active
    if(m_MapTool != MapTool::Navigate)
    {
        const char * hint = m_MapTool == MapTool::DrawArea
            ? ICON_LC_SQUARE_DASHED "   Drag on the map to draw the area    right button and wheel: move the map    Esc to cancel"
            : (m_MapTool == MapTool::PickPoint
                ? ICON_LC_MAP_PIN "   Click on the map to add points    Esc to finish"
                : ICON_LC_CROSSHAIR "   Click on the map for a time series    Esc to stop");
        if(m_MapTool == MapTool::Profile) hint = ICON_LC_CHART_SPLINE "   Click the points of the profile line, double click to end    Esc to stop";
        if(m_MapTool == MapTool::EditRaster) hint = ICON_LC_BRUSH "   Left button: brush    right button and wheel: move the map    Esc to stop";
        if(m_MapTool == MapTool::DrawMeasure) hint = ICON_LC_SHIELD "   Click the points of the measure, double click ends it    Esc to stop";
        if(m_MapTool == MapTool::DrawStructure) hint = ICON_LC_BRIDGE "   Click the points of the structure, double click ends it    Esc to stop";
        if(m_MapTool == MapTool::DrawSource) hint = ICON_LC_MOUNTAIN "   Click the corners of the source area, double click closes it    Esc to stop";
        if(m_MapTool == MapTool::EditVector) hint = ICON_LC_PENCIL "   Editing shapes    right button and wheel: move the map    Esc to stop";
        // (a finger: no Escape, no mouse buttons; the cross of the bar stops it, as the back of the device does)
        std::string hint_text = hint;
        if(FHUI::Touch())
        {
            size_t cut = std::min(hint_text.find("    Esc"),hint_text.find("    Left button"));
            cut = std::min(cut,hint_text.find("    right button"));
            if(cut != std::string::npos) hint_text.erase(cut);
        }
        //a bar with the hint and a button that stops the tool (a window, so a click on it does not go to the map)
        float cx = (m_MapMin.x + right) * 0.5f;
        ImGui::SetNextWindowPos(ImVec2(cx,m_MapMin.y + 12.0f * s),ImGuiCond_Always,ImVec2(0.5f,0.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(14.0f * s,6.0f * s));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding,18.0f * s);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize,0.0f);
        ImGui::PushStyleColor(ImGuiCol_WindowBg,c.text);
        ImGui::PushStyleColor(ImGuiCol_Text,c.surface);
        ImGui::Begin("##maptoolhint",nullptr,ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing);
        if(FHUI::Touch())
        {
            ImGui::BeginGroup();
            ImGui::TextUnformatted(hint_text.c_str());
            ImGui::PushFont(FHUI::Font(FHUI::FontSmall));
            ImGui::TextUnformatted(fhi18n::Tr("Two fingers move and zoom the map"));
            ImGui::PopFont();
            ImGui::EndGroup();
        }else
        {
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(hint_text.c_str());
        }
        ImGui::SameLine(0.0f,12.0f * s);
        ImGui::PushStyleColor(ImGuiCol_Button,ImVec4(0,0,0,0));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered,ImVec4(c.surface.x,c.surface.y,c.surface.z,0.18f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive,ImVec4(c.surface.x,c.surface.y,c.surface.z,0.30f));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding,12.0f * s);
        if(ImGui::Button(ICON_LC_X "##stoptool"))
        {
            StopMapTool();
        }
        FHUI::Tooltip("Stop (Esc)");
        ImGui::PopStyleVar();
        ImGui::PopStyleColor(3);
        ImGui::End();
        ImGui::PopStyleColor(2);
        ImGui::PopStyleVar(3);
    }
}

// --- toasts -------------------------------------------------------------------------------------------------------------

void FHShell::DrawToasts()
{
    const FHUI::Palette & c = FHUI::Colors();
    float s = FHUI::Scale();
    double now = ImGui::GetTime();
    while(!m_Toasts.empty() && m_Toasts.front().until < now)
    {
        m_Toasts.pop_front();
    }
    float y = MapBottom() - 16.0f * s;
    float right = m_MapMax.x - 16.0f * s;

    //work with a progress (opening files, the display caches of large layers): a card with a bar and the time left,
    //below the messages, while it runs
    std::vector<std::shared_ptr<FHProgressTask>> tasks = FHProgressActive();
    int shown = 0;
    for(const std::shared_ptr<FHProgressTask> & t : tasks)
    {
        if(t->poll) t->poll(*t);
        if(t->Done() || shown >= 3) continue;
        float w = 340.0f * s;
        ImGui::SetNextWindowPos(ImVec2(right,y),0,ImVec2(1.0f,1.0f));
        ImGui::SetNextWindowSize(ImVec2(w,0));
        ImGui::SetNextWindowBgAlpha(1.0f);
        std::string id = "##progress" + std::to_string(shown++);
        ImGui::Begin(id.c_str(),nullptr,ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav);
        FHUI::Spinner(ImGui::GetFontSize() * 0.35f);
        ImGui::SameLine();
        ImGui::BeginGroup();
        ImGui::PushTextWrapPos(w - 20.0f * s);
        ImGui::PushFont(FHUI::Font(FHUI::FontBold));
        ImGui::TextUnformatted(t->Title().c_str());
        ImGui::PopFont();
        std::string text = t->Text();
        if(!text.empty()) ImGui::TextColored(c.text_secondary,"%s",text.c_str());
        ImGui::PopTextWrapPos();
        char pc[16];
        std::snprintf(pc,sizeof(pc),"%.0f %%",100.0 * t->Progress());
        ImGui::ProgressBar((float)(t->Progress()),ImVec2(w - 44.0f * s,0),pc);
        std::string left = FHProgressLeftText(t->Remaining());
        ImGui::TextColored(c.text_disabled,"%s%s%s",FHProgressTimeText(t->Elapsed()).c_str(),left.empty()? "" : ", ",left.c_str());
        ImGui::EndGroup();
        y -= ImGui::GetWindowHeight() + 8.0f * s;
        ImGui::End();
    }
    // the bar moves smoothly while something runs
    if(shown > 0) FHRequestFrames(0.25);

    int i = 0;
    int close_index = -1;
    for(auto it = m_Toasts.rbegin(); it != m_Toasts.rend(); ++it, ++i)
    {
        const Toast & t = *it;
        float w = 340.0f * s;
        ImGui::SetNextWindowPos(ImVec2(right,y),0,ImVec2(1.0f,1.0f));
        ImGui::SetNextWindowSize(ImVec2(w,0));
        ImGui::SetNextWindowBgAlpha(1.0f);
        std::string id = "##toast" + std::to_string(i);
        ImGui::Begin(id.c_str(),nullptr,ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav);
        // a close button in the corner: every message can be closed
        {
            ImVec2 keep = ImGui::GetCursorPos();
            float bs = ImGui::GetFrameHeight() * 0.8f;
            ImGui::SetCursorPos(ImVec2(w - bs - 6.0f * s,6.0f * s));
            if(FHUI::IconButton(ICON_LC_X,"Close",false,bs))
            {
                close_index = (int)(m_Toasts.size()) - 1 - i;
            }
            ImGui::SetCursorPos(keep);
        }
        const char * icon = t.kind == 1? ICON_LC_CIRCLE_CHECK : (t.kind == 2? ICON_LC_CIRCLE_ALERT : ICON_LC_INFO);
        ImVec4 col = t.kind == 1? c.success : (t.kind == 2? c.error : c.accent);
        ImGui::TextColored(col,"%s",icon);
        ImGui::SameLine();
        ImGui::BeginGroup();
        ImGui::PushFont(FHUI::Font(FHUI::FontBold));
        ImGui::PushTextWrapPos(w - 40.0f * s);
        ImGui::TextUnformatted(t.title.c_str());
        ImGui::PopFont();
        if(!t.text.empty())
        {
            ImGui::PushStyleColor(ImGuiCol_Text,c.text_secondary);
            ImGui::TextUnformatted(t.text.c_str());
            ImGui::PopStyleColor();
        }
        ImGui::PopTextWrapPos();
        ImGui::EndGroup();
        y -= ImGui::GetWindowHeight() + 8.0f * s;
        ImGui::End();
    }
    if(close_index >= 0 && close_index < (int)(m_Toasts.size()))
    {
        m_Toasts.erase(m_Toasts.begin() + close_index);
    }
}

// --- start ----------------------------------------------------------------------------------------------------------------

namespace
{

// "5 min ago", "yesterday", "3 Nov"
std::string AgoText(long long t)
{
    long long now = (long long)(std::time(nullptr));
    long long d = now - t;
    if(t <= 0) return "";
    if(d < 60) return "just now";
    if(d < 3600) return std::to_string(d / 60) + " min ago";
    if(d < 86400) return std::to_string(d / 3600) + " h ago";
    if(d < 2 * 86400) return "yesterday";
    if(d < 7 * 86400) return std::to_string(d / 86400) + " days ago";
    std::time_t tt = (std::time_t)(t);
    std::tm tm_l;
    tm_l = fhplatform::LocalTime(tt);
    char b[32];
    std::strftime(b,sizeof(b),"%d %b %Y",&tm_l);
    return b;
}

// a card of the start window: a picture (or an icon when there is none), a title and a line below. Returns 1 when it
// is clicked, 2 when it is to be forgotten (the x in its corner)
int StartCard(const char * id, const std::string & image, const char * icon, const std::string & title, const std::string & sub, const std::string & tip, float w, bool missing)
{
    const FHUI::Palette & c = FHUI::Colors();
    float s = FHUI::Scale();
    float ih = std::floor(w * 0.6f);
    float th = ImGui::GetTextLineHeight();
    float h = ih + th * 2.0f + 16.0f * s;
    ImGui::PushID(id);
    ImVec2 p = ImGui::GetCursorScreenPos();
    bool clicked = ImGui::InvisibleButton("##card",ImVec2(w,h));
    bool hov = ImGui::IsItemHovered();
    ImDrawList * dl = ImGui::GetWindowDrawList();
    float r = 8.0f * s;
    ImU32 bg = ImGui::ColorConvertFloat4ToU32(hov? c.surface_hover : c.surface);
    dl->AddRectFilled(p,ImVec2(p.x + w,p.y + h),bg,r);
    dl->AddRect(p,ImVec2(p.x + w,p.y + h),ImGui::ColorConvertFloat4ToU32(hov? c.accent : c.border),r,0,hov? 1.5f * s : 1.0f);
    //the picture, kept in its proportions and centred, or the icon
    ImVec2 a(p.x + 6.0f * s,p.y + 6.0f * s), b(p.x + w - 6.0f * s,p.y + 6.0f * s + ih - 6.0f * s);
    dl->AddRectFilled(a,b,ImGui::ColorConvertFloat4ToU32(c.background),r - 2.0f * s);
    ImVec2 isz;
    ImTextureID tex = image.empty()? 0 : FHUI::ImageFile(image,&isz);
    if(tex != 0 && isz.x > 0.0f && isz.y > 0.0f)
    {
        float bw = b.x - a.x, bh = b.y - a.y;
        float k = std::min(bw / isz.x,bh / isz.y);
        float iw = isz.x * k, ih2 = isz.y * k;
        ImVec2 q(a.x + (bw - iw) * 0.5f,a.y + (bh - ih2) * 0.5f);
        FHUI::DrawImage(dl,tex,q,ImVec2(iw,ih2),missing? IM_COL32(255,255,255,90) : IM_COL32_WHITE,r - 3.0f * s);
    }else
    {
        ImGui::PushFont(FHUI::Font(FHUI::FontTitle));
        ImVec2 ts = ImGui::CalcTextSize(icon);
        dl->AddText(ImVec2((a.x + b.x - ts.x) * 0.5f,(a.y + b.y - ts.y) * 0.5f),ImGui::ColorConvertFloat4ToU32(c.text_disabled),icon);
        ImGui::PopFont();
    }
    //the title and the line below, cut to the width
    auto fit = [&](std::string t, float maxw)
    {
        if(ImGui::CalcTextSize(t.c_str()).x <= maxw) return t;
        while(!t.empty() && ImGui::CalcTextSize((t + "...").c_str()).x > maxw) t.pop_back();
        return t + "...";
    };
    float tx = p.x + 8.0f * s, ty = p.y + ih + 4.0f * s, tw = w - 16.0f * s;
    dl->AddText(ImVec2(tx,ty),ImGui::ColorConvertFloat4ToU32(missing? c.text_disabled : c.text),fit(title,tw).c_str());
    dl->AddText(ImVec2(tx,ty + th + 2.0f * s),ImGui::ColorConvertFloat4ToU32(c.text_secondary),fit(sub,tw).c_str());
    int res = clicked? 1 : 0;
    // the x to forget it, on the card under the mouse
    if(hov || missing)
    {
        float bs = 18.0f * s;
        ImVec2 xp(p.x + w - bs - 8.0f * s,p.y + 10.0f * s);
        bool xh = ImGui::IsMouseHoveringRect(xp,ImVec2(xp.x + bs,xp.y + bs));
        dl->AddCircleFilled(ImVec2(xp.x + bs * 0.5f,xp.y + bs * 0.5f),bs * 0.5f,ImGui::ColorConvertFloat4ToU32(xh? c.error : c.surface));
        ImVec2 xs = ImGui::CalcTextSize(ICON_LC_X);
        dl->AddText(ImVec2(xp.x + (bs - xs.x) * 0.5f,xp.y + (bs - xs.y) * 0.5f),ImGui::ColorConvertFloat4ToU32(xh? ImVec4(1,1,1,1) : c.text_secondary),ICON_LC_X);
        if(xh)
        {
            res = clicked? 2 : 0;
            FHUI::Tooltip("Remove from the list (the file stays)");
        }
    }
    if(hov && !tip.empty() && res == 0 && !ImGui::IsItemActive())
    {
        FHUI::Tooltip(tip.c_str());
    }
    if(hov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    ImGui::PopID();
    return res;
}

}

void FHShell::MapThumbnail(const std::string & file)
{
    if(m_Window->ScreenshotPending()) return;
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(file).parent_path(),ec);
    ImVec2 fb = ImGui::GetIO().DisplayFramebufferScale;
    float x0 = m_MapMin.x * fb.x, y0 = m_MapMin.y * fb.y, w = (m_MapMax.x - m_MapMin.x) * fb.x, h = (m_MapMax.y - m_MapMin.y) * fb.y;
    if(w < 16.0f || h < 16.0f) { x0 = 0.0f; y0 = 0.0f; w = 0.0f; h = 0.0f; }
    m_Window->ScreenshotRect(file,x0,y0,w,h,360,true);
}

void FHShell::UpdateRecent()
{
    double t = ImGui::GetTime();
    //the picture of a project that was opened (when its layers are on the map) or saved
    if(m_Window->m_ProjectSerial != m_ProjectSerialSeen)
    {
        m_ProjectSerialSeen = m_Window->m_ProjectSerial;
        if(!m_Window->m_ProjectFile.empty())
        {
            m_ThumbFile = FHThumbnailPath(m_Window->m_ProjectFile);
            m_ThumbAt = t + 3.0;
        }
    }
    if(!m_ThumbFile.empty() && t >= m_ThumbAt && !m_Window->ScreenshotPending())
    {
        MapThumbnail(m_ThumbFile);
        m_ThumbFile.clear();
    }
    //the files on the map for the next start, every minute (the window keeps them when it closes too)
    if(m_SessionAt < 0.0)
    {
        m_SessionAt = t;
    }
    if(t - m_SessionAt > 60.0 && m_ThumbFile.empty() && !m_Window->ScreenshotPending())
    {
        m_SessionAt = t;
        std::string report;
        if(m_Window->SaveProject(FHSessionFile(),false,false,report,true))
        {
            MapThumbnail(FHSessionThumbnail());
        }
    }
}

void FHShell::ReopenLastSession()
{
    std::vector<std::string> missing;
    std::string report;
    if(m_Window->OpenProject(FHSessionFile(),"",false,missing,report,true))
    {
        Message("The last session",report,1);
    }else
    {
        Message("The last session could not be opened",report,3);
    }
}

float FHShell::TabHeight() const
{
    return (m_Small? 36.0f : 44.0f) * FHUI::Scale();
}

// the layout for the size of the window and the kind of screen: the setting "InterfaceLayout" (auto, full, compact),
// automatic: small below about 900 x 600 (in units of the interface) or on a phone; the panels pages over the screen
// on a touch screen and when the window is narrow or low
void FHShell::LayoutForScreen()
{
    ImGuiIO & io = ImGui::GetIO();
    float s = FHUI::Scale();
    static std::string mode;
    static int checked = -1;
    // (the setting read again now and then: it is changed in the settings)
    if(checked < 0 || ImGui::GetFrameCount() - checked > 30)
    {
        mode = GeneralSettingsManager::getInstance().getSetting<std::string>("InterfaceLayout","auto");
        std::string t = GeneralSettingsManager::getInstance().getSetting<std::string>("InterfaceTouch","auto");
        if(t == "on") FHUI::SetTouch(true);
        else if(t == "off") FHUI::SetTouch(false);
        else FHUI::SetTouch(fhplatform::Env("FH_TOUCH") == "1");
        checked = ImGui::GetFrameCount();
    }
    float w = io.DisplaySize.x / std::max(0.1f,s), h = io.DisplaySize.y / std::max(0.1f,s);
    bool small = mode == "compact" || (mode != "full" && (w < 900.0f || h < 600.0f));
    // (with some room to spare, so the layout does not flip back and forth at the edge while a window is resized)
    if(m_Small && mode == "auto" && (w < 940.0f || h < 640.0f)) small = true;
    m_Small = small;
    FHUI::SetCompact(small);
    m_FullPage = small && (FHUI::Touch() || w < 760.0f || h < 520.0f);
}

// on a touch screen a swipe over a list or a panel scrolls it, as on a phone: a drag that goes mostly up or down, also
// when it starts on a button, a row, a checkbox or a slider (sliders are dragged sideways; the press is let go, so it
// does not click), not on a text field that is being edited, not over the map; let go fast, it runs on and slows down.
// A touch screen: a phone or a page set to touch, or a finger on the screen of a desktop (the backend of Dear ImGui says
// where a press comes from on Windows), while the mouse of that desktop still selects and drags as a mouse does
void FHShell::TouchScroll()
{
    ImGuiContext & g = *GImGui;
    ImGuiIO & io = ImGui::GetIO();
    const bool finger = FHUI::Touch() || io.MouseSource == ImGuiMouseSource_TouchScreen;
    static ImGuiID target = 0;          // the window that scrolls
    static bool scrolling = false;
    static ImVec2 moved(0.0f,0.0f);     // since the press
    static float speed = 0.0f;          // pixels a frame, of the last frames (the run after letting go)
    auto scroll = [&](ImGuiWindow * w, float dy) -> bool
    {
        if(w == nullptr || w->ScrollMax.y <= 0.0f) return false;
        float y = std::clamp(w->Scroll.y - dy,0.0f,w->ScrollMax.y);
        ImGui::SetScrollY(w,y);
        return y > 0.0f && y < w->ScrollMax.y;
    };
    if(ImGui::IsMouseClicked(ImGuiMouseButton_Left))
    {
        // the window the finger is on that can scroll (a list inside a panel, else the panel)
        ImGuiWindow * w = g.HoveredWindow;
        while(w != nullptr && w->ScrollMax.y <= 0.0f && (w->Flags & ImGuiWindowFlags_ChildWindow)) w = w->ParentWindow;
        target = (finger && w != nullptr && w->ScrollMax.y > 0.0f)? w->ID : 0;
        scrolling = false;
        moved = ImVec2(0.0f,0.0f);
        speed = 0.0f;
        return;
    }
    if(ImGui::IsMouseDown(ImGuiMouseButton_Left))
    {
        if(target == 0) return;
        moved.x += io.MouseDelta.x;
        moved.y += io.MouseDelta.y;
        if(!scrolling)
        {
            // (a text field being edited keeps the drag: it selects)
            bool editing = g.ActiveId != 0 && g.InputTextState.ID == g.ActiveId;
            if(editing || std::fabs(moved.y) < 10.0f * FHUI::Scale() || std::fabs(moved.y) < 1.5f * std::fabs(moved.x)) return;
            scrolling = true;
            if(g.ActiveId != 0) ImGui::ClearActiveID();
            // (the part of the swipe before it was seen as one)
            scroll(ImGui::FindWindowByID(target),moved.y - io.MouseDelta.y);
        }
        if(g.ActiveId != 0) ImGui::ClearActiveID();
        scroll(ImGui::FindWindowByID(target),io.MouseDelta.y);
        speed = 0.6f * speed + 0.4f * io.MouseDelta.y;
        return;
    }
    // let go: the swipe runs on and slows down
    if(scrolling)
    {
        scrolling = false;
        if(std::fabs(speed) < 2.0f) speed = 0.0f;
    }
    if(target != 0 && speed != 0.0f)
    {
        if(!scroll(ImGui::FindWindowByID(target),speed) || std::fabs(speed) < 0.5f) speed = 0.0f;
        speed *= 0.93f;
    }
}

void FHShell::DrawStart()
{
    const FHUI::Palette & c = FHUI::Colors();
    float s = FHUI::Scale();
    // large: most of the window below the ribbon, at most about 1200 px wide, in its middle: not of the map, which a
    //side panel makes narrower, and the size of the window of this frame, not of the last layout
    ImGuiIO & dio = ImGui::GetIO();
    float top = m_RibbonHeight, bottom = dio.DisplaySize.y - m_StatusHeight;
    float mw = dio.DisplaySize.x, mh = std::max(100.0f,bottom - top);
    // with something to go back to, a second column for it; else one column, as large as what is in it
    const bool recent = !FHRecent("projects").empty() || !FHRecent("files").empty();
    float W = std::clamp(mw * (m_Small? 0.97f : 0.86f),std::min(mw - 12.0f * s,620.0f * s),(recent? 1240.0f : 680.0f) * s);
    float H = std::clamp(mh * (m_Small? 0.97f : 0.86f),std::min(mh - 12.0f * s,420.0f * s),(recent? 860.0f : 700.0f) * s);
    // (as high as what was in it the last time it was drawn)
    static float used_h = 0.0f;
    if(used_h > 0.0f) H = std::min(H,std::max(used_h,300.0f * s));
    if(m_FullPage) { W = mw; H = mh; }
    ImVec2 center(mw * 0.5f,top + mh * 0.5f);
    // the map behind it dimmed
    ImGui::GetBackgroundDrawList()->AddRectFilled(m_MapMin,m_MapMax,IM_COL32(15,23,42,60));
    ImGui::SetNextWindowPos(center,ImGuiCond_Always,ImVec2(0.5f,0.5f));
    ImGui::SetNextWindowSize(ImVec2(W,H),ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,m_Small? ImVec2(14.0f * s,12.0f * s) : ImVec2(28.0f * s,22.0f * s));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding,12.0f * s);
    ImGui::Begin("##start",nullptr,ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar);
    bool close = false;

    //the header: the logo and the title, close on the right
    ImVec2 lsz;
    ImTextureID logo = FHUI::ThemeImage("fasthazard.png",&lsz);
    if(logo != 0 && lsz.y > 0)
    {
        float h = 44.0f * s;
        FHUI::ImageItem(logo,ImVec2(h * lsz.x/lsz.y,h));
        ImGui::SameLine(0.0f,16.0f * s);
    }
    ImGui::BeginGroup();
    ImGui::PushFont(FHUI::Font(FHUI::FontTitle));
    ImGui::TextUnformatted(fhi18n::Tr("What do you want to do?"));
    ImGui::PopFont();
    FHUI::TextSecondary("%s",fhi18n::Tr("Map a hazard for any place on Earth, or work with your own data."));
    ImGui::EndGroup();
    ImGui::SameLine(ImGui::GetWindowContentRegionMax().x - ImGui::GetFrameHeight());
    if(FHUI::IconButton(ICON_LC_X,"Close (Esc)")) close = true;
    if(ImGui::IsKeyPressed(ImGuiKey_Escape) && !ImGui::GetIO().WantTextInput) close = true;
    ImGui::Spacing();

    // the footer: the websites and "Show at start" on one line, or two lines when they do not fit next to each other
    float links_w = ImGui::CalcTextSize(ICON_LC_GLOBE).x + ImGui::CalcTextSize("www.fasthazard.com").x + ImGui::CalcTextSize("www.fastflood.org").x + 36.0f * s;
    float check_w = ImGui::CalcTextSize("Show at start").x + ImGui::GetFrameHeight() + ImGui::GetStyle().ItemInnerSpacing.x;
    bool footer_two = links_w + 24.0f * s + check_w > ImGui::GetContentRegionAvail().x;
    float footer = ImGui::GetFrameHeightWithSpacing() * (footer_two? 2.0f : 1.0f) + 10.0f * s;
    float body_h = ImGui::GetContentRegionAvail().y - footer;
    float gap = 24.0f * s;
    // narrow: the two columns one above the other
    // (a phone on its side: too low for two columns that scroll by themselves)
    bool stack = W < 720.0f * s || mh < 420.0f * s || !recent;
    float left_w = stack? ImGui::GetContentRegionAvail().x : std::floor((ImGui::GetContentRegionAvail().x - gap) * 0.5f);
    float left_h = stack? std::floor(body_h * 0.62f) : body_h;

    //--- left: start something
    // narrow: one scrolling area with both parts, each as tall as what is in it
    float content_h = 0.0f;
    if(stack) ImGui::BeginChild("##start_all",ImVec2(0,body_h),false);
    // (inside it the width is without its scroll bar)
    if(stack) ImGui::BeginChild("##start_left",ImVec2(0,0),ImGuiChildFlags_AutoResizeY);
    else ImGui::BeginChild("##start_left",ImVec2(left_w,left_h),false);
    {
        //the last session: the files that were on the map
        std::error_code ec;
        std::string sf = FHSessionFile();
        long long stamp = std::filesystem::exists(sf,ec)? (long long)(std::filesystem::last_write_time(sf,ec).time_since_epoch().count()) : -1;
        if(stamp != m_Session.stamp)
        {
            m_Session = SessionInfo();
            m_Session.stamp = stamp;
            if(stamp >= 0)
            {
                try
                {
                    std::ifstream f(sf,std::ios::binary);
                    nlohmann::json j;
                    f >> j;
                    for(const auto & l : j.value("layers",nlohmann::json::array())) m_Session.names.push_back(l.value("name",std::string("layer")));
                }catch(...)
                {
                }
                auto ft = std::filesystem::last_write_time(sf,ec);
                auto st = std::chrono::time_point_cast<std::chrono::system_clock::duration>(ft - std::filesystem::file_time_type::clock::now() + std::chrono::system_clock::now());
                m_Session.when = AgoText((long long)(std::chrono::system_clock::to_time_t(st)));
            }
        }
        if(!m_Session.names.empty())
        {
            FHUI::SectionHeader("Continue where you left off");
            std::string list;
            for(size_t i = 0; i < m_Session.names.size() && i < 4; i++) list += (i? ", " : "") + m_Session.names[i];
            if(m_Session.names.size() > 4) list += " and " + std::to_string(m_Session.names.size() - 4) + " more";
            std::string sub = std::to_string(m_Session.names.size()) + (m_Session.names.size() == 1? " file" : " files") + (m_Session.when.empty()? "" : ", " + m_Session.when);
            ImVec2 p = ImGui::GetCursorScreenPos();
            float cw = ImGui::GetContentRegionAvail().x, chh = 96.0f * s;
            bool clicked = ImGui::InvisibleButton("##session",ImVec2(cw,chh));
            bool hov = ImGui::IsItemHovered();
            ImDrawList * dl = ImGui::GetWindowDrawList();
            dl->AddRectFilled(p,ImVec2(p.x + cw,p.y + chh),ImGui::ColorConvertFloat4ToU32(hov? c.surface_hover : c.accent_soft),10.0f * s);
            dl->AddRect(p,ImVec2(p.x + cw,p.y + chh),ImGui::ColorConvertFloat4ToU32(hov? c.accent : c.border),10.0f * s);
            float tw = 0.0f;
            ImVec2 isz;
            ImTextureID tex = FHUI::ImageFile(FHSessionThumbnail(),&isz);
            if(tex != 0 && isz.y > 0.0f)
            {
                float ih = chh - 12.0f * s, iw = std::min(ih * isz.x / isz.y,cw * 0.4f);
                FHUI::DrawImage(dl,tex,ImVec2(p.x + 6.0f * s,p.y + 6.0f * s),ImVec2(iw,ih),IM_COL32_WHITE,7.0f * s);
                tw = iw + 6.0f * s;
            }
            float tx = p.x + tw + 16.0f * s;
            ImGui::PushFont(FHUI::Font(FHUI::FontBold));
            dl->AddText(ImVec2(tx,p.y + 14.0f * s),ImGui::ColorConvertFloat4ToU32(c.text),ICON_LC_HISTORY "  Reopen the last session");
            ImGui::PopFont();
            dl->AddText(ImVec2(tx,p.y + 14.0f * s + ImGui::GetTextLineHeight() + 6.0f * s),ImGui::ColorConvertFloat4ToU32(c.text_secondary),sub.c_str());
            ImGui::PushClipRect(ImVec2(tx,p.y),ImVec2(p.x + cw - 8.0f * s,p.y + chh),true);
            dl->AddText(ImVec2(tx,p.y + 14.0f * s + 2.0f * (ImGui::GetTextLineHeight() + 6.0f * s)),ImGui::ColorConvertFloat4ToU32(c.text_secondary),list.c_str());
            ImGui::PopClipRect();
            if(hov)
            {
                ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
                FHUI::Tooltip("The files that were on the map (also when they were not saved as a project; not the outputs of runs)");
            }
            if(clicked)
            {
                ReopenLastSession();
                close = true;
            }
            ImGui::Spacing();
            ImGui::Spacing();
        }

        //the hazards
        FHUI::SectionHeader("Map a hazard");
        FHUI::TextSecondary("%s",fhi18n::Tr("Choose a hazard, draw the area on the map and run. The data is found for you."));
        ImGui::Spacing();
        float x0 = ImGui::GetCursorPosX(), right = ImGui::GetContentRegionAvail().x + x0;
        bool first = true;
        for(const CommandLineProgram & prog : GetCommandLinePrograms())
        {
            std::string id = "AutoHazard" + prog.name.substr(prog.name.rfind("Fast",0) == 0? 4 : 0);
            if(GetToolRegistry().Find(id) == nullptr)
            {
                continue;
            }
            const std::string label = FHHazardLabel(prog.name);
            ImTextureID img = FHUI::HazardImage(prog.id);
            // as many in a row as fit
            if(!first)
            {
                ImGui::SameLine();
                if(ImGui::GetCursorPosX() + 76.0f * s > right) ImGui::NewLine();
            }
            first = false;
            if(img != 0 ? FHUI::RibbonImageButton(img,label.c_str(),false,prog.description.c_str()) : FHUI::RibbonButton(ICON_LC_ZAP,label.c_str(),false,prog.description.c_str()))
            {
                close = true;
                OpenTool(id);
            }
        }
        ImGui::Spacing();
        ImGui::Spacing();
        FHUI::SectionHeader("Or start with");
        // what can be started, each with what it is for; two in a row when there is room
        struct Start { const char * icon; const char * title; const char * detail; std::function<void()> act; };
        const std::vector<Start> starts = {
            {ICON_LC_FOLDER_OPEN,"Your own data","Open maps, shapes or tables",[this](){ AskOpenData(); }},
            {ICON_LC_FOLDER_KANBAN,"A project","Open a map that was saved with its layers",[this](){ OpenProjectDialog(2); }},
            {ICON_LC_WAVES,"A live flood","Watch the water flow while it is simulated",[this](){ OpenTool("SimulateFullFlood",true); }},
            {ICON_LC_FLASK_CONICAL,"The example data","A small valley to try the tools on",[this](){ LoadExampleData(); }},
            {ICON_LC_WRENCH,"A tool","Terrain, hydrology, statistics and more",[this](){ OpenPalette(); }},
            {ICON_LC_CODE,"A script","Repeat and automate the work",[this](){ SelectTab("Script"); }}};
        const float sp = ImGui::GetStyle().ItemSpacing.x, all = ImGui::GetContentRegionAvail().x;
        const int cols = all > 460.0f * s? 2 : 1;
        if(ImGui::BeginTable("##starts",cols,ImGuiTableFlags_SizingStretchSame | ImGuiTableFlags_NoPadOuterX,ImVec2(all - sp,0)))
        {
            for(const Start & st : starts)
            {
                ImGui::TableNextColumn();
                if(FHUI::ActionRow(st.icon,st.title,st.detail,nullptr,true))
                {
                    close = true;
                    st.act();
                }
            }
            ImGui::EndTable();
        }
        content_h = ImGui::GetCursorPosY();
    }
    ImGui::EndChild();

    //--- right: recent projects and files, with their pictures
    if(!stack) ImGui::SameLine(0.0f,gap);
    if(stack) ImGui::BeginChild("##start_right",ImVec2(0,0),ImGuiChildFlags_AutoResizeY);
    else ImGui::BeginChild("##start_right",ImVec2(0,body_h),false);
    {
        std::error_code ec;
        float avail = ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ScrollbarSize;
        int cols = std::max(2,(int)((avail + 12.0f * s) / (190.0f * s)));
        float cw = std::floor((avail - (cols - 1) * 12.0f * s) / cols);
        auto grid = [&](const char * kind, const char * header, const char * icon, size_t max)
        {
            std::vector<FHRecentEntry> list = FHRecent(kind);
            if(list.empty()) return;
            FHUI::SectionHeader(header);
            int n = 0;
            for(const FHRecentEntry & e : list)
            {
                if((size_t)(n) >= max) break;
                std::filesystem::path p(e.path);
                bool missing = !std::filesystem::exists(p,ec);
                if(n % cols != 0) ImGui::SameLine(0.0f,12.0f * s);
                std::string sub = missing? "not found" : AgoText(e.time);
                std::string folder = p.parent_path().filename().string();
                if(!folder.empty() && !missing) sub = folder + (sub.empty()? "" : "  ·  " + sub);
                int r = StartCard(e.path.c_str(),FHThumbnailPath(e.path),icon,p.filename().string(),sub,e.path,cw,missing);
                if(r == 2 || (r == 1 && missing))
                {
                    FHRecentForget(kind,e.path);
                }else if(r == 1)
                {
                    close = true;
                    if(std::string(kind) == "projects") m_Window->Command("MapProjectOpen(" + ScriptQuote(e.path) + ")");
                    else m_Window->Command("OpenFile(" + ScriptQuote(e.path) + ")");
                }
                n++;
            }
            ImGui::Spacing();
            ImGui::Spacing();
        };
        grid("projects","Recent projects",ICON_LC_FOLDER_KANBAN,(size_t)(cols) * 2);
        grid("files","Recent files",ICON_LC_FILE,(size_t)(cols) * 3);
        content_h = stack? content_h + ImGui::GetCursorPosY() : std::max(content_h,ImGui::GetCursorPosY());
    }
    ImGui::EndChild();
    if(stack) ImGui::EndChild();
    used_h = H - body_h + content_h + 8.0f * s;

    //--- footer: the websites, show at start
    ImGui::Separator();
    auto link = [&](const char * text, const char * url)
    {
        ImGui::PushStyleColor(ImGuiCol_Text,c.accent);
        ImGui::TextUnformatted(text);
        ImGui::PopStyleColor();
        if(ImGui::IsItemHovered())
        {
            ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            FHUI::Tooltip(url);
            ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
            ImGui::GetWindowDrawList()->AddLine(ImVec2(a.x,b.y),b,ImGui::ColorConvertFloat4ToU32(c.accent),1.0f);
        }
        if(ImGui::IsItemClicked())
        {
            FHOpenExternal(url);
        }
    };
    ImGui::AlignTextToFramePadding();
    FHUI::TextSecondary(ICON_LC_GLOBE);
    ImGui::SameLine();
    link("www.fasthazard.com","https://www.fasthazard.com");
    ImGui::SameLine(0.0f,18.0f * s);
    link("www.fastflood.org","https://www.fastflood.org");
    bool show = GeneralSettingsManager::getInstance().getSetting<std::string>("ShowStartPage","1") == "1";
    float cbw = ImGui::CalcTextSize("Show at start").x + ImGui::GetFrameHeight() + ImGui::GetStyle().ItemInnerSpacing.x;
    // on the line of the links at the right, or below them
    if(!footer_two) ImGui::SameLine(ImGui::GetWindowContentRegionMax().x - cbw);
    if(ImGui::Checkbox("Show at start",&show))
    {
        GeneralSettingsManager::getInstance().setSetting<std::string>("ShowStartPage",show? "1" : "0");
    }
    //a click outside it closes it (as a dialog: not the click that opened it, not in one of its menus); outside is
    //where the click is, not which window is hovered (a tooltip, an item over the edge or a window that the click
    //itself opens would count as outside, and a click on a card or button of the start page closed it)
    static int shown_frames = 0;
    shown_frames++;
    ImVec2 wmin = ImGui::GetWindowPos(), wmax(wmin.x + ImGui::GetWindowSize().x,wmin.y + ImGui::GetWindowSize().y);
    for(int b : {(int)(ImGuiMouseButton_Left),(int)(ImGuiMouseButton_Right)})
    {
        if(shown_frames <= 2 || !ImGui::IsMouseClicked(b) || ImGui::IsPopupOpen("",ImGuiPopupFlags_AnyPopupId))
        {
            continue;
        }
        ImVec2 p = ImGui::GetIO().MouseClickedPos[b];
        if(p.x < wmin.x || p.y < wmin.y || p.x > wmax.x || p.y > wmax.y)
        {
            close = true;
        }
    }
    ImGui::End();
    ImGui::PopStyleVar(2);
    if(close)
    {
        m_ShowStart = false;
        shown_frames = 0;
    }
}

// --- runs and simulations -----------------------------------------------------------------------------------------------

void FHShell::UpdateRuns()
{
    for(const auto & r : GetToolRunManager().Runs())
    {
        // the run that a form started: it takes what the form said to do with the results
        if(!m_PendingResults.empty() && m_RunsSeen.count(r->id) == 0 && m_RunResults.count(r->id) == 0)
        {
            std::string key = (r->tool_id == "TiledRun" && r->ctx)? r->ctx->args.GetText("tool","") : r->tool_id;
            auto pit = m_PendingResults.find(key);
            if(pit != m_PendingResults.end() && r->id > pit->second.start_after)
            {
                m_RunResults[r->id] = pit->second;
                m_PendingResults.erase(pit);
            }
        }
        if(r->State() == ToolRunState::Running || m_RunsSeen.count(r->id) > 0)
        {
            continue;
        }
        m_RunsSeen.insert(r->id);
        if(r->State() == ToolRunState::Done)
        {
            if(r->tool_id.rfind("AutoHazard", 0) == 0 && r->ctx)
            {
                BoundingBox area = r->ctx->args.Get<BoundingBox>("area", BoundingBox());
                std::vector<double> reg;
                std::ostringstream args;
                if(area.GetSizeX() > 0.0 && area.GetSizeY() > 0.0)
                {
                    reg = {area.GetMinX(), area.GetMaxY(), area.GetMaxX(), area.GetMinY()};
                    args << "area=" << area.GetMinX() << " " << area.GetMinY() << " " << area.GetMaxX() << " " << area.GetMaxY();
                }
                std::string proc = r->ctx->args.GetText("processes", "");
                if(!proc.empty()) args << "; processes=" << proc;
                double rp = r->ctx->args.GetNumber("return_period", 0.0);
                if(rp > 0.0) args << "; return_period=" << rp;
                std::string det = r->ctx->args.GetText("detail", "medium");
                if(!det.empty()) args << "; detail=" << det;
                nlohmann::json jb = {
                    {"p24h", true},
                    {"osmchanshape", true},
                    {"precalib", SimulationHistoryManager::InferHazardType(r->tool_id) == "flood"},
                    {"autohazard", {
                        {"bbox", reg},
                        {"processes", proc},
                        {"return_period", rp > 0.0 ? rp : 100.0},
                        {"detail", det},
                        {"resolution", det}
                    }}
                };
                //the folder of the results (the hazard models write a folder per run)
                std::string run_dir;
                for(const auto & o : r->ctx->Outputs())
                {
                    run_dir = o->GetMeta("run_dir","");
                    if(!run_dir.empty()) break;
                }
                std::error_code ec;
                if(run_dir.empty() && !r->ctx->result_text.empty() && std::filesystem::is_directory(r->ctx->result_text,ec))
                {
                    run_dir = r->ctx->result_text;
                }
                //all settings, to run it again as it was, and in the run folder (to view, or load in the form)
                {
                    std::string all;
                    nlohmann::json js = {{"tool",r->tool_id},{"name",r->tool_name},{"args",nlohmann::json::object()}};
                    for(const auto & kv : FHArgsTexts(r->ctx->args))
                    {
                        if(kv.second.find(';') == std::string::npos) all += (all.empty()? "" : "; ") + kv.first + "=" + kv.second;
                        js["args"][kv.first] = kv.second;
                    }
                    // what the form said to do with the results, so loading these settings gives the same
                    auto rr = m_RunResults.find(r->id);
                    if(rr != m_RunResults.end())
                    {
                        js["result"] = {{"save",rr->second.save},{"file",rr->second.named? rr->second.file : std::string()},{"add_to_map",rr->second.show}};
                    }
                    if(!all.empty())
                    {
                        args.str(all);
                    }
                    if(!run_dir.empty() && std::filesystem::is_directory(run_dir,ec))
                    {
                        std::ofstream sf((std::filesystem::path(run_dir) / "settings.json").string());
                        sf << js.dump(2);
                    }
                }
                GetSimulationHistory().RecordRun(r->tool_id, r->tool_name, args.str(), reg, jb, run_dir);
            }
            //the results to their file (as the form said), and to the map (as the form said, else as set)
            bool show_results = m_AutoShow;
            std::string saved_at;
            auto rit = m_RunResults.find(r->id);
            if(rit != m_RunResults.end())
            {
                show_results = rit->second.show;
                if(r->ctx) saved_at = SaveRunResults(*r->ctx,rit->second);
                m_RunResults.erase(rit);
            }
            int shown = 0;
            // a hazard model: its layers as they make sense for it, see PresentHazardResults
            if(show_results && r->ctx && PresentHazardResults(r->tool_id,r->ctx.get(),r->id,shown))
            {
                show_results = false;
            }
            if(show_results)
            {
                // the inputs a model wrote are hidden at first, unless the run made nothing else: a preview
                // a flood run: its flood depth is the one layer that is on when it is done
                auto is_depth = [](const std::string & name)
                {
                    std::string ln = name;
                    std::transform(ln.begin(),ln.end(),ln.begin(),[](unsigned char ch){ return (char)(std::tolower(ch)); });
                    return ln.find("water height") != std::string::npos || ln.find("flood depth") != std::string::npos || ln.find("water depth") != std::string::npos;
                };
                bool has_results = false, flood = false;
                for(const auto & o : r->ctx->Outputs())
                {
                    if(o->GetMeta("input","") != "1") has_results = true;
                    if(o->Kind() == DataKind::Raster && is_depth(o->Name())) flood = true;
                }
                // the bands of one image, as ApplyToBands makes them, as that image in its colors
                std::map<std::string,std::vector<std::shared_ptr<DataItem>>> images;
                for(const auto & o : r->ctx->Outputs())
                {
                    if(o->Kind() == DataKind::Raster && !o->GetMeta("image","").empty() && GetDataCatalog().Find(o->Name())) images[o->GetMeta("image","")].push_back(o);
                }
                for(auto & im : images)
                {
                    std::sort(im.second.begin(),im.second.end(),[](const auto & a, const auto & b) { return std::atoi(a->GetMeta("band","0").c_str()) < std::atoi(b->GetMeta("band","0").c_str()); });
                    if(im.second.size() >= 3 && m_Window->ShowImage(im.second,im.first,shown == 0) > 0) shown++;
                    else im.second.clear();
                }
                for(const auto & o : r->ctx->Outputs())
                {
                    auto iit = images.find(o->GetMeta("image",""));
                    if(iit != images.end() && !iit->second.empty()) continue;
                    if((o->Kind() == DataKind::Raster || o->Kind() == DataKind::Vector) && GetDataCatalog().Find(o->Name()))
                    {
                        // a flood run: the map goes to its flood depth; otherwise to the first result
                        bool depth = flood && o->Kind() == DataKind::Raster && is_depth(o->Name());
                        m_Window->ShowData(o,flood? depth : shown == 0);
                        std::string ln = o->Name();
                        std::transform(ln.begin(),ln.end(),ln.begin(),[](unsigned char ch){ return (char)(std::tolower(ch)); });
                        //(a flood run: all its outputs are added to the layers, only the flood depth is on; the others
                        //(velocity, discharge, boundary conditions, rivers, inputs) are there to switch on)
                        bool hide = flood? !depth :
                                    ((o->Kind() == DataKind::Vector && (ln.find("channel") != std::string::npos || ln.find("culvert") != std::string::npos || ln.find("river") != std::string::npos)) ||
                                     (has_results && o->GetMeta("input","") == "1") || (!has_results && shown > 0));
                        if(hide)
                        {
                            if(std::shared_ptr<UILayer> hl = m_Window->GetLayerByName(o->Name())) hl->SetActive(false);
                        }
                        shown++;
                    }
                }
            }
            //the hydrograph of a flood run as a chart
            {
                std::string rd;
                for(const auto & o : r->ctx->Outputs())
                {
                    rd = o->GetMeta("run_dir","");
                    if(!rd.empty()) break;
                }
                std::error_code ec;
                std::filesystem::path hp = std::filesystem::path(rd) / "hydrograph.csv";
                if(!rd.empty() && std::filesystem::exists(hp,ec))
                {
                    std::ifstream f(hp);
                    std::stringstream ss;
                    ss << f.rdbuf();
                    FHChart ch;
                    std::string err;
                    if(FHChartFromCsv(r->tool_name + ": hydrograph",ss.str(),"xlabel=Time (h); ylabel=Discharge (m3/s); note=At the place of the highest discharge",ch,err))
                    {
                        GetScriptCharts().Set(ch);
                        ShowPanel("charts");
                    }
                }
            }
            std::string done_text = shown > 0? std::to_string(shown) + (shown == 1? " layer added to the map" : " layers added to the map") : r->ctx->result_text;
            if(!saved_at.empty())
            {
                done_text += (done_text.empty()? "" : "; ") + std::string("saved in ") + saved_at;
            }
            Message(r->tool_name + " finished",done_text,1);
            // the card of its results, with what can be done with them
            m_ResultRun = r->id;
            m_ResultCard = true;
            m_ResultSimCard = false;
        }else if(r->State() == ToolRunState::Failed)
        {
            Message(r->tool_name + " failed",r->ctx->error,2);
        }
        m_RunResults.erase(r->id);
    }
}

bool FHShell::StartSimulation(const std::string & type, std::shared_ptr<ToolContext> ctx)
{
    m_Window->RemoveLiveMap();
    m_Window->RemoveLiveVectorField();
    m_Sim.reset(new SimulationRunner());
    m_SimSnap = SimulationSnapshot();
    m_SimCtx = ctx;
    // started from a form: what to do with the results when it is done
    m_SimResultPending = false;
    {
        auto pit = m_PendingResults.find(type);
        if(pit != m_PendingResults.end())
        {
            m_SimResult = pit->second;
            m_SimResultPending = true;
            m_PendingResults.erase(pit);
        }
    }
    m_SimSnapVersion = 0;
    m_SimNewLayer = true;
    m_SimSeek = -1.0;
    m_SimSeekShown = -2.0;
    m_ShowSeries = false;
    m_SeriesCount = 0;
    // the flood model has its own maps and runs; the other live models (debris flows, the coast, ...) show and keep
    // the maps they have (their first one at the start)
    bool flood = type == "SimulateFullFlood";
    if(ctx)
    {
        static int sim_run_index = 0;
        sim_run_index++;
        if(ctx->output_category.empty())
        {
            ctx->output_category = "Live run " + std::to_string(sim_run_index);
        }
        if(ctx->output_prefix.empty())
        {
            ctx->output_prefix = "run" + std::to_string(sim_run_index) + "_";
        }
        BoundingBox area = ctx->args.Get<BoundingBox>("area", BoundingBox());
        std::vector<double> reg;
        std::ostringstream args;
        if(area.GetSizeX() > 0.0 && area.GetSizeY() > 0.0)
        {
            reg = {area.GetMinX(), area.GetMaxY(), area.GetMaxX(), area.GetMinY()};
            args << "area=" << area.GetMinX() << " " << area.GetMinY() << " " << area.GetMaxX() << " " << area.GetMaxY();
        }
        std::string proc = ctx->args.GetText("processes", "flashflood");
        double rp = ctx->args.GetNumber("return_period", 100.0);
        std::string det = ctx->args.GetText("detail", "medium");
        double st = ctx->args.GetNumber("simulation_time", 2.0);
        args << "; processes=" << proc << "; return_period=" << rp << "; detail=" << det << "; simulation_time=" << st;
        nlohmann::json jb = {
            {"dynamic", 1},
            {"sim_time_h", st},
            {"p24h", true},
            {"osmchanshape", true},
            {"precalib", true},
            {"autohazard", {
                {"bbox", reg},
                {"processes", proc},
                {"return_period", rp},
                {"detail", det},
                {"resolution", det}
            }}
        };
        if(flood) GetSimulationHistory().RecordRun(type, "Live run " + std::to_string(sim_run_index), args.str(), reg, jb);
    }
    if(!flood)
    {
        m_SimShow.clear();
    }else
    {
        if(m_SimShow.empty())
        {
            m_SimShow = "Water height";
        }
        m_Sim->SetHistoryMaps({"Water height","Velocity","Velocity X","Velocity Y"});
    }
    bool ok = m_Sim->Start(type,ctx,true);
    if(!ok)
    {
        Message("Simulation not started",ctx->error,2);
    }
    m_Drawer = Drawer::Simulation;
    return ok;
}

void FHShell::SimulationControl(const std::string & what)
{
    if(!m_Sim)
    {
        return;
    }
    if(what == "play") m_Sim->Play();
    else if(what == "pause") m_Sim->Pause();
    else if(what == "step") m_Sim->StepOnce();
    else if(what == "stop") m_Sim->Stop();
}

void FHShell::ShowTimeSeries(double lon, double lat)
{
    m_SeriesLon = lon;
    m_SeriesLat = lat;
    m_ShowSeries = true;
    //the values of the new point (also when the simulation does not change any more)
    m_SeriesMap.clear();
}

// a raster as the heights of the 3D view; empty: back to the terrain of the settings
void FHShell::UseLayerAsTerrain(const std::string & name)
{
    FHTerrain & terr = m_Window->GetMapWidget()->Terrain();
    if(name.empty())
    {
        std::string ts = GeneralSettingsManager::getInstance().getSetting<std::string>("Terrain3D","");
        terr.source_auto = ts.empty();
        try { terr.source = ts.empty()? FHTerrain::Open : std::stoi(ts); } catch(...) { terr.source = FHTerrain::Open; }
        terr.layer.clear();
        m_TerrainLayerData = nullptr;
        return;
    }
    terr.layer = name;
    terr.source = FHTerrain::Layer;
    terr.source_auto = false;
    terr.Invalidate();
    if(!m_Window->m_Is3D)
    {
        Message("3D view","The heights of the 3D view are now " + name + " (key 3, or drag the map with the right mouse button)",0);
    }
}

// a raster was edited: the heights of the 3D view follow when they are made from it
void FHShell::TerrainLayerEdited(const std::string & name)
{
    if(!m_Window || !m_Window->GetMapWidget())
    {
        return;
    }
    FHTerrain & terr = m_Window->GetMapWidget()->Terrain();
    if(terr.source == FHTerrain::Layer && terr.layer == name)
    {
        terr.Invalidate();
    }
}

// the live simulation is done or stopped: its results saved and added to the map as its form said
void FHShell::FinishSimulationResults()
{
    if(!m_SimResultPending || !m_Sim || !m_SimCtx)
    {
        return;
    }
    SimulationRunner::State st = m_Sim->GetState();
    if(st == SimulationRunner::State::Failed)
    {
        m_SimResultPending = false;
        return;
    }
    if(st != SimulationRunner::State::Done && st != SimulationRunner::State::Stopped)
    {
        return;
    }
    m_SimResultPending = false;
    std::string saved_at = SaveRunResults(*m_SimCtx,m_SimResult);
    int shown = 0;
    // as the results of the flood models: the maximum water height on, the peak velocity as arrows on top, the rest in
    //the layers to switch on; the card of the results with its layers, profile and time series
    if(m_SimResult.show && PresentHazardResults(m_Sim->TypeId(),m_SimCtx.get(),FH_RESULT_SIM_KEY,shown))
    {
        if(!m_ResultArrowLayer.empty()) m_Window->RemoveLiveVectorField();
        m_ResultSimCard = true;
        m_ResultCard = true;
        m_ResultLinesFor = 0;
    }else if(m_SimResult.show)
    {
        for(const auto & o : m_SimCtx->Outputs())
        {
            if((o->Kind() != DataKind::Raster && o->Kind() != DataKind::Vector) || !GetDataCatalog().Find(o->Name()) || m_Window->GetLayerByName(o->Name()))
            {
                continue;
            }
            m_Window->ShowData(o,false);
            // on at once the water height and the velocity, the others in the layers to switch on
            std::string ln = o->Name();
            std::transform(ln.begin(),ln.end(),ln.begin(),[](unsigned char ch){ return (char)(std::tolower(ch)); });
            bool on = ln.find("water height") != std::string::npos || ln.find("velocity") != std::string::npos;
            if(!on)
            {
                if(std::shared_ptr<UILayer> hl = m_Window->GetLayerByName(o->Name())) hl->SetActive(false);
            }
            shown++;
        }
    }
    if(!saved_at.empty() || shown > 0)
    {
        std::string text = shown > 0? std::to_string(shown) + (shown == 1? " layer added to the map" : " layers added to the map") : std::string();
        if(!saved_at.empty()) text += (text.empty()? "" : "; ") + std::string("saved in ") + saved_at;
        Message("Simulation results",text,1);
    }
}

void FHShell::UpdateSimulation()
{
    if(!m_Sim)
    {
        return;
    }
    FinishSimulationResults();
    size_t v = m_Sim->SnapshotVersion();
    bool fresh = v != m_SimSnapVersion && v != 0;
    if(fresh)
    {
        m_SimSnapVersion = v;
        m_SimSnap = m_Sim->Snapshot();
        // a map this simulation does not have (another model before it): its first map
        if(!m_SimSnap.names.empty() && std::find(m_SimSnap.names.begin(),m_SimSnap.names.end(),m_SimShow) == m_SimSnap.names.end())
        {
            m_SimShow = m_SimSnap.names[0];
            m_SimNewLayer = true;
        }
    }
    if(m_SimSeek >= 0.0)
    {
        //a frame of the history
        if(std::fabs(m_SimSeek - m_SimSeekShown) > 1e-9)
        {
            double t = 0.0;
            std::shared_ptr<GeoMapf> f = m_Sim->HistoryFrame(m_SimShow,m_SimSeek * 3600.0,&t);
            if(f)
            {
                m_Window->ShowLiveMap(f.get(),m_SimShow,m_SimNewLayer);
                if(m_SimShowVectors && m_SimShow != "Velocity X" && m_SimShow != "Velocity Y")
                {
                    std::shared_ptr<GeoMapf> vx = m_Sim->HistoryFrame("Velocity X",m_SimSeek * 3600.0);
                    std::shared_ptr<GeoMapf> vy = m_Sim->HistoryFrame("Velocity Y",m_SimSeek * 3600.0);
                    if(vx && vy)
                    {
                        m_Window->ShowLiveVectorField(vx.get(),vy.get(),"Flow velocity",m_SimNewLayer);
                    }
                }else
                {
                    m_Window->RemoveLiveVectorField();
                }
                m_SimNewLayer = false;
            }
            m_SimSeekShown = m_SimSeek;
        }
        return;
    }
    if(!fresh && !m_SimNewLayer)
    {
        return;
    }
    GeoMapf * live_vx = nullptr, * live_vy = nullptr;
    for(size_t i = 0; i < m_SimSnap.names.size() && i < m_SimSnap.maps.size(); i++)
    {
        if(m_SimSnap.names[i] == "Velocity X") live_vx = m_SimSnap.maps[i].get();
        if(m_SimSnap.names[i] == "Velocity Y") live_vy = m_SimSnap.maps[i].get();
    }
    for(size_t i = 0; i < m_SimSnap.names.size() && i < m_SimSnap.maps.size(); i++)
    {
        if(m_SimSnap.names[i] == m_SimShow && m_SimSnap.maps[i])
        {
            std::string unit = i < m_SimSnap.units.size()? m_SimSnap.units[i] : std::string();
            m_Window->ShowLiveMap(m_SimSnap.maps[i].get(),m_SimSnap.names[i] + (unit.empty()? "" : " (" + unit + ")"),m_SimNewLayer);
            if(m_SimShowVectors && m_SimShow != "Velocity X" && m_SimShow != "Velocity Y" && live_vx != nullptr && live_vy != nullptr)
            {
                m_Window->ShowLiveVectorField(live_vx,live_vy,"Flow velocity",m_SimNewLayer);
            }else
            {
                m_Window->RemoveLiveVectorField();
            }
            m_SimNewLayer = false;
        }
    }
}

#endif

#if FF_HAS_VISUAL
// --- menu of a right click on the map -----------------------------------------------------------------------------------

static std::string FHDMS(double v, bool lat)
{
    char hemi = lat? (v >= 0? 'N' : 'S') : (v >= 0? 'E' : 'W');
    double a = std::fabs(v);
    int d = (int)(a);
    int m = (int)((a - d) * 60.0);
    double sec = ((a - d) * 60.0 - m) * 60.0;
    char b[64];
    std::snprintf(b,sizeof(b),"%d\xC2\xB0%02d'%05.2f\"%c",d,m,sec,hemi);
    return b;
}

void FHShell::DrawMapContextMenu()
{
    const FHUI::Palette & c = FHUI::Colors();
    float s = FHUI::Scale();
    if(m_ContextPending)
    {
        m_ContextPending = false;
        ProbeAt(m_ContextLon,m_ContextLat);
        ImGui::OpenPopup("##mapcontext");
    }
    FHUI::CapNextWindow();
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(12.0f * s,10.0f * s));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,ImVec2(8.0f * s,5.0f * s));
    bool open = ImGui::BeginPopup("##mapcontext");
    ImGui::PopStyleVar(2);
    if(!open)
    {
        return;
    }
    double lon = m_ContextLon, lat = m_ContextLat;
    char ll[96], ln[96];
    std::snprintf(ll,sizeof(ll),"%.6f, %.6f",lat,lon);
    std::snprintf(ln,sizeof(ln),"%.6f %.6f",lon,lat);
    //a header of a part of the menu: small capitals with a line
    auto section = [&c, s](const char * t)
    {
        ImGui::Dummy(ImVec2(0,3.0f * s));
        ImGui::PushFont(FHUI::Font(FHUI::FontSmall));
        std::string up = t;
        for(char & ch : up) ch = (char)(std::toupper((unsigned char)(ch)));
        ImGui::TextColored(c.text_disabled,"%s",up.c_str());
        ImGui::PopFont();
        ImVec2 p0 = ImGui::GetCursorScreenPos();
        ImGui::GetWindowDrawList()->AddLine(ImVec2(p0.x,p0.y - 1.0f * s),ImVec2(p0.x + ImGui::GetContentRegionAvail().x,p0.y - 1.0f * s),ImGui::ColorConvertFloat4ToU32(c.border));
        ImGui::Dummy(ImVec2(0,1.0f * s));
    };
    auto copy = [this](const std::string & t)
    {
        ImGui::SetClipboardText(t.c_str());
        Message("Copied",t,0);
    };

    //the place: coordinates with quick copy buttons
    ImGui::TextColored(c.accent,"%s",ICON_LC_MAP_PIN);
    ImGui::SameLine();
    ImGui::BeginGroup();
    ImGui::PushFont(FHUI::Font(FHUI::FontBold));
    ImGui::TextUnformatted(ll);
    ImGui::PopFont();
    ImGui::TextColored(c.text_secondary,"%s  %s",FHDMS(lat,true).c_str(),FHDMS(lon,false).c_str());
    ImGui::EndGroup();
    ImGui::SameLine(0,16.0f * s);
    if(FHUI::IconButton(ICON_LC_COPY,"Copy latitude, longitude"))
    {
        copy(ll);
        ImGui::CloseCurrentPopup();
    }

    //what is here
    section("At this place");
    DrawProbe();

    //the map
    section("Map");
    if(ImGui::MenuItem(ICON_LC_LOCATE "  Center the map here"))
    {
        BoundingBox v;
        if(m_Window->GetViewRegionWGS84(v))
        {
            double hw = 0.5 * (v.GetMaxX() - v.GetMinX()), hh = 0.5 * (v.GetMaxY() - v.GetMinY());
            std::ostringstream o;
            o.precision(10);
            o << "MapZoom(Region(" << lon - hw << ", " << lon + hw << ", " << lat - hh << ", " << lat + hh << "))";
            m_Window->Command(o.str());
        }
    }
    if(ImGui::MenuItem(ICON_LC_PLUS "  Zoom in here"))
    {
        BoundingBox v;
        if(m_Window->GetViewRegionWGS84(v))
        {
            double hw = 0.25 * (v.GetMaxX() - v.GetMinX()), hh = 0.25 * (v.GetMaxY() - v.GetMinY());
            std::ostringstream o;
            o.precision(10);
            o << "MapZoom(Region(" << lon - hw << ", " << lon + hw << ", " << lat - hh << ", " << lat + hh << "))";
            m_Window->Command(o.str());
        }
    }
    if(m_ShowArea && ImGui::MenuItem(ICON_LC_X "  Clear the area")) ClearArea();
    if(ImGui::MenuItem(ICON_LC_SQUARE_DASHED "  Area of 5 km around this point"))
    {
        double dlat = 2500.0/111320.0, dlon = dlat/std::max(0.05,std::cos(lat * M_PI/180.0));
        m_Area = BoundingBox(lon - dlon,lon + dlon,lat - dlat,lat + dlat);
        m_ShowArea = true;
        if(m_Form)
        {
            for(const ToolParam & p : m_Form->tool.params)
            {
                if(p.type == ParamType::Region)
                {
                    m_Form->fields[p.name].region = m_Area;
                    m_Form->fields[p.name].has_region = true;
                    m_Form->fields[p.name].set = true;
                }
            }
        }
    }

    //analysis here
    bool climate = FHGetAppConfig().climate;
    if(m_Sim || climate)
    {
        section("Analysis");
    }
    if(m_Sim && ImGui::MenuItem(ICON_LC_CHART_LINE "  Time series of the simulation here"))
    {
        std::ostringstream o;
        o.precision(10);
        o << "TimeSeries(" << lon << ", " << lat << ")";
        m_Window->Command(o.str());
    }
    if(climate && ImGui::BeginMenu(ICON_LC_THERMOMETER "  Climate and extremes here"))
    {
        for(const char * h : {"climate","wind","heat","hail","discharge","rain"})
        {
            if(ImGui::MenuItem(h))
            {
                m_ClimateHazard = h;
                ShowDrawer(Drawer::Climate);
                ClimateAt(lon,lat);
            }
        }
        ImGui::EndMenu();
    }

    //the items of the modules
    bool sep = false;
    for(const FHModule & m : FHModules())
    {
        for(const FHContextItem & it : m.context)
        {
            if(!sep)
            {
                section("Tools");
                sep = true;
            }
            if(ImGui::MenuItem(it.label.c_str()) && it.run)
            {
                it.run(lon,lat);
            }
        }
    }

    //copy and share
    section("Copy and share");
    if(ImGui::BeginMenu(ICON_LC_CLIPBOARD "  Copy the coordinates"))
    {
        if(ImGui::MenuItem("Latitude, longitude",ll)) copy(ll);
        if(ImGui::MenuItem("Longitude latitude (x y)",ln)) copy(ln);
        std::string d = FHDMS(lat,true) + " " + FHDMS(lon,false);
        if(ImGui::MenuItem("Degrees, minutes, seconds",d.c_str())) copy(d);
        double x = 0.0, y = 0.0;
        if(m_Window->WGS84ToMap(lon,lat,x,y))
        {
            char xy[96];
            std::snprintf(xy,sizeof(xy),"%.2f %.2f",x,y);
            std::string label = "In map coordinates (" + m_Window->GetMapWidget()->GetProjection().GetName() + ")";
            if(ImGui::MenuItem(label.c_str(),xy)) copy(xy);
        }
        ImGui::EndMenu();
    }
    if(ImGui::MenuItem(ICON_LC_GLOBE "  Link to OpenStreetMap"))
    {
        char url[160];
        std::snprintf(url,sizeof(url),"https://www.openstreetmap.org/?mlat=%.6f&mlon=%.6f#map=15/%.6f/%.6f",lat,lon,lat,lon);
        ImGui::SetClipboardText(url);
        Message("Link copied","Paste it in a browser",0);
    }
    if(ImGui::MenuItem(ICON_LC_TERMINAL "  Insert in the script console"))
    {
        std::ostringstream o;
        o.precision(10);
        o << lon << ", " << lat;
        m_ConsoleInput += o.str();
        ShowDrawer(Drawer::Console);
    }
    ImGui::EndPopup();
}

// --- legend -------------------------------------------------------------------------------------------------------------

// the colors of the top raster layer with its range, and its value at the cursor (rasters of the catalog are read in
// memory, cloud optimized geotiffs from the file on a thread when the cursor rests)
// adding a tile server as background: a name and an address; typing a name (esri, google, carto, ...) lists the known
// servers of that name, choosing one fills the address
void FHShell::DrawTileServerAdd(float width)
{
    const FHUI::Palette & c = FHUI::Colors();
    ImGui::TextColored(c.text_secondary,"A tile server ({z}, {x} and {y} in the address)");
    ImGui::SetNextItemWidth(width);
    ImGui::InputTextWithHint("##bmtitle2","Name (try esri, google, carto, osm)",&m_BaseMapTitle);
    //the known servers that match what is typed
    if(!m_BaseMapTitle.empty())
    {
        std::string q = m_BaseMapTitle;
        std::transform(q.begin(),q.end(),q.begin(),[](unsigned char ch){ return (char)(std::tolower(ch)); });
        std::vector<BaseMapInfo> known = GetBaseMapPresets();
        for(const BaseMapInfo & b : GetBaseMaps())
        {
            if(b.open && b.id.rfind("custom",0) != 0) known.push_back(b);
        }
        int shown = 0;
        for(const BaseMapInfo & b : known)
        {
            std::string t = b.title + " " + b.id + " " + b.url;
            std::transform(t.begin(),t.end(),t.begin(),[](unsigned char ch){ return (char)(std::tolower(ch)); });
            if(t.find(q) == std::string::npos || b.title == m_BaseMapTitle || shown >= 8)
            {
                continue;
            }
            shown++;
            if(ImGui::Selectable((std::string(ICON_LC_MAP "  ") + b.title).c_str(),false,ImGuiSelectableFlags_NoAutoClosePopups,ImVec2(width,0)))
            {
                m_BaseMapTitle = b.title;
                m_BaseMapUrl = b.url;
            }
            FHUI::Tooltip((b.url + (b.terms.empty()? std::string() : "\n" + b.terms)).c_str());
        }
    }
    ImGui::SetNextItemWidth(width);
    ImGui::InputTextWithHint("##bmurl2","https://.../{z}/{x}/{y}.png",&m_BaseMapUrl);
    bool ok = m_BaseMapUrl.find("{z}") != std::string::npos && m_BaseMapUrl.find("{x}") != std::string::npos && m_BaseMapUrl.find("{y}") != std::string::npos;
    ImGui::BeginDisabled(!ok);
    if(FHUI::PrimaryButton("Add and show",ImVec2(width,0)))
    {
        std::string title = m_BaseMapTitle.empty()? std::string("My tiles") : m_BaseMapTitle;
        //a known server: added as that (with its terms and attribution), else as a server of the user
        bool known = false;
        for(const BaseMapInfo & b : GetBaseMapPresets())
        {
            if(b.url == m_BaseMapUrl)
            {
                AddBaseMapPreset(b.id);
                m_Window->Command("MapBasemap(" + ScriptQuote(b.id) + ")");
                known = true;
            }
        }
        if(!known)
        {
            AddCustomBaseMap(title,m_BaseMapUrl);
            m_Window->Command("MapBasemap(" + ScriptQuote(title) + ")");
        }
        m_BaseMapUrl.clear();
        m_BaseMapTitle.clear();
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndDisabled();
    if(!ok && !m_BaseMapUrl.empty())
    {
        ImGui::TextColored(c.error,"The address needs {z}, {x} and {y}");
    }
}

void FHShell::DrawBaseMapMenu()
{
    const FHUI::Palette & c = FHUI::Colors();
    float s = FHUI::Scale();
    std::string def = GetDefaultBaseMap();
    std::vector<BaseMapInfo> maps = GetBaseMaps();
    bool others = false;
    for(const BaseMapInfo & bm : maps)
    {
        if(!bm.open && !others)
        {
            //the maps of other providers: their terms apply
            ImGui::Separator();
            ImGui::TextColored(c.text_secondary,"Added (terms of the provider)");
            others = true;
        }
        std::string label = bm.title + (bm.id == def? "   " ICON_LC_STAR : "");
        if(ImGui::MenuItem(label.c_str(),nullptr,m_Window->m_BaseMap == bm.id))
        {
            m_Window->Command("MapBasemap(" + ScriptQuote(bm.id) + ")");
        }
        if(!bm.terms.empty() || !bm.attribution.empty())
        {
            FHUI::Tooltip(((bm.terms.empty()? std::string() : bm.terms + "\n") + bm.attribution).c_str());
        }
    }
    if(ImGui::MenuItem("None",nullptr,m_Window->m_BaseMap == "none"))
    {
        m_Window->Command("MapBasemap(\"none\")");
    }
    ImGui::Separator();
    bool cur_is_map = m_Window->m_BaseMap != "none" && !m_Window->m_BaseMap.empty();
    if(ImGui::MenuItem(ICON_LC_STAR "  Use the current map at the start",nullptr,false,cur_is_map && m_Window->m_BaseMap != def))
    {
        SetDefaultBaseMap(m_Window->m_BaseMap);
        Message("Background map","Shown at the start from now on",0);
    }
    // (in place, not in a menu beside this one, which a phone has no room for and a finger does not keep open)
    if(FHUI::BeginSection("##addbasemap",ICON_LC_PLUS,"Add a background map",nullptr,false))
    {
        ImGui::TextColored(c.text_secondary,"Other providers (their terms apply)");
        for(const BaseMapInfo & p : GetBaseMapPresets())
        {
            bool have = false;
            for(const BaseMapInfo & bm : maps) have = have || bm.id == p.id;
            if(have) continue;
            if(ImGui::MenuItem(p.title.c_str()))
            {
                AddBaseMapPreset(p.id);
                m_Window->Command("MapBasemap(" + ScriptQuote(p.id) + ")");
            }
            FHUI::Tooltip(p.terms.c_str());
        }
        ImGui::Separator();
        DrawTileServerAdd(std::min(320.0f * s,ImGui::GetIO().DisplaySize.x - 80.0f * s));
        FHUI::EndSection();
    }
    bool removable = false;
    for(const BaseMapInfo & bm : maps)
    {
        removable = removable || (bm.id == m_Window->m_BaseMap && (!bm.open || bm.id.rfind("custom",0) == 0));
    }
    if(removable && ImGui::MenuItem(ICON_LC_TRASH_2 "  Remove the current map from the list"))
    {
        std::string id = m_Window->m_BaseMap;
        RemoveBaseMap(id);
        m_Window->Command("MapBasemap(" + ScriptQuote(GetDefaultBaseMap()) + ")");
    }
}

void FHShell::DrawLegend()
{
    const FHUI::Palette & c = FHUI::Colors();
    float s = FHUI::Scale();
    std::vector<std::shared_ptr<UILayer>> layers = m_Window->Layers();
    std::shared_ptr<UILayer> top;
    bool top_cog = false;
    for(int i = (int)(layers.size()) - 1; i >= 0 && !top; i--)
    {
        std::shared_ptr<UILayer> l = layers[i];
        if(!l->IsActive())
        {
            continue;
        }
        MapLayerStyle * st = l->GetStyleRP();
        std::string tn = l->GetTypeName();
        FFUIWindow::CogLayer cogl;
        bool is_cog = m_Window->GetCogLayer(l->GetName(),cogl);
        // vector tiles have no color scale
        bool is_pmtiles = dynamic_cast<MapPMTilesLayer *>(l.get()) != nullptr;
        bool raster_like = st != nullptr && !st->m_IsRGB && !is_pmtiles && (is_cog || (tn != "webrasterlayer" && tn.find("vector") == std::string::npos && tn.find("shape") == std::string::npos));
        if(raster_like && tn.find("3d") == std::string::npos)
        {
            top = l;
            top_cog = is_cog;
        }
    }
    if(!top)
    {
        return;
    }
    std::string name = top->GetName();
    MapLayerStyle * st = top->GetStyleRP();
    //the range of the colors: as set, as found by the layer, or of the data
    double mn = st->m_Intervalb1.m_min, mx = st->m_Intervalb1.m_max;
    std::shared_ptr<DataItem> di = GetDataCatalog().Find(name);
    GeoMapf * dm = di? di->As<GeoMapf>() : nullptr;
    if(!(mx > mn) && dm != nullptr)
    {
        auto it = m_LegendRanges.find(name);
        if(it == m_LegendRanges.end())
        {
            double a0 = 1e300, a1 = -1e300;
            FOR_ROW_COL_MV(dm)
            {
                double v = dm->data[r][c];
                if(std::isfinite(v))
                {
                    a0 = std::min(a0,v);
                    a1 = std::max(a1,v);
                }
            }
            it = m_LegendRanges.insert({name,{a0,a1}}).first;
        }
        mn = it->second.first;
        mx = it->second.second;
    }
    //the value at the cursor
    if(m_LegendLayer != name)
    {
        m_LegendLayer = name;
        m_LegendHasValue = false;
        m_LegendLon = m_LegendLat = 1e300;
    }
    if(m_CursorOnMap)
    {
        if(dm != nullptr)
        {
            double x = m_CursorLon, y = m_CursorLat;
            FHToCogCrs(dm->GetProjection().GetWKT(),4326,x,y);
            int col = (int)(std::floor((x - dm->west())/dm->cellSizeX()));
            int row = (int)(std::floor((y - dm->north())/dm->cellSizeY()));
            m_LegendHasValue = false;
            if(row >= 0 && col >= 0 && row < dm->nrRows() && col < dm->nrCols() && !pcr::isMV(dm->data[row][col]))
            {
                m_LegendValue = dm->data[row][col];
                m_LegendHasValue = true;
            }
        }else if(top_cog && !m_LegendBusy && !ImGui::IsMouseDragging(ImGuiMouseButton_Left) && ImGui::GetIO().MouseDelta.x == 0.0f && ImGui::GetIO().MouseDelta.y == 0.0f &&
                 (std::fabs(m_CursorLon - m_LegendLon) > 1e-9 || std::fabs(m_CursorLat - m_LegendLat) > 1e-9))
        {
            m_LegendBusy = true;
            m_LegendLon = m_CursorLon;
            m_LegendLat = m_CursorLat;
            double lon = m_CursorLon, lat = m_CursorLat;
            FFUIWindow * w = m_Window;
            FHRunInBackground([this, w, name, lon, lat]()
            {
                double v = 0.0;
                bool ok = w->CogValueAt(name,lon,lat,v);
                UIPost([this, name, ok, v]()
                {
                    m_LegendBusy = false;
                    if(m_LegendLayer == name)
                    {
                        m_LegendHasValue = ok;
                        m_LegendValue = v;
                    }
                });
            },"a lookup of a place");
        }
    }
    //a card above the scale bar
    float w = 220.0f * s;
    float x0 = m_MapMin.x + 14.0f * s;
    float y1 = MapBottom() - 52.0f * s;
    ImGui::SetNextWindowPos(ImVec2(x0,y1),ImGuiCond_Always,ImVec2(0.0f,1.0f));
    ImGui::SetNextWindowSize(ImVec2(w,0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(10.0f * s,8.0f * s));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding,6.0f * s);
    ImGui::PushStyleColor(ImGuiCol_WindowBg,ImVec4(c.surface.x,c.surface.y,c.surface.z,0.92f));
    ImGui::Begin("##legend",nullptr,ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_AlwaysAutoResize);
    ImGui::PushFont(FHUI::Font(FHUI::FontSmall));
    std::string title = name;
    if(top_cog)
    {
        FFUIWindow::CogLayer cogl;
        if(m_Window->GetCogLayer(name,cogl) && cogl.bands > 1)
        {
            title += "  (" + (cogl.band < (int)(cogl.labels.size()) && !cogl.labels[cogl.band].empty()? cogl.labels[cogl.band] : "band " + std::to_string(cogl.band + 1)) + ")";
        }
    }
    if(title.size() > 40)
    {
        title = title.substr(0,37) + "...";
    }
    ImGui::TextUnformatted(title.c_str());
    ImVec2 p = ImGui::GetCursorScreenPos();
    float bw = w - 20.0f * s, bh = 10.0f * s;
    ImDrawList * dl = ImGui::GetWindowDrawList();
    int n = 48;
    for(int k = 0; k < n; k++)
    {
        ColorF cf = st->m_ColorGradientb1.ColorAt((k + 0.5f)/n);
        if(st->m_IsRasterDualVector)
        {
            //the colors of the arrows (as in the shader: by the square root of the speed)
            float t = std::sqrt((k + 0.5f)/n);
            const float cs[4][3] = {{0.75f,0.96f,1.0f},{1.0f,0.92f,0.25f},{1.0f,0.48f,0.08f},{0.95f,0.12f,0.15f}};
            int i0 = t < 0.35f? 0 : (t < 0.70f? 1 : 2);
            float a0 = i0 == 0? 0.0f : (i0 == 1? 0.35f : 0.70f);
            float f = std::min(1.0f,(t - a0)/(i0 == 2? 0.30f : 0.35f));
            cf = ColorF(cs[i0][0] + (cs[i0 + 1][0] - cs[i0][0]) * f,cs[i0][1] + (cs[i0 + 1][1] - cs[i0][1]) * f,cs[i0][2] + (cs[i0 + 1][2] - cs[i0][2]) * f,1.0f);
        }
        dl->AddRectFilled(ImVec2(p.x + bw * k/n,p.y),ImVec2(p.x + bw * (k + 1)/n + 0.5f,p.y + bh),ImGui::ColorConvertFloat4ToU32(ImVec4(cf.r,cf.g,cf.b,std::max(0.15f,cf.a))));
    }
    dl->AddRect(p,ImVec2(p.x + bw,p.y + bh),ImGui::ColorConvertFloat4ToU32(c.border));
    //the value at the cursor as a mark on the bar
    if(m_LegendHasValue && mx > mn && m_CursorOnMap)
    {
        float f = (float)(std::min(1.0,std::max(0.0,(m_LegendValue - mn)/(mx - mn))));
        float mxp = p.x + bw * f;
        dl->AddTriangleFilled(ImVec2(mxp - 4.0f * s,p.y - 4.0f * s),ImVec2(mxp + 4.0f * s,p.y - 4.0f * s),ImVec2(mxp,p.y + 2.0f * s),ImGui::ColorConvertFloat4ToU32(c.text));
    }
    ImGui::Dummy(ImVec2(bw,bh + 2.0f * s));
    if(mx > mn)
    {
        std::string a = FHChartNumber(mn), b = FHChartNumber(mx);
        ImGui::TextColored(c.text_secondary,"%s",a.c_str());
        ImGui::SameLine(bw + 10.0f * s - ImGui::CalcTextSize(b.c_str()).x);
        ImGui::TextColored(c.text_secondary,"%s",b.c_str());
    }
    if(m_CursorOnMap)
    {
        if(m_LegendHasValue)
        {
            ImGui::Text("%s  %s",ICON_LC_CROSSHAIR,FHChartNumber(m_LegendValue).c_str());
        }else
        {
            ImGui::TextColored(c.text_disabled,"%s  %s",ICON_LC_CROSSHAIR,m_LegendBusy? "..." : "no value");
        }
    }
    ImGui::PopFont();
    ImGui::End();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(2);
}

#endif

// --- measuring stations -------------------------------------------------------------------------------------------------

// the color of the stations of a kind (as the website: discharge cyan, rainfall orange)
static ColorF FHStationColor(const std::string & kind)
{
    if(kind == "rain") return ColorF(0.976f,0.451f,0.086f,1.0f);
    if(kind == "discharge") return ColorF(0.024f,0.714f,0.831f,1.0f);
    if(kind == "heat") return ColorF(0.937f,0.267f,0.267f,1.0f);
    return ColorF(0.545f,0.361f,0.965f,1.0f);
}

void FHShell::SetStationsVisible(const std::string & kind, bool on)
{
    const FHStationSet * set = nullptr;
    for(const FHStationSet & s : FHStationSets()) if(s.id == kind) set = &s;
    if(set == nullptr) return;
    if(std::shared_ptr<UILayer> l = m_Window->GetLayerByName(set->name))
    {
        l->SetActive(on);
        return;
    }
    if(!on || m_StationState[kind] == 1) return;
    //the stations straight from their tiles: only the tiles of the view are read, as they are needed
    m_StationState[kind] = 1;
    FHStationSet copy = *set;
    FHRunInBackground([this, copy]()
    {
        auto arc = std::make_shared<PMTiles::PMTilesArchive>(copy.url);
        bool ok = false;
        try { ok = arc->Initialize() && arc->IsValid(); } catch(...) { ok = false; }
        std::string err = ok? std::string() : (arc->Error().empty()? std::string("could not open ") + copy.url : arc->Error());
        UIPost([this, copy, arc, ok, err]()
        {
            if(!ok)
            {
                m_StationState[copy.id] = 3;
                m_StationError[copy.id] = err;
                Message("Could not show the stations",copy.name + ": " + err,2);
                return;
            }
            auto l = std::make_shared<MapPMTilesLayer>(arc);
            l->SetName(copy.name);
            ColorF c = FHStationColor(copy.id);
            l->m_PointColor = c;
            l->m_FillColor = c;
            l->m_LineColor = c;
            l->m_PointSize = 12.0f;
            l->m_KeepFeatures = true;
            l->GetStyleRP()->m_transparency = 0.0;
            m_Window->AddLayer(l);
            m_StationState[copy.id] = 2;
        });
    },"opening a tile archive");
}

void FHShell::DrawStationsMenu()
{
    const FHUI::Palette & c = FHUI::Colors();
    if(!FHBeginRibbonPopup("##stations")) return;
    ImGui::TextColored(c.text_secondary,"Measuring stations on the map");
    ImGui::Separator();
    bool all = true;
    for(const FHStationSet & s : FHStationSets())
    {
        std::shared_ptr<UILayer> l = m_Window->GetLayerByName(s.name);
        bool on = l && l->IsActive();
        all = all && on;
        ImGui::PushID(s.id.c_str());
        ColorF col = FHStationColor(s.id);
        // a dot in the color of the kind
        ImVec2 p = ImGui::GetCursorScreenPos();
        float h = ImGui::GetFrameHeight();
        ImGui::GetWindowDrawList()->AddCircleFilled(ImVec2(p.x + h * 0.5f,p.y + h * 0.5f),h * 0.22f,ImGui::GetColorU32(ImVec4(col.r,col.g,col.b,1.0f)));
        ImGui::Dummy(ImVec2(h,h));
        ImGui::SameLine();
        if(ImGui::Checkbox(s.name.c_str(),&on))
        {
            SetStationsVisible(s.id,on);
        }
        if(ImGui::IsItemHovered()) FHUI::ShowTooltip(s.description);
        if(m_StationState[s.id] == 1)
        {
            ImGui::SameLine();
            ImGui::TextColored(c.text_disabled,"reading...");
        }else if(m_StationState[s.id] == 3)
        {
            ImGui::SameLine();
            ImGui::TextColored(c.error,"%s",ICON_LC_CIRCLE_ALERT);
            if(ImGui::IsItemHovered()) FHUI::ShowTooltip(m_StationError[s.id]);
        }
        ImGui::PopID();
    }
    ImGui::Separator();
    if(ImGui::Checkbox("All stations",&all))
    {
        for(const FHStationSet & s : FHStationSets()) SetStationsVisible(s.id,all);
    }
    ImGui::TextColored(c.text_disabled,"Click a station for its charts");
    FHEndRibbonPopup();
}
