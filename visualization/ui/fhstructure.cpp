// The structure explorer of data files (FHShell::OpenStructure): the groups, variables, dimensions and attributes of
// NetCDF, HDF5, GRIB and Zarr, the bands of rasters and the layers of vector files (io/datasetstructure.h), read in the
// background; a variable opens as a map from here.
#include "../../common/defines.h"
#include "fhshell.h"
#include "fhui.h"
#include "../windowmanager.h"
#include "../uicommands.h"
#include "../../io/datasetstructure.h"
#include "../../common/threading/background.h"
#include "imgui.h"
#include "misc/cpp/imgui_stdlib.h"
#include <filesystem>
#include <mutex>

struct FHStructureState
{
    std::mutex mutex;
    bool done = false;
    DSNode root;
    std::string error;
};

void FHShell::OpenStructure(const std::string & path)
{
    m_StructPath = path;
    m_StructOpen = true;
    m_StructSel.clear();
    m_StructFilter.clear();
    std::shared_ptr<FHStructureState> st = std::make_shared<FHStructureState>();
    m_Struct = st;
    FHRunInBackground([st, path]()
    {
        std::string err;
        DSNode n;
        try
        {
            n = DatasetStructure(path,err);
        }catch(const std::exception & e)
        {
            err = e.what();
        }
        std::lock_guard<std::mutex> lock(st->mutex);
        st->root = std::move(n);
        st->error = err;
        st->done = true;
    },"reading the structure of a file");
}

namespace
{

const char * KindIcon(const std::string & k)
{
    if(k == "group") return ICON_LC_FOLDER;
    if(k == "array") return ICON_LC_GRID_3X3;
    if(k == "band") return ICON_LC_LAYERS;
    if(k == "layer") return ICON_LC_SHAPES;
    if(k == "subdataset") return ICON_LC_DATABASE;
    return ICON_LC_FILE;
}

std::string DimsText(const DSNode & n)
{
    std::string r;
    for(size_t i = 0; i < n.dims.size(); i++) r += (i? " x " : "") + n.dims[i].name + " " + std::to_string(n.dims[i].size);
    return r;
}

std::string CountText(unsigned long long n)
{
    char b[64];
    if(n >= 1000000000ULL) std::snprintf(b,sizeof(b),"%.1f billion",n / 1e9);
    else if(n >= 1000000ULL) std::snprintf(b,sizeof(b),"%.1f million",n / 1e6);
    else std::snprintf(b,sizeof(b),"%llu",n);
    return b;
}

bool Matches(const DSNode & n, const std::string & q)
{
    if(q.empty()) return true;
    auto low = [](std::string s) { std::transform(s.begin(),s.end(),s.begin(),::tolower); return s; };
    std::string l = low(n.name + " " + n.full_name + " " + n.unit);
    for(const DSAttribute & a : n.attributes) l += " " + low(a.name) + " " + low(a.value);
    if(l.find(low(q)) != std::string::npos) return true;
    for(const DSNode & c : n.children) if(Matches(c,q)) return true;
    return false;
}

const DSNode * Find(const DSNode & n, const std::string & id)
{
    if(n.kind + ":" + n.full_name == id) return &n;
    for(const DSNode & c : n.children) if(const DSNode * f = Find(c,id)) return f;
    return nullptr;
}

}

void FHShell::DrawStructureTree(const DSNode & n, int depth)
{
    if(!Matches(n,m_StructFilter)) return;
    const FHUI::Palette & c = FHUI::Colors();
    std::string id = n.kind + ":" + n.full_name;
    bool leaf = n.children.empty();
    ImGuiTreeNodeFlags fl = ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_OpenOnDoubleClick;
    if(leaf) fl |= ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen;
    if(depth < 2 || !m_StructFilter.empty()) fl |= ImGuiTreeNodeFlags_DefaultOpen;
    if(m_StructSel == id) fl |= ImGuiTreeNodeFlags_Selected;
    std::string label = std::string(KindIcon(n.kind)) + "  " + (n.kind == "file"? std::filesystem::path(n.name).filename().string() : n.name);
    bool open = ImGui::TreeNodeEx(id.c_str(),fl,"%s",label.c_str());
    if(ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen()) m_StructSel = id;
    //(the dimensions and type after the name, dimmed)
    std::string extra = DimsText(n);
    if(!n.type.empty()) extra += (extra.empty()? "" : "  ") + n.type;
    if(!extra.empty())
    {
        ImGui::SameLine();
        ImGui::TextColored(c.text_disabled,"%s",extra.c_str());
    }
    if(open && !leaf)
    {
        for(const DSNode & ch : n.children) DrawStructureTree(ch,depth + 1);
        ImGui::TreePop();
    }
}

