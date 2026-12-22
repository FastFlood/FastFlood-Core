#include "../../common/defines.h"

#if FF_HAS_VISUAL

// Settings > General: the files of the settings folder that can be edited, the color scales (a list with an editor of
// their stops and colors) and the catalog of downloadable models (its links).

#include "fhui.h"
#include "fhgradients.h"
#include "../fhonnx.h"
#include "../../util/platform/openexternal.h"
#include "misc/cpp/imgui_stdlib.h"
#include "fhi18n.h"
#include "../../util/platform/generalsettingsmanager.h"

// the layout for small windows and phones, and touch screens
void FHLayoutSettingsUI()
{
    float s = FHUI::Scale();
    auto choice = [&](const char * label, const char * key, const std::vector<std::pair<const char *,const char *>> & opts, const char * tip)
    {
        std::string cur = GeneralSettingsManager::getInstance().getSetting<std::string>(key,"auto");
        std::string name = cur;
        for(const auto & o : opts) if(cur == o.first) name = fhi18n::Text(o.second);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(fhi18n::Tr(label));
        ImGui::SameLine(150.0f * s);
        ImGui::SetNextItemWidth(170.0f * s);
        ImGui::PushID(key);
        if(ImGui::BeginCombo("##c",name.c_str()))
        {
            for(const auto & o : opts) if(ImGui::Selectable(fhi18n::Text(o.second).c_str(),cur == o.first)) GeneralSettingsManager::getInstance().setSetting<std::string>(key,o.first);
            ImGui::EndCombo();
        }
        ImGui::PopID();
        if(ImGui::IsItemHovered()) FHUI::Tooltip(tip);
    };
    choice("Layout","InterfaceLayout",{{"auto","Automatic"},{"full","Full"},{"compact","Compact"}},
           "Compact: a ribbon of icons without names and smaller bars; on a narrow window the panels open as a sheet below the map. Automatic: compact on small windows and phones.");
    choice("Touch","InterfaceTouch",{{"auto","Automatic"},{"on","On"},{"off","Off"}},
           "Larger targets for fingers, and a drag over a list scrolls it. Automatic: on touch screens in the browser.");
}

// the language of the interface
void FHLanguageSettingsUI()
{
    float s = FHUI::Scale();
    FHUI::SectionHeader("Language");
    const std::string & cur = fhi18n::Current();
    std::string name = cur;
    for(const fhi18n::Language & l : fhi18n::Languages()) if(cur == l.code) name = l.name;
    ImGui::SetNextItemWidth(220.0f * s);
    if(ImGui::BeginCombo("##lang",name.c_str()))
    {
        for(const fhi18n::Language & l : fhi18n::Languages())
        {
            if(ImGui::Selectable(l.name,cur == l.code)) fhi18n::Set(l.code);
        }
        ImGui::EndCombo();
    }
    ImGui::PushTextWrapPos(0);
    FHUI::TextSecondary("The main items of the interface. A file translations/<code>.json in the settings folder adds or changes translations.");
    ImGui::PopTextWrapPos();
    FHLayoutSettingsUI();
}

