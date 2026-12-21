// The weather view: our forecasts (the ECMWF runs of FastDataProcessing) of rain, wind and temperature for the coming
// days on the map, with a timeline to play them, the wind as moving particles over the map (as the weather sites and
// the web platform show it), the value under the cursor, and the forecast of a place as charts.
//  - the data of the view (fhweather.h) is read for the region of the map on a thread of its own, frame by frame, again
//    when the map moves out of it or is zoomed in far enough for finer cells (only when the view rests a moment)
//  - one layer (FHWeatherLayer) shows the colors of the chosen variable at the time of the timeline
//  - the particles follow the wind of that time; their trails are drawn over the map (they restart when the view moves)
// WeatherView(...) in scripts does the same as the window (windowmanager.cpp).
#include "../../common/defines.h"
#include "fhshell.h"
#include "fhui.h"
#include "../windowmanager.h"
#include "../fhweather.h"
#include "../fhforecast.h"
#include "../fhdatatoken.h"
#include "../fhframepacing.h"
#include "../layers/geo/fhweatherlayer.h"
#include "../../util/platform/fhplatform.h"
#include "../../common/threading/background.h"
#include "imgui.h"
#include <mutex>
#include <random>
#include <ctime>
#include <cstdio>
#include <sstream>
#include <algorithm>

