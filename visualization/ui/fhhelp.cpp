#include "../../common/defines.h"

/*
 * Help and problems
 *  - the documentation window: a page for every hazard, function, tool, type and topic (common/registry/docsdb.h), with
 *    its signature and parameters from the program, sections, images, examples (copy, open in the editor, run) and
 *    related pages; searchable. F1 in the editor, the ? of tools and panels and Help(name) in scripts open it.
 *  - the issues window: every error and warning of the session (visualization/fhissues.h), the crash report of the
 *    previous session, and a report to copy.
 *  - recovery: an exception while drawing the interface is caught, reported, and the interface goes on.
 */

#include "fhshell.h"
#include "fhui.h"
#include <cmath>
#include <algorithm>
#include <sstream>
#include <fstream>
#include <filesystem>
#include <set>
#include "imgui.h"
#include "imgui_internal.h"
#include "misc/cpp/imgui_stdlib.h"
#include "../windowmanager.h"
#include "../uicommands.h"
#include "../uiscripthost.h"
#include "../fhissues.h"
#include "../../common/registry/docsdb.h"
#include "../../common/registry/clitools.h"
#include "../../scripting/scriptmanager.h"
#include "../../util/platform/openexternal.h"
#include "../../util/platform/executablepath.h"
#include "../../util/platform/generalsettingsmanager.h"
#include "../../external/glad/include/glad/glad.h"

std::string FHHazardOfTool(const std::string & tool_id);

namespace
{

// the page of a hazard on the website has another id than in the program for some
std::string FHHazardDocKey(const std::string & hazard)
{
    if(hazard == "coastal") return "hazard:coast";
    return "hazard:" + hazard;
}

struct FHFunctionSig
{
    std::string decl;
    std::string description;
};

// the declarations of the functions with a name (overloads), with their description
std::vector<FHFunctionSig> FHSignatures(const std::string & name)
{
    std::vector<FHFunctionSig> r;
    std::shared_ptr<ScriptEngine> engine = GetorInitGlobalScriptEngine();
    if(!engine)
    {
        return r;
    }
    std::set<std::string> seen;
    for(ScriptFunctionInfo & fi : engine->GetGlobalFunctionList())
    {
        if(fi.Function == nullptr || name != fi.Function->GetName())
        {
            continue;
        }
        std::string decl = fi.Function->GetDeclaration(true,false,true);
        if(!seen.insert(decl).second)
        {
            continue;
        }
        std::string desc = fi.Description;
        if(desc.empty())
        {
            const UIScriptFunctionDoc * d = UIScriptDocFor(name);
            if(d != nullptr) desc = d->description;
        }
        r.push_back({decl,desc});
    }
    //functions of the scripting library documented on their own (statistics, matrices)
    for(const FHScriptStatsDoc & d : ScriptStatsDocs())
    {
        std::string n = d.decl.substr(0,d.decl.find('('));
        n = n.substr(n.find_last_of(" @.") == std::string::npos? 0 : n.find_last_of(" @.") + 1);
        if(n == name && seen.insert(d.decl).second && r.empty())
        {
            r.push_back({d.decl,d.description});
        }
    }
    return r;
}

std::string FHVersionText()
{
    std::ostringstream o;
    o << "FastHazard " << __DATE__;
#ifdef _WIN32
    o << ", Windows";
#elif defined(__APPLE__)
    o << ", macOS";
#else
    o << ", Linux";
#endif
    const char * gl = (const char *)(glGetString(GL_RENDERER));
    const char * glv = (const char *)(glGetString(GL_VERSION));
    if(gl != nullptr) o << ", " << gl;
    if(glv != nullptr) o << ", OpenGL " << glv;
    return o.str();
}

} // namespace

// --- documentation -----------------------------------------------------------------------------------------------------

