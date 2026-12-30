#include "../../common/defines.h"

#if FF_HAS_VISUAL

/*
 * The history of simulations
 *  - playback of the frames that a live simulation keeps: play and pause, a frame back and forward, the first and last
 *    frame, the speed (frames per second) and looping; the frame shown is the time of the slider (SimulationSeek)
 *  - maps over the whole history: the maximum of every cell and the time it was reached (for water: the maximum flood
 *    extent and depth, and when it came)
 *  - saving the history to a folder (a GeoTIFF of every map of every frame and history.json with the times), and
 *    opening a saved history again to play it back without the model, also after FastHazard was closed
 * Scripts: SimulationHistorySave, SimulationHistoryOpen, SimulationMaxMap (uiscriptapi.h)
 */

#include "fhshell.h"
#include "fhui.h"
#include "../windowmanager.h"
#include "../uicommands.h"
#include "../../io/iogdal.h"
#include "../../util/platform/filedialog.h"
#include "../../common/registry/datacatalog.h"
#include "imgui.h"
#include "misc/cpp/imgui_stdlib.h"
#include "fhpanelsshared.h"
#include "fhanimexport.h"
#include "fhtimeline.h"
#include "../fhgisutil.h"
#include "../../geospatial/geocoordtransform.h"
#include "../uiscripthost.h"
#include "../../util/media/fhffmpeg.h"
#include <nlohmann/json.hpp>
#include <filesystem>
#include <fstream>
#include <cmath>
#include <chrono>

namespace fs = std::filesystem;

// a saved history: the maps and the files of every frame
struct FHSimArchive
{
    std::string dir;
    std::string type;
    std::vector<std::string> maps;
    std::vector<double> times;                      // seconds
    std::vector<std::vector<std::string>> files;    // [frame][map]
    std::string terrain;                            // the terrain under the frames (a file in dir), or empty
    bool terrain_shown = false;
    std::vector<fhalg::HistoryCurve> curves;        // the numbers that go with the frames (the rain and wind of a storm)
    std::vector<fhalg::HistoryEvent> events;        // what happened (a slope that failed), where and when
};

// the curves and events of history.json (algorithms/animation/animation.h writes them); wrong ones are left out
static void FHReadTimeline(const nlohmann::json & j, FHSimArchive & a)
{
    for(const auto & k : j.value("curves",nlohmann::json::array()))
    {
        fhalg::HistoryCurve c;
        c.name = k.value("name",std::string());
        c.unit = k.value("unit",std::string());
        c.steps = k.value("steps",false);
        c.times = k.value("times",std::vector<double>());
        c.values = k.value("values",std::vector<double>());
        if(!c.times.empty() && c.times.size() == c.values.size()) a.curves.push_back(c);
    }
    for(const auto & k : j.value("events",nlohmann::json::array()))
        a.events.push_back({k.value("t",0.0),k.value("x",0.0),k.value("y",0.0),k.value("kind",std::string()),k.value("text",std::string())});
}

// shows a place of a map (its coordinates), about 1.5 km around it
static void FHShowPlace(GeoMapf & map, double x, double y)
{
    double lon = x, lat = y;
    if(!fhgis::Geographic(&map)) GeoCoordTransformer::GetCoordTransformerSP(map.GetProjection(),GeoProjection::GetFromEPSG(4326))->Transform(1,&lon,&lat);
    double d = 0.0075;
    if(GetUIScriptHost().zoom_to) GetUIScriptHost().zoom_to(BoundingBox(lon - d,lon + d,lat + d,lat - d));
}

// the frame closest to a time (seconds)
static size_t FHNearestFrame(const std::vector<double> & times, double t)
{
    size_t best = 0;
    for(size_t i = 1; i < times.size(); i++)
    {
        if(std::fabs(times[i] - t) < std::fabs(times[best] - t)) best = i;
    }
    return best;
}

