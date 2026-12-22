#include "../../common/defines.h"

#if FF_HAS_VISUAL

/*
 * The Agent tab: a chat with a language model of the user's own account (fhagent.h) that works in FastHazard.
 *  - the tools of the model: run_script (AngelScript, as the console; by default the user approves every script),
 *    map_screenshot (the map as an image), app_state (layers, data, view, selection, project) and search_functions (the
 *    reference of the functions, with examples)
 *  - the key: entered here (kept for the session, or remembered in the settings of this computer when chosen), else the
 *    environment variable of the provider (ANTHROPIC_API_KEY, OPENAI_API_KEY, GEMINI_API_KEY, MISTRAL_API_KEY)
 *  - scripts of the conversation can be copied to the editor; every script the agent runs is also in the console
 */

#include "fhshell.h"
#include "fhui.h"
#include "fhshortcuts.h"
#include "../windowmanager.h"
#include "../uicommands.h"
#include "../uiscripthost.h"
#include "../fhagent.h"
#include "../../common/registry/docsdb.h"
#include "../../common/registry/datacatalog.h"
#include "../../util/platform/generalsettingsmanager.h"
#include "imgui.h"
#include "misc/cpp/imgui_stdlib.h"
#include <condition_variable>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <chrono>
#include <thread>
#include "../../util/textnumber.h"

// the state of the panel that the thread of the agent shares
struct FHAgentUIState
{
    std::unique_ptr<FHAgent> agent;
    int provider = 0;
    std::string model[4];
    std::string key[4];
    bool remember = false;
    bool ask = true;                    // the user approves every script
    std::string input;
    // a script that waits for approval
    std::mutex mutex;
    std::condition_variable cond;
    std::string pending;
    int approval = 0;                   // 0 waiting, 1 run, 2 skip
    bool waiting = false;
    size_t seen_version = (size_t)(-1);
    bool settings = false;
};

static const char * s_AgentSystem =
    "You are the assistant inside FastHazard, a desktop GIS for natural hazards (floods, landslides, wind, heat, hail, "
    "drought, coasts, erosion, noise, wildfire) made by FastHazard (www.fasthazard.com). You help the user with their maps, "
    "data, analyses and hazard models by using the tools.\n"
    "- Everything in FastHazard is a function of its scripting language (AngelScript, with maps as values: map algebra such "
    "as dem * 2.0, functions such as Slope(dem)). Use run_script to act: load data, process it, show layers on the map, run "
    "tools and models, make charts, save files. Short statements work as they are; longer scripts have void main(). Print() "
    "gives output back to you. Field3D is the type of 3D fields (Field3DLoad for NetCDF, HDF5, COG; Field3DShow). Arrays: array<string> a = {\"x\"}; a.InsertLast(v); a.length(); a.Resize(n) "
    "(the methods start with a capital letter).\n"
    "- Before using a function you are not sure of, call search_functions to get its exact signature and an example. "
    "Do not invent functions.\n"
    "- Use app_state to see the layers, data, view and selection; use map_screenshot to look at the map and check results.\n"
    "- Be careful with the user's files: never delete or overwrite files unless asked. Keep the user informed in a few "
    "sentences; show the important script when it helps them repeat the work.\n"
    "- Hazard results are model estimates; mention uncertainty where it matters.";

// --- the tools ----------------------------------------------------------------------------------------------------------

// runs a script as a command (waits until it is done); its output
static std::string FHAgentRunScript(FFUIWindow * w, const std::string & code, bool & failed, const FHAgent & agent)
{
    size_t id = 0;
    UIInvoke([&](){ id = w->Command(code,"agent"); });
    failed = false;
    auto start = std::chrono::steady_clock::now();
    while(true)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        for(const CommandEntry & e : GetCommandLog().Entries())
        {
            if(e.id != id || e.state == 0) continue;
            failed = e.state == 2;
            std::string out;
            for(const std::string & l : e.output) out += l + "\n";
            return out.empty()? std::string(failed? "(failed without output)" : "(done, no output)") : out;
        }
        if(agent.Cancelled())
        {
            failed = true;
            return "Stopped by the user (the script may still be running; the Stop button of the console stops it)";
        }
        if(std::chrono::steady_clock::now() - start > std::chrono::minutes(20))
        {
            failed = true;
            return "The script runs longer than 20 minutes; it continues in the background";
        }
    }
}

