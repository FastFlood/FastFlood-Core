#ifndef FHPANELSSHARED_H
#define FHPANELSSHARED_H

/*
 * Shared by the parts of the panels of the interface (fhpanels*.cpp): the includes, the small helpers of the panels
 * (labels, dialogs, chips, the histogram range, segmented buttons), the autocomplete of the script editor and the
 * shape specifications of the tool forms. The panels are in parts that compile on their own:
 *  fhpanels.cpp           the drawers, opening tools and scripts, shortcuts, the list of tools, the data catalog
 *  fhpanelsform.cpp       the tool form, its settings and results, starting a run
 *  fhpanelsreference.cpp  the reference of the functions, the autocomplete, the script editor and the debugger
 *  fhpanelsruns.cpp       the runs (history), the simulation, the time series, the console
 *  fhpanelsaccount.cpp    the account, the settings, the search
 *  fhpanelslayers.cpp     the layers and their style, the attribute table
 *  fhpanelsdata.cpp       the datasets, the climate at a point, files, projects, the layer tools, custom options
 */

#include "fhi18n.h"
#include "../../util/platform/fhclipboard.h"
#include "fhshell.h"
#include "fhui.h"
#include "../../util/platform/generalsettingsmanager.h"
#include "../layers/geo/mapvectorlayer.h"
#include "../../geospatial/shape/shapefile.h"
#include "fhgradients.h"
#include <cmath>
#include <array>
#include <algorithm>
#include <sstream>
#include <fstream>
#include <thread>
#include <filesystem>
#include "implot.h"
#include "misc/cpp/imgui_stdlib.h"
#include "TextEditor.h"
#include "languages/TextEditorAngelScript.h"
#include "../windowmanager.h"
#include "../uicommands.h"
#include "../uiscripthost.h"
#include "../layers/geo/fhvectorstyle.h"
#include "../fhtiling.h"
#include "../fhscriptcharts.h"
#include "../fhdesignstorm.h"
#include "../fhdatasources.h"
#include "../fhclimate.h"
#include "../fhunicode.h"
#include <set>
#include "../../util/session.h"
#include "../../common/registry/simhistory.h"
#include "../../util/platform/openexternal.h"
#include "../../util/platform/executablepath.h"
#include "../../io/extensionprovider.h"
#include "fhchart.h"
#include "../fhdebugger.h"
#include "../layers/geo/maprasterlayer.h"
#include "../../util/platform/filedialog.h"
#include "json/json.hpp"
#include "../../common/registry/clitools.h"
#include "../../scripting/scriptmanager.h"
#include "../../geospatial/geocoordtransform.h"
#include "../../io/iogdalshape.h"
#include "fhhistogram.h"
#include "fhcrs.h"
#include "../layers/geo/fhvectorstyle.h"
#include "../layers/geo/fhsvgicons.h"
#include "../../common/threading/background.h"


// --- small helpers ------------------------------------------------------------------------------------------------------

inline std::string FHLower(std::string s)
{
    std::transform(s.begin(),s.end(),s.begin(),[](unsigned char c){ return (char)(std::tolower(c)); });
    return s;
}

// every word of the query is in the text
inline bool FHMatches(const std::string & text, const std::string & query)
{
    if(query.empty())
    {
        return true;
    }
    std::string hay = FHLower(text);
    std::istringstream is(FHLower(query));
    std::string w;
    while(is >> w)
    {
        if(hay.find(w) == std::string::npos)
        {
            return false;
        }
    }
    return true;
}

// a name as words: rain_mm -> Rain mm, DemFile -> Dem file
inline std::string FHPrettyName(const std::string & n)
{
    // the short names that read better as words
    static const std::pair<const char *,const char *> words[] = {{"dem","Elevation model (DEM)"},{"dtm","Terrain model (DTM)"},{"dsm","Surface model (DSM)"},
                                                                 {"ldd","Drainage directions (LDD)"},{"lu","Land use"},{"ksat","Saturated conductivity"},
                                                                 {"fos","Factor of safety"},{"cfl","Courant number (CFL)"},{"gpu","GPU"}};
    for(const auto & w : words) if(n == w.first) return w.second;
    std::string r;
    for(size_t i = 0; i < n.size(); i++)
    {
        char c = n[i];
        if(c == '_' || c == '-')
        {
            r += ' ';
            continue;
        }
        if(i > 0 && std::isupper((unsigned char)c) && std::islower((unsigned char)n[i-1]))
        {
            r += ' ';
            r += (char)(std::tolower((unsigned char)c));
            continue;
        }
        r += c;
    }
    if(!r.empty())
    {
        r[0] = (char)(std::toupper((unsigned char)r[0]));
    }
    return r;
}

