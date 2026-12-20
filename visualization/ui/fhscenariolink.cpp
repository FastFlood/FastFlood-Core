// Opening scenarios of fastflood.org (flood, landslide, wind, heat, ...) in the program: a link from the website,
// the command line (fh -open <link>, or the link alone as fasthazard:// gives it), the clipboard (Ctrl+V on the map),
// the palette or the runs. The scenario is fetched and shown first: what it is, where, what of its settings are used
// here; nothing runs before Run it here. See common/registry/scenariolink.h for the links.
#include <algorithm>
#include "../../common/defines.h"

#if FF_HAS_VISUAL

#include "fhpanelsshared.h"
#include "../../common/registry/scenariolink.h"
#include "../../util/platform/fhlinkhandler.h"

namespace
{
// the settings of the website the program takes over (simhistory.h FetchShared); the others are named in the dialog
bool UsedHere(const std::string & key)
{
    for(const char * k : {"autohazard", "autoscenario", "autodem", "dynamic", "sim_time_h", "p24h", "osmchanshape", "precalib", "bbox", "region"})
    {
        if(key == k) return true;
    }
    return false;
}

std::string AreaText(const std::vector<double> & r)
{
    if(r.size() != 4) return "";
    double minx = std::min(r[0], r[2]), maxx = std::max(r[0], r[2]);
    double miny = std::min(r[1], r[3]), maxy = std::max(r[1], r[3]);
    // the size in km, roughly: enough to see if it is a street or a country
    double kmx = (maxx - minx) * 111.32 * std::cos((miny + maxy) * 0.5 * 3.14159265358979 / 180.0);
    double kmy = (maxy - miny) * 110.57;
    char buf[160];
    std::snprintf(buf, sizeof(buf), "%.4f, %.4f to %.4f, %.4f (about %.1f by %.1f km)", miny, minx, maxy, maxx, kmx, kmy);
    return buf;
}
} // namespace

void FHShell::OpenScenarioLink(const std::string & link, const std::string & source)
{
    ScenarioOpen o;
    o.link = fhlink::Trim(link);
    o.source = source;
    o.input = o.link;
    if(!fhlink::Parse(o.link).Ok())
    {
        o.state = 3;
        o.error = "This is not a link to a scenario of fastflood.org: it has ?modelid=... (a shared scenario), or is fasthazard://open?modelid=...";
        m_ScenarioOpens.push_back(o);
        return;
    }
    o.state = 1;
    m_ScenarioOpens.push_back(o);
    std::string l = o.link;
    FHRunInBackground([this, l]()
    {
        SharedSimEntry e;
        std::string err;
        bool ok = SimulationHistoryManager::FetchShared(l, e, err);
        UIPost([this, l, ok, e, err]()
        {
            for(ScenarioOpen & x : m_ScenarioOpens)
            {
                if(x.link == l && x.state == 1)
                {
                    x.state = ok? 2 : 3;
                    x.entry = e;
                    x.error = err;
                    break;
                }
            }
        });
    },"a shared scenario");
}

void FHShell::AskScenarioLink()
{
    ScenarioOpen o;
    o.state = 0;
    const char * ct = ImGui::GetClipboardText();
    std::string clip = ct? fhlink::Trim(ct) : std::string();
    if(fhlink::Parse(clip).Ok() && clip.size() < 2000)
    {
        o.input = clip;
    }
    m_ScenarioOpens.push_back(o);
}

