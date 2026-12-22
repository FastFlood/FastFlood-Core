// the native handle of the window (glfwGetWin32Window) is declared at the end of the includes: the Windows headers
// define near and far, which the map and camera headers use as names, so they come last (and the file is built
// without the precompiled header, visualization/CMakeLists.txt)
#include "../../common/defines.h"

#if FF_HAS_VISUAL

/*
 * The desktop around FastHazard while models run (util/platform/fhdesktop.h), with the switches in the settings:
 *  - the progress of the runs on the icon of the program (taskbar, Dock, launcher)
 *  - a notification when a run is done or failed, while FastHazard is in the background (or always), and the window
 *    asks for attention (the taskbar button flashes, the Dock icon bounces, the window is marked urgent)
 *  - the computer kept awake while models run
 *  - the ffmpeg for animations (fhanimexport.h)
 */

#include "fhshell.h"
#include "fhui.h"
#include "fhpanelsshared.h"
#include "fhanimexport.h"
#include "../../util/platform/fhdesktop.h"
#include "../../util/platform/generalsettingsmanager.h"
#include "../../util/platform/filedialog.h"
#include "../../util/media/fhffmpeg.h"
#include "../../common/registry/toolregistry.h"
#include "../../common/assets.h"
#include "imgui.h"
#include "misc/cpp/imgui_stdlib.h"
#include <GLFW/glfw3.h>
#include <map>
#include <set>
#if defined(_WIN32)
    #ifndef NOMINMAX
        #define NOMINMAX
    #endif
    #include <windows.h>
    #undef near
    #undef far
extern "C" HWND glfwGetWin32Window(GLFWwindow * window);
#endif

// the window in front, and asking for attention (fhdesktopattention.cpp: on its own, as X11 defines names such as None)
bool FHWindowInFront(GLFWwindow * win);
void FHRequestWindowAttention(GLFWwindow * win);

namespace
{
FHDesktop & Desk() { static FHDesktop d; return d; }

bool Setting(const char * key, bool def)
{
    return GeneralSettingsManager::getInstance().getSetting<std::string>(key,def? "1" : "0") == "1";
}
void SetSetting(const char * key, bool v)
{
    GeneralSettingsManager::getInstance().setSetting<std::string>(key,v? "1" : "0");
}

std::string DurationText(double s)
{
    char b[48];
    if(s < 60.0) std::snprintf(b,sizeof(b),"%.0f s",s);
    else if(s < 3600.0) std::snprintf(b,sizeof(b),"%d min %02d s",(int)(s / 60.0),(int)(std::fmod(s,60.0)));
    else std::snprintf(b,sizeof(b),"%d h %02d min",(int)(s / 3600.0),(int)(std::fmod(s,3600.0) / 60.0));
    return b;
}
}

// every frame: the progress on the icon, the notifications of runs that ended, keeping awake
void FHDesktopFrame(GLFWwindow * win, bool sim_running)
{
    FHDesktop & d = Desk();
    static bool native_set = false;
    if(!native_set && win != nullptr)
    {
        native_set = true;
#if defined(_WIN32)
        d.SetWindow((void *)(glfwGetWin32Window(win)));
#else
        d.SetWindow((void *)(win));
#endif
        d.SetIcon(ff_core_logo_image_data.data(),64,64);
    }
    //the runs: the progress of those that run (the mean; unknown when one of them has none), and the ones that ended
    static std::map<size_t,ToolRunState> seen;
    int running = 0, unknown = 0;
    double sum = 0.0;
    bool failed_recently = false;
    std::vector<std::shared_ptr<ToolRun>> ended;
    std::set<size_t> now;
    for(const auto & r : GetToolRunManager().Runs())
    {
        if(!r) continue;
        ToolRunState st = r->State();
        now.insert(r->id);
        if(st == ToolRunState::Running)
        {
            running++;
            double p = r->ctx? r->ctx->progress.load() : 0.0;
            if(p <= 0.0) unknown++;
            sum += std::clamp(p,0.0,1.0);
        }
        auto it = seen.find(r->id);
        if(it != seen.end() && it->second == ToolRunState::Running && st != ToolRunState::Running) ended.push_back(r);
        if(st == ToolRunState::Failed && it != seen.end() && it->second == ToolRunState::Running) failed_recently = true;
        seen[r->id] = st;
    }
    for(auto it = seen.begin(); it != seen.end();) { if(now.count(it->first) == 0) it = seen.erase(it); else ++it; }
    if(sim_running) { running++; unknown++; }
    //on the icon
    static double error_until = 0.0;
    double t = ImGui::GetTime();
    if(failed_recently) error_until = t + 6.0;
    if(Setting("DesktopProgress",true))
    {
        if(running > 0) d.Progress(FHDesktopState::Running,unknown == running? -1.0 : sum / running);
        else if(t < error_until) d.Progress(FHDesktopState::Error,1.0);
        else d.Progress(FHDesktopState::None,0.0);
    }else
    {
        d.Progress(FHDesktopState::None,0.0);
    }
    //awake while models run
    d.KeepAwake(running > 0 && Setting("DesktopKeepAwake",true));
    //the runs that ended: a notification when FastHazard is not in front (or always), and attention for the window
    if(!ended.empty())
    {
        bool focused = FHWindowInFront(win);
        bool notify = Setting("DesktopNotify",true) && (!focused || Setting("DesktopNotifyAlways",false));
        for(const auto & r : ended)
        {
            // only runs that took a while: a quick tool is seen done on the screen
            if(r->Elapsed() < 8.0) continue;
            bool ok = r->State() == ToolRunState::Done;
            std::string name = r->tool_name.empty()? r->tool_id : r->tool_name;
            if(notify)
            {
                std::string text = ok? "Done in " + DurationText(r->Elapsed()) + ". The results are on the map." :
                                       (r->ctx && !r->ctx->error.empty()? FHFirstSentence(r->ctx->error,120) : std::string("The run did not finish"));
                d.Notify(name + (ok? " finished" : " failed"),text);
            }
            if(!focused && win != nullptr && Setting("DesktopAttention",true)) FHRequestWindowAttention(win);
        }
    }
}

