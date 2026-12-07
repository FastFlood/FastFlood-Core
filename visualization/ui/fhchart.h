#ifndef FHCHART_H
#define FHCHART_H

/*
 * Draws a chart (fhchartdata.h) with ImPlot in the style of the shell
 *  - lines, bars (grouped when there are several), points and areas, uncertainty bands, a second y axis,
 *  - moving the mouse over it shows the values of all series at that x (and gives that x to the caller: hover_x),
 *  - zoom and pan with the mouse (scroll, drag, a box with the right button, a double click fits), a Fit button, and
 *    fixed ranges of the axes typed in (Range); the view is fitted again when the data changes,
 *  - a row of buttons: table or chart, copy the values (to paste in a spreadsheet), save them as csv, a large view.
 * The state of a chart (table or chart) is kept by its id. Use in any panel:
 *
 *   FHChart ch;
 *   ch.title = "Rainfall";
 *   ch.Add("mm",{1,2,3},{10,20,15},FHChartKind::Bars);
 *   FHDrawChart("rain",ch,220.0f);
 */

#include <string>
#include <vector>
#include <map>
#include <cmath>
#include <fstream>
#include <algorithm>
#include "imgui.h"
#include "implot.h"
#include "fhui.h"
#include "../fhchartdata.h"
#include "../../util/platform/filedialog.h"

struct FHChartOptions
{
    bool toolbar = true;          // the row with table, copy, save and enlarge
    bool legend = true;           // the legend when there are several series
    bool hover = true;            // the values under the mouse
    double * hover_x = nullptr;   // set to the x under the mouse (the nearest x of the data), NaN when not over the plot
    double mark_x = std::nan(""); // a vertical marker at this x (for example where the mouse is on the map)
};

// the view of a chart (kept by its id): zoomed by the user, or fixed ranges, and when to fit it to the data again
struct FHChartView
{
    bool fit = true;              // fit to the data in the next frame
    size_t data = 0;              // a signature of the data that was fitted
    bool fix_x = false, fix_y = false;
    double x0 = 0, x1 = 1, y0 = 0, y1 = 1;   // the fixed ranges (or the limits of the last frame)
};

// a signature of the data of a chart: a new profile, another layer, ... fits the view again
inline size_t FHChartSignature(const FHChart & ch)
{
    size_t h = ch.series.size() * 1000003u;
    auto mix = [&h](double v) { size_t b = std::hash<double>()(v); h ^= b + 0x9e3779b97f4a7c15ull + (h << 6) + (h >> 2); };
    for(const FHChartSeries & s : ch.series)
    {
        mix((double)(s.x.size()));
        if(!s.x.empty()) { mix(s.x.front()); mix(s.x.back()); }
        if(!s.y.empty()) { mix(s.y.front()); mix(s.y.back()); mix(s.y[s.y.size() / 2]); }
    }
    return h;
}

inline ImVec4 FHChartColor(const FHChart & ch, size_t k)
{
    static const ImVec4 colors[] = {ImVec4(0.06f,0.73f,0.51f,1),ImVec4(0.01f,0.52f,0.78f,1),ImVec4(0.96f,0.62f,0.04f,1),ImVec4(0.94f,0.27f,0.27f,1),
                                    ImVec4(0.55f,0.36f,0.96f,1),ImVec4(0.93f,0.29f,0.60f,1),ImVec4(0.39f,0.45f,0.55f,1),ImVec4(0.08f,0.72f,0.65f,1),ImVec4(0.92f,0.35f,0.05f,1)};
    const FHChartSeries & s = ch.series[k];
    if(s.color != 0)
    {
        return ImVec4((float)((s.color >> 24) & 255)/255.0f,(float)((s.color >> 16) & 255)/255.0f,(float)((s.color >> 8) & 255)/255.0f,(float)(s.color & 255)/255.0f);
    }
    if(ch.series.size() == 1)
    {
        return FHUI::Colors().accent;
    }
    return colors[k % 9];
}

inline std::string FHChartNumber(double v)
{
    char b[64];
    double a = std::fabs(v);
    if(a != 0.0 && (a < 0.01 || a >= 1e6))
    {
        std::snprintf(b,sizeof(b),"%.3g",v);
    }else
    {
        std::snprintf(b,sizeof(b),a < 10.0? "%.2f" : (a < 1000.0? "%.1f" : "%.0f"),v);
    }
    return b;
}

