#include "../../common/defines.h"

#if FF_HAS_VISUAL

#include "fhtimeline.h"
#include "fhpanelsshared.h"
#include "../../experimental/multihazard/mhstorm.h"

#include <cfloat>

namespace
{
using fhexp::multihazard::Storm;
using fhexp::multihazard::StormStep;

// a value and a time of a strip on the screen
struct StripAxes
{
    ImVec2 a, b;          // the corners
    double t0, t1;
    float X(double t) const { return a.x + (float)((t - t0) / std::max(1e-9,t1 - t0)) * (b.x - a.x); }
    double T(float x) const { return t0 + (t1 - t0) * std::clamp((x - a.x) / std::max(1.0f,b.x - a.x),0.0f,1.0f); }
    // up: from the bottom (a line), else down from the top (rain)
    float Y(double v, double top, bool up) const
    {
        float f = (float)(std::clamp(v / std::max(1e-9,top),0.0,1.0)) * 0.86f * (b.y - a.y);
        return up? b.y - f : a.y + f;
    }
};

// the top of an axis: a little more than the largest value, in round numbers
double RoundTop(double v)
{
    if(v <= 0.0) return 1.0;
    double p = std::pow(10.0,std::floor(std::log10(v)));
    for(double k : {1.0,1.5,2.0,3.0,4.0,5.0,6.0,8.0,10.0}) if(k * p >= v) return k * p;
    return 10.0 * p;
}

ImU32 Fade(const ImVec4 & c, float alpha) { return ImGui::ColorConvertFloat4ToU32(ImVec4(c.x,c.y,c.z,c.w * alpha)); }

ImVec4 CurveColor(size_t i)
{
    const FHUI::Palette & c = FHUI::Colors();
    return i == 0? c.accent : (i == 1? c.text : c.warning);
}

void DrawFrame(ImDrawList * dl, const StripAxes & ax)
{
    const FHUI::Palette & c = FHUI::Colors();
    dl->AddRectFilled(ax.a,ax.b,ImGui::ColorConvertFloat4ToU32(c.surface),4.0f * FHUI::Scale());
    dl->AddRect(ax.a,ax.b,ImGui::ColorConvertFloat4ToU32(c.border),4.0f * FHUI::Scale());
}

void DrawSteps(ImDrawList * dl, const StripAxes & ax, const std::vector<double> & t, const std::vector<double> & v, double top, const ImVec4 & color)
{
    for(size_t i = 0; i < t.size(); i++)
    {
        float x0 = ax.X(t[i]), x1 = i + 1 < t.size()? ax.X(t[i + 1]) : ax.b.x;
        if(v[i] > 0.0 && x1 > x0) dl->AddRectFilled(ImVec2(x0,ax.a.y),ImVec2(x1,ax.Y(v[i],top,false)),Fade(color,0.35f));
    }
}

void DrawLine(ImDrawList * dl, const StripAxes & ax, const std::vector<double> & t, const std::vector<double> & v, double top, const ImVec4 & color)
{
    std::vector<ImVec2> p;
    for(size_t i = 0; i < t.size(); i++) p.push_back(ImVec2(ax.X(t[i]),ax.Y(v[i],top,true)));
    dl->AddPolyline(p.data(),(int)(p.size()),Fade(color,0.9f),0,1.8f * FHUI::Scale());
}

double ValueAt(const fhalg::HistoryCurve & c, double t)
{
    size_t k = 0;
    while(k + 1 < c.times.size() && c.times[k + 1] <= t) k++;
    if(c.steps || k + 1 >= c.times.size()) return c.values[k];
    double f = std::clamp((t - c.times[k]) / std::max(1e-9,c.times[k + 1] - c.times[k]),0.0,1.0);
    return c.values[k] + f * (c.values[k + 1] - c.values[k]);
}

std::string Clock(double seconds)
{
    int m = (int)(std::lround(seconds / 60.0));
    char b[32];
    std::snprintf(b,sizeof(b),"%d:%02d h",m / 60,m % 60);
    return b;
}

std::string Short(double v)
{
    char b[32];
    std::snprintf(b,sizeof(b),std::fabs(v) >= 100.0 || v == std::floor(v)? "%.0f" : "%.1f",v);
    return b;
}
}

