// The panels of the interface: the drawers, opening tools and scripts, keyboard shortcuts, the list of tools and the
// data catalog (the other panels: fhpanelsshared.h).
#include "fhi18n.h"
#include "../../common/defines.h"

#if FF_HAS_VISUAL

#include "fhpanelsshared.h"
#include "../fhscripttrust.h"

// --- drawers ------------------------------------------------------------------------------------------------------------

void FHShell::ShowDrawer(Drawer d)
{
    if(d == Drawer::Tool && !m_Form)
    {
        d = Drawer::None;
    }
    // a page opened from another page: Back goes to it
    if(d == Drawer::None) m_DrawerBack.clear();
    else if(m_FullPage && m_Drawer != Drawer::None && m_Drawer != Drawer::Account && m_Drawer != d)   // (the account: a tab of the settings)
    {
        m_DrawerBack.erase(std::remove(m_DrawerBack.begin(),m_DrawerBack.end(),d),m_DrawerBack.end());
        m_DrawerBack.push_back(m_Drawer);
    }
    if(d == Drawer::Scenarios && m_Drawer != d) m_ScenariosShown = false;
    m_Drawer = d;
    if(d != Drawer::None)
    {
        m_ShowStart = false;
    }
}

bool FHShell::ShowPanel(const std::string & name_in)
{
    std::string name = FHLower(name_in);
    if(name == "layers")
    {
        m_ShowLayers = true;
    }else if(name == "data" || name == "catalog")
    {
        ShowDrawer(Drawer::Catalog);
    }else if(name == "tools")
    {
        m_ToolCategory.clear();
        ShowDrawer(Drawer::ToolList);
    }else if(name == "runs")
    {
        ShowDrawer(Drawer::Runs);
    }else if(name == "simulation")
    {
        ShowDrawer(Drawer::Simulation);
    }else if(name == "reference" || name == "functions" || name == "types")
    {
        m_RefKind = name == "types"? "types" : (name == "reference"? m_RefKind : "functions");
        ShowDrawer(Drawer::Reference);
    }else if(name == "console" || name == "log")
    {
        ShowDrawer(Drawer::Console);
    }else if(name == "account")
    {
        ShowDrawer(Drawer::Account);
    }else if(name == "datasets" || name == "sources")
    {
        ShowDrawer(Drawer::Sources);
    }else if(name == "climate")
    {
        ShowDrawer(Drawer::Climate);
    }else if(name == "settings")
    {
        ShowDrawer(Drawer::Settings);
    }else if(name == "adaptation" || name == "measures")
    {
        ShowDrawer(Drawer::Adaptation);
    }else if(name == "scenarios")
    {
        ShowDrawer(Drawer::Scenarios);
    }else if(name == "structures" || name == "loads")
    {
        ShowDrawer(Drawer::Structures);
    }else if(name == "help" || name == "docs")
    {
        OpenDoc(m_DocKey);
    }else if(name == "issues" || name == "problems")
    {
        m_ShowIssues = true;
    }else if(name == "script" || name == "editor")
    {
        m_Tab = "Script";
        m_ShowEditor = true;
        if(m_EditorTabs.empty())
        {
            OpenScript("");
        }
    }else if(name == "none" || name == "close" || name.empty())
    {
        ShowDrawer(Drawer::None);
        m_ShowLayers = false;
    }else if(FHFindPanel(name_in) != nullptr)
    {
        m_ModulePanel = name_in;
        ShowDrawer(Drawer::Module);
    }else
    {
        return false;
    }
    return true;
}

// a panel of a module
void FHShell::DrawModulePanel()
{
    const FHPanel * p = FHFindPanel(m_ModulePanel);
    if(p == nullptr)
    {
        m_Drawer = Drawer::None;
        return;
    }
    if(!BeginDrawer(p->title.c_str(),p->icon.empty()? ICON_LC_BOX : p->icon.c_str()))
    {
        EndDrawer();
        return;
    }
    if(p->draw)
    {
        ImGui::PushID(p->id.c_str());
        p->draw();
        ImGui::PopID();
    }
    EndDrawer();
}

void FHShell::ShowToolCategory(const std::string & category)
{
    m_ToolCategory = category;
    m_ToolSearch.clear();
    ShowDrawer(Drawer::ToolList);
}

bool FHShell::OpenToolWith(const std::string & id, const std::map<std::string,std::string> & values)
{
    if(!OpenTool(id) || !m_Form)
    {
        return false;
    }
    for(const auto & kv : values)
    {
        FormField & f = m_Form->fields[kv.first];
        f.text = kv.second;
        f.flag = kv.second == "true";
        f.set = true;
    }
    return true;
}