// the first sentence of a description (the rest is shown when asked for)
inline std::string FHFirstSentence(const std::string & d, size_t max_len = 110)
{
    size_t p = d.find(". ");
    std::string r = p == std::string::npos? d : d.substr(0,p + 1);
    size_t nl = r.find('\n');
    if(nl != std::string::npos)
    {
        r = r.substr(0,nl);
    }
    if(r.size() > max_len)
    {
        // cut after a clause (, ; :) or else between words, never inside an open bracket, with an ellipsis
        std::string c = r.substr(0,max_len - 1);
        size_t cut = c.find_last_of(",;:");
        if(cut == std::string::npos || cut < max_len / 2) cut = c.rfind(' ');
        if(cut != std::string::npos && cut > max_len / 3) c = c.substr(0,cut);
        size_t open = c.rfind('(');
        if(open != std::string::npos && c.find(')',open) == std::string::npos && open > max_len / 3) c = c.substr(0,open);
        while(!c.empty() && (c.back() == ' ' || c.back() == ',' || c.back() == ';' || c.back() == ':')) c.pop_back();
        r = c + "\xe2\x80\xa6";
    }
    return r;
}

inline const char * FHKindIcon(DataKind k)
{
    switch(k)
    {
        case DataKind::Raster: return ICON_LC_GRID_3X3;
        case DataKind::Vector: return ICON_LC_SHAPES;
        case DataKind::Table: return ICON_LC_TABLE;
        case DataKind::Text: return ICON_LC_FILE_TEXT;
        case DataKind::State: return ICON_LC_ACTIVITY;
        default: return ICON_LC_BOX;
    }
}

inline std::string FHTimeText(double seconds)
{
    char b[64];
    if(seconds < 60.0)
    {
        std::snprintf(b,sizeof(b),"%.0f s",seconds);
    }else if(seconds < 3600.0)
    {
        std::snprintf(b,sizeof(b),"%d min %02d s",(int)(seconds/60.0),(int)(std::fmod(seconds,60.0)));
    }else
    {
        std::snprintf(b,sizeof(b),"%d h %02d min",(int)(seconds/3600.0),(int)(std::fmod(seconds,3600.0)/60.0));
    }
    return b;
}

// a label above a field, with the description as a tooltip on a small info icon
inline void FHFieldLabel(const std::string & label, const std::string & description, bool required)
{
    const FHUI::Palette & c = FHUI::Colors();
    // the label in the regular weight (the titles of the parts of a form are bold)
    ImGui::TextUnformatted(label.c_str());
    if(required)
    {
        ImGui::SameLine(0,2);
        ImGui::TextColored(c.error,"*");
    }
    if(!description.empty())
    {
        ImGui::SameLine();
        ImGui::TextColored(c.text_disabled,"%s",ICON_LC_INFO);
        if(ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
        {
            FHUI::ShowTooltip(description);
        }
    }
}

// a row of buttons where one is selected (segmented control), returns the clicked index or -1
// a dialog of a fixed width with room around its fields (labels above the fields, the buttons at the bottom right)
inline bool FHBeginDialog(const char * title, float width)
{
    float s = FHUI::Scale();
    ImGui::SetNextWindowSize(ImVec2(width * s,0.0f),ImGuiCond_Always);
    FHUI::CenterNextWindow();
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(20.0f * s,16.0f * s));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding,10.0f * s);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,ImVec2(8.0f * s,7.0f * s));
    bool open = ImGui::BeginPopupModal(title,nullptr,ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings);
    if(!open)
    {
        ImGui::PopStyleVar(3);
    }
    return open;
}

inline void FHEndDialog()
{
    ImGui::EndPopup();
    ImGui::PopStyleVar(3);
}

// the label of a field of a dialog (above it), the field takes the width
inline void FHDialogLabel(const char * label, const char * tip = nullptr)
{
    const FHUI::Palette & c = FHUI::Colors();
    ImGui::Spacing();
    ImGui::PushFont(FHUI::Font(FHUI::FontSmall));
    ImGui::TextColored(c.text_secondary,"%s",label);
    ImGui::PopFont();
    if(tip != nullptr)
    {
        FHUI::Tooltip(tip);
    }
    ImGui::SetNextItemWidth(-1.0f);
}

// the buttons of a dialog at the bottom right: the action and Cancel; 1 for the action, 2 for cancel
inline int FHDialogButtons(const char * action, bool enabled = true)
{
    float s = FHUI::Scale();
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();
    float bw = 110.0f * s, cw = 90.0f * s;
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.0f,ImGui::GetContentRegionAvail().x - bw - cw - 8.0f * s));
    int r = 0;
    if(FHUI::SecondaryButton("Cancel",ImVec2(cw,0)))
    {
        r = 2;
    }
    ImGui::SameLine(0,8.0f * s);
    ImGui::BeginDisabled(!enabled);
    if(FHUI::PrimaryButton(action,ImVec2(bw,0)))
    {
        r = 1;
    }
    ImGui::EndDisabled();
    return r;
}