void FHShell::OpenDoc(const std::string & key_in)
{
    std::string key = key_in;
    //a hazard model tool: the page of the hazard, unless the tool has one
    if(FHDocsDB::Get().Find(key) == nullptr && GetToolRegistry().Find(key) != nullptr)
    {
        std::string h = FHHazardOfTool(key);
        const ToolInfo * t = GetToolRegistry().Find(key);
        if(!h.empty() && t != nullptr && t->category.rfind("AutoHazard",0) == 0 && FHDocsDB::Get().Find(FHHazardDocKey(h)) != nullptr)
        {
            key = FHHazardDocKey(h);
        }
    }
    if(!m_DocKey.empty() && m_DocKey != key)
    {
        m_DocBack.push_back(m_DocKey);
        if(m_DocBack.size() > 50) m_DocBack.erase(m_DocBack.begin());
    }
    m_DocKey = key.empty()? std::string("topic:getting-started") : key;
    m_ShowDocs = true;
    m_DocScrollTop = true;
}

// a page: from the documentation, completed with what the program knows (signatures, tool parameters)
void FHShell::DrawDocPage(const std::string & key)
{
    const FHUI::Palette & c = FHUI::Colors();
    float s = FHUI::Scale();
    const FHDocPage * p = FHDocsDB::Get().Find(key);
    std::vector<FHFunctionSig> sigs = FHSignatures(key);
    const ToolInfo * tool = GetToolRegistry().Find(key);

    //title
    std::string title = p != nullptr? p->title : key;
    if(title.rfind("topic:",0) == 0) title = title.substr(6);
    if(p != nullptr && p->kind == "hazard")
    {
        std::string hz = key.substr(7) == "coast"? "coastal" : key.substr(7);
        ImVec2 isz;
        ImTextureID img = FHUI::HazardImage(hz,&isz);
        if(img != 0 && isz.x > 0)
        {
            float h = 44.0f * s;
            ImGui::Image(ImTextureRef(img),ImVec2(h * isz.x/isz.y,h));
            ImGui::SameLine();
        }
    }
    ImGui::BeginGroup();
    ImGui::PushFont(FHUI::Font(FHUI::FontTitle));
    ImGui::TextUnformatted(title.c_str());
    ImGui::PopFont();
    std::string kind = p != nullptr? p->kind : (!sigs.empty()? "function" : (tool != nullptr? "tool" : ""));
    if(!kind.empty())
    {
        FHUI::Badge(kind.c_str(),c.accent);
        if(p != nullptr && !p->badge.empty())
        {
            ImGui::SameLine();
            FHUI::Badge(p->badge.c_str(),c.success);
        }
    }
    ImGui::EndGroup();
    ImGui::PushTextWrapPos(0);
    if(p != nullptr && !p->subtitle.empty())
    {
        ImGui::TextColored(c.text_secondary,"%s",p->subtitle.c_str());
    }
    ImGui::Spacing();
    if(p != nullptr && !p->summary.empty())
    {
        ImGui::PushFont(FHUI::Font(FHUI::FontBold));
        ImGui::TextUnformatted(p->summary.c_str());
        ImGui::PopFont();
        ImGui::Spacing();
    }

    //what the program knows: the signatures of the function, the parameters of the tool
    if(!sigs.empty())
    {
        FHUI::SectionHeader(sigs.size() == 1? "Signature" : "Signatures");
        for(size_t i = 0; i < sigs.size(); i++)
        {
            ImGui::PushID((int)(i));
            FHUI::BeginCard("##sig");
            ImGui::PushFont(FHUI::Font(FHUI::FontMono));
            ImGui::TextUnformatted(sigs[i].decl.c_str());
            ImGui::PopFont();
            if(!sigs[i].description.empty())
            {
                ImGui::TextColored(c.text_secondary,"%s",sigs[i].description.c_str());
            }
            FHUI::EndCard();
            ImGui::PopID();
        }
    }
    if(tool != nullptr)
    {
        if(sigs.empty() && !tool->description.empty())
        {
            ImGui::TextUnformatted(tool->description.c_str());
        }
        if(!tool->params.empty() && ImGui::CollapsingHeader(("Parameters (" + std::to_string(tool->params.size()) + ")").c_str()))
        {
            for(const ToolParam & tp : tool->params)
            {
                ImGui::PushFont(FHUI::Font(FHUI::FontBold));
                ImGui::TextUnformatted(tp.name.c_str());
                ImGui::PopFont();
                if(tp.optional)
                {
                    ImGui::SameLine();
                    ImGui::TextColored(c.text_disabled,"optional");
                }
                if(!tp.description.empty()) ImGui::TextColored(c.text_secondary,"%s",tp.description.c_str());
            }
        }
        if(FHUI::PrimaryButton(ICON_LC_PLAY "  Open the tool"))
        {
            OpenTool(tool->id);
            m_ShowDocs = false;
        }
        ImGui::Spacing();
    }
    if(p != nullptr && p->kind == "hazard")
    {
        //the tool of the model of this hazard
        std::string hz = key.substr(7) == "coast"? "coastal" : key.substr(7);
        for(const ToolInfo * t : GetToolRegistry().All())
        {
            if(t->category == "AutoHazard" && FHHazardOfTool(t->id) == hz)
            {
                if(FHUI::PrimaryButton((std::string(ICON_LC_PLAY "  Run ") + (t->name.empty()? t->id : t->name)).c_str()))
                {
                    OpenTool(t->id);
                    m_ShowDocs = false;
                }
                ImGui::SameLine();
                break;
            }
        }
        if(FHUI::SecondaryButton(ICON_LC_SHIELD "  Adaptation options"))
        {
            SetAdaptationHazard(hz);
            ShowDrawer(Drawer::Adaptation);
        }
        ImGui::Spacing();
    }
    if(p == nullptr && sigs.empty() && tool == nullptr)
    {
        ImGui::TextColored(c.text_secondary,"There is no page for %s.",key.c_str());
    }

    //the sections of the page
    if(p != nullptr)
    {
        for(size_t si = 0; si < p->sections.size(); si++)
        {
            const FHDocSection & sec = p->sections[si];
            ImGui::PushID((int)(si) + 1000);
            if(!sec.header.empty())
            {
                FHUI::SectionHeader(sec.header.c_str());
            }
            if(!sec.text.empty())
            {
                ImGui::TextUnformatted(sec.text.c_str());
            }
            if(!sec.image.empty())
            {
                std::string path = FHDocsDB::Get().ImagePath(sec.image);
                if(path.empty())
                {
                    std::error_code ec;
                    std::filesystem::path dp = std::filesystem::path(FHUI::DataFolder()) / "docs" / "images" / sec.image;
                    if(!FHUI::DataFolder().empty() && std::filesystem::exists(dp,ec)) path = dp.string();
                }
                ImVec2 isz;
                ImTextureID img = path.empty()? (ImTextureID)(0) : FHUI::Image(path,&isz);
                if(img != 0 && isz.x > 0)
                {
                    float w = std::min(ImGui::GetContentRegionAvail().x,isz.x);
                    ImGui::Image(ImTextureRef(img),ImVec2(w,w * isz.y/isz.x));
                }else
                {
                    ImGui::TextColored(c.text_disabled,"(image %s not found)",sec.image.c_str());
                }
            }
            for(const FHDocItem & it : sec.items)
            {
                ImGui::Bullet();
                ImGui::SameLine();
                ImGui::BeginGroup();
                if(!it.title.empty())
                {
                    ImGui::PushFont(FHUI::Font(FHUI::FontBold));
                    ImGui::TextUnformatted(it.title.c_str());
                    ImGui::PopFont();
                }
                if(!it.code.empty())
                {
                    ImGui::PushFont(FHUI::Font(FHUI::FontMono));
                    ImGui::TextColored(c.accent,"%s",it.code.c_str());
                    ImGui::PopFont();
                }
                if(!it.text.empty())
                {
                    ImGui::TextColored(c.text_secondary,"%s",it.text.c_str());
                }
                ImGui::EndGroup();
                ImGui::Spacing();
            }
            if(!sec.columns.empty() && ImGui::BeginTable("##doctable",(int)(sec.columns.size()),ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp))
            {
                for(const std::string & col : sec.columns) ImGui::TableSetupColumn(col.c_str());
                ImGui::TableHeadersRow();
                for(const std::vector<std::string> & row : sec.rows)
                {
                    ImGui::TableNextRow();
                    for(size_t ci = 0; ci < row.size() && ci < sec.columns.size(); ci++)
                    {
                        ImGui::TableSetColumnIndex((int)(ci));
                        ImGui::TextWrapped("%s",row[ci].c_str());
                    }
                }
                ImGui::EndTable();
            }
            ImGui::PopID();
        }

        //examples
        if(!p->examples.empty())
        {
            FHUI::SectionHeader(p->examples.size() == 1? "Example" : "Examples");
            for(size_t xi = 0; xi < p->examples.size(); xi++)
            {
                const FHDocExample & x = p->examples[xi];
                ImGui::PushID((int)(xi) + 2000);
                if(!x.title.empty())
                {
                    ImGui::PushFont(FHUI::Font(FHUI::FontBold));
                    ImGui::TextUnformatted(x.title.c_str());
                    ImGui::PopFont();
                }
                if(!x.text.empty()) ImGui::TextColored(c.text_secondary,"%s",x.text.c_str());
                FHUI::BeginCard("##code");
                ImGui::PushFont(FHUI::Font(FHUI::FontMono));
                ImGui::TextUnformatted(x.code.c_str());
                ImGui::PopFont();
                FHUI::EndCard();
                if(FHUI::SecondaryButton(ICON_LC_COPY "  Copy"))
                {
                    ImGui::SetClipboardText(x.code.c_str());
                    Message("Copied","The example is on the clipboard",0);
                }
                if(x.language == "script")
                {
                    ImGui::SameLine();
                    if(FHUI::SecondaryButton(ICON_LC_FILE_CODE "  Open in the editor"))
                    {
                        std::string code = x.code;
                        if(code.find("void main()") == std::string::npos)
                        {
                            //(as the body of main, indented)
                            std::string body;
                            std::stringstream ss(code);
                            std::string line;
                            while(std::getline(ss,line)) body += "    " + line + "\n";
                            code = "void main()\n{\n" + body + "}\n";
                        }
                        m_Tab = "Script";
                        m_ShowEditor = true;
                        OpenScript("",code);
                        m_ShowDocs = false;
                    }
                }
                ImGui::Spacing();
                ImGui::PopID();
            }
        }

        //related pages and literature
        if(!p->see_also.empty())
        {
            FHUI::SectionHeader("See also");
            for(size_t i = 0; i < p->see_also.size(); i++)
            {
                const std::string & k = p->see_also[i];
                const FHDocPage * o = FHDocsDB::Get().Find(k);
                std::string label = o != nullptr? o->title : (k.rfind("topic:",0) == 0? k.substr(6) : k);
                if(i > 0 && ImGui::GetContentRegionAvail().x > ImGui::CalcTextSize(label.c_str()).x + 40.0f * s) ImGui::SameLine();
                ImGui::PushID((int)(i) + 3000);
                if(FHUI::SecondaryButton(label.c_str()))
                {
                    OpenDoc(k);
                }
                ImGui::PopID();
            }
        }
        if(!p->links.empty())
        {
            FHUI::SectionHeader("Literature and links");
            for(size_t i = 0; i < p->links.size(); i++)
            {
                const FHDocLink & l = p->links[i];
                ImGui::PushID((int)(i) + 4000);
                if(l.url.empty())
                {
                    ImGui::BulletText("%s",l.title.c_str());
                }else
                {
                    ImGui::Bullet();
                    ImGui::SameLine();
                    ImGui::PushStyleColor(ImGuiCol_Text,c.accent);
                    ImGui::TextWrapped("%s",l.title.c_str());
                    ImGui::PopStyleColor();
                    if(ImGui::IsItemHovered())
                    {
                        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
                        FHUI::Tooltip(l.url.c_str());
                    }
                    if(ImGui::IsItemClicked())
                    {
                        FHOpenExternal(l.url);
                    }
                }
                ImGui::PopID();
            }
        }
    }
    ImGui::PopTextWrapPos();
}

