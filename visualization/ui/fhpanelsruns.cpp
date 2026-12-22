// The panels of the interface: the runs (history), the simulation, the time series and the console (see
// fhpanelsshared.h).
#include "../../common/defines.h"

#if FF_HAS_VISUAL

#include "fhpanelsshared.h"
#include "fhseriesview.h"
#include "../../common/registry/scenariolink.h"
#if defined(__EMSCRIPTEN__)
#include <emscripten/emscripten.h>
#endif

// --- runs ---------------------------------------------------------------------------------------------------------------

// the command of a run of a command line program (as its log shows it, the key as <KEY>), to paste in a terminal: it
// goes to the run folder first, where the program writes its files (PowerShell on Windows, a POSIX shell elsewhere)
static std::string FHRunCommandForTerminal(const std::string & run_dir, const std::string & command)
{
    std::string dir;
#ifdef _WIN32
    for(char ch : run_dir) dir += ch == '\''? std::string("''") : std::string(1,ch);
    return "Set-Location -LiteralPath '" + dir + "'\n& " + command;
#else
    for(char ch : run_dir) dir += ch == '\''? std::string("'\\''") : std::string(1,ch);
    return "cd '" + dir + "' && " + command;
#endif
}

// copies the command of a run to the clipboard, and says so
static void FHCopyRunCommand(FHShell & shell, const std::string & run_dir, const std::string & command)
{
    ImGui::SetClipboardText(FHRunCommandForTerminal(run_dir,command).c_str());
    shell.Message("Command copied",command.find("<KEY>") != std::string::npos? "Put your API key in place of <KEY> before you run it" : command,1);
}

// the run folder and the command of a running or finished run, from the first lines of its log (CLIRunProgram writes
// them there); false for a run that is not of a command line program
static bool FHRunCommandOfLog(const ToolContext & ctx, std::string & run_dir, std::string & command)
{
    run_dir.clear();
    command.clear();
    for(const std::string & l : ctx.LogLines(0,20))
    {
        if(run_dir.empty() && l.rfind("Run folder: ",0) == 0) run_dir = l.substr(12);
        else if(command.empty() && l.rfind("> ",0) == 0) command = l.substr(2);
    }
    return !run_dir.empty() && !command.empty();
}