bool FHTimelineStrip(const char * id, const std::vector<fhalg::HistoryCurve> & curves, const std::vector<fhalg::HistoryEvent> & events,
                     double t0, double t1, double & now, float height)
{
    const FHUI::Palette & c = FHUI::Colors();
    float s = FHUI::Scale();
    ImDrawList * dl = ImGui::GetWindowDrawList();
    // the values at the time of the frame, in the colors of the curves
    for(size_t i = 0; i < curves.size(); i++)
    {
        if(i > 0) ImGui::SameLine(0,14.0f * s);
        ImVec2 p = ImGui::GetCursorScreenPos();
        float h = ImGui::GetTextLineHeight();
        dl->AddRectFilled(ImVec2(p.x,p.y + 0.35f * h),ImVec2(p.x + 10.0f * s,p.y + 0.65f * h),ImGui::ColorConvertFloat4ToU32(CurveColor(i)),2.0f * s);
        ImGui::SetCursorScreenPos(ImVec2(p.x + 15.0f * s,p.y));
        ImGui::Text("%s %s %s",curves[i].name.c_str(),Short(ValueAt(curves[i],now)).c_str(),curves[i].unit.c_str());
    }
    StripAxes ax;
    ax.a = ImGui::GetCursorScreenPos();
    ax.b = ImVec2(ax.a.x + ImGui::GetContentRegionAvail().x,ax.a.y + height);
    ax.t0 = t0; ax.t1 = t1;
    ImGui::InvisibleButton(id,ImVec2(ax.b.x - ax.a.x,height));
    bool hovered = ImGui::IsItemHovered(), chosen = false;
    if(ImGui::IsItemActive())
    {
        now = ax.T(ImGui::GetIO().MousePos.x);
        chosen = true;
    }
    DrawFrame(dl,ax);
    for(size_t i = 0; i < curves.size(); i++)
    {
        const fhalg::HistoryCurve & k = curves[i];
        double top = RoundTop(k.values.empty()? 0.0 : *std::max_element(k.values.begin(),k.values.end()));
        if(k.steps) DrawSteps(dl,ax,k.times,k.values,top,CurveColor(i));
        else DrawLine(dl,ax,k.times,k.values,top,CurveColor(i));
    }
    // what happened: marks along the bottom, the one under the mouse in words
    const fhalg::HistoryEvent * under = nullptr;
    float mx = ImGui::GetIO().MousePos.x, best = 5.0f * s;
    for(const fhalg::HistoryEvent & e : events)
    {
        float x = ax.X(e.t);
        dl->AddLine(ImVec2(x,ax.b.y - 9.0f * s),ImVec2(x,ax.b.y - 1.0f * s),Fade(c.warning,0.9f),1.5f * s);
        if(hovered && std::fabs(x - mx) < best) { best = std::fabs(x - mx); under = &e; }
    }
    float x = ax.X(now);
    dl->AddLine(ImVec2(x,ax.a.y),ImVec2(x,ax.b.y),ImGui::ColorConvertFloat4ToU32(c.text),1.5f * s);
    dl->AddTriangleFilled(ImVec2(x - 4.0f * s,ax.a.y),ImVec2(x + 4.0f * s,ax.a.y),ImVec2(x,ax.a.y + 6.0f * s),ImGui::ColorConvertFloat4ToU32(c.text));
    if(hovered)
    {
        double t = ax.T(mx);
        std::string tip = Clock(t);
        for(const fhalg::HistoryCurve & k : curves) tip += "\n" + k.name + ": " + Short(ValueAt(k,t)) + " " + k.unit;
        if(under) tip += "\n" + under->text;
        FHUI::ShowTooltip(tip);
    }
    return chosen;
}