void FHShell::DrawDocs()
{
    if(!m_ShowDocs)
    {
        return;
    }
    const FHUI::Palette & c = FHUI::Colors();
    float s = FHUI::Scale();
    ImGuiIO & io = ImGui::GetIO();
    ImGui::SetNextWindowSize(ImVec2(std::min(io.DisplaySize.x * 0.9f,980.0f * s),std::min(io.DisplaySize.y * 0.85f,760.0f * s)),ImGuiCond_Appearing);
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f,io.DisplaySize.y * 0.5f),ImGuiCond_Appearing,ImVec2(0.5f,0.5f));
    ImGui::PushStyleColor(ImGuiCol_WindowBg,c.background);
    bool open = true;
    if(ImGui::Begin(ICON_LC_BOOK_OPEN "  Help###fhdocs",&open,ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings))
    {
        //left: search and the pages
        float lw = 240.0f * s;
        ImGui::BeginChild("##docnav",ImVec2(lw,0),ImGuiChildFlags_Borders);
        FHUI::SearchField("##docsearch",m_DocSearch,"Search the help",-1.0f);
        ImGui::Spacing();
        auto row = [this,&c](const std::string & key, const std::string & label)
        {
            ImGui::PushID(key.c_str());
            if(ImGui::Selectable(label.c_str(),m_DocKey == key))
            {
                OpenDoc(key);
            }
            ImGui::PopID();
        };
        if(!m_DocSearch.empty())
        {
            std::vector<const FHDocPage *> hits = FHDocsDB::Get().Search(m_DocSearch);
            //functions without a page, by name
            std::vector<std::string> fnames;
            std::shared_ptr<ScriptEngine> engine = GetorInitGlobalScriptEngine();
            std::string q = m_DocSearch;
            std::transform(q.begin(),q.end(),q.begin(),[](unsigned char ch){ return (char)(std::tolower(ch)); });
            if(engine && q.size() >= 2)
            {
                std::set<std::string> seen;
                for(ScriptFunctionInfo & fi : engine->GetGlobalFunctionList())
                {
                    if(fi.Function == nullptr) continue;
                    std::string n = fi.Function->GetName();
                    std::string l = n;
                    std::transform(l.begin(),l.end(),l.begin(),[](unsigned char ch){ return (char)(std::tolower(ch)); });
                    if(!n.empty() && n[0] != '_' && l.find(q) != std::string::npos && FHDocsDB::Get().Find(n) == nullptr && seen.insert(n).second)
                    {
                        fnames.push_back(n);
                        if(fnames.size() >= 60) break;
                    }
                }
            }
            if(hits.empty() && fnames.empty())
            {
                ImGui::TextColored(c.text_secondary,"Nothing found");
            }
            for(const FHDocPage * p : hits) row(p->key,p->title);
            if(!fnames.empty())
            {
                ImGui::TextColored(c.text_disabled,"Functions");
                for(const std::string & n : fnames) row(n,n);
            }
        }else
        {
            struct Group { const char * kind; const char * label; };
            for(const Group & g : {Group{"topic","Guides"},Group{"hazard","Hazards"},Group{"function","Functions"},Group{"type","Types"},Group{"tool","Tools"}})
            {
                std::vector<const FHDocPage *> pages = FHDocsDB::Get().Pages(g.kind);
                if(pages.empty()) continue;
                ImGui::TextColored(c.text_disabled,"%s",g.label);
                if(std::string(g.kind) == "topic")
                {
                    //getting started first
                    std::stable_sort(pages.begin(),pages.end(),[](const FHDocPage * a, const FHDocPage * b){ return (a->key == "topic:getting-started") > (b->key == "topic:getting-started"); });
                }
                for(const FHDocPage * p : pages) row(p->key,p->title);
                ImGui::Spacing();
            }
            ImGui::TextColored(c.text_disabled,"Every function: the Reference panel");
        }
        if(!FHDocsDB::Get().Errors().empty())
        {
            ImGui::Spacing();
            ImGui::TextColored(c.warning,"%s  %d help file(s) could not be read",ICON_LC_TRIANGLE_ALERT,(int)(FHDocsDB::Get().Errors().size()));
            if(ImGui::IsItemHovered())
            {
                std::string t;
                for(const std::string & e : FHDocsDB::Get().Errors()) t += e + "\n";
                FHUI::Tooltip(t.c_str());
            }
        }
        ImGui::EndChild();
        ImGui::SameLine();

        //right: the page
        ImGui::BeginChild("##docpage",ImVec2(0,0),ImGuiChildFlags_None);
        if(!m_DocBack.empty())
        {
            if(FHUI::IconButton(ICON_LC_ARROW_LEFT,"Back"))
            {
                m_DocKey = m_DocBack.back();
                m_DocBack.pop_back();
                m_DocScrollTop = true;
            }
            ImGui::SameLine();
        }
        if(FHUI::IconButton(ICON_LC_HOUSE,"Getting started"))
        {
            OpenDoc("topic:getting-started");
        }
        ImGui::Separator();
        ImGui::BeginChild("##docbody");
        if(m_DocScrollTop)
        {
            ImGui::SetScrollY(0.0f);
            m_DocScrollTop = false;
        }
        DrawDocPage(m_DocKey);
        ImGui::EndChild();
        ImGui::EndChild();
    }
    ImGui::End();
    ImGui::PopStyleColor();
    if(!open || ImGui::IsKeyPressed(ImGuiKey_Escape,false) && ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows))
    {
        m_ShowDocs = false;
    }
}

