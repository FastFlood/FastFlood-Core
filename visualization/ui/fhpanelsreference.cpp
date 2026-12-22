// The panels of the interface: the reference of the functions, the autocomplete, the script editor and the debugger
// (see fhpanelsshared.h).
#include "../../common/defines.h"

#if FF_HAS_VISUAL

#include "fhpanelsshared.h"
#include "../fhscripttrust.h"

// --- reference ----------------------------------------------------------------------------------------------------------


static std::string FHFunctionGroup(const std::string & name, asIScriptFunction * f)
{
    const UIScriptFunctionDoc * d = UIScriptDocFor(name);
    if(d != nullptr)
    {
        return d->category.substr(0,d->category.find('/')) == "Interface"? "Interface" : d->category;
    }
    const ToolInfo * t = GetToolRegistry().Find(name);
    if(t != nullptr)
    {
        return "Tools: " + t->category.substr(0,t->category.find('/'));
    }
    //by the types it works with
    std::vector<std::string> types;
    int rt = f->GetReturnTypeId();
    asIScriptEngine * e = f->GetEngine();
    auto type_name = [e](int id) -> std::string
    {
        asITypeInfo * ti = e->GetTypeInfoById(id);
        return ti == nullptr? std::string() : std::string(ti->GetName());
    };
    types.push_back(type_name(rt));
    for(asUINT i = 0; i < f->GetParamCount(); i++)
    {
        int id = 0;
        f->GetParam(i,&id);
        types.push_back(type_name(id));
    }
    for(const std::string & t : types)
    {
        if(t == "Map") return "Rasters";
        if(t == "Shapes" || t == "Shape" || t == "Feature" || t == "Layer") return "Vectors";
        if(t == "Table") return "Tables";
        if(t == "Region" || t == "GeoProjection" || t == "Projection") return "Geography";
    }
    std::string l = FHLower(name);
    if(l.rfind("data",0) == 0) return "Data";
    if(l.rfind("tool",0) == 0 || l.rfind("run",0) == 0) return "Tools";
    if(l.find("file") != std::string::npos || l.find("dir") != std::string::npos || l.find("path") != std::string::npos) return "Files";
    if(l.find("print") != std::string::npos || l.find("log") != std::string::npos) return "Output";
    for(const char * m : {"sin","cos","tan","sqrt","pow","log","exp","abs","floor","ceil","min","max","random","round"})
    {
        if(l == m || l.rfind(m,0) == 0)
        {
            return "Math";
        }
    }
    return "General";
}

const std::vector<FHRefFunction> & FHFunctions()
{
    static std::vector<FHRefFunction> list;
    static size_t tools_version = (size_t)(-1);
    if(!list.empty() && tools_version == GetToolRegistry().Version())
    {
        return list;
    }
    list.clear();
    tools_version = GetToolRegistry().Version();
    std::shared_ptr<ScriptEngine> engine = GetorInitGlobalScriptEngine();
    if(!engine)
    {
        return list;
    }
    std::set<std::string> seen;
    for(ScriptFunctionInfo & fi : engine->GetGlobalFunctionList())
    {
        if(fi.Function == nullptr)
        {
            continue;
        }
        FHRefFunction r;
        r.name = fi.Function->GetName();
        if(r.name.empty() || r.name[0] == '_')
        {
            continue;
        }
        r.decl = fi.Function->GetDeclaration(true,false,true);
        if(!seen.insert(r.decl).second)
        {
            continue;
        }
        r.description = fi.Description;
        const UIScriptFunctionDoc * d = UIScriptDocFor(r.name);
        if(r.description.empty() && d != nullptr)
        {
            r.description = d->description;
        }
        const ToolInfo * t = GetToolRegistry().Find(r.name);
        if(r.description.empty() && t != nullptr)
        {
            r.description = t->description;
        }
        r.group = FHFunctionGroup(r.name,fi.Function);
        for(asUINT i = 0; i < fi.Function->GetParamCount(); i++)
        {
            int tid = 0;
            const char * pname = nullptr;
            fi.Function->GetParam(i,&tid,nullptr,&pname);
            std::string pn = pname == nullptr? std::string() : std::string(pname);
            if(pn.empty() && i < fi.Parameters.size())
            {
                pn = fi.Parameters[i];
            }
            r.param_names.push_back(pn.empty()? "arg" + std::to_string(i + 1) : pn);
            r.param_types.push_back(engine->GetTypeDeclaration(tid,true));
            std::string pd = i < fi.ParameterDescription.size()? fi.ParameterDescription[i] : std::string();
            if(pd.empty() && t != nullptr)
            {
                const ToolParam * tp = t->Param(pn);
                if(tp != nullptr)
                {
                    pd = tp->description;
                }
            }
            r.param_desc.push_back(pd);
        }
        r.returns = fi.ReturnDescription;
        list.push_back(r);
    }
    std::sort(list.begin(),list.end(),[](const FHRefFunction & a, const FHRefFunction & b){ return a.group == b.group? a.name < b.name : a.group < b.group; });
    return list;
}

const std::vector<FHRefType> & FHTypes()
{
    static std::vector<FHRefType> list;
    if(!list.empty())
    {
        return list;
    }
    std::shared_ptr<ScriptEngine> engine = GetorInitGlobalScriptEngine();
    if(!engine)
    {
        return list;
    }
    std::map<std::string,FHRefType> types;
    for(const std::string & n : engine->GetObjectNameList())
    {
        if(n.empty() || n[0] == '_')
        {
            continue;
        }
        types[n].name = n;
    }
    for(ScriptFunctionInfo & fi : engine->GetMemberFunctionList())
    {
        if(fi.Function == nullptr || types.count(fi.ObjectName) == 0)
        {
            continue;
        }
        std::string n = fi.Function->GetName();
        if(n.rfind("op",0) == 0 && n.size() > 2 && std::isupper((unsigned char)n[2]))
        {
            continue;
        }
        types[fi.ObjectName].methods.push_back(fi.Function->GetDeclaration(true,false,true));
    }
    for(const DataTypeInfo & t : DataTypeRegistry::Get().All())
    {
        auto it = types.find(t.name);
        if(it != types.end())
        {
            it->second.description = std::string("Data of kind ") + DataKindName(t.kind) + ", can be kept in the catalog, shown on the map and saved.";
        }
    }
    for(auto & t : types)
    {
        list.push_back(t.second);
    }
    //the data types first
    std::stable_sort(list.begin(),list.end(),[](const FHRefType & a, const FHRefType & b){ return !a.description.empty() && b.description.empty(); });
    return list;
}