// the reference of functions that match a query
static std::string FHAgentSearch(const std::string & q)
{
    std::ostringstream o;
    int n = 0;
    for(const FHDocPage * p : FHDocsDB::Get().Search(q))
    {
        if(++n > 10) break;
        o << "## " << p->title;
        if(!p->subtitle.empty()) o << "\n" << p->subtitle;
        o << "\n" << p->summary.substr(0,600) << "\n";
        for(size_t i = 0; i < p->examples.size() && i < 1; i++)
        {
            if(!p->examples[i].code.empty() && p->examples[i].language == "script") o << "Example:\n" << p->examples[i].code.substr(0,800) << "\n";
        }
        o << "\n";
    }
    std::string lq = q;
    std::transform(lq.begin(),lq.end(),lq.begin(),[](unsigned char ch){ return (char)(std::tolower(ch)); });
    for(const UIScriptFunctionDoc & d : UIScriptDocs())
    {
        if(n > 25) break;
        std::string hay = d.decl + " " + d.description;
        std::transform(hay.begin(),hay.end(),hay.begin(),[](unsigned char ch){ return (char)(std::tolower(ch)); });
        if(hay.find(lq) == std::string::npos) continue;
        o << d.decl << "  // " << d.description.substr(0,300) << "\n";
        n++;
    }
    return n == 0? std::string("Nothing found for '" + q + "'; try another word (for example: slope, flow, buffer, chart, rain)") : o.str();
}

// the keys of the providers of the agent, for the Credentials tab of the settings: set or not, from where, and a field
void FHShell::DrawAgentCredentials()
{
    SetupAgent();
    FHAgentUIState & u = *m_AgentUI;
    const FHUI::Palette & c = FHUI::Colors();
    bool changed = false;
    for(int i = 0; i < 4; i++)
    {
        FHAgentProvider p = (FHAgentProvider)(i);
        ImGui::PushID(i);
        bool env = !FHAgentKeyFromEnvironment(p).empty();
        bool set = !u.key[i].empty();
        ImGui::TextUnformatted(FHAgentProviderName(p));
        ImGui::SameLine();
        if(set) ImGui::TextColored(c.success,"%s  %s",ICON_LC_CIRCLE_CHECK,u.remember? "remembered on this computer" : "this session");
        else if(env) ImGui::TextColored(c.success,"%s  variable %s",ICON_LC_CIRCLE_CHECK,FHAgentKeyVariable(p));
        else ImGui::TextColored(c.text_disabled,"not set");
        ImGui::SetNextItemWidth(-1);
        changed |= ImGui::InputTextWithHint("##k",FHAgentKeyVariable(p),&u.key[i],ImGuiInputTextFlags_Password);
        ImGui::PopID();
    }
    if(ImGui::Checkbox("Remember the keys of the agent on this computer",&u.remember) || changed)
    {
        for(int i = 0; i < 4; i++)
        {
            GeneralSettingsManager::getInstance().setSetting<std::string>(std::string("AgentKey_") + FHAgentProviderId((FHAgentProvider)(i)),u.remember? u.key[i] : std::string());
        }
    }
    FHUI::Tooltip("Stored as plain text in the settings of FastHazard on this computer; otherwise the keys are kept for this session only. The provider and the model are chosen in the agent panel.");
}