bool FHShell::OpenTool(const std::string & id, bool simulation)
{
    //the custom simulation of a model is the second tab of its hazard form (as on the website)
    if(id.rfind("Run",0) == 0 && m_OpeningCustom == false)
    {
        for(const CommandLineProgram & prog : GetCommandLinePrograms())
        {
            std::string sn = prog.name.rfind("Fast",0) == 0? prog.name.substr(4) : prog.name;
            if(id == "Run" + prog.name && GetToolRegistry().Find("AutoHazard" + sn) != nullptr)
            {
                m_OpeningCustom = true;
                bool ok = OpenTool("AutoHazard" + sn);
                m_OpeningCustom = false;
                if(ok && m_Form && m_Form->custom_form)
                {
                    m_Form->form_tab = 1;
                    return true;
                }
            }
        }
    }
    const ToolInfo * info = nullptr;
    const SimulationType * st = FindSimulationType(id);
    if(st != nullptr)
    {
        info = &st->tool;
        simulation = true;
    }else
    {
        info = GetToolRegistry().Find(id);
        simulation = false;
    }
    if(info == nullptr)
    {
        Message("No tool " + id,"",2);
        return false;
    }
    //a running simulation: show it instead of a new form
    if(simulation && m_Sim && m_Sim->Active())
    {
        ShowDrawer(Drawer::Simulation);
        return true;
    }
    //the form of this tool is open, or was open before: as it was left (what was filled in stays)
    std::string cache_key = info->id + (simulation? "#sim" : "");
    if(m_Form && m_Form->tool.id == info->id && m_Form->simulation == simulation)
    {
        ShowDrawer(Drawer::Tool);
        return true;
    }
    if(m_Form)
    {
        std::string old_key = m_Form->tool.id + (m_Form->simulation? "#sim" : "");
        m_FormCacheOrder.erase(std::remove(m_FormCacheOrder.begin(),m_FormCacheOrder.end(),old_key),m_FormCacheOrder.end());
        m_FormCacheOrder.push_back(old_key);
        m_FormCache[old_key] = std::move(m_Form);
        while(m_FormCacheOrder.size() > 16)
        {
            m_FormCache.erase(m_FormCacheOrder.front());
            m_FormCacheOrder.erase(m_FormCacheOrder.begin());
        }
    }
    {
        auto cached = m_FormCache.find(cache_key);
        if(cached != m_FormCache.end() && cached->second)
        {
            m_Form = std::move(cached->second);
            m_FormCache.erase(cached);
            m_FormCacheOrder.erase(std::remove(m_FormCacheOrder.begin(),m_FormCacheOrder.end(),cache_key),m_FormCacheOrder.end());
            m_Form->message.clear();
            // an area drawn since: for an area that is not filled in
            for(const ToolParam & p : m_Form->tool.params)
            {
                FormField & f = m_Form->fields[p.name];
                if(p.type == ParamType::Region && !f.has_region && m_ShowArea)
                {
                    f.region = m_Area;
                    f.has_region = true;
                    f.set = true;
                }
            }
            ShowDrawer(Drawer::Tool);
            return true;
        }
    }
    auto init_form = [&](ToolForm & tf, const ToolInfo & ti, bool sim)
    {
        tf.tool = ti;
        tf.simulation = sim;
        for(const ToolParam & p : ti.params)
        {
            FormField f;
            f.text = p.default_value;
            f.set = !p.default_value.empty();
            // a number whose default means "not set" (-1: of the material): an empty field, its meaning as the hint
            if((p.type == ParamType::Number || p.type == ParamType::Integer) && !p.default_value.empty())
            {
                size_t k = p.description.find(p.default_value + ": ");
                if(k != std::string::npos && (k == 0 || p.description[k - 1] == '(' || p.description[k - 1] == ' '))
                {
                    f.text.clear();
                    f.set = false;
                }
            }
            if(p.type == ParamType::Bool)
            {
                std::string d = FHLower(p.default_value);
                f.flag = d == "true" || d == "1" || d == "yes";
            }
            if(p.toggle)
            {
                f.flag = p.default_value != "none";
            }
            if(p.type == ParamType::Region && m_ShowArea)
            {
                f.region = m_Area;
                f.has_region = true;
                f.set = true;
            }
            tf.fields[p.name] = f;
        }
    };
    m_Form.reset(new ToolForm());
    init_form(*m_Form,*info,simulation);
    //the defaults of the website for the hazard forms: an event of 50 years (droughts and erosion 25), floods from heavy
    //rain and rivers (the tools themselves keep their defaults for scripts and the command line)
    if(FHIsAutoHazardForm(info->id) || info->id == "SimulateFullFlood")
    {
        bool long_term = info->id.find("Drought") != std::string::npos || info->id.find("Erosion") != std::string::npos;
        auto it = m_Form->fields.find("return_period");
        const ToolParam * rp = info->Param("return_period");
        if(it != m_Form->fields.end() && rp != nullptr && (rp->type == ParamType::Number || rp->type == ParamType::Integer))
        {
            it->second.text = long_term? "25" : "50";
            it->second.set = true;
        }
        if(info->id == "AutoHazardFlood" || info->id == "AutoForecastFlood")
        {
            auto sc = m_Form->fields.find("scenario");
            if(sc != m_Form->fields.end() && sc->second.text == "flashflood")
            {
                sc->second.text = "flashflood+fluvialflood";
                sc->second.set = true;
            }
        }
    }
    //the input: the layer selected in the list of layers, when it is data of the kind the tool takes; an input that is an
    //elevation model only gets a layer that is one (by its name: a selected "discharge" is not the elevation), else
    //the first elevation model of the data
    {
        auto lower = [](std::string t) { for(char & ch : t) ch = (char)(std::tolower((unsigned char)(ch))); return t; };
        auto is_elevation_input = [&lower](const ToolParam & p)
        {
            std::string n = lower(p.name), d = lower(p.description), l = lower(p.label);
            return n == "dem" || n == "dtm" || n == "dsm" || n == "elevation" || d.rfind("the elevation model",0) == 0 || l.find("elevation") != std::string::npos;
        };
        auto looks_elevation = [&lower](const std::string & name)
        {
            std::string n = lower(name);
            for(const char * w : {"dem","dtm","dsm","elev","height","terrain","topo","srtm","cop30","cop90","ahn","lidar","bathy","gebco","relief","hoogte"})
                if(n.find(w) != std::string::npos) return true;
            return false;
        };
        std::shared_ptr<UILayer> sl = m_SelectedLayerUID != 0? m_Window->GetLayerByUID(m_SelectedLayerUID) : nullptr;
        std::shared_ptr<DataItem> di = sl? GetDataCatalog().Find(sl->GetName()) : nullptr;
        for(const ToolParam & p : info->params)
        {
            if(p.type != ParamType::Data || p.advanced) continue;
            FormField & f = m_Form->fields[p.name];
            bool fits = di && (p.data_type.empty() || di->TypeName() == p.data_type);
            if(is_elevation_input(p))
            {
                if(fits && !looks_elevation(di->Name())) fits = false;
                if(f.text.empty() && !fits)
                {
                    for(const auto & it : GetDataCatalog().Items())
                    {
                        if((p.data_type.empty() || it->TypeName() == p.data_type) && looks_elevation(it->Name()))
                        {
                            f.text = it->Name();
                            f.set = true;
                            break;
                        }
                    }
                }
            }
            if(fits && f.text.empty())
            {
                f.text = di->Name();
                f.set = true;
            }
            // only the first input
            break;
        }
    }
    //for AutoHazard* tools, also attach the full CLI tool form for the Custom tab
    // also for the scenario and the forecast: options of the model can be added to them too
    std::string shortname;
    if(!simulation && FHAutoHazardKind(info->id,&shortname) >= 0)
    {
        for(const CommandLineProgram & prog : GetCommandLinePrograms())
        {
            std::string sn = prog.name.rfind("Fast",0) == 0? prog.name.substr(4) : prog.name;
            if(sn == shortname)
            {
                if(const ToolInfo * full = GetToolRegistry().Find("Run" + prog.name))
                {
                    m_Form->custom_form.reset(new ToolForm());
                    init_form(*m_Form->custom_form,*full,false);
                    //the main outputs of the model are written by default
                    for(const std::string & o : prog.main_outputs)
                    {
                        auto it = m_Form->custom_form->fields.find(o);
                        if(it != m_Form->custom_form->fields.end())
                        {
                            it->second.text = (o.size() > 3? o.substr(0,o.size() - 3) : o) + ".tif";
                            it->second.set = true;
                        }
                    }
                }
                break;
            }
        }
    }
    ShowDrawer(Drawer::Tool);
    return true;
}

// the folder of the scripts that come with the program (its data folder: the examples)
std::string FHShell::BuiltinScriptsFolder() const
{
    return FHUI::DataFolder();
}

// a script in the editor; a file from elsewhere (fhscripttrust.h) is asked about first
void FHShell::OpenScript(const std::string & path, const std::string & text)
{
    if(!path.empty())
    {
        for(size_t i = 0; i < m_EditorTabs.size(); i++)
        {
            if(m_EditorTabs[i].path == path)
            {
                m_EditorSelect = (int)(i);
                m_ShowEditor = true;
                return;
            }
        }
    }
    if(!path.empty() && text.empty())
    {
        bool ok = false;
        std::string content = fhtrust::ReadText(path,ok);
        fhtrust::Origin o = ok? fhtrust::OfFile(path,content,BuiltinScriptsFolder()) : fhtrust::Origin();
        if(o.foreign)
        {
            for(const ScriptTrustAsk & a : m_TrustAsks)
            {
                if(!a.run && a.path == path)
                {
                    return;
                }
            }
            ScriptTrustAsk a;
            a.path = path;
            a.file = path;
            a.reason = o.reason;
            m_TrustAsks.push_back(a);
            return;
        }
    }
    OpenScriptNow(path,text,false,"");
}