// suggestions: functions of the library (with their declaration), types and keywords that start with what is typed
void FHAutoComplete(TextEditor::AutoCompleteState & st)
{
    st.suggestions.clear();
    st.labels.clear();
    std::string term = FHLower(st.searchTerm);
    if(term.size() < 2)
    {
        return;
    }
    std::vector<std::pair<std::string,std::string>> found;
    std::set<std::string> seen;
    auto add = [&](const std::string & name, const std::string & label)
    {
        if(seen.insert(name).second)
        {
            found.push_back({name,label});
        }
    };
    for(const FHRefFunction & f : FHFunctions())
    {
        if(FHLower(f.name).rfind(term,0) == 0)
        {
            add(f.name,f.decl);
        }
    }
    for(const FHRefType & t : FHTypes())
    {
        if(FHLower(t.name).rfind(term,0) == 0)
        {
            add(t.name,t.name + "  (type)");
        }
    }
    static const char * keywords[] = {"void","int","uint","int64","uint64","float","double","bool","string","array","dictionary","if","else","for","while","do","return","break","continue","const","true","false","null","class","switch","case","default","auto","funcdef","import","namespace","enum","in","out","inout"};
    for(const char * k : keywords)
    {
        std::string ks = k;
        if(ks.rfind(term,0) == 0 && ks != term)
        {
            add(ks,ks + "  (keyword)");
        }
    }
    //shorter names first, then alphabetical
    std::stable_sort(found.begin(),found.end(),[](const auto & a, const auto & b){ return a.first.size() == b.first.size()? a.first < b.first : a.first.size() < b.first.size(); });
    //the files of the working folder (maps, vectors, tables): their names are values in scripts
    {
        static std::vector<std::string> s_Files;
        static std::string s_FilesDir;
        static double s_FilesAt = -1e9;
        std::string wd = GetUIScriptHost().get_working_dir? GetUIScriptHost().get_working_dir() : std::string();
        double now = ImGui::GetTime();
        if(wd != s_FilesDir || now - s_FilesAt > 3.0)
        {
            s_FilesDir = wd;
            s_FilesAt = now;
            s_Files.clear();
            std::set<std::string> exts;
            for(const std::string & e : GetMapExtensions()) exts.insert(FHLower(e));
            for(const std::string & e : GetShapeExtensions()) exts.insert(FHLower(e));
            for(const std::string & e : GetTableExtensions()) exts.insert(FHLower(e));
            std::error_code ec;
            if(!wd.empty())
            {
                size_t n = 0;
                for(const auto & de : std::filesystem::directory_iterator(wd,std::filesystem::directory_options::skip_permission_denied,ec))
                {
                    if(++n > 5000) break;
                    if(de.is_regular_file(ec) && exts.count(FHLower(de.path().extension().string())) > 0)
                    {
                        s_Files.push_back(de.path().filename().string());
                    }
                }
                std::sort(s_Files.begin(),s_Files.end());
            }
        }
        std::vector<std::pair<std::string,std::string>> files;
        for(const std::string & f : s_Files)
        {
            if(FHLower(f).rfind(term,0) == 0 && files.size() < 12)
            {
                // names with spaces or other signs can not be values: those are given as text
                bool plain = true;
                for(char ch : f) plain = plain && (std::isalnum((unsigned char)(ch)) || ch == '_' || ch == '.');
                files.push_back({plain? f : "\"" + f + "\"",f + "  (file)"});
            }
        }
        found.insert(found.begin(),files.begin(),files.end());
    }
    for(size_t i = 0; i < found.size() && i < 40; i++)
    {
        st.suggestions.push_back(found[i].first);
        std::string l = found[i].second;
        if(l.size() > 58)
        {
            l = l.substr(0,55) + "...";
        }
        st.labels.push_back(l);
    }
}