// the plot only (inside a plot area of the given size); view: zoom and fixed ranges (nullptr: always fitted)
inline void FHDrawChartPlot(const FHChart & ch, ImVec2 size, const FHChartOptions & opt, FHChartView * view = nullptr)
{
    if(opt.hover_x != nullptr) *opt.hover_x = std::nan("");
    float s = FHUI::Scale();
    bool has_y2 = false;
    size_t nbars = 0;
    for(const FHChartSeries & sr : ch.series)
    {
        has_y2 |= sr.y2;
        nbars += (ch.bars || sr.kind == FHChartKind::Bars)? 1 : 0;
    }
    for(const FHChartLine & l : ch.lines)
    {
        has_y2 |= l.y2;
    }
    ImPlotFlags pf = ImPlotFlags_NoMenus | ImPlotFlags_NoMouseText | ((ch.series.size() <= 1 || !opt.legend)? ImPlotFlags_NoLegend : 0);
    //(a little room above and below the data: a flat line is not glued to the edge)
    ImPlot::PushStyleVar(ImPlotStyleVar_FitPadding,ImVec2(0.01f,0.12f));
    if(!ImPlot::BeginPlot("##plot",size,pf))
    {
        ImPlot::PopStyleVar();
        return;
    }
    if(view == nullptr)
    {
        ImPlot::SetupAxes(ch.xlabel.c_str(),ch.ylabel.c_str(),ImPlotAxisFlags_AutoFit,ImPlotAxisFlags_AutoFit);
    }else
    {
        //zoom and pan by the user; fitted to the data when it changes (or Fit); fixed ranges when typed in
        ImPlot::SetupAxes(ch.xlabel.c_str(),ch.ylabel.c_str(),ImPlotAxisFlags_None,ImPlotAxisFlags_None);
        size_t sig = FHChartSignature(ch);
        if(sig != view->data)
        {
            view->data = sig;
            view->fit = true;
        }
        if(view->fix_x && view->x1 > view->x0) ImPlot::SetupAxisLimits(ImAxis_X1,view->x0,view->x1,ImPlotCond_Always);
        if(view->fix_y && view->y1 > view->y0) ImPlot::SetupAxisLimits(ImAxis_Y1,view->y0,view->y1,ImPlotCond_Always);
        if(view->fit)
        {
            if(!view->fix_x) ImPlot::SetNextAxisToFit(ImAxis_X1);
            if(!view->fix_y) ImPlot::SetNextAxisToFit(ImAxis_Y1);
            view->fit = false;
        }
    }
    if(has_y2)
    {
        ImPlot::SetupAxis(ImAxis_Y2,ch.y2label.c_str(),ImPlotAxisFlags_AuxDefault | ImPlotAxisFlags_AutoFit);
    }
    if(ch.logx)
    {
        ImPlot::SetupAxisScale(ImAxis_X1,ImPlotScale_Log10);
    }
    if(ch.logy)
    {
        ImPlot::SetupAxisScale(ImAxis_Y1,ImPlotScale_Log10);
    }
    if(!ch.ticks.empty() && !ch.series.empty())
    {
        std::vector<const char *> t;
        for(const std::string & x : ch.ticks) t.push_back(x.c_str());
        int n = (int)(std::min(t.size(),ch.series[0].x.size()));
        if(n > 0)
        {
            ImPlot::SetupAxisTicks(ImAxis_X1,ch.series[0].x.data(),n,t.data());
        }
    }
    ImPlot::SetupLegend(ImPlotLocation_NorthWest,0);

    //the width of bars: the smallest step of x, shared by the bars of all series
    double step = 1.0;
    {
        std::vector<double> xs = ch.AllX();
        for(size_t i = 1; i < xs.size(); i++)
        {
            double d = xs[i] - xs[i - 1];
            if(d > 0.0 && (i == 1 || d < step)) step = d;
        }
        if(xs.size() <= 1) step = 1.0;
    }
    double group = step * 0.75;
    double bw = nbars > 0? group/(double)(nbars) : group;
    size_t bar_i = 0;
    for(size_t k = 0; k < ch.series.size(); k++)
    {
        const FHChartSeries & sr = ch.series[k];
        int n = (int)(std::min(sr.x.size(),sr.y.size()));
        if(n == 0) continue;
        ImPlot::SetAxes(ImAxis_X1,sr.y2? ImAxis_Y2 : ImAxis_Y1);
        ImVec4 col = FHChartColor(ch,k);
        bool bars = ch.bars || sr.kind == FHChartKind::Bars;
        if(sr.lo.size() == sr.x.size() && sr.hi.size() == sr.x.size() && !bars)
        {
            ImPlotSpec fs;
            fs.FillColor = col;
            fs.FillAlpha = 0.18f;
            ImPlot::PlotShaded(sr.name.c_str(),sr.x.data(),sr.lo.data(),sr.hi.data(),n,fs);
        }
        if(bars)
        {
            std::vector<double> xs(sr.x.begin(),sr.x.begin() + n);
            double off = nbars > 1? -0.5 * group + bw * ((double)(bar_i) + 0.5) : 0.0;
            for(double & x : xs) x += off;
            ImPlotSpec bs;
            bs.FillColor = col;
            bs.LineColor = col;
            ImPlot::PlotBars(sr.name.c_str(),xs.data(),sr.y.data(),n,bw * 0.92,bs);
            bar_i++;
        }else if(sr.kind == FHChartKind::Points)
        {
            ImPlotSpec ps;
            ps.Marker = ImPlotMarker_Circle;
            ps.MarkerSize = 3.5f * s;
            ps.MarkerFillColor = col;
            ps.MarkerLineColor = col;
            ImPlot::PlotScatter(sr.name.c_str(),sr.x.data(),sr.y.data(),n,ps);
        }else
        {
            if(sr.kind == FHChartKind::Area)
            {
                ImPlotSpec as;
                as.FillColor = col;
                as.FillAlpha = 0.25f;
                //(the line fits the view, the area does not: its bottom is where the view is)
                as.Flags = ImPlotItemFlags_NoFit;
                //(down to the bottom of the plot, not to 0: the axis fits the values, a terrain at 100 m is not a
                //flat line at the top of a range from 0)
                ImPlot::PlotShaded(sr.name.c_str(),sr.x.data(),sr.y.data(),n,-INFINITY,as);
            }
            ImPlotSpec ls;
            ls.LineColor = col;
            ls.LineWeight = 2.0f * s;
            if(n <= 40)
            {
                ls.Marker = ImPlotMarker_Circle;
                ls.MarkerSize = 3.0f * s;
            }
            ImPlot::PlotLine(sr.name.c_str(),sr.x.data(),sr.y.data(),n,ls);
        }
    }
    //reference lines
    for(size_t i = 0; i < ch.lines.size(); i++)
    {
        const FHChartLine & l = ch.lines[i];
        ImPlot::SetAxes(ImAxis_X1,l.y2? ImAxis_Y2 : ImAxis_Y1);
        ImPlotSpec hs;
        hs.LineColor = FHUI::Colors().text_secondary;
        hs.LineWeight = 1.0f * s;
        hs.Flags = static_cast<int>(ImPlotInfLinesFlags_Horizontal) | static_cast<int>(ImPlotItemFlags_NoLegend);
        std::string id = "##line" + std::to_string(i);
        ImPlot::PlotInfLines(id.c_str(),&l.y,1,hs);
        if(!l.label.empty())
        {
            ImPlotRect r = ImPlot::GetPlotLimits(ImAxis_X1,l.y2? ImAxis_Y2 : ImAxis_Y1);
            ImPlot::PlotText(l.label.c_str(),r.X.Max,l.y,ImVec2(-ImGui::CalcTextSize(l.label.c_str()).x * 0.5f - 6.0f * s,-8.0f * s));
        }
    }
    ImPlot::SetAxes(ImAxis_X1,ImAxis_Y1);

    //a marker given by the caller
    if(std::isfinite(opt.mark_x))
    {
        ImPlotSpec ms;
        ms.LineColor = FHUI::Colors().accent;
        ms.LineWeight = 1.5f * s;
        ms.Flags = ImPlotItemFlags_NoLegend | ImPlotItemFlags_NoFit;
        ImPlot::PlotInfLines("##mark",&opt.mark_x,1,ms);
    }
    //the values at the mouse: the nearest x of every series
    if(opt.hover && ImPlot::IsPlotHovered() && !ch.series.empty())
    {
        double mx = ImPlot::GetPlotMousePos().x;
        double best = 0.0, bd = 1e300;
        for(const FHChartSeries & sr : ch.series)
        {
            for(double x : sr.x)
            {
                double d = ch.logx? std::fabs(std::log10(std::max(1e-300,x)) - std::log10(std::max(1e-300,mx))) : std::fabs(x - mx);
                if(d < bd)
                {
                    bd = d;
                    best = x;
                }
            }
        }
        ImPlotSpec vs;
        vs.LineColor = ImVec4(0.5f,0.5f,0.5f,0.6f);
        vs.Flags = ImPlotItemFlags_NoLegend;
        ImPlot::PlotInfLines("##hover",&best,1,vs);
        if(opt.hover_x != nullptr) *opt.hover_x = best;
        //a dot on every line at that x
        for(size_t k = 0; k < ch.series.size(); k++)
        {
            const FHChartSeries & sr = ch.series[k];
            for(size_t i = 0; i < sr.x.size() && i < sr.y.size(); i++)
            {
                if(sr.x[i] != best) continue;
                ImVec2 q = ImPlot::PlotToPixels(sr.x[i],sr.y[i],ImAxis_X1,sr.y2? ImAxis_Y2 : ImAxis_Y1);
                ImPlot::GetPlotDrawList()->AddCircleFilled(q,5.0f * s,IM_COL32(255,255,255,255));
                ImPlot::GetPlotDrawList()->AddCircleFilled(q,3.5f * s,ImGui::ColorConvertFloat4ToU32(FHChartColor(ch,k)));
                break;
            }
        }
        ImGui::BeginTooltip();
        ImGui::PushFont(FHUI::Font(FHUI::FontBold));
        ImGui::Text("%s%s%s",ch.xlabel.c_str(),ch.xlabel.empty()? "" : ": ",ch.XText(best).c_str());
        ImGui::PopFont();
        for(size_t k = 0; k < ch.series.size(); k++)
        {
            const FHChartSeries & sr = ch.series[k];
            for(size_t i = 0; i < sr.x.size() && i < sr.y.size(); i++)
            {
                if(sr.x[i] != best) continue;
                ImGui::TextColored(FHChartColor(ch,k),"%s",ICON_LC_CIRCLE);
                ImGui::SameLine();
                std::string v = FHChartNumber(sr.y[i]);
                if(i < sr.lo.size() && i < sr.hi.size())
                {
                    v += "  (" + FHChartNumber(sr.lo[i]) + " - " + FHChartNumber(sr.hi[i]) + ")";
                }
                ImGui::Text("%s  %s %s",sr.name.empty()? "value" : sr.name.c_str(),v.c_str(),sr.unit.c_str());
                break;
            }
        }
        ImGui::EndTooltip();
    }
    //the limits of now: shown in Range, and kept when a range is fixed
    if(view != nullptr)
    {
        ImPlotRect r = ImPlot::GetPlotLimits(ImAxis_X1,ImAxis_Y1);
        if(!view->fix_x) { view->x0 = r.X.Min; view->x1 = r.X.Max; }
        if(!view->fix_y) { view->y0 = r.Y.Min; view->y1 = r.Y.Max; }
    }
    ImPlot::EndPlot();
    ImPlot::PopStyleVar();
}