void FHShell::SetupAgent()
{
    if(m_AgentUI)
    {
        return;
    }
    m_AgentUI = std::make_shared<FHAgentUIState>();
    FHAgentUIState & u = *m_AgentUI;
    GeneralSettingsManager & gs = GeneralSettingsManager::getInstance();
    u.provider = std::clamp(NumberOr<int>(gs.getSetting<std::string>("AgentProvider","0"),0),0,3);
    u.ask = gs.getSetting<std::string>("AgentAsk","1") != "0";
    for(int i = 0; i < 4; i++)
    {
        FHAgentProvider p = (FHAgentProvider)(i);
        u.model[i] = gs.getSetting<std::string>(std::string("AgentModel_") + FHAgentProviderId(p),FHAgentDefaultModel(p));
        u.key[i] = gs.getSetting<std::string>(std::string("AgentKey_") + FHAgentProviderId(p),"");
        if(!u.key[i].empty()) u.remember = true;
    }
    u.agent = std::make_unique<FHAgent>();
    FHAgent & a = *u.agent;
    a.system = s_AgentSystem;
    using json = nlohmann::json;
    a.tools.specs = {
        {"run_script","Runs AngelScript code in FastHazard, as the console does: one or more statements, or a whole script with void main(). Returns what it printed and any errors. Data loaded or made is in the data catalog; MapShow(name) shows it.",
         {{"type","object"},{"properties",{{"code",{{"type","string"},{"description","the script"}}}}},{"required",json::array({"code"})}}},
        {"map_screenshot","An image of the map as the user sees it now (layers, background, legend).",{{"type","object"},{"properties",json::object()}}},
        {"app_state","The state of the session: the layers on the map (name, kind, visible, file), the data catalog, the view (longitude, latitude), the selected features, the working folder and the project.",{{"type","object"},{"properties",json::object()}}},
        {"search_functions","Searches the reference of the scripting functions, tools and hazard models; returns signatures, descriptions and examples.",
         {{"type","object"},{"properties",{{"query",{{"type","string"},{"description","words, for example: slope, flow accumulation, buffer, chart"}}}}},{"required",json::array({"query"})}}},
    };
    std::weak_ptr<FHAgentUIState> wu = m_AgentUI;
    FFUIWindow * w = m_Window;
    FHShell * sh = this;
    a.tools.run = [wu,w,sh](const FHAgentPart & call) -> FHAgentPart
    {
        FHAgentPart r;
        std::shared_ptr<FHAgentUIState> u = wu.lock();
        if(!u)
        {
            r.text = "closed";
            r.error = true;
            return r;
        }
        if(call.name == "run_script")
        {
            std::string code = call.input.value("code",std::string());
            if(u->ask)
            {
                // the user approves the script in the panel
                std::unique_lock<std::mutex> lock(u->mutex);
                u->pending = code;
                u->approval = 0;
                u->waiting = true;
                u->cond.wait(lock,[&](){ return u->approval != 0 || u->agent->Cancelled(); });
                u->waiting = false;
                if(u->approval != 1)
                {
                    r.text = "The user did not run this script";
                    r.error = true;
                    return r;
                }
                code = u->pending;      // the user can change it before running
            }
            bool failed = false;
            r.text = FHAgentRunScript(w,code,failed,*u->agent);
            r.error = failed;
        }else if(call.name == "map_screenshot")
        {
            std::error_code ec;
            std::filesystem::path dir = std::filesystem::temp_directory_path(ec) / "fasthazard";
            std::filesystem::create_directories(dir,ec);
            std::filesystem::path file = dir / ("agent_map_" + std::to_string((long long)(std::chrono::steady_clock::now().time_since_epoch().count() % 1000000000LL)) + ".png");
            UIInvoke([&]()
            {
                ImVec2 sc = ImGui::GetIO().DisplayFramebufferScale;
                ImVec2 a0 = sh->MapMin(), a1 = sh->MapMax();
                w->ScreenshotRect(file.string(),a0.x * sc.x,a0.y * sc.y,(a1.x - a0.x) * sc.x,(a1.y - a0.y) * sc.y,1280);
            });
            // the image is written after the next frame
            std::string bytes;
            for(int i = 0; i < 100 && bytes.empty(); i++)
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
                if(std::filesystem::exists(file,ec) && std::filesystem::file_size(file,ec) > 0)
                {
                    std::this_thread::sleep_for(std::chrono::milliseconds(150));
                    std::ifstream f(file,std::ios::binary);
                    std::stringstream b;
                    b << f.rdbuf();
                    bytes = b.str();
                }
            }
            std::filesystem::remove(file,ec);
            if(bytes.empty())
            {
                r.text = "The screenshot failed";
                r.error = true;
            }else
            {
                r.text = "The map now";
                r.image_png_b64 = FHBase64(bytes);
            }
        }else if(call.name == "app_state")
        {
            UIInvoke([&](){ r.text = sh->AgentState(); });
        }else if(call.name == "search_functions")
        {
            r.text = FHAgentSearch(call.input.value("query",std::string()));
        }else
        {
            r.text = "Unknown tool " + call.name;
            r.error = true;
        }
        return r;
    };
}