void FHShell::DrawReference()
{
    const FHUI::Palette & c = FHUI::Colors();
    float s = FHUI::Scale();
    if(!BeginDrawer("Reference",ICON_LC_BOOK_OPEN))
    {
        EndDrawer();
        return;
    }
    int kind = m_RefKind == "types"? 1 : (m_RefKind == "tools"? 2 : 0);
    int k = FHSegmented("##refkind",{"Functions","Types","Tools"},kind);
    if(k >= 0 && k != kind)
    {
        m_RefKind = k == 1? "types" : (k == 2? "tools" : "functions");
        m_RefDetail.clear();
    }
    ImGui::Spacing();

    //details of one entry
    if(!m_RefDetail.empty())
    {
        if(ImGui::Button(ICON_LC_ARROW_LEFT "  Back"))
        {
            m_RefDetail.clear();
            EndDrawer();
            return;
        }
        ImGui::Spacing();
        ImGui::BeginChild("##refdetail");
        ImGui::PushTextWrapPos(0);
        if(m_RefKind == "functions")
        {
            for(const FHRefFunction & f : FHFunctions())
            {
                if(f.decl != m_RefDetail)
                {
                    continue;
                }
                ImGui::PushFont(FHUI::Font(FHUI::FontTitle));
                ImGui::TextUnformatted(f.name.c_str());
                ImGui::PopFont();
                FHUI::Badge(f.group.c_str(),c.accent);
                ImGui::Spacing();
                if(!f.description.empty())
                {
                    ImGui::TextUnformatted(f.description.c_str());
                    ImGui::Spacing();
                }
                FHUI::BeginCard("##decl");
                ImGui::PushFont(FHUI::Font(FHUI::FontMono));
                ImGui::TextUnformatted(f.decl.c_str());
                ImGui::PopFont();
                FHUI::EndCard();
                if(!f.param_names.empty())
                {
                    FHUI::SectionHeader("Parameters");
                    for(size_t i = 0; i < f.param_names.size(); i++)
                    {
                        ImGui::PushFont(FHUI::Font(FHUI::FontBold));
                        ImGui::TextUnformatted(f.param_names[i].c_str());
                        ImGui::PopFont();
                        ImGui::SameLine();
                        ImGui::PushFont(FHUI::Font(FHUI::FontMono));
                        ImGui::TextColored(c.text_secondary,"%s",f.param_types[i].c_str());
                        ImGui::PopFont();
                        if(!f.param_desc[i].empty())
                        {
                            ImGui::TextColored(c.text_secondary,"%s",f.param_desc[i].c_str());
                        }
                        ImGui::Spacing();
                    }
                }
                if(!f.returns.empty())
                {
                    FHUI::SectionHeader("Returns");
                    ImGui::TextColored(c.text_secondary,"%s",f.returns.c_str());
                }
                ImGui::Spacing();
                std::string call = f.name + "(";
                for(size_t i = 0; i < f.param_names.size(); i++)
                {
                    call += (i > 0? ", " : "") + f.param_names[i];
                }
                call += ")";
                if(FHUI::SecondaryButton(ICON_LC_COPY "  Copy call"))
                {
                    ImGui::SetClipboardText(call.c_str());
                    Message("Copied",call,0);
                }
                ImGui::SameLine();
                if(FHUI::SecondaryButton(ICON_LC_TERMINAL "  Try in console"))
                {
                    m_ConsoleInput = f.name + "(";
                    ShowDrawer(Drawer::Console);
                }
                ImGui::SameLine();
                if(FHUI::SecondaryButton(ICON_LC_CIRCLE_HELP "  Help page"))
                {
                    OpenDoc(f.name);
                }
                const ToolInfo * t = GetToolRegistry().Find(f.name);
                if(t != nullptr)
                {
                    ImGui::SameLine();
                    if(FHUI::PrimaryButton(ICON_LC_PLAY "  Open tool"))
                    {
                        OpenTool(t->id);
                    }
                }
                break;
            }
        }else if(m_RefKind == "types")
        {
            for(const FHRefType & t : FHTypes())
            {
                if(t.name != m_RefDetail)
                {
                    continue;
                }
                ImGui::PushFont(FHUI::Font(FHUI::FontTitle));
                ImGui::TextUnformatted(t.name.c_str());
                ImGui::PopFont();
                if(!t.description.empty())
                {
                    ImGui::TextColored(c.text_secondary,"%s",t.description.c_str());
                }
                FHUI::SectionHeader(("Methods (" + std::to_string(t.methods.size()) + ")").c_str());
                ImGui::PushFont(FHUI::Font(FHUI::FontMono));
                for(const std::string & m : t.methods)
                {
                    ImGui::TextUnformatted(m.c_str());
                }
                ImGui::PopFont();
                std::vector<const FHRefFunction *> uses;
                for(const FHRefFunction & f : FHFunctions())
                {
                    if(f.decl.find(t.name) != std::string::npos)
                    {
                        uses.push_back(&f);
                    }
                }
                if(!uses.empty())
                {
                    FHUI::SectionHeader(("Functions with " + t.name + " (" + std::to_string(uses.size()) + ")").c_str());
                    for(const FHRefFunction * f : uses)
                    {
                        ImGui::PushID(f->decl.c_str());
                        if(FHUI::ListRow(ICON_LC_SQUARE_FUNCTION,f->name.c_str(),f->group.c_str()))
                        {
                            m_RefKind = "functions";
                            m_RefDetail = f->decl;
                        }
                        ImGui::PopID();
                    }
                }
                break;
            }
        }else
        {
            const ToolInfo * t = GetToolRegistry().Find(m_RefDetail);
            if(t != nullptr)
            {
                ImGui::PushFont(FHUI::Font(FHUI::FontTitle));
                ImGui::TextUnformatted((t->name.empty()? t->id : t->name).c_str());
                ImGui::PopFont();
                FHUI::Badge(t->category.c_str(),c.accent);
                ImGui::Spacing();
                ImGui::TextUnformatted(t->description.c_str());
                FHUI::SectionHeader(("Parameters (" + std::to_string(t->params.size()) + ")").c_str());
                for(const ToolParam & p : t->params)
                {
                    ImGui::PushFont(FHUI::Font(FHUI::FontBold));
                    ImGui::TextUnformatted(p.name.c_str());
                    ImGui::PopFont();
                    ImGui::SameLine();
                    ImGui::TextColored(c.text_disabled,"%s%s%s",ParamTypeName(p.type),p.optional? ", optional" : "",p.default_value.empty()? "" : (", default " + p.default_value).c_str());
                    if(!p.description.empty())
                    {
                        ImGui::TextColored(c.text_secondary,"%s",p.description.c_str());
                    }
                }
                if(!t->outputs.empty())
                {
                    FHUI::SectionHeader("Results");
                    for(const ToolOutputInfo & o : t->outputs)
                    {
                        ImGui::BulletText("%s  (%s)",o.name.c_str(),o.data_type.c_str());
                    }
                }
                ImGui::Spacing();
                if(FHUI::PrimaryButton(ICON_LC_PLAY "  Open tool"))
                {
                    OpenTool(t->id);
                }
            }
        }
        ImGui::PopTextWrapPos();
        ImGui::EndChild();
        EndDrawer();
        return;
    }

    //the list: names only, grouped, details on click
    FHUI::SearchField("##reffind",m_RefSearch,"Search");
    ImGui::Spacing();
    ImGui::BeginChild("##reflist");
    bool searching = !m_RefSearch.empty();
    if(m_RefKind == "functions")
    {
        const std::vector<FHRefFunction> & fns = FHFunctions();
        std::map<std::string,std::vector<const FHRefFunction *>> groups;
        for(const FHRefFunction & f : fns)
        {
            if(FHMatches(f.name + " " + f.group + " " + f.description,m_RefSearch))
            {
                groups[f.group].push_back(&f);
            }
        }
        for(auto & g : groups)
        {
            ImGui::PushID(g.first.c_str());
            std::string head = g.first + "  (" + std::to_string(g.second.size()) + ")";
            if(searching)
            {
                ImGui::SetNextItemOpen(true,ImGuiCond_Always);
            }
            if(ImGui::CollapsingHeader(head.c_str()))
            {
                std::string prev;
                for(const FHRefFunction * f : g.second)
                {
                    ImGui::PushID(f->decl.c_str());
                    //overloads show once in the list
                    if(f->name != prev && FHUI::ListRow(nullptr,f->name.c_str()))
                    {
                        m_RefDetail = f->decl;
                    }
                    if(f->name != prev && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal) && !f->description.empty())
                    {
                        FHUI::ShowTooltip(FHFirstSentence(f->description));
                    }
                    prev = f->name;
                    ImGui::PopID();
                }
            }
            ImGui::PopID();
        }
        if(groups.empty())
        {
            ImGui::TextColored(c.text_secondary,"Nothing found");
        }
    }else if(m_RefKind == "types")
    {
        for(const FHRefType & t : FHTypes())
        {
            if(!FHMatches(t.name,m_RefSearch))
            {
                continue;
            }
            ImGui::PushID(t.name.c_str());
            std::string n = std::to_string(t.methods.size()) + " methods";
            if(FHUI::ListRow(t.description.empty()? ICON_LC_BRACES : ICON_LC_DATABASE,t.name.c_str(),n.c_str()))
            {
                m_RefDetail = t.name;
            }
            ImGui::PopID();
        }
    }else
    {
        std::map<std::string,std::vector<const ToolInfo *>> groups;
        for(const ToolInfo * t : GetToolRegistry().Search(m_RefSearch))
        {
            groups[t->category.substr(0,t->category.find('/'))].push_back(t);
        }
        for(auto & g : groups)
        {
            ImGui::PushID(g.first.c_str());
            std::string head = (g.first.empty()? std::string("Other") : g.first) + "  (" + std::to_string(g.second.size()) + ")";
            if(searching)
            {
                ImGui::SetNextItemOpen(true,ImGuiCond_Always);
            }
            if(ImGui::CollapsingHeader(head.c_str()))
            {
                for(const ToolInfo * t : g.second)
                {
                    ImGui::PushID(t->id.c_str());
                    if(FHUI::ListRow(nullptr,(t->name.empty()? t->id : t->name).c_str()))
                    {
                        m_RefDetail = t->id;
                    }
                    ImGui::PopID();
                }
            }
            ImGui::PopID();
        }
    }
    ImGui::EndChild();
    (void)s;
    EndDrawer();
}


