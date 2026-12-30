#include "../../common/defines.h"

#if FF_HAS_VISUAL

/*
 * Scenarios: the finished runs of one model next to each other (a dike or not, 10 or 100 years, now or 2050)
 *  - a scenario is a run; its name is what was different in it, or a name of your own
 *  - one is the baseline, a slider goes along the others; the map shows both with the divider of the comparison
 *    (fhcompareui.cpp), in the same colors
 *  - what it means in numbers: the area, the volume and the largest value, with the change from the baseline
 */

#include "fhpanelsshared.h"
#include "fhchart.h"
#include "../fhcompare.h"
#include "../fhgisutil.h"
#include "../../common/threading/background.h"

#include <atomic>
#include <limits>
#include <set>

namespace
{
// the numbers of a map, made in the background
struct ScenarioNumbers
{
    std::atomic<bool> ready{false};
    double area = 0.0, volume = 0.0, max = 0.0, mean = 0.0;     // m2 and m3 of the cells over the threshold
};

struct Scenario
{
    size_t run = 0;
    std::string name;       // what is different in this run
    std::string layer;      // the map that is compared
};

constexpr double SCENARIO_WET = 0.05;      // m: a cell counts as flooded

// the name of an output without the number that makes it unique: the same map of two runs
std::string MapOfOutput(std::string n)
{
    while(!n.empty() && (std::isdigit((unsigned char)(n.back())) || n.back() == ' ' || n.back() == '(' || n.back() == ')' || n.back() == '_')) n.pop_back();
    return n;
}

bool IsDepth(const std::string & map)
{
    std::string n = FHLower(map);
    for(const char * w : {"depth","water height","inundation","flood"}) if(n.find(w) != std::string::npos) return true;
    return false;
}

std::vector<std::string> RastersOf(const ToolRun & r)
{
    std::vector<std::string> v;
    if(r.ctx) for(const auto & o : r.ctx->Outputs()) if(o && o->Kind() == DataKind::Raster) v.push_back(o->Name());
    return v;
}

// for every run the arguments that are not the same in all of them, as "Rain 50 mm/h, Barriers dikes"
std::vector<std::string> Differences(const std::vector<std::shared_ptr<ToolRun>> & runs)
{
    std::set<std::string> keys;
    for(const auto & r : runs) for(const auto & a : r->ctx->args.All()) keys.insert(a.first);
    std::vector<std::string> names(runs.size());
    const ToolInfo * tool = runs.empty()? nullptr : GetToolRegistry().Find(runs[0]->tool_id);
    for(const std::string & k : keys)
    {
        // where the results go says nothing about the scenario
        if(k == "folder" || k == "frames_folder" || k == "paths" || k.find("out") != std::string::npos) continue;
        std::set<std::string> values;
        for(const auto & r : runs) values.insert(r->ctx->args.GetText(k));
        if(values.size() < 2) continue;
        for(size_t i = 0; i < runs.size(); i++)
        {
            const ToolParam * p = tool? tool->Param(k) : nullptr;
            std::string v = runs[i]->ctx->args.GetText(k), label = p && !p->label.empty()? p->label : FHPrettyName(k);
            if(v.size() > 24) v = v.substr(0,21) + "...";
            if(!v.empty() && p && !p->unit.empty()) v += " " + p->unit;
            names[i] += (names[i].empty()? "" : ", ") + (v.empty()? "no " + FHLower(label) : label + " " + v);
        }
    }
    for(size_t i = 0; i < names.size(); i++) if(names[i].empty()) names[i] = "Run " + std::to_string(runs[i]->id);
    return names;
}

void Measure(const GeoMapf & m, ScenarioNumbers & out, bool depth)
{
    double cell = fhgis::CellArea(&m), sum = 0.0;
    size_t n = 0, wet = 0;
    double top = -std::numeric_limits<double>::infinity();
    for(int r = 0; r < (int)(m.nrRows()); r++) for(int c = 0; c < (int)(m.nrCols()); c++)
    {
        float v = m.data[r][c];
        if(pcr::isMV(v) || !std::isfinite(v)) continue;
        top = std::max(top,(double)(v));
        if(depth && v < SCENARIO_WET) continue;
        sum += v; n++;
        if(v >= SCENARIO_WET) wet++;
    }
    out.area = (double)(wet) * cell;
    out.volume = sum * cell;
    out.mean = n > 0? sum / (double)(n) : 0.0;
    out.max = std::isfinite(top)? top : 0.0;
    out.ready = true;
}

std::string Amount(double v, const char * unit)
{
    char b[64];
    std::snprintf(b,sizeof(b),v >= 100.0? "%.0f %s" : (v >= 1.0? "%.1f %s" : "%.2f %s"),v,unit);
    return b;
}
std::string AreaText(double m2) { return m2 >= 1e6? Amount(m2 / 1e6,"km\xc2\xb2") : Amount(m2 / 1e4,"ha"); }
std::string VolumeText(double m3) { return m3 >= 1e6? Amount(m3 / 1e6,"million m\xc2\xb3") : Amount(m3,"m\xc2\xb3"); }

// "18% less", "the same", or empty without a baseline to compare with
std::string ChangeText(double v, double base)
{
    if(base <= 0.0) return "";
    double p = 100.0 * (v / base - 1.0);
    if(std::fabs(p) < 0.5) return "the same";
    char b[48];
    std::snprintf(b,sizeof(b),"%.0f%% %s",std::fabs(p),p > 0.0? "more" : "less");
    return b;
}
}

