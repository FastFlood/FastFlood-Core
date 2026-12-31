// The command palette (Ctrl+K): one search over everything the program can do: actions and panels, tools, layers, the
// data of the session, script functions and help pages, recent runs. Without text it shows the pinned and recent tools
// and the common actions. Opened for a layer (its menu, the bar of the selected layer) it lists the tools that take
// the data of that layer, and a tool is opened with the layer filled in. Keys: up and down, Enter, Esc.
#include "../../common/defines.h"

#if FF_HAS_VISUAL

#include "fhpanelsshared.h"
#include "fhshortcuts.h"

namespace
{

// an entry of the palette
struct PaletteItem
{
    std::string icon;
    std::string title;
    std::string detail;            // on the right: the kind, the category or the keys
    std::string section;           // the heading it is listed under
    double score = 0.0;
    std::function<void()> act;
    std::string pin;               // a tool that can be pinned (its id)
};

// how well text matches the words of the query: 0 not, higher better (all words must be in it; at the start of the
// title or of a word counts more)
double PaletteScore(const std::string & title, const std::string & more, const std::string & query)
{
    if(query.empty()) return 1.0;
    std::string t = FHLower(title), m = FHLower(more), q = FHLower(query);
    std::stringstream ss(q);
    std::string w;
    double score = 0.0;
    while(ss >> w)
    {
        size_t p = t.find(w);
        if(p != std::string::npos)
        {
            score += 3.0;
            if(p == 0) score += 3.0;
            else if(t[p - 1] == ' ' || t[p - 1] == '_') score += 1.5;
        }else if(m.find(w) != std::string::npos)
        {
            score += 1.0;
        }else
        {
            return 0.0;
        }
    }
    // shorter titles that match are closer
    return score + 1.0 / (1.0 + 0.05 * (double)(t.size()));
}

// the data type of the tool parameters for the data of a layer
std::string LayerDataType(const std::string & layer)
{
    std::shared_ptr<DataItem> di = GetDataCatalog().Find(layer);
    if(!di) return "";
    if(di->Kind() == DataKind::Raster) return "Map";
    if(di->Kind() == DataKind::Vector) return "Shapes";
    if(di->Kind() == DataKind::Table) return "Table";
    return "";
}

} // namespace

void FHShell::OpenPalette(const std::string & layer)
{
    m_PaletteOpen = true;
    m_PaletteFocus = true;
    m_PaletteQuery.clear();
    m_PaletteSel = 0;
    m_PaletteLayer = layer;
}