// --- script editor ------------------------------------------------------------------------------------------------------

static bool FHIsIdentChar(char ch)
{
    unsigned char u = (unsigned char)ch;
    return std::isalnum(u) || ch == '_';
}

static bool FHIsIdentifier(const std::string & s)
{
    if(s.empty()) return false;
    unsigned char f = (unsigned char)s[0];
    if(!std::isalpha(f) && s[0] != '_') return false;
    for(char ch : s)
    {
        if(!FHIsIdentChar(ch)) return false;
    }
    return true;
}

static std::string FHSymbolAt(TextEditor & ed, size_t line, size_t col)
{
    if(ed.AnyCursorHasSelection())
    {
        std::string sel = ed.GetSectionText(ed.GetMainCursorSelection());
        if(!sel.empty() && sel.find('\n') == std::string::npos)
        {
            while(!sel.empty() && std::isspace((unsigned char)sel.front())) sel.erase(sel.begin());
            while(!sel.empty() && std::isspace((unsigned char)sel.back())) sel.pop_back();
            if(FHIsIdentifier(sel)) return sel;
        }
    }
    std::string lt = ed.GetLineText(line);
    if(lt.empty()) return "";
    size_t i = std::min(col,lt.size());
    if(i == lt.size() || !FHIsIdentChar(lt[i]))
    {
        if(i > 0 && FHIsIdentChar(lt[i - 1])) i--;
        else return "";
    }
    size_t a = i, b = i + 1;
    while(a > 0 && FHIsIdentChar(lt[a - 1])) a--;
    while(b < lt.size() && FHIsIdentChar(lt[b])) b++;
    std::string w = lt.substr(a,b - a);
    return FHIsIdentifier(w)? w : std::string();
}

void FHShell::OpenDocForSymbol(const std::string & sym)
{
    if(sym.empty()) return;
    std::vector<const FHRefFunction *> matches;
    for(const FHRefFunction & f : FHFunctions())
    {
        if(f.name == sym)
        {
            matches.push_back(&f);
        }
    }
    if(!matches.empty())
    {
        m_RefKind = "functions";
        if(matches.size() == 1)
        {
            m_RefDetail = matches[0]->decl;
            m_RefSearch.clear();
        }else
        {
            m_RefDetail.clear();
            m_RefSearch = sym;
        }
        ShowDrawer(Drawer::Reference);
        return;
    }
    if(GetToolRegistry().Find(sym) != nullptr)
    {
        m_RefKind = "tools";
        m_RefDetail = sym;
        m_RefSearch.clear();
        ShowDrawer(Drawer::Reference);
        return;
    }
    //fall back to searching Reference
    m_RefKind = "functions";
    m_RefDetail.clear();
    m_RefSearch = sym;
    ShowDrawer(Drawer::Reference);
}

void FHShell::GoToDeclaration(const std::string & sym)
{
    if(sym.empty()) return;
    auto check_tab = [&](int ti) -> bool
    {
        TextEditor & ed = *m_EditorTabs[ti].editor;
        size_t nlines = ed.GetLineCount();
        for(size_t li = 0; li < nlines; li++)
        {
            std::string ln = ed.GetLineText(li);
            //skip comments
            size_t fs = ln.find_first_not_of(" \t");
            if(fs == std::string::npos) continue;
            if(ln.compare(fs,2,"//") == 0) continue;

            //look for whole-word occurrence of sym
            size_t pos = 0;
            while((pos = ln.find(sym,pos)) != std::string::npos)
            {
                bool left_ok = (pos == 0) || !FHIsIdentChar(ln[pos - 1]);
                bool right_ok = (pos + sym.size() >= ln.size()) || !FHIsIdentChar(ln[pos + sym.size()]);
                if(left_ok && right_ok)
                {
                    //is this a declaration?
                    //1) class/struct/enum/interface/funcdef <sym>
                    std::string before = ln.substr(fs,pos - fs);
                    while(!before.empty() && std::isspace((unsigned char)before.back())) before.pop_back();
                    bool is_type_decl = false;
                    for(const char * kw : {"class","struct","enum","interface","funcdef"})
                    {
                        size_t kl = std::strlen(kw);
                        if(before.size() >= kl && before.compare(before.size() - kl,kl,kw) == 0 &&
                           (before.size() == kl || !FHIsIdentChar(before[before.size() - kl - 1])))
                        {
                            is_type_decl = true;
                            break;
                        }
                    }
                    //2) function definition: <return_type> <sym>(...)
                    size_t after = pos + sym.size();
                    while(after < ln.size() && std::isspace((unsigned char)ln[after])) after++;
                    bool has_paren = (after < ln.size() && ln[after] == '(');
                    bool has_type_before = !before.empty() && FHIsIdentChar(before.back()) &&
                                           before != "return" && before != "else" && before != "new";
                    bool is_func_decl = has_paren && has_type_before && ln.find(';') == std::string::npos;
                    //3) variable declaration at statement start: <type> <sym> (= | ; | , | [)
                    bool is_var_decl = !has_paren && has_type_before &&
                                       (after >= ln.size() || ln[after] == '=' || ln[after] == ';' || ln[after] == ',' || ln[after] == '[');
                    if(is_type_decl || is_func_decl || is_var_decl)
                    {
                        m_EditorSelect = ti;
                        m_EditorActive = ti;
                        m_ShowEditor = true;
                        TextEditor::DocPos p0(li,pos), p1(li,pos + sym.size());
                        ed.SetCursor(p0);
                        ed.SelectRegion(p0,p1);
                        ed.ScrollToLine(li,TextEditor::Scroll::alignMiddle);
                        ed.SetFocus();
                        return true;
                    }
                }
                pos += sym.size();
            }
        }
        return false;
    };

    if(m_EditorActive >= 0 && m_EditorActive < (int)m_EditorTabs.size() && check_tab(m_EditorActive))
    {
        return;
    }
    for(int ti = 0; ti < (int)m_EditorTabs.size(); ti++)
    {
        if(ti != m_EditorActive && check_tab(ti)) return;
    }
    if(UIScriptDocFor(sym) != nullptr)
    {
        OpenDocForSymbol(sym);
        return;
    }
    Message("Declaration not found","No declaration for '" + sym + "' in open scripts.",0);
}