void FHShell::DrawRuns()
{
    const FHUI::Palette & c = FHUI::Colors();
    float s = FHUI::Scale();
    if(!BeginDrawer("Runs",ICON_LC_LIST_CHECKS))
    {
        EndDrawer();
        return;
    }
    std::vector<std::shared_ptr<ToolRun>> runs = GetToolRunManager().Runs();
    std::sort(runs.begin(),runs.end(),[](const std::shared_ptr<ToolRun> & a, const std::shared_ptr<ToolRun> & b){ return a->id > b->id; });
    // what can be done with all of them: only what applies now
    const bool any_running = std::any_of(runs.begin(),runs.end(),[](const std::shared_ptr<ToolRun> & r){ return r->State() == ToolRunState::Running; });
    const bool any_finished = std::any_of(runs.begin(),runs.end(),[](const std::shared_ptr<ToolRun> & r){ return r->State() != ToolRunState::Running; });
    if(any_running && FHUI::SecondaryButton(ICON_LC_SQUARE "  Cancel all")) GetToolRunManager().CancelAll();
    if(any_running && any_finished) ImGui::SameLine();
    if(any_finished && FHUI::SecondaryButton(ICON_LC_BRUSH_CLEANING "  Clear finished")) GetToolRunManager().ClearFinished();
    if(FHUI::BeginSection("##opensharedrun",ICON_LC_LINK,"Open a shared simulation",nullptr,false,"A simulation shared on the hazard web tools of fastflood.org, by its link or id"))
    {
    static char share_input[512] = "";
    ImGui::SetNextItemWidth(-76.0f * s);
    ImGui::InputTextWithHint("##openshare", "Its link, or its id", share_input, sizeof(share_input));
    ImGui::SameLine();
    ImGui::BeginDisabled(share_input[0] == '\0');
    if(FHUI::PrimaryButton("Open", ImVec2(-1, 0)))
    {
        // shown first: what it is and where, then run it here or open its form; fhscenariolink.cpp
        OpenScenarioLink(share_input,"");
        share_input[0] = '\0';
    }
    ImGui::EndDisabled();
    FHUI::EndSection();
    }
    FHUI::SectionListEnd();
    ImGui::Spacing();
    std::shared_ptr<ToolRun> sel;
    float log_h = 0.0f;
    for(const auto & r : runs)
    {
        if(r->id == m_SelectedRun)
        {
            sel = r;
            log_h = (m_MapMax.y - m_MapMin.y) * 0.45f;
        }
    }
    ImGui::BeginChild("##runlist",ImVec2(0,-log_h));
    if(runs.empty())
    {
        // what to do next
        ImGui::PushTextWrapPos(0);
        ImGui::TextColored(c.text_secondary,"Nothing ran yet. Models and tools you start show here, with their progress, log and results.");
        ImGui::PopTextWrapPos();
        ImGui::Spacing();
        const FHAppConfig & cfg = FHGetAppConfig();
        if(cfg.hazards && FHUI::ActionRow(ICON_LC_ZAP,"Map a hazard","Flood, landslide, wind, heat and more, for any area",nullptr,true)) { if(m_FullPage) ShowDrawer(Drawer::Hazards); else SelectTab("Models"); }
        if(FHUI::ActionRow(ICON_LC_WRENCH,"Use a tool","Terrain, hydrology, statistics and more",nullptr,true)) { m_ToolCategory.clear(); m_ToolSearch.clear(); ShowDrawer(Drawer::ToolList); }
    }
    for(const auto & r : runs)
    {
        ImGui::PushID((int)(r->id));
        ToolRunState st = r->State();
        const char * icon = st == ToolRunState::Running? ICON_LC_LOADER : (st == ToolRunState::Done? ICON_LC_CIRCLE_CHECK : (st == ToolRunState::Failed? ICON_LC_CIRCLE_ALERT : ICON_LC_CIRCLE_SLASH));
        std::string t = FHTimeText(r->Elapsed());
        if(FHUI::ListRow(icon,(r->tool_name.empty()? r->tool_id : r->tool_name).c_str(),t.c_str(),r->id == m_SelectedRun))
        {
            m_SelectedRun = r->id == m_SelectedRun? 0 : r->id;
        }
        // a right click: compare the results with those of another run
        if(st == ToolRunState::Done && ImGui::BeginPopupContextItem("##runcmp"))
        {
            auto rasters = [](const std::shared_ptr<ToolRun> & x)
            {
                std::vector<std::string> v;
                if(x && x->ctx) for(const auto & o : x->ctx->Outputs()) if(o && o->Kind() == DataKind::Raster) v.push_back(o->Name());
                return v;
            };
            // the name without a number at its end: the same output of two runs
            auto base = [](std::string n)
            {
                while(!n.empty() && (std::isdigit((unsigned char)(n.back())) || n.back() == ' ' || n.back() == '(' || n.back() == ')' || n.back() == '_')) n.pop_back();
                return n;
            };
            std::vector<std::string> mine = rasters(r);
            ImGui::TextColored(c.text_secondary,"%s  Compare the results with",ICON_LC_COLUMNS_2);
            ImGui::Separator();
            int nother = 0;
            for(const auto & o : runs)
            {
                if(o == r || o->State() != ToolRunState::Done) continue;
                std::vector<std::string> theirs = rasters(o);
                if(mine.empty() || theirs.empty()) continue;
                std::string a = theirs[0], b = mine[0];
                for(const std::string & m : mine)
                {
                    bool found = false;
                    for(const std::string & q : theirs) if(base(q) == base(m)) { a = q; b = m; found = true; break; }
                    if(found) break;
                }
                nother++;
                std::string label = (o->tool_name.empty()? o->tool_id : o->tool_name) + "  (" + FHTimeText(o->Elapsed()) + ")##" + std::to_string(o->id);
                if(ImGui::MenuItem(label.c_str()))
                {
                    for(const std::string & n : {a,b})
                    {
                        if(!m_Window->GetLayerByName(n))
                        {
                            if(std::shared_ptr<DataItem> d = GetDataCatalog().Find(n)) m_Window->ShowData(d,false);
                        }
                    }
                    StartCompare(a,b,FHCMP_DIFF,b);
                }
            }
            if(nother == 0) ImGui::TextColored(c.text_disabled,"No other finished runs with raster results");
            ImGui::EndPopup();
        }
        if(st == ToolRunState::Running)
        {
            float pr = (float)(r->ctx->progress.load());
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,ImVec2(0,0));
            ImGui::ProgressBar(pr > 0.0f? pr : -1.0f * (float)(ImGui::GetTime()),ImVec2(-1,3.0f * s),"");
            ImGui::PopStyleVar();
        }
        ImGui::PopID();
    }
    std::vector<SharedSimEntry> hist = GetSimulationHistory().Entries();
    if(!hist.empty())
    {
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();
        ImGui::PushFont(FHUI::Font(FHUI::FontBold));
        ImGui::TextUnformatted("History");
        ImGui::PopFont();
        ImGui::Spacing();
        static std::string modal_entry_id;
        static std::string modal_entry_app;
        static char modal_title[81] = "";
        static char modal_desc[301] = "";
        static std::string modal_url;
        static std::string modal_err;
        static bool modal_busy = false;
        static bool modal_open_req = false;
        for(size_t hi = 0; hi < hist.size(); hi++)
        {
            const SharedSimEntry & e = hist[hi];
            ImGui::PushID((int)(100000 + hi));
            std::error_code ec;
            bool has_dir = !e.run_dir.empty() && std::filesystem::is_directory(e.run_dir,ec);
            FHUI::BeginCard("##hist");
            ImGui::PushFont(FHUI::Font(FHUI::FontBold));
            ImGui::TextUnformatted(e.name.c_str());
            ImGui::PopFont();
            std::string sub = e.created_at;
            if(!e.share_url.empty())
            {
                sub += "  " ICON_LC_GLOBE " shared";
            }
            if(has_dir)
            {
                sub += "  " ICON_LC_FOLDER " on this computer";
            }
            ImGui::TextColored(c.text_secondary,"%s",sub.c_str());
            std::string scen = SimulationHistoryManager::DescribeScenario(e);
            if(!scen.empty())
            {
                ImGui::PushTextWrapPos(0);
                ImGui::TextColored(c.text_secondary,"%s",scen.c_str());
                ImGui::PopTextWrapPos();
            }
            ImGui::Spacing();
            //view the results here (the files of the run folder), or run it again
            if(has_dir)
            {
                if(ImGui::SmallButton(ICON_LC_MAP " View here"))
                {
                    int n = 0;
                    for(const std::string & f : CLIDataFilesIn(e.run_dir))
                    {
                        if(m_Window->OpenFile(f) > 0) n++;
                    }
                    if(n == 0)
                    {
                        Message("No results","The run folder has no maps: " + e.run_dir,2);
                    }
                }
                if(ImGui::IsItemHovered()) FHUI::ShowTooltip("Loads the maps of the run folder on the map");
                ImGui::SameLine();
            }
            if(ImGui::SmallButton(ICON_LC_PLAY " Run again"))
            {
                if(e.tool_id == "SimulateFullFlood")
                {
                    m_Window->Command("SimulationStart(" + ScriptQuote(e.tool_id) + ", " + ScriptQuote(e.args_text) + ")");
                }else
                {
                    m_Window->Command("RunToolAsync(" + ScriptQuote(e.tool_id) + ", " + ScriptQuote(e.args_text) + ")");
                }
            }
            if(e.region.size() == 4)
            {
                ImGui::SameLine();
                if(ImGui::SmallButton(ICON_LC_SCAN " Zoom"))
                {
                    BoundingBox bb(e.region[0],e.region[2],e.region[3],e.region[1]);
                    UIScriptHost & h = GetUIScriptHost();
                    if(h.zoom_to) h.zoom_to(bb);
                }
            }
            //the website: open it there (shares it first when it has no link yet), share with a title, copy the link
            if(ImGui::SmallButton(ICON_LC_EXTERNAL_LINK " Open in site"))
            {
                if(!e.share_url.empty())
                {
                    FHOpenExternal(e.share_url);
                }else if(!modal_busy)
                {
                    modal_busy = true;
                    std::string eid = e.id;
                    FHRunInBackground([this, eid]()
                    {
                        std::string url, err;
                        bool ok = GetSimulationHistory().ShareToWeb(eid, "", "", url, err);
                        UIPost([this, ok, url, err]()
                        {
                            modal_busy = false;
                            if(ok)
                            {
                                FHOpenExternal(url);
                                Message("Opened on the website",url,1);
                            }else
                            {
                                Message("Could not open on the website",err,2);
                            }
                        });
                    },"opening a run of the history");
                }
            }
            if(ImGui::IsItemHovered()) FHUI::ShowTooltip(e.share_url.empty()? std::string("Makes a link of this run on the website and opens it in the browser") : e.share_url);
            ImGui::SameLine();
            if(ImGui::SmallButton(ICON_LC_SHARE_2 " Share"))
            {
                modal_entry_id = e.id;
                modal_entry_app = SimulationHistoryManager::HazardAppName(e.hazard_type);
                std::string t = e.share_title.empty() ? SimulationHistoryManager::DefaultShareTitle(e) : e.share_title;
                std::string d = e.share_description.empty() ? SimulationHistoryManager::DefaultShareDescription(e) : e.share_description;
                std::snprintf(modal_title, sizeof(modal_title), "%s", t.c_str());
                std::snprintf(modal_desc, sizeof(modal_desc), "%s", d.c_str());
                modal_url = e.share_url;
                modal_err.clear();
                modal_busy = false;
                modal_open_req = true;
            }
            if(!e.share_url.empty())
            {
                ImGui::SameLine();
                if(ImGui::SmallButton(ICON_LC_LINK " Copy link"))
                {
                    ImGui::SetClipboardText(e.share_url.c_str());
                    Message("Share link copied", e.share_url, 1);
                }
            }
#if defined(__EMSCRIPTEN__)
            //the program on this computer or phone (fasthazard://open?modelid=..., registered by it, fhlinkhandler.h and
            //the Android app): the run is shared first when it has no link yet (the share service carries it)
            ImGui::SameLine();
            if(ImGui::SmallButton(ICON_LC_MONITOR_UP " Desktop app"))
            {
                auto open_app = [this](const std::string & url)
                {
                    fhlink::Parsed p = fhlink::Parse(url);
                    if(p.kind != fhlink::Parsed::Kind::ShareId || !fhlink::ValidId(p.id))
                    {
                        Message("Could not open in the app","The run has no share link",2);
                        return;
                    }
                    // (the page goes to the link: the browser gives it to the program registered for it, or ignores it)
                    std::string app = fhlink::AppUrl(p.id);
                    MAIN_THREAD_EM_ASM({ window.location.href = UTF8ToString($0); }, app.c_str());
                    Message("Opening in the FastHazard app","Nothing happens? Install FastHazard, and let it open the links of the website (Open shared, in the program)",1);
                };
                if(!e.share_url.empty())
                {
                    open_app(e.share_url);
                }else if(!modal_busy)
                {
                    modal_busy = true;
                    std::string eid = e.id;
                    FHRunInBackground([this, eid, open_app]()
                    {
                        std::string url, err;
                        bool ok = GetSimulationHistory().ShareToWeb(eid, "", "", url, err);
                        UIPost([this, ok, url, err, open_app]()
                        {
                            modal_busy = false;
                            if(ok) open_app(url);
                            else Message("Could not open in the app",err,2);
                        });
                    },"opening a run in the app");
                }
            }
            if(ImGui::IsItemHovered()) FHUI::ShowTooltip("Opens this run in the FastHazard app on this device (shares it first when it has no link yet)");
#endif
            if(has_dir)
            {
                ImGui::SameLine();
                if(ImGui::SmallButton(ICON_LC_FOLDER_OPEN " Folder"))
                {
                    if(!FHRevealFile(e.run_dir))
                    {
                        Message("Could not open the folder",e.run_dir,2);
                    }
                }
                if(ImGui::IsItemHovered()) FHUI::ShowTooltip(e.run_dir);
                // the command of the run (command.txt in its folder, written by CLIRunProgram)
                std::string cp = (std::filesystem::path(e.run_dir) / "command.txt").string();
                if(std::filesystem::exists(cp,ec))
                {
                    ImGui::SameLine();
                    if(ImGui::SmallButton(ICON_LC_TERMINAL " Command"))
                    {
                        std::ifstream cf(cp);
                        std::string command;
                        if(std::getline(cf,command) && !command.empty())
                        {
                            FHCopyRunCommand(*this,e.run_dir,command);
                        }
                    }
                    if(ImGui::IsItemHovered()) FHUI::ShowTooltip("Copies the command of this run, to run it again in a terminal");
                }
            }
            //the settings of the run (settings.json in its folder): view them, or load them in the form
            static std::string settings_open;
            std::string sp = has_dir? (std::filesystem::path(e.run_dir) / "settings.json").string() : std::string();
            bool has_settings = !sp.empty() && std::filesystem::exists(sp,ec);
            if(has_settings)
            {
                ImGui::SameLine();
                if(ImGui::SmallButton(ICON_LC_SETTINGS " Settings"))
                {
                    settings_open = settings_open == e.id? std::string() : e.id;
                }
                if(ImGui::IsItemHovered()) FHUI::ShowTooltip("The settings of this run");
            }
            ImGui::SameLine();
            if(ImGui::SmallButton(ICON_LC_TRASH_2))
            {
                GetSimulationHistory().Remove(e.id);
            }
            if(ImGui::IsItemHovered()) FHUI::ShowTooltip("Remove from the history (the files stay)");
            if(has_settings && settings_open == e.id)
            {
                nlohmann::json js;
                try { std::ifstream sf(sp); js = nlohmann::json::parse(sf); } catch(...) {}
                if(js.contains("args") && js["args"].is_object() &&
                   ImGui::BeginTable("##runsettings",2,ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit))
                {
                    ImGui::TableSetupColumn("k",ImGuiTableColumnFlags_WidthFixed,120.0f * s);
                    ImGui::TableSetupColumn("v",ImGuiTableColumnFlags_WidthStretch);
                    for(auto it = js["args"].begin(); it != js["args"].end(); ++it)
                    {
                        ImGui::TableNextRow();
                        ImGui::TableSetColumnIndex(0);
                        ImGui::TextColored(c.text_secondary,"%s",FHPrettyName(it.key()).c_str());
                        ImGui::TableSetColumnIndex(1);
                        std::string v = it.value().is_string()? it.value().get<std::string>() : it.value().dump();
                        ImGui::TextWrapped("%s",v.c_str());
                    }
                    ImGui::EndTable();
                }
                if(ImGui::SmallButton(ICON_LC_PENCIL " Open in the form"))
                {
                    std::string tool = js.value("tool",e.tool_id);
                    if(OpenTool(tool) && m_Form)
                    {
                        std::string err;
                        if(!LoadFormSettings(*m_Form,sp,err)) Message("Could not load the settings",err,2);
                    }
                }
            }
            FHUI::EndCard();
            if(modal_open_req && hi == hist.size() - 1)
            {
                modal_open_req = false;
                ImGui::OpenPopup("Share simulation");
            }
            ImGui::Spacing();
            ImGui::PopID();
        }
        FHUI::CenterNextWindow();
        if(ImGui::BeginPopupModal("Share simulation", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            ImGui::Text("Share %s simulation", modal_entry_app.c_str());
            ImGui::Spacing();
            ImGui::Text("Title (%d/80)", (int)std::strlen(modal_title));
            ImGui::SetNextItemWidth(380.0f * s);
            if(ImGui::InputText("##sharetitle", modal_title, sizeof(modal_title)))
            {
                modal_url.clear();
            }
            ImGui::Spacing();
            ImGui::Text("Description (%d/300)", (int)std::strlen(modal_desc));
            if(ImGui::InputTextMultiline("##sharedesc", modal_desc, sizeof(modal_desc), ImVec2(380.0f * s, 72.0f * s)))
            {
                modal_url.clear();
            }
            ImGui::Spacing();
            if(!modal_err.empty())
            {
                ImGui::TextColored(ImVec4(0.86f, 0.20f, 0.20f, 1.0f), "%s", modal_err.c_str());
                ImGui::Spacing();
            }
            if(modal_url.empty())
            {
                ImGui::BeginDisabled(modal_busy || modal_title[0] == '\0');
                if(FHUI::PrimaryButton(modal_busy ? "Creating link..." : "Create share link", ImVec2(200.0f * s, 0)))
                {
                    modal_busy = true;
                    modal_err.clear();
                    std::string eid = modal_entry_id;
                    std::string t = modal_title;
                    std::string d = modal_desc;
                    FHRunInBackground([this, eid, t, d]()
                    {
                        std::string url, err;
                        bool ok = GetSimulationHistory().ShareToWeb(eid, t, d, url, err);
                        UIPost([this, ok, url, err]()
                        {
                            modal_busy = false;
                            if(ok)
                            {
                                modal_url = url;
                                ImGui::SetClipboardText(url.c_str());
                                Message("Shared to web (copied)", url, 1);
                            }else
                            {
                                modal_err = err;
                            }
                        });
                    },"sharing a run");
                }
                ImGui::EndDisabled();
            }else
            {
                char url_buf[512];
                std::snprintf(url_buf, sizeof(url_buf), "%s", modal_url.c_str());
                ImGui::SetNextItemWidth(300.0f * s);
                ImGui::InputText("##shareurl", url_buf, sizeof(url_buf), ImGuiInputTextFlags_ReadOnly);
                ImGui::SameLine();
                if(FHUI::PrimaryButton("Copy", ImVec2(72.0f * s, 0)))
                {
                    ImGui::SetClipboardText(modal_url.c_str());
                    Message("Share link copied", modal_url, 1);
                }
                // the same scenario for someone with the program: fasthazard://open?modelid=..., scenariolink.h
                fhlink::Parsed sp = fhlink::Parse(modal_url);
                if(sp.kind == fhlink::Parsed::Kind::ShareId)
                {
                    if(ImGui::SmallButton(ICON_LC_LINK " Copy the link that opens it in FastHazard"))
                    {
                        std::string app = fhlink::AppUrl(sp.id);
                        ImGui::SetClipboardText(app.c_str());
                        Message("Link copied", app, 1);
                    }
                }
            }
            ImGui::SameLine();
            if(FHUI::SecondaryButton("Close"))
            {
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
    }
    ImGui::EndChild();
    if(sel)
    {
        FHUI::BeginCard("##runlog",ImVec2(0,-1));
        ImGui::PushFont(FHUI::Font(FHUI::FontBold));
        ImGui::TextUnformatted((sel->tool_name.empty()? sel->tool_id : sel->tool_name).c_str());
        ImGui::PopFont();
        ImGui::SameLine();
        if(sel->State() == ToolRunState::Running)
        {
            if(ImGui::SmallButton(ICON_LC_SQUARE " Cancel"))
            {
                m_Window->Command("RunCancel(" + std::to_string(sel->id) + ")");
            }
            ImGui::SameLine();
        }else
        {
            std::vector<std::shared_ptr<DataItem>> outs = sel->ctx->Outputs();
            if(!outs.empty())
            {
                if(ImGui::SmallButton(ICON_LC_MAP_PIN " Show results"))
                {
                    bool first = true;
                    for(const auto & o : outs)
                    {
                        if(o->Kind() == DataKind::Raster || o->Kind() == DataKind::Vector)
                        {
                            m_Window->ShowData(o,first);
                            first = false;
                        }
                    }
                }
                ImGui::SameLine();
            }
        }
        std::string run_dir, command;
        if(FHRunCommandOfLog(*sel->ctx,run_dir,command))
        {
            if(ImGui::SmallButton(ICON_LC_TERMINAL " Copy command"))
            {
                FHCopyRunCommand(*this,run_dir,command);
            }
            if(ImGui::IsItemHovered()) FHUI::ShowTooltip("Copies the command of this run, to run it again in a terminal");
        }else
        {
            ImGui::NewLine();
        }
        if(!sel->ctx->error.empty())
        {
            ImGui::PushTextWrapPos(0);
            ImGui::TextColored(c.error,"%s",sel->ctx->error.c_str());
            ImGui::PopTextWrapPos();
        }
        // the numbers the run reports (the water balance, the hydrology: fhseriesview.h) and its log, as tabs; the
        // numbers first while they come in
        std::vector<ToolSeries> series = sel->ctx->Series();
        if(!series.empty())
        {
            std::vector<std::string> tabs;
            for(const ToolSeries & t : series) tabs.push_back(t.name);
            tabs.push_back(ICON_LC_SCROLL_TEXT "  Log");
            ImGuiStorage * stg = ImGui::GetStateStorage();
            ImGuiID tid = ImGui::GetID((int)(sel->id));
            int tab = std::clamp(stg->GetInt(tid,0),0,(int)(tabs.size()) - 1);
            int nt = FHSegmented("##runtab",tabs,tab);
            if(nt >= 0) stg->SetInt(tid,tab = nt);
            if(tab < (int)(series.size()))
            {
                ImGui::BeginChild("##series",ImVec2(0,0));
                FHDrawToolSeries("##runseries",series[(size_t)(tab)],std::max(140.0f * s,ImGui::GetContentRegionAvail().y - 40.0f * s));
                ImGui::EndChild();
                FHUI::EndCard();
                EndDrawer();
                return;
            }
        }
        ImGui::BeginChild("##log",ImVec2(0,0),ImGuiChildFlags_None,ImGuiWindowFlags_HorizontalScrollbar);
        size_t n = sel->ctx->LogSize();
        std::vector<std::string> lines = sel->ctx->LogLines(n > 400? n - 400 : 0);
        ImGui::PushFont(FHUI::Font(FHUI::FontMono));
        for(const std::string & l : lines)
        {
            ImGui::TextUnformatted(l.c_str());
        }
        ImGui::PopFont();
        if(sel->State() == ToolRunState::Running && ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 20.0f)
        {
            ImGui::SetScrollHereY(1.0f);
        }
        ImGui::EndChild();
        FHUI::EndCard();
    }
    EndDrawer();
}

// --- simulation ---------------------------------------------------------------------------------------------------------

void FHShell::DrawSimulation()
{
    const FHUI::Palette & c = FHUI::Colors();
    float s = FHUI::Scale();
    if(!BeginDrawer("Simulation",ICON_LC_WAVES))
    {
        EndDrawer();
        return;
    }
    if(!m_Sim)
    {
        ImGui::PushTextWrapPos(0);
        ImGui::TextColored(c.text_secondary,"No simulation yet. A simulation computes the flow of water step by step, the map shows the water while it runs.");
        ImGui::PopTextWrapPos();
        ImGui::Spacing();
        if(FHUI::PrimaryButton(ICON_LC_WAVES "  Set up a flood simulation",ImVec2(-1,0)))
        {
            OpenTool("SimulateFullFlood",true);
        }
        EndDrawer();
        return;
    }
    SimulationRunner::State st = m_Sim->GetState();
    double now = m_SimSnap.time, end = m_SimSnap.end_time;

    //state and time
    FHUI::BeginCard("##simstate");
    ImVec4 sc = st == SimulationRunner::State::Running? c.success : (st == SimulationRunner::State::Failed? c.error : c.text_secondary);
    if(st == SimulationRunner::State::Running || st == SimulationRunner::State::Starting)
    {
        FHUI::Spinner(ImGui::GetFontSize() * 0.4f);
        ImGui::SameLine();
    }
    ImGui::TextColored(sc,"%s",SimulationStateName(st));
    ImGui::SameLine(ImGui::GetContentRegionAvail().x - 120.0f * s + ImGui::GetCursorPosX());
    ImGui::TextColored(c.text_secondary,"%zu steps",m_Sim->Steps());
    ImGui::PushFont(FHUI::Font(FHUI::FontTitle));
    ImGui::Text("%s",FHTimeText(m_SimSeek >= 0.0? m_SimSeek * 3600.0 : now).c_str());
    ImGui::PopFont();
    if(end > 0.0)
    {
        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(c.text_secondary,"of %s",FHTimeText(end).c_str());
        ImGui::ProgressBar((float)(std::min(1.0,now/end)),ImVec2(-1,4.0f * s),"");
    }
    if(st == SimulationRunner::State::Failed && m_SimCtx && !m_SimCtx->error.empty())
    {
        ImGui::PushTextWrapPos(0);
        ImGui::TextColored(c.error,"%s",m_SimCtx->error.c_str());
        ImGui::PopTextWrapPos();
    }
    FHUI::EndCard();
    ImGui::Spacing();

    //transport
    float bw = (ImGui::GetContentRegionAvail().x - 3 * 6.0f * s) * 0.25f;
    float bh = ImGui::GetFrameHeight() * 1.25f;
    bool running = st == SimulationRunner::State::Running;
    if(running? FHUI::SecondaryButton(ICON_LC_PAUSE "  Pause",ImVec2(bw * 2.0f + 6.0f * s,bh)) : FHUI::PrimaryButton(ICON_LC_PLAY "  Play",ImVec2(bw * 2.0f + 6.0f * s,bh)))
    {
        m_Window->Command(running? "SimulationPause()" : "SimulationPlay()");
    }
    ImGui::SameLine(0,6.0f * s);
    if(FHUI::SecondaryButton(ICON_LC_STEP_FORWARD,ImVec2(bw,bh)))
    {
        m_Window->Command("SimulationStep()");
    }
    FHUI::Tooltip("One step");
    ImGui::SameLine(0,6.0f * s);
    if(FHUI::SecondaryButton(ICON_LC_SQUARE,ImVec2(bw,bh)))
    {
        m_Window->Command("SimulationStop()");
    }
    FHUI::Tooltip("Stop (the results stay)");
    ImGui::Spacing();

    //speed
    FHFieldLabel("Speed","Pause between the steps, to watch the water flow",false);
    double delay = m_Sim->Delay();
    int sp = delay <= 0.0? 0 : (delay <= 0.03? 1 : (delay <= 0.15? 2 : 3));
    int ns = FHSegmented("##speed",{"Max","Fast","Normal","Slow"},sp);
    if(ns >= 0)
    {
        static const double delays[] = {0.0,0.02,0.1,0.5};
        m_Sim->SetDelay(delays[ns]);
    }
    ImGui::Spacing();

    //which map
    if(!m_SimSnap.names.empty())
    {
        // the maps as buttons, as the card of the results: one click shows one; the components of the velocity are in
        //the arrows
        FHFieldLabel("Show","The map of the simulation shown on the map",false);
        bool first = true;
        bool has_vectors = false;
        for(const std::string & n : m_SimSnap.names)
        {
            if(n == "Velocity X" || n == "Velocity Y") { has_vectors = true; continue; }
            float need = ImGui::CalcTextSize(n.c_str()).x + 24.0f * s;
            if(!first)
            {
                float x = ImGui::GetItemRectMax().x + 4.0f * s - ImGui::GetWindowPos().x;
                if(x + need < ImGui::GetWindowContentRegionMax().x) ImGui::SameLine(0,4.0f * s);
            }
            first = false;
            ImGui::PushID(n.c_str());
            if(FHChip(n.c_str(),n == m_SimShow,nullptr) && n != m_SimShow)
            {
                m_Window->Command("SimulationShow(" + ScriptQuote(n) + ")");
            }
            ImGui::PopID();
        }
        //the flow as arrows on top of any of the maps
        if(has_vectors)
        {
            if(FHChip((std::string(m_SimShowVectors? ICON_LC_EYE : ICON_LC_EYE_OFF) + "  " ICON_LC_MOVE_UP_RIGHT " Velocity arrows").c_str(),m_SimShowVectors,"The flow velocity as arrows on top of the map"))
            {
                m_SimShowVectors = !m_SimShowVectors;
                if(!m_SimShowVectors)
                {
                    m_Window->RemoveLiveVectorField();
                }else
                {
                    m_SimNewLayer = true;
                    m_SimSeekShown = -2.0;
                }
            }
        }
        ImGui::Spacing();
    }

    //history
    std::vector<double> times = m_Sim->HistoryTimes();
    if(times.size() > 1)
    {
        FHFieldLabel("Scroll through time","The simulation keeps frames, look at any moment",false);
        bool live = m_SimSeek < 0.0;
        if(ImGui::Checkbox("Live",&live))
        {
            m_Window->Command(live? "SimulationSeek(-1)" : "SimulationSeek(" + std::to_string(times.back()/3600.0) + ")");
        }
        ImGui::SameLine();
        float h0 = (float)(times.front()/3600.0), h1 = (float)(times.back()/3600.0);
        float hv = m_SimSeek >= 0.0? (float)(m_SimSeek) : h1;
        ImGui::SetNextItemWidth(-1);
        if(ImGui::SliderFloat("##seek",&hv,h0,h1,"%.2f h"))
        {
            SimulationSeek(hv);
        }
        if(ImGui::IsItemDeactivatedAfterEdit())
        {
            GetCommandLog().Add("ui","SimulationSeek(" + std::to_string(hv) + ")",1);
        }
        //playback, the maximum over time, saving
        DrawSimHistory();
        ImGui::Spacing();
    }

    //probe
    bool probing = m_MapTool == MapTool::Probe;
    if(probing? FHUI::PrimaryButton(ICON_LC_CROSSHAIR "  Click on the map...",ImVec2(-1,0)) : FHUI::SecondaryButton(ICON_LC_CHART_LINE "  Time series at a point",ImVec2(-1,0)))
    {
        m_MapTool = probing? MapTool::Navigate : MapTool::Probe;
        m_Window->GetMapWidget()->SetInteractive(probing);
    }
    //a line on the map: water height, velocity and discharge along it, and the discharge through it in time
    if(FHUI::SecondaryButton(ICON_LC_CHART_SPLINE "  Profile along and through a line",ImVec2(-1,0)))
    {
        StartProfile("");
    }
    FHUI::Tooltip("Draw a line on the map: the water height, velocity and discharge along it at the time of the slider, and the discharge that flows through it in time");

    //hydrology: the water balance over time, and the boundary conditions, rivers and culverts of the model
    {
        std::vector<double> bt;
        std::vector<std::string> bn;
        std::vector<std::vector<double>> bv;
        m_Sim->BalanceHistory(bt,bn,bv);
        std::vector<std::pair<std::string,std::string>> inputs = m_Sim->InputFiles();
        if(!bt.empty() || !inputs.empty())
        {
            FHUI::SectionHeader("Hydrology");
        }
        if(bt.size() >= 2 && !bn.empty())
        {
            std::vector<double> th(bt.size());
            for(size_t i = 0; i < bt.size(); i++) th[i] = bt[i]/3600.0;
            //the water balance in time, as for the runs of the programs (fhseriesview.h): flows, volumes, area, error
            ToolSeries wb;
            wb.name = "Water balance";
            wb.columns.push_back("Time (h)");
            wb.columns.insert(wb.columns.end(),bn.begin(),bn.end());
            for(size_t i = 0; i < th.size(); i++)
            {
                std::vector<double> row = {th[i]};
                for(size_t k = 0; k < bn.size(); k++) row.push_back(k < bv.size() && i < bv[k].size()? bv[k][i] : std::nan(""));
                wb.rows.push_back(std::move(row));
            }
            FHDrawToolSeries("##simbalance",wb,150.0f * s);
            if(FHUI::SecondaryButton(ICON_LC_CHART_LINE "  Water balance in the Charts panel",ImVec2(-1,0)))
            {
                FHChart ch;
                ch.title = "Water balance of the simulation";
                ch.xlabel = "Time (h)";
                ch.ylabel = "m3";
                ch.y2label = "m3/s";
                for(size_t k = 0; k < bn.size() && k < bv.size(); k++)
                {
                    std::vector<double> y(bv[k].begin(),bv[k].begin() + (long)(std::min(th.size(),bv[k].size())));
                    std::vector<double> x(th.begin(),th.begin() + (long)(y.size()));
                    FHChartSeries & se = ch.Add(bn[k],x,y,FHChartKind::Line);
                    se.y2 = bn[k].find("m3/s") != std::string::npos;
                }
                ch.note = "Rain and inflow of the whole area; the water that is not on the surface infiltrated or flowed out";
                GetScriptCharts().Set(ch);
                ShowPanel("charts");
            }
        }
        //the vector data of the model: on the map on request, right click a feature for its attributes
        for(const auto & in : inputs)
        {
            std::string lname = "Simulation: " + in.first;
            std::shared_ptr<UILayer> l = m_Window->GetLayerByName(lname);
            // the boundary conditions on the map at once, as with the flood hazard; the others on request
            static std::set<std::string> auto_shown;
            if(!l && (FHLower(in.first).find("boundary") != std::string::npos || FHLower(in.first).find("culvert") != std::string::npos) && auto_shown.insert(in.second).second)
            {
                m_Window->Command("MapShow(DataLoad(" + ScriptQuote(in.second) + ", " + ScriptQuote(lname) + "))");
            }
            bool on = l && l->IsActive();
            ImGui::PushID(in.second.c_str());
            if(ImGui::Checkbox(("Show the " + FHLower(in.first)).c_str(),&on))
            {
                if(l)
                {
                    l->SetActive(on);
                }else if(on)
                {
                    m_Window->Command("MapShow(DataLoad(" + ScriptQuote(in.second) + ", " + ScriptQuote(lname) + "))");
                }
            }
            ImGui::PopID();
        }
        if(!inputs.empty())
        {
            ImGui::TextColored(c.text_disabled,"Click a point or river for its card");
        }
    }

    //statistics
    if(!m_SimSnap.stats.empty())
    {
        FHUI::SectionHeader("Now");
        if(ImGui::BeginTable("##stats",2,ImGuiTableFlags_SizingStretchProp))
        {
            for(const auto & kv : m_SimSnap.stats)
            {
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::TextColored(c.text_secondary,"%s",kv.first.c_str());
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(kv.second.c_str());
            }
            ImGui::EndTable();
        }
    }
    if(!m_Sim->Active())
    {
        ImGui::Spacing();
        if(FHUI::SecondaryButton(ICON_LC_ROTATE_CCW "  New simulation",ImVec2(-1,0)))
        {
            std::string type = m_Sim->TypeId();
            m_Sim->Stop();
            m_Sim.reset();
            OpenTool(type,true);
        }
    }
    EndDrawer();
}

void FHShell::DrawTimeSeries()
{
    const FHUI::Palette & c = FHUI::Colors();
    float s = FHUI::Scale();
    if(!m_Sim)
    {
        m_ShowSeries = false;
        return;
    }
    //the point in the coordinates of the simulation maps
    if(m_SeriesMap != m_SimShow || m_SeriesCount != m_Sim->HistoryCount())
    {
        double x = m_SeriesLon, y = m_SeriesLat;
        if(!m_SimSnap.maps.empty() && m_SimSnap.maps[0])
        {
            GeoProjection p = m_SimSnap.maps[0]->GetProjection();
            std::shared_ptr<GeoCoordTransformer> tr = GeoCoordTransformer::GetCoordTransformerSP(GeoProjection::GetFromEPSG(4326),p);
            if(tr != nullptr)
            {
                BoundingBox b = tr->Transform(BoundingBox(m_SeriesLon,m_SeriesLon,m_SeriesLat,m_SeriesLat));
                x = b.GetMinX();
                y = b.GetMinY();
            }
        }
        m_SeriesX = x;
        m_SeriesY = y;
        m_SeriesMap = m_SimShow;
        m_SeriesCount = m_Sim->HistoryCount();
        m_SeriesT.clear();
        m_SeriesV.clear();
        for(const auto & tv : m_Sim->HistorySeries(m_SimShow,x,y))
        {
            m_SeriesT.push_back(tv.first/3600.0);
            m_SeriesV.push_back(tv.second);
        }
    }

    //a marker at the point
    ImVec2 sp;
    if(LonLatToScreen(m_SeriesLon,m_SeriesLat,sp))
    {
        ImDrawList * bg = ImGui::GetBackgroundDrawList();
        bg->PushClipRect(m_MapMin,m_MapMax,true);
        bg->AddCircleFilled(sp,7.0f * s,ImGui::ColorConvertFloat4ToU32(c.surface));
        bg->AddCircleFilled(sp,5.0f * s,ImGui::ColorConvertFloat4ToU32(c.accent));
        bg->PopClipRect();
    }

    ImVec2 size(480.0f * s,250.0f * s);
    ImGui::SetNextWindowPos(ImVec2(m_MapMin.x + 16.0f * s,MapBottom() - 56.0f * s),ImGuiCond_Always,ImVec2(0.0f,1.0f));
    FHUI::CapNextWindow();
    ImGui::SetNextWindowSize(size);
    ImGui::Begin("##series",nullptr,ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
    ImGui::PushFont(FHUI::Font(FHUI::FontBold));
    ImGui::Text("%s", m_SimShow.c_str());
    ImGui::PopFont();
    ImGui::SameLine();
    ImGui::TextColored(c.text_secondary,"at %.5f, %.5f",m_SeriesLat,m_SeriesLon);
    ImGui::SameLine(ImGui::GetWindowWidth() - ImGui::GetFrameHeight() - 10.0f * s);
    if(FHUI::IconButton(ICON_LC_X,"Close",false,ImGui::GetFrameHeight()))
    {
        m_ShowSeries = false;
    }
    if(m_SeriesT.empty())
    {
        ImGui::TextColored(c.text_secondary,"No values here yet (outside the simulation, or no frames kept yet).");
    }else if(ImPlot::BeginPlot("##ts",ImVec2(-1,-1),ImPlotFlags_NoLegend | ImPlotFlags_NoMenus))
    {
        ImPlot::SetupAxes("Time (h)",nullptr,ImPlotAxisFlags_AutoFit,ImPlotAxisFlags_AutoFit);
        ImPlotSpec fill;
        fill.FillColor = c.accent;
        fill.FillAlpha = 0.18f;
        ImPlot::PlotShaded("##fill",m_SeriesT.data(),m_SeriesV.data(),(int)(m_SeriesT.size()),0.0,fill);
        ImPlotSpec line;
        line.LineColor = c.accent;
        line.LineWeight = 2.0f * s;
        ImPlot::PlotLine("##line",m_SeriesT.data(),m_SeriesV.data(),(int)(m_SeriesT.size()),line);
        double tnow = m_SimSeek >= 0.0? m_SimSeek : m_SimSnap.time/3600.0;
        ImPlotSpec now;
        now.LineColor = c.text_disabled;
        ImPlot::PlotInfLines("##now",&tnow,1,now);
        ImPlot::EndPlot();
    }
    ImGui::End();
}

// --- console ------------------------------------------------------------------------------------------------------------

static int FHConsoleCallback(ImGuiInputTextCallbackData * data)
{
    FHShell * shell = (FHShell *)(data->UserData);
    (void)shell;
    return 0;
}

void FHShell::DrawConsole()
{
    const FHUI::Palette & c = FHUI::Colors();
    float s = FHUI::Scale();
    if(!BeginDrawer("Console",ICON_LC_TERMINAL))
    {
        EndDrawer();
        return;
    }
    int filter = m_ConsoleFilter == "commands"? 1 : (m_ConsoleFilter == "messages"? 2 : 0);
    int f = FHSegmented("##cfilter",{"All","Actions","Messages"},filter,ImGui::GetContentRegionAvail().x - ImGui::GetFrameHeight() * 2.0f - 12.0f * s);
    if(f >= 0)
    {
        m_ConsoleFilter = f == 1? "commands" : (f == 2? "messages" : "all");
    }
    ImGui::SameLine(0,6.0f * s);
    if(FHUI::IconButton(ICON_LC_COPY,"Copy all actions as a script",false,ImGui::GetFrameHeight()))
    {
        std::string h = GetCommandLog().History(false);
        ImGui::SetClipboardText(h.c_str());
        Message("Copied","All actions as a script",0);
    }
    ImGui::SameLine(0,6.0f * s);
    if(FHUI::IconButton(ICON_LC_TRASH_2,"Clear",false,ImGui::GetFrameHeight()))
    {
        GetCommandLog().Clear();
    }
    ImGui::Spacing();

    float input_h = ImGui::GetFrameHeightWithSpacing() + 10.0f * s;
    ImGui::PushStyleColor(ImGuiCol_ChildBg,c.background);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding,8.0f * s);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(10.0f * s,8.0f * s));
    ImGui::BeginChild("##clog",ImVec2(0,-input_h),ImGuiChildFlags_AlwaysUseWindowPadding);
    std::vector<CommandEntry> entries = GetCommandLog().Entries();
    ImGui::PushFont(FHUI::Font(FHUI::FontMono));
    ImGui::PushTextWrapPos(0);
    for(const CommandEntry & e : entries)
    {
        bool is_cmd = !e.command.empty();
        if((m_ConsoleFilter == "commands" && !is_cmd) || (m_ConsoleFilter == "messages" && is_cmd))
        {
            continue;
        }
        if(is_cmd)
        {
            const char * icon = e.state == 0? ICON_LC_LOADER : (e.state == 2? ICON_LC_CIRCLE_ALERT : ICON_LC_CHEVRON_RIGHT);
            ImVec4 ic = e.state == 2? c.error : (e.source == "ui"? c.text_disabled : c.accent);
            ImGui::TextColored(ic,"%s",icon);
            ImGui::SameLine();
            //a long script shows its first line
            std::string cmd = e.command;
            size_t nl = cmd.find('\n');
            if(nl != std::string::npos)
            {
                size_t lines = std::count(cmd.begin(),cmd.end(),'\n');
                cmd = "script (" + std::to_string(lines + 1) + " lines)";
            }
            ImGui::TextColored(e.source == "ui"? c.text_secondary : c.text,"%s",cmd.c_str());
            if(ImGui::IsItemHovered())
            {
                ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
                if(ImGui::IsMouseClicked(ImGuiMouseButton_Left))
                {
                    m_ConsoleInput = e.command;
                }
            }
        }
        for(const std::string & o : e.output)
        {
            ImGui::TextColored(e.state == 2? c.error : c.text_secondary,"%s%s",is_cmd? "  " : "",o.c_str());
        }
    }
    ImGui::PopTextWrapPos();
    ImGui::PopFont();
    size_t version = GetCommandLog().Version();
    if(version != m_ConsoleSeen)
    {
        m_ConsoleSeen = version;
        ImGui::SetScrollHereY(1.0f);
    }
    ImGui::EndChild();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor();

    //input
    ImGui::Dummy(ImVec2(1,4.0f * s));
    ImGui::PushFont(FHUI::Font(FHUI::FontMono));
    ImGui::SetNextItemWidth(-1);
    struct History
    {
        static int Callback(ImGuiInputTextCallbackData * data)
        {
            FHShell * sh = (FHShell *)(data->UserData);
            return sh->ConsoleHistory(data);
        }
    };
    bool enter = ImGui::InputTextWithHint("##cin","Type a command, for example MapZoom(Region(4, 6, 51, 53))",&m_ConsoleInput,ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_CallbackHistory,&History::Callback,this);
    ImGui::PopFont();
    if(enter)
    {
        std::string cmd = m_ConsoleInput;
        if(!cmd.empty())
        {
            m_ConsoleHistory.push_back(cmd);
            m_ConsoleHistoryPos = -1;
            m_ConsoleInput.clear();
            m_Window->Command(cmd,"console");
        }
        ImGui::SetKeyboardFocusHere(-1);
    }
    (void)FHConsoleCallback;
    EndDrawer();
}

int FHShell::ConsoleHistory(ImGuiInputTextCallbackData * data)
{
    if(m_ConsoleHistory.empty())
    {
        return 0;
    }
    int prev = m_ConsoleHistoryPos;
    if(data->EventKey == ImGuiKey_UpArrow)
    {
        m_ConsoleHistoryPos = m_ConsoleHistoryPos < 0? (int)(m_ConsoleHistory.size()) - 1 : std::max(0,m_ConsoleHistoryPos - 1);
    }else if(data->EventKey == ImGuiKey_DownArrow)
    {
        if(m_ConsoleHistoryPos >= 0 && ++m_ConsoleHistoryPos >= (int)(m_ConsoleHistory.size()))
        {
            m_ConsoleHistoryPos = -1;
        }
    }
    if(prev != m_ConsoleHistoryPos)
    {
        const std::string & t = m_ConsoleHistoryPos >= 0? m_ConsoleHistory[m_ConsoleHistoryPos] : std::string();
        data->DeleteChars(0,data->BufTextLen);
        data->InsertChars(0,t.c_str());
    }
    return 0;
}


#endif