void FHDataFilesSettingsUI()
{
    float s = FHUI::Scale();
    const FHUI::Palette & c = FHUI::Colors();
    //the color scales
    if(FHUI::BeginSection("##setColorscales",ICON_LC_PALETTE,"Color scales",nullptr,false))
    {
    static std::string sel;
    static FHGradientPreset edit;
    static bool dirty = false;
    const std::vector<FHGradientPreset> & all = FHGradients();
    if(!FHGradientsStore().error.empty())
    {
        ImGui::PushTextWrapPos(0);
        ImGui::TextColored(c.warning,"%s",FHGradientsStore().error.c_str());
        ImGui::PopTextWrapPos();
    }
    ImGui::SetNextItemWidth(-1);
    if(ImGui::BeginCombo("##scales",sel.empty()? "Choose a scale to edit" : sel.c_str()))
    {
        for(const FHGradientPreset & g : all)
        {
            if(ImGui::Selectable(g.name.c_str(),g.name == sel)) { sel = g.name; edit = g; dirty = false; }
        }
        ImGui::EndCombo();
    }
    if(!sel.empty())
    {
        ImGui::PushID("scale");
        ImGui::SetNextItemWidth(180.0f * s);
        if(ImGui::InputText("Name",&edit.name)) dirty = true;
        ImGui::SetNextItemWidth(80.0f * s);
        if(ImGui::InputText("Unit",&edit.unit)) dirty = true;
        ImGui::SameLine();
        if(ImGui::Checkbox("Stops are values",&edit.absolute)) dirty = true;
        if(ImGui::IsItemHovered()) FHUI::ShowTooltip("On: the stops are values of the map (in the unit), so the colors mean the same on every map. Off: 0 to 1 over the range of the map.");
        int del = -1;
        for(size_t i = 0; i < edit.stops.size() && i < edit.colors.size(); i++)
        {
            ImGui::PushID((int)(i));
            float v = (float)(edit.stops[i]);
            ImGui::SetNextItemWidth(90.0f * s);
            if(ImGui::DragFloat("##v",&v,edit.absolute? 0.1f : 0.005f)) { edit.stops[i] = v; dirty = true; }
            ImGui::SameLine();
            ColorF cf = FHParseColor(edit.colors[i]);
            float col[4] = {cf.r,cf.g,cf.b,cf.a};
            if(ImGui::ColorEdit4("##c",col,ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_AlphaBar))
            {
                char b[64];
                std::snprintf(b,sizeof(b),"rgba(%d,%d,%d,%.3f)",(int)(col[0] * 255.0f + 0.5f),(int)(col[1] * 255.0f + 0.5f),(int)(col[2] * 255.0f + 0.5f),col[3]);
                edit.colors[i] = b;
                dirty = true;
            }
            ImGui::SameLine();
            ImGui::BeginDisabled(edit.stops.size() <= 2);
            if(ImGui::SmallButton(ICON_LC_X)) del = (int)(i);
            ImGui::EndDisabled();
            ImGui::PopID();
        }
        if(del >= 0) { edit.stops.erase(edit.stops.begin() + del); edit.colors.erase(edit.colors.begin() + del); dirty = true; }
        if(ImGui::SmallButton(ICON_LC_PLUS " Stop") && !edit.stops.empty())
        {
            edit.stops.push_back(edit.stops.back() + (edit.absolute? 1.0 : 0.0));
            edit.colors.push_back(edit.colors.back());
            dirty = true;
        }
        // the stops in order
        float w = (ImGui::GetContentRegionAvail().x - 2.0f * ImGui::GetStyle().ItemSpacing.x) / 3.0f;
        ImGui::BeginDisabled(!dirty);
        if(FHUI::PrimaryButton("Save",ImVec2(w,0)))
        {
            std::vector<size_t> o(edit.stops.size());
            for(size_t i = 0; i < o.size(); i++) o[i] = i;
            std::stable_sort(o.begin(),o.end(),[&](size_t a, size_t b) { return edit.stops[a] < edit.stops[b]; });
            FHGradientPreset q = edit;
            for(size_t i = 0; i < o.size(); i++) { q.stops[i] = edit.stops[o[i]]; q.colors[i] = edit.colors[o[i]]; }
            if(q.name != sel) FHRemoveGradient(sel);
            FHSetGradient(q);
            sel = q.name; edit = q; dirty = false;
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        bool builtin = false;
        for(const FHGradientPreset & b : FHBuiltinGradients()) builtin = builtin || b.name == sel;
        ImGui::BeginDisabled(!builtin);
        if(FHUI::SecondaryButton("As in the program",ImVec2(w,0))) { FHRestoreGradients(sel); for(const FHGradientPreset & g : FHGradients()) if(g.name == sel) edit = g; dirty = false; }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if(FHUI::SecondaryButton(ICON_LC_TRASH_2 " Remove",ImVec2(w,0))) { FHRemoveGradient(sel); sel.clear(); dirty = false; }
        ImGui::PopID();
    }
    {
        float w = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
        if(FHUI::SecondaryButton(ICON_LC_FILE_JSON " Open the file",ImVec2(w,0))) { FHGradients(); FHOpenExternal(FHGradientsFile().string()); }
        ImGui::SameLine();
        if(FHUI::SecondaryButton("Reload",ImVec2(w,0))) { FHLoadGradients(); sel.clear(); }
        if(ImGui::IsItemHovered()) FHUI::ShowTooltip("Read the file again after editing it outside the program");
        if(ImGui::SmallButton("All scales as in the program")) { FHRestoreGradients(); sel.clear(); }
    }
        FHUI::EndSection();
    }
    //the catalog of models
    if(FHUI::BeginSection("##setModels",ICON_LC_BRAIN,"Machine learning models",nullptr,false))
    {
    ImGui::PushTextWrapPos(0);
    FHUI::TextSecondary("The links of the open machine learning models (super resolution, segmentation, detection) are in a file you can edit when a link breaks or to add models; delete it to get the one of the program back.");
    ImGui::PopTextWrapPos();
    {
        std::string f = fhonnx::UserCatalogFile().string();
        FHUI::TextSecondary("%s",f.c_str());
        float w = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
        if(FHUI::SecondaryButton(ICON_LC_FILE_JSON " Open the file",ImVec2(w,0))) FHOpenExternal(f);
        ImGui::SameLine();
        if(FHUI::SecondaryButton("As in the program",ImVec2(w,0)))
        {
            std::ofstream o(fhutf8::U8Path(f),std::ios::binary);
            o << FHDefaultModelCatalog();
        }
        std::string err;
        std::vector<fhonnx::Entry> cat = fhonnx::Catalog(&err);
        if(!err.empty()) { ImGui::PushTextWrapPos(0); ImGui::TextColored(c.warning,"%s",err.c_str()); ImGui::PopTextWrapPos(); }
        else FHUI::TextSecondary("%d models",(int)(cat.size()));
    }
        FHUI::EndSection();
    }
}

#endif