// --- the editor of a storm ------------------------------------------------------------------------------------------------

namespace
{
// the arrow of the wind: it points to where the wind goes
void WindArrow(ImDrawList * dl, ImVec2 at, double from, float r, ImU32 color)
{
    double a = (from + 180.0) * 3.14159265358979 / 180.0;
    ImVec2 d((float)(std::sin(a)),(float)(-std::cos(a))), n(-d.y,d.x);
    ImVec2 tip(at.x + r * d.x,at.y + r * d.y), tail(at.x - r * d.x,at.y - r * d.y);
    dl->AddLine(tail,tip,color,1.4f * FHUI::Scale());
    dl->AddTriangleFilled(tip,ImVec2(tip.x - 0.8f * r * d.x + 0.5f * r * n.x,tip.y - 0.8f * r * d.y + 0.5f * r * n.y),
                          ImVec2(tip.x - 0.8f * r * d.x - 0.5f * r * n.x,tip.y - 0.8f * r * d.y - 0.5f * r * n.y),color);
}

// the strip with points to drag: the wind points (up, down, in time) and the top of every bar of rain
bool StormStrip(Storm & storm, float height)
{
    static int grabbed = -1;            // the row, in a drag
    static bool grabbed_rain = false;
    static double top_rain = 1.0, top_wind = 1.0, end = 1.0;
    const FHUI::Palette & c = FHUI::Colors();
    float s = FHUI::Scale(), arrows = 18.0f * s;
    ImDrawList * dl = ImGui::GetWindowDrawList();
    std::vector<StormStep> & st = storm.steps;
    std::vector<double> t, rain, wind;
    double rain_max = 0.0;
    for(const StormStep & k : st) { t.push_back(k.minutes); rain.push_back(k.rain); wind.push_back(k.wind); rain_max = std::max(rain_max,k.rain); }
    rain.back() = 0.0;
    // the axes stay as they are while a point is dragged
    if(grabbed < 0) { top_rain = RoundTop(std::max(20.0,1.25 * rain_max)); top_wind = RoundTop(std::max(20.0,1.25 * storm.WindMax())); end = storm.Minutes(); }
    StripAxes ax;
    ax.a = ImGui::GetCursorScreenPos();
    ax.b = ImVec2(ax.a.x + ImGui::GetContentRegionAvail().x,ax.a.y + height);
    ax.t0 = 0.0; ax.t1 = end;
    ImGui::InvisibleButton("##strip",ImVec2(ax.b.x - ax.a.x,height + arrows));
    ImVec2 m = ImGui::GetIO().MousePos;
    // what is under the mouse
    int near_row = -1;
    bool near_rain = false;
    if(ImGui::IsItemHovered() || grabbed >= 0)
    {
        float hit = 9.0f * s * FHUI::HitScale(), d = hit;
        for(size_t i = 0; i < st.size(); i++)
        {
            float dw = std::hypot(ax.X(t[i]) - m.x,ax.Y(wind[i],top_wind,true) - m.y);
            if(dw < d) { d = dw; near_row = (int)(i); near_rain = false; }
        }
        for(size_t i = 0; near_row < 0 && i + 1 < st.size(); i++)
            if(m.x > ax.X(t[i]) && m.x < ax.X(t[i + 1]) && std::fabs(ax.Y(rain[i],top_rain,false) - m.y) < 0.7f * hit) { near_row = (int)(i); near_rain = true; }
    }
    bool changed = false;
    if(ImGui::IsItemActivated()) { grabbed = near_row; grabbed_rain = near_rain; }
    if(grabbed >= 0 && grabbed < (int)(st.size()) && ImGui::IsItemActive())
    {
        near_row = grabbed; near_rain = grabbed_rain;
        StormStep & k = st[(size_t)(grabbed)];
        float room = 0.86f * height;
        if(grabbed_rain) k.rain = std::round(top_rain * std::clamp((m.y - ax.a.y) / room,0.0f,1.0f));
        else
        {
            k.wind = std::round(top_wind * std::clamp((ax.b.y - m.y) / room,0.0f,1.0f));
            size_t i = (size_t)(grabbed);
            if(i > 0 && i + 1 < st.size()) k.minutes = std::clamp(std::round(ax.T(m.x)),st[i - 1].minutes + 1.0,std::max(st[i - 1].minutes + 1.0,st[i + 1].minutes - 1.0));
        }
        changed = true;
    }else if(!ImGui::IsItemActive()) grabbed = -1;
    if(near_row >= 0) ImGui::SetMouseCursor(near_rain || near_row == 0 || near_row + 1 == (int)(st.size())? ImGuiMouseCursor_ResizeNS : ImGuiMouseCursor_ResizeAll);

    DrawFrame(dl,ax);
    DrawSteps(dl,ax,t,rain,top_rain,CurveColor(0));
    for(size_t i = 0; i + 1 < st.size(); i++)
    {
        float y = ax.Y(rain[i],top_rain,false);
        bool on = near_rain && near_row == (int)(i);
        dl->AddLine(ImVec2(ax.X(t[i]),y),ImVec2(ax.X(t[i + 1]),y),Fade(c.accent,on? 1.0f : 0.7f),(on? 3.0f : 1.5f) * s);
    }
    DrawLine(dl,ax,t,wind,top_wind,CurveColor(1));
    for(size_t i = 0; i < st.size(); i++)
    {
        ImVec2 p(ax.X(t[i]),ax.Y(wind[i],top_wind,true));
        bool on = !near_rain && near_row == (int)(i);
        dl->AddCircleFilled(p,(on? 6.0f : 4.5f) * s,ImGui::ColorConvertFloat4ToU32(c.surface));
        dl->AddCircle(p,(on? 6.0f : 4.5f) * s,ImGui::ColorConvertFloat4ToU32(on? c.accent : c.text),0,2.0f * s);
        WindArrow(dl,ImVec2(std::clamp(p.x,ax.a.x + 7.0f * s,ax.b.x - 7.0f * s),ax.b.y + 0.5f * arrows),st[i].direction,6.0f * s,ImGui::ColorConvertFloat4ToU32(c.text_secondary));
    }
    if(near_row >= 0)
    {
        const StormStep & k = st[(size_t)(near_row)];
        FHUI::ShowTooltip(near_rain? "Rain " + Short(k.rain) + " mm/h from " + Clock(60.0 * k.minutes) : "Wind " + Short(k.wind) + " m/s at " + Clock(60.0 * k.minutes));
    }
    return changed;
}

// the rows as numbers, with a row more or less
bool StormRows(Storm & storm)
{
    float s = FHUI::Scale();
    bool changed = false;
    int remove = -1, add = -1;
    std::vector<StormStep> & st = storm.steps;
    if(!ImGui::BeginTable("##rows",5,ImGuiTableFlags_SizingStretchProp)) return false;
    static const char * heads[] = {"Minute","mm/h","m/s","From \xc2\xb0"};
    for(const char * h : heads) ImGui::TableSetupColumn(h);
    ImGui::TableSetupColumn("",ImGuiTableColumnFlags_WidthFixed,2.0f * ImGui::GetFrameHeight() + 4.0f * s);
    ImGui::TableHeadersRow();
    for(size_t i = 0; i < st.size(); i++)
    {
        ImGui::PushID((int)(i));
        ImGui::TableNextRow();
        auto number = [&](const char * id, double & v, double speed, double lo, double hi, bool fixed = false)
        {
            ImGui::TableNextColumn();
            ImGui::SetNextItemWidth(-1.0f);
            ImGui::BeginDisabled(fixed);
            if(ImGui::DragScalar(id,ImGuiDataType_Double,&v,(float)(speed),&lo,&hi,"%.4g",ImGuiSliderFlags_AlwaysClamp)) changed = true;
            ImGui::EndDisabled();
        };
        number("##t",st[i].minutes,1.0,i > 0? st[i - 1].minutes + 1.0 : 0.0,i + 1 < st.size()? st[i + 1].minutes - 1.0 : 1e5,i == 0);
        number("##r",st[i].rain,0.5,0.0,1000.0,i + 1 == st.size());
        number("##w",st[i].wind,0.25,0.0,100.0);
        number("##d",st[i].direction,1.0,0.0,360.0);
        ImGui::TableNextColumn();
        if(FHUI::IconButton(ICON_LC_PLUS,"A row after this one",false,ImGui::GetFrameHeight())) add = (int)(i);
        ImGui::SameLine(0,4.0f * s);
        if(st.size() > 2 && i > 0 && FHUI::IconButton(ICON_LC_TRASH_2,"Remove this row",false,ImGui::GetFrameHeight())) remove = (int)(i);
        ImGui::PopID();
    }
    ImGui::EndTable();
    if(add >= 0)
    {
        size_t i = (size_t)(add);
        StormStep k = st[i];
        k.minutes = i + 1 < st.size()? 0.5 * (st[i].minutes + st[i + 1].minutes) : st[i].minutes + 30.0;
        st.insert(st.begin() + (long)(i) + 1,k);
        changed = true;
    }
    if(remove >= 0) { st.erase(st.begin() + remove); changed = true; }
    return changed;
}
}