void FHShell::OpenScriptNow(const std::string & path, const std::string & text, bool foreign, const std::string & reason)
{
    //already open
    if(!path.empty())
    {
        for(size_t i = 0; i < m_EditorTabs.size(); i++)
        {
            if(m_EditorTabs[i].path == path)
            {
                m_EditorSelect = (int)(i);
                m_ShowEditor = true;
                return;
            }
        }
    }
    EditorTab t;
    t.path = path;
    t.foreign = foreign;
    t.foreign_reason = reason;
    t.editor = std::make_shared<TextEditor>();
    t.editor->SetLanguage(TextEditorAngelScript::getDefinition());
    t.editor->SetPalette(FHUI::IsLight()? TextEditor::GetLightPalette() : TextEditor::GetDarkPalette());
    t.editor->SetTabSize(4);
    t.editor->SetInsertSpacesOnTabs(true);
    t.editor->SetShowMatchingBrackets(true);
    t.editor->SetCompletePairedGlyphs(true);
    t.editor->SetFindReplaceEnabled(true);
    t.editor->SetAutoCompleteConfig(FHAutoCompleteConfig());
    TextEditor * ed_ptr = t.editor.get();
    //the gutter of the debugger: a click sets or removes a breakpoint, the arrow is the line where it stands still
    t.editor->SetLineDecorator(2,[this, ed_ptr](TextEditor::Decorator & d)
    {
        EditorTab * et = nullptr;
        for(EditorTab & e : m_EditorTabs)
        {
            if(e.editor.get() == ed_ptr) et = &e;
        }
        if(et == nullptr)
        {
            return;
        }
        int line = (int)(d.line) + 1;
        ImVec2 p = ImGui::GetCursorScreenPos();
        ImDrawList * dl = ImGui::GetWindowDrawList();
        float r = std::min(d.width,d.height) * 0.32f;
        ImVec2 cc(p.x + d.width * 0.5f,p.y + d.height * 0.5f);
        bool hov = ImGui::IsMouseHoveringRect(p,ImVec2(p.x + d.width,p.y + d.height));
        if(et->breakpoints.count(line) > 0)
        {
            dl->AddCircleFilled(cc,r,IM_COL32(220,38,38,255));
        }else if(hov)
        {
            dl->AddCircleFilled(cc,r,IM_COL32(220,38,38,90));
        }
        FHScriptDebugger & dbg = FHScriptDebugger::Get();
        if(dbg.Paused() && m_ScriptRunEditor == ed_ptr && dbg.PausedLine() == line)
        {
            ImVec2 a(p.x + d.width * 0.15f,p.y + d.height * 0.25f), b(p.x + d.width * 0.15f,p.y + d.height * 0.75f), c2(p.x + d.width * 0.9f,p.y + d.height * 0.5f);
            dl->AddTriangleFilled(a,b,c2,IM_COL32(234,179,8,255));
            dl->AddRectFilled(ImVec2(p.x + d.width,p.y),ImVec2(p.x + 4000.0f,p.y + d.height),IM_COL32(234,179,8,40));
        }
        if(ImGui::InvisibleButton("##bp",ImVec2(d.width,d.height)))
        {
            ToggleBreakpoint(*et,line);
        }
        if(ImGui::IsItemHovered())
        {
            FHUI::ShowTooltip("Breakpoint (F9): the script stops before this line");
        }
    });
    t.editor->SetTextContextMenuCallback([this, ed_ptr](TextEditor::PopupData & data)
    {
        for(EditorTab & et : m_EditorTabs)
        {
            if(et.editor.get() == ed_ptr)
            {
                DrawEditorContextMenu(et,data.pos.line,data.pos.index);
                break;
            }
        }
    });
    std::string content = text;
    if(!path.empty() && text.empty())
    {
        bool ok = false;
        content = fhtrust::ReadText(path,ok);
        t.title = fhutf8::PathText(fhutf8::U8Path(path).filename());
    }else
    {
        int n = 1;
        for(const EditorTab & e : m_EditorTabs)
        {
            if(e.path.empty())
            {
                n++;
            }
        }
        t.title = "script" + std::to_string(n) + ".as";
        if(content.empty())
        {
            content = "// script, F5 runs it\n// lines without a main function are run as they are\n\nvoid main()\n{\n    Print(\"Hello from FastHazard\");\n}\n";
        }
    }
    //no CR in the editor
    content.erase(std::remove(content.begin(),content.end(),'\r'),content.end());
    t.editor->SetText(content);
    t.saved_undo = t.editor->GetUndoIndex();
    m_EditorTabs.push_back(t);
    m_EditorSelect = (int)(m_EditorTabs.size()) - 1;
    m_EditorActive = m_EditorSelect;
    m_ShowEditor = true;
}

FHShell::EditorTab * FHShell::ActiveEditor()
{
    if(m_EditorActive >= 0 && m_EditorActive < (int)(m_EditorTabs.size()))
    {
        return &m_EditorTabs[m_EditorActive];
    }
    return nullptr;
}

void FHShell::RunActiveScript()
{
    EditorTab * tab = ActiveEditor();
    if(tab == nullptr)
    {
        return;
    }
    FHScriptDebugger & dbg = FHScriptDebugger::Get();
    if(dbg.Paused())
    {
        //F5 while it stands still: on to the next breakpoint
        dbg.Do(FHScriptDebugger::Command::Continue);
        return;
    }
    if(dbg.Running())
    {
        Message("Script","A script of the editor still runs (stop it with the square button)",2);
        return;
    }
    if(!ScriptMayRun(*tab))
    {
        return;
    }
    RunEditorTab(*tab);
}

// a script from elsewhere, or one that includes a file from elsewhere, is asked about before it runs (false: asked)
bool FHShell::ScriptMayRun(EditorTab & tab)
{
    fhtrust::Origin o;
    if(tab.foreign)
    {
        o.foreign = true;
        o.reason = tab.foreign_reason;
        o.file = tab.path;
    }else
    {
        std::vector<std::string> folders;
        if(!tab.path.empty())
        {
            folders.push_back(fhutf8::PathText(fhutf8::U8Path(tab.path).parent_path()));
        }
        if(GetUIScriptHost().get_working_dir)
        {
            folders.push_back(GetUIScriptHost().get_working_dir());
        }
        o = fhtrust::OfIncludes(tab.editor->GetText(),folders,BuiltinScriptsFolder());
    }
    if(!o.foreign)
    {
        return true;
    }
    for(const ScriptTrustAsk & a : m_TrustAsks)
    {
        if(a.run && a.editor == tab.editor.get())
        {
            return false;
        }
    }
    ScriptTrustAsk a;
    a.run = true;
    a.path = tab.path;
    a.file = o.file;
    a.reason = o.reason;
    a.editor = tab.editor.get();
    m_TrustAsks.push_back(a);
    return false;
}

void FHShell::RunEditorTab(EditorTab & tab_ref)
{
    EditorTab * tab = &tab_ref;
    FHScriptDebugger & dbg = FHScriptDebugger::Get();
    std::string code = tab->editor->GetText();
    tab->editor->ClearMarkers();
    m_ScriptErrors.clear();
    dbg.SetBreakpoints(tab->breakpoints);
    m_DebugFrame = 0;
    m_ScriptRun = m_Window->Command(code,"script");
    m_ScriptRunEditor = tab->editor.get();
    m_ScriptMarked = 0;
    if(m_Drawer != Drawer::Console)
    {
        ShowDrawer(Drawer::Console);
    }
}