namespace
{
using fhweather::Kind;

// the data of one kind for the view: what is shown, and what is being read
struct WeatherTrack
{
    Kind kind = Kind::Wind;
    std::shared_ptr<fhweather::Field> shown;
    std::shared_ptr<fhweather::Field> pending;
    std::shared_ptr<std::atomic<bool>> cancel;
    std::string error;
};

struct WeatherParticle
{
    static const int TRAIL = 10;
    double lon = 0.0, lat = 0.0;
    int age = 0, life = 60;
    int n = 0;                      // points of the trail
    ImVec2 trail[TRAIL];
    float speed = 0.0f;
};

struct WeatherState
{
    std::mutex mutex;               // what the threads give (the run, the forecast of a place)
    Kind kind = Kind::Wind;
    bool particles = true;
    bool playing = false;
    float rate = 3.0f;              // hours of forecast per second while playing
    double hour = -1.0;             // after the run (<0: now, once the run is known)
    // the run
    FFForecast::Run run;
    bool have_run = false;
    bool run_busy = false;
    std::string run_error;
    double run_asked = -1e9;        // when the run was looked for (ImGui time)
    // the data of the view
    WeatherTrack tracks[3];
    BoundingBox last_view;
    double view_since = 0.0;        // when the view last changed
    // the layer
    std::shared_ptr<FHWeatherLayer> layer;
    const fhweather::Field * baked = nullptr;
    double baked_hour = -1e9;
    size_t baked_ready = 0;
    double baked_time = -1e9;
    bool layer_added = false;
    // the particles
    std::vector<WeatherParticle> parts;
    std::mt19937 rng{12345u};
    BoundingBox parts_view;
    ImVec2 parts_min, parts_max;
    // the forecast of a place
    bool picking = false;
    bool place_open = false;
    double place_lon = 0.0, place_lat = 0.0;
    std::shared_ptr<fhweather::PlaceSeries> place;
    bool place_busy = false;
    std::string place_error;
    int place_gen = 0;
    bool place_wanted = false;     // asked before the run was known
    double want_lon = 0.0, want_lat = 0.0;
};

WeatherState & W()
{
    static WeatherState s;
    return s;
}

fhweather::BandReader Reader()
{
    std::string folder = FHForecastFolder();
    return folder.empty()? fhweather::CloudReader(FHDataToken()) : fhweather::FolderBandReader(folder);
}

// the newest run: the wind (with the data token), else the rain (also public)
void FindRun(double lon, double lat)
{
    WeatherState & st = W();
    {
        std::lock_guard<std::mutex> l(st.mutex);
        if(st.run_busy) return;
        st.run_busy = true;
        st.run_asked = ImGui::GetTime();
    }
    FHRunInBackground([lon,lat]()
    {
        WeatherState & st = W();
        FFForecast::RegionReader reader = FHForecastReader();
        FFForecast::Run run;
        std::string err;
        bool ok = FFForecast::LatestRun(reader,run,err,0,lon,lat);
        if(!ok)
        {
            for(const FFForecast::Run & r : FFForecast::RunsBefore(std::time(nullptr),8))
            {
                std::string e;
                if(reader(FFForecast::RelPath(r,"rain"),FFForecast::Band("rain",1),lon - 0.5,lat - 0.5,lon + 0.5,lat + 0.5,e)) { run = r; ok = true; break; }
            }
        }
        std::lock_guard<std::mutex> l(st.mutex);
        st.run_busy = false;
        if(ok)
        {
            bool changed = !st.have_run || run.Day() != st.run.Day() || run.run != st.run.run;
            st.run = run;
            st.have_run = true;
            st.run_error.clear();
            if(changed) st.hour = -1.0;
        }else
        {
            st.run_error = err;
        }
    },"the latest weather forecast");
}

std::time_t TimeOf(const FFForecast::Run & run, double hour) { return run.BaseUtc() + (std::time_t)(std::llround(hour * 3600.0)); }

// the time of an hour after the run in the time zone of the computer: Fri 12 Dec 18:00
std::string When(const FFForecast::Run & run, double hour, const char * fmt = "%a %d %b %H:%M")
{
    std::tm t = fhplatform::LocalTime(TimeOf(run,hour));
    char b[64];
    std::strftime(b,sizeof(b),fmt,&t);
    return b;
}

double NowHour(const FFForecast::Run & run) { return (double)(std::time(nullptr) - run.BaseUtc()) / 3600.0; }

std::string ValueText(Kind k, float a, float b)
{
    char t[96];
    if(k == Kind::Wind)
    {
        double sp = std::sqrt((double)(a) * a + (double)(b) * b);
        double d = std::atan2(-(double)(a),-(double)(b)) * 180.0 / 3.14159265358979;
        if(d < 0.0) d += 360.0;
        std::snprintf(t,sizeof(t),"%.1f m/s (%.0f km/h) from %s",sp,sp * 3.6,fhweather::Compass(d));
    }else if(k == Kind::Temperature)
    {
        std::snprintf(t,sizeof(t),"%.1f \xC2\xB0""C",a);
    }else
    {
        std::snprintf(t,sizeof(t),a < 0.05f? "no rain" : "%.1f mm/h",a);
    }
    return t;
}

const char * Unit(Kind k) { return k == Kind::Wind? "m/s" : (k == Kind::Temperature? "\xC2\xB0""C" : "mm/h"); }

// whether a field covers a view well (the region, and cells not much coarser than the view can show)
bool Covers(const fhweather::Field & f, const fhweather::Grid & want, const BoundingBox & view)
{
    const fhweather::Grid & g = f.grid;
    double m = 0.01;
    bool inside = view.GetMinX() >= g.west - m && view.GetMaxX() <= g.East() + m && view.GetMinY() >= g.South() - m && view.GetMaxY() <= g.north + m;
    return inside && g.dx <= want.dx * 1.9;
}

// keeps the data of a kind fitting the view: a new read when the view rested a moment outside it
void Track(WeatherTrack & t, const BoundingBox & view, bool view_rests)
{
    WeatherState & st = W();
    // a read that has its first frame replaces what is shown
    if(t.pending && t.pending->Ready() > 0)
    {
        t.shown = t.pending;
        t.pending.reset();
    }
    if(t.pending && t.pending->failed.load(std::memory_order_acquire))
    {
        if(t.pending->error != "cancelled") t.error = t.pending->error;
        t.pending.reset();
    }
    if(t.shown && t.shown->failed.load(std::memory_order_acquire) && t.shown->error != "cancelled" && t.error.empty())
    {
        t.error = t.shown->error;
    }
    if(!st.have_run || !view_rests)
    {
        return;
    }
    // a margin around the view, so a small move needs nothing new
    double mx = 0.25 * view.GetSizeX(), my = 0.25 * view.GetSizeY();
    fhweather::Grid want = fhweather::GridFor(view.GetMinX() - mx,view.GetMinY() - my,view.GetMaxX() + mx,view.GetMaxY() + my);
    if(!want.Valid())
    {
        return;
    }
    auto same_run = [&](const std::shared_ptr<fhweather::Field> & f) { return f && f->run.Day() == st.run.Day() && f->run.run == st.run.run; };
    if(same_run(t.shown) && Covers(*t.shown,want,view))
    {
        return;
    }
    if(same_run(t.pending) && Covers(*t.pending,want,view))
    {
        return;
    }
    // an error of this run and region: not again and again; a new view tries again
    if(!t.error.empty() && same_run(t.shown) && t.shown->grid.Same(want))
    {
        return;
    }
    if(t.cancel) t.cancel->store(true);
    std::shared_ptr<std::atomic<bool>> cancel = std::make_shared<std::atomic<bool>>(false);
    std::shared_ptr<fhweather::Field> f = fhweather::NewField(t.kind,st.run,want);
    t.pending = f;
    t.cancel = cancel;
    t.error.clear();
    fhweather::BandReader reader = Reader();
    FHRunInBackground([f,cancel,reader]()
    {
        fhweather::Load(*f,reader,[cancel]() { return cancel->load(); });
    },"the weather forecast of the view");
}

void StartPlace(double lon, double lat)
{
    WeatherState & st = W();
    std::shared_ptr<fhweather::PlaceSeries> p = std::make_shared<fhweather::PlaceSeries>();
    p->lon = lon;
    p->lat = lat;
    int gen = 0;
    {
        std::lock_guard<std::mutex> l(st.mutex);
        if(!st.have_run)
        {
            st.place_wanted = true;
            st.want_lon = lon;
            st.want_lat = lat;
            return;
        }
        st.place_wanted = false;
        p->run = st.run;
        st.place_lon = lon;
        st.place_lat = lat;
        st.place_open = true;
        st.place_busy = true;
        st.place_error.clear();
        st.place.reset();
        gen = ++st.place_gen;
    }
    fhweather::BandReader reader = Reader();
    FHRunInBackground([p,gen,reader]()
    {
        WeatherState & st = W();
        std::string err;
        auto stale = [gen]() { std::lock_guard<std::mutex> l(W().mutex); return W().place_gen != gen; };
        fhweather::LoadPlace(*p,reader,err,stale);
        std::lock_guard<std::mutex> l(st.mutex);
        if(st.place_gen != gen) return;
        st.place_busy = false;
        st.place = p;
        st.place_error = err == "cancelled"? std::string() : err;
    },"the weather forecast of a place");
}

ImU32 Col(const ImVec4 & c, float a = 1.0f) { return ImGui::ColorConvertFloat4ToU32(ImVec4(c.x,c.y,c.z,c.w * a)); }

// the color bar of a kind
void Legend(Kind k, float width)
{
    const std::vector<fhweather::Stop> & sc = fhweather::Scale(k);
    float s = FHUI::Scale();
    ImDrawList * dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    float h = 10.0f * s;
    float lo = sc.front().v, hi = sc.back().v;
    int n = 120;
    for(int i = 0; i < n; i++)
    {
        // rain: the steps more even, as its scale is about logarithmic
        auto val = [&](float t) { return k == Kind::Rain? (float)(std::pow(t,2.2) * hi) : lo + (hi - lo) * t; };
        unsigned char px[4];
        fhweather::Color(k,val((i + 0.5f) / n),px);
        float a = k == Kind::Rain? std::max(0.25f,px[3] / 255.0f) : 1.0f;
        dl->AddRectFilled(ImVec2(p.x + width * i / n,p.y),ImVec2(p.x + width * (i + 1) / n + 0.5f,p.y + h),IM_COL32(px[0],px[1],px[2],(int)(a * 255)));
    }
    const FHUI::Palette & c = FHUI::Colors();
    dl->AddRect(p,ImVec2(p.x + width,p.y + h),Col(c.border));
    std::vector<float> ticks = k == Kind::Wind? std::vector<float>{0,5,10,15,20,30,40} : (k == Kind::Temperature? std::vector<float>{-30,-20,-10,0,10,20,30,40} : std::vector<float>{0.5f,2,5,10,25,50});
    for(float v : ticks)
    {
        float t = k == Kind::Rain? (float)(std::pow(v / hi,1.0 / 2.2)) : (v - lo) / (hi - lo);
        if(t < 0.0f || t > 1.0f) continue;
        char b[16];
        std::snprintf(b,sizeof(b),v < 1.0f && v > 0.0f? "%.1f" : "%.0f",v);
        float tw = ImGui::CalcTextSize(b).x * 0.85f;
        float x = std::clamp(p.x + t * width - tw * 0.5f,p.x,p.x + width - tw);
        dl->AddText(ImGui::GetFont(),ImGui::GetFontSize() * 0.85f,ImVec2(x,p.y + h + 1.0f * s),Col(c.text_secondary),b);
    }
    ImGui::Dummy(ImVec2(width,h + ImGui::GetFontSize() * 0.9f + 2.0f * s));
}

// the forecast of a place: temperature, wind and rain over the days, with the time of the timeline
void PlaceCharts(const fhweather::PlaceSeries & p, double hour, double now_hour, float width)
{
    float s = FHUI::Scale();
    const FHUI::Palette & c = FHUI::Colors();
    ImDrawList * dl = ImGui::GetWindowDrawList();
    double h0 = 0.0, h1 = 72.0;
    if(!p.rain_to.empty()) h1 = std::max(h1,p.rain_to.back());
    float left = 44.0f * s, chart_h = 70.0f * s, gap = 8.0f * s;
    ImVec2 o = ImGui::GetCursorScreenPos();
    float x0 = o.x + left, x1 = o.x + width - 6.0f * s;
    auto X = [&](double h) { return (float)(x0 + (x1 - x0) * (h - h0) / (h1 - h0)); };
    float fs = ImGui::GetFontSize() * 0.82f;
    auto text = [&](float x, float y, ImU32 col, const std::string & t) { dl->AddText(ImGui::GetFont(),fs,ImVec2(x,y),col,t.c_str()); };
    // the days: their names at the top, lines at midnight
    float y = o.y;
    for(double h = std::floor(h0); h <= h1; h += 1.0)
    {
        std::tm t = fhplatform::LocalTime(TimeOf(p.run,h));
        if(t.tm_hour != 0) continue;
        float x = X(h);
        dl->AddLine(ImVec2(x,y + fs),ImVec2(x,y + fs + 3 * (chart_h + gap)),Col(c.border));
        char b[32];
        std::strftime(b,sizeof(b),"%a %d",&t);
        if(x + 40.0f * s < x1) text(x + 3.0f * s,y,Col(c.text_secondary),b);
    }
    y += fs + 2.0f * s;
    auto frame = [&](float top, const char * label)
    {
        dl->AddRect(ImVec2(x0,top),ImVec2(x1,top + chart_h),Col(c.border));
        text(o.x,top,Col(c.text_secondary),label);
        float xn = X(now_hour), xh = X(hour);
        if(now_hour > h0 && now_hour < h1) dl->AddLine(ImVec2(xn,top),ImVec2(xn,top + chart_h),Col(c.text_secondary,0.5f),1.0f);
        if(hour >= h0 && hour <= h1) dl->AddLine(ImVec2(xh,top),ImVec2(xh,top + chart_h),Col(c.accent),2.0f * s);
    };
    auto line = [&](const std::vector<double> & hs, const std::vector<float> & v, float top, float lo, float hi, ImU32 col)
    {
        ImVec2 prev;
        bool have = false;
        for(size_t i = 0; i < v.size() && i < hs.size(); i++)
        {
            if(!std::isfinite(v[i])) { have = false; continue; }
            ImVec2 q(X(hs[i]),top + chart_h - chart_h * (v[i] - lo) / std::max(1e-6f,hi - lo));
            if(have) dl->AddLine(prev,q,col,2.0f * s);
            prev = q;
            have = true;
        }
    };
    auto range = [](const std::vector<float> & v, float & lo, float & hi, float pad, float min_span)
    {
        lo = 1e30f;
        hi = -1e30f;
        for(float x : v) if(std::isfinite(x)) { lo = std::min(lo,x); hi = std::max(hi,x); }
        if(lo > hi) { lo = 0.0f; hi = 1.0f; }
        if(hi - lo < min_span) { float m = 0.5f * (hi + lo); lo = m - 0.5f * min_span; hi = m + 0.5f * min_span; }
        lo -= pad;
        hi += pad;
    };
    char b[64];
    //temperature
    {
        float lo, hi;
        range(p.temp,lo,hi,1.0f,6.0f);
        frame(y,"\xC2\xB0""C");
        line(p.hours,p.temp,y,lo,hi,IM_COL32(232,83,25,255));
        std::snprintf(b,sizeof(b),"%.0f",hi);
        text(o.x + 18.0f * s,y + fs,Col(c.text_secondary),b);
        std::snprintf(b,sizeof(b),"%.0f",lo);
        text(o.x + 18.0f * s,y + chart_h - fs,Col(c.text_secondary),b);
        y += chart_h + gap;
    }
    //wind: the speed, and arrows where it goes
    {
        float lo = 0.0f, hi;
        float l2;
        range(p.speed,l2,hi,0.0f,5.0f);
        hi = std::max(5.0f,hi * 1.15f);
        frame(y,"m/s");
        line(p.hours,p.speed,y,lo,hi,IM_COL32(57,97,159,255));
        for(size_t i = 0; i < p.from.size() && i < p.hours.size(); i++)
        {
            if(!std::isfinite(p.from[i])) continue;
            double a = (p.from[i] + 180.0) * 3.14159265358979 / 180.0;      // where it goes, clockwise from the north
            ImVec2 m(X(p.hours[i]),y + chart_h - 9.0f * s);
            float r = 6.0f * s;
            ImVec2 tip(m.x + (float)(std::sin(a)) * r,m.y - (float)(std::cos(a)) * r), tail(m.x - (float)(std::sin(a)) * r,m.y + (float)(std::cos(a)) * r);
            dl->AddLine(tail,tip,Col(c.text,0.8f),1.5f * s);
            ImVec2 dir((tip.x - tail.x) / (2 * r),(tip.y - tail.y) / (2 * r));
            ImVec2 side(-dir.y,dir.x);
            dl->AddTriangleFilled(tip,ImVec2(tip.x - dir.x * 4 * s + side.x * 3 * s,tip.y - dir.y * 4 * s + side.y * 3 * s),ImVec2(tip.x - dir.x * 4 * s - side.x * 3 * s,tip.y - dir.y * 4 * s - side.y * 3 * s),Col(c.text,0.8f));
        }
        std::snprintf(b,sizeof(b),"%.0f",hi);
        text(o.x + 18.0f * s,y + fs,Col(c.text_secondary),b);
        y += chart_h + gap;
    }
    //rain: bars over the steps
    {
        float hi = 1.0f;
        for(float v : p.rain) if(std::isfinite(v)) hi = std::max(hi,v * 1.15f);
        frame(y,"mm/h");
        for(size_t i = 0; i < p.rain.size() && i < p.rain_from.size(); i++)
        {
            float v = p.rain[i];
            if(!std::isfinite(v) || v < 0.02f) continue;
            float top = y + chart_h - chart_h * std::min(1.0f,v / hi);
            dl->AddRectFilled(ImVec2(X(p.rain_from[i]) + 0.5f,top),ImVec2(std::max(X(p.rain_from[i]) + 1.5f,X(p.rain_to[i]) - 0.5f),y + chart_h),IM_COL32(59,124,179,220));
        }
        std::snprintf(b,sizeof(b),"%.1f",hi);
        text(o.x + 18.0f * s,y + fs,Col(c.text_secondary),b);
        y += chart_h;
    }
    ImGui::Dummy(ImVec2(width,y - o.y + 4.0f * s));
    // the values at the time of the timeline, below the charts
    auto at = [](const std::vector<double> & hs, const std::vector<float> & v, double h) -> float
    {
        if(hs.empty() || v.size() < hs.size()) return fhweather::NaN();
        if(h <= hs.front()) return v.front();
        for(size_t i = 0; i + 1 < hs.size(); i++) if(h <= hs[i + 1]) { double t = (h - hs[i]) / std::max(1e-9,hs[i + 1] - hs[i]); return fhweather::Field::Lerp(v[i],v[i + 1],t); }
        return v.back();
    };
    float t = at(p.hours,p.temp,hour), sp = at(p.hours,p.speed,hour);
    float r = fhweather::NaN();
    for(size_t i = 0; i < p.rain.size() && i < p.rain_from.size(); i++) if(hour >= p.rain_from[i] && hour < p.rain_to[i]) r = p.rain[i];
    float from = fhweather::NaN();
    if(!p.hours.empty() && !p.from.empty())
    {
        size_t k = 0;
        while(k + 1 < p.hours.size() && p.hours[k + 1] <= hour) k++;
        from = p.from[std::min(k,p.from.size() - 1)];
    }
    std::string line_text = When(p.run,hour) + ":  ";
    line_text += std::isfinite(t)? ValueText(Kind::Temperature,t,0) : std::string("-");
    char wb[64];
    if(std::isfinite(sp)) std::snprintf(wb,sizeof(wb),",  wind %.1f m/s %s",sp,fhweather::Compass(from)); else wb[0] = 0;
    line_text += wb;
    if(std::isfinite(r)) line_text += ",  " + ValueText(Kind::Rain,r,0);
    ImGui::TextUnformatted(line_text.c_str());
}
}

