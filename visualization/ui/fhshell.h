#ifndef FHSHELL_IMGUI_H
#define FHSHELL_IMGUI_H

/*
 * The interface of the FastHazard application
 *
 * The map fills the window. Around it:
 *  - the ribbon at the top: tabs (Home, Models, Data, Tools, Script, Agent) with large buttons, search, theme
 *    and the account,
 *  - the layer list on the left (hidden until asked for),
 *  - one drawer on the right for the current task: a model or tool form, a list of tools, the data catalog, the
 *    reference, the runs, the simulation, the console, the account,
 *  - the script editor docked on the right (with the Script tab),
 *  - the status bar at the bottom: cursor position, projection, messages and running tasks,
 *  - controls on the map: zoom, the compass of a tilted map, scale bar and attribution, drawing an area, probing a location.
 *
 * On a small screen (m_FullPage, fhsmallscreen.cpp) the map has a bar with the search at the top and one with the pages
 * (Map, Layers, Hazards, Runs, Menu) at the bottom; a drawer is then a page of the whole window, that Back closes. The
 * page of the menu shows the tabs of the ribbon, drawn by the same code.
 *
 * Every action goes through FFUIWindow::Command, so it is a line of script that shows in the console.
 */

#include "../../common/registry/simhistory.h"
#include "../../common/defines.h"
#include "../widgets/filebrowser.h"

#if FF_HAS_VISUAL

#include <string>
#include <vector>
#include <memory>
#include <map>
#include "../fhchartdata.h"
#include <set>
#include <deque>
#include <functional>
#include "imgui.h"
#include "../../common/registry/toolregistry.h"
#include "fhmodule.h"
#include "fhui.h"
#include "../../common/registry/datacatalog.h"
#include "../../model/simulation.h"
#include "../../geospatial/shape/boundingbox.h"
class GeoCoordTransformer;

struct GLFWwindow;
struct NVGcontext;
class FFUIWindow;
class UILayer;
class TextEditor;

struct FHFigureOptions;
struct FHFigure;

namespace fhvec { class LargeVector; class AttributePager; }
struct FHRibbonItem;      // an entry of a menu of the ribbon (fhshell.cpp)

class FHShell
{
public:
    enum class Drawer
    {
        None = 0,
        Tool,
        ToolList,
        Catalog,
        Reference,
        Runs,
        Simulation,
        Console,
        Account,
        Settings,
        Search,
        Sources,
        Climate,
        Files,
        Module,            // a panel of a module (m_ModulePanel)
        Adaptation,        // measures of the database of adaptation options
        Hazards,           // small screens: the hazard models (fhsmallscreen.cpp)
        Menu,              // small screens: everything else of the ribbon
        Scenarios,         // the runs of a model next to each other, with a slider (fhscenarios.cpp)
        Structures         // levees, walls, buildings, bridges and 3D objects, and their loads
    };

public:
    struct ShapePoint
    {
        double lon = 0.0;
        double lat = 0.0;
        std::map<std::string,std::string> attrs;
    };

private:
    // --- form of a tool ---
    struct FormField
    {
        std::string text;            // text value (numbers, texts, files, choices)
        bool flag = false;           // bools
        bool has_region = false;
        BoundingBox region;          // longitude and latitude
        bool set = false;            // has a value
        // shape/vector input: optional loaded catalog ShapeFile + attribute mapping + manual map points
        std::string shape_source;
        std::map<std::string,std::string> shape_attr_map;
        std::vector<ShapePoint> shape_points;
        bool all_bands = false;      // a map that is a band of an image: the tool runs on all its bands
    };
    struct ToolForm
    {
        ToolInfo tool;
        std::map<std::string,FormField> fields;
        std::string message;
        std::string message_sig;     // the values when the message was given: a change of them clears it
        bool show_advanced = false;
        bool simulation = false;     // starts an interactive simulation instead of a run
        std::string filter;
        size_t run_id = 0;           // the run started from this form
        int form_tab = 0;            // 0 = Simple / Automatic, 1 = Custom
        std::unique_ptr<ToolForm> custom_form; // for AutoHazard*: full CLI tool form in the Custom tab
        std::vector<std::string> added;        // options of the model added by searching (values in custom_form)
        std::string opt_search;
        int rain_mode = 1;                     // custom simulation: none, event, map, time series, maps
        std::vector<std::string> rain_maps;
        // large areas: the tool runs on tiles and the results are blended
        int tile_mode = 0;           // 0 no tiles, 1 one grid, 2 grids A and B
        float tile_km = 25.0f;
        float tile_overlap = 10.0f;  // percent of a tile
        int tile_blend = 0;          // smooth, linear, none
        int tile_combine = 0;        // max, mean
        int tile_parallel = 1;
        std::string tile_folder;
        // the result: saved to a file (in the working folder, named after the tool unless a name was typed) and added
        // to the map; for several results the name is a folder with a file for each
        bool save_result = true;
        bool result_named = false;
        std::string result_file;
        bool result_to_map = true;
        bool result_init = false;
    };

    // what is done with the results of a run started from a form (the run is found by its tool, after start_after)
    struct RunResult
    {
        std::string file;
        bool save = true;
        bool show = true;
        bool named = false;      // the name was typed (else the name after the tool)
        size_t start_after = 0;
    };

    struct Toast
    {
        std::string title;
        std::string text;
        int kind = 0;                // 0 info, 1 success, 2 error
        double until = 0.0;
    };

    FFUIWindow * m_Window = nullptr;
    GLFWwindow * m_GLFW = nullptr;
    NVGcontext * m_NVG = nullptr;
    bool m_Initialized = false;
    float m_Scale = 1.0f;

