#ifndef FHCHARTSPANEL_H
#define FHCHARTSPANEL_H

/*
 * The Charts panel: the charts of scripts (ChartShow), each with its table, copy, csv and large view (fhchart.h).
 * A module of the shell, so every program made with the shell has it (opened by ChartShow or UIPanel("charts")).
 */

#include "fhmodule.h"
#include "fhchart.h"
#include "../fhscriptcharts.h"

inline void FHRegisterChartsModule()
{
    FHModule m;
    m.id = "charts";
    m.description = "Charts made by scripts";
    m.panels.push_back({"charts","Charts",ICON_LC_CHART_LINE,[]()
    {
        const FHUI::Palette & c = FHUI::Colors();
        float s = FHUI::Scale();
        std::vector<FHChart> charts = GetScriptCharts().Copy();
        if(charts.empty())
        {
            ImGui::PushTextWrapPos(0);
            ImGui::TextColored(c.text_secondary,"Charts of scripts show here, for example:\n\nChartShow(\"Rain\", \"month,mm\\nJan,80\\nFeb,65\\nMar,70\", \"bars\");");
            ImGui::PopTextWrapPos();
            return;
        }
        if(FHUI::SecondaryButton(ICON_LC_TRASH_2 "  Clear all"))
        {
            GetScriptCharts().Clear();
        }
        ImGui::Spacing();
        for(size_t i = 0; i < charts.size(); i++)
        {
            const FHChart & ch = charts[i];
            ImGui::PushID((int)(i));
            FHUI::SectionHeader(ch.title.empty()? "Chart" : ch.title.c_str());
            //(where the chart is, for ChartSave)
            ImVec2 p0 = ImGui::GetCursorScreenPos();
            float cw = ImGui::GetContentRegionAvail().x;
            FHDrawChart(ch.title.c_str(),ch,240.0f * s);
            {
                ImVec2 fs = ImGui::GetIO().DisplayFramebufferScale;
                ImVec2 p1 = ImGui::GetItemRectMax();
                FHChartRect r;
                r.x = p0.x * fs.x;
                r.y = p0.y * fs.y;
                r.w = cw * fs.x;
                r.h = std::max(1.0f,(p1.y - p0.y) * fs.y);
                GetScriptChartRects().Set(ch.title,r);
            }
            ImGui::SameLine();
            if(ImGui::SmallButton(ICON_LC_X " Remove"))
            {
                GetScriptCharts().Remove(ch.title);
            }
            ImGui::Spacing();
            ImGui::PopID();
        }
    }});
    FHRegisterModule(m);
}

#endif // FHCHARTSPANEL_H
