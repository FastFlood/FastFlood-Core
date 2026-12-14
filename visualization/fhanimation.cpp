// Animations of maps: the writer of frames, the Animation type of scripts and the animated tools.
#include "fhanimation.h"
#include "fhparallel.h"
#include "fhgisanalysis.h"
#include "fhsolartools.h"
#include "fhgistools.h"
#include "../io/iogdal.h"
#include "../common/registry/toolregistry.h"
#include "../common/registry/clitools.h"
#include "fhdatasources.h"
#include <filesystem>
#include <fstream>
#include <cassert>
#include "fhscriptcall.h"

namespace fs = std::filesystem;

bool FHAnimation::Add(double t, const std::string & layer, const GeoMapf * map)
{
    if(map == nullptr) { error = "No map for " + layer; return false; }
    if(folder.empty()) { error = "The animation has no folder"; return false; }
    std::string file;
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        std::error_code ec;
        fs::create_directories(folder,ec);
        // the file is named after the frame of the timeline at that time, else the count of the layer; never twice
        size_t n = 0;
        bool found = false;
        for(int i = 0; i < timeline.frames && !found; i++) if(std::fabs(timeline.Time(i) - t) <= 1e-9 * std::max(1.0,std::fabs(t))) { n = (size_t)(i); found = true; }
        if(!found) { size_t li = history.Layer(layer); for(const auto & f : history.files) if(li < f.size() && !f[li].empty()) n++; }
        auto used = [&](const std::string & name) { for(const auto & f : history.files) for(const auto & x : f) if(x == name) return true; return false; };
        file = fhalg::History::FileName(layer,n);
        for(int k = 1; used(file); k++) file = fhalg::History::FileName(layer + "_" + std::to_string(k),n);
        history.Set(t,layer,file);
    }
    if(writeRaster(*map,(fs::path(folder) / file).string(),"GTiff") < 0) { std::lock_guard<std::mutex> lock(m_Mutex); error = "Could not write " + file; return false; }
    return true;
}

bool FHAnimation::SetTerrain(const GeoMapf * dem)
{
    if(dem == nullptr) return false;
    std::error_code ec;
    fs::create_directories(folder,ec);
    if(writeRaster(*dem,(fs::path(folder) / "terrain.tif").string(),"GTiff") < 0) { std::lock_guard<std::mutex> lock(m_Mutex); error = "Could not write terrain.tif"; return false; }
    std::lock_guard<std::mutex> lock(m_Mutex);
    terrain = "terrain.tif";
    return true;
}

std::string FHAnimation::Save()
{
    std::lock_guard<std::mutex> lock(m_Mutex);
    if(history.times.empty()) { error = "The animation has no frames"; return ""; }
    std::error_code ec;
    fs::create_directories(folder,ec);
    fs::path p = fs::path(folder) / "history.json";
    std::ofstream o(p);
    std::string js = history.Json();
    // the terrain: one more field, before the end of the object
    if(!terrain.empty())
    {
        size_t e = js.find_last_of('}');
        if(e != std::string::npos) js = js.substr(0,e) + ",\n  \"terrain\": \"" + terrain + "\"\n" + js.substr(e);
    }
    o << js;
    if(!o) { error = "Could not write " + p.string(); return ""; }
    return p.string();
}