// the values as a table
inline void FHDrawChartTable(const FHChart & ch, float height)
{
    int cols = 1;
    for(const FHChartSeries & sr : ch.series)
    {
        cols += (sr.lo.size() == sr.x.size() && sr.hi.size() == sr.x.size())? 3 : 1;
    }
    cols = std::min(cols,63);
    ImGuiTableFlags tf = ImGuiTableFlags_RowBg | ImGuiTableFlags_Borders | ImGuiTableFlags_ScrollY | ImGuiTableFlags_ScrollX | ImGuiTableFlags_SizingFixedFit;
    if(!ImGui::BeginTable("##values",cols,tf,ImVec2(-1,height)))
    {
        return;
    }
    ImGui::TableSetupScrollFreeze(1,1);
    ImGui::TableSetupColumn(ch.xlabel.empty()? "x" : ch.xlabel.c_str());
    int c = 1;
    for(const FHChartSeries & sr : ch.series)
    {
        bool band = sr.lo.size() == sr.x.size() && sr.hi.size() == sr.x.size();
        if(c < cols) { ImGui::TableSetupColumn(sr.name.empty()? "y" : sr.name.c_str()); c++; }
        if(band && c + 1 < cols)
        {
            ImGui::TableSetupColumn("low");
            ImGui::TableSetupColumn("high");
            c += 2;
        }
    }
    ImGui::TableHeadersRow();
    for(double x : ch.AllX())
    {
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(ch.XText(x).c_str());
        int col = 1;
        for(const FHChartSeries & sr : ch.series)
        {
            bool band = sr.lo.size() == sr.x.size() && sr.hi.size() == sr.x.size();
            size_t k = 0;
            while(k < sr.x.size() && sr.x[k] != x) k++;
            bool has = k < sr.x.size() && k < sr.y.size();
            if(col < cols) { ImGui::TableNextColumn(); if(has) ImGui::TextUnformatted(FHChartNumber(sr.y[k]).c_str()); col++; }
            if(band && col + 1 < cols)
            {
                ImGui::TableNextColumn(); if(has) ImGui::TextUnformatted(FHChartNumber(sr.lo[k]).c_str());
                ImGui::TableNextColumn(); if(has) ImGui::TextUnformatted(FHChartNumber(sr.hi[k]).c_str());
                col += 2;
            }
        }
    }
    ImGui::EndTable();
}