// --- issues ------------------------------------------------------------------------------------------------------------

void FHShell::DrawIssues()
{
    if(!m_ShowIssues)
    {
        return;
    }
    const FHUI::Palette & c = FHUI::Colors();
    float s = FHUI::Scale();
    ImGuiIO & io = ImGui::GetIO();
    ImGui::SetNextWindowSize(ImVec2(std::min(io.DisplaySize.x * 0.9f,760.0f * s),std::min(io.DisplaySize.y * 0.8f,560.0f * s)),ImGuiCond_Appearing);
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f,io.DisplaySize.y * 0.5f),ImGuiCond_Appearing,ImVec2(0.5f,0.5f));
    bool open = true;
    if(ImGui::Begin(ICON_LC_TRIANGLE_ALERT "  Issues###fhissues",&open,ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings))
    {
        std::vector<FHIssue> list = FHIssues::Get().List();
        ImGui::TextColored(c.text_secondary,"Errors and warnings of this session. Copy report puts them on the clipboard with the version and system, for a report to the developers.");
        if(FHUI::PrimaryButton(ICON_LC_COPY "  Copy report"))
        {
            ImGui::SetClipboardText(FHIssues::Get().Report(FHVersionText()).c_str());
            Message("Copied","The report is on the clipboard",0);
        }
        ImGui::SameLine();
        if(FHUI::SecondaryButton(ICON_LC_SAVE "  Save report"))
        {
            std::string path = (std::filesystem::path(getExecutableDirectory()) / "issues_report.txt").string();
            std::ofstream f(path);
            if(f)
            {
                f << FHIssues::Get().Report(FHVersionText());
                f.close();
                Message("Report saved",path,1);
                FHOpenExternal(std::filesystem::path(path).parent_path().string());
            }else
            {
                Message("Not saved","The folder of the program is not writable: use Copy report",2);
            }
        }
        ImGui::SameLine();
        if(FHUI::SecondaryButton(ICON_LC_TRASH_2 "  Clear"))
        {
            FHIssues::Get().Clear();
        }
        ImGui::SameLine();
        if(FHUI::SecondaryButton(ICON_LC_CIRCLE_HELP "  Help"))
        {
            OpenDoc("topic:troubleshooting");
        }
        ImGui::Separator();
        ImGui::BeginChild("##issuelist");
        if(list.empty())
        {
            ImGui::TextColored(c.text_secondary,"%s  No problems so far.",ICON_LC_CIRCLE_CHECK);
        }
        ImGui::PushTextWrapPos(0);
        for(int i = (int)(list.size()) - 1; i >= 0; i--)
        {
            const FHIssue & is = list[(size_t)(i)];
            ImGui::PushID(i);
            ImVec4 col = is.level >= 2? c.error : c.warning;
            char t[16];
            std::tm tmv{};
#ifdef _WIN32
            localtime_s(&tmv,&is.time);
#else
            localtime_r(&is.time,&tmv);
#endif
            std::strftime(t,sizeof(t),"%H:%M:%S",&tmv);
            ImGui::TextColored(col,"%s",is.level >= 3? ICON_LC_BOMB : (is.level == 2? ICON_LC_CIRCLE_X : ICON_LC_TRIANGLE_ALERT));
            ImGui::SameLine();
            ImGui::PushFont(FHUI::Font(FHUI::FontBold));
            ImGui::TextUnformatted(is.title.c_str());
            ImGui::PopFont();
            ImGui::TextColored(c.text_disabled,"%s  %s%s",t,is.source.c_str(),is.count > 1? ("  (" + std::to_string(is.count) + " times)").c_str() : "");
            if(!is.detail.empty())
            {
                ImGui::TextColored(c.text_secondary,"%s",is.detail.c_str());
            }
            if(!is.file.empty())
            {
                if(FHUI::SecondaryButton(ICON_LC_FILE_TEXT "  Open"))
                {
                    FHOpenExternal(is.file);
                }
                ImGui::SameLine();
                if(FHUI::SecondaryButton(ICON_LC_FOLDER_OPEN "  Folder"))
                {
                    FHOpenExternal(std::filesystem::path(is.file).parent_path().string());
                }
            }
            ImGui::Separator();
            ImGui::PopID();
        }
        ImGui::PopTextWrapPos();
        ImGui::EndChild();
        FHIssues::Get().MarkSeen();
    }
    ImGui::End();
    if(!open)
    {
        m_ShowIssues = false;
    }
}