void FHShell::DrawStructure()
{
    if(!m_StructOpen) return;
    const FHUI::Palette & c = FHUI::Colors();
    float s = FHUI::Scale();
    float mw = m_MapMax.x - m_MapMin.x, mh = m_MapMax.y - m_MapMin.y;
    ImVec2 center((m_MapMin.x + m_MapMax.x) * 0.5f,(m_MapMin.y + m_MapMax.y) * 0.5f);
    ImGui::SetNextWindowPos(center,ImGuiCond_Appearing,ImVec2(0.5f,0.5f));
    ImGui::SetNextWindowSize(ImVec2(std::min(mw * 0.8f,1100.0f * s),std::min(mh * 0.8f,760.0f * s)),ImGuiCond_Appearing);
    std::string title = ICON_LC_LIST_TREE "  " + std::filesystem::path(m_StructPath).filename().string() + "###structure";
    if(!ImGui::Begin(title.c_str(),&m_StructOpen,ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings))
    {
        ImGui::End();
        return;
    }
    std::shared_ptr<FHStructureState> st = m_Struct;
    if(!st)
    {
        ImGui::End();
        return;
    }
    std::lock_guard<std::mutex> lock(st->mutex);
    if(!st->done)
    {
        FHUI::Spinner(8.0f * s);
        ImGui::SameLine();
        FHUI::TextSecondary("Reading the structure of %s...",m_StructPath.c_str());
        ImGui::End();
        return;
    }
    if(!st->error.empty())
    {
        ImGui::PushTextWrapPos(0);
        ImGui::TextColored(c.error,"%s",st->error.c_str());
        ImGui::PopTextWrapPos();
        ImGui::End();
        return;
    }
    const DSNode & root = st->root;
    //the header: the file, its format and size
    std::error_code ec;
    unsigned long long bytes = std::filesystem::is_regular_file(m_StructPath,ec)? (unsigned long long)(std::filesystem::file_size(m_StructPath,ec)) : 0ULL;
    FHUI::TextSecondary("%s  ·  %s%s",root.type.c_str(),m_StructPath.c_str(),bytes > 0? ("  ·  " + std::to_string(bytes / 1048576ULL) + " MB").c_str() : "");
    ImGui::SetNextItemWidth(260.0f * s);
    ImGui::InputTextWithHint("##sf",ICON_LC_SEARCH "  Find a variable, dimension or attribute",&m_StructFilter);
    ImGui::Separator();
    float left = std::max(240.0f * s,ImGui::GetContentRegionAvail().x * 0.42f);
    ImGui::BeginChild("##stree",ImVec2(left,0),ImGuiChildFlags_ResizeX);
    DrawStructureTree(root,0);
    ImGui::EndChild();
    ImGui::SameLine();
    ImGui::BeginChild("##sdetail",ImVec2(0,0));
    const DSNode * sel = m_StructSel.empty()? &root : Find(root,m_StructSel);
    if(sel == nullptr) sel = &root;
    {
        const DSNode & n = *sel;
        ImGui::PushFont(FHUI::Font(FHUI::FontTitle));
        ImGui::TextUnformatted((std::string(KindIcon(n.kind)) + "  " + (n.kind == "file"? std::filesystem::path(n.name).filename().string() : n.name)).c_str());
        ImGui::PopFont();
        FHUI::TextSecondary("%s%s",n.kind.c_str(),n.full_name.empty() || n.full_name == n.name? "" : ("  ·  " + n.full_name).c_str());
        ImGui::Spacing();
        //the facts in a table
        if(ImGui::BeginTable("##facts",2,ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_RowBg))
        {
            auto row = [&](const char * k, const std::string & v)
            {
                if(v.empty()) return;
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::TextColored(c.text_secondary,"%s",k);
                ImGui::TableNextColumn();
                ImGui::PushTextWrapPos(0);
                ImGui::TextUnformatted(v.c_str());
                ImGui::PopTextWrapPos();
            };
            row(n.kind == "layer"? "Geometry" : "Type",n.type);
            row("Shape",DimsText(n));
            row(n.kind == "layer"? "Features" : "Values",n.count > 0? CountText(n.count) : std::string());
            row("Unit",n.unit);
            row("Missing value",n.nodata);
            row("Coordinate system",n.crs);
            ImGui::EndTable();
        }
        //what can be done with it
        if(!n.open_as.empty())
        {
            ImGui::Spacing();
            if(FHUI::PrimaryButton(ICON_LC_MAP "  Open as a map"))
            {
                m_Window->Command("OpenFile(" + ScriptQuote(n.open_as) + ")");
            }
            ImGui::SameLine();
            if(FHUI::SecondaryButton(ICON_LC_CODE "  As script"))
            {
                OpenScript("","// " + n.name + " of " + std::filesystem::path(m_StructPath).filename().string() + "\nMap m = LoadMap(" + ScriptQuote(n.open_as) + ");\n");
            }
            ImGui::SameLine();
            if(FHUI::SecondaryButton(ICON_LC_COPY "  Copy the name")) ImGui::SetClipboardText(n.open_as.c_str());
        }
        //the dimensions
        if(!n.dims.empty())
        {
            ImGui::Spacing();
            FHUI::SectionHeader("Dimensions");
            if(ImGui::BeginTable("##dims",4,ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH))
            {
                ImGui::TableSetupColumn("Name");
                ImGui::TableSetupColumn("Size");
                ImGui::TableSetupColumn("Kind");
                ImGui::TableSetupColumn("Coordinates",ImGuiTableColumnFlags_WidthStretch,3.0f);
                ImGui::TableHeadersRow();
                for(const DSDimension & d : n.dims)
                {
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn(); ImGui::TextUnformatted(d.name.c_str());
                    ImGui::TableNextColumn(); ImGui::Text("%llu",d.size);
                    ImGui::TableNextColumn(); ImGui::TextColored(c.text_secondary,"%s",d.type.c_str());
                    ImGui::TableNextColumn(); ImGui::PushTextWrapPos(0); ImGui::TextUnformatted(d.range.c_str()); ImGui::PopTextWrapPos();
                }
                ImGui::EndTable();
            }
        }
        //the attributes (the fields of a layer)
        if(!n.attributes.empty())
        {
            ImGui::Spacing();
            FHUI::SectionHeader(n.kind == "layer"? "Fields" : "Attributes");
            if(ImGui::BeginTable("##attrs",2,ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH))
            {
                for(const DSAttribute & a : n.attributes)
                {
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn();
                    ImGui::TextColored(c.text_secondary,"%s",a.name.c_str());
                    ImGui::TableNextColumn();
                    ImGui::PushTextWrapPos(0);
                    ImGui::TextUnformatted(a.value.c_str());
                    ImGui::PopTextWrapPos();
                    if(ImGui::IsItemHovered())
                    {
                        FHUI::Tooltip("Click to copy");
                        if(ImGui::IsItemClicked()) ImGui::SetClipboardText(a.value.c_str());
                    }
                }
                ImGui::EndTable();
            }
        }
        //what is in a group or the file
        if(!n.children.empty())
        {
            ImGui::Spacing();
            size_t arrays = 0, groups = 0, other = 0;
            for(const DSNode & ch : n.children) { if(ch.kind == "array") arrays++; else if(ch.kind == "group") groups++; else other++; }
            FHUI::TextSecondary("%zu variables, %zu groups, %zu other items: pick one on the left",arrays,groups,other);
        }
    }
    ImGui::EndChild();
    ImGui::End();
}