    // layout
    std::string m_Tab = "Home";
    bool m_ShowLayers = false;
    bool m_ShowEditor = false;
    Drawer m_Drawer = Drawer::None;
    // the drawer opens without taking the keyboard focus (opened from a search field in the ribbon: the typing goes on there)
    bool m_DrawerKeepFocus = false;
    bool m_DrawerKeptFocus = false;
    bool m_FocusToolSearch = false;           // the list of tools opens with its search field ready to type in
    bool m_OpenWebLayer = false;              // the menu "Add data" of the layers opens the web layer popup
    float m_DrawerWidth = 380.0f;
    float m_EditorWidth = 520.0f;
    float m_LayersWidth = 300.0f;
    float m_RibbonHeight = 0.0f;
    float m_TopRightLeft = 0.0f;           // the left edge of the buttons at the right of the tab row, of the last frame
    float m_StatusHeight = 0.0f;
    // small windows and phones: a ribbon of icons; on phones and narrow or low windows the panels (and the layers) are
    // pages over the whole screen, as in an app: closed by their arrow, the back of the device or the browser, or a swipe
    // from the left edge (Back). A page steps aside while one of its map tools waits for a drawing or a click on the map
    bool m_Small = false;
    bool m_FullPage = false;
    float TabHeight() const;
    // a page is hidden now: a map tool waits for the map
    bool PageHidden() const { return m_FullPage && m_MapTool != MapTool::Navigate; }
    // the pages before the one shown (full page): Back goes to them
    std::vector<Drawer> m_DrawerBack;
    // a swipe from the left edge of a page to the right: Back (true at the end of the swipe)
    bool PageSwipedBack();
    // the browser knows that Back closes a page (wasm/app/back.js), the state it was told last
    int m_PageBackState = -1;
    // the result card docked at the bottom of the map (full page), its height of the last frame: what else is at the
    // bottom of the map goes above it (MapBottom)
    float m_ResultDockHeight = 0.0f;
    float MapBottom() const { return m_MapMax.y - m_ResultDockHeight; }
    void LayoutForScreen();
    // the places of the open panels, and of the map between them (m_MapMin, m_MapMax)
    void LayoutPanels();
    ImVec2 m_LayoutSize = ImVec2(0,0);        // the size of the window they were made for
    ImRect m_LayersRect, m_DrawerRect, m_EditorRect, m_AgentRect;
    // the room between the panels, the map and the edge of the window (none on a small screen, where they are pages)
    float PanelGap() const { return m_FullPage? 0.0f : 6.0f * FHUI::Scale(); }
    // a panel: a card beside the map, or a page. ImGui::End ends it; width: dragged with its left edge
    void BeginPanel(const char * id, const ImRect & place, const ImVec2 & padding, ImGuiWindowFlags flags = 0);
    void PanelEdge(float & width);
    void TouchScroll();
    ImVec2 m_MapMin = ImVec2(0,0);
    ImVec2 m_MapMax = ImVec2(0,0);
    bool m_WantMouse = false;
    bool m_WantKeyboard = false;

    // drawers
    std::unique_ptr<ToolForm> m_Form;
    // the forms of the tools opened before, with what was filled in (opened again: as they were left)
    std::map<std::string,std::unique_ptr<ToolForm>> m_FormCache;
    std::vector<std::string> m_FormCacheOrder;
    // the values of a form as text (to see that they changed)
    static std::string FormSignature(const ToolForm & form);
    std::string m_ToolCategory;
    std::string m_ToolSearch;
    std::string m_GlobalSearch;
    std::string m_CatalogSearch;
    std::string m_SelectedData;
    std::string m_RefKind = "functions";
    std::string m_RefSearch;
    std::string m_RefDetail;
    std::set<std::string> m_OpenGroups;
    size_t m_SelectedRun = 0;
    std::string m_ConsoleInput;
    //help and problems (ui/fhhelp.cpp)
    std::string m_DocKey;
    std::vector<std::string> m_DocBack;
    std::string m_DocSearch;
    bool m_ShowDocs = false;
    bool m_DocScrollTop = false;
    bool m_ShowIssues = false;
    bool m_SuppressIssue = false;
    bool m_CrashChecked = false;
    double m_LastFrameErrorTime = -100.0;
    std::string m_DrawerHelp;
    uint64_t m_PopupSeq = 0;
    bool m_PopupOpen = false;
    std::string m_PopupTitle, m_PopupDetail;
    std::vector<std::string> m_ConsoleHistory;
    int m_ConsoleHistoryPos = -1;
    std::string m_ConsoleFilter = "all";
    size_t m_ConsoleVersion = 0;
    std::string m_SignInUser;
    std::string m_SignInPassword;
    bool m_SignInRemember = true;
    std::string m_SignInMessage;
    bool m_SigningIn = false;
    // the sign-in in the password manager of the device (util/platform/fhpasswordmanager.h)
    int m_PasswordStore = -1;          // -1 not asked yet, 0 none here, 1 there is one
    std::string m_PasswordStoreName;
    int m_PasswordSaved = -1;          // desktop: -1 not asked yet, 0 none saved, 1 saved
    bool m_SignInSavePassword = false; // desktop: save it after the sign-in (Android and browsers ask themselves)
    bool m_SignInFromStore = false;    // the sign-in came from the password manager (then it is not saved again)
    bool m_PasswordAsking = false;
    bool m_PasswordOffered = false;    // Android and browsers: offered once when the form first shows
    std::string m_ModulePanel;         // id of the open panel of a module
    bool m_OpeningCustom = false;
    bool m_ShowLegend = true;          // the colors and the value at the cursor of the top raster layer, on the map
    std::string m_LegendLayer;         // the layer of the value at the cursor
    double m_LegendLon = 1e300, m_LegendLat = 1e300;
    double m_LegendValue = 0.0;
    bool m_LegendHasValue = false;
    bool m_LegendBusy = false;
    std::map<std::string,std::pair<double,double>> m_LegendRanges;   // range of the values of rasters of the catalog
    double m_SessionCheckAt = 0.0;     // time of the next check of the session (ImGui time)
    bool m_SessionChecking = false;
    std::deque<Toast> m_Toasts;
    std::set<size_t> m_RunsSeen;
    std::map<std::string,RunResult> m_PendingResults;   // tool id: the result of the form, until its run is there
    std::map<size_t,RunResult> m_RunResults;
    std::string m_SelectedInfo;
    std::string m_SelectedInfoFor;
    size_t m_ConsoleSeen = 0;

