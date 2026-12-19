// The menu next to an input of a form: a map from the data of FastFlood for the area of the form (elevation, land use,
// Manning, infiltration, soil moisture, the climate extremes), the selected map shown or filled with a value; for a number
// the values of that data over the area, or its value for a return period. The data comes from the tool FastFloodData
// (fhmodeldatatools.cpp) with the data key of the account: the loads ask to sign in first.
#include "../../common/defines.h"

#if FF_HAS_VISUAL

#include "fhpanelsshared.h"
#include "../fhmodeldatatools.h"
#include "../fhdatatoken.h"

namespace
{
using fhmdt::Layer;

enum class FHAssistKind { None, Map, Number, Both };

// what kind of input a parameter is: a map (a data field of maps, or a raster file to read), a number the data can
// give, or both (an option that takes a value or a map, as -man)
FHAssistKind FHAssistKindOf(const ToolParam & p, std::vector<std::pair<const Layer *,int>> & fits)
{
    fits.clear();
    for(const Layer & l : fhmdt::Layers())
    {
        int f = fhmdt::LayerFit(l,p.name,p.label,p.description);
        if(f > 0) fits.push_back({&l,f});
    }
    std::stable_sort(fits.begin(),fits.end(),[](const auto & a, const auto & b) { return a.second > b.second; });
    // (a file: only one a data of FastFlood fits, the programs take many other files)
    const bool map = (p.type == ParamType::Data && (p.data_type == "Map" || p.data_type == "GeoMapf")) ||
                     (p.type == ParamType::File && p.file_filter.find("tif") != std::string::npos && !fits.empty());
    const bool value_or_map = p.type == ParamType::File && (p.description.find("as a value") != std::string::npos || p.description.find("value or") != std::string::npos);
    const bool number = (p.type == ParamType::Number || p.type == ParamType::Integer || value_or_map) && !fits.empty();
    if(map && number) return FHAssistKind::Both;
    if(map) return FHAssistKind::Map;
    if(number) return FHAssistKind::Number;
    return FHAssistKind::None;
}

std::string FHAssistNumber(double v)
{
    char b[32];
    std::snprintf(b,sizeof(b),"%.4g",v);
    return b;
}
}

float FHShell::InputAssistWidth(const ToolParam & p)
{
    std::vector<std::pair<const Layer *,int>> fits;
    return FHAssistKindOf(p,fits) == FHAssistKind::None? 0.0f : ImGui::GetFrameHeight() + 6.0f * FHUI::Scale();
}