// the question about a script from elsewhere: open it to read, or run it (once, or trusted from now on)
void FHShell::DrawScriptTrust()
{
    if(m_TrustAsks.empty())
    {
        return;
    }
    const FHUI::Palette & c = FHUI::Colors();
    float s = FHUI::Scale();
    ScriptTrustAsk a = m_TrustAsks.front();
    const char * title = a.run? "Run a script from elsewhere?###scripttrust" : "A script from elsewhere###scripttrust";
    if(!ImGui::IsPopupOpen("###scripttrust"))
    {
        ImGui::OpenPopup(title);
    }
    FHUI::CenterNextWindow();
    if(!ImGui::BeginPopupModal(title,nullptr,ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings))
    {
        return;
    }
    auto done = [this]()
    {
        m_TrustAsks.erase(m_TrustAsks.begin());
        ImGui::CloseCurrentPopup();
    };
    auto tab_of = [this](TextEditor * ed) -> EditorTab *
    {
        for(EditorTab & t : m_EditorTabs)
        {
            if(t.editor.get() == ed) return &t;
        }
        return nullptr;
    };
    ImGui::PushTextWrapPos(460.0f * s);
    ImGui::TextColored(c.warning,ICON_LC_SHIELD_ALERT "  %s",a.reason.c_str());
    ImGui::Spacing();
    ImGui::TextUnformatted("A script is a program: it can read, change and delete your files, download and send data, and start the hazard models. "
                           "Open and run it only when you know where it comes from, and read it before you run it.");
    if(!a.file.empty())
    {
        ImGui::Spacing();
        ImGui::TextColored(c.text_secondary,"%s",a.file.c_str());
    }
    ImGui::PopTextWrapPos();
    ImGui::Spacing();
    float bw = 150.0f * s;
    if(!a.run)
    {
        if(FHUI::PrimaryButton("Open to read",ImVec2(bw,0)))
        {
            done();
            OpenScriptNow(a.path,"",true,a.reason);
        }
        FHUI::Tooltip("Opens it in the editor with this warning above it; it is asked again before it runs");
        ImGui::SameLine();
        if(FHUI::SecondaryButton("Trust and open",ImVec2(bw,0)))
        {
            bool ok = false;
            std::string text = fhtrust::ReadText(a.path,ok);
            if(ok) fhtrust::Store::Get().Add(text,a.path);
            done();
            OpenScriptNow(a.path,"",false,"");
        }
        FHUI::Tooltip("This script (as it is now) is trusted on this computer from now on: no more warnings for it");
    }else
    {
        if(FHUI::PrimaryButton("Run once",ImVec2(bw,0)))
        {
            done();
            if(EditorTab * t = tab_of(a.editor)) RunEditorTab(*t);
        }
        FHUI::Tooltip("Runs it now; it is asked again next time");
        ImGui::SameLine();
        if(FHUI::SecondaryButton("Trust and run",ImVec2(bw,0)))
        {
            done();
            if(EditorTab * t = tab_of(a.editor))
            {
                if(t->foreign)
                {
                    fhtrust::Store::Get().Add(t->editor->GetText(),t->path);
                    t->foreign = false;
                    t->foreign_reason.clear();
                }else if(!a.file.empty())
                {
                    // an included file from elsewhere
                    bool ok = false;
                    std::string text = fhtrust::ReadText(a.file,ok);
                    if(ok) fhtrust::Store::Get().Add(text,a.file);
                }
                RunEditorTab(*t);
            }
        }
        FHUI::Tooltip("Trusts the script (and the file it includes) as it is now, on this computer, and runs it");
    }
    ImGui::SameLine();
    if(FHUI::SecondaryButton("Cancel",ImVec2(100.0f * s,0)))
    {
        done();
    }
    ImGui::EndPopup();
}

// the script with an indentation of 4 spaces per level of braces, spaces after commas, no trailing spaces
static std::string FHFormatScript(const std::string & text)
{
    std::istringstream is(text);
    std::string line, out;
    int level = 0;
    bool in_comment = false;
    while(std::getline(is,line))
    {
        if(!line.empty() && line.back() == '\r')
        {
            line.pop_back();
        }
        size_t a = line.find_first_not_of(" \t");
        std::string t = a == std::string::npos? std::string() : line.substr(a);
        while(!t.empty() && (t.back() == ' ' || t.back() == '\t'))
        {
            t.pop_back();
        }
        //count braces outside strings and comments
        int open = 0, close_first = 0;
        bool in_str = false;
        char q = 0;
        bool leading = true;
        for(size_t i = 0; i < t.size(); i++)
        {
            char ch = t[i];
            if(in_comment)
            {
                if(ch == '*' && i + 1 < t.size() && t[i + 1] == '/') { in_comment = false; i++; }
                continue;
            }
            if(in_str)
            {
                if(ch == '\\') { i++; continue; }
                if(ch == q) in_str = false;
                continue;
            }
            if(ch == '"' || ch == '\'') { in_str = true; q = ch; leading = false; continue; }
            if(ch == '/' && i + 1 < t.size() && t[i + 1] == '/') break;
            if(ch == '/' && i + 1 < t.size() && t[i + 1] == '*') { in_comment = true; i++; continue; }
            if(ch == '{') { open++; leading = false; }
            else if(ch == '}') { if(leading) close_first++; else open--; }
            else if(ch != ' ' && ch != '\t') leading = false;
        }
        int indent = std::max(0,level - close_first);
        if(!t.empty())
        {
            out += std::string(indent * 4,' ') + t;
        }
        out += "\n";
        level = std::max(0,level - close_first + open);
    }
    return out;
}

void FHShell::FormatActiveScript()
{
    EditorTab * tab = ActiveEditor();
    if(tab == nullptr)
    {
        return;
    }
    std::string f = FHFormatScript(tab->editor->GetText());
    if(f != tab->editor->GetText())
    {
        //one change, so it can be undone
        tab->editor->ReplaceSectionText(TextEditor::DocPos(0,0),TextEditor::DocPos(tab->editor->GetLineCount(),0),f);
    }
}

void FHShell::SaveActiveScript(bool ask)
{
    EditorTab * tab = ActiveEditor();
    if(tab == nullptr)
    {
        return;
    }
    std::string path = tab->path;
    if(path.empty() || ask)
    {
        std::vector<std::string> res = openFileDialog({{"as","AngelScript"}},true,false);
        if(res.empty())
        {
            return;
        }
        path = res[0];
        if(std::filesystem::path(path).extension().empty())
        {
            path += ".as";
        }
    }
    //the files of this project use CRLF
    std::string text = tab->editor->GetText();
    std::string out;
    out.reserve(text.size() + text.size()/20);
    for(char ch : text)
    {
        if(ch == '\n')
        {
            out += "\r\n";
        }else
        {
            out += ch;
        }
    }
    std::ofstream f(path,std::ios::binary);
    if(!f.good())
    {
        Message("Could not save",path,2);
        return;
    }
    f << out;
    f.close();
    tab->path = path;
    tab->title = std::filesystem::path(path).filename().string();
    tab->saved_undo = tab->editor->GetUndoIndex();
    // written here: known from now on; a script from elsewhere stays so until it is trusted
    if(!tab->foreign)
    {
        fhtrust::Store::Get().Add(text,path);
    }
    Message("Saved",tab->title,1);
}