// the playback buttons; frame: the frame shown (in/out), true when it changed
static bool FHPlaybackBar(size_t count, size_t & frame, bool & play, float & fps, bool & loop)
{
    float s = FHUI::Scale();
    float bs = ImGui::GetFrameHeight();
    bool changed = false;
    ImGui::PushID("playback");
    if(FHUI::IconButton(ICON_LC_SKIP_BACK,"The first frame",false,bs)) { frame = 0; changed = true; play = false; }
    ImGui::SameLine(0,2.0f * s);
    if(FHUI::IconButton(ICON_LC_STEP_BACK,"A frame back",false,bs) && frame > 0) { frame--; changed = true; play = false; }
    ImGui::SameLine(0,2.0f * s);
    if(FHUI::IconButton(play? ICON_LC_PAUSE : ICON_LC_PLAY,play? "Pause" : "Play the frames",play,bs))
    {
        play = !play;
        if(play && frame + 1 >= count) { frame = 0; changed = true; }
    }
    ImGui::SameLine(0,2.0f * s);
    if(FHUI::IconButton(ICON_LC_STEP_FORWARD,"A frame forward",false,bs) && frame + 1 < count) { frame++; changed = true; play = false; }
    ImGui::SameLine(0,2.0f * s);
    if(FHUI::IconButton(ICON_LC_SKIP_FORWARD,"The last frame",false,bs) && count > 0) { frame = count - 1; changed = true; play = false; }
    ImGui::SameLine(0,8.0f * s);
    ImGui::SetNextItemWidth(90.0f * s);
    ImGui::SliderFloat("##fps",&fps,0.5f,30.0f,"%.1f fps",ImGuiSliderFlags_Logarithmic);
    FHUI::Tooltip("Frames per second of the playback");
    ImGui::SameLine(0,6.0f * s);
    ImGui::Checkbox("Loop",&loop);
    // the time of playback
    static double acc = 0.0;
    if(play && count > 1)
    {
        acc += ImGui::GetIO().DeltaTime * fps;
        while(acc >= 1.0)
        {
            acc -= 1.0;
            if(frame + 1 < count) frame++;
            else if(loop) frame = 0;
            else play = false;
            changed = true;
        }
    }else
    {
        acc = 0.0;
    }
    ImGui::PopID();
    return changed;
}

// --- animations of the frames ---------------------------------------------------------------------------------------------