    // map interaction
    enum class MapTool { Navigate, DrawArea, Probe, PickPoint, Profile, EditRaster, EditVector, DrawMeasure, Measure, Select, DrawStructure, DrawSource };
    MapTool m_MapTool = MapTool::Navigate;
    bool m_Dragging = false;
    ImVec2 m_DragStart = ImVec2(0,0);
    double m_DragStartLon = 0.0, m_DragStartLat = 0.0;  // the place there: the map can move while an area is drawn
    ImVec2 m_DragEnd = ImVec2(0,0);
    std::string m_DrawTarget;          // parameter of the form that receives the drawn area
    std::string m_PickTarget;          // parameter of the form that receives clicked map points
    bool m_ShowArea = false;
    BoundingBox m_Area;                // longitude and latitude
    double m_CursorLon = 0.0, m_CursorLat = 0.0;
    bool m_CursorOnMap = false;
    // the menu of a right click on the map
    bool m_ContextPending = false;
    bool m_ContextDown = false;
    ImVec2 m_ContextPress = ImVec2(0,0);
    double m_ContextLon = 0.0, m_ContextLat = 0.0;
    //what is on the map where the menu opened (ui/fhprobe.cpp)
    struct ProbeRow
    {
        std::string layer;
        std::string kind;                                   // raster or feature
        std::vector<std::pair<std::string,std::string>> attrs;
        int feature = -1;
        int more = 0;                                       // attributes or bands not shown
        int more_features = 0;
        bool pending = false;                               // a value that is still being read
        std::vector<std::pair<std::string,std::string>> all; // all the attributes of a feature (the table)
    };
    std::vector<ProbeRow> m_Probe;
    // the table of all the attributes of a feature at the place (from the right click menu)
    bool m_AttrTableOpen = false;
    std::string m_AttrTableTitle;
    std::string m_AttrTableFilter;
    std::vector<std::pair<std::string,std::string>> m_AttrTable;
    void DrawProbeTable();
    int m_ProbeGen = 0;
    // a left click on a feature of a layer that has a card (the river network and boundary conditions of the flood models
    // by default, others with the script function SetLayerClick): its key attributes, and for a river its hydrograph
    struct FeatureCard
    {
        bool pending = false;                               // to open in the next frame
        std::string layer;
        std::string kind;                                   // river, boundary, culvert or attributes
        int feature = -1;
        double lon = 0.0, lat = 0.0;
        struct Stat { std::string icon, label, value, unit, tip; };
        std::vector<Stat> stats;
        std::vector<std::pair<std::string,std::string>> attrs;
        std::string title, subtitle;                        // (empty: of the kind)
        std::vector<FHChart> charts;                        // hydrograph, IDF curves, return periods
        struct Table { std::string title; std::vector<std::string> head; std::vector<std::vector<std::string>> rows; };
        std::vector<Table> tables;
        std::vector<std::pair<std::string,double>> rose;    // values by direction (clockwise from north), drawn as a rose
        std::string rose_title;
        bool tile = false;                                  // a feature of a tile (no attribute table)
    };
    FeatureCard m_Card;
    std::map<std::string,std::string> m_ClickLayers;        // layer: the card kind (auto, attributes, river, boundary, none)
    bool m_LeftDown = false;
    ImVec2 m_LeftPress = ImVec2(0,0);
    void DrawFeatureCard();
    // the measuring stations on the map (fhstations.h): switched on per kind in a menu, read once in the background
    std::map<std::string,int> m_StationState;               // kind: 1 reading, 2 shown, 3 failed
    std::map<std::string,std::string> m_StationError;
    void DrawStationsMenu();
    void SetStationsVisible(const std::string & kind, bool on);
    void StationCard(class ShapeLayer * sl, int feature, const std::string & kind, FeatureCard & c);
    void DrawMapContextMenu();
    // attribute table of vector data
    std::string m_TableData;
    std::string m_TableFilter;
    void DrawAttributeTable();
    // the table of a large vector layer: read a page at a time from its file, sorted and filtered by the file
    std::shared_ptr<fhvec::AttributePager> m_TablePager;
    const void * m_TablePagerFor = nullptr;
    std::string m_TablePagerQuery;
    void DrawLargeAttributeTable(fhvec::LargeVector * lv);
    // datasets of FastHazard: list, values at a point (chart), downloads
    std::string m_SourceSearch;
    std::string m_SourceSelected;
    std::string m_ProbeSource;            // the dataset of which the values at a click are shown
    bool m_ShowSourceChart = false;
    bool m_SourceBusy = false;
    std::string m_SourceChartTitle;
    std::vector<double> m_SourceValues;
    std::vector<std::string> m_SourceLabels;
    void DrawSources();
    // climate and extremes at a point (wind, heat, hail, discharge, rainfall)
    std::string m_ClimateHazard = "climate";
    // the design storm of the Rain view of the climate drawer
    int m_StormRp = 2;
    float m_StormHours = 4.0f;
    float m_StormStep = 5.0f;
    float m_StormPeak = 0.5f;
    bool m_StormTable = false;
    bool m_ProbeClimate = false;
    bool m_ClimateBusy = false;
    std::shared_ptr<struct FHClimateResult> m_Climate;
    void DrawClimate();
    void ClimateAt(double lon, double lat);
    void DrawSourceChart();
    void SourceValuesAt(const std::string & id, double lon, double lat);

    // simulation
    std::unique_ptr<SimulationRunner> m_Sim;
    std::shared_ptr<ToolContext> m_SimCtx;
    std::string m_SimShow;
    size_t m_SimSnapVersion = 0;
    bool m_SimNewLayer = true;
    bool m_SimShowVectors = true;
    double m_SimSeek = -1.0;           // hours, negative: follow the simulation
    double m_SimSeekShown = -2.0;
    float m_SimSpeed = 1.0f;
    bool m_ShowSeries = false;
    double m_SeriesX = 0.0, m_SeriesY = 0.0;  // coordinates of the map (of the simulation maps)
    double m_SeriesLon = 0.0, m_SeriesLat = 0.0;
    std::vector<double> m_SeriesT, m_SeriesV;
    size_t m_SeriesCount = (size_t)(-1);
    std::string m_SeriesMap;
    SimulationSnapshot m_SimSnap;


    // script editor
    struct EditorTab
    {
        std::string path;
        std::string title;
        std::shared_ptr<TextEditor> editor;
        size_t saved_undo = 0;
        std::set<int> breakpoints;           // lines from 1
        bool foreign = false;                // a script from elsewhere (fhscripttrust.h): a warning above it, asked before it runs
        std::string foreign_reason;
    };
    // a script from elsewhere, asked about before it is opened (run false) or run (the tab of the editor)
    struct ScriptTrustAsk
    {
        bool run = false;
        std::string path;                    // the script (open) or the tab (run)
        std::string reason;
        std::string file;                    // the file that is from elsewhere (the script or a file it includes)
        TextEditor * editor = nullptr;       // run: the tab
    };
    std::vector<ScriptTrustAsk> m_TrustAsks;
    void DrawScriptTrust();
public:
    // a scenario of fastflood.org or of this program (a link: scenariolink.h) to open: fetched, then shown in a dialog
    // that says what it is, where and what of it is used here, with Run it here / Show the area / Open on the website
    // (fhscenariolink.cpp). source: where the link came from (the command line, the clipboard, ...), shown in the dialog
    void OpenScenarioLink(const std::string & link, const std::string & source);
    // asks for a link (with the one on the clipboard filled in)
    void AskScenarioLink();
private:
    struct ScenarioOpen
    {
        std::string link;
        std::string source;
        int state = 0;                       // 0 asking for the link, 1 fetching, 2 fetched, 3 failed
        std::string error;
        SharedSimEntry entry;
        std::string input;
    };
    std::vector<ScenarioOpen> m_ScenarioOpens;
    void DrawScenarioOpen();
    void OpenScriptNow(const std::string & path, const std::string & text, bool foreign, const std::string & reason);
    bool ScriptMayRun(EditorTab & tab);
    void RunEditorTab(EditorTab & tab);
    std::string BuiltinScriptsFolder() const;
    // the debugger of the editor: the bar with its buttons and the panel with the variables
    void DrawDebugControls(float bs);
    void DrawDebugPanel(float height);
    void ToggleBreakpoint(EditorTab & tab, int line);
    int m_DebugFrame = 0;
    std::vector<EditorTab> m_EditorTabs;
    size_t m_ScriptRun = 0;                // the last run of a script of the editor
    TextEditor * m_ScriptRunEditor = nullptr;
    size_t m_ScriptMarked = 0;
    std::vector<std::pair<int,std::string>> m_ScriptErrors;   // line, message
    struct ScriptUsage
    {
        int tab = 0;
        int line = 0;      // 1-based
        int col = 0;       // 0-based
        int len = 0;
        std::string preview;
    };
    std::string m_UsagesSymbol;
    std::vector<ScriptUsage> m_ScriptUsages;
    int m_EditorActive = 0;
    int m_EditorSelect = -1;