void FHShell::FindAllUsages(const std::string & sym)
{
    m_UsagesSymbol = sym;
    m_ScriptUsages.clear();
    if(sym.empty()) return;
    for(int ti = 0; ti < (int)m_EditorTabs.size(); ti++)
    {
        TextEditor & ed = *m_EditorTabs[ti].editor;
        size_t nlines = ed.GetLineCount();
        for(size_t li = 0; li < nlines; li++)
        {
            std::string ln = ed.GetLineText(li);
            size_t pos = 0;
            while((pos = ln.find(sym,pos)) != std::string::npos)
            {
                bool left_ok = (pos == 0) || !FHIsIdentChar(ln[pos - 1]);
                bool right_ok = (pos + sym.size() >= ln.size()) || !FHIsIdentChar(ln[pos + sym.size()]);
                if(left_ok && right_ok)
                {
                    size_t fs = ln.find_first_not_of(" \t");
                    std::string prev = fs == std::string::npos? ln : ln.substr(fs);
                    if(prev.size() > 90) prev = prev.substr(0,90) + "...";
                    m_ScriptUsages.push_back({ti,(int)(li + 1),(int)pos,(int)sym.size(),prev});
                }
                pos += sym.size();
            }
        }
    }
}

void FHShell::DrawEditorContextMenu(EditorTab & tab, size_t line, size_t col)
{
    TextEditor & ed = *tab.editor;
    bool has_sel = ed.AnyCursorHasSelection();
    bool ro = ed.IsReadOnlyEnabled();
    std::string sym = FHSymbolAt(ed,line,col);
    bool has_doc = !sym.empty() && (UIScriptDocFor(sym) != nullptr || GetToolRegistry().Find(sym) != nullptr);

    if(ImGui::MenuItem(ICON_LC_SCISSORS "  Cut","Ctrl+X",false,has_sel && !ro)) ed.Cut();
    if(ImGui::MenuItem(ICON_LC_COPY "  Copy","Ctrl+C",false,has_sel)) ed.Copy();
    if(ImGui::MenuItem(ICON_LC_CLIPBOARD_PASTE "  Paste","Ctrl+V",false,!ro)) ed.Paste();
    ImGui::Separator();
    if(ImGui::MenuItem(ICON_LC_UNDO_2 "  Undo","Ctrl+Z",false,ed.CanUndo())) ed.Undo();
    if(ImGui::MenuItem(ICON_LC_REDO_2 "  Redo","Ctrl+Y",false,ed.CanRedo())) ed.Redo();
    if(ImGui::MenuItem("Select All","Ctrl+A")) ed.SelectAll();
    ImGui::Separator();
    if(ImGui::MenuItem(ICON_LC_SEARCH "  Find / Replace...","Ctrl+F")) ed.OpenFindReplaceWindow();

    if(!sym.empty())
    {
        ImGui::Separator();
        std::string doc_lbl = std::string(ICON_LC_BOOK_OPEN "  Open Documentation: ") + sym;
        if(ImGui::MenuItem(doc_lbl.c_str(),nullptr,false,has_doc))
        {
            OpenDocForSymbol(sym);
        }
        std::string decl_lbl = std::string(ICON_LC_CORNER_DOWN_RIGHT "  Go to Declaration: ") + sym;
        if(ImGui::MenuItem(decl_lbl.c_str()))
        {
            GoToDeclaration(sym);
        }
        std::string use_lbl = std::string(ICON_LC_SEARCH "  Find All Usages: ") + sym;
        if(ImGui::MenuItem(use_lbl.c_str()))
        {
            FindAllUsages(sym);
        }
    }
}

void FHShell::ToggleBreakpoint(EditorTab & tab, int line)
{
    if(line < 1)
    {
        return;
    }
    if(tab.breakpoints.count(line) > 0)
    {
        tab.breakpoints.erase(line);
    }else
    {
        tab.breakpoints.insert(line);
    }
    //the script that runs gets them right away
    if(m_ScriptRunEditor == tab.editor.get())
    {
        FHScriptDebugger::Get().SetBreakpoints(tab.breakpoints);
    }
}

void FHShell::DrawDebugControls(float bs)
{
    const FHUI::Palette & c = FHUI::Colors();
    float s = FHUI::Scale();
    FHScriptDebugger & dbg = FHScriptDebugger::Get();
    bool paused = dbg.Paused();
    ImGui::AlignTextToFramePadding();
    if(paused)
    {
        ImGui::TextColored(ImVec4(0.85f,0.6f,0.05f,1.0f),ICON_LC_PAUSE "  Stopped at line %d",dbg.PausedLine());
    }else
    {
        FHUI::Spinner(ImGui::GetFontSize() * 0.35f);
        ImGui::SameLine();
        ImGui::TextColored(c.text_secondary,"Running");
    }
    ImGui::SameLine(0,12.0f * s);
    ImGui::BeginDisabled(!paused);
    if(FHUI::IconButton(ICON_LC_PLAY,"Continue (F5)",false,bs)) dbg.Do(FHScriptDebugger::Command::Continue);
    ImGui::SameLine(0,2.0f * s);
    if(FHUI::IconButton(ICON_LC_REDO_DOT,"Step over (F10): the next line",false,bs)) dbg.Do(FHScriptDebugger::Command::StepOver);
    ImGui::SameLine(0,2.0f * s);
    if(FHUI::IconButton(ICON_LC_ARROW_DOWN_TO_DOT,"Step into (F11): into the function of this line",false,bs)) dbg.Do(FHScriptDebugger::Command::StepInto);
    ImGui::SameLine(0,2.0f * s);
    if(FHUI::IconButton(ICON_LC_ARROW_UP_FROM_DOT,"Step out (Shift+F11): to the end of this function",false,bs)) dbg.Do(FHScriptDebugger::Command::StepOut);
    ImGui::EndDisabled();
    ImGui::SameLine(0,2.0f * s);
    ImGui::BeginDisabled(paused);
    if(FHUI::IconButton(ICON_LC_PAUSE,"Pause: stop at the next line",false,bs)) dbg.Pause();
    ImGui::EndDisabled();
    ImGui::SameLine(0,2.0f * s);
    ImGui::PushStyleColor(ImGuiCol_Text,c.error);
    if(FHUI::IconButton(ICON_LC_SQUARE,"Stop the script (Shift+F5)",false,bs)) dbg.Do(FHScriptDebugger::Command::Stop);
    ImGui::PopStyleColor();
}