bool FHStormField(std::string & text)
{
    const FHUI::Palette & c = FHUI::Colors();
    float s = FHUI::Scale();
    struct Preset { const char * name; Storm storm; const char * tip; };
    static const std::vector<Preset> presets = {{"Shower",Storm::Shower(),"A cloudburst of an hour"},
                                                {"Winter storm",Storm::WinterStorm(),"Five hours of strong wind with moderate rain"},
                                                {"Hurricane",Storm::Hurricane(),"Six hours with the eye passing over: the wind drops and comes back from the other side"}};
    bool changed = false;
    if(FHChip("Constant",text.empty(),"The same rain and wind for the whole run")) { changed = !text.empty(); text.clear(); }
    for(const Preset & p : presets)
    {
        FHChipSameLine(4.0f * s,p.name);
        if(FHChip(p.name,text == p.storm.Text(),p.tip)) { text = p.storm.Text(); changed = true; }
    }
    if(text.empty()) return changed;
    Storm storm;
    std::string err;
    if(!Storm::Parse(text,storm,err))
    {
        // a text of a script or a file that is not right: to repair as text
        if(ImGui::InputText("##storm",&text)) changed = true;
        ImGui::PushTextWrapPos(0);
        ImGui::TextColored(c.error,"%s  %s",ICON_LC_CIRCLE_ALERT,err.c_str());
        ImGui::PopTextWrapPos();
        return changed;
    }
    bool edited = StormStrip(storm,110.0f * s);
    // the numbers in the colors of the strip
    ImGui::TextColored(c.text_secondary,"%s",Clock(60.0 * storm.Minutes()).c_str());
    ImGui::SameLine(0,10.0f * s);
    ImGui::TextColored(CurveColor(0),"%s mm of rain",Short(std::round(storm.RainTotal())).c_str());
    ImGui::SameLine(0,10.0f * s);
    ImGui::TextColored(CurveColor(1),"wind up to %s m/s",Short(storm.WindMax()).c_str());
    if(ImGui::TreeNodeEx("Numbers",ImGuiTreeNodeFlags_SpanAvailWidth))
    {
        edited = StormRows(storm) || edited;
        ImGui::TreePop();
    }
    if(edited) { text = storm.Text(); changed = true; }
    return changed;
}

#endif