void FHShell::SaveData(const std::string & name)
{
    std::vector<DataFormat> formats = GetDataCatalog().Formats(name);
    std::vector<std::pair<std::string,std::string>> filter;
    for(const DataFormat & f : formats)
    {
        if(f.can_write && !f.extension.empty())
        {
            filter.push_back({f.extension,f.name});
        }
    }
    if(filter.empty())
    {
        filter.push_back({"*","All files"});
    }
    std::vector<std::string> res = openFileDialog(filter,true,false);
    if(res.empty())
    {
        return;
    }
    std::string path = res[0];
    if(std::filesystem::path(path).extension().empty() && filter[0].first != "*")
    {
        path += "." + filter[0].first;
    }
    m_Window->Command("DataSave(" + ScriptQuote(name) + ", " + ScriptQuote(path) + ")");
}

// --- keyboard shortcuts -------------------------------------------------------------------------------------------------

void FHShell::MapInput()
{
    ImGuiIO & io = ImGui::GetIO();
    if(ImGui::IsKeyPressed(ImGuiKey_F5,false) && m_ShowEditor)
    {
        if(io.KeyShift)
        {
            FHScriptDebugger::Get().Do(FHScriptDebugger::Command::Stop);
        }else
        {
            RunActiveScript();
        }
    }
    //the debugger: F9 breakpoint at the cursor, F10 step over, F11 step into, shift F11 step out
    if(m_ShowEditor)
    {
        FHScriptDebugger & dbg = FHScriptDebugger::Get();
        //F1: the help page of the name at the cursor
        if(ImGui::IsKeyPressed(ImGuiKey_F1,false))
        {
            std::string word;
            if(EditorTab * t = ActiveEditor())
            {
                TextEditor::DocPos cp = t->editor->GetMainCursorPosition();
                std::string line = t->editor->GetLineText(cp.line);
                size_t i = std::min(line.size(),(size_t)(cp.index));
                auto isw = [](char ch){ return std::isalnum((unsigned char)(ch)) || ch == '_'; };
                size_t a = i, b = i;
                while(a > 0 && isw(line[a - 1])) a--;
                while(b < line.size() && isw(line[b])) b++;
                word = line.substr(a,b - a);
            }
            OpenDoc(word.empty()? std::string("topic:scripts") : word);
        }
        if(ImGui::IsKeyPressed(ImGuiKey_F9,false))
        {
            if(EditorTab * t = ActiveEditor())
            {
                ToggleBreakpoint(*t,(int)(t->editor->GetMainCursorPosition().line) + 1);
            }
        }
        if(dbg.Paused())
        {
            if(ImGui::IsKeyPressed(ImGuiKey_F10,false)) dbg.Do(FHScriptDebugger::Command::StepOver);
            if(ImGui::IsKeyPressed(ImGuiKey_F11,false)) dbg.Do(io.KeyShift? FHScriptDebugger::Command::StepOut : FHScriptDebugger::Command::StepInto);
        }
    }
    if(io.KeyCtrl && !io.KeyShift && ImGui::IsKeyPressed(ImGuiKey_S,false) && m_ShowEditor)
    {
        SaveActiveScript(false);
    }
    if(io.KeyCtrl && io.KeyShift && ImGui::IsKeyPressed(ImGuiKey_S,false) && m_ShowEditor)
    {
        SaveActiveScript(true);
    }
    if(io.KeyCtrl && io.KeyShift && ImGui::IsKeyPressed(ImGuiKey_F,false) && m_ShowEditor)
    {
        FormatActiveScript();
    }
    if(io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_L,false) && !io.WantTextInput)
    {
        m_ShowLayers = !m_ShowLayers;
    }
    //the shortcuts of the application and the map (the list and its window: fhshortcuts.h)
    bool typing = io.WantTextInput;
    if((ImGui::IsKeyPressed(ImGuiKey_F1,false) && !m_ShowEditor) || (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_Slash,false)))
    {
        m_ShowShortcuts = !m_ShowShortcuts;
    }
    if(io.KeyCtrl && !io.KeyShift && ImGui::IsKeyPressed(ImGuiKey_O,false))
    {
        AskOpenData();
    }
    if(io.KeyCtrl && io.KeyShift && ImGui::IsKeyPressed(ImGuiKey_O,false))
    {
        OpenProjectDialog(2);
    }
    if(io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_S,false) && !m_ShowEditor && !typing)
    {
        if(io.KeyShift) OpenProjectDialog(1);
        else SaveProjectNow();
    }
    if(!typing && io.KeyCtrl)
    {
        if(ImGui::IsKeyPressed(ImGuiKey_K,false)) { if(m_PaletteOpen) m_PaletteOpen = false; else OpenPalette(); }
        // the undo of style changes; the editors of rasters and vectors have their own
        if(m_MapTool != MapTool::EditRaster && m_MapTool != MapTool::EditVector && !m_ShowEditor)
        {
            if(ImGui::IsKeyPressed(ImGuiKey_Z,false) && !io.KeyShift) UndoStyle();
            if(ImGui::IsKeyPressed(ImGuiKey_Y,false) || (io.KeyShift && ImGui::IsKeyPressed(ImGuiKey_Z,false))) RedoStyle();
        }
        if(ImGui::IsKeyPressed(ImGuiKey_J,false)) m_ShowAgent = !m_ShowAgent;
        if(ImGui::IsKeyPressed(ImGuiKey_D,false)) ShowDrawer(m_Drawer == Drawer::Catalog? Drawer::None : Drawer::Catalog);
        if(ImGui::IsKeyPressed(ImGuiKey_GraveAccent,false)) ShowDrawer(m_Drawer == Drawer::Console? Drawer::None : Drawer::Console);
        if(ImGui::IsKeyPressed(ImGuiKey_E,false)) OpenExport();
        if(ImGui::IsKeyPressed(ImGuiKey_C,false)) CopyMap(io.KeyShift);
        if(ImGui::IsKeyPressed(ImGuiKey_V,false)) PasteOnMap();
    }
    if(!typing && !io.KeyCtrl && !io.KeyAlt)
    {
        if(ImGui::IsKeyPressed(ImGuiKey_Home,false)) m_Window->Command("MapZoomToData()");
        if(ImGui::IsKeyPressed(ImGuiKey_M,false)) StartMeasure(io.KeyShift);
        if(ImGui::IsKeyPressed(ImGuiKey_S,false)) StartSelect();
        if(ImGui::IsKeyPressed(ImGuiKey_P,false)) StartProfileOfTop();
        if(ImGui::IsKeyPressed(ImGuiKey_A,false))
        {
            StartMapTool(MapTool::DrawArea);
            m_DrawTarget.clear();
        }
    }
    if(ImGui::IsKeyPressed(ImGuiKey_Escape,false) && m_MapTool == MapTool::Navigate && !io.WantTextInput)
    {
        CloseTop();
    }
}

// what is open on top of the map, the last first: Escape closes one at a time
bool FHShell::CloseTop()
{
    if(m_ShowShortcuts)
    {
        m_ShowShortcuts = false;
    }else if(!m_SelFeatures.empty())
    {
        SetSelection(m_SelLayer,{});
    }else if(m_MeasureOn && !m_MeasureDrawing)
    {
        m_MeasureOn = false;
    }else if(m_ShowStart)
    {
        m_ShowStart = false;
    }else if(m_ShowSeries)
    {
        m_ShowSeries = false;
    }else if(m_Drawer != Drawer::None)
    {
        DrawerBack();
    }else
    {
        return false;
    }
    return true;
}

// the panel closed; a page: the page it was opened from
void FHShell::DrawerBack()
{
    if(m_FullPage && !m_DrawerBack.empty())
    {
        Drawer before = m_DrawerBack.back();
        m_DrawerBack.pop_back();
        m_Drawer = before == Drawer::Tool && !m_Form? Drawer::None : before;
    }else
    {
        ShowDrawer(Drawer::None);
    }
}