bool FHShell::DrawInputAssist(const ToolParam & p, FormField & f)
{
    std::vector<std::pair<const Layer *,int>> fits;
    FHAssistKind kind = FHAssistKindOf(p,fits);
    if(kind == FHAssistKind::None || !m_Form) return false;
    const float s = FHUI::Scale();
    const FHUI::Palette & c = FHUI::Colors();
    const std::string key = m_Form->tool.id + "/" + p.name;
    bool changed = false;
    InputAssist * job = nullptr;
    {
        auto it = m_InputAssist.find(key);
        if(it != m_InputAssist.end()) job = &it->second;
    }
    const bool maps = kind == FHAssistKind::Map || kind == FHAssistKind::Both;
    const bool numbers = kind == FHAssistKind::Number || kind == FHAssistKind::Both;

    // a load that finished: the map into the field, the values for the menu (opened to show them)
    bool open_now = false;
    if(job != nullptr && job->run && job->run->State() != ToolRunState::Running)
    {
        std::shared_ptr<ToolRun> run = job->run;
        job->run.reset();
        if(run->State() != ToolRunState::Done)
        {
            job->error = run->ctx && !run->ctx->error.empty()? run->ctx->error : std::string("The data could not be loaded");
        }else if(run->ctx)
        {
            const fhmdt::Layer * l = fhmdt::FindLayer(job->layer);
            std::istringstream is(run->ctx->result_text);
            double v[6];
            int n = 0;
            while(n < 6 && (is >> v[n])) n++;
            if(n == 6) { std::copy(v,v + 6,job->stats); job->has_stats = true; open_now = !job->set_value && !job->fill; }
            if(job->set_value && n >= 1)
            {
                // a value of a return period: the mean over the area (the sea level: the value of the coast)
                f.text = FHAssistNumber(v[0]);
                f.set = true;
                changed = true;
            }
            std::shared_ptr<DataItem> out;
            for(const auto & o : run->ctx->Outputs()) if(o && o->Kind() == DataKind::Raster) out = o;
            if(job->fill && out)
            {
                if(p.type == ParamType::Data)
                {
                    f.text = out->Name();
                }else if(GeoMapf * m = out->As<GeoMapf>())
                {
                    // a file input (the hazard models): the map as a file in the folder of the inputs
                    std::error_code ec;
                    std::filesystem::path dir = fhutf8::U8Path(CLIRunRoot()) / "inputs";
                    std::filesystem::create_directories(dir,ec);
                    std::string stem = (l != nullptr? l->id : std::string("data")) + "_" + std::to_string(run->id);
                    std::string path = fhutf8::PathText(dir / (stem + ".tif"));
                    if(writeRaster(*m,path) >= 0) f.text = path;
                    else job->error = "The map could not be written to " + path;
                }
                f.set = !f.text.empty();
                changed = true;
            }
        }
    }
    const bool busy = job != nullptr && job->run != nullptr;

    float bs = ImGui::GetFrameHeight();
    ImGui::SameLine(0,6.0f * s);
    ImGui::PushID("assist");
    if(FHUI::IconButton(busy? ICON_LC_LOADER : ICON_LC_CHEVRON_DOWN,busy? "Loading the data of FastFlood for the area" :
                        (maps? "Load data for the area, show or fill this map" : "The values of the area, or of a return period"),false,bs))
    {
        ImGui::OpenPopup("##assist");
    }
    if(open_now) ImGui::OpenPopup("##assist");

    // the area: the area of the form, else the map view
    auto area = [&](BoundingBox & b) -> bool
    {
        for(const auto & kv : m_Form->fields) if(kv.second.has_region) { b = kv.second.region; return true; }
        return m_Window->GetViewRegionWGS84(b);
    };
    // the return period of the form (a field named after it), else 100 years
    auto form_rp = [&]() -> double
    {
        for(const ToolParam & q : m_Form->tool.params)
        {
            if(q.name.find("return") == std::string::npos) continue;
            auto fit = m_Form->fields.find(q.name);
            std::string t = fit != m_Form->fields.end() && !fit->second.text.empty()? fit->second.text : q.default_value;
            try { double v = std::stod(t); if(v >= 1.0) return v; } catch(...) {}
        }
        return 100.0;
    };
    // the elevation of the form (another map field with an elevation), for maps on its grid
    auto form_dem = [&]() -> std::shared_ptr<DataItem>
    {
        const Layer * el = fhmdt::FindLayer("elevation");
        for(const ToolParam & q : m_Form->tool.params)
        {
            if(q.name == p.name || q.type != ParamType::Data || fhmdt::LayerFit(*el,q.name,q.label,q.description) == 0) continue;
            auto fit = m_Form->fields.find(q.name);
            if(fit != m_Form->fields.end() && !fit->second.text.empty()) if(auto d = GetDataCatalog().Find(fit->second.text)) return d;
        }
        return nullptr;
    };
    auto start = [&](const Layer & l, bool fill, double rp, bool set_value)
    {
        BoundingBox b;
        InputAssist & a = m_InputAssist[key];
        a = InputAssist();
        a.layer = l.id;
        a.fill = fill;
        a.return_period = rp;
        a.set_value = set_value;
        if(!area(b)) { a.error = "No area: draw one in the form, or show it on the map"; return; }
        auto ctx = std::make_shared<ToolContext>();
        ctx->args.Set("area",b);
        ctx->args.Set("layer",l.id);
        ctx->args.Set("return_period",rp);
        ctx->args.Set("grid",std::string(fill? "elevation" : "coarse"));
        if(fill && l.id != "elevation") if(auto d = form_dem()) ctx->args.Set("dem",d);
        // the values only: nothing in the data
        ctx->add_to_catalog = fill && p.type == ParamType::Data;
        a.run = GetToolRunManager().Start("FastFloodData",ctx);
        if(!a.run) a.error = "The data could not be loaded";
    };

    const bool signed_in = !FHDataToken().empty();
    ImGui::SetNextWindowSizeConstraints(ImVec2(260.0f * s,0.0f),ImVec2(420.0f * s,FLT_MAX));
    if(ImGui::BeginPopup("##assist"))
    {
        if(!signed_in)
        {
            ImGui::TextColored(c.text_secondary,"%s  Sign in to load the data of FastFlood",ICON_LC_LOG_IN);
            ImGui::Separator();
        }
        ImGui::BeginDisabled(!signed_in || busy);
        if(maps)
        {
            ImGui::TextColored(c.text_secondary,"Load for the area");
            // the data that fits this input first
            std::vector<const Layer *> order;
            for(const auto & ft : fits) if(ft.first->map) order.push_back(ft.first);
            const size_t fitting = order.size();
            for(const Layer & l : fhmdt::Layers()) if(l.map && std::find(order.begin(),order.end(),&l) == order.end()) order.push_back(&l);
            for(size_t k = 0; k < order.size(); k++)
            {
                const Layer & l = *order[k];
                if(k == fitting && fitting > 0) ImGui::Separator();
                std::string label = std::string(ICON_LC_DOWNLOAD) + "  FastFlood " + l.label + (l.return_period? " (" + FHAssistNumber(form_rp()) + " years)" : "");
                if(ImGui::Selectable(label.c_str(),false)) start(l,true,form_rp(),false);
                if(k < fitting) { ImGui::SameLine(); ImGui::TextColored(c.accent,"%s",ICON_LC_CHECK); }
            }
        }
        if(numbers)
        {
            if(maps) ImGui::Separator();
            for(const auto & ft : fits)
            {
                const Layer & l = *ft.first;
                if(!l.map)
                {
                    std::string label = std::string(ICON_LC_CALENDAR_CLOCK) + "  " + l.label + " of " + FHAssistNumber(form_rp()) + " years";
                    if(ImGui::Selectable(label.c_str(),false)) start(l,false,form_rp(),true);
                    continue;
                }
                std::string label = std::string(ICON_LC_CHART_COLUMN) + "  Values of the " + l.label + " over the area";
                if(ImGui::Selectable(label.c_str(),false)) start(l,false,form_rp(),false);
                if(l.return_period)
                {
                    label = std::string(ICON_LC_CALENDAR_CLOCK) + "  Use the " + l.label + " of " + FHAssistNumber(form_rp()) + " years";
                    if(ImGui::Selectable(label.c_str(),false)) start(l,false,form_rp(),true);
                }
                break;   // the best fit only: one kind of number per input
            }
        }
        ImGui::EndDisabled();
        // the selected map: shown, or filled with one value
        if(maps && !f.text.empty())
        {
            ImGui::Separator();
            std::shared_ptr<DataItem> sel = p.type == ParamType::Data? GetDataCatalog().Find(f.text) : nullptr;
            if(ImGui::Selectable(ICON_LC_EYE "  Show the selected map"))
            {
                if(sel) m_Window->ShowData(sel,true);
                else m_Window->Command("DataLoad(" + ScriptQuote(f.text) + ")");
            }
            GeoMapf * m = sel? sel->As<GeoMapf>() : nullptr;
            if(m != nullptr)
            {
                ImGui::AlignTextToFramePadding();
                ImGui::TextUnformatted(ICON_LC_PAINT_BUCKET "  Fill with");
                ImGui::SameLine();
                ImGui::SetNextItemWidth(80.0f * s);
                ImGui::InputText("##fillv",&m_InputAssistFill,ImGuiInputTextFlags_CharsScientific);
                ImGui::SameLine();
                if(ImGui::SmallButton("Fill"))
                {
                    try
                    {
                        float v = std::stof(m_InputAssistFill);
                        GeoMapf * filled = m->GetCopy();
                        for(int r = 0; r < filled->nrRows(); r++) for(int cc = 0; cc < filled->nrCols(); cc++)
                        {
                            if(!pcr::isMV(filled->data[r][cc])) filled->data[r][cc] = v;
                        }
                        std::string name = f.text + " = " + m_InputAssistFill;
                        auto nk = DataTypeNameKind<GeoMapf>();
                        auto item = std::make_shared<TypedDataItem<GeoMapf>>(DataHolder<GeoMapf>(filled),nk.first,nk.second);
                        item->SetName(name);
                        item->SetDescription(f.text + " with every cell " + m_InputAssistFill);
                        GetDataCatalog().Add(item);
                        f.text = item->Name();
                        f.set = true;
                        changed = true;
                        ImGui::CloseCurrentPopup();
                    }catch(...) {}
                }
                FHUI::Tooltip("A copy of the selected map with this value in every cell that has one (the same grid), for this input");
            }
        }
        // the values of the area of the last load
        if(job != nullptr && job->has_stats)
        {
            ImGui::Separator();
            const Layer * l = fhmdt::FindLayer(job->layer);
            ImGui::TextColored(c.text_secondary,"%s over the area%s",l != nullptr? l->label.c_str() : "Values",
                               l != nullptr && !l->unit.empty()? (" (" + l->unit + ")").c_str() : "");
            const char * names[6] = {"Mean","Lowest","10 %","Median","90 %","Highest"};
            const bool can_use = p.type != ParamType::Data;
            for(int k = 0; k < 6; k++)
            {
                ImGui::PushID(k);
                std::string v = FHAssistNumber(job->stats[k]);
                ImGui::TextUnformatted(names[k]);
                ImGui::SameLine(90.0f * s);
                ImGui::TextUnformatted(v.c_str());
                if(can_use)
                {
                    ImGui::SameLine(170.0f * s);
                    if(ImGui::SmallButton("Use"))
                    {
                        f.text = v;
                        f.set = true;
                        changed = true;
                        ImGui::CloseCurrentPopup();
                    }
                }
                ImGui::PopID();
            }
        }
        ImGui::EndPopup();
    }
    ImGui::PopID();
    // under the field: what is loading, or why it failed
    if(job != nullptr && job->run)
    {
        const Layer * l = fhmdt::FindLayer(job->layer);
        ImGui::TextColored(c.text_secondary,"%s  Loading %s for the area...",ICON_LC_LOADER,l != nullptr? l->label.c_str() : "data");
    }else if(job != nullptr && !job->error.empty())
    {
        ImGui::TextColored(c.error,"%s  %s",ICON_LC_CIRCLE_ALERT,job->error.c_str());
        if(ImGui::IsItemClicked()) job->error.clear();
    }
    return changed;
}

#endif // FF_HAS_VISUAL