// --- the shell -------------------------------------------------------------------------------------------------------

void FHShell::OpenWeather(const std::string & variable)
{
    Kind k;
    if(fhweather::KindOf(variable,k)) W().kind = k;
    m_WeatherOpen = true;
}

bool FHShell::WeatherSettings(const std::string & settings)
{
    WeatherState & st = W();
    std::string t = settings;
    std::replace(t.begin(),t.end(),';',' ');
    std::istringstream in(t);
    std::string part;
    bool ok = true;
    while(in >> part)
    {
        size_t eq = part.find('=');
        std::string key = eq == std::string::npos? part : part.substr(0,eq), val = eq == std::string::npos? std::string() : part.substr(eq + 1);
        std::transform(key.begin(),key.end(),key.begin(),[](unsigned char ch) { return (char)(std::tolower(ch)); });
        std::transform(val.begin(),val.end(),val.begin(),[](unsigned char ch) { return (char)(std::tolower(ch)); });
        Kind k;
        bool on = val == "on" || val == "true" || val == "1" || val == "yes";
        if(eq == std::string::npos && (key == "off" || key == "close"))
        {
            m_WeatherOpen = false;
        }else if(eq == std::string::npos && fhweather::KindOf(key,k))
        {
            st.kind = k;
            m_WeatherOpen = true;
        }else if(key == "variable" || key == "show")
        {
            if(fhweather::KindOf(val,k)) { st.kind = k; m_WeatherOpen = true; } else ok = false;
        }else if(key == "particles" || key == "animation")
        {
            st.particles = on;
        }else if(key == "play")
        {
            st.playing = on;
        }else if(key == "speed")
        {
            st.rate = (float)(std::clamp(std::atof(val.c_str()),0.25,24.0));
        }else if(key == "hour")
        {
            st.hour = val == "now"? -1.0 : std::max(0.0,std::atof(val.c_str()));
        }else if(key == "place")
        {
            double lon = 0, lat = 0;
            if(std::sscanf(val.c_str(),"%lf,%lf",&lon,&lat) == 2) { m_WeatherOpen = true; StartPlace(lon,lat); } else ok = false;
        }else
        {
            ok = false;
        }
    }
    return ok;
}