// a small rounded label that is on or off (a switch that takes little room), true when clicked
inline bool FHChip(const char * label, bool on, const char * tip = nullptr)
{
    const FHUI::Palette & c = FHUI::Colors();
    float s = FHUI::Scale();
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding,10.0f * s);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,ImVec2(9.0f * s,3.0f * s));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize,1.0f);
    ImGui::PushStyleColor(ImGuiCol_Button,on? c.accent_soft : c.surface);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered,on? c.accent_soft : c.surface_hover);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive,c.accent_soft);
    ImGui::PushStyleColor(ImGuiCol_Border,on? c.accent : c.border);
    ImGui::PushStyleColor(ImGuiCol_Text,on? c.accent : c.text);
    bool r = ImGui::Button(label);
    ImGui::PopStyleColor(5);
    ImGui::PopStyleVar(3);
    if(tip != nullptr)
    {
        FHUI::Tooltip(tip);
    }
    return r;
}

// the next chip on the same line when it fits, else on a new line
inline void FHChipSameLine(float spacing, const char * next_label)
{
    float s = FHUI::Scale();
    float need = ImGui::CalcTextSize(next_label).x + 18.0f * s + spacing;
    float right = ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x;
    if(ImGui::GetItemRectMax().x + need < right)
    {
        ImGui::SameLine(0,spacing);
    }
}

// the flood processes as switches (heavy rain, rivers, sea, dam break), combined into one text as the models read it
// (flashflood+fluvialflood); at least one stays on; true when changed
inline bool FHProcessChips(std::string & text)
{
    float s = FHUI::Scale();
    struct Proc { const char * key; const char * icon; const char * label; const char * tip; };
    static const Proc procs[] = {
        {"flashflood",ICON_LC_CLOUD_RAIN,"Heavy rain","Flash floods: the design rainfall of the return period on the area"},
        {"fluvialflood",ICON_LC_WAVES,"Rivers","River floods: the discharge of the rivers that flow into the area, for the return period"},
        {"coastal",ICON_LC_ANCHOR,"Sea","Coastal floods: the sea level of a storm surge of the return period at the coast"},
        {"dambreak",ICON_LC_BRICK_WALL,"Dam break","The breach of dams: set the dams under Boundary conditions (Dam break)"}};
    std::string cur = text.empty()? std::string("flashflood") : text;
    // other parts of the text, such as a climate scenario, stay
    std::string rest;
    {
        std::stringstream ss(cur);
        std::string tok;
        while(std::getline(ss,tok,'+'))
        {
            bool known = false;
            for(const Proc & pr : procs) known = known || tok == pr.key;
            if(!known && !tok.empty()) rest += "+" + tok;
        }
    }
    bool first = true, changed = false;
    std::vector<std::string> on;
    for(const Proc & pr : procs)
    {
        bool is_on = cur.find(pr.key) != std::string::npos;
        std::string lbl = std::string(pr.icon) + "  " + pr.label;
        if(!first) FHChipSameLine(6.0f * s,lbl.c_str());
        first = false;
        if(FHChip(lbl.c_str(),is_on,pr.tip)) { is_on = !is_on; changed = true; }
        if(is_on) on.push_back(pr.key);
    }
    if(on.empty()) on.push_back("flashflood");
    std::string out;
    for(const std::string & k : on) out += (out.empty()? "" : "+") + k;
    out += rest;
    text = out;
    return changed;
}

std::string FHHazardOfTool(const std::string & tool_id);
// the automatic hazard and scenario forms of the models (AutoHazard*, AutoScenario*): simple by default, as the website
inline bool FHIsAutoHazardForm(const std::string & tool_id)
{
    return tool_id.rfind("AutoHazard",0) == 0 || tool_id.rfind("AutoScenario",0) == 0 || tool_id.rfind("AutoForecast",0) == 0;
}
// the kind of an automatic hazard form (0 the hazard, 1 a scenario, 2 a forecast, -1 not one) and the model (Flood, Wind)
inline int FHAutoHazardKind(const std::string & tool_id, std::string * model = nullptr)
{
    static const char * pre[] = {"AutoHazard","AutoScenario","AutoForecast"};
    for(int k = 0; k < 3; k++)
    {
        std::string p = pre[k];
        if(tool_id.rfind(p,0) == 0)
        {
            if(model != nullptr) *model = tool_id.substr(p.size());
            return k;
        }
    }
    return -1;
}
// the name of a hazard as the ribbon and the forms show it (FastSlide, Slide: Landslide; Coast: Coastal)
std::string FHHazardLabel(std::string shortname);
// the open dialog for data on the map: rasters, vectors, images, tile archives and tables (fhpanelsform.cpp)
std::vector<std::string> FHOpenDataFiles();