std::string FHShell::AgentState()
{
    nlohmann::json j;
    nlohmann::json layers = nlohmann::json::array();
    for(const std::shared_ptr<UILayer> & l : m_Window->Layers())
    {
        if(!l || l == m_Window->m_BaseLayer) continue;
        nlohmann::json lj = {{"name",l->GetName()},{"kind",l->GetTypeName()},{"visible",l->IsActive()}};
        if(!l->GetFileNames().empty()) lj["file"] = l->GetFileNames()[0];
        layers.push_back(lj);
    }
    j["layers_bottom_to_top"] = layers;
    nlohmann::json data = nlohmann::json::array();
    for(const std::shared_ptr<DataItem> & d : GetDataCatalog().Items())
    {
        if(data.size() >= 200) break;
        data.push_back({{"name",d->Name()},{"kind",DataKindName(d->Kind())},{"source",d->Source()}});
    }
    j["data_catalog"] = data;
    BoundingBox v;
    if(m_Window->GetViewRegionWGS84(v)) j["view_west_east_south_north"] = {v.GetMinX(),v.GetMaxX(),v.GetMinY(),v.GetMaxY()};
    j["basemap"] = m_Window->m_BaseMap;
    j["map3d"] = m_Window->m_Is3D;
    if(!m_SelFeatures.empty()) j["selection"] = {{"layer",m_SelLayer},{"count",m_SelFeatures.size()}};
    if(!m_Window->m_ProjectFile.empty()) j["project"] = m_Window->m_ProjectFile;
    if(GetUIScriptHost().get_working_dir) j["working_dir"] = GetUIScriptHost().get_working_dir();
    j["simulation_running"] = (bool)(m_Sim);
    return j.dump(1);
}

// --- the ribbon ---------------------------------------------------------------------------------------------------------

void FHShell::DrawRibbonAgent()
{
    SetupAgent();
    FHAgentUIState & u = *m_AgentUI;
    FHUI::RibbonGroupBegin();
    if(FHUI::RibbonButton(ICON_LC_SPARKLES,"Agent",m_ShowAgent,FHTip("The panel of the agent","agent").c_str()))
    {
        m_ShowAgent = !m_ShowAgent;
    }
    if(FHUI::RibbonButton(ICON_LC_ERASER,"New chat",false,"Start a new conversation",!u.agent->Busy()))
    {
        u.agent->Clear();
        m_ShowAgent = true;
    }
    if(FHUI::RibbonButton(ICON_LC_SQUARE,"Stop",false,"Stop the agent",u.agent->Busy()))
    {
        u.agent->Cancel();
        u.cond.notify_all();
    }
    FHUI::RibbonGroupEnd("Conversation");
    FHUI::RibbonGroupBegin();
    if(FHUI::RibbonButton(ICON_LC_SETTINGS,"Provider",u.settings,"Provider (Claude, OpenAI, Gemini, Mistral), model and your key"))
    {
        u.settings = !u.settings;
        m_ShowAgent = true;
    }
    if(FHUI::RibbonButton(u.ask? ICON_LC_SHIELD_CHECK : ICON_LC_SHIELD_OFF,u.ask? "Ask first" : "Runs freely",u.ask,"Ask before the agent runs a script"))
    {
        u.ask = !u.ask;
        GeneralSettingsManager::getInstance().setSetting<std::string>("AgentAsk",u.ask? "1" : "0");
    }
    FHUI::RibbonGroupEnd("Settings");
}

// --- the panel ----------------------------------------------------------------------------------------------------------

// text with ``` blocks of code: the text wrapped, the code in a box with a button to the editor
static void FHAgentText(FHShell * sh, const std::string & text, int msg, int part)
{
    const FHUI::Palette & c = FHUI::Colors();
    size_t pos = 0;
    int block = 0;
    while(pos < text.size())
    {
        size_t a = text.find("```",pos);
        std::string t = text.substr(pos,a == std::string::npos? std::string::npos : a - pos);
        if(!t.empty()) ImGui::TextWrapped("%s",t.c_str());
        if(a == std::string::npos) break;
        size_t nl = text.find('\n',a);
        size_t b = nl == std::string::npos? std::string::npos : text.find("```",nl);
        std::string code = nl == std::string::npos? std::string() : text.substr(nl + 1,(b == std::string::npos? text.size() : b) - nl - 1);
        ImGui::PushID(msg * 1000 + part * 50 + block++);
        ImGui::PushStyleColor(ImGuiCol_ChildBg,c.light? ImVec4(0.94f,0.95f,0.97f,1.0f) : ImVec4(0.07f,0.09f,0.12f,1.0f));
        float lines = (float)(std::count(code.begin(),code.end(),'\n') + 1);
        ImGui::BeginChild("##code",ImVec2(-1.0f,std::min(260.0f,lines * ImGui::GetTextLineHeightWithSpacing() + 34.0f)),true,ImGuiWindowFlags_HorizontalScrollbar);
        if(ImGui::SmallButton(ICON_LC_SQUARE_PEN " To the editor")) sh->OpenScript("",code);
        ImGui::SameLine();
        if(ImGui::SmallButton(ICON_LC_COPY " Copy")) ImGui::SetClipboardText(code.c_str());
        ImGui::PushFont(FHUI::Font(FHUI::FontMono));
        ImGui::TextUnformatted(code.c_str());
        ImGui::PopFont();
        ImGui::EndChild();
        ImGui::PopStyleColor();
        ImGui::PopID();
        pos = b == std::string::npos? text.size() : b + 3;
    }
}