    void DrawEditorContextMenu(EditorTab & tab, size_t line, size_t col);
    void OpenDocForSymbol(const std::string & sym);
    void GoToDeclaration(const std::string & sym);
    void FindAllUsages(const std::string & sym);

    // frame parts
    void DrawRibbon();
    // the buttons of a tab (also those of the modules), in the layout FHUI::RibbonLayoutBegin was called for
    void DrawRibbonTab(const std::string & tab);
    void DrawRibbonHome();
    // the buttons of the Home tab that never go into the "More" menu (Layers, Settings, Help), at the right edge
    // the buttons of the tab: in a card under the tabs when the ribbon is kept open (m_RibbonPinned), else over the map
    // from a click on a tab until something is chosen
    void DrawRibbonBody();
    float RibbonBodyHeight() const { return (m_Small? 44.0f : 84.0f) * FHUI::Scale(); }
    bool m_RibbonPinned = false, m_RibbonOpen = false, m_RibbonHadPopup = false;
    void OpenRibbon(const std::string & tab);
    // the tools of the map, and the ways to compare: in the ribbon and in the menu on the map
    std::vector<FHRibbonItem> MapToolItems();
    std::vector<FHRibbonItem> CompareItems();
    void DrawMapToolsMenu();
    void ClearArea();
    void DrawCompass(float size);
    void Toggle3D();
    void DrawAreaCross(const ImVec2 & corner);
    void DrawBaseMapPopup();
    void ToggleDrawer(Drawer d);
    void ToggleDocs();
    void DrawRibbonModels();
    void DrawRunsButton();
    // the tools, models and simulations that run now
    size_t RunningCount() const;
    // the entries to get data from the web: the common ones for an area, and the specific sources
    std::vector<FHRibbonItem> OnlineDataItems(bool common, bool sources);
    void DrawStationsMenuWhenAsked();
    // asks for data files and opens them
    void AskOpenData();
    void DrawRibbonTools();
    void DrawRibbonData();
    void DrawRibbonReference();
    void DrawRibbonScript();
    void DrawRibbonRight();
    float RibbonRightWidth();
    bool TopRowNarrow() const;
    void SelectTab(const std::string & t);
    void DrawStatusBar();
    void DrawCrsPopup();
    void FrameContents();
    void DrawDocs();
    void DrawDocPage(const std::string & key);
    void DrawIssues();
    void CheckCrashReports();
    void ReportFrameError(const std::string & what);
    void DrawErrorPopup();
    void ProbeAt(double lon, double lat);
    void DrawProbe();
    void DrawMapControls();
    void DrawLayers();
    void DrawDrawer();
    void DrawEditor();
    void DrawToasts();
    void DrawTimeSeries();
    void DrawStart();

    // drawers
    void DrawToolForm();
    // the hazard forms (as the website): the area, the return period and the choices that make the scenario; then, with the
    // advanced options, the level of detail (fhpanelsform.cpp). drawn: the parameters drawn
    bool DrawAdvancedToggle(ToolForm & form, const char * tip);
    void DrawHazardEssentials(ToolForm & form, std::set<std::string> & drawn);
    void DrawHazardDetail(ToolForm & form, std::set<std::string> & drawn);
    // a tab of a hazard form that is another tool (Hazard, Scenario): opened at the start of the next frame
    std::string m_FormSwitchTool;
    int m_FormSwitchTab = 0;
    void DrawToolList();
    void DrawCatalog();
    void DrawReference();
    void DrawRuns();
    void DrawSimulation();
    void DrawConsole();
    void DrawAccount();
    void DrawSettings();
    void DrawAccountBody();
    void DrawCredentials();
    void DrawAgentCredentials();
    // --- the frame of a small screen (m_FullPage; fhsmallscreen.cpp): a bar at the top, the places of the program at the
    // bottom, and two pages that show the ribbon as rows with names: the hazards, and the menu with all the rest
    void DrawTopBar();
    void DrawNavBar();
    void DrawHazardsPage();
    void DrawMenuPage();
    // a page of the bar at the bottom, which stays in view under it
    bool NavPage() const;
    // the height of a page
    float PageHeight() const;

    int m_SettingsTab = 0;                 // General, Account, Defaults, Credentials
    // the Storage section of the settings: the caches on disk, their size, clearing them (fhcache.h)
    void DrawStorageSettings();
    std::string m_CredCopId, m_CredCopSecret, m_CredCdseUser, m_CredCdsePw;
    bool m_CredRemember = true;
    void DrawSearch();
    void DrawFiles();
    void DrawSaveLayerModal();
    void DrawGeoToolModal();
    // new data from scratch (ui/fhcreatedata.cpp): a raster, vector layer or 3D field with a system, an extent and cells
    // that are typed, copied from open data, the map view or dragged on the map
    struct CreateData
    {
        int kind = 0;                 // 0 raster, 1 vector layer, 2 3D field
        bool open = false;            // open the dialog in the next frame
        std::string name, crs = "EPSG:4326";
        bool has_extent = false;
        double box[4] = {0,0,1,1};    // west, south, east, north in the system
        double cell = 0.001;
        std::string fill = "0";
        int geometry = 2;             // points, lines, polygons
        std::vector<std::pair<std::string,int>> fields = {{"id",1},{"name",2}};
        std::string levels = "2, 10, 50, 100, 200";
        bool terrain_following = true;
        std::string ground;
        std::string message;
    };
    CreateData m_Create;
    static constexpr const char * kCreateDataTarget = "##createdata";
    void OpenCreateData(int kind);
    void CreateDataCopyFrom(const std::string & name);
    void CreateDataAreaDrawn(const BoundingBox & wgs84);
    void DrawCreateDataModal();
    void OpenSaveLayerModal(const std::string & layer_name, bool is_vector);
    void OpenGeoToolModal(int kind, const std::string & src_layer = "");
    bool DrawField(const ToolParam & p, FormField & f);
    // the menu next to an input (ui/fhinputassist.cpp): a map from the data of FastFlood for the area, the selected map
    // shown or filled with a value; a number from the values of the area or a return period
    struct InputAssist
    {
        std::shared_ptr<ToolRun> run;
        std::string layer;
        bool fill = false;           // fills the field with the map (else: the values of the area)
        double return_period = 100.0;
        std::string error;
        bool has_stats = false;
        double stats[6] = {0,0,0,0,0,0};   // mean, min, 10%, median, 90%, max
        bool set_value = false;      // a value of a return period: into the field when it comes
        // a rainfall input: the IDF curves of the centre of the area (fhclimate.h), and the event to take from them
        std::shared_ptr<struct FHClimateResult> idf;
        bool idf_busy = false;
        double idf_rp = 100.0, idf_hours = -1.0;   // (-1: the duration of the form)
    };
    std::map<std::string,InputAssist> m_InputAssist;
    // the form whose fields are drawn now, when it is not m_Form (the custom simulation of the flood hazard): the menus
    // of its fields read its area, duration and return period
    ToolForm * m_FieldOwner = nullptr;
    std::string m_InputAssistFill = "0";
    // the width the menu button of a field takes (0: the field has none)
    float InputAssistWidth(const ToolParam & p);
    bool DrawInputAssist(const ToolParam & p, FormField & f);