struct FHScenarios
{
    std::string tool, map;                                      // the model, and the output of it that is compared
    size_t base = 0, shown = 0;                                 // runs
    std::map<size_t,std::string> names;                         // names given by the user
    size_t renaming = 0;
    size_t seen = 0;                                            // the number of runs when the maps were last put on the map
    std::map<std::string,std::shared_ptr<ScenarioNumbers>> numbers;   // by layer

    const ScenarioNumbers & Of(const std::string & layer)
    {
        std::shared_ptr<ScenarioNumbers> & n = numbers[layer];
        if(n) return *n;
        n = std::make_shared<ScenarioNumbers>();
        std::shared_ptr<TypedDataItem<GeoMapf>> item = std::dynamic_pointer_cast<TypedDataItem<GeoMapf>>(GetDataCatalog().Find(layer));
        if(!item || item->Data() == nullptr) return *n;
        // (the item is kept while the map is read)
        FHRunInBackground([item, out = n, depth = IsDepth(layer)]() { Measure(*item->Data(),*out,depth); },"the numbers of a scenario");
        return *n;
    }
};

// A and B on the map, the other results of these runs off it, B in the colors of A
void FHShell::ShowScenarios(const std::string & a, const std::string & b, const std::vector<std::string> & all)
{
    for(const std::string & n : all)
    {
        std::shared_ptr<UILayer> l = m_Window->GetLayerByName(n);
        bool on = n == a || n == b;
        if(!l && on)
        {
            if(std::shared_ptr<DataItem> d = GetDataCatalog().Find(n)) m_Window->ShowData(d,false);
            l = m_Window->GetLayerByName(n);
        }
        if(l) l->SetActive(on);
    }
    std::shared_ptr<UILayer> la = m_Window->GetLayerByName(a), lb = m_Window->GetLayerByName(b);
    if(la && lb && la != lb && la->GetStyleRP() && lb->GetStyleRP())
    {
        const MapLayerStyle & from = *la->GetStyleRP();
        MapLayerStyle & to = *lb->GetStyleRP();
        to.m_ColorGradientb1 = from.m_ColorGradientb1;
        to.m_Intervalb1 = from.m_Intervalb1;
        to.m_Interpolation = from.m_Interpolation;
        to.m_transparency = from.m_transparency;
        to.m_RangeFollowView = from.m_RangeFollowView;
        to.m_RangeManual = true;
    }
    Ref<MapWidget> mw = m_Window->GetMapWidget();
    if(!mw) return;
    // the baseline itself: nothing to compare with
    if(a == b)
    {
        if(mw->m_Compare.active) StopCompare();
        return;
    }
    StartCompare(a,b,mw->m_Compare.active? mw->m_Compare.mode : FHCMP_SWIPE,mw->m_Compare.active? std::string() : b);
}