namespace
{
FHAnimation * Make(const std::string & folder, double start, double end, int frames)
{
    FHAnimation * a = new FHAnimation(fhgisapi::ScriptPath(folder));
    a->timeline.start = start;
    a->timeline.end = end;
    a->timeline.frames = std::max(1,frames);
    return a;
}
void Key(const std::string & track, double t, double v, const std::string & ease, FHAnimation * a)
{
    if(!fhalg::IsEasing(ease)) { ScriptSetException("Animation.Key: no easing " + ease + " (linear, in, out, in_out, smooth, step, sine, back, elastic, bounce)"); return; }
    a->timeline.Get(track).Key(t,v,ease);
}
void AngleTrack(const std::string & track, FHAnimation * a) { a->timeline.Get(track).angle = true; }
double Value(const std::string & track, double t, FHAnimation * a)
{
    if(a->timeline.tracks.find(track) == a->timeline.tracks.end()) { ScriptSetException("Animation.Value: no track " + track); return NAN; }
    return a->timeline.Value(track,t);
}
double Time(int i, FHAnimation * a) { return a->timeline.Time(i); }
int Frames(FHAnimation * a) { return a->timeline.frames; }
CScriptArray * Times(FHAnimation * a) { return fhpar::DoubleArray(a->timeline.Times()); }
void SetTimeEasing(const std::string & ease, FHAnimation * a)
{
    if(!fhalg::IsEasing(ease)) { ScriptSetException("Animation.SetTimeEasing: no easing " + ease); return; }
    a->timeline.time_ease = ease;
}
void SetLayers(const std::string & names, FHAnimation * a)
{
    a->layers.clear();
    std::string cur;
    for(char ch : names + ",") { if(ch == ',' || ch == ';') { cur = fhgistools::Trim(cur); if(!cur.empty()) a->layers.push_back(cur); cur.clear(); } else cur.push_back(ch); }
}
std::string LayerName(FHAnimation * a, size_t i) { return i < a->layers.size()? a->layers[i] : "map" + std::to_string(i + 1); }
bool AddMap(double t, const std::string & layer, const GeoMapf & m, FHAnimation * a)
{
    if(!a->Add(t,layer,&m)) { ScriptSetException("Animation.AddMap: " + a->error); return false; }
    return true;
}
bool AddFrame(double t, const CScriptArray * maps, FHAnimation * a)
{
    std::vector<const GeoMapf *> m = fhgisapi::Maps(maps);
    for(size_t i = 0; i < m.size(); i++) if(!a->Add(t,LayerName(a,i),m[i])) { ScriptSetException("Animation.AddFrame: " + a->error); return false; }
    return true;
}
// every frame of the timeline by a function of the time, in parallel; the number of frames written
int Render(asIScriptFunction * fn, int threads, FHAnimation * a)
{
    std::vector<double> times = a->timeline.Times();
    std::string err;
    std::atomic<int> written{0};
    bool ok = fhpar::Run(fn,(int)(times.size()),threads <= 0? (int)(std::thread::hardware_concurrency()) : threads,
                         [&times](asIScriptContext * c, int i){ c->SetArgDouble(0,times[(size_t)(i)]); },
                         [&](asIScriptContext * c, int i)
                         {
                             CScriptArray * r = (CScriptArray *)(c->GetReturnObject());
                             if(r == nullptr) return;
                             std::vector<const GeoMapf *> m = fhgisapi::Maps(r);
                             bool all = true;
                             for(size_t k = 0; k < m.size(); k++) all = a->Add(times[(size_t)(i)],LayerName(a,k),m[k]) && all;
                             if(all && !m.empty()) written++;
                         },err,"Animation.Render");
    if(fn) fn->Release();
    if(!ok) { ScriptSetException("Animation.Render: " + err); return written; }
    if(!a->error.empty()) { ScriptSetException("Animation.Render: " + a->error); return written; }
    return written;
}
std::string Save(FHAnimation * a)
{
    std::string p = a->Save();
    if(p.empty()) ScriptSetException("Animation.Save: " + a->error);
    return p;
}
std::string Folder(FHAnimation * a) { return a->folder; }
int FrameCount(FHAnimation * a) { return (int)(a->Frames()); }
double EaseS(const std::string & name, double x)
{
    if(!fhalg::IsEasing(name)) { ScriptSetException("Ease: no easing " + name); return NAN; }
    return fhalg::Ease(name,x);
}
double Lerp(double a, double b, double x) { return a + (b - a) * x; }
}