    // helpers
    bool BeginDrawer(const char * title, const char * icon);
    void EndDrawer();
    void MapInput();
    void UpdateRuns();
    void UpdateSimulation();
    bool ScreenToLonLat(const ImVec2 & p, double & lon, double & lat);
    bool LonLatToScreen(double lon, double lat, ImVec2 & p);
    // the grid of the tiles of tile archives (PMTiles, MBTiles) with their z/x/y, for the layers in m_TileGridLayers
    std::set<size_t> m_TileGridLayers;
    void DrawTileGrids();
    std::string FormCommand(const ToolForm & f);
    std::string FormArgs(const ToolForm & f);
    // the settings of a form to a file, and back (also the settings.json the runs write in their folder)
    bool SaveFormSettings(const ToolForm & f, const std::string & path);
    bool LoadFormSettings(ToolForm & f, const std::string & path, std::string & err);
    void StartForm();
    bool FormHasResult(const ToolForm & form) const;
    std::string FormResultFile(const ToolForm & form) const;
    std::string FormResultPath(const std::string & file) const;
    std::string FormResultPath(const ToolForm & form, const std::string & file) const;
    std::string FormResultDir(const ToolForm & form) const;
    void DrawFormResult(ToolForm & form, bool open);
    bool m_FormResultOpen = false;         // the fields of the result are shown above Run
    bool DrawFormMenu(ToolForm & form, bool has_result);
    std::string MissingInput(const ToolForm & form) const;
    std::string SaveRunResults(ToolContext & ctx, const RunResult & rr);
    // the results of the live simulation that a form started: saved and shown as the form said when it is done
    RunResult m_SimResult;
    bool m_SimResultPending = false;
    void FinishSimulationResults();
    // a raster as the heights of the 3D view (empty: back to the terrain as set), and an edit of a raster (the heights
    // made again when it is that raster)
    void UseLayerAsTerrain(const std::string & name);
    void TerrainLayerEdited(const std::string & name);
    const void * m_TerrainLayerData = nullptr;
    std::string RegionText(const BoundingBox & b);
    std::string SizeText(const BoundingBox & b);
    void SaveData(const std::string & name);
    void RunActiveScript();
    void SaveActiveScript(bool ask);
    void FormatActiveScript();
    void StartSignIn();
    void UseSavedSignIn(bool quiet);   // asks the password manager for a saved sign-in, and signs in with it
    void SignInFromStore(const std::string & user, const std::string & password); // signs in with one it gave
    void RestoreSession();
    void CheckSession();
    void DrawModulePanel();
    void DrawSolverChoice(ToolForm & form);
    void DrawOptionSearch(ToolForm & owner, ToolForm & opts, const std::set<std::string> & exclude, const char * hint);
    std::string OptionArguments(const ToolForm & owner, const ToolForm & opts);
    void DrawCustomSimulation(ToolForm & host);
    bool PrepareCustomRun(ToolForm & host, std::string & err);
    std::vector<std::string> RibbonTabs() const;
    void DrawLegend();
    // layers: the menu of a layer (right click or the dots), information, copy of a style, a second layer of the same
    // data, the profile along a line (also through the live simulation), editing of rasters (brushes) and of vectors
    std::shared_ptr<struct FHLayerTools> m_LT;
    std::string m_LayerMenuStyle;          // the layer of which the style is opened in the list
    FHLayerTools & LT();
    void DrawLayerMenu(const std::shared_ptr<UILayer> & l);
    // the style of a layer; full: everything (the style window: histogram, quantiles, interpolation, hillshade sun and
    // exaggeration, color stops), else the short form in the list of layers
    void DrawLayerStyle(const std::shared_ptr<UILayer> & l, bool full = false);
    void DrawPMTilesStyle(const std::shared_ptr<UILayer> & l, class MapPMTilesLayer * pml, bool full);
    // (the style is in the list of layers, under the layer: "Style..." of a menu opens it there)
    void DrawLayerStyleWindow();
    std::string m_StyleWindowLayer;        // the layer of which the style is to be opened in the list
    // the colors of an image: stretch, brightness, contrast, gamma, saturation
    void DrawImageAdjust(const std::shared_ptr<UILayer> & l, class FHImageLayer * im);
    // the list of layers: the selected layer (keys act on it: F2 rename, Delete remove, Ctrl+Up/Down move), the
    // layers that are open (their style and actions), the layer being renamed
    size_t m_SelectedLayerUID = 0;
    std::set<size_t> m_ExpandedLayers;
    size_t m_RenameLayerUID = 0;
    char m_RenameBuf[256] = {0};
    int m_RenameFrames = 0;               // frames in which the field of the renaming gets the keys
    size_t m_ScrollToLayer = 0;
    // renames a layer and what the interface knows by its name (its table, its click card, editing); the name it got
    std::string RenameLayerUI(const std::shared_ptr<UILayer> & l, const std::string & new_name);
    // removing a layer from the map can be undone (the bar at the top of the list, or Ctrl+Z)
    struct RemovedLayer
    {
        std::shared_ptr<UILayer> layer;
        int index = 0;                     // its place in the drawing order
        double time = 0.0;
    };
    std::vector<RemovedLayer> m_RemovedLayers;
    double m_LastStyleChange = 0.0;
    void RemoveLayerUndoable(const std::shared_ptr<UILayer> & l);
    bool RestoreRemovedLayer();
    // the hidden band layer of an image that is edited (not in the list); what the tools on the map know by the name of a
    // layer, after it was renamed
    std::shared_ptr<UILayer> EditHelperLayer();
    void LayerToolsRenamed(const std::string & old_name, const std::string & new_name);
    // starts renaming a layer in the list
    void StartRenameLayer(const std::shared_ptr<UILayer> & l);
    void DrawLayerInfo();
    void DuplicateLayer(const std::shared_ptr<UILayer> & l);
    void DrawLayerTools();                 // every frame: the tools on the map and their panels
    void StartProfile(const std::string & layer);
    void DrawProfile();
    void UpdateProfile();
    void StartRasterEdit(const std::string & layer);
    void DrawRasterEdit();
    void StartVectorEdit(const std::string & layer);
    void DrawVectorEdit();
    // starts a tool of the map that Frame and the mouse handle here (an area, points, values), and stops any tool
    void StartMapTool(MapTool tool);
    void StopMapTool();
    // the profile of the live simulation, else of the top raster layer (the Profile button, key P)
    void StartProfileOfTop();
    // measuring distances and areas on the map (fhmeasure.cpp): geodesic lengths and areas on the WGS84 ellipsoid
    void StartMeasure(bool area);
    void DrawMeasureTool();
    std::vector<std::pair<double,double>> m_MeasurePts;   // the points (longitude, latitude)
    bool m_MeasureOn = false;          // the measured line or area is shown
    bool m_MeasureDrawing = false;     // clicks add points
    bool m_MeasureArea = false;        // an area (closed polygon), else a line
    // the selection of features of a vector layer (fhselection.cpp)
    std::string m_SelLayer;
    std::set<int> m_SelFeatures;
    std::vector<std::vector<std::pair<double,double>>> m_SelLines;   // outlines of the selection (longitude, latitude)
    std::vector<std::pair<double,double>> m_SelPoints;
    BoundingBox m_SelBox;
    bool m_SelHasBox = false;
    std::weak_ptr<fhvec::LargeVector> m_SelPinned;   // a large layer keeps the selected features in memory
    bool m_SelDragging = false;
    bool m_SelAdd = false;           // clicks and boxes add to the selection (a finger has no Shift or Ctrl)
    ImVec2 m_SelDragStart = ImVec2(0,0);
    bool m_SelTable = false;
    void StartSelect();
    void DrawSelection();
    bool PickFeature(double lon, double lat, double tol_deg, const std::string & only, std::string & layer, int & feature);
public:
    void SetSelection(const std::string & layer, const std::set<int> & features);
    std::string SelectionToLayer(const std::string & name);
    const std::string & SelectedLayer() const { return m_SelLayer; }
    const std::set<int> & SelectedFeatures() const { return m_SelFeatures; }
private:
    // the cursor in another coordinate system in the status bar (fhcrs.h)
    std::string m_StatusCrs, m_StatusCrsFor, m_StatusCrsName;
    std::string m_MapCrsEdit;          // the system of the map being chosen
    std::shared_ptr<GeoCoordTransformer> m_StatusTr;
    // the center of the map view (longitude, latitude); false when there is no view
    bool ViewCenter(double & lon, double & lat);
    // the dialog of web services (fhservices.cpp)
    bool m_ServicesOpen = false;
    // the Open data window (satellites, AWS, forecasts, live sensors) and the Portfolio window
    // the weather view (ui/fhweatherui.cpp): our forecasts of rain, wind and temperature for the coming days on the
    // map, with a timeline, the wind as moving particles and the forecast of a place
    bool m_WeatherOpen = false;
    void OpenWeather(const std::string & variable);
    void DrawWeather();
    void DrawWeatherOverlay();
    bool m_OpenDataOpen = false;
    int m_OpenDataTab = 0;
    bool m_OpenDataSelectTab = false;
    bool m_PortfolioOpen = false;
    bool m_OpenStationsMenu = false;
    void OpenOpenData(int tab);
    void DrawOpenData();
    void DrawPortfolio();
    BoundingBox QueryArea();
    std::string m_ServicesUrl;
    void OpenServices();
    void DrawServices();
    // the history of simulations (fhsimhistory.cpp): playback, maximum over time, saved histories
    bool m_SimPlay = false;
    float m_SimPlayFps = 4.0f;
    bool m_SimLoop = true;
    void DrawSimHistory();
    std::shared_ptr<struct FHSimArchive> m_Archive;
    int m_ArchiveFrame = -1, m_ArchiveMap = 0, m_ArchiveShownFrame = -1, m_ArchiveShownMap = -1;
    bool m_ArchiveOpen = false, m_ArchivePlay = false;
    std::shared_ptr<GeoMapf> m_ArchiveFrameMap;
    void DrawArchivePlayer();
public:
    std::string SimulationMaxMap(const std::string & name);
    bool SaveSimHistory(const std::string & dir, std::string & report);
    bool OpenSimHistory(const std::string & path, std::string & report);
private:
    // the agent (fhagentpanel.cpp, fhagent.h)
    bool m_ShowAgent = false;
    float m_AgentWidth = 440.0f;
    std::shared_ptr<struct FHAgentUIState> m_AgentUI;
    void SetupAgent();
    void DrawRibbonAgent();
    void DrawAgent();
public:
    std::string AgentState();
    ImVec2 MapMin() const { return m_MapMin; }
    ImVec2 LayoutSize() const { return m_LayoutSize; }
    ImVec2 MapMax() const { return m_MapMax; }
private:
    // the view of 3D fields (fhfield3dview.cpp)
    void DrawField3D();
public:
    void ShowField3D(std::shared_ptr<struct FHField3D> f);
    bool Field3DSettings(const std::string & settings);
    // WeatherView(settings) of scripts: wind, rain, temperature or off; variable=, particles=on/off, play=on/off,
    // speed= (hours per second), hour= (after the run, or now), place=lon,lat
    bool WeatherSettings(const std::string & settings);
private:
    // the keyboard shortcuts window (fhshortcuts.h has the list) and the clipboard of the map (Ctrl+C, Ctrl+V)
    bool m_ShowShortcuts = false;
    // projects (the dialog in fhpanelsdata.cpp; saving and opening in fhproject.cpp): 1 save, 2 open
    int m_ProjectDialog = 0;
    bool m_ProjectDialogOpen = false;
    char m_ProjPath[1024] = {0};
    char m_ProjRoot[1024] = {0};
    bool m_ProjRelative = true;
    bool m_ProjSaveData = true;
    bool m_ProjReplace = true;
    void OpenProjectDialog(int kind);
    void DrawProjectDialog();
    void SaveProjectNow();
    int m_ProjectCheckFrames = 0;             // Ctrl+S: saved again when the project has a file, else the dialog
    void DrawShortcuts();
    // the command palette (fhpalette.cpp, Ctrl+K): actions, tools, layers, data, functions and help, runs; for a layer
    // the tools that take its data
    bool m_PaletteOpen = false;
    bool m_PaletteFocus = false;
    std::string m_PaletteQuery;
    int m_PaletteSel = 0;
    std::string m_PaletteLayer;
    void DrawPalette();
    //the structure explorer of data files (fhstructure.cpp)
    void DrawStructure();
    void DrawStructureTree(const struct DSNode & n, int depth);
    bool m_StructOpen = false;
    std::string m_StructPath, m_StructSel, m_StructFilter;
    std::shared_ptr<struct FHStructureState> m_Struct;
    // the notifications (fhguide.cpp): the tasks that run (tools, the simulation, the background) with their progress
    // and a cancel, and the messages of the session
    struct Notice
    {
        std::string title, text, time;
        int kind = 0;                // 0 info, 1 success, 2 error
    };
    bool m_ShowNotices = false;
    std::deque<Notice> m_Notices;
    size_t m_NoticesUnseen = 0;
    void DrawNotices();
    // (size: a button for a finger of that size, else a word of the status bar)
    void DrawNoticesButton(float size = 0.0f);
    // the undo of the changes of the styles of layers (fhguide.cpp): a change is taken when an edit ends
    std::map<std::string,std::string> m_StyleLast;          // layer: its style as it was after the last change
    std::vector<std::pair<std::string,std::string>> m_StyleUndo, m_StyleRedo;   // layer, style
    void TrackStyles();
    //the start window: pictures of the projects that were opened or saved, the session kept every minute
    void UpdateRecent();
    void MapThumbnail(const std::string & file);
    void ReopenLastSession();
    size_t m_ProjectSerialSeen = 0;
    std::string m_ThumbFile;
    double m_ThumbAt = 0.0;
    double m_SessionAt = -1.0;
    struct SessionInfo
    {
        long long stamp = -1;            // the time of the file it was read from
        std::vector<std::string> names;
        std::string when;
    };
    SessionInfo m_Session;
    void UndoStyle();
    void RedoStyle();
    // the actions for the data of a layer (fhguide.cpp): a few that fit the kind of data, and the palette with its tools
    void DrawLayerActions(const std::shared_ptr<UILayer> & l);
    // the card of the results of the last run (fhguide.cpp): numbers, compare, export, run again, as script
    size_t m_ResultRun = 0;
    bool m_ResultCard = false;
    bool m_ResultCardMore = false;     // on a phone (docked below the map): also the layers, controls and files of the results
    float m_ResultFade = 1.0f;
    struct ResultLine { std::string name, kind, text; };
    std::vector<ResultLine> m_ResultLines;
    size_t m_ResultLinesFor = 0;
    void DrawResultCard();
    // hazard results (fhguide.cpp): what each output of a hazard model is, which layers show at first, and the controls
    // of the card of the results per hazard (layers on and off, flow arrows, the wind at a height, its 3D views)
    struct ResultItem { std::string name, role; float height = -1.0f; DataKind kind = DataKind::Raster; };
    std::string m_ResultHazard;
    std::vector<ResultItem> m_ResultItems;
    size_t m_ResultItemsFor = 0;
    std::string m_ResultWindVar = "speed";
    float m_ResultWindHeight = 6.0f;
    std::string m_ResultArrowLayer, m_ResultStreamLayer;
    bool m_ResultSimCard = false;            // the card shows the results of the live simulation (done)
#define FH_RESULT_SIM_KEY ((size_t)(-2))
    bool PresentHazardResults(const std::string & tool_id, ToolContext * ctx, size_t key, int & shown);
    void ClassifyResults(const std::string & tool_id, ToolContext * ctx, size_t key);
    void DrawResultHazard(const std::string & tool_id, ToolContext * ctx, size_t key, const std::string & title);
    void ResultWindShow(const std::string & var, float height);
    void ResultWindArrows(bool on);
    void ResultWindStreamlines(bool on);
    void ResultWind3D(const std::string & title, const std::string & mode);
    void ResultFloodArrows(bool on);
    void ApplyHazardStyle(const std::string & name);
    // empty panels: what to do next (fhguide.cpp)
    void DrawEmptyLayers();
    void DrawDataStarts();
    void LoadExampleData();
    void CopyMap(bool coordinates_only);
    void PasteOnMap();
    bool LonLatToLayer(const std::shared_ptr<UILayer> & l, double lon, double lat, double & x, double & y);
    // the extent of the view in the coordinates of a layer
    bool ViewInLayer(const std::shared_ptr<UILayer> & l, double & x0, double & y0, double & x1, double & y1);
    bool LayerToLonLat(const std::shared_ptr<UILayer> & l, double x, double y, double & lon, double & lat);
    // the items of a menu of background maps (choose, add from other providers or a tile server, default)
    void DrawBaseMapMenu();
    void DrawTileServerAdd(float width);
    // adaptation: options of the database drawn or imported as measures, given to the runs of the models
    std::shared_ptr<struct FHAdaptState> m_AS;
    FHAdaptState & AS();
    void DrawAdaptation();
    // structures: drawn or placed on the map, given to the runs as barriers, their loads from the results
    std::shared_ptr<struct FHStructState> m_ST;
    FHStructState & ST();
    // the source areas of a debris flow drawn on the map (ui/fhdebrissources.cpp)
    std::shared_ptr<struct FHSourceState> m_SRC;
    bool m_SourcesDirty = false;
    FHSourceState & SRC();
    void SourcesChanged();
    void AddSource(const std::vector<std::pair<double,double>> & pts);
    void DrawSourceTool();
    bool DrawSourceAreasField(const ToolParam & p, FormField & f);
    void DrawStructures();
    void DrawStructureTool();
    void AddStructure(const std::vector<std::pair<double,double>> & pts);
    std::string StructureBarrierFile();
    // export of the map: as on the screen, or a figure for print (projections of the world, axes, color bar), image or PDF
    std::shared_ptr<struct FHExportState> m_EX;
    FHExportState & EX();
    void DrawExport();
    void FinishExport();
    bool ExportHidesPanels() const;
    void RequestExport(int mode, const std::string & path);
    bool BuildFigure(const FHFigureOptions & o, FHFigure & fig);
    bool ExportFigure(const FHFigureOptions & o, const std::string & path, std::string & err);
    void SetAdaptationHazard(const std::string & hazard);
    void DrawAdaptationTool();
    void AddMeasure(const std::string & option_id, const std::vector<std::pair<double,double>> & pts);
    std::vector<std::pair<std::string,std::string>> MeasureFiles(const std::string & hazard);
    // adding a web layer above the background: map tiles (XYZ, TMS), WMS, vector tiles (PMTiles)
    void DrawWebLayerAdd();
    int m_WebKind = 0;
    std::string m_WebName, m_WebUrl, m_WebHeight, m_WebWmsBase, m_WebWmsLayers;
    std::string m_BaseMapUrl, m_BaseMapTitle;
    std::string FormAccessProblem(const ToolForm & f) const;
    EditorTab * ActiveEditor();