void FHShell::DrawPalette()
{
    if(!m_PaletteOpen) return;
    const FHUI::Palette & c = FHUI::Colors();
    float s = FHUI::Scale();
    ImGuiIO & io = ImGui::GetIO();
    //at the top in the middle, over everything (as the palettes of editors)
    float w = std::min(640.0f * s,io.DisplaySize.x - 40.0f * s);
    ImGui::SetNextWindowPos(ImVec2((io.DisplaySize.x - w) * 0.5f,std::max(m_RibbonHeight + 8.0f * s,70.0f * s)),ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(w,0),ImGuiCond_Always);
    if(m_PaletteFocus) ImGui::SetNextWindowFocus();
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding,10.0f * s);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(10.0f * s,10.0f * s));
    bool open = true;
    ImGui::Begin("##palette",&open,ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize);
    ImGui::PopStyleVar(2);

    std::string dtype = m_PaletteLayer.empty()? std::string() : LayerDataType(m_PaletteLayer);
    if(!m_PaletteLayer.empty())
    {
        ImGui::TextColored(c.text_secondary,"%s  Tools for %s",ICON_LC_LAYERS,m_PaletteLayer.c_str());
        ImGui::SameLine();
        if(ImGui::SmallButton("Show everything")) { m_PaletteLayer.clear(); dtype.clear(); }
    }
    if(m_PaletteFocus)
    {
        ImGui::SetKeyboardFocusHere();
        m_PaletteFocus = false;
    }
    std::string before = m_PaletteQuery;
    FHUI::SearchField("##palq",m_PaletteQuery,m_PaletteLayer.empty()? "Search actions, tools, layers, data, functions, help" : "Search the tools for this data",-1.0f);
    if(m_PaletteQuery != before) m_PaletteSel = 0;
    const std::string & q = m_PaletteQuery;

    //the entries
    std::vector<PaletteItem> items;
    auto add = [&](PaletteItem it, const std::string & more)
    {
        it.score = PaletteScore(it.title,more,q);
        if(it.score > 0.0) items.push_back(std::move(it));
    };
    if(m_PaletteLayer.empty())
    {
        //actions and panels (with their keys)
        struct Act { const char * icon; const char * title; const char * key; const char * words; std::function<void()> f; };
        std::vector<Act> acts = {
            {ICON_LC_FOLDER_OPEN,"Open data","open","files raster vector table import",[this](){ AskOpenData(); }},
            {ICON_LC_FOLDER_KANBAN,"Open a project","openproject","project fhproj",[this](){ OpenProjectDialog(2); }},
            {ICON_LC_LINK,"Open a scenario of fastflood.org","","shared link website global modelid flood landslide wind heat drought fire coast import",[this](){ AskScenarioLink(); }},
            {ICON_LC_LIST_TREE,"Explore the structure of a data file","","netcdf hdf5 grib zarr variables dimensions attributes metadata",[this](){ std::vector<std::string> f = openFileDialog({{"*","All files"},{"nc","NetCDF"},{"h5","HDF5"},{"hdf","HDF"},{"grib2","GRIB"},{"tif","GeoTIFF"},{"gpkg","GeoPackage"}},false,false); if(!f.empty()) OpenStructure(f[0]); }},
            {ICON_LC_SAVE_ALL,"Save the project","saveproject","project save",[this](){ SaveProjectNow(); }},
            {ICON_LC_LAYERS,"Layers","layers","list of layers",[this](){ m_ShowLayers = true; }},
            {ICON_LC_DATABASE,"Loaded data","catalog","data catalog session",[this](){ ShowDrawer(Drawer::Catalog); }},
            {ICON_LC_LIST_CHECKS,"Runs","","history results tools models",[this](){ ShowDrawer(Drawer::Runs); }},
            {ICON_LC_COLUMNS_2,"Compare scenarios","","runs before after baseline slider difference",[this](){ ShowDrawer(Drawer::Scenarios); }},
            {ICON_LC_TERMINAL,"Console","console","script log commands",[this](){ ShowDrawer(Drawer::Console); }},
            {ICON_LC_IMAGE_DOWN,"Export the map","export","image pdf figure print",[this](){ OpenExport(); }},
            {ICON_LC_SCAN,"Zoom to data","zoomdata","view extent",[this](){ m_Window->Command("MapZoomToData()"); }},
            {ICON_LC_BOX,"3D view","view3d","2d flat tilt globe terrain perspective",[this](){ Toggle3D(); }},
            {ICON_LC_RULER,"Measure a distance","measure","length",[this](){ StartMeasure(false); }},
            {ICON_LC_RULER,"Measure an area","measure","area surface",[this](){ StartMeasure(true); }},
            {ICON_LC_CHART_LINE,"Profile along a line","profile","cross section",[this](){ StartProfileOfTop(); }},
            {ICON_LC_SQUARE_DASHED_MOUSE_POINTER,"Select features","select","selection vector",[this](){ StartSelect(); }},
            {ICON_LC_WRENCH,"All tools","","toolbox list",[this](){ m_ToolCategory.clear(); m_ToolSearch.clear(); ShowDrawer(Drawer::ToolList); }},
            {ICON_LC_CLOUD_DOWNLOAD,"Datasets","","download elevation land use population discharge",[this](){ ShowDrawer(Drawer::Sources); }},
            {ICON_LC_THERMOMETER,"Climate of a place","","climate normals extremes",[this](){ ShowDrawer(Drawer::Climate); }},
            {ICON_LC_SETTINGS,"Settings","","preferences options theme",[this](){ ShowDrawer(Drawer::Settings); }},
            {ICON_LC_CIRCLE_USER,"Account","","sign in key login",[this](){ ShowDrawer(Drawer::Account); }},
            {ICON_LC_CIRCLE_HELP,"Help","","guide documentation manual",[this](){ m_ShowDocs = true; }},
            {ICON_LC_KEYBOARD,"Keyboard shortcuts","shortcuts","keys",[this](){ m_ShowShortcuts = true; }},
            {ICON_LC_FILE_CODE,"New script","","editor scripting",[this](){ OpenScript("",""); }},
            {ICON_LC_BELL,"Notifications","","tasks background downloads progress",[this](){ m_ShowNotices = true; }},
            {ICON_LC_UNDO_2,"Undo the last style change","","undo style",[this](){ UndoStyle(); }},
        };
        for(const Act & a : acts)
        {
            PaletteItem it;
            it.icon = a.icon;
            it.title = a.title;
            it.detail = a.key[0] != 0? FHShortcutKeys(a.key) : "";
            it.section = "Actions";
            it.act = a.f;
            add(it,a.words);
        }
    }
    //tools: the pinned and recent ones first without a query; for a layer only those that take its data
    std::vector<std::string> pinned = FHSettingList("PinnedTools"), recent = FHSettingList("RecentTools");
    for(const ToolInfo * t : GetToolRegistry().All())
    {
        std::string param;
        if(!dtype.empty())
        {
            for(const ToolParam & p : t->params)
            {
                if(p.type == ParamType::Data && p.data_type == dtype) { param = p.name; break; }
            }
            if(param.empty()) continue;
        }
        bool is_pinned = std::find(pinned.begin(),pinned.end(),t->id) != pinned.end();
        bool is_recent = std::find(recent.begin(),recent.end(),t->id) != recent.end();
        if(q.empty() && dtype.empty() && !is_pinned && !is_recent) continue;
        PaletteItem it;
        it.icon = is_pinned? ICON_LC_PIN : ICON_LC_WRENCH;
        it.title = t->name.empty()? FHPrettyName(t->id) : t->name;
        it.detail = t->category.substr(0,t->category.find('/'));
        it.section = q.empty()? (is_pinned? "Pinned tools" : (is_recent? "Recent tools" : "Tools")) : "Tools";
        it.pin = t->id;
        std::string id = t->id, layer = m_PaletteLayer;
        it.act = [this, id, param, layer]()
        {
            if(!param.empty()) OpenToolWith(id,{{param,layer}});
            else OpenTool(id);
        };
        std::string words;
        for(const std::string & k : t->keywords) words += k + " ";
        add(it,t->id + " " + t->category + " " + words + t->description.substr(0,200));
        // pinned and recent first, the recent in their order
        if(!items.empty() && items.back().pin == t->id)
        {
            if(is_pinned) items.back().score += 100.0;
            if(is_recent) items.back().score += 50.0 - (double)(std::find(recent.begin(),recent.end(),t->id) - recent.begin());
        }
    }
    if(m_PaletteLayer.empty() && !q.empty())
    {
        //layers on the map: show it, its style
        for(const auto & ly : m_Window->Layers())
        {
            PaletteItem it;
            it.icon = ICON_LC_LAYERS;
            it.title = ly->GetName();
            it.detail = "Layer";
            it.section = "Layers";
            std::string name = ly->GetName();
            it.act = [this, name](){ m_ShowLayers = true; m_StyleWindowLayer = name; };
            add(it,"layer style");
        }
        //data of the session
        for(const std::shared_ptr<DataItem> & d : GetDataCatalog().Items())
        {
            PaletteItem it;
            it.icon = FHKindIcon(d->Kind());
            it.title = d->Name();
            it.detail = d->TypeName();
            it.section = "Data";
            std::string name = d->Name();
            it.act = [this, name](){ m_SelectedData = name; ShowDrawer(Drawer::Catalog); };
            add(it,d->TypeName());
        }
        //script functions and their help
        std::string last;
        for(const FHRefFunction & f : FHFunctions())
        {
            if(f.name == last) continue;
            last = f.name;
            PaletteItem it;
            it.icon = ICON_LC_SQUARE_FUNCTION;
            it.title = f.name;
            it.detail = f.group;
            it.section = "Script functions and help";
            std::string name = f.name;
            it.act = [this, name](){ OpenDoc(name); };
            add(it,f.group + " " + f.description.substr(0,160));
            if(!items.empty() && items.back().title == f.name) items.back().score *= 0.6;
        }
        //runs of this session
        for(const auto & r : GetToolRunManager().Runs())
        {
            PaletteItem it;
            it.icon = ICON_LC_HISTORY;
            it.title = r->tool_id + " #" + std::to_string(r->id);
            it.detail = r->State() == ToolRunState::Done? "Done" : (r->State() == ToolRunState::Failed? "Failed" : "Running");
            it.section = "Runs";
            size_t id = r->id;
            it.act = [this, id](){ m_SelectedRun = id; ShowDrawer(Drawer::Runs); };
            add(it,"run result");
        }
    }
    //the best first, and at most 60
    std::stable_sort(items.begin(),items.end(),[](const PaletteItem & a, const PaletteItem & b){ return a.score > b.score; });
    if(items.size() > 60) items.resize(60);
    // without a query: grouped by their section in a fixed order
    if(q.empty())
    {
        static const std::vector<std::string> order = {"Pinned tools","Recent tools","Actions","Tools"};
        std::stable_sort(items.begin(),items.end(),[](const PaletteItem & a, const PaletteItem & b)
        {
            auto ia = std::find(order.begin(),order.end(),a.section), ib = std::find(order.begin(),order.end(),b.section);
            return ia < ib;
        });
    }
    int n = (int)(items.size());
    if(n > 0)
    {
        if(ImGui::IsKeyPressed(ImGuiKey_DownArrow)) m_PaletteSel = (m_PaletteSel + 1) % n;
        if(ImGui::IsKeyPressed(ImGuiKey_UpArrow)) m_PaletteSel = (m_PaletteSel + n - 1) % n;
        m_PaletteSel = std::clamp(m_PaletteSel,0,n - 1);
    }
    bool run = n > 0 && (ImGui::IsKeyPressed(ImGuiKey_Enter,false) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter,false));
    int clicked = -1;
    ImGui::Spacing();
    float list_h = std::min((float)(std::max(n,1)) * (ImGui::GetFrameHeight() + 4.0f * s) + 60.0f * s,io.DisplaySize.y * 0.6f);
    ImGui::BeginChild("##palres",ImVec2(0,list_h),ImGuiChildFlags_None);
    // searched: the best ones first whatever they are, so a kind can come back: its heading only the first time
    std::string section;
    std::set<std::string> headed;
    for(int i = 0; i < n; i++)
    {
        PaletteItem & it = items[(size_t)(i)];
        if(it.section != section)
        {
            section = it.section;
            FHUI::SectionHeader((headed.insert(section).second? section : section + ", more").c_str());
        }
        ImGui::PushID(i);
        // a pin at the right of tools: pinned tools come first, here and in the list of tools
        ImVec2 row = ImGui::GetCursorScreenPos();
        float rw = ImGui::GetContentRegionAvail().x;
        ImGui::SetNextItemAllowOverlap();
        if(FHUI::ListRow(it.icon.c_str(),it.title.c_str(),it.pin.empty()? it.detail.c_str() : "",i == m_PaletteSel)) clicked = i;
        // the mouse chooses too, when it moves
        ImVec2 md = ImGui::GetIO().MouseDelta;
        if(ImGui::IsItemHovered() && md.x * md.x + md.y * md.y > 0.0f) m_PaletteSel = i;
        float rh = ImGui::GetItemRectSize().y;
        if(!it.pin.empty())
        {
            // the category, and a pin at the right: pinned tools come first, here and in the list of tools
            ImVec2 after = ImGui::GetCursorScreenPos();
            float pb = ImGui::GetFrameHeight();
            ImGui::PushFont(FHUI::Font(FHUI::FontSmall));
            ImVec2 ts = ImGui::CalcTextSize(it.detail.c_str());
            ImGui::GetWindowDrawList()->AddText(ImVec2(row.x + rw - pb - ts.x - 10.0f * s,row.y + (rh - ts.y) * 0.5f),ImGui::ColorConvertFloat4ToU32(c.text_disabled),it.detail.c_str());
            ImGui::PopFont();
            ImGui::SetCursorScreenPos(ImVec2(row.x + rw - pb,row.y + (rh - pb) * 0.5f));
            bool pinned_now = FHInSettingList("PinnedTools",it.pin);
            if(FHUI::IconButton(pinned_now? ICON_LC_PIN_OFF : ICON_LC_PIN,pinned_now? "Unpin" : "Pin: first in the palette and the list of tools",pinned_now))
            {
                FHToggleInSettingList("PinnedTools",it.pin);
                clicked = -1;
            }
            ImGui::SetCursorScreenPos(after);
        }
        if(i == m_PaletteSel && (ImGui::IsKeyPressed(ImGuiKey_DownArrow) || ImGui::IsKeyPressed(ImGuiKey_UpArrow))) ImGui::SetScrollHereY(0.5f);
        ImGui::PopID();
    }
    if(n == 0)
    {
        ImGui::TextColored(c.text_secondary,"%s",q.empty()? "Type to search" : "Nothing found");
    }
    // an item after the cursor was put back below the pin of the last row
    ImGui::Dummy(ImVec2(0.0f,0.0f));
    ImGui::EndChild();
    ImGui::TextColored(c.text_disabled,"%s",ICON_LC_ARROW_UP_DOWN "  choose     Enter  open     Esc  close");
    // Esc, or a click outside it, closes it
    bool close = !open || ImGui::IsKeyPressed(ImGuiKey_Escape,false) ||
                 (ImGui::IsMouseClicked(0) && !ImGui::IsWindowHovered(ImGuiHoveredFlags_RootAndChildWindows | ImGuiHoveredFlags_AllowWhenBlockedByActiveItem));
    ImGui::End();
    int which = clicked >= 0? clicked : (run? m_PaletteSel : -1);
    if(which >= 0 && which < n)
    {
        m_PaletteOpen = false;
        std::function<void()> f = items[(size_t)(which)].act;
        if(f) f();
        return;
    }
    if(close) m_PaletteOpen = false;
}

#endif