void FHRegisterAnimationScripting(asIScriptEngine * engine, const FHScriptReg & reg)
{
    int r = engine->RegisterObjectType("Animation",0,asOBJ_REF); assert(r >= 0);
    r = engine->RegisterObjectBehaviour("Animation",asBEHAVE_FACTORY,"Animation@ f(const string &in folder, double start = 0, double end = 1, int frames = 25)",FH_SCRIPT_FUNCTION(Make)); assert(r >= 0);
    r = engine->RegisterObjectBehaviour("Animation",asBEHAVE_ADDREF,"void f()",FH_SCRIPT_METHOD(FHAnimation,AddRef)); assert(r >= 0);
    r = engine->RegisterObjectBehaviour("Animation",asBEHAVE_RELEASE,"void f()",FH_SCRIPT_METHOD(FHAnimation,Release)); assert(r >= 0);
    r = engine->RegisterFuncdef("array<Map@>@ AnimationFrameFunction(double t)"); assert(r >= 0);
    auto m = [&](const char * decl, const asSFuncPtr & f) { int q = engine->RegisterObjectMethod("Animation",decl,f,FH_SCRIPT_CONV_OBJLAST); assert(q >= 0); (void)(q); };
    m("void Key(const string &in track, double t, double value, const string &in easing = \"linear\")",FH_SCRIPT_PTR_OBJLAST(Key));
    m("void AngleTrack(const string &in track)",FH_SCRIPT_PTR_OBJLAST(AngleTrack));
    m("double Value(const string &in track, double t)",FH_SCRIPT_PTR_OBJLAST(Value));
    m("double Time(int frame)",FH_SCRIPT_PTR_OBJLAST(Time));
    m("int Frames()",FH_SCRIPT_PTR_OBJLAST(Frames));
    m("array<double>@ Times()",FH_SCRIPT_PTR_OBJLAST(Times));
    m("void SetTimeEasing(const string &in easing)",FH_SCRIPT_PTR_OBJLAST(SetTimeEasing));
    m("void SetLayers(const string &in names)",FH_SCRIPT_PTR_OBJLAST(SetLayers));
    m("bool AddMap(double t, const string &in layer, const Map &in map)",FH_SCRIPT_PTR_OBJLAST(AddMap));
    m("bool AddFrame(double t, const array<Map@> &in maps)",FH_SCRIPT_PTR_OBJLAST(AddFrame));
    m("int Render(AnimationFrameFunction@ f, int threads = 0)",FH_SCRIPT_PTR_OBJLAST(Render));
    m("string Save()",FH_SCRIPT_PTR_OBJLAST(Save));
    m("string Folder()",FH_SCRIPT_PTR_OBJLAST(Folder));
    m("int FramesWritten()",FH_SCRIPT_PTR_OBJLAST(FrameCount));
    reg("double Ease(const string &in easing, double x)",FH_SCRIPT_PTR_FUNCTION(EaseS),"Animation","An easing curve from 0 (x = 0) to 1 (x = 1): linear, in, out, in_out, smooth, step, sine, back, elastic or bounce.");
    reg("double Lerp(double a, double b, double x)",FH_SCRIPT_PTR_FUNCTION(Lerp),"Animation","a + (b - a) x: between two values (with Ease for a curve).");
}