// the settings of an animation and where it goes: a popup; true when it should start (req filled, the path chosen)
static bool FHAnimationDialog(const char * id, const std::vector<double> & times, const std::string & title_default, FHAnimationRequest & req)
{
    const FHUI::Palette & c = FHUI::Colors();
    float s = FHUI::Scale();
    static int format = 0;                // 0 GIF, 1 MP4, 2 WebM
    static int first = 0, last = -1, every = 1, size_i = 2, quality = 75;
    static float fps = 8.0f;
    static bool stamp = true, loop = true, fit = true;
    static std::string title;
    static std::string ffmpeg;
    static bool ffmpeg_checked = false;
    static const char * last_id = nullptr;
    bool start = false;
    ImGui::SetNextWindowSize(FHUI::FitScreen(ImVec2(440.0f * s,0.0f)),ImGuiCond_Always);
    FHUI::CenterNextWindow();
    if(!ImGui::BeginPopupModal(id,nullptr,ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings)) return false;
    int n = (int)(times.size());
    if(last_id != id || last < 0 || last >= n || ImGui::IsWindowAppearing())
    {
        if(last_id != id || last < 0 || last >= n) { first = 0; last = n - 1; title = title_default; }
        last_id = id;
        ffmpeg_checked = false;
    }
    if(!ffmpeg_checked) { ffmpeg = FHAnimationFFmpeg(); ffmpeg_checked = true; }
    ImGui::PushTextWrapPos(0);
    ImGui::TextColored(c.text_secondary,"%s","Every frame is shown on the map and recorded as it looks there, with the legend. Zoom and style the map first.");
    ImGui::PopTextWrapPos();
    ImGui::Spacing();
    //format
    ImGui::PushFont(FHUI::Font(FHUI::FontBold));
    ImGui::TextUnformatted("Format");
    ImGui::PopFont();
    const char * fmts[] = {"GIF","MP4","WebM"};
    const char * tips[] = {"An animated image: plays everywhere (slides, chats, web pages), best for short loops up to tens of seconds",
                           "A video (H.264): small and smooth, also for long animations; made with the ffmpeg of this computer",
                           "A video (VP9) for web pages; made with the ffmpeg of this computer"};
    for(int i = 0; i < 3; i++)
    {
        if(i > 0) ImGui::SameLine(0,4.0f * s);
        bool off = i > 0 && ffmpeg.empty();
        ImGui::BeginDisabled(off);
        if(FHChip(fmts[i],format == i,tips[i])) format = i;
        ImGui::EndDisabled();
    }
    if(ffmpeg.empty())
    {
        ImGui::PushTextWrapPos(0);
        ImGui::TextColored(c.text_disabled,"%s","Videos need ffmpeg, which was not found: install it (ffmpeg.org, brew, winget or apt) or set its place in Settings, Animations.");
        ImGui::PopTextWrapPos();
        if(format > 0) format = 0;
    }
    ImGui::Spacing();
    //frames
    ImGui::PushFont(FHUI::Font(FHUI::FontBold));
    ImGui::TextUnformatted("Frames");
    ImGui::PopFont();
    ImGui::SetNextItemWidth(-1);
    int fl[2] = {first + 1,last + 1};
    std::string rng = FHAnimationTimeText(times[(size_t)(first)] - times.front()) + "  to  " + FHAnimationTimeText(times[(size_t)(last)] - times.front());
    if(ImGui::SliderInt2("##frames",fl,1,n))
    {
        first = std::clamp(std::min(fl[0],fl[1]) - 1,0,n - 1);
        last = std::clamp(std::max(fl[0],fl[1]) - 1,0,n - 1);
    }
    ImGui::TextColored(c.text_secondary,"%s",rng.c_str());
    ImGui::SameLine();
    ImGui::SetCursorPosX(ImGui::GetContentRegionMax().x - 150.0f * s);
    ImGui::TextColored(c.text_secondary,"%s","every");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(100.0f * s);
    ImGui::SliderInt("##every",&every,1,10,every == 1? "frame" : "%d frames");
    int count = (last - first) / std::max(1,every) + 1;
    //speed
    ImGui::Spacing();
    ImGui::PushFont(FHUI::Font(FHUI::FontBold));
    ImGui::TextUnformatted("Speed");
    ImGui::PopFont();
    ImGui::SetNextItemWidth(-1);
    ImGui::SliderFloat("##fps",&fps,1.0f,30.0f,"%.0f frames per second");
    ImGui::TextColored(c.text_secondary,"%d frames, %.1f seconds long",count,count / std::max(0.5f,fps));
    //size
    ImGui::Spacing();
    ImGui::PushFont(FHUI::Font(FHUI::FontBold));
    ImGui::TextUnformatted("Width");
    ImGui::PopFont();
    const char * sizes[] = {"As the map","1920","1280","960","640"};
    for(int i = 0; i < 5; i++)
    {
        if(i > 0) ImGui::SameLine(0,4.0f * s);
        if(FHChip(sizes[i],size_i == i,i == 0? "The size of the map on the screen" : "Pixels wide (scaled down when the map is wider)")) size_i = i;
    }
    //on the frames
    ImGui::Spacing();
    ImGui::PushFont(FHUI::Font(FHUI::FontBold));
    ImGui::TextUnformatted("On the frames");
    ImGui::PopFont();
    ImGui::Checkbox("Fit the view to the flow",&fit);
    FHUI::Tooltip("Zooms to where the frames have values, with room around it, before recording (off: the view as it is now)");
    ImGui::Checkbox("Time and title",&stamp);
    if(stamp)
    {
        ImGui::SetNextItemWidth(-1);
        ImGui::InputTextWithHint("##title","A title above the time (optional)",&title);
    }
    if(format == 0) ImGui::Checkbox("Loop",&loop);
    else
    {
        ImGui::SetNextItemWidth(-1);
        ImGui::SliderInt("##q",&quality,10,100,"Quality %d");
    }
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();
    float bw = (ImGui::GetContentRegionAvail().x - 8.0f * s) * 0.5f;
    if(FHUI::SecondaryButton("Cancel",ImVec2(bw,0))) ImGui::CloseCurrentPopup();
    ImGui::SameLine(0,8.0f * s);
    if(FHUI::PrimaryButton(ICON_LC_CIRCLE "  Record\xe2\x80\xa6",ImVec2(bw,0)))
    {
        const char * ext = format == 0? "gif" : (format == 1? "mp4" : "webm");
        std::vector<std::string> res = openFileDialog({{ext,fmts[format]}},true,false);
        if(!res.empty())
        {
            std::string path = res[0];
            if(fs::path(path).extension().string().empty()) path += std::string(".") + ext;
            const int widths[] = {0,1920,1280,960,640};
            req = FHAnimationRequest();
            req.times = times;
            req.first = (size_t)(first);
            req.last = (size_t)(last);
            req.every = every;
            req.path = path;
            req.fps = fps;
            req.max_width = widths[size_i];
            req.quality = quality;
            req.loop = loop;
            req.stamp = stamp;
            req.title = stamp? title : std::string();
            req.ffmpeg = ffmpeg;
            req.fit = fit;
            start = true;
            ImGui::CloseCurrentPopup();
        }
    }
    ImGui::EndPopup();
    return start;
}