    bool m_StartShown = false;

    FHFileBrowser m_FileBrowser;
    FHFileBrowser m_FilePicker;
    char m_WorkingDirBuf[1024] = {0};

    // Save Layer As modal
    bool m_SaveLayerOpen = false;
    std::string m_SaveLayerName;
    bool m_SaveLayerIsVector = false;
    int m_SaveLayerFormatIdx = 0;
    char m_SaveLayerPath[1024] = {0};

    // Geo Processing modal (0=Warp, 1=Clip, 2=Resample, 3=Rasterize)
    bool m_GeoToolOpen = false;
    int m_GeoToolKind = 0;
    std::string m_GeoToolSrc;
    std::string m_GeoToolTarget;
    int m_GeoToolInterpIdx = 1; // 0=nearest, 1=bilinear, 2=cubic
    float m_GeoToolScale = 2.0f;
    char m_GeoToolTargetCRS[128] = "EPSG:4326";
    char m_GeoToolAttr[128] = "";
    bool m_GeoToolBurn = true;
    float m_GeoToolBurnVal = 1.0f;
    char m_GeoToolOutName[256] = "";
    int m_GeoToolAreaMode = 0; // 0=Selected/drawn area, 1=Current view, 2=Custom
    double m_GeoToolBox[4] = {0,0,0,0};
    bool m_Compact = false;
    float m_UserScale = 0.75f;
    bool m_RescalePending = false;
    bool m_ShowStart = false;

public:
    // the files of the scripts that are open in the editor (for projects)
    std::vector<std::string> OpenScriptFiles() const;
    FHShell(FFUIWindow * window, GLFWwindow * glfw, NVGcontext * nvg);
    ~FHShell();