bool FHShell::CanGoBack() const
{
    return m_MapTool != MapTool::Navigate || m_ShowShortcuts || !m_SelFeatures.empty() || (m_MeasureOn && !m_MeasureDrawing) ||
           m_ShowStart || m_ShowSeries || m_Drawer != Drawer::None || (m_FullPage && (m_ShowLayers || m_ShowEditor || m_ShowAgent || m_ResultCard));
}

bool FHShell::Back()
{
    // a map tool: stopped (a page it hid comes back)
    if(m_MapTool != MapTool::Navigate)
    {
        StopMapTool();
        return true;
    }
    if(CloseTop()) return true;
    // the pages of a small screen: the agent, the editor, the layers, then the results at the bottom of the map
    if(m_FullPage && m_ShowAgent)
    {
        m_ShowAgent = false;
        return true;
    }
    if(m_FullPage && m_ShowEditor)
    {
        m_ShowEditor = false;
        return true;
    }
    if(m_FullPage && m_ShowLayers)
    {
        m_ShowLayers = false;
        return true;
    }
    if(m_FullPage && m_ResultCard)
    {
        m_ResultCard = false;
        return true;
    }
    return false;
}

// a swipe of a finger from the left edge of a page to the right, mostly sideways (the back gesture of a phone where the
// system has none, a page in a browser): true once, as it is let go far enough
bool FHShell::PageSwipedBack()
{
    ImGuiIO & io = ImGui::GetIO();
    float s = FHUI::Scale();
    const bool finger = FHUI::Touch() || io.MouseSource == ImGuiMouseSource_TouchScreen;
    static bool from_edge = false;
    if(!finger) { from_edge = false; return false; }
    if(ImGui::IsMouseClicked(ImGuiMouseButton_Left))
    {
        from_edge = io.MouseClickedPos[0].x < 24.0f * s;
    }
    if(from_edge && ImGui::IsMouseReleased(ImGuiMouseButton_Left))
    {
        from_edge = false;
        ImVec2 d(io.MousePos.x - io.MouseClickedPos[0].x,io.MousePos.y - io.MouseClickedPos[0].y);
        return d.x > std::max(90.0f * s,io.DisplaySize.x * 0.25f) && d.x > 2.0f * std::fabs(d.y);
    }
    return false;
}

// --- the drawer ---------------------------------------------------------------------------------------------------------

bool FHShell::BeginDrawer(const char * title, const char * icon)
{
    const FHUI::Palette & c = FHUI::Colors();
    float s = FHUI::Scale();
    float h = m_MapMax.y - m_MapMin.y;
    ImGuiIO & io = ImGui::GetIO();
    // a page over the whole screen on a phone or a small window, else at the side of the map
    const bool page = m_FullPage;
    if(page)
    {
        h = PageHeight();
        ImGui::SetNextWindowPos(ImVec2(0,0));
        ImGui::SetNextWindowSize(ImVec2(io.DisplaySize.x,h));
    }else
    {
        m_DrawerWidth = std::min(m_DrawerWidth,std::max(280.0f * s,(m_MapMax.x - m_MapMin.x) * 0.6f));
        ImGui::SetNextWindowPos(ImVec2(m_MapMax.x - m_DrawerWidth,m_MapMin.y));
        ImGui::SetNextWindowSize(ImVec2(m_DrawerWidth,h));
    }
    // a page that steps aside while one of its map tools waits for the map (the bar of the tool says what to do there):
    // an empty window out of sight, the panel keeps its state
    if(PageHidden())
    {
        ImGui::SetNextWindowPos(ImVec2(-10000.0f,-10000.0f));
        ImGui::SetNextWindowSize(ImVec2(1,1));
        ImGui::Begin("##drawer",nullptr,ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoFocusOnAppearing);
        return false;
    }
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,page? ImVec2(16.0f * s,12.0f * s) : ImVec2(18.0f * s,14.0f * s));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding,0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize,0.0f);
    ImGui::PushStyleColor(ImGuiCol_WindowBg,c.surface);
    // opened from a search field of the ribbon: it appears without taking the focus, so the typing goes on there
    ImGuiWindowFlags keep = m_DrawerKeepFocus? ImGuiWindowFlags_NoFocusOnAppearing : 0;
    ImGui::Begin("##drawer",nullptr,ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | keep);
    m_DrawerKeptFocus = m_DrawerKeepFocus && ImGui::IsWindowAppearing();
    if(!ImGui::IsWindowAppearing()) m_DrawerKeepFocus = false;
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(3);
    ImDrawList * dl = ImGui::GetWindowDrawList();
    ImVec2 wp = ImGui::GetWindowPos();
    if(page)
    {
        // (a page is above the map and the ribbon: it is brought to the front when it appears)
        if(ImGui::IsWindowAppearing()) ImGui::SetWindowFocus();
    }else
    {
    //a shadow and a border on the left side
    for(int i = 1; i <= 6; i++)
    {
        float a = 0.05f * (1.0f - i/7.0f);
        ImGui::GetBackgroundDrawList()->AddRectFilled(ImVec2(wp.x - i * s,wp.y),ImVec2(wp.x - (i - 1) * s,wp.y + h),ImGui::ColorConvertFloat4ToU32(ImVec4(0,0,0,a)));
    }
    dl->AddLine(wp,ImVec2(wp.x,wp.y + h),ImGui::ColorConvertFloat4ToU32(c.border));

    //resize from the left edge
    ImVec2 cur = ImGui::GetCursorPos();
    ImGui::SetCursorPos(ImVec2(0,0));
    ImGui::InvisibleButton("##drawersize",ImVec2(5.0f * s,h));
    if(ImGui::IsItemHovered() || ImGui::IsItemActive())
    {
        ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
    }
    if(ImGui::IsItemActive())
    {
        m_DrawerWidth = std::max(300.0f * s,m_DrawerWidth - ImGui::GetIO().MouseDelta.x);
    }
    ImGui::SetCursorPos(cur);
    }

    //header (a page: the arrow back to the page before it, or to the map, instead of the icon)
    float bs = ImGui::GetFrameHeight();
    bool back = false;
    if(page)
    {
        back = FHUI::IconButton(ICON_LC_ARROW_LEFT,m_DrawerBack.empty()? "Back to the map" : "Back",false,bs);
        back = PageSwipedBack() || back;
    }else
    {
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(c.accent,"%s",icon);
    }
    ImGui::SameLine(0,10.0f * s);
    ImGui::PushFont(FHUI::Font(FHUI::FontTitle));
    ImGui::AlignTextToFramePadding();
    {
        // the title cut to the room left of the help and close buttons, the whole title on hover
        std::string t = fhi18n::Text(title);
        float room = ImGui::GetWindowWidth() - bs * (page? 1.0f : 2.0f) - 24.0f * s - ImGui::GetCursorPosX();
        bool cut = ImGui::CalcTextSize(t.c_str()).x > room;
        if(cut)
        {
            while(!t.empty() && ImGui::CalcTextSize((t + "...").c_str()).x > room) t.pop_back();
            while(!t.empty() && ((unsigned char)(t.back()) & 0xC0) == 0x80) t.pop_back();
            if(!t.empty() && ((unsigned char)(t.back()) & 0x80)) t.pop_back();
            t += "...";
        }
        ImGui::TextUnformatted(t.c_str());
        ImGui::PopFont();
        if(cut) FHUI::Tooltip(title);
    }
    //help of this panel
    {
        std::string help = "topic:getting-started";
        if(m_Drawer == Drawer::Tool && !m_DrawerHelp.empty()) help = m_DrawerHelp;
        else if(m_Drawer == Drawer::Adaptation) help = "topic:adaptation";
        else if(m_Drawer == Drawer::Simulation) help = "topic:live-simulation";
        else if(m_Drawer == Drawer::Reference || m_Drawer == Drawer::Console) help = "topic:scripts";
        ImGui::SameLine(ImGui::GetWindowWidth() - bs * (page? 1.0f : 2.0f) - (page? 12.0f : 16.0f) * s);
        if(FHUI::IconButton(ICON_LC_CIRCLE_HELP,"Help",false,bs))
        {
            OpenDoc(help);
        }
    }
    bool open = true;
    if(!page)
    {
        ImGui::SameLine(ImGui::GetWindowWidth() - bs - 12.0f * s);
        if(FHUI::IconButton(ICON_LC_X,"Close (Esc)",false,bs))
        {
            open = false;
        }
    }
    ImGui::Spacing();
    if(!open)
    {
        m_Drawer = Drawer::None;
    }
    // back: the page before it (the panel of this frame is still drawn, the other one the next frame)
    if(back)
    {
        DrawerBack();
        open = false;
    }
    return open;
}

