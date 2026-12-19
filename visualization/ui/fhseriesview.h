#ifndef FHSERIESVIEW_H
#define FHSERIESVIEW_H

/*
 * The numbers a run reports while it goes (ToolSeries, common/registry/toolregistry.h): the water balance of a flood
 * simulation, the hydrology of a FastFlood run, ... Shown the same way wherever a run is shown (its card in the panel of
 * the runs, the card of the results, the panel of the simulation), on a computer and with fingers:
 *  - one row: its values as a short list (label, value with its unit);
 *  - more rows: a chart of the columns of one unit at a time (the chips choose: flows, volumes, area, ...), against the
 *    first column (the time), with the newest value of each line in its legend; the chart can be a table, copied and
 *    saved (FHDrawChart). Its state (the unit shown) is kept by the id.
 */

#include "fhchart.h"
#include "fhpanelsshared.h"
#include "../../common/registry/toolregistry.h"

#include <string>
#include <vector>

// the unit of a column: the text between its last parentheses ("Outflow (m3/s)": m3/s); the name without it
inline std::string FHSeriesUnit(const std::string & column, std::string * name = nullptr)
{
    size_t open = column.rfind('('), close = column.rfind(')');
    if(open == std::string::npos || close == std::string::npos || close < open)
    {
        if(name != nullptr) *name = column;
        return "";
    }
    if(name != nullptr)
    {
        *name = column.substr(0,open);
        while(!name->empty() && name->back() == ' ') name->pop_back();
    }
    return column.substr(open + 1,close - open - 1);
}

// what a unit measures, for the chips of the chart
inline std::string FHSeriesUnitLabel(const std::string & unit)
{
    if(unit == "m3/s") return "Flow";
    if(unit == "m3") return "Volume";
    if(unit == "km2") return "Area";
    if(unit == "m" || unit == "mm") return "Depth";
    if(unit == "%") return "Balance";
    return unit.empty()? std::string("Values") : unit;
}

inline std::string FHSeriesValueText(double v, const std::string & unit)
{
    return FHChartNumber(v) + (unit.empty()? std::string() : " " + unit);
}

inline void FHDrawToolSeries(const char * id, const ToolSeries & t, float chart_height)
{
    if(t.rows.empty() || t.columns.empty()) return;
    const FHUI::Palette & c = FHUI::Colors();
    ImGui::PushID(id);
    // one row: label and value
    if(t.rows.size() == 1)
    {
        const std::vector<double> & row = t.rows[0];
        if(ImGui::BeginTable("##values",2,ImGuiTableFlags_SizingStretchProp))
        {
            for(size_t k = 0; k < t.columns.size() && k < row.size(); k++)
            {
                std::string name, unit = FHSeriesUnit(t.columns[k],&name);
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::TextColored(c.text_secondary,"%s",name.c_str());
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(FHSeriesValueText(row[k],unit).c_str());
            }
            ImGui::EndTable();
        }
        ImGui::PopID();
        return;
    }
    // the units of the columns after the first (the x), in their order
    std::vector<std::string> units;
    for(size_t k = 1; k < t.columns.size(); k++)
    {
        std::string u = FHSeriesUnit(t.columns[k]);
        if(std::find(units.begin(),units.end(),u) == units.end()) units.push_back(u);
    }
    ImGuiStorage * st = ImGui::GetStateStorage();
    ImGuiID uid = ImGui::GetID("##unit");
    int sel = std::clamp(st->GetInt(uid,0),0,(int)(units.size()) - 1);
    if(units.size() > 1)
    {
        for(size_t u = 0; u < units.size(); u++)
        {
            std::string label = FHSeriesUnitLabel(units[u]);
            if(u > 0) FHChipSameLine(4.0f * FHUI::Scale(),label.c_str());
            ImGui::PushID((int)(u));
            if(FHChip(label.c_str(),(int)(u) == sel,units[u].empty()? nullptr : ("In " + units[u]).c_str())) st->SetInt(uid,(int)(u));
            ImGui::PopID();
        }
    }
    const std::string & unit = units[(size_t)(sel)];
    FHChart ch;
    std::string xname, xunit = FHSeriesUnit(t.columns[0],&xname);
    ch.xlabel = t.columns[0];
    ch.ylabel = unit;
    std::vector<double> x;
    x.reserve(t.rows.size());
    for(const std::vector<double> & r : t.rows) x.push_back(r.empty()? 0.0 : r[0]);
    for(size_t k = 1; k < t.columns.size(); k++)
    {
        std::string name;
        if(FHSeriesUnit(t.columns[k],&name) != unit) continue;
        std::vector<double> y;
        y.reserve(t.rows.size());
        for(const std::vector<double> & r : t.rows) y.push_back(k < r.size()? r[k] : std::nan(""));
        // (the newest value in the legend: the state now, without a table)
        ch.Add(name + "  " + FHChartNumber(y.back()),x,y);
    }
    FHChartOptions opt;
    FHDrawChart("##chart",ch,chart_height,opt);
    ImGui::PopID();
}

// every series of a run, each under its name (nothing when there are none)
inline void FHDrawToolSeriesAll(const char * id, const std::vector<ToolSeries> & series, float chart_height)
{
    for(const ToolSeries & t : series)
    {
        ImGui::PushID(id);
        FHUI::SectionHeader(t.name.c_str());
        FHDrawToolSeries(t.name.c_str(),t,chart_height);
        ImGui::PopID();
    }
}

#endif // FHSERIESVIEW_H