void FHRegisterAnimationTools()
{
    using namespace fhgis;
    Add("AnimatedShading","Animated shading (sun over a day)","Terrain/Animation","The light of the sun on the terrain as an animation (as the shading animations of the GRASS temporal workshop): for every frame between the start and the end (hours of the date, or days of the year at a fixed hour) the position of the sun at the place of the map, and the hillshade of that sun (the cosine of the angle between the sun and the slope), the shadows cast by the terrain (and buildings), or both. Writes a GeoTIFF per frame and history.json in the folder; play it back with Home > Model > History or SimulationHistoryOpen. The output is the frame closest to the middle.",
        {"animation","hillshade","shading","shadows","sun","temporal","time series","day","r.sun","t.rast"},
        {ParamData("dem","The elevation model","Map"),ParamData("buildings","Heights of buildings above the terrain (optional)","Map",true),ParamText("date","The date (yyyy-mm-dd)","2026-06-21"),
         ParamChoice("over","Animate over",{"day","year"},"day"),ParamNumber("start","Start (hour, local; or day of the year)",5.0,0.0,366.0),ParamNumber("end","End (hour, local; or day of the year)",21.0,0.0,366.0),ParamNumber("hour","The hour of the frames over a year",12.0,0.0,24.0),
         ParamInteger("frames","Frames",33,2,2000),ParamChoice("mode","What to draw",{"hillshade","shadows","both"},"both"),ParamNumber("ambient","Light in the shadow (0 to 1)",0.15,0.0,1.0),ParamNumber("utc_offset","Hours from UTC (auto: the longitude / 15)",-99.0,-99.0,14.0),
         ParamText("folder","The folder of the animation","animation_shading"),ParamNumber("lon","Longitude (-999: the middle of the map)",-999.0,-999.0,360.0),ParamNumber("lat","Latitude (-999: the middle of the map)",-999.0,-999.0,90.0)},
        {ToolOutput("shading","Map","The frame in the middle")},
        [](ToolContext & ctx)
        {
            GeoMapf * dem = NeedMap(ctx,"dem","elevation model");
            if(dem == nullptr) return false;
            double lon, lat;
            int y, mo, d;
            if(!fhsun::Place(ctx,dem,lon,lat) || !fhsun::DateOf(ctx,y,mo,d)) return false;
            fhsun::Surface s;
            std::string err;
            std::string mode = ctx.args.GetText("mode","both");
            if(!fhsun::MakeSurface(dem,ctx.args.GetData<GeoMapf>("buildings"),nullptr,0.1,s,err)) { ctx.error = err; return false; }
            std::vector<float> slope, aspect;
            fhsun::SlopeAspect(s.dem.get(),slope,aspect);
            double off = fhsun::Offset(ctx.args.GetNumber("utc_offset",-99.0),lon);
            bool year = ctx.args.GetText("over","day") == "year";
            FHAnimation anim(fhgisapi::ScriptPath(ctx.args.GetText("folder","animation_shading")));
            anim.history.type = "shading";
            anim.timeline.start = ctx.args.GetNumber("start",5.0);
            anim.timeline.end = ctx.args.GetNumber("end",21.0);
            anim.timeline.frames = (int)(ctx.args.GetNumber("frames",33));
            double ambient = ctx.args.GetNumber("ambient",0.15), hour = ctx.args.GetNumber("hour",12.0);
            int R = s.dem->nrRows(), C = s.dem->nrCols();
            int mid = anim.timeline.frames / 2;
            GeoMapf * middle = nullptr;
            for(int f = 0; f < anim.timeline.frames; f++)
            {
                if(ctx.Cancelled()) break;
                double t = anim.timeline.Time(f);
                int yy = y, mm = mo, dd = d;
                double h = t;
                if(year) { yy = y; mm = 1; dd = 1; fhsun::AddDays(yy,mm,dd,(int)(std::floor(t)) - 1); h = hour; }
                SolarShadow::SolarPosition p = fhsun::Sun(lon,lat,yy,mm,dd,h - off);
                double az = p.azimuthDeg * 3.14159265358979 / 180.0, el = p.elevationDeg * 3.14159265358979 / 180.0;
                std::shared_ptr<GeoMapf> beam;
                if(mode != "hillshade") beam = fhsun::BeamAt(s,p.azimuthDeg,p.elevationDeg);
                std::unique_ptr<GeoMapf> out(s.dem->GetCopy0());
                for(int r = 0; r < R; r++) for(int c = 0; c < C; c++)
                {
                    if(IsMV(s.dem->data[r][c])) { pcr::setMV(out->data[r][c]); continue; }
                    size_t i = (size_t)(r) * C + c;
                    double cosi = el <= 0? 0.0 : std::sin(el) * std::cos(slope[i]) + std::cos(el) * std::sin(slope[i]) * std::cos(az - aspect[i]);
                    double lit = mode == "shadows"? (el > 0? 1.0 : 0.0) : std::max(0.0,cosi);
                    if(beam && el > 0) lit *= std::clamp((double)(beam->data[r][c]),0.0,1.0);
                    out->data[r][c] = (float)(ambient + (1.0 - ambient) * lit);
                }
                GeoMapf * frame = fhsun::Back(dem,out.get());
                if(!anim.Add(t,"shading",frame)) { delete frame; ctx.error = anim.error; return false; }
                if(f == mid) middle = frame; else delete frame;
                ctx.Progress((double)(f + 1) / anim.timeline.frames,"Frame " + std::to_string(f + 1));
            }
            std::string path = anim.Save();
            if(path.empty()) { delete middle; ctx.error = anim.error; return false; }
            if(middle) ctx.Output(middle,"shading","Shading (middle frame)","AnimatedShading");
            ctx.result_text = std::to_string(anim.Frames()) + " frames in " + path + " (open with Home > Model > History or SimulationHistoryOpen)";
            ctx.Log(ctx.result_text);
            return true;
        });
}