void FHShell::EndDrawer()
{
    ImGui::End();
}

void FHShell::DrawDrawer()
{
    switch(m_Drawer)
    {
        case Drawer::Tool: DrawToolForm(); break;
        case Drawer::ToolList: DrawToolList(); break;
        case Drawer::Catalog: DrawCatalog(); break;
        case Drawer::Reference: DrawReference(); break;
        case Drawer::Runs: DrawRuns(); break;
        case Drawer::Simulation: DrawSimulation(); break;
        case Drawer::Console: DrawConsole(); break;
        case Drawer::Account: DrawAccount(); break;
        case Drawer::Settings: DrawSettings(); break;
        case Drawer::Search: DrawSearch(); break;
        case Drawer::Sources: DrawSources(); break;
        case Drawer::Climate: DrawClimate(); break;
        case Drawer::Files: DrawFiles(); break;
        case Drawer::Module: DrawModulePanel(); break;
        case Drawer::Adaptation: DrawAdaptation(); break;
        case Drawer::Structures: DrawStructures(); break;
        case Drawer::Scenarios: DrawScenarios(); break;
        case Drawer::Hazards: DrawHazardsPage(); break;
        case Drawer::Menu: DrawMenuPage(); break;
        default: break;
    }
}


// --- list of tools ------------------------------------------------------------------------------------------------------

void FHShell::DrawToolList()
{
    const FHUI::Palette & c = FHUI::Colors();
    std::string title = m_ToolCategory.empty()? "Tools" : m_ToolCategory;
    if(!BeginDrawer(title.c_str(),ICON_LC_WRENCH))
    {
        EndDrawer();
        return;
    }
    FHUI::SearchField("##toolfind",m_ToolSearch,m_ToolCategory.empty()? "Find a tool" : ("Find in " + m_ToolCategory).c_str());
    bool enter_open = ImGui::IsItemDeactivated() && (ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter)) && !m_ToolSearch.empty();
    ImGui::Spacing();
    ImGui::BeginChild("##tools");
    std::vector<const ToolInfo *> tools = GetToolRegistry().Search(m_ToolSearch);
    // pinned and recent tools first, when nothing is searched and no category is chosen
    if(m_ToolSearch.empty() && m_ToolCategory.empty())
    {
        for(const char * key : {"PinnedTools","RecentTools"})
        {
            std::vector<std::string> ids = FHSettingList(key);
            std::vector<const ToolInfo *> list;
            for(const std::string & id : ids) if(const ToolInfo * t = GetToolRegistry().Find(id)) list.push_back(t);
            if(std::string(key) == "RecentTools")
            {
                // the recent ones that are not pinned, at most five
                list.erase(std::remove_if(list.begin(),list.end(),[](const ToolInfo * t){ return FHInSettingList("PinnedTools",t->id); }),list.end());
                if(list.size() > 5) list.resize(5);
            }
            if(list.empty()) continue;
            FHUI::SectionHeader(std::string(key) == "PinnedTools"? "Pinned" : "Recent");
            for(const ToolInfo * t : list)
            {
                ImGui::PushID((std::string(key) + t->id).c_str());
                if(FHUI::ListRow(std::string(key) == "PinnedTools"? ICON_LC_PIN : ICON_LC_HISTORY,(t->name.empty()? FHPrettyName(t->id) : t->name).c_str())) OpenTool(t->id);
                ImGui::PopID();
            }
        }
    }
    // all tools: the categories as sections, closed (what is searched shows at once)
    const bool sections = m_ToolSearch.empty() && m_ToolCategory.empty();
    if(sections)
    {
        FHUI::SectionHeader("By category");
        std::stable_sort(tools.begin(),tools.end(),[](const ToolInfo * a, const ToolInfo * b){ return a->category.substr(0,a->category.find('/')) < b->category.substr(0,b->category.find('/')); });
    }
    std::string group = "\x01";
    bool group_open = false;
    int shown = 0;
    for(const ToolInfo * t : tools)
    {
        std::string top = t->category.substr(0,t->category.find('/'));
        if(top.empty()) top = "Other";
        if(!m_ToolCategory.empty() && top != m_ToolCategory)
        {
            continue;
        }
        std::string sub = m_ToolCategory.empty()? top : (t->category.find('/') == std::string::npos? std::string() : t->category.substr(t->category.find('/') + 1));
        if(sub != group)
        {
            group = sub;
            if(sections)
            {
                if(group_open) FHUI::EndSection();
                const auto in = std::count_if(tools.begin(),tools.end(),[&top](const ToolInfo * x){ std::string k = x->category.substr(0,x->category.find('/')); return (k.empty()? std::string("Other") : k) == top; });
                group_open = FHUI::BeginSection(("##toolcat" + top).c_str(),nullptr,top == "AutoHazard"? "Automatic hazard" : top.c_str(),std::to_string(in).c_str(),false);
            }else if(!group.empty())
            {
                FHUI::SectionHeader(group.c_str());
            }
        }
        shown++;
        if(sections && !group_open) continue;
        // Enter in the search field: the first tool of the list
        if(enter_open && shown == 1)
        {
            enter_open = false;
            OpenTool(t->id);
        }
        std::string name = t->name.empty()? FHPrettyName(t->id) : t->name;
        ImGui::PushID(t->id.c_str());
        ImVec2 row = ImGui::GetCursorScreenPos();
        float rw = ImGui::GetContentRegionAvail().x;
        bool pinned = FHInSettingList("PinnedTools",t->id);
        ImGui::SetNextItemAllowOverlap();
        if(FHUI::ListRow(pinned? ICON_LC_PIN : ICON_LC_CHEVRON_RIGHT,name.c_str()))
        {
            OpenTool(t->id);
        }
        if(ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal) && !t->description.empty())
        {
            ImGui::SetNextWindowSize(ImVec2(300.0f * FHUI::Scale(),0));
            ImGui::BeginTooltip();
            ImGui::TextWrapped("%s",FHFirstSentence(t->description,200).c_str());
            ImGui::EndTooltip();
        }
        // a pin at the right of the row under the mouse: pinned tools come first
        float rh = ImGui::GetItemRectSize().y;
        if(pinned || ImGui::IsMouseHoveringRect(row,ImVec2(row.x + rw,row.y + rh)))
        {
            ImVec2 after = ImGui::GetCursorScreenPos();
            float pb = ImGui::GetFrameHeight();
            ImGui::SetCursorScreenPos(ImVec2(row.x + rw - pb,row.y + (rh - pb) * 0.5f));
            if(FHUI::IconButton(pinned? ICON_LC_PIN_OFF : ICON_LC_PIN,pinned? "Unpin" : "Pin: first in this list and in the palette (Ctrl+K)",false)) FHToggleInSettingList("PinnedTools",t->id);
            ImGui::SetCursorScreenPos(after);
        }
        ImGui::PopID();
    }
    if(sections)
    {
        if(group_open) FHUI::EndSection();
        FHUI::SectionListEnd();
    }
    if(shown == 0)
    {
        ImGui::TextColored(c.text_secondary,"No tools found");
    }
    // an item after the cursor was put back below the pin of the last row: ImGui needs one to end the list there
    ImGui::Dummy(ImVec2(0.0f,0.0f));
    ImGui::EndChild();
    EndDrawer();
}