// a chart with its buttons; id must be unique in the window
inline void FHDrawChart(const char * id, const FHChart & ch, float height, const FHChartOptions & opt = FHChartOptions())
{
    static std::map<ImGuiID,bool> s_table;
    static std::map<ImGuiID,FHChartView> s_view;
    const FHUI::Palette & c = FHUI::Colors();
    float s = FHUI::Scale();
    ImGui::PushID(id);
    ImGuiID key = ImGui::GetID("##state");
    bool & table = s_table[key];
    FHChartView & view = s_view[key];
    if(table)
    {
        FHDrawChartTable(ch,height);
    }else
    {
        FHDrawChartPlot(ch,ImVec2(-1,height),opt,&view);
    }
    if(!ch.note.empty())
    {
        ImGui::PushTextWrapPos(0);
        ImGui::TextColored(c.text_secondary,"%s",ch.note.c_str());
        ImGui::PopTextWrapPos();
    }
    if(opt.toolbar)
    {
        if(ImGui::SmallButton(table? ICON_LC_CHART_LINE " Chart" : ICON_LC_TABLE " Table"))
        {
            table = !table;
        }
        ImGui::SameLine();
        if(ImGui::SmallButton(ICON_LC_COPY " Copy"))
        {
            //tabs paste as columns in a spreadsheet
            std::string t = ch.Csv('\t');
            ImGui::SetClipboardText(t.c_str());
        }
        if(ImGui::IsItemHovered()) ImGui::SetTooltip("Copies the values (paste them in a spreadsheet)");
        ImGui::SameLine();
        if(ImGui::SmallButton(ICON_LC_DOWNLOAD " CSV"))
        {
            std::vector<std::string> res = openFileDialog({{"csv","Comma separated values"}},true,false);
            if(!res.empty() && !res[0].empty())
            {
                std::string path = res[0];
                if(path.size() < 4 || path.substr(path.size() - 4) != ".csv") path += ".csv";
                std::ofstream f(path);
                f << ch.Csv(',');
            }
        }
        if(ImGui::IsItemHovered()) ImGui::SetTooltip("Saves the values as a csv file");
        ImGui::SameLine();
        if(ImGui::SmallButton(ICON_LC_MAXIMIZE_2))
        {
            ImGui::OpenPopup("##large");
        }
        if(ImGui::IsItemHovered()) ImGui::SetTooltip("Large view");
        if(!table)
        {
            //the view: fit to the data, or ranges typed in
            ImGui::SameLine();
            if(ImGui::SmallButton(ICON_LC_SCAN " Fit"))
            {
                view.fix_x = view.fix_y = false;
                view.fit = true;
            }
            if(ImGui::IsItemHovered()) ImGui::SetTooltip("Fits the view to the values\n(zoom: scroll; move: drag; a box: drag with the right button; fit: double click)");
            ImGui::SameLine();
            bool fixed = view.fix_x || view.fix_y;
            if(fixed) ImGui::PushStyleColor(ImGuiCol_Text,c.accent);
            if(ImGui::SmallButton(ICON_LC_RULER " Range")) ImGui::OpenPopup("##range");
            if(fixed) ImGui::PopStyleColor();
            if(ImGui::IsItemHovered()) ImGui::SetTooltip("The ranges of the axes");
            if(ImGui::BeginPopup("##range"))
            {
                auto axis = [&](const char * name, const char * idv, bool & fix, double & a, double & b)
                {
                    ImGui::PushID(idv);
                    ImGui::Checkbox(name,&fix);
                    ImGui::SetNextItemWidth(110.0f * s);
                    if(ImGui::InputDouble("##a",&a,0.0,0.0,"%.6g")) fix = true;
                    ImGui::SameLine();
                    ImGui::TextUnformatted("to");
                    ImGui::SameLine();
                    ImGui::SetNextItemWidth(110.0f * s);
                    if(ImGui::InputDouble("##b",&b,0.0,0.0,"%.6g")) fix = true;
                    if(b < a) std::swap(a,b);
                    ImGui::PopID();
                };
                axis(("Fixed horizontal range" + std::string(ch.xlabel.empty()? "" : " (" + ch.xlabel + ")")).c_str(),"x",view.fix_x,view.x0,view.x1);
                axis(("Fixed vertical range" + std::string(ch.ylabel.empty()? "" : " (" + ch.ylabel + ")")).c_str(),"y",view.fix_y,view.y0,view.y1);
                if(ImGui::SmallButton("Vertical from 0"))
                {
                    view.fix_y = true;
                    view.y0 = 0.0;
                    if(view.y1 <= 0.0) view.y1 = 1.0;
                }
                ImGui::SameLine();
                if(ImGui::SmallButton("Fit both"))
                {
                    view.fix_x = view.fix_y = false;
                    view.fit = true;
                }
                ImGui::EndPopup();
            }
        }
        ImVec2 vs = ImGui::GetMainViewport()->Size;
        ImGui::SetNextWindowSize(ImVec2(vs.x * 0.7f,vs.y * 0.7f),ImGuiCond_Appearing);
        ImGui::SetNextWindowPos(ImVec2(vs.x * 0.5f,vs.y * 0.5f),ImGuiCond_Appearing,ImVec2(0.5f,0.5f));
        FHUI::CapNextWindow();
        if(ImGui::BeginPopupModal("##large",nullptr,ImGuiWindowFlags_NoTitleBar))
        {
            ImGui::PushFont(FHUI::Font(FHUI::FontBold));
            ImGui::TextUnformatted(ch.title.empty()? "Chart" : ch.title.c_str());
            ImGui::PopFont();
            ImGui::SameLine(ImGui::GetContentRegionAvail().x + ImGui::GetCursorPosX() - 70.0f * s);
            if(FHUI::SecondaryButton("Close",ImVec2(70.0f * s,0)) || ImGui::IsKeyPressed(ImGuiKey_Escape))
            {
                ImGui::CloseCurrentPopup();
            }
            float h = ImGui::GetContentRegionAvail().y - (ch.note.empty()? 0.0f : ImGui::GetTextLineHeightWithSpacing() * 2.0f);
            if(table)
            {
                FHDrawChartTable(ch,h);
            }else
            {
                FHDrawChartPlot(ch,ImVec2(-1,h),opt);
            }
            if(!ch.note.empty())
            {
                ImGui::TextColored(c.text_secondary,"%s",ch.note.c_str());
            }
            ImGui::EndPopup();
        }
    }
    ImGui::PopID();
}

#endif // FHCHART_H