// a histogram of values with the range of the colors marked, and buttons that set the range from it: all values,
// 2 to 98 %, 5 to 95 %; true when the range was changed (mn and mx); view_clicked: the "view" button was pressed (the
// caller makes the histogram of the cells in view and calls again); the two lines of the range can be dragged with the
// mouse: the range changes while dragging (dragging: true then, and false in the frame the line is let go)
inline bool FHHistogramRange(const char * id, const FHHistogram & H, double & mn, double & mx, bool show_view, bool * view_clicked = nullptr, bool in_view = false, bool * dragging = nullptr)
{
    const FHUI::Palette & c = FHUI::Colors();
    float s = FHUI::Scale();
    bool changed = false;
    if(view_clicked) *view_clicked = false;
    if(dragging) *dragging = false;
    if(!H.valid || H.counts.empty())
    {
        return false;
    }
    ImGui::PushID(id);
    float w = ImGui::GetContentRegionAvail().x - 8.0f * s;
    float h = 42.0f * s;
    ImVec2 a = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton("##hist",ImVec2(w,h));
    ImDrawList * dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(a,ImVec2(a.x + w,a.y + h),ImGui::ColorConvertFloat4ToU32(c.surface),3.0f * s);
    float cmax = 1.0f;
    for(float v : H.counts) cmax = std::max(cmax,v);
    int nb = (int)(H.counts.size());
    double span = H.mx > H.mn? H.mx - H.mn : 1.0;
    //the range of the colors: shaded behind the bars
    double rmn = mn, rmx = mx;
    if(rmn == 0.0 && rmx == 0.0) { rmn = H.mn; rmx = H.mx; }
    float xa = a.x + (float)(std::clamp((rmn - H.mn)/span,0.0,1.0)) * w, xb = a.x + (float)(std::clamp((rmx - H.mn)/span,0.0,1.0)) * w;
    //dragging the lines of the range: the nearest line is taken when the mouse is pressed (1 the minimum, 2 the maximum)
    {
        ImGuiStorage * stor = ImGui::GetStateStorage();
        ImGuiID did = ImGui::GetID("##histdrag");
        int drag = stor->GetInt(did,0);
        float mxp = ImGui::GetIO().MousePos.x;
        bool near_line = std::min(std::fabs(mxp - xa),std::fabs(mxp - xb)) < 6.0f * s;
        if(ImGui::IsItemActivated())
        {
            drag = std::fabs(mxp - xa) <= std::fabs(mxp - xb)? 1 : 2;
            // both lines at one place: the one on the side the mouse is
            if(std::fabs(xa - xb) < 1.0f) drag = mxp < xa? 1 : 2;
            stor->SetInt(did,drag);
        }
        if(drag != 0 && ImGui::IsItemActive())
        {
            double v = H.mn + span * std::clamp((double)((mxp - a.x)/w),0.0,1.0);
            // the two lines keep a small distance: the range is never empty
            double gap = span * 1e-3;
            if(drag == 1) rmn = std::min(v,rmx - gap);
            else rmx = std::max(v,rmn + gap);
            if(rmn != mn || rmx != mx)
            {
                mn = rmn;
                mx = rmx;
                changed = true;
            }
            if(dragging) *dragging = true;
            ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
            ImGui::SetTooltip("%s %.4g",drag == 1? "Minimum" : "Maximum",drag == 1? rmn : rmx);
            xa = a.x + (float)(std::clamp((rmn - H.mn)/span,0.0,1.0)) * w;
            xb = a.x + (float)(std::clamp((rmx - H.mn)/span,0.0,1.0)) * w;
        }else if(drag != 0)
        {
            //let go: changed once more without dragging, so the caller can note the new range
            stor->SetInt(did,0);
            changed = true;
        }else if(ImGui::IsItemHovered() && near_line)
        {
            ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
        }
    }
    dl->AddRectFilled(ImVec2(xa,a.y),ImVec2(std::max(xa + 1.0f,xb),a.y + h),ImGui::ColorConvertFloat4ToU32(c.accent_soft));
    for(int b = 0; b < nb; b++)
    {
        // square root of the counts: the small classes stay visible
        float f = std::sqrt(H.counts[(size_t)(b)]/cmax);
        float x0 = a.x + w * b/nb, x1 = a.x + w * (b + 1)/nb - 1.0f;
        dl->AddRectFilled(ImVec2(x0,a.y + h - 2.0f * s - f * (h - 4.0f * s)),ImVec2(std::max(x0 + 1.0f,x1),a.y + h - 2.0f * s),ImGui::ColorConvertFloat4ToU32(c.accent));
    }
    dl->AddLine(ImVec2(xa,a.y),ImVec2(xa,a.y + h),ImGui::ColorConvertFloat4ToU32(c.text),1.5f * s);
    dl->AddLine(ImVec2(xb,a.y),ImVec2(xb,a.y + h),ImGui::ColorConvertFloat4ToU32(c.text),1.5f * s);
    if(ImGui::IsItemHovered() && !ImGui::IsItemActive())
    {
        float fx = std::clamp((ImGui::GetIO().MousePos.x - a.x)/w,0.0f,0.999f);
        int b = (int)(fx * nb);
        double v0 = H.mn + span * b/nb, v1 = H.mn + span * (b + 1)/nb;
        ImGui::SetTooltip("%.4g to %.4g: %.0f%s\nAll: %.4g to %.4g, mean %.4g (%zu values%s)",v0,v1,H.counts[(size_t)(b)],H.n > H.sorted.size()? " (sampled)" : "",H.mn,H.mx,H.mean,H.n,in_view? ", in view" : "");
    }
    auto set = [&](double p0, double p1)
    {
        double a0 = 0.0, a1 = 0.0;
        if(FHRangeFromHistogram(H,p0,p1,a0,a1)) { mn = a0; mx = a1; changed = true; }
    };
    // the range: all values, symmetric percentiles, the inner half, or the mean and two standard deviations
    struct Q { const char * label; double lo, hi; };
    static const Q qs[] = {{"Min-max",0.0,100.0},{"0.5-99.5 %",0.5,99.5},{"1-99 %",1.0,99.0},{"2-98 %",2.0,98.0},{"5-95 %",5.0,95.0},{"10-90 %",10.0,90.0},{"25-75 %",25.0,75.0}};
    bool first = true;
    for(const Q & q : qs)
    {
        if(!first) FHChipSameLine(4.0f * s,q.label);
        first = false;
        char tip[128];
        std::snprintf(tip,sizeof(tip),"The range of the colors: %.4g to %.4g (percentiles %.1f to %.1f)",H.Percentile(q.lo),H.Percentile(q.hi),q.lo,q.hi);
        if(FHChip(q.label,false,tip)) set(q.lo,q.hi);
    }
    {
        double sd = 0.0;
        for(float v : H.sorted) sd += (v - H.mean) * (v - H.mean);
        sd = H.sorted.size() > 1? std::sqrt(sd/(double)(H.sorted.size() - 1)) : 0.0;
        FHChipSameLine(4.0f * s,"Mean \xc2\xb1 2 sd");
        if(FHChip("Mean \xc2\xb1 2 sd",false,"The range of the colors: the mean minus and plus two standard deviations") && sd > 0.0)
        {
            mn = H.mean - 2.0 * sd;
            mx = H.mean + 2.0 * sd;
            changed = true;
        }
    }
    if(show_view)
    {
        FHChipSameLine(4.0f * s,ICON_LC_REFRESH_CW " View");
        if(FHChip(ICON_LC_REFRESH_CW " View",in_view,"The range of the colors from the cells in the map view (2 to 98 %): press again after moving the map"))
        {
            if(view_clicked) *view_clicked = true;
        }
    }
    ImGui::PopID();
    return changed;
}

