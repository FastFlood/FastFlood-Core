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
};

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
    //(the time of playback)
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
        //(playing from the live state goes into the history; the last frame of a running simulation is the live state again)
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
    for(const auto & f : j.value("frames",nlohmann::json::array()))
    {
        a->files.push_back(f.get<std::vector<std::string>>());
    }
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
    //(the frame on the map, read when it changes)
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
                m_Window->ShowLiveMap(m,a.maps[mi] + " (history)",first);
            }
        }
    }
    ImGuiIO & io = ImGui::GetIO();
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f,io.DisplaySize.y - 120.0f * s),ImGuiCond_Appearing,ImVec2(0.5f,1.0f));
    ImGui::SetNextWindowSize(ImVec2(560.0f * s,0.0f),ImGuiCond_Appearing);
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
        ImGui::TextColored(c.text_secondary,"Frame %d of %d",m_ArchiveFrame + 1,(int)(a.times.size()));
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