// --- data catalog -------------------------------------------------------------------------------------------------------

void FHShell::DrawCatalog()
{
    const FHUI::Palette & c = FHUI::Colors();
    float s = FHUI::Scale();
    if(!BeginDrawer("Loaded data",ICON_LC_DATABASE))
    {
        EndDrawer();
        return;
    }
    float bw = ImGui::GetFrameHeight();
    FHUI::SearchField("##datafind",m_CatalogSearch,"Find data",ImGui::GetContentRegionAvail().x - bw - 6.0f * s);
    ImGui::SameLine(0,6.0f * s);
    if(FHUI::IconButton(ICON_LC_FOLDER_OPEN,"Open files",false,bw))
    {
        AskOpenData();
    }
    ImGui::Spacing();
    std::vector<std::shared_ptr<DataItem>> items = GetDataCatalog().Search(m_CatalogSearch);
    std::shared_ptr<DataItem> selected = m_SelectedData.empty()? nullptr : GetDataCatalog().Find(m_SelectedData);
    float detail_h = selected? 230.0f * s : 0.0f;
    ImGui::BeginChild("##datalist",ImVec2(0,-detail_h));
    if(items.empty())
    {
        ImGui::Spacing();
        if(m_CatalogSearch.empty())
        {
            // what to do next
            ImGui::PushTextWrapPos(0);
            ImGui::TextColored(c.text_secondary,"%s",fhi18n::Tr("No data yet. Open files, drop them on the window, or start with one of these:"));
            ImGui::PopTextWrapPos();
            ImGui::Spacing();
            DrawDataStarts();
        }else
        {
            ImGui::TextColored(c.text_secondary,"Nothing found");
        }
    }
    std::map<std::string,std::vector<std::shared_ptr<DataItem>>> groups;
    for(const auto & it : items)
    {
        groups[it->Category().empty()? std::string("Data") : it->Category()].push_back(it);
    }
    for(auto & g : groups)
    {
        ImGui::PushID(g.first.c_str());
        std::string head = g.first + "  (" + std::to_string(g.second.size()) + ")";
        if(ImGui::CollapsingHeader(head.c_str(),ImGuiTreeNodeFlags_DefaultOpen))
        {
            for(const auto & it : g.second)
            {
                ImGui::PushID(it->Name().c_str());
                if(FHUI::ListRow(FHKindIcon(it->Kind()),it->Name().c_str(),it->TypeName().c_str(),it->Name() == m_SelectedData))
                {
                    m_SelectedData = it->Name();
                }
                if(ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
                {
                    m_Window->Command("MapShow(" + ScriptQuote(it->Name()) + ")");
                }
                FHUI::CapNextWindow();
                if(ImGui::BeginPopupContextItem("##ctx"))
                {
                    if(ImGui::MenuItem(ICON_LC_MAP_PIN "  Show on map")) m_Window->Command("MapShow(" + ScriptQuote(it->Name()) + ")");
                    if(ImGui::MenuItem(ICON_LC_SAVE "  Save as...")) SaveData(it->Name());
                    if(ImGui::MenuItem(ICON_LC_CODE "  Copy name")) ImGui::SetClipboardText(it->Name().c_str());
                    ImGui::Separator();
                    if(ImGui::MenuItem(ICON_LC_TRASH_2 "  Remove")) m_Window->Command("DataRemove(" + ScriptQuote(it->Name()) + ")");
                    ImGui::EndPopup();
                }
                ImGui::PopID();
            }
        }
        ImGui::PopID();
    }
    ImGui::EndChild();

    if(selected)
    {
        if(m_SelectedInfoFor != selected->Name())
        {
            m_SelectedInfoFor = selected->Name();
            m_SelectedInfo.clear();
            const DataTypeInfo * ti = DataTypeRegistry::Get().Find(selected->Type());
            if(ti != nullptr && ti->describe)
            {
                try
                {
                    m_SelectedInfo = ti->describe(*selected);
                }catch(const std::exception & e)
                {
                    m_SelectedInfo = std::string("(the details could not be read: ") + e.what() + ")";
                }
            }
        }
        FHUI::BeginCard("##datadetail",ImVec2(0,-1));
        ImGui::TextColored(c.accent,"%s",FHKindIcon(selected->Kind()));
        ImGui::SameLine();
        ImGui::PushFont(FHUI::Font(FHUI::FontBold));
        ImGui::TextUnformatted(selected->Name().c_str());
        ImGui::PopFont();
        ImGui::SameLine();
        FHUI::Badge(selected->TypeName().c_str(),c.accent);
        ImGui::BeginChild("##info",ImVec2(0,-ImGui::GetFrameHeightWithSpacing() - 4.0f * s));
        ImGui::PushFont(FHUI::Font(FHUI::FontSmall));
        ImGui::PushTextWrapPos(0);
        if(!selected->Source().empty())
        {
            ImGui::TextColored(c.text_secondary,"From %s",selected->Source().c_str());
        }
        if(!m_SelectedInfo.empty())
        {
            ImGui::TextColored(c.text_secondary,"%s",m_SelectedInfo.c_str());
        }
        ImGui::PopTextWrapPos();
        ImGui::PopFont();
        ImGui::EndChild();
        float w3 = (ImGui::GetContentRegionAvail().x - 2.0f * 6.0f * s)/3.0f;
        bool on_map = selected->Kind() == DataKind::Raster || selected->Kind() == DataKind::Vector;
        if(on_map)
        {
            if(FHUI::PrimaryButton(ICON_LC_MAP_PIN "  Show",ImVec2(w3,0)))
            {
                m_Window->Command("MapShow(" + ScriptQuote(selected->Name()) + ")");
            }
            ImGui::SameLine(0,6.0f * s);
        }
        if(FHUI::SecondaryButton(ICON_LC_SAVE "  Save",ImVec2(w3,0)))
        {
            SaveData(selected->Name());
        }
        ImGui::SameLine(0,6.0f * s);
        if(FHUI::SecondaryButton(ICON_LC_TRASH_2 "  Remove",ImVec2(w3,0)))
        {
            m_Window->Command("DataRemove(" + ScriptQuote(selected->Name()) + ")");
            m_SelectedData.clear();
        }
        FHUI::EndCard();
    }
    EndDrawer();
}


#endif