inline int FHSegmented(const char * id, const std::vector<std::string> & items, int selected, float width = -1.0f)
{
    const FHUI::Palette & c = FHUI::Colors();
    float s = FHUI::Scale();
    ImGui::PushID(id);
    float w = width > 0? width : ImGui::GetContentRegionAvail().x;
    float bw = (w - 4.0f * s)/std::max<size_t>(1,items.size());
    ImVec2 p = ImGui::GetCursorScreenPos();
    float h = ImGui::GetFrameHeight();
    ImDrawList * dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(p,ImVec2(p.x + w,p.y + h + 4.0f * s),ImGui::ColorConvertFloat4ToU32(c.background),8.0f * s);
    int ret = -1;
    for(size_t i = 0; i < items.size(); i++)
    {
        ImVec2 a(p.x + 2.0f * s + bw * i,p.y + 2.0f * s);
        ImGui::SetCursorScreenPos(a);
        ImGui::PushID((int)(i));
        if(ImGui::InvisibleButton("##seg",ImVec2(bw,h)))
        {
            ret = (int)(i);
        }
        bool hov = ImGui::IsItemHovered();
        ImGui::PopID();
        if((int)(i) == selected)
        {
            dl->AddRectFilled(a,ImVec2(a.x + bw,a.y + h),ImGui::ColorConvertFloat4ToU32(c.surface),6.0f * s);
            dl->AddRect(a,ImVec2(a.x + bw,a.y + h),ImGui::ColorConvertFloat4ToU32(c.border),6.0f * s);
        }
        std::string itx = fhi18n::Text(items[i].c_str());
        ImVec2 ts = ImGui::CalcTextSize(itx.c_str());
        ImVec4 tc = (int)(i) == selected? c.text : (hov? c.text : c.text_secondary);
        dl->AddText(ImVec2(a.x + (bw - ts.x) * 0.5f,a.y + (h - ts.y) * 0.5f),ImGui::ColorConvertFloat4ToU32(tc),itx.c_str());
    }
    ImGui::SetCursorScreenPos(ImVec2(p.x,p.y + h + 4.0f * s));
    ImGui::Dummy(ImVec2(w,2.0f * s));
    ImGui::PopID();
    return ret;
}