    // builds and draws the interface (after the map is drawn)
    void Frame();

    bool WantMouse() const { return m_WantMouse; }
    bool WantKeyboard() const { return m_WantKeyboard; }
    // the area of the map in the window (logical pixels)
    void MapRect(int & x, int & y, int & w, int & h) const;
    // the map tools (drawing, probing) take the mouse
    bool MapToolActive() const { return m_MapTool != MapTool::Navigate; }

    // input of the window
    void OnMouseMove(double x, double y);
    void OnMouseButton(int button, int action, int mods);
    void OnScroll(double x, double y);
    void OnKey(int key, int action, int mods);
    void OnChar(unsigned int c);

    // actions (also used by the script functions)
    void ShowDrawer(Drawer d);
    // the back of the device, the browser or the page: closes what is open on top of the map, the last first (a map tool,
    // a menu, a panel, the page before it); false when nothing was open. CanGoBack: whether Back closes something
    bool Back();
    bool CanGoBack() const;
    // Escape: the last of what is open on top of the map (a menu, a selection, a panel) closed; false when none was
    bool CloseTop();
    void DrawerBack();
    bool ShowPanel(const std::string & name);
    // the card of a feature of a vector layer (index of the feature, from 0); false when it has none
    bool ShowFeatureCard(const std::string & layer, int feature);
    bool ShowFeatureCardOf(class ShapeFile * sf, class ShapeLayer * sl, int feature, const std::string & layer);
    // what a left click on a feature of a layer shows: auto (the flood model outputs), attributes, river, boundary, none
    void SetLayerClick(const std::string & layer, const std::string & kind);
    // the card of the feature at a place, when a layer there has one
    bool FeatureClickAt(double lon, double lat);
    bool OpenTool(const std::string & id, bool simulation = false);
    // opens the form of a tool with some fields filled in (name to text)
    bool OpenToolWith(const std::string & id, const std::map<std::string,std::string> & values);
    // the command palette, for everything or for the tools of the data of a layer
    void OpenPalette(const std::string & layer = "");
    void Message(const std::string & title, const std::string & text, int kind = 0);