// --- the history of the live simulation --------------------------------------------------------------------------------

void FHShell::DrawSimHistory()
{
    if(!m_Sim)
    {
        return;
    }
    const FHUI::Palette & c = FHUI::Colors();
    float s = FHUI::Scale();
    std::vector<double> times = m_Sim->HistoryTimes();
    if(times.size() < 2)
    {
        return;
    }
    size_t frame = m_SimSeek < 0.0? times.size() - 1 : FHNearestFrame(times,m_SimSeek * 3600.0);
    bool was_live = m_SimSeek < 0.0;
    if(FHPlaybackBar(times.size(),frame,m_SimPlay,m_SimPlayFps,m_SimLoop))
    {
        // playing from the live state goes into the history; the last frame of a running simulation is the live state again
        SimulationSeek(times[frame] / 3600.0);
    }
    (void)was_live;
    ImGui::TextColored(c.text_secondary,"Frame %d of %d, %s",(int)(frame + 1),(int)(times.size()),m_SimSeek < 0.0? "live" : "history");
    //maps over the whole history
    std::vector<std::string> names = m_Sim->HistoryNames();
    if(FHUI::SecondaryButton(ICON_LC_ARROW_UP_TO_LINE "  Maximum over time",ImVec2((ImGui::GetContentRegionAvail().x - 6.0f * s) * 0.5f,0)))
    {
        std::string made = SimulationMaxMap(names.empty()? std::string() : names[0]);
        Message(made.empty()? "No history" : "Maximum over time",made.empty()? "The simulation has no frames yet" : made,made.empty()? 2 : 1);
    }
    FHUI::Tooltip("The maximum of every cell over all frames, and the time it was reached (hours), as new data");
    ImGui::SameLine(0,6.0f * s);
    if(FHUI::SecondaryButton(ICON_LC_SAVE "  Save history",ImVec2(-1,0)))
    {
        std::vector<std::string> d = openFolderDialog(true,false);
        if(!d.empty())
        {
            long long stamp = (long long)(std::chrono::system_clock::now().time_since_epoch().count() % 100000000LL);
            std::string dir = (fs::path(d[0]) / ("simulation_" + std::to_string(stamp))).string();
            m_Window->Command("SimulationHistorySave(" + ScriptQuote(dir) + ")");
        }
    }
    FHUI::Tooltip("Every frame as GeoTIFF files with history.json, to play back later (Open history)");
    if(FHUI::SecondaryButton(ICON_LC_CLAPPERBOARD "  Export animation\xe2\x80\xa6",ImVec2(-1,0))) ImGui::OpenPopup("Export animation##sim");
    FHUI::Tooltip("The frames as an animated GIF or a video (MP4, WebM), as the map shows them");
    FHAnimationRequest req;
    if(FHAnimationDialog("Export animation##sim",times,"Simulation",req))
    {
        req.source = 0;
        SimulationSeek(times[req.first] / 3600.0);
        m_SimPlay = false;
        FHAnimationBegin(req);
    }
}