// --- autocomplete of the script editor -----------------------------------------------------------------------------------

struct FHRefFunction;
struct FHRefType;
const std::vector<FHRefFunction> & FHFunctions();
const std::vector<FHRefType> & FHTypes();
void FHAutoComplete(TextEditor::AutoCompleteState & st);

inline TextEditor::AutoCompleteConfig * FHAutoCompleteConfig()
{
    static TextEditor::AutoCompleteConfig cfg;
    static bool init = false;
    if(!init)
    {
        init = true;
        cfg.triggerOnTyping = true;
        cfg.triggerOnShortcut = true;
        cfg.suggestionWidth = 60;
        cfg.triggerDelay = std::chrono::milliseconds(120);
        cfg.callback = FHAutoComplete;
    }
    return &cfg;
}


// --- lists of the user (recent and pinned tools, options used before), kept in the settings ---------------------------

// a list of the settings ("a,b,c")
inline std::vector<std::string> FHSettingList(const std::string & key)
{
    std::vector<std::string> v;
    std::stringstream ss(GeneralSettingsManager::getInstance().getSetting<std::string>(key,""));
    std::string t;
    while(std::getline(ss,t,',')) if(!t.empty()) v.push_back(t);
    return v;
}

inline void FHSetSettingList(const std::string & key, const std::vector<std::string> & v)
{
    std::string s;
    for(const std::string & t : v) s += (s.empty()? "" : ",") + t;
    GeneralSettingsManager::getInstance().setSetting<std::string>(key,s);
}

// puts id first in a list of at most max (the most recent first)
inline void FHRememberRecent(const std::string & key, const std::string & id, size_t max = 8)
{
    std::vector<std::string> v = FHSettingList(key);
    v.erase(std::remove(v.begin(),v.end(),id),v.end());
    v.insert(v.begin(),id);
    if(v.size() > max) v.resize(max);
    FHSetSettingList(key,v);
}

inline bool FHInSettingList(const std::string & key, const std::string & id)
{
    std::vector<std::string> v = FHSettingList(key);
    return std::find(v.begin(),v.end(),id) != v.end();
}

// adds or removes id (pinned tools)
inline void FHToggleInSettingList(const std::string & key, const std::string & id)
{
    std::vector<std::string> v = FHSettingList(key);
    auto it = std::find(v.begin(),v.end(),id);
    if(it != v.end()) v.erase(it); else v.push_back(id);
    FHSetSettingList(key,v);
}

// --- shape specifications of the tool forms (also used by the custom simulation) -------------------------------------

struct FHShapeAttrSpec
{
    std::string key;
    std::string label;
    std::vector<std::string> aliases;
    std::string default_value;
    bool numeric = true;
};

struct FHShapeSpec
{
    bool is_shape = false;
    std::vector<FHShapeAttrSpec> attrs;
};