// the crash reports of earlier sessions that were not shown yet
void FHShell::CheckCrashReports()
{
    std::error_code ec;
    std::vector<std::filesystem::path> dirs = {std::filesystem::path(getExecutableDirectory()),std::filesystem::temp_directory_path(ec)};
    std::string last = GeneralSettingsManager::getInstance().getSetting<std::string>("LastCrashReport","");
    std::string newest;
    std::filesystem::path newest_path;
    for(const std::filesystem::path & d : dirs)
    {
        if(d.empty() || !std::filesystem::is_directory(d,ec)) continue;
        for(const auto & f : std::filesystem::directory_iterator(d,ec))
        {
            std::string n = f.path().filename().string();
            if(n.rfind("crash_fh_",0) == 0 && f.path().extension() == ".txt" && n > last && n > newest)
            {
                newest = n;
                newest_path = f.path();
            }
        }
    }
    if(newest.empty())
    {
        return;
    }
    GeneralSettingsManager::getInstance().setSetting<std::string>("LastCrashReport",newest);
    std::string first;
    {
        std::ifstream in(newest_path);
        std::string line;
        int n = 0;
        while(std::getline(in,line) && n < 8)
        {
            if(!line.empty()) { first += line + "\n"; n++; }
        }
    }
    FHReportIssue(3,"crash","FastHazard closed unexpectedly the last time","The report has the place in the program where it happened. Please send it with what you were doing.\n" + first,newest_path.string());
    m_SuppressIssue = true;
    Message("FastHazard closed unexpectedly last time","The report is in Issues (status bar)",2);
    m_SuppressIssue = false;
}