    // --- comparison of maps (ui/fhcompareui.cpp, fhcompare.h): swipe, lens, side by side, live difference ---
    // mode: FHCMP_SWIPE, FHCMP_LENS, FHCMP_SIDE, FHCMP_DIFF; preset: a hazard (flood, wind, ...) or a layer name for the
    // settings of the difference
    void StartCompare(const std::string & a, const std::string & b, int mode, const std::string & preset = "");
    void StopCompare();
    void ComparePreset(const std::string & what);
    void CompareResultWith(const std::string & result, const std::string & other);
    // the difference on the grid of A as a new layer (in the background); its name in made
    bool CompareSaveLayer(std::string & err, std::string * made = nullptr);
    // A, B and their difference at a place (the probe); false when nothing is compared
    bool CompareProbe(double lon, double lat, std::vector<std::pair<std::string,std::string>> & out);
    void DrawCompareBar();
    void DrawCompareDifferenceSettings();
    void DrawCompareOverlay();
    void DrawCompareLayerChip(const std::shared_ptr<UILayer> & l, float size);
    // --- scenarios (ui/fhscenarios.cpp): the runs of one model on that comparison ---
    void DrawScenarios();
    void ShowScenarios(const std::string & a, const std::string & b, const std::vector<std::string> & all);
    std::shared_ptr<struct FHScenarios> m_Scenarios;
    bool m_ScenariosShown = false;       // the maps of the panel are on the map
    bool m_CompareBlocked = false;       // the map does not move while the divider is dragged
    void SetLightTheme(bool light);
    void SetRibbonPinned(bool pinned);
    bool RibbonPinned() const { return m_RibbonPinned; }
    bool IsLightTheme() const;
    void ShowToolCategory(const std::string & category);
    void OpenScript(const std::string & path, const std::string & text = "");
    // the window with the groups, variables, dimensions and attributes of a data file
    void OpenStructure(const std::string & path);
    void ShowLayers(bool on) { m_ShowLayers = on; }
    bool LayersShown() const { return m_ShowLayers; }

    // simulation
    bool StartSimulation(const std::string & type, std::shared_ptr<ToolContext> ctx);
    void SimulationControl(const std::string & what);
    void SimulationSeek(double hours) { m_SimSeek = hours; }
    void SimulationShow(const std::string & name) { m_SimShow = name; m_SimNewLayer = true; m_SimSnapVersion = 0; m_SimSeekShown = -2.0; }
    void ShowTimeSeries(double lon, double lat);
    // the export dialog, and an export from a script (MapExport): written after the next frame
    void OpenExport();
    bool ExportFromScript(const std::string & path, const std::string & options, std::string & err);
    int ExportDone() const;
    // the profile of a layer (or of the simulation, empty name) along a line
    void ShowProfile(const std::string & layer, double lon0, double lat0, double lon1, double lat1);
    // the help page of a function, tool, hazard (hazard:flood) or topic (topic:scripts)
    void OpenDoc(const std::string & key);
    void ShowIssues() { m_ShowIssues = true; }
    // adaptation measures from scripts, and the files of the measures the runs of a hazard get
    bool AddMeasureFromScript(const std::string & option_id, const std::vector<double> & lonlat, const std::string & values, std::string & err);
    std::vector<std::pair<std::string,std::string>> MeasureFilesPublic(const std::string & hazard) { return MeasureFiles(hazard); }
    // the editor of a raster or vector layer
    void EditLayer(const std::string & layer);
    SimulationRunner * Runner() { return m_Sim.get(); }
    // size of the interface (1 is normal)
    void SetUIScale(float f) { m_UserScale = std::max(0.5f,std::min(2.0f,f)); m_RescalePending = true; }
    float UIScale() const { return m_UserScale; }
    // history of the console input (up and down keys)
    int ConsoleHistory(ImGuiInputTextCallbackData * data);

    bool m_AutoShow = true;
};

#endif // FF_HAS_VISUAL
#endif // FHSHELL_IMGUI_H