std::string FHShell::SimulationMaxMap(const std::string & name_in)
{
    if(!m_Sim)
    {
        return "";
    }
    std::vector<double> times = m_Sim->HistoryTimes();
    std::vector<std::string> names = m_Sim->HistoryNames();
    std::string name = name_in.empty() && !names.empty()? names[0] : name_in;
    GeoMapf * mx = nullptr;
    GeoMapf * tm = nullptr;
    for(double t : times)
    {
        std::shared_ptr<GeoMapf> f = m_Sim->HistoryFrame(name,t);
        if(!f) continue;
        if(mx == nullptr)
        {
            mx = f->GetCopy();
            tm = f->GetCopy0();
            for(int r = 0; r < tm->nrRows(); r++)
                for(int cc = 0; cc < tm->nrCols(); cc++)
                    if(!pcr::isMV(tm->data[r][cc])) tm->data[r][cc] = (float)(t / 3600.0);
            continue;
        }
        if(f->nrRows() != mx->nrRows() || f->nrCols() != mx->nrCols()) continue;
        for(int r = 0; r < mx->nrRows(); r++)
        {
            for(int cc = 0; cc < mx->nrCols(); cc++)
            {
                float v = f->data[r][cc];
                if(pcr::isMV(v)) continue;
                if(pcr::isMV(mx->data[r][cc]) || v > mx->data[r][cc])
                {
                    mx->data[r][cc] = v;
                    tm->data[r][cc] = (float)(t / 3600.0);
                }
            }
        }
    }
    if(mx == nullptr)
    {
        return "";
    }
    std::string base = name.empty()? std::string("simulation") : name;
    std::string n1 = GetDataCatalog().UniqueName("Maximum " + base);
    std::string n2 = GetDataCatalog().UniqueName("Time of maximum " + base + " (h)");
    std::shared_ptr<DataItem> a = GetDataCatalog().Add<GeoMapf>(mx,n1,"Simulation","The maximum of " + base + " over " + std::to_string(times.size()) + " frames");
    GetDataCatalog().Add<GeoMapf>(tm,n2,"Simulation","The time (hours) when " + base + " was the highest");
    if(a) m_Window->ShowData(a);
    return n1;
}

// --- saving and opening a history ---------------------------------------------------------------------------------------

bool FHShell::SaveSimHistory(const std::string & dir, std::string & report)
{
    if(!m_Sim)
    {
        report = "There is no simulation";
        return false;
    }
    std::vector<double> times = m_Sim->HistoryTimes();
    std::vector<std::string> names = m_Sim->HistoryNames();
    if(times.empty() || names.empty())
    {
        report = "The simulation has no frames";
        return false;
    }
    std::error_code ec;
    fs::create_directories(dir,ec);
    nlohmann::json j;
    j["format"] = "fasthazard-simulation-history";
    j["version"] = 1;
    j["type"] = m_Sim->TypeId();
    j["maps"] = names;
    j["times"] = times;
    nlohmann::json frames = nlohmann::json::array();
    size_t written = 0;
    for(size_t i = 0; i < times.size(); i++)
    {
        nlohmann::json ff = nlohmann::json::array();
        for(size_t m = 0; m < names.size(); m++)
        {
            std::shared_ptr<GeoMapf> f = m_Sim->HistoryFrame(names[m],times[i]);
            std::string safe;
            for(char ch : names[m]) safe.push_back(std::isalnum((unsigned char)(ch))? ch : '_');
            char fn[64];
            std::snprintf(fn,sizeof(fn),"_%05d.tif",(int)(i));
            std::string file = safe + fn;
            if(f && writeRaster(*f,(fs::path(dir) / file).string(),"GTiff") >= 0)
            {
                written++;
            }
            ff.push_back(file);
        }
        frames.push_back(ff);
    }
    j["frames"] = frames;
    std::ofstream o(fs::path(dir) / "history.json");
    o << j.dump(1);
    report = std::to_string(times.size()) + " frames of " + std::to_string(names.size()) + " maps saved in " + dir;
    return written > 0;
}

bool FHShell::OpenSimHistory(const std::string & path, std::string & report)
{
    fs::path p(path);
    std::error_code ec;
    if(fs::is_directory(p,ec)) p /= "history.json";
    std::ifstream in(p);
    nlohmann::json j;
    try
    {
        in >> j;
    }catch(...)
    {
        report = "Not a saved history: " + p.string();
        return false;
    }
    if(j.value("format",std::string()) != "fasthazard-simulation-history")
    {
        report = "Not a saved history: " + p.string();
        return false;
    }
    auto a = std::make_shared<FHSimArchive>();
    a->dir = p.parent_path().string();
    a->type = j.value("type",std::string());
    a->maps = j.value("maps",std::vector<std::string>());
    a->times = j.value("times",std::vector<double>());
    a->terrain = j.value("terrain",std::string());
    for(const auto & f : j.value("frames",nlohmann::json::array()))
    {
        a->files.push_back(f.get<std::vector<std::string>>());
    }
    try { FHReadTimeline(j,*a); } catch(const nlohmann::json::exception &) { a->curves.clear(); a->events.clear(); }
    if(a->times.empty() || a->files.size() != a->times.size() || a->maps.empty())
    {
        report = "The saved history has no frames";
        return false;
    }
    m_Archive = a;
    m_ArchiveMap = 0;
    m_ArchiveFrame = (int)(a->times.size()) - 1;
    m_ArchiveShownFrame = -1;
    m_ArchiveOpen = true;
    report = std::to_string(a->times.size()) + " frames of " + std::to_string(a->maps.size()) + " maps";
    return true;
}