void FHShell::DrawDebugPanel(float height)
{
    const FHUI::Palette & c = FHUI::Colors();
    float s = FHUI::Scale();
    FHScriptDebugger & dbg = FHScriptDebugger::Get();
    std::vector<FHDebugFrame> stack = dbg.Stack();
    ImGui::PushStyleColor(ImGuiCol_ChildBg,ImVec4(0.92f,0.70f,0.03f,0.07f));
    ImGui::BeginChild("##debug",ImVec2(m_EditorWidth,height),ImGuiChildFlags_AlwaysUseWindowPadding);
    if(stack.empty())
    {
        ImGui::TextColored(c.text_secondary,"...");
        ImGui::EndChild();
        ImGui::PopStyleColor();
        return;
    }
    m_DebugFrame = std::max(0,std::min((int)(stack.size()) - 1,m_DebugFrame));
    ImGui::PushFont(FHUI::Font(FHUI::FontSmall));
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(c.text_secondary,"Function");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(-1);
    std::string cur = stack[m_DebugFrame].function + "   line " + std::to_string(stack[m_DebugFrame].line);
    if(ImGui::BeginCombo("##frame",cur.c_str()))
    {
        for(size_t i = 0; i < stack.size(); i++)
        {
            std::string l = stack[i].function + "   line " + std::to_string(stack[i].line);
            if(ImGui::Selectable(l.c_str(),(int)(i) == m_DebugFrame))
            {
                m_DebugFrame = (int)(i);
            }
        }
        ImGui::EndCombo();
    }
    FHUI::Tooltip("The functions that were called to get here (the call stack), the first is where it stands");
    const FHDebugFrame & fr = stack[m_DebugFrame];
    if(fr.vars.empty())
    {
        ImGui::TextColored(c.text_secondary,"No variables here yet.");
    }else if(ImGui::BeginTable("##vars",3,ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_ScrollY | ImGuiTableFlags_Resizable,ImVec2(0,ImGui::GetContentRegionAvail().y)))
    {
        ImGui::TableSetupScrollFreeze(0,1);
        ImGui::TableSetupColumn("Variable",ImGuiTableColumnFlags_WidthFixed,110.0f * s);
        ImGui::TableSetupColumn("Type",ImGuiTableColumnFlags_WidthFixed,90.0f * s);
        ImGui::TableSetupColumn("Value",ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableHeadersRow();
        for(size_t i = 0; i < fr.vars.size(); i++)
        {
            const FHDebugVar & v = fr.vars[i];
            ImGui::PushID((int)(i));
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::TextUnformatted(v.name.c_str());
            ImGui::TableSetColumnIndex(1);
            ImGui::TextColored(c.text_secondary,"%s",v.type.c_str());
            ImGui::TableSetColumnIndex(2);
            if(v.map != nullptr && dbg.Paused())
            {
                //a map of the script on the map (a copy, the script stands still)
                if(ImGui::SmallButton(ICON_LC_MAP " Show"))
                {
                    std::shared_ptr<MapRasterLayer> l = std::make_shared<MapRasterLayer>(*v.map);
                    l->SetName("debug: " + v.name);
                    m_Window->AddLayer(l);
                }
                FHUI::Tooltip("A copy of this map on the map");
                ImGui::SameLine();
            }
            ImGui::TextUnformatted(v.value.c_str());
            if(ImGui::IsItemHovered() && v.value.size() > 30)
            {
                FHUI::ShowTooltip(v.value);
            }
            if(ImGui::IsItemClicked(ImGuiMouseButton_Right))
            {
                ImGui::SetClipboardText(v.value.c_str());
            }
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    ImGui::PopFont();
    ImGui::EndChild();
    ImGui::PopStyleColor();
}

void FHShell::DrawEditor()
{
    const FHUI::Palette & c = FHUI::Colors();
    float s = FHUI::Scale();
    ImGuiIO & io = ImGui::GetIO();
    float h = io.DisplaySize.y - m_RibbonHeight - m_StatusHeight;
    m_EditorWidth = m_FullPage? io.DisplaySize.x : std::max(300.0f * s,std::min(m_EditorWidth,io.DisplaySize.x * 0.7f));
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x - m_EditorWidth,m_RibbonHeight));
    ImGui::SetNextWindowSize(ImVec2(m_EditorWidth,h));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(0,0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding,0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize,0.0f);
    ImGui::PushStyleColor(ImGuiCol_WindowBg,c.surface);
    ImGui::Begin("##editor",nullptr,ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(3);
    ImVec2 wp = ImGui::GetWindowPos();
    ImDrawList * dl = ImGui::GetWindowDrawList();
    dl->AddLine(wp,ImVec2(wp.x,wp.y + h),ImGui::ColorConvertFloat4ToU32(c.border));

    //resize from the left edge
    ImGui::SetCursorPos(ImVec2(0,0));
    ImGui::InvisibleButton("##edsize",ImVec2(5.0f * s,h));
    if(ImGui::IsItemHovered() || ImGui::IsItemActive())
    {
        ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
    }
    if(ImGui::IsItemActive())
    {
        m_EditorWidth -= io.MouseDelta.x;
    }

    //header: tabs and buttons
    float bar_h = 40.0f * s;
    float bs = 28.0f * s;
    ImGui::SetCursorPos(ImVec2(10.0f * s,(bar_h - bs) * 0.5f));
    float tabs_w = m_EditorWidth - 4.0f * (bs + 4.0f * s) - 30.0f * s;
    ImGui::BeginChild("##edtabs",ImVec2(tabs_w,bs + 4.0f * s),ImGuiChildFlags_None,ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoBackground);
    int close = -1;
    if(ImGui::BeginTabBar("##tabs",ImGuiTabBarFlags_Reorderable | ImGuiTabBarFlags_FittingPolicyScroll | ImGuiTabBarFlags_NoTooltip))
    {
        for(size_t i = 0; i < m_EditorTabs.size(); i++)
        {
            EditorTab & t = m_EditorTabs[i];
            bool modified = t.editor->GetUndoIndex() != t.saved_undo;
            std::string label = t.title + (modified? " *" : "") + "###tab" + std::to_string((size_t)(t.editor.get()));
            bool open = true;
            ImGuiTabItemFlags flags = (m_EditorSelect == (int)(i)? ImGuiTabItemFlags_SetSelected : 0) | (modified? ImGuiTabItemFlags_UnsavedDocument : 0);
            if(ImGui::BeginTabItem(label.c_str(),&open,flags))
            {
                m_EditorActive = (int)(i);
                ImGui::EndTabItem();
            }
            if(!open)
            {
                close = (int)(i);
            }
        }
        ImGui::EndTabBar();
    }
    m_EditorSelect = -1;
    ImGui::EndChild();
    ImGui::SameLine(m_EditorWidth - 4.0f * (bs + 4.0f * s) - 8.0f * s);
    ImGui::SetCursorPosY((bar_h - bs) * 0.5f);
    ImGui::PushStyleColor(ImGuiCol_Text,c.success);
    bool dbg_paused = FHScriptDebugger::Get().Paused();
    if(FHUI::IconButton(ICON_LC_PLAY,dbg_paused? "Continue (F5)" : "Run (F5); a click left of a line number sets a breakpoint (F9)",false,bs))
    {
        RunActiveScript();
    }
    ImGui::PopStyleColor();
    ImGui::SameLine(0,4.0f * s);
    if(FHUI::IconButton(ICON_LC_SEARCH,"Find and Replace (Ctrl+F)",false,bs))
    {
        if(EditorTab * t = ActiveEditor())
        {
            t->editor->OpenFindReplaceWindow();
        }
    }
    ImGui::SameLine(0,4.0f * s);
    if(FHUI::IconButton(ICON_LC_PLUS,"New script",false,bs))
    {
        OpenScript("");
    }
    ImGui::SameLine(0,4.0f * s);
    if(FHUI::IconButton(ICON_LC_X,"Hide the editor",false,bs))
    {
        m_ShowEditor = false;
    }
    dl->AddLine(ImVec2(wp.x,wp.y + bar_h),ImVec2(wp.x + m_EditorWidth,wp.y + bar_h),ImGui::ColorConvertFloat4ToU32(c.border));

    if(close >= 0)
    {
        m_EditorTabs.erase(m_EditorTabs.begin() + close);
        if(m_EditorActive >= (int)(m_EditorTabs.size()))
        {
            m_EditorActive = (int)(m_EditorTabs.size()) - 1;
        }
    }

    //errors of the last run: marked in the text, listed under it (click to go to the line)
    EditorTab * tab = ActiveEditor();
    std::string run_state;
    if(m_ScriptRun != 0)
    {
        for(const CommandEntry & e : GetCommandLog().Entries())
        {
            if(e.id != m_ScriptRun)
            {
                continue;
            }
            run_state = e.state == 0? "Running" : (e.state == 1? "Done" : "Failed");
            if(e.state != 0 && m_ScriptMarked != e.id)
            {
                m_ScriptMarked = e.id;
                m_ScriptErrors.clear();
                for(const std::string & o : e.output)
                {
                    size_t p = o.find("(line ");
                    if(o.rfind("error",0) != 0 || p == std::string::npos)
                    {
                        continue;
                    }
                    int ln = std::atoi(o.c_str() + p + 6);
                    size_t q = o.find("): ");
                    std::string msg = q == std::string::npos? o : o.substr(q + 3);
                    m_ScriptErrors.push_back({ln,msg});
                    for(EditorTab & et : m_EditorTabs)
                    {
                        if(et.editor.get() == m_ScriptRunEditor && ln > 0)
                        {
                            et.editor->AddMarker((size_t)(ln - 1),IM_COL32(220,38,38,255),IM_COL32(220,38,38,45),msg,msg);
                        }
                    }
                }
            }
        }
    }
    float foot_h = 24.0f * s;
    float wd_h = 24.0f * s;
    float err_h = m_ScriptErrors.empty()? 0.0f : std::min<size_t>(m_ScriptErrors.size(),4) * ImGui::GetTextLineHeightWithSpacing() + 12.0f * s;
    float use_h = m_UsagesSymbol.empty()? 0.0f : (std::min<size_t>(std::max<size_t>(1,m_ScriptUsages.size()),5) + 1) * ImGui::GetTextLineHeightWithSpacing() + 14.0f * s;

    // the working directory of the script, in a bar under the script
    {
        ImGui::PushFont(FHUI::Font(FHUI::FontSmall));
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,ImVec2(6.0f * s,2.0f * s));
        std::string cur_wd = GetUIScriptHost().get_working_dir ? GetUIScriptHost().get_working_dir() : std::string();
        if(!ImGui::IsItemActive() && std::string(m_WorkingDirBuf) != cur_wd)
        {
            snprintf(m_WorkingDirBuf, sizeof(m_WorkingDirBuf), "%s", cur_wd.c_str());
        }
        ImGui::SetCursorPos(ImVec2(8.0f * s, h - foot_h - wd_h + 2.0f * s));
        ImGui::AlignTextToFramePadding();
        ImGui::TextDisabled(ICON_LC_FOLDER " Folder");
        FHUI::Tooltip("The working directory: file names in the script (dem.tif) are in this folder, results are saved here");
        ImGui::SameLine(0, 4.0f * s);
        float btns_w = 64.0f * s;
        ImGui::SetNextItemWidth(std::max(80.0f * s, m_EditorWidth - ImGui::GetCursorPosX() - btns_w - 10.0f * s));
        if(ImGui::InputTextWithHint("##scriptwd", "Optional working directory...", m_WorkingDirBuf, sizeof(m_WorkingDirBuf), ImGuiInputTextFlags_EnterReturnsTrue))
        {
            m_Window->Command("SetScriptWorkingDir(" + ScriptQuote(m_WorkingDirBuf) + ")");
        }
        ImGui::SameLine(0, 4.0f * s);
        if(FHUI::IconButton(ICON_LC_FOLDER_OPEN, "Browse working directory", false, 18.0f * s))
        {
            m_FilePicker.working_dir_hint = cur_wd;
            m_FilePicker.on_reveal = [this](const std::string & p){ m_Window->Command("RevealInExplorer(" + ScriptQuote(p) + ")"); };
            m_FilePicker.on_confirm = [this](const std::string & dir)
            {
                m_Window->Command("SetScriptWorkingDir(" + ScriptQuote(dir) + ")");
            };
            m_FilePicker.OpenPicker(FHFileBrowser::Mode::OpenFolder, "Select Script Working Directory", cur_wd);
        }
        ImGui::SameLine(0, 2.0f * s);
        if(FHUI::IconButton(ICON_LC_ROTATE_CCW, "Reset to default working directory", false, 18.0f * s))
        {
            m_Window->Command("SetScriptWorkingDir(\"\")");
        }
        ImGui::PopStyleVar();
        ImGui::PopFont();
        dl->AddLine(ImVec2(wp.x, wp.y + h - foot_h - wd_h), ImVec2(wp.x + m_EditorWidth, wp.y + h - foot_h - wd_h), ImGui::ColorConvertFloat4ToU32(c.border));
    }

    //the debugger: its buttons while a script of the editor runs, its variables while it stands still
    FHScriptDebugger & dbg = FHScriptDebugger::Get();
    float dbar_h = dbg.Running()? 30.0f * s : 0.0f;
    float dpanel_h = dbg.Paused()? std::min(260.0f * s,(h - bar_h) * 0.4f) : 0.0f;
    if(dbar_h > 0.0f)
    {
        ImGui::SetCursorPos(ImVec2(8.0f * s,bar_h + 3.0f * s));
        DrawDebugControls(24.0f * s);
        dl->AddLine(ImVec2(wp.x,wp.y + bar_h + dbar_h),ImVec2(wp.x + m_EditorWidth,wp.y + bar_h + dbar_h),ImGui::ColorConvertFloat4ToU32(c.border));
    }
    //a script from elsewhere (fhscripttrust.h): a warning above it until it is trusted
    float trust_h = (tab != nullptr && tab->foreign)? ImGui::GetFrameHeight() + 8.0f * s : 0.0f;
    if(trust_h > 0.0f)
    {
        ImVec2 p0(wp.x,wp.y + bar_h + dbar_h);
        ImVec4 wc = c.warning;
        wc.w = 0.14f;
        dl->AddRectFilled(p0,ImVec2(p0.x + m_EditorWidth,p0.y + trust_h),ImGui::ColorConvertFloat4ToU32(wc));
        ImGui::SetCursorPos(ImVec2(8.0f * s,bar_h + dbar_h + 4.0f * s));
        float trust_bw = ImGui::CalcTextSize("Trust this script").x + 20.0f * s;
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(c.warning,ICON_LC_SHIELD_ALERT);
        ImGui::SameLine(0,6.0f * s);
        std::string msg = "From elsewhere: read it before you run it.";
        ImGui::TextUnformatted(msg.c_str());
        if(ImGui::IsItemHovered())
        {
            FHUI::Tooltip(tab->foreign_reason.c_str());
        }
        ImGui::SameLine(std::max(ImGui::GetCursorPosX() + 6.0f * s,m_EditorWidth - trust_bw - 8.0f * s));
        if(FHUI::SecondaryButton("Trust this script",ImVec2(trust_bw,0)))
        {
            fhtrust::Store::Get().Add(tab->editor->GetText(),tab->path);
            tab->foreign = false;
            tab->foreign_reason.clear();
        }
        FHUI::Tooltip("You know where it comes from and read it: trusted on this computer from now on (as it is now), it runs without asking");
    }
    ImGui::SetCursorPos(ImVec2(6.0f * s,bar_h + dbar_h + trust_h + 1.0f));
    if(tab != nullptr)
    {
        ImGui::PushFont(FHUI::Font(FHUI::FontMono));
        tab->editor->Render("##code",ImVec2(m_EditorWidth - 6.0f * s,h - bar_h - dbar_h - trust_h - dpanel_h - wd_h - foot_h - err_h - use_h - 1.0f));
        ImGui::PopFont();
        if(dpanel_h > 0.0f)
        {
            ImGui::SetCursorPos(ImVec2(0,h - foot_h - wd_h - err_h - use_h - dpanel_h));
            DrawDebugPanel(dpanel_h);
        }
        if(!m_UsagesSymbol.empty())
        {
            ImGui::SetCursorPos(ImVec2(0,h - foot_h - wd_h - err_h - use_h));
            ImGui::PushStyleColor(ImGuiCol_ChildBg,ImVec4(c.accent.x,c.accent.y,c.accent.z,0.06f));
            ImGui::BeginChild("##usages",ImVec2(m_EditorWidth,use_h),ImGuiChildFlags_AlwaysUseWindowPadding);
            ImGui::TextColored(c.accent,ICON_LC_SEARCH "  Usages of '%s' (%zu)",m_UsagesSymbol.c_str(),m_ScriptUsages.size());
            ImGui::SameLine(m_EditorWidth - 28.0f * s);
            if(FHUI::IconButton(ICON_LC_X,"Close usages",false,18.0f * s))
            {
                m_UsagesSymbol.clear();
                m_ScriptUsages.clear();
            }
            for(size_t i = 0; i < m_ScriptUsages.size(); i++)
            {
                const ScriptUsage & u = m_ScriptUsages[i];
                ImGui::PushID((int)(i));
                std::string tname = (u.tab >= 0 && u.tab < (int)m_EditorTabs.size())? m_EditorTabs[u.tab].title : "";
                std::string lbl = tname + ":" + std::to_string(u.line) + "  " + u.preview;
                if(ImGui::Selectable(lbl.c_str()) && u.tab >= 0 && u.tab < (int)m_EditorTabs.size())
                {
                    m_EditorSelect = u.tab;
                    m_EditorActive = u.tab;
                    TextEditor & ed = *m_EditorTabs[u.tab].editor;
                    TextEditor::DocPos p0((size_t)(u.line - 1),(size_t)u.col);
                    TextEditor::DocPos p1((size_t)(u.line - 1),(size_t)(u.col + u.len));
                    ed.SetCursor(p0);
                    ed.SelectRegion(p0,p1);
                    ed.ScrollToLine((size_t)(u.line - 1),TextEditor::Scroll::alignMiddle);
                    ed.SetFocus();
                }
                ImGui::PopID();
            }
            ImGui::EndChild();
            ImGui::PopStyleColor();
        }
        if(!m_ScriptErrors.empty())
        {
            ImGui::SetCursorPos(ImVec2(0,h - foot_h - wd_h - err_h));
            ImGui::PushStyleColor(ImGuiCol_ChildBg,ImVec4(c.error.x,c.error.y,c.error.z,0.08f));
            ImGui::BeginChild("##errors",ImVec2(m_EditorWidth,err_h),ImGuiChildFlags_AlwaysUseWindowPadding);
            for(size_t i = 0; i < m_ScriptErrors.size(); i++)
            {
                ImGui::PushID((int)(i));
                std::string t = std::string(ICON_LC_CIRCLE_ALERT) + "  Line " + std::to_string(m_ScriptErrors[i].first) + ":  " + m_ScriptErrors[i].second;
                ImGui::PushStyleColor(ImGuiCol_Text,c.error);
                if(ImGui::Selectable(t.c_str()))
                {
                    tab->editor->SelectLine((size_t)(std::max(0,m_ScriptErrors[i].first - 1)));
                    tab->editor->SetFocus();
                }
                ImGui::PopStyleColor();
                ImGui::PopID();
            }
            ImGui::EndChild();
            ImGui::PopStyleColor();
        }
    }else
    {
        ImGui::SetCursorPos(ImVec2(16.0f * s,bar_h + 16.0f * s));
        ImGui::TextColored(c.text_secondary,"No script open.");
        ImGui::SetCursorPosX(16.0f * s);
        if(FHUI::PrimaryButton(ICON_LC_FILE_PLUS "  New script"))
        {
            OpenScript("");
        }
    }

    //footer
    dl->AddLine(ImVec2(wp.x,wp.y + h - foot_h),ImVec2(wp.x + m_EditorWidth,wp.y + h - foot_h),ImGui::ColorConvertFloat4ToU32(c.border));
    ImGui::SetCursorPos(ImVec2(12.0f * s,h - foot_h + (foot_h - ImGui::GetFontSize() * 0.85f) * 0.5f - 1.0f));
    ImGui::PushFont(FHUI::Font(FHUI::FontSmall));
    ImGui::TextColored(c.text_disabled,"F5 run    Ctrl+S save    Ctrl+Shift+F format    Ctrl+Space complete    %s",tab != nullptr && !tab->path.empty()? tab->path.c_str() : "");
    if(!run_state.empty())
    {
        ImGui::SameLine(m_EditorWidth - ImGui::CalcTextSize(run_state.c_str()).x - 16.0f * s);
        ImGui::TextColored(run_state == "Failed"? c.error : (run_state == "Done"? c.success : c.accent),"%s",run_state.c_str());
    }
    ImGui::PopFont();
    ImGui::End();
}

#endif