void FHShell::DrawScenarios()
{
    const FHUI::Palette & c = FHUI::Colors();
    float s = FHUI::Scale();
    if(!BeginDrawer("Scenarios",ICON_LC_COLUMNS_2)) { EndDrawer(); return; }
    if(!m_Scenarios) m_Scenarios = std::make_shared<FHScenarios>();
    FHScenarios & S = *m_Scenarios;

    // the models with two finished runs or more, the last one that ran first
    std::vector<std::shared_ptr<ToolRun>> done;
    for(const auto & r : GetToolRunManager().Runs()) if(r->State() == ToolRunState::Done && r->ctx && !RastersOf(*r).empty()) done.push_back(r);
    std::sort(done.begin(),done.end(),[](const std::shared_ptr<ToolRun> & a, const std::shared_ptr<ToolRun> & b) { return a->id < b->id; });
    std::map<std::string,size_t> count;
    for(const auto & r : done) count[r->tool_id]++;
    std::vector<std::shared_ptr<ToolRun>> models;
    for(auto it = done.rbegin(); it != done.rend(); ++it)
        if(count[(*it)->tool_id] > 1 && std::none_of(models.begin(),models.end(),[&](const std::shared_ptr<ToolRun> & m) { return m->tool_id == (*it)->tool_id; })) models.push_back(*it);
    if(models.empty())
    {
        ImGui::PushTextWrapPos(0);
        ImGui::TextColored(c.text_secondary,"%s",done.empty()? "Run a model twice with one thing different: a dike or not, another return period, today or 2050. The runs then show here, with a slider between them."
                                                             : "One run is ready. Change one thing in the model and run it again, to see here what it makes different.");
        ImGui::PopTextWrapPos();
        ImGui::Spacing();
        if(!done.empty() && FHUI::PrimaryButton(ICON_LC_COPY_PLUS "  Change it and run again",ImVec2(-1,0))) OpenTool(done.back()->tool_id);
        EndDrawer();
        return;
    }
    if(count[S.tool] < 2) { S.tool = models[0]->tool_id; S.map.clear(); S.base = S.shown = 0; }
    auto model_name = [](const ToolRun & r) { return r.tool_name.empty()? r.tool_id : r.tool_name; };
    if(models.size() > 1)
    {
        std::string cur;
        for(const auto & m : models) if(m->tool_id == S.tool) cur = model_name(*m);
        FHFieldLabel("Model","",false);
        ImGui::SetNextItemWidth(-1.0f);
        if(ImGui::BeginCombo("##model",cur.c_str()))
        {
            for(const auto & m : models) if(ImGui::Selectable(model_name(*m).c_str(),m->tool_id == S.tool)) { S.tool = m->tool_id; S.map.clear(); S.base = S.shown = 0; }
            ImGui::EndCombo();
        }
    }
    std::vector<std::shared_ptr<ToolRun>> runs;
    for(const auto & r : done) if(r->tool_id == S.tool) runs.push_back(r);

    // the maps that at least two runs have
    std::map<std::string,int> maps;
    std::vector<std::string> order;
    for(const auto & r : runs) for(const std::string & n : RastersOf(*r)) { std::string m = MapOfOutput(n); if(maps[m]++ == 0) order.push_back(m); }
    order.erase(std::remove_if(order.begin(),order.end(),[&](const std::string & m) { return maps[m] < 2; }),order.end());
    if(order.empty())
    {
        ImGui::TextColored(c.text_secondary,"These runs have no map in common");
        EndDrawer();
        return;
    }
    bool changed = S.seen != runs.size();
    S.seen = runs.size();
    if(std::find(order.begin(),order.end(),S.map) == order.end()) { S.map = order[0]; changed = true; }
    if(order.size() > 1)
    {
        FHFieldLabel("Map","",false);
        ImGui::SetNextItemWidth(-1.0f);
        if(ImGui::BeginCombo("##map",FHPrettyName(S.map).c_str()))
        {
            for(const std::string & m : order) if(ImGui::Selectable((FHPrettyName(m) + "##" + m).c_str(),m == S.map)) { S.map = m; changed = true; }
            ImGui::EndCombo();
        }
    }
    std::vector<Scenario> sc;
    std::vector<std::string> layers, diff = Differences(runs);
    for(size_t i = 0; i < runs.size(); i++)
    {
        const std::vector<std::string> made = RastersOf(*runs[i]);
        layers.insert(layers.end(),made.begin(),made.end());
        auto n = std::find_if(made.begin(),made.end(),[&](const std::string & m) { return MapOfOutput(m) == S.map; });
        if(n == made.end()) continue;
        auto own = S.names.find(runs[i]->id);
        sc.push_back({runs[i]->id,own != S.names.end() && !own->second.empty()? own->second : diff[i],*n});
    }
    auto at = [&](size_t run, size_t def) { for(size_t i = 0; i < sc.size(); i++) if(sc[i].run == run) return i; return def; };
    size_t ib = at(S.base,0), is = at(S.shown,sc.size() - 1);
    if(S.base != sc[ib].run || S.shown != sc[is].run) { S.base = sc[ib].run; S.shown = sc[is].run; changed = true; }

    // the slider
    ImGui::Spacing();
    FHFieldLabel("Scenario","Slide along the scenarios. On the map the baseline is at the left of the divider, the scenario at the right: drag the divider to see what changes.",false);
    int idx = (int)(is);
    ImGui::SetNextItemWidth(-1.0f);
    if(ImGui::SliderInt("##scenario",&idx,0,(int)(sc.size()) - 1,"",ImGuiSliderFlags_NoInput)) { S.shown = sc[(size_t)(idx)].run; is = (size_t)(idx); changed = true; }
    ImGui::PushFont(FHUI::Font(FHUI::FontBold));
    ImGui::TextWrapped("%s",sc[is].name.c_str());
    ImGui::PopFont();

    // the numbers, against the baseline
    const bool depth = IsDepth(S.map);
    const ScenarioNumbers & nb = S.Of(sc[ib].layer);
    const ScenarioNumbers & ns = S.Of(sc[is].layer);
    ImGui::Spacing();
    if(is != ib && nb.ready && ns.ready)
    {
        struct Line { const char * what; double v, b; std::string text; };
        std::vector<Line> lines;
        if(depth)
        {
            lines.push_back({"Flooded area",ns.area,nb.area,AreaText(ns.area)});
            lines.push_back({"Water volume",ns.volume,nb.volume,VolumeText(ns.volume)});
            lines.push_back({"Deepest",ns.max,nb.max,Amount(ns.max,"m")});
        }else
        {
            lines.push_back({"Average",ns.mean,nb.mean,FHChartNumber(ns.mean)});
            lines.push_back({"Highest",ns.max,nb.max,FHChartNumber(ns.max)});
        }
        FHUI::BeginCard("##numbers");
        if(ImGui::BeginTable("##n",3,ImGuiTableFlags_SizingStretchProp))
        {
            for(const Line & l : lines)
            {
                ImGui::TableNextRow();
                ImGui::TableNextColumn(); ImGui::TextColored(c.text_secondary,"%s",l.what);
                ImGui::TableNextColumn(); ImGui::PushFont(FHUI::Font(FHUI::FontBold)); ImGui::TextUnformatted(l.text.c_str()); ImGui::PopFont();
                ImGui::TableNextColumn(); ImGui::TextColored(l.v > 1.005 * l.b? c.warning : (l.v < 0.995 * l.b? c.accent : c.text_secondary),"%s",ChangeText(l.v,l.b).c_str());
            }
            ImGui::EndTable();
        }
        FHUI::EndCard();
        ImGui::TextColored(c.text_secondary,"Compared with: %s",sc[ib].name.c_str());
    }else if(is == ib)
    {
        ImGui::TextColored(c.text_secondary,"This is the baseline");
    }else ImGui::TextColored(c.text_secondary,"Counting...");
    ImGui::Spacing();

    // all of them, as bars
    double top = 0.0;
    auto main_value = [&](const ScenarioNumbers & n) { return depth? n.area : n.mean; };
    for(const Scenario & k : sc) { const ScenarioNumbers & n = S.Of(k.layer); if(n.ready) top = std::max(top,main_value(n)); }
    FHFieldLabel(depth? "Flooded area" : "Average","Click a scenario to show it, the star makes it the baseline, a double click gives it a name",false);
    float bs = ImGui::GetFrameHeight();
    for(size_t i = 0; i < sc.size(); i++)
    {
        ImGui::PushID((int)(sc[i].run));
        const ScenarioNumbers & n = S.Of(sc[i].layer);
        if(FHUI::IconButton(ICON_LC_STAR,i == ib? "The baseline" : "Make this the baseline",i == ib,bs) && i != ib)
        {
            if(S.shown == sc[i].run) S.shown = S.base;            // (the two change places)
            S.base = sc[i].run;
            changed = true;
        }
        ImGui::SameLine(0,6.0f * s);
        if(S.renaming == sc[i].run)
        {
            std::string & own = S.names[sc[i].run];
            ImGui::SetNextItemWidth(-1.0f);
            if(ImGui::InputText("##name",&own,ImGuiInputTextFlags_EnterReturnsTrue) || ImGui::IsItemDeactivated()) S.renaming = 0;
        }else
        {
            ImVec2 p = ImGui::GetCursorScreenPos();
            float w = ImGui::GetContentRegionAvail().x, h = ImGui::GetTextLineHeight() + 13.0f * s;
            if(ImGui::InvisibleButton("##row",ImVec2(w,h))) { S.shown = sc[i].run; changed = true; }
            if(ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(0)) { S.renaming = sc[i].run; S.names[sc[i].run] = sc[i].name; }
            ImDrawList * dl = ImGui::GetWindowDrawList();
            if(ImGui::IsItemHovered() || i == is) dl->AddRectFilled(p,ImVec2(p.x + w,p.y + h),ImGui::ColorConvertFloat4ToU32(i == is? c.accent_soft : c.surface_hover),4.0f * s);
            std::string value = !n.ready? "" : (depth? AreaText(n.area) : FHChartNumber(n.mean));
            float vw = ImGui::CalcTextSize(value.c_str()).x;
            dl->PushClipRect(p,ImVec2(p.x + w - vw - 14.0f * s,p.y + h),true);
            dl->AddText(ImVec2(p.x + 6.0f * s,p.y + 2.0f * s),ImGui::ColorConvertFloat4ToU32(c.text),sc[i].name.c_str());
            dl->PopClipRect();
            dl->AddText(ImVec2(p.x + w - vw - 6.0f * s,p.y + 2.0f * s),ImGui::ColorConvertFloat4ToU32(c.text_secondary),value.c_str());
            float y = p.y + h - 7.0f * s, x0 = p.x + 6.0f * s, room = w - 12.0f * s;
            dl->AddRectFilled(ImVec2(x0,y),ImVec2(x0 + room,y + 4.0f * s),ImGui::ColorConvertFloat4ToU32(c.surface_pushed),2.0f * s);
            if(top > 0.0 && n.ready) dl->AddRectFilled(ImVec2(x0,y),ImVec2(x0 + room * (float)(std::max(0.0,main_value(n)) / top),y + 4.0f * s),ImGui::ColorConvertFloat4ToU32(i == ib? c.text_secondary : c.accent),2.0f * s);
        }
        ImGui::PopID();
    }
    ImGui::Spacing();
    if(FHUI::SecondaryButton(ICON_LC_PLUS "  Another scenario",ImVec2(-1,0))) OpenTool(S.tool);
    FHUI::Tooltip("Opens the model with the settings of the last run: change one thing and run it");
    if(changed || !m_ScenariosShown) ShowScenarios(sc[at(S.base,0)].layer,sc[at(S.shown,0)].layer,layers);
    m_ScenariosShown = true;
    EndDrawer();
}

#endif