void FHShell::DrawAgent()
{
    SetupAgent();
    FHAgentUIState & u = *m_AgentUI;
    FHAgent & a = *u.agent;
    const FHUI::Palette & c = FHUI::Colors();
    float s = FHUI::Scale();
    ImGuiIO & io = ImGui::GetIO();
    float h = io.DisplaySize.y - m_RibbonHeight - m_StatusHeight;
    m_AgentWidth = m_FullPage? io.DisplaySize.x : std::max(320.0f * s,std::min(m_AgentWidth,io.DisplaySize.x * 0.5f));
    float right = io.DisplaySize.x - (m_ShowEditor && !m_FullPage? m_EditorWidth : 0.0f);
    ImGui::SetNextWindowPos(ImVec2(right - m_AgentWidth,m_RibbonHeight));
    ImGui::SetNextWindowSize(ImVec2(m_AgentWidth,h));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding,0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize,0.0f);
    ImGui::PushStyleColor(ImGuiCol_WindowBg,c.surface);
    ImGui::Begin("##agent",nullptr,ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(2);
    ImVec2 wp = ImGui::GetWindowPos();
    ImGui::GetWindowDrawList()->AddLine(wp,ImVec2(wp.x,wp.y + h),ImGui::ColorConvertFloat4ToU32(c.border));
    // resize from the left edge
    ImVec2 cur = ImGui::GetCursorPos();
    ImGui::SetCursorPos(ImVec2(0,0));
    ImGui::InvisibleButton("##agsize",ImVec2(5.0f * s,h));
    if(ImGui::IsItemHovered() || ImGui::IsItemActive()) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
    if(ImGui::IsItemActive()) m_AgentWidth -= io.MouseDelta.x;
    ImGui::SetCursorPos(cur);

    //the header: provider, model, key
    FHAgentProvider prov = (FHAgentProvider)(u.provider);
    std::string key = !u.key[u.provider].empty()? u.key[u.provider] : FHAgentKeyFromEnvironment(prov);
    ImGui::PushFont(FHUI::Font(FHUI::FontBold));
    ImGui::TextUnformatted(ICON_LC_SPARKLES "  Agent");
    ImGui::PopFont();
    ImGui::SameLine();
    float bs = ImGui::GetFrameHeight();
    float buttons_x = ImGui::GetWindowWidth() - 3.0f * (bs + 4.0f * s) - 8.0f * s;
    {
        // the provider and the model, cut to the room left of the buttons
        std::string t = std::string(FHAgentProviderName(prov)) + ", " + u.model[u.provider];
        float room = buttons_x - ImGui::GetCursorPosX() - 8.0f * s;
        if(ImGui::CalcTextSize(t.c_str()).x > room)
        {
            while(!t.empty() && ImGui::CalcTextSize((t + "...").c_str()).x > room) t.pop_back();
            t += "...";
        }
        if(room > 20.0f * s) ImGui::TextColored(c.text_secondary,"%s",t.c_str());
        else ImGui::Dummy(ImVec2(1,1));
        FHUI::Tooltip((std::string(FHAgentProviderName(prov)) + ", " + u.model[u.provider]).c_str());
    }
    ImGui::SameLine(buttons_x);
    if(FHUI::IconButton(ICON_LC_SETTINGS,"Provider, model and key",u.settings || key.empty(),bs)) u.settings = !u.settings;
    ImGui::SameLine(0,4.0f * s);
    if(FHUI::IconButton(ICON_LC_ERASER,"A new conversation",false,bs)) a.Clear();
    ImGui::SameLine(0,4.0f * s);
    if(FHUI::IconButton(ICON_LC_X,FHTip("Close","agent").c_str(),false,bs)) m_ShowAgent = false;
    if(u.settings || key.empty())
    {
        ImGui::Separator();
        const char * names[] = {FHAgentProviderName(FHAgentProvider::Anthropic),FHAgentProviderName(FHAgentProvider::OpenAI),FHAgentProviderName(FHAgentProvider::Gemini),FHAgentProviderName(FHAgentProvider::Mistral)};
        ImGui::SetNextItemWidth(-1.0f);
        if(ImGui::Combo("##prov",&u.provider,names,4))
        {
            GeneralSettingsManager::getInstance().setSetting<std::string>("AgentProvider",std::to_string(u.provider));
        }
        prov = (FHAgentProvider)(u.provider);
        ImGui::PushTextWrapPos(0);
        ImGui::TextColored(c.text_secondary,"Model (any model of %s with tool use)",FHAgentProviderName(prov));
        ImGui::PopTextWrapPos();
        ImGui::SetNextItemWidth(-1.0f);
        if(ImGui::InputText("##model",&u.model[u.provider]))
        {
            GeneralSettingsManager::getInstance().setSetting<std::string>(std::string("AgentModel_") + FHAgentProviderId(prov),u.model[u.provider]);
        }
        ImGui::PushTextWrapPos(0);
        ImGui::TextColored(c.text_secondary,"Your API key (or the variable %s)",FHAgentKeyVariable(prov));
        ImGui::PopTextWrapPos();
        ImGui::SetNextItemWidth(-1.0f);
        bool kc = ImGui::InputText("##key",&u.key[u.provider],ImGuiInputTextFlags_Password);
        if(ImGui::Checkbox("Remember the keys on this computer",&u.remember) || kc)
        {
            for(int i = 0; i < 4; i++)
            {
                GeneralSettingsManager::getInstance().setSetting<std::string>(std::string("AgentKey_") + FHAgentProviderId((FHAgentProvider)(i)),u.remember? u.key[i] : std::string());
            }
        }
        FHUI::Tooltip("Stored as plain text in the settings of FastHazard on this computer; otherwise the key is kept for this session only");
        if(ImGui::Checkbox("Ask before running a script",&u.ask))
        {
            GeneralSettingsManager::getInstance().setSetting<std::string>("AgentAsk",u.ask? "1" : "0");
        }
        ImGui::PushTextWrapPos(0);
        ImGui::TextColored(c.text_secondary,"The conversation, the scripts and images of the map go to the provider with your key; its terms and costs apply.");
        ImGui::PopTextWrapPos();
        ImGui::Separator();
    }

    //the conversation
    float input_h = 92.0f * s + (u.waiting? 0.0f : 0.0f);
    ImGui::BeginChild("##chat",ImVec2(-1.0f,-input_h),false);
    std::vector<FHAgentMessage> msgs = a.Messages();
    if(msgs.empty())
    {
        ImGui::TextColored(c.text_secondary,"Ask in your own words, for example:");
        const char * ex[] = {"Load the example elevation, compute the slope and show the steep areas",
                             "Which layers are on the map, and what is the range of the elevation?",
                             "Make a chart of the rain event in data/examples/data/rain_event.csv",
                             "Buffer the river by 50 m and count the buildings inside"};
        for(const char * e : ex)
        {
            if(ImGui::Selectable((std::string(ICON_LC_MESSAGE_SQUARE "  ") + e).c_str())) u.input = e;
        }
    }
    for(size_t mi = 0; mi < msgs.size(); mi++)
    {
        const FHAgentMessage & m = msgs[mi];
        for(size_t pi = 0; pi < m.parts.size(); pi++)
        {
            const FHAgentPart & p = m.parts[pi];
            ImGui::PushID((int)(mi * 100 + pi));
            if(p.type == "text" && m.role == "user")
            {
                ImGui::Spacing();
                ImGui::TextColored(c.accent,"%s  You",ICON_LC_USER);
                ImGui::TextWrapped("%s",p.text.c_str());
            }else if(p.type == "text")
            {
                ImGui::Spacing();
                ImGui::TextColored(c.accent,"%s  Agent",ICON_LC_SPARKLES);
                FHAgentText(this,p.text,(int)(mi),(int)(pi));
            }else if(p.type == "tool_use")
            {
                std::string label = p.name == "run_script"? ICON_LC_TERMINAL "  Script" : p.name == "map_screenshot"? ICON_LC_CAMERA "  Looked at the map" :
                                    p.name == "app_state"? ICON_LC_LAYERS "  Read the session" : ICON_LC_BOOK_OPEN "  Searched: " + p.input.value("query",std::string());
                if(p.name == "run_script")
                {
                    if(ImGui::TreeNode(label.c_str()))
                    {
                        FHAgentText(this,"```\n" + p.input.value("code",std::string()) + "\n```",(int)(mi),(int)(pi));
                        ImGui::TreePop();
                    }
                }else
                {
                    ImGui::TextColored(c.text_secondary,"%s",label.c_str());
                }
            }else if(p.type == "tool_result" && p.name == "run_script")
            {
                if(ImGui::TreeNode(p.error? ICON_LC_CIRCLE_X "  Output (error)" : ICON_LC_CIRCLE_CHECK "  Output"))
                {
                    ImGui::PushFont(FHUI::Font(FHUI::FontMono));
                    ImGui::TextWrapped("%s",p.text.substr(0,4000).c_str());
                    ImGui::PopFont();
                    ImGui::TreePop();
                }
            }
            ImGui::PopID();
        }
    }
    //a script that waits for approval
    {
        std::lock_guard<std::mutex> lock(u.mutex);
        if(u.waiting)
        {
            ImGui::Spacing();
            ImGui::TextColored(c.warning,"%s  The agent wants to run this script:",ICON_LC_SHIELD_ALERT);
            ImGui::PushFont(FHUI::Font(FHUI::FontMono));
            ImGui::InputTextMultiline("##pending",&u.pending,ImVec2(-1.0f,std::min(240.0f * s,(float)(std::count(u.pending.begin(),u.pending.end(),'\n') + 2) * ImGui::GetTextLineHeightWithSpacing())));
            ImGui::PopFont();
            if(FHUI::PrimaryButton(ICON_LC_PLAY "  Run",ImVec2(100.0f * s,0))) { u.approval = 1; u.cond.notify_all(); }
            ImGui::SameLine();
            if(FHUI::SecondaryButton("Skip",ImVec2(80.0f * s,0))) { u.approval = 2; u.cond.notify_all(); }
            ImGui::SameLine();
            if(ImGui::SmallButton("Always run")) { u.ask = false; u.approval = 1; u.cond.notify_all(); }
        }
    }
    std::string status = a.Status();
    if(!status.empty())
    {
        ImGui::Spacing();
        ImGui::TextColored(c.text_secondary,"%s",status.c_str());
    }
    if(a.Version() != u.seen_version)
    {
        u.seen_version = a.Version();
        ImGui::SetScrollHereY(1.0f);
    }
    ImGui::EndChild();

    //the input
    ImGui::Separator();
    bool send = false;
    ImGui::InputTextMultiline("##agentin",&u.input,ImVec2(-1.0f,52.0f * s),ImGuiInputTextFlags_CtrlEnterForNewLine | ImGuiInputTextFlags_EnterReturnsTrue);
    if(ImGui::IsItemDeactivated() && ImGui::IsKeyPressed(ImGuiKey_Enter) && !io.KeyCtrl) send = true;
    if(a.Busy())
    {
        if(FHUI::SecondaryButton(ICON_LC_SQUARE "  Stop",ImVec2(100.0f * s,0)))
        {
            a.Cancel();
            u.cond.notify_all();
        }
    }else
    {
        ImGui::BeginDisabled(key.empty() || u.input.empty());
        send = FHUI::PrimaryButton(ICON_LC_SEND "  Send",ImVec2(100.0f * s,0)) || send;
        ImGui::EndDisabled();
    }
    ImGui::SameLine();
    ImGui::TextColored(c.text_secondary,key.empty()? "Set your key in the settings (gear)" : "Enter sends, Ctrl+Enter a new line");
    if(send && !a.Busy() && !key.empty() && !u.input.empty())
    {
        a.provider = prov;
        a.model = u.model[u.provider];
        a.key = key;
        a.Send(u.input);
        u.input.clear();
    }
    ImGui::End();
}

#endif