inline FHShapeSpec FHGetShapeSpec(const ToolParam & p)
{
    FHShapeSpec s;
    std::string nm = FHLower(p.name);
    if(nm.size() > 3 && nm.rfind("out") == nm.size() - 3)
    {
        return s;
    }
    if(p.type == ParamType::Data && p.data_type == "ShapeFile")
    {
        s.is_shape = true;
    }else if(p.type == ParamType::File || p.type == ParamType::Text)
    {
        std::string desc = FHLower(p.description);
        if(nm == "bcond" || nm == "dams" || nm == "barriers" || nm == "channels" || nm == "adaptations" ||
           nm == "obs_q" || nm == "obs_wh" || nm == "obs_flood" || nm == "hydrograph_p" ||
           desc.find("geojson") != std::string::npos || desc.find("shapefile") != std::string::npos ||
           desc.find("vector") != std::string::npos || desc.find("points with") != std::string::npos)
        {
            s.is_shape = true;
        }
    }
    if(!s.is_shape)
    {
        return s;
    }
    if(nm == "dams")
    {
        s.is_shape = true;
        s.attrs = {
            {"height","Dam height (m)",{"height","h","dam_height"},"10",true},
            {"area","Drainage area (km2, 0: estimate)",{"area","da","drainage","drainage_area"},"0",true}
        };
    }else if(nm == "bcond")
    {
        s.attrs = {
            {"discharge","Discharge (m3/s)",{"discharge","q","q_m3s","inflow","flow"},"10",true},
            {"area","Drainage area (km2, 0: estimate)",{"area","da","drainage","drainage_area"},"0",true},
            {"block_region","Block region (0..1)",{"block_region","block","autoblock"},"1",true}
        };
    }else if(nm == "barriers")
    {
        s.attrs = {
            {"height","Barrier height (m)",{"height","h","elev"},"10",true}
        };
    }else if(nm == "channels")
    {
        s.attrs = {
            {"width","Width (m)",{"width","w"},"5",true},
            {"depth","Depth (m)",{"depth","d"},"2",true},
            {"manning","Manning n",{"manning","n","man"},"-1",true},
            {"angle","Side wall angle (deg)",{"angle","ang"},"90",true}
        };
    }else if(nm == "adaptations")
    {
        s.attrs = {
            {"elev_add","Elevation delta (m)",{"elev_add","elevation_add","elev","elevation"},"-1",true},
            {"man","Manning n",{"man","manning"},"-1",true},
            {"ksat","Infiltration (mm/h)",{"ksat","inf"},"-1",true},
            {"rain","Rainfall (mm/h)",{"rain","precipitation"},"-1",true}
        };
    }else if(nm == "obs_q")
    {
        s.attrs = {
            {"discharge","Observed discharge (m3/s)",{"discharge","q","obs_q","val"},"0",true}
        };
    }else if(nm == "obs_wh")
    {
        s.attrs = {
            {"wh","Observed depth (m)",{"wh","depth","h","obs_wh","val"},"0",true}
        };
    }
    return s;
}

inline void FHAutoMatchShapeAttributes(ShapeFile * sf, const FHShapeSpec & spec, std::map<std::string,std::string> & attr_map)
{
    if(sf == nullptr || sf->GetLayerCount() == 0) return;
    ShapeLayer * sl = sf->GetLayer(0);
    if(sl == nullptr) return;
    int na = sl->GetNumberOfAttributes();
    for(const FHShapeAttrSpec & a : spec.attrs)
    {
        if(!attr_map[a.key].empty()) continue;
        std::string best;
        //exact alias match first, then substring match
        for(const std::string & al : a.aliases)
        {
            for(int i = 0; i < na; i++)
            {
                std::string col = sl->GetAttributeName(i);
                if(FHLower(col) == al) { best = col; break; }
            }
            if(!best.empty()) break;
        }
        if(best.empty())
        {
            for(const std::string & al : a.aliases)
            {
                for(int i = 0; i < na; i++)
                {
                    std::string col = sl->GetAttributeName(i);
                    if(FHLower(col).find(al) != std::string::npos) { best = col; break; }
                }
                if(!best.empty()) break;
            }
        }
        if(!best.empty()) attr_map[a.key] = best;
    }
}