// the switches in the settings
void FHDesktopSettingsUI()
{
    const FHUI::Palette & c = FHUI::Colors();
    if(FHUI::BeginSection("##setWhilemodelsrun",ICON_LC_BELL,"While models run",nullptr,false))
    {
#if defined(_WIN32)
    const char * icon = "Progress on the taskbar button";
    const char * attn = "Flash the taskbar button when a run ends";
#elif defined(__APPLE__)
    const char * icon = "Progress on the Dock icon";
    const char * attn = "Bounce the Dock icon when a run ends";
#else
    const char * icon = "Progress on the launcher icon";
    const char * attn = "Mark the window as urgent when a run ends";
#endif
    bool v = Setting("DesktopProgress",true);
    if(ImGui::Checkbox(icon,&v)) SetSetting("DesktopProgress",v);
#if !defined(_WIN32) && !defined(__APPLE__)
    FHUI::Tooltip("On desktops whose dock or task manager shows it: the Ubuntu dock, KDE Plasma, dash-to-dock, Plank and others");
#endif
    v = Setting("DesktopNotify",true);
    if(ImGui::Checkbox("Notify when a run is done or failed",&v)) SetSetting("DesktopNotify",v);
    FHUI::Tooltip("A notification of the system for runs that took more than a few seconds");
    if(v)
    {
        ImGui::Indent();
        bool a = Setting("DesktopNotifyAlways",false);
        if(ImGui::Checkbox("Also when FastHazard is in front",&a)) SetSetting("DesktopNotifyAlways",a);
        ImGui::Unindent();
    }
    v = Setting("DesktopAttention",true);
    if(ImGui::Checkbox(attn,&v)) SetSetting("DesktopAttention",v);
    v = Setting("DesktopKeepAwake",true);
    if(ImGui::Checkbox("Keep the computer awake while models run",&v)) SetSetting("DesktopKeepAwake",v);
    FHUI::Tooltip("The computer does not go to sleep during a run (the display may still turn off)");
        FHUI::EndSection();
    }

    if(FHUI::BeginSection("##setAnimations",ICON_LC_FILM,"Animations",nullptr,false))
    {
    static std::string path;
    static bool loaded = false;
    if(!loaded) { path = GeneralSettingsManager::getInstance().getSetting<std::string>("FFmpegPath",""); loaded = true; }
    std::string found = FHAnimationFFmpeg();
    ImGui::PushTextWrapPos(0);
    if(found.empty()) ImGui::TextColored(c.text_secondary,"%s","GIF animations are made by FastHazard. Videos (MP4, WebM) need ffmpeg, which was not found: install it (ffmpeg.org, or brew, winget or apt install ffmpeg) or choose the program.");
    else ImGui::TextColored(c.text_secondary,"Videos are made with %s",found.c_str());
    ImGui::PopTextWrapPos();
    float bw = ImGui::CalcTextSize(ICON_LC_FOLDER_OPEN "  Choose").x + ImGui::GetStyle().FramePadding.x * 4.0f;
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - bw - ImGui::GetStyle().ItemSpacing.x);
    if(ImGui::InputTextWithHint("##ffmpeg","ffmpeg: found by itself",&path)) GeneralSettingsManager::getInstance().setSetting<std::string>("FFmpegPath",path);
    ImGui::SameLine();
    if(FHUI::SecondaryButton(ICON_LC_FOLDER_OPEN "  Choose",ImVec2(bw,0)))
    {
        std::vector<std::string> f = openFileDialog({{"*","Programs"}},false,false);
        if(!f.empty()) { path = f[0]; GeneralSettingsManager::getInstance().setSetting<std::string>("FFmpegPath",path); }
    }
        FHUI::EndSection();
    }
}

#endif