void FHShell::DrawArchivePlayer()
{
    if(!m_Archive || !m_ArchiveOpen)
    {
        return;
    }
    const FHUI::Palette & c = FHUI::Colors();
    float s = FHUI::Scale();
    FHSimArchive & a = *m_Archive;
    // the frame on the map, read when it changes
    if(m_ArchiveShownFrame != m_ArchiveFrame || m_ArchiveShownMap != m_ArchiveMap)
    {
        m_ArchiveShownFrame = m_ArchiveFrame;
        m_ArchiveShownMap = m_ArchiveMap;
        size_t fi = (size_t)(std::clamp(m_ArchiveFrame,0,(int)(a.times.size()) - 1));
        size_t mi = (size_t)(std::clamp(m_ArchiveMap,0,(int)(a.maps.size()) - 1));
        if(mi < a.files[fi].size())
        {
            std::string file = (fs::path(a.dir) / a.files[fi][mi]).string();
            GeoMapf * m = readRaster(file);
            if(m != nullptr)
            {
                bool first = !m_ArchiveFrameMap;
                m_ArchiveFrameMap.reset(m);
                // the name as the legend shows it: "Depth", not "depth (history)"
                std::string nm = a.maps[mi];
                std::replace(nm.begin(),nm.end(),'_',' ');
                if(!nm.empty()) nm[0] = (char)(std::toupper((unsigned char)(nm[0])));
                m_Window->ShowLiveMap(m,nm,first);
            }
            //the terrain of the history under the frames: a light grey hillshade, once
            if(!a.terrain.empty() && !a.terrain_shown)
            {
                a.terrain_shown = true;
                std::string tname = "Terrain (" + fs::path(a.dir).filename().string() + ")";
                std::shared_ptr<DataItem> d = GetDataCatalog().Find(tname);
                if(!d) d = DataCatalog::Read((fs::path(a.dir) / a.terrain).string(),tname,"Results");
                if(d)
                {
                    // once: a history opened again uses the layer it already has
                    std::shared_ptr<UILayer> tl = m_Window->GetLayerByName(d->Name());
                    if(!tl) { m_Window->ShowData(d,false); tl = m_Window->GetLayerByName(d->Name()); }
                    if(tl)
                    {
                        if(MapLayerStyle * st = tl->GetStyleRP())
                        {
                            ColorGradient gr;
                            gr.m_Gradient_Stops = {0.0f,1.0f};
                            gr.m_Gradient_Colors = {ColorF(0.42f,0.43f,0.45f,1.0f),ColorF(1.0f,1.0f,1.0f,1.0f)};
                            st->m_ColorGradientb1 = gr;
                            st->m_HSMode = 3;
                            st->m_HSAngleHor = 315.0;
                            st->m_HSAngleVer = 45.0;
                            st->m_transparency = 0.45f;
                        }
                        if(tl->IsHillshadeAble()) tl->SetHillshade(true);
                        tl->SetActive(true);
                        m_Window->MoveLayer(tl,-100000);
                    }
                }
            }
        }
    }
    // while an animation is recorded the frames are loaded, the player is not drawn over the map
    if(ExportHidesPanels()) return;
    ImGuiIO & io = ImGui::GetIO();
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f,io.DisplaySize.y - 120.0f * s),ImGuiCond_Appearing,ImVec2(0.5f,1.0f));
    ImGui::SetNextWindowSize(FHUI::FitScreen(ImVec2(560.0f * s,0.0f)),ImGuiCond_Always);          // (as high as its content)
    bool open = true;
    if(ImGui::Begin(ICON_LC_HISTORY "  Saved simulation###simarchive",&open,ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings))
    {
        ImGui::TextColored(c.text_secondary,"%s  %s",a.type.c_str(),a.dir.c_str());
        if(a.maps.size() > 1)
        {
            ImGui::SetNextItemWidth(-1.0f);
            if(ImGui::BeginCombo("##amap",a.maps[(size_t)(m_ArchiveMap)].c_str()))
            {
                for(size_t i = 0; i < a.maps.size(); i++)
                {
                    if(ImGui::Selectable(a.maps[i].c_str(),(int)(i) == m_ArchiveMap)) m_ArchiveMap = (int)(i);
                }
                ImGui::EndCombo();
            }
        }
        size_t frame = (size_t)(std::max(0,m_ArchiveFrame));
        if(FHPlaybackBar(a.times.size(),frame,m_ArchivePlay,m_SimPlayFps,m_SimLoop))
        {
            m_ArchiveFrame = (int)(frame);
        }
        float hv = (float)(a.times[(size_t)(m_ArchiveFrame)] / 3600.0);
        ImGui::SetNextItemWidth(-1.0f);
        if(ImGui::SliderFloat("##atime",&hv,(float)(a.times.front() / 3600.0),(float)(a.times.back() / 3600.0),"%.2f h"))
        {
            m_ArchiveFrame = (int)(FHNearestFrame(a.times,hv * 3600.0));
        }
        // the storm over the frames, and what happened in it
        if(!a.curves.empty() || !a.events.empty())
        {
            double now = a.times[(size_t)(m_ArchiveFrame)];
            if(FHTimelineStrip("##storm",a.curves,a.events,a.times.front(),a.times.back(),now,72.0f * s))
            {
                m_ArchiveFrame = (int)(FHNearestFrame(a.times,now));
                m_ArchivePlay = false;
            }
        }
        if(!a.events.empty() && ImGui::TreeNodeEx("##events",ImGuiTreeNodeFlags_SpanAvailWidth,"What happened (%d)",(int)(a.events.size())))
        {
            if(ImGui::BeginChild("##eventlist",ImVec2(0,3.5f * ImGui::GetTextLineHeightWithSpacing())))
            {
                for(size_t i = 0; i < a.events.size(); i++)
                {
                    const fhalg::HistoryEvent & e = a.events[i];
                    int m = (int)(e.t / 60.0);
                    char line[256];
                    std::snprintf(line,sizeof(line),"%d:%02d h   %s##%d",m / 60,m % 60,e.text.c_str(),(int)(i));
                    if(ImGui::Selectable(line,false))
                    {
                        m_ArchiveFrame = (int)(FHNearestFrame(a.times,e.t));
                        m_ArchivePlay = false;
                        if(m_ArchiveFrameMap) FHShowPlace(*m_ArchiveFrameMap,e.x,e.y);
                    }
                }
            }
            ImGui::EndChild();
            ImGui::TreePop();
        }
        ImGui::TextColored(c.text_secondary,"Frame %d of %d",m_ArchiveFrame + 1,(int)(a.times.size()));
        ImGui::SameLine();
        float bw = ImGui::CalcTextSize(ICON_LC_CLAPPERBOARD "  Export animation...").x + 24.0f * s;
        ImGui::SetCursorPosX(ImGui::GetContentRegionMax().x - bw);
        if(FHUI::SecondaryButton(ICON_LC_CLAPPERBOARD "  Export animation\xe2\x80\xa6",ImVec2(bw,0))) ImGui::OpenPopup("Export animation##archive");
        FHUI::Tooltip("The frames as an animated GIF or a video (MP4, WebM), as the map shows them");
        FHAnimationRequest req;
        std::string ttl = a.maps.empty()? a.type : a.maps[(size_t)(std::clamp(m_ArchiveMap,0,(int)(a.maps.size()) - 1))];
        if(FHAnimationDialog("Export animation##archive",a.times,ttl,req))
        {
            req.source = 1;
            req.history = a.dir;
            req.history_map = m_ArchiveMap;
            m_ArchivePlay = false;
            m_ArchiveFrame = (int)(req.first);
            FHAnimationBegin(req);
        }
    }
    ImGui::End();
    if(!open)
    {
        m_ArchiveOpen = false;
        m_ArchivePlay = false;
        if(!m_Sim) m_Window->RemoveLiveMap();
        m_ArchiveFrameMap.reset();
    }
}

#endif