inline std::string FHMaterializeShapeField(const ToolParam & p, const std::string & shape_source,
    const std::map<std::string,std::string> & attr_map, const std::vector<FHShell::ShapePoint> & points,
    const FHShapeSpec & spec)
{
    static size_t s_Counter = 0;
    std::unique_ptr<ShapeFile> out(new ShapeFile());
    GeoProjection wgs84 = GeoProjection::GetFromEPSG(4326);
    out->SetProjection(wgs84);
    ShapeLayer * outl = new ShapeLayer();
    out->AddLayer(outl);

    std::vector<int> attr_idx;
    for(const FHShapeAttrSpec & a : spec.attrs)
    {
        attr_idx.push_back(outl->AddAttribute(a.key,a.numeric? ATTRIBUTE_TYPE_FLOAT64 : ATTRIBUTE_TYPE_STRING));
    }

    if(!shape_source.empty())
    {
        std::shared_ptr<DataItem> di = GetDataCatalog().Find(shape_source);
        ShapeFile * src = di? di->As<ShapeFile>() : nullptr;
        if(src != nullptr && src->GetLayerCount() > 0)
        {
            GeoProjection src_proj = src->GetProjection();
            std::unique_ptr<GeoCoordTransformer> tr;
            if(src_proj.IsValid() && !src_proj.IsEqualTo(wgs84))
            {
                tr.reset(GeoCoordTransformer::GetCoordTransformer(src_proj,wgs84));
            }
            for(int li = 0; li < src->GetLayerCount(); li++)
            {
                ShapeLayer * sl = src->GetLayer(li);
                if(sl == nullptr) continue;
                std::vector<int> mapped_col(spec.attrs.size(),-1);
                for(size_t ai = 0; ai < spec.attrs.size(); ai++)
                {
                    auto mit = attr_map.find(spec.attrs[ai].key);
                    std::string col = (mit != attr_map.end())? mit->second : "";
                    if(!col.empty())
                    {
                        for(int c = 0; c < sl->GetNumberOfAttributes(); c++)
                        {
                            if(sl->GetAttributeName(c) == col) { mapped_col[ai] = c; break; }
                        }
                    }
                }
                for(int fi = 0; fi < sl->GetFeatureCount(); fi++)
                {
                    Feature * fsrc = sl->GetFeature(fi);
                    if(fsrc == nullptr) continue;
                    Feature * fcopy = fsrc->Copy();
                    if(tr)
                    {
                        for(int si = 0; si < fcopy->GetShapeCount(); si++)
                        {
                            LSMShape * sh = fcopy->GetShape(si);
                            if(sh == nullptr) continue;
                            for(int vi = 0; vi < sh->GetVertexCount(); vi++)
                            {
                                double * xv = nullptr, * yv = nullptr;
                                sh->GetVertexP(vi,&xv,&yv);
                                if(xv && yv)
                                {
                                    LSMVector2 tp = tr->Transform(LSMVector2(*xv,*yv));
                                    *xv = tp.x;
                                    *yv = tp.y;
                                }
                            }
                        }
                    }
                    int fid = outl->AddFeature(fcopy);
                    for(size_t ai = 0; ai < spec.attrs.size(); ai++)
                    {
                        std::string val = spec.attrs[ai].default_value;
                        if(mapped_col[ai] >= 0)
                        {
                            std::string sv = sl->GetAttributeValue(mapped_col[ai],fi);
                            if(!sv.empty()) val = sv;
                        }
                        if(spec.attrs[ai].numeric)
                        {
                            double d = 0.0;
                            try { d = std::stod(val); } catch(...) { d = 0.0; }
                            outl->SetFeatureAttribute(fid,attr_idx[ai],d);
                        }else
                        {
                            outl->SetFeatureAttribute(fid,attr_idx[ai],val);
                        }
                    }
                }
            }
        }
    }

    //barriers and channels clicked on the map: one line through the points (the values of the first point)
    bool as_line = (FHLower(p.name) == "barriers" || FHLower(p.name) == "channels") && points.size() >= 2;
    for(size_t pi = 0; pi < points.size(); pi++)
    {
        const FHShell::ShapePoint & pt = points[pi];
        if(as_line && pi > 0)
        {
            break;
        }
        Feature * feat = new Feature();
        if(as_line)
        {
            LSMLine * line = new LSMLine();
            for(const FHShell::ShapePoint & q : points)
            {
                line->AddVertex(q.lon,q.lat);
            }
            feat->AddShape(line);
        }else
        {
            feat->AddShape(new LSMPoint(pt.lon,pt.lat));
        }
        int fid = outl->AddFeature(feat);
        for(size_t ai = 0; ai < spec.attrs.size(); ai++)
        {
            auto ait = pt.attrs.find(spec.attrs[ai].key);
            std::string val = (ait != pt.attrs.end() && !ait->second.empty())? ait->second : spec.attrs[ai].default_value;
            if(spec.attrs[ai].numeric)
            {
                double d = 0.0;
                try { d = std::stod(val); } catch(...) { d = 0.0; }
                outl->SetFeatureAttribute(fid,attr_idx[ai],d);
            }else
            {
                outl->SetFeatureAttribute(fid,attr_idx[ai],val);
            }
        }
    }

    std::filesystem::path dir = std::filesystem::temp_directory_path();
    std::string fname = "fh_shape_" + p.name + "_" + std::to_string(++s_Counter) + ".geojson";
    std::string out_path = (dir / fname).string();
    SaveVector(out.get(),out_path,"GeoJSON",false);
    return out_path;
}


// --- the reference of the functions (fhpanelsreference.cpp) ------------------------------------------------------------

struct FHRefFunction
{
    std::string name;
    std::string decl;
    std::string group;
    std::string description;
    std::vector<std::string> param_names;
    std::vector<std::string> param_types;
    std::vector<std::string> param_desc;
    std::string returns;
};

struct FHRefType
{
    std::string name;
    std::string description;
    std::vector<std::string> methods;
};

#endif // FHPANELSSHARED_H