void FHShell::DrawWeather()
{
    WeatherState & st = W();
    if(!m_WeatherOpen)
    {
        // closed: the layer and the particles go, the reads stop
        if(st.layer_added && st.layer)
        {
            m_Window->RemoveLayer(st.layer);
        }
        st.layer_added = false;
        st.layer.reset();
        st.baked = nullptr;
        st.parts.clear();
        st.playing = false;
        st.picking = false;
        for(WeatherTrack & t : st.tracks) { if(t.cancel) t.cancel->store(true); t.pending.reset(); }
        return;
    }
    float s = FHUI::Scale();
    const FHUI::Palette & c = FHUI::Colors();
    ImGuiIO & io = ImGui::GetIO();
    for(int i = 0; i < 3; i++) st.tracks[i].kind = (Kind)(i);

    //the run (again every hour, a newer one may be there)
    BoundingBox view;
    bool have_view = m_Window->GetViewRegionWGS84(view);
    double now = ImGui::GetTime();
    {
        bool ask = false;
        {
            std::lock_guard<std::mutex> l(st.mutex);
            ask = !st.run_busy && (now - st.run_asked > 3600.0 || (!st.have_run && st.run_error.empty() && now - st.run_asked > 5.0));
        }
        if(ask) FindRun(have_view? view.GetCenterX() : 5.0,have_view? view.GetCenterY() : 52.0);
    }
    FFForecast::Run run;
    bool have_run;
    std::string run_error;
    {
        std::lock_guard<std::mutex> l(st.mutex);
        run = st.run;
        have_run = st.have_run;
        run_error = st.run_error;
        if(have_run && st.hour < 0.0) st.hour = std::max(0.0,NowHour(run));
    }
    if(have_run && st.place_wanted) StartPlace(st.want_lon,st.want_lat);

    //the data of the view (the kind shown, and the wind for the particles)
    if(have_view)
    {
        bool changed = std::fabs(view.GetMinX() - st.last_view.GetMinX()) > 1e-9 || std::fabs(view.GetMaxX() - st.last_view.GetMaxX()) > 1e-9 ||
                       std::fabs(view.GetMinY() - st.last_view.GetMinY()) > 1e-9 || std::fabs(view.GetMaxY() - st.last_view.GetMaxY()) > 1e-9;
        if(changed)
        {
            st.last_view = view;
            st.view_since = now;
        }
        bool rests = now - st.view_since > 0.4;
        Track(st.tracks[(int)(st.kind)],view,rests);
        if(st.particles && st.kind != Kind::Wind) Track(st.tracks[(int)(Kind::Wind)],view,rests);
        if(!rests) FHRequestFrames(0.5);
    }
    WeatherTrack & tr = st.tracks[(int)(st.kind)];
    std::shared_ptr<fhweather::Field> field = tr.shown;
    bool loading = tr.pending || (field && !field->Done() && !field->failed.load());
    if(loading) FHRequestFrames(0.3);

    //the time: playing moves it on (looping over what is read)
    double first = field? field->FirstHour() : 0.0, last = field? field->LastHour() : 72.0;
    if(st.kind != Kind::Rain) { first = 0.0; last = 72.0; } else if(!field) { first = 1.5; last = 237.0; }
    if(st.playing && field && field->Ready() > 1)
    {
        st.hour += st.rate * std::min(0.1,(double)(io.DeltaTime));
        if(st.hour > field->LastReadyHour()) st.hour = field->FirstHour();
        FHRequestFrames(0.2);
    }
    if(st.hour >= 0.0) st.hour = std::clamp(st.hour,first,last);

    //the layer: the colors at the time (a new picture when the time, the field or its frames change; not more often than
    //12 times a second while playing)
    if(!st.layer)
    {
        st.layer = std::make_shared<FHWeatherLayer>();
        st.layer->GetStyleRP()->m_transparency = 0.15;
    }
    if(!st.layer_added)
    {
        st.layer->SetName("Weather forecast");
        m_Window->AddLayer(st.layer);
        st.layer_added = true;
    }else
    {
        // removed in the layer list: the view closes
        bool there = false;
        for(const std::shared_ptr<UILayer> & l : m_Window->Layers()) if(l == st.layer) { there = true; break; }
        if(!there)
        {
            st.layer_added = false;
            m_WeatherOpen = false;
            return;
        }
    }
    if(!field && st.baked != nullptr)
    {
        // another variable, not read yet: no colors of the one before
        unsigned char * clear = (unsigned char *)(std::calloc(4,1));
        if(clear) st.layer->Set(clear,1,1,-180.0,180.0,-85.0,85.0);
        st.baked = nullptr;
    }
    if(field && field->Ready() > 0 && st.hour >= 0.0)
    {
        size_t ready = field->Ready();
        double h = std::clamp(st.hour,field->FirstHour(),field->LastReadyHour());
        bool need = st.baked != field.get() || std::fabs(h - st.baked_hour) > 1e-6;
        if(need && (now - st.baked_time > 0.08 || st.baked != field.get() || !st.playing))
        {
            std::vector<float> v;
            if(field->Values(h,v))
            {
                const fhweather::Grid & g = field->grid;
                size_t cells = (size_t)(g.w) * g.h;
                int up = cells > 150000? 1 : (cells > 40000? 2 : 3);
                int pw = 0, ph = 0;
                unsigned char * px = fhweather::Picture(st.kind,g,v,up,pw,ph);
                if(px) st.layer->Set(px,pw,ph,g.west,g.East(),g.South(),g.north);
                st.baked = field.get();
                st.baked_hour = h;
                st.baked_ready = ready;
                st.baked_time = now;
            }
        }
    }

    //the place being picked: the next click on the map
    if(st.picking)
    {
        if(ImGui::IsKeyPressed(ImGuiKey_Escape,false))
        {
            st.picking = false;
        }else if(m_CursorOnMap && !io.WantCaptureMouse && ImGui::IsMouseReleased(ImGuiMouseButton_Left) && io.MouseDragMaxDistanceSqr[0] < 16.0f * s * s)
        {
            double lon, lat;
            if(ScreenToLonLat(io.MousePos,lon,lat))
            {
                st.picking = false;
                StartPlace(lon,lat);
            }
        }
        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    }

    //--- the window: at the bottom of the map, as a timeline ---
    float mw = m_MapMax.x - m_MapMin.x;
    float ww = std::min(mw - 24.0f * s,860.0f * s);
    ImGui::SetNextWindowPos(ImVec2(m_MapMin.x + 0.5f * mw,MapBottom() - 12.0f * s),ImGuiCond_Appearing,ImVec2(0.5f,1.0f));
    ImGui::SetNextWindowSize(ImVec2(ww,0.0f),ImGuiCond_Appearing);
    if(!ImGui::Begin(ICON_LC_CLOUD_SUN "  Weather forecast###weather",&m_WeatherOpen,ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize))
    {
        ImGui::End();
        return;
    }
    float avail = std::max(420.0f * s,ww - 2.0f * ImGui::GetStyle().WindowPadding.x);
    //the variable
    struct KindButton { Kind k; const char * label; const char * tip; };
    const KindButton kinds[] = {{Kind::Wind,ICON_LC_WIND "  Wind","10 m wind (m/s), every 6 hours for 3 days"},
                                {Kind::Rain,ICON_LC_CLOUD_RAIN "  Rain","Rain (mm/h): the median of the 50 members of the ensemble, for 10 days"},
                                {Kind::Temperature,ICON_LC_THERMOMETER "  Temperature","2 m temperature (\xC2\xB0""C), every 6 hours for 3 days"}};
    for(const KindButton & kb : kinds)
    {
        bool on = st.kind == kb.k;
        if(on) ImGui::PushStyleColor(ImGuiCol_Button,c.accent_soft);
        if(ImGui::Button(kb.label)) st.kind = kb.k;
        if(on) ImGui::PopStyleColor();
        FHUI::Tooltip(kb.tip);
        ImGui::SameLine();
    }
    ImGui::Checkbox("Moving wind",&st.particles);
    FHUI::Tooltip("Particles that follow the wind over the map, over any of the layers");
    ImGui::SameLine();
    if(FHUI::IconButton(ICON_LC_MAP_PIN,"The forecast of a place: click it on the map",st.picking)) st.picking = !st.picking;
    ImGui::SameLine();
    if(have_run) FHUI::TextSecondary("ECMWF run %s",run.Label().c_str());

    //the timeline: play, the days, the hour
    if(have_run && st.hour >= 0.0)
    {
        if(FHUI::IconButton(st.playing? ICON_LC_PAUSE : ICON_LC_PLAY,st.playing? "Pause" : "Play the forecast",st.playing)) st.playing = !st.playing;
        ImGui::SameLine();
        if(ImGui::SmallButton("Now")) { st.hour = std::clamp(NowHour(run),first,last); st.playing = false; }
        FHUI::Tooltip("The forecast of this moment");
        // a button per day: noon of that day
        for(int d = 0; d < 11; d++)
        {
            std::tm t0 = fhplatform::LocalTime(TimeOf(run,0.0));
            t0.tm_hour = 12;
            t0.tm_min = t0.tm_sec = 0;
            t0.tm_mday += d;
            t0.tm_isdst = -1;
            std::time_t noon = std::mktime(&t0);
            double h = (double)(noon - run.BaseUtc()) / 3600.0;
            if(h < first - 6.0) continue;
            if(h > last + 6.0) break;
            std::tm tl = fhplatform::LocalTime(noon);
            char b[24];
            std::strftime(b,sizeof(b),"%a %d",&tl);
            ImGui::SameLine();
            bool today = std::fabs(st.hour - h) < 12.0;
            if(today) ImGui::PushStyleColor(ImGuiCol_Button,c.accent_soft);
            ImGui::PushID(d);
            if(ImGui::SmallButton(b)) { st.hour = std::clamp(h,first,last); st.playing = false; }
            ImGui::PopID();
            if(today) ImGui::PopStyleColor();
        }
        ImGui::SetNextItemWidth(avail);
        float hf = (float)(st.hour);
        std::string label = When(run,st.hour) + "  (+" + std::to_string((int)(std::lround(st.hour))) + " h)";
        if(ImGui::SliderFloat("##weatherhour",&hf,(float)(first),(float)(last),label.c_str()))
        {
            st.hour = hf;
            st.playing = false;
        }
        if(field && field->Ready() < field->Count())
        {
            // what is read so far, under the slider
            ImDrawList * dl = ImGui::GetWindowDrawList();
            ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
            float t = (float)((field->LastReadyHour() - first) / std::max(1e-6,last - first));
            dl->AddRectFilled(ImVec2(a.x,b.y - 2.0f * s),ImVec2(a.x + (b.x - a.x) * std::clamp(t,0.0f,1.0f),b.y),Col(c.accent,0.7f));
        }
    }
    //the color bar and what is under the cursor
    Legend(st.kind,std::min(avail,360.0f * s));
    ImGui::SameLine();
    ImGui::TextColored(c.text_secondary,"%s",Unit(st.kind));
    if(m_CursorOnMap && field && st.hour >= 0.0)
    {
        double lon, lat;
        float a, b;
        if(ScreenToLonLat(io.MousePos,lon,lat) && field->At(lon,lat,st.hour,a,b))
        {
            ImGui::SameLine(0.0f,16.0f * s);
            ImGui::Text("%s  at %.2f, %.2f",ValueText(st.kind,a,b).c_str(),lat,lon);
        }
    }
    //what is happening
    if(!run_error.empty() && !have_run)
    {
        ImGui::PushTextWrapPos(avail);
        ImGui::TextColored(c.error,"%s",run_error.c_str());
        ImGui::PopTextWrapPos();
    }else if(!have_run)
    {
        FHUI::Spinner(ImGui::GetFontSize() * 0.3f);
        ImGui::SameLine();
        FHUI::TextSecondary("Looking for the latest forecast...");
    }else if(!tr.error.empty())
    {
        ImGui::PushTextWrapPos(avail);
        ImGui::TextColored(c.error,"%s",tr.error.c_str());
        ImGui::PopTextWrapPos();
    }else if(loading)
    {
        std::shared_ptr<fhweather::Field> f = tr.pending? tr.pending : field;
        FHUI::Spinner(ImGui::GetFontSize() * 0.3f);
        ImGui::SameLine();
        FHUI::TextSecondary("Reading the %s forecast of the view: %d of %d steps",fhweather::KindName(st.kind),(int)(f->Ready()),(int)(f->Count()));
    }
    if(st.picking) FHUI::TextSecondary("Click a place on the map for its forecast (Esc: stop)");
    ImGui::End();

    //--- the forecast of a place ---
    bool place_open;
    {
        std::lock_guard<std::mutex> l(st.mutex);
        place_open = st.place_open;
    }
    if(place_open && have_run)
    {
        ImGui::SetNextWindowPos(ImVec2(m_MapMax.x - 12.0f * s,m_MapMin.y + 60.0f * s),ImGuiCond_Appearing,ImVec2(1.0f,0.0f));
        ImGui::SetNextWindowSize(FHUI::FitScreen(ImVec2(520.0f * s,0.0f)),ImGuiCond_Appearing);
        bool open = true;
        char title[96];
        std::snprintf(title,sizeof(title),ICON_LC_MAP_PIN "  Forecast at %.2f, %.2f###weatherplace",st.place_lat,st.place_lon);
        if(ImGui::Begin(title,&open,ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings))
        {
            std::shared_ptr<fhweather::PlaceSeries> p;
            bool busy;
            std::string err;
            {
                std::lock_guard<std::mutex> l(st.mutex);
                p = st.place;
                busy = st.place_busy;
                err = st.place_error;
            }
            if(busy)
            {
                FHUI::Spinner(ImGui::GetFontSize() * 0.3f);
                ImGui::SameLine();
                FHUI::TextSecondary("Reading the forecast of this place...");
            }
            if(!err.empty())
            {
                ImGui::PushTextWrapPos(0.0f);
                ImGui::TextColored(c.error,"%s",err.c_str());
                ImGui::PopTextWrapPos();
            }
            if(p) PlaceCharts(*p,std::max(0.0,st.hour),NowHour(p->run),ImGui::GetContentRegionAvail().x);
        }
        ImGui::End();
        if(!open)
        {
            std::lock_guard<std::mutex> l(st.mutex);
            st.place_open = false;
            st.place_gen++;
        }
    }
    // the place on the map
    {
        bool show;
        {
            std::lock_guard<std::mutex> l(st.mutex);
            show = st.place_open;
        }
        ImVec2 q;
        if(show && LonLatToScreen(st.place_lon,st.place_lat,q))
        {
            ImDrawList * dl = ImGui::GetBackgroundDrawList();
            dl->PushClipRect(m_MapMin,m_MapMax,true);
            dl->AddCircleFilled(q,6.0f * s,Col(c.accent));
            dl->AddCircle(q,6.0f * s,IM_COL32(255,255,255,255),0,2.0f * s);
            dl->PopClipRect();
        }
    }
}