void FHShell::DrawScenarioOpen()
{
    if(m_ScenarioOpens.empty())
    {
        return;
    }
    const FHUI::Palette & c = FHUI::Colors();
    float s = FHUI::Scale();
    const char * title = "Open a scenario of fastflood.org###scenarioopen";
    if(!ImGui::IsPopupOpen("###scenarioopen"))
    {
        ImGui::OpenPopup(title);
    }
    FHUI::CenterNextWindow();
    if(!ImGui::BeginPopupModal(title, nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings))
    {
        return;
    }
    ScenarioOpen & o = m_ScenarioOpens.front();
    bool close = false;
    float w = 500.0f * s;
    ImGui::PushTextWrapPos(w);
    if(o.state == 0)
    {
        ImGui::TextUnformatted("Paste the link of a scenario shared on fastflood.org (Share on the website), or its id.");
        ImGui::Spacing();
        ImGui::SetNextItemWidth(w);
        if(ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
        bool enter = ImGui::InputTextWithHint("##scenariolink", "https://global.fastflood.org/?modelid=...", &o.input, ImGuiInputTextFlags_EnterReturnsTrue);
        ImGui::Spacing();
        bool valid = fhlink::Parse(o.input).Ok();
        ImGui::BeginDisabled(!valid);
        if(FHUI::PrimaryButton("Open", ImVec2(120.0f * s, 0)) || (enter && valid))
        {
            std::string l = o.input;
            m_ScenarioOpens.erase(m_ScenarioOpens.begin());
            ImGui::CloseCurrentPopup();
            ImGui::PopTextWrapPos();
            ImGui::EndDisabled();
            ImGui::EndPopup();
            OpenScenarioLink(l, "");
            return;
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if(FHUI::SecondaryButton("Cancel", ImVec2(120.0f * s, 0))) close = true;
        // the "Open in FastHazard" of the website opens this program once its links are registered here (for this user,
        // fhlinkhandler.h; also in the settings): offered while they are not (asked when the dialog shows)
        static int registered = -1;
        static std::string register_msg;
        if(ImGui::IsWindowAppearing()) { registered = -1; register_msg.clear(); }
        if(registered < 0) registered = (!FHLinkHandlerSupported() || FHLinkHandlerRegistered())? 1 : 0;
        if(registered == 0 || !register_msg.empty())
        {
            ImGui::Spacing();
            ImGui::Separator();
            ImGui::Spacing();
            if(register_msg.empty())
            {
                ImGui::TextColored(c.text_secondary, "Links of the website can open here directly, without pasting.");
                if(ImGui::SmallButton(ICON_LC_LINK "  Open the links of fastflood.org in this program"))
                {
                    std::string err;
                    register_msg = FHRegisterLinkHandler(err)? "Done: the links of the website now open this program." : err;
                    registered = -1;
                }
            }else
            {
                ImGui::TextColored(c.text_secondary, "%s", register_msg.c_str());
            }
        }
    }else if(o.state == 1)
    {
        ImGui::TextColored(c.text_secondary, ICON_LC_LOADER "  Loading the scenario...");
        ImGui::Spacing();
        if(FHUI::SecondaryButton("Cancel", ImVec2(120.0f * s, 0))) close = true;
    }else if(o.state == 3)
    {
        ImGui::TextColored(c.warning, ICON_LC_CIRCLE_ALERT "  %s", o.error.c_str());
        if(!o.link.empty())
        {
            ImGui::Spacing();
            ImGui::TextColored(c.text_secondary, "%s", o.link.substr(0, 200).c_str());
        }
        ImGui::Spacing();
        if(FHUI::SecondaryButton("Close", ImVec2(120.0f * s, 0))) close = true;
    }else
    {
        const SharedSimEntry & e = o.entry;
        ImGui::TextColored(c.text_secondary, "%s  %s", SimulationHistoryManager::HazardAppName(e.hazard_type).c_str(),
                           o.source.empty()? "" : ("(" + o.source + ")").c_str());
        ImGui::PushFont(FHUI::Font(FHUI::FontBold));
        ImGui::TextUnformatted(e.name.c_str());
        ImGui::PopFont();
        if(!e.share_description.empty())
        {
            ImGui::TextUnformatted(e.share_description.c_str());
        }
        ImGui::Spacing();
        ImGui::TextColored(c.text_secondary, "Scenario");
        ImGui::SameLine(110.0f * s);
        ImGui::TextUnformatted(SimulationHistoryManager::DescribeScenario(e).c_str());
        ImGui::TextColored(c.text_secondary, "Area");
        ImGui::SameLine(110.0f * s);
        std::string area = AreaText(e.region);
        ImGui::TextUnformatted(area.empty()? "not in the scenario: draw it in the form" : area.c_str());
        ImGui::TextColored(c.text_secondary, "Runs here as");
        ImGui::SameLine(110.0f * s);
        ImGui::TextUnformatted((e.tool_id + (e.args_text.empty()? "" : ": " + e.args_text)).c_str());
        // the user's own data on the website (uploaded files, results of earlier runs): not in a shared scenario
        if(!e.own_data.empty())
        {
            std::string own;
            for(const std::string & k : e.own_data) own += (own.empty()? "" : ", ") + k;
            ImGui::Spacing();
            ImGui::PushTextWrapPos(0.0f);
            ImGui::TextColored(c.warning, ICON_LC_TRIANGLE_ALERT "  This scenario used data of its own on the website (%s): uploaded files "
                               "or the results of an earlier run do not come with a shared scenario. Here the global data are used for them.",
                               own.c_str());
            ImGui::PopTextWrapPos();
        }
        // what the website set that the program does not take over: said, not hidden
        std::string other;
        if(e.json_body.is_object())
        {
            for(auto it = e.json_body.begin(); it != e.json_body.end(); ++it)
            {
                if(UsedHere(it.key())) continue;
                if(std::find(e.own_data.begin(),e.own_data.end(),it.key()) != e.own_data.end()) continue;
                other += (other.empty()? "" : ", ") + it.key();
            }
        }
        if(!other.empty())
        {
            ImGui::Spacing();
            ImGui::TextColored(c.warning, ICON_LC_INFO "  Settings of the website that are not used here (the defaults of the program are): %s. "
                               "Open the form to set them yourself.", other.c_str());
        }
        ImGui::Spacing();
        ImGui::TextColored(c.text_secondary, "Running it downloads the data of the area and runs the model on this computer.");
        ImGui::Spacing();
        if(FHUI::PrimaryButton(ICON_LC_PLAY "  Run it here", ImVec2(150.0f * s, 0)))
        {
            SharedSimEntry added = GetSimulationHistory().AddShared(e);
            if(added.tool_id == "SimulateFullFlood")
            {
                m_Window->Command("SimulationStart(" + ScriptQuote(added.tool_id) + ", " + ScriptQuote(added.args_text) + ")");
            }else
            {
                m_Window->Command("RunToolAsync(" + ScriptQuote(added.tool_id) + ", " + ScriptQuote(added.args_text) + ")");
            }
            if(e.region.size() == 4)
            {
                m_Window->ZoomToWGS84(BoundingBox(std::min(e.region[0], e.region[2]), std::max(e.region[0], e.region[2]),
                                                  std::min(e.region[1], e.region[3]), std::max(e.region[1], e.region[3])));
            }
            ShowDrawer(Drawer::Runs);
            close = true;
        }
        ImGui::SameLine();
        if(FHUI::SecondaryButton(ICON_LC_SLIDERS_HORIZONTAL "  Open the form", ImVec2(150.0f * s, 0)))
        {
            //the form of the tool with these settings: to change them before it runs
            std::map<std::string, std::string> values;
            std::istringstream is(e.args_text);
            std::string part;
            while(std::getline(is, part, ';'))
            {
                size_t eq = part.find('=');
                if(eq != std::string::npos) values[fhlink::Trim(part.substr(0, eq))] = fhlink::Trim(part.substr(eq + 1));
            }
            if(!OpenToolWith(e.tool_id, values)) Message("Could not open the form", e.tool_id, 2);
            if(e.region.size() == 4)
            {
                m_Window->ZoomToWGS84(BoundingBox(std::min(e.region[0], e.region[2]), std::max(e.region[0], e.region[2]),
                                                  std::min(e.region[1], e.region[3]), std::max(e.region[1], e.region[3])));
            }
            close = true;
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(e.share_url.empty());
        if(FHUI::SecondaryButton(ICON_LC_GLOBE "  On the website", ImVec2(150.0f * s, 0)))
        {
            FHOpenExternal(e.share_url);
        }
        ImGui::EndDisabled();
        ImGui::Spacing();
        if(FHUI::SecondaryButton("Close", ImVec2(120.0f * s, 0))) close = true;
    }
    ImGui::PopTextWrapPos();
    if(close)
    {
        m_ScenarioOpens.erase(m_ScenarioOpens.begin());
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

#endif