// an exception while drawing: reported once in a while, the interface goes on
void FHShell::ReportFrameError(const std::string & what)
{
    FHReportIssue(2,"interface","A part of the interface failed: " + what,"The interface recovered and goes on; the window or panel may be incomplete in this frame.");
    double now = ImGui::GetCurrentContext() != nullptr? ImGui::GetTime() : 0.0;
    if(now - m_LastFrameErrorTime > 10.0)
    {
        m_LastFrameErrorTime = now;
        m_SuppressIssue = true;
        Message("Something went wrong",what + " (see Issues)",2);
        m_SuppressIssue = false;
    }
}

// an error of something the user did (a command of the interface) as a dialog in view, not only in the console
void FHShell::DrawErrorPopup()
{
    if(!m_PopupOpen)
    {
        for(const FHIssue & i : FHIssues::Get().List())
        {
            if(i.seq > m_PopupSeq && i.level >= 2 && i.source == "ui")
            {
                m_PopupTitle = i.title.rfind("Failed: ",0) == 0? "That did not work" : i.title;
                m_PopupDetail = i.detail.empty()? i.title : i.detail;
                m_PopupOpen = true;
            }
            m_PopupSeq = std::max(m_PopupSeq,i.seq);
        }
        if(m_PopupOpen)
        {
            ImGui::OpenPopup("##fherror");
        }
    }
    if(!m_PopupOpen)
    {
        return;
    }
    const FHUI::Palette & c = FHUI::Colors();
    float s = FHUI::Scale();
    ImGuiIO & io = ImGui::GetIO();
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f,io.DisplaySize.y * 0.4f),ImGuiCond_Appearing,ImVec2(0.5f,0.5f));
    ImGui::SetNextWindowSize(ImVec2(std::min(io.DisplaySize.x * 0.9f,520.0f * s),0));
    if(ImGui::BeginPopupModal("##fherror",nullptr,ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize))
    {
        ImGui::TextColored(c.error,"%s",ICON_LC_CIRCLE_X);
        ImGui::SameLine();
        ImGui::PushFont(FHUI::Font(FHUI::FontBold));
        ImGui::TextUnformatted(m_PopupTitle.c_str());
        ImGui::PopFont();
        ImGui::Spacing();
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + 490.0f * s);
        //(the lines of the script error without the place in the script)
        std::string text;
        std::stringstream ss(m_PopupDetail);
        std::string line;
        while(std::getline(ss,line))
        {
            if(line.find("in void main()") != std::string::npos) continue;
            text += line + "\n";
        }
        ImGui::TextUnformatted(text.c_str());
        ImGui::PopTextWrapPos();
        ImGui::Spacing();
        std::string low = m_PopupTitle + " " + m_PopupDetail;
        std::transform(low.begin(),low.end(),low.begin(),[](unsigned char ch){ return (char)(std::tolower(ch)); });
        bool access = low.find("sign in") != std::string::npos || low.find("api key") != std::string::npos || low.find("signed in") != std::string::npos || low.find("account") != std::string::npos;
        if(access)
        {
            if(FHUI::PrimaryButton(ICON_LC_LOG_IN "  Sign in"))
            {
                ShowDrawer(Drawer::Account);
                m_PopupOpen = false;
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
        }
        if(FHUI::SecondaryButton(ICON_LC_COPY "  Copy"))
        {
            ImGui::SetClipboardText((m_PopupTitle + "\n" + m_PopupDetail).c_str());
        }
        ImGui::SameLine();
        if(FHUI::SecondaryButton(ICON_LC_TRIANGLE_ALERT "  Issues"))
        {
            m_ShowIssues = true;
            m_PopupOpen = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if((access? FHUI::SecondaryButton("Close") : FHUI::PrimaryButton("Close")) || ImGui::IsKeyPressed(ImGuiKey_Escape,false) || ImGui::IsKeyPressed(ImGuiKey_Enter,false))
        {
            m_PopupOpen = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }else
    {
        m_PopupOpen = false;
    }
}