// the particles of the wind over the map
void FHShell::DrawWeatherOverlay()
{
    WeatherState & st = W();
    if(!m_WeatherOpen || !st.particles || st.hour < 0.0)
    {
        return;
    }
    std::shared_ptr<fhweather::Field> wind = st.tracks[(int)(Kind::Wind)].shown;
    if(!wind || wind->Ready() == 0)
    {
        return;
    }
    BoundingBox view;
    if(!m_Window->GetViewRegionWGS84(view))
    {
        return;
    }
    float s = FHUI::Scale();
    ImGuiIO & io = ImGui::GetIO();
    float pw = m_MapMax.x - m_MapMin.x, ph = m_MapMax.y - m_MapMin.y;
    if(pw < 20.0f || ph < 20.0f)
    {
        return;
    }
    // the view moved: the trails start again, they would cross the map
    bool moved = std::fabs(view.GetMinX() - st.parts_view.GetMinX()) > 1e-9 || std::fabs(view.GetMaxX() - st.parts_view.GetMaxX()) > 1e-9 ||
                 std::fabs(view.GetMinY() - st.parts_view.GetMinY()) > 1e-9 || std::fabs(view.GetMaxY() - st.parts_view.GetMaxY()) > 1e-9 ||
                 st.parts_min.x != m_MapMin.x || st.parts_min.y != m_MapMin.y || st.parts_max.x != m_MapMax.x || st.parts_max.y != m_MapMax.y;
    st.parts_view = view;
    st.parts_min = m_MapMin;
    st.parts_max = m_MapMax;
    size_t want = (size_t)(std::clamp(pw * ph / (150.0f * s * s),300.0f,4500.0f));
    std::uniform_real_distribution<double> U(0.0,1.0);
    auto respawn = [&](WeatherParticle & p)
    {
        p.n = 0;
        p.age = 0;
        p.life = 40 + (int)(U(st.rng) * 70.0);
        for(int k = 0; k < 4; k++)
        {
            ImVec2 q(m_MapMin.x + (float)(U(st.rng)) * pw,m_MapMin.y + (float)(U(st.rng)) * ph);
            double lon, lat;
            if(ScreenToLonLat(q,lon,lat) && wind->grid.Contains(lon,lat))
            {
                p.lon = lon;
                p.lat = lat;
                return true;
            }
        }
        return false;
    };
    if(st.parts.size() != want)
    {
        size_t old = st.parts.size();
        st.parts.resize(want);
        for(size_t i = old; i < want; i++)
        {
            respawn(st.parts[i]);
            st.parts[i].age = (int)(U(st.rng) * st.parts[i].life);
        }
    }
    // the speed on the screen does not depend on the zoom: 10 m/s moves about 70 pixels a second
    double dt = std::min(0.05,(double)(io.DeltaTime));
    double deg_px = view.GetSizeX() / pw;
    double k = 7.0 * s * dt * deg_px;
    ImDrawList * dl = ImGui::GetBackgroundDrawList();
    dl->PushClipRect(m_MapMin,m_MapMax,true);
    float thick = 1.4f * s;
    for(WeatherParticle & p : st.parts)
    {
        if(moved) p.n = 0;
        float u, v;
        if(p.age++ > p.life || !wind->At(p.lon,p.lat,st.hour,u,v))
        {
            respawn(p);
            continue;
        }
        double c = std::max(0.05,std::cos(p.lat * 3.14159265358979 / 180.0));
        p.lon += u * k;
        p.lat += v * k * c;
        if(p.lon < view.GetMinX() || p.lon > view.GetMaxX() || p.lat < view.GetMinY() || p.lat > view.GetMaxY())
        {
            respawn(p);
            continue;
        }
        ImVec2 q;
        if(!LonLatToScreen(p.lon,p.lat,q))
        {
            respawn(p);
            continue;
        }
        p.speed = std::sqrt(u * u + v * v);
        if(p.n < WeatherParticle::TRAIL)
        {
            p.trail[p.n++] = q;
        }else
        {
            for(int i = 1; i < WeatherParticle::TRAIL; i++) p.trail[i - 1] = p.trail[i];
            p.trail[WeatherParticle::TRAIL - 1] = q;
        }
        // the trail fades to its end; faster wind brighter; a particle fades in and out over its life
        float life = std::min(1.0f,std::min((float)(p.age) / 8.0f,(float)(p.life - p.age) / 8.0f));
        float base = (0.35f + 0.65f * std::min(1.0f,p.speed / 15.0f)) * std::max(0.0f,life);
        for(int i = 1; i < p.n; i++)
        {
            float a = base * (float)(i) / (float)(p.n);
            ImVec2 a0 = p.trail[i - 1], a1 = p.trail[i];
            if(std::fabs(a1.x - a0.x) + std::fabs(a1.y - a0.y) > 60.0f * s) continue;
            dl->AddLine(a0,a1,IM_COL32(255,255,255,(int)(a * 230.0f)),thick);
        }
    }
    dl->PopClipRect();
    FHRequestFrames(0.1);
}
