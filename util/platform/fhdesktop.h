#ifndef FHDESKTOP_H
#define FHDESKTOP_H

/*
 * The desktop around the window: progress on the icon of the program, a notification when something is done, and
 * keeping the computer awake while models run. Each platform its own way, nothing that needs a library to link:
 *
 *  - progress on the icon: Windows the taskbar button (ITaskbarList3: a bar, red on an error, an indeterminate pulse);
 *    macOS a badge with the percentage on the Dock icon (NSDockTile through the Objective-C runtime); Linux the
 *    launcher of the desktop (com.canonical.Unity.LauncherEntry over D-Bus with gdbus: the Ubuntu dock, KDE Plasma,
 *    dash-to-dock and others that read it), for fasthazard.desktop
 *  - notifications: Windows a notification of the system tray icon (shown as a toast on Windows 10 and 11); macOS
 *    through osascript (display notification); Linux notify-send (libnotify). All as separate programs or calls that
 *    fail quietly when the desktop has no such service
 *  - keeping awake: Windows SetThreadExecutionState; macOS caffeinate -i -w <pid>; Linux systemd-inhibit (idle and
 *    sleep) while a process waits; ended when the models are done
 *
 * Calls come from the interface thread. That is not the thread of the window (on the desktop the window and its
 * messages belong to the main thread, which waits for the interface thread between two frames), so nothing here sends
 * a message to the window: that would wait forever. Progress: fraction in 0..1, or < 0 for a run without a known
 * progress.
 */

#include <string>
#include <vector>
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <chrono>
#include <thread>
#include <algorithm>

#if defined(_WIN32)
    #ifndef NOMINMAX
        #define NOMINMAX
    #endif
    #include <windows.h>
    #include <shobjidl.h>
    #include <shellapi.h>
#elif defined(__APPLE__)
    #include <objc/objc.h>
    #include <objc/runtime.h>
    #include <objc/message.h>
    #include <unistd.h>
    #include <signal.h>
    #include <sys/wait.h>
#elif !defined(__EMSCRIPTEN__)
    #include <unistd.h>
    #include <signal.h>
    #include <sys/wait.h>
#endif

enum class FHDesktopState { None, Running, Error };

namespace fhdesktop_detail
{
#if !defined(_WIN32) && !defined(__EMSCRIPTEN__)
// a program started without waiting for it (its own process group, output discarded); the pid, -1 when it failed
inline pid_t Spawn(const std::vector<std::string> & args)
{
    pid_t pid = fork();
    if(pid > 0)
    {
        // its own process group from the start, set on both sides: a kill of the group right after cannot miss it
        setpgid(pid,pid);
        return pid;
    }
    if(pid < 0) return pid;
    setpgid(0,0);
    FILE * n = std::fopen("/dev/null","w");
    if(n) { dup2(fileno(n),1); dup2(fileno(n),2); }
    std::vector<char *> argv;
    for(const std::string & s : args) argv.push_back(const_cast<char *>(s.c_str()));
    argv.push_back(nullptr);
    execvp(args[0].c_str(),argv.data());
    _exit(127);
}
// reaps the programs that ended (so they do not stay as zombies)
inline void Reap()
{
    int st = 0;
    while(waitpid(-1,&st,WNOHANG) > 0) {}
}
#endif
}

class FHDesktop
{
public:
    std::string app_name = "FastHazard";
    std::string desktop_id = "fasthazard.desktop";   // Linux: the desktop entry of the launcher

    // the window of the program (HWND on Windows, NSWindow * on macOS, unused on Linux)
    void SetWindow(void * native) { native_ = native; }

    // the icon of the notifications (Windows: the tray icon; other desktops show the icon of the program), from RGBA
    //pixels. Made here and not asked of the window: the window belongs to another thread (see the top of this file)
    void SetIcon(const unsigned char * rgba, int width, int height)
    {
#if defined(_WIN32)
        if(rgba == nullptr || width <= 0 || height <= 0) return;
        BITMAPV5HEADER bi = {};
        bi.bV5Size = sizeof(bi);
        bi.bV5Width = width;
        bi.bV5Height = -height;
        bi.bV5Planes = 1;
        bi.bV5BitCount = 32;
        bi.bV5Compression = BI_BITFIELDS;
        bi.bV5RedMask = 0x00ff0000;
        bi.bV5GreenMask = 0x0000ff00;
        bi.bV5BlueMask = 0x000000ff;
        bi.bV5AlphaMask = 0xff000000;
        unsigned char * bgra = nullptr;
        HDC dc = GetDC(nullptr);
        HBITMAP color = CreateDIBSection(dc,(BITMAPINFO *)(&bi),DIB_RGB_COLORS,(void **)(&bgra),nullptr,0);
        ReleaseDC(nullptr,dc);
        HBITMAP mask = CreateBitmap(width,height,1,1,nullptr);
        if(color != nullptr && mask != nullptr && bgra != nullptr)
        {
            for(int i = 0; i < width * height; i++)
            {
                bgra[4 * i + 0] = rgba[4 * i + 2];
                bgra[4 * i + 1] = rgba[4 * i + 1];
                bgra[4 * i + 2] = rgba[4 * i + 0];
                bgra[4 * i + 3] = rgba[4 * i + 3];
            }
            ICONINFO ii = {};
            ii.fIcon = TRUE;
            ii.hbmMask = mask;
            ii.hbmColor = color;
            if(HICON made = CreateIconIndirect(&ii))
            {
                if(icon_ != nullptr) DestroyIcon(icon_);
                icon_ = made;
            }
        }
        if(color != nullptr) DeleteObject(color);
        if(mask != nullptr) DeleteObject(mask);
#else
        (void)(rgba);
        (void)(width);
        (void)(height);
#endif
    }

    // progress on the icon of the program (throttled: the desktop is told at most a few times a second)
    void Progress(FHDesktopState state, double fraction)
    {
        auto now = std::chrono::steady_clock::now();
        bool same = state == state_ && (state != FHDesktopState::Running || std::fabs(fraction - fraction_) < 0.01);
        if(same) return;
        if(state == state_ && std::chrono::duration<double>(now - last_).count() < 0.4) return;
        state_ = state;
        fraction_ = fraction;
        last_ = now;
#if defined(_WIN32)
        if(native_ == nullptr) return;
        if(!taskbar_)
        {
            CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
            if(FAILED(CoCreateInstance(CLSID_TaskbarList,nullptr,CLSCTX_INPROC_SERVER,IID_ITaskbarList3,(void **)(&taskbar_)))) { taskbar_ = nullptr; return; }
            taskbar_->HrInit();
        }
        HWND w = (HWND)(native_);
        if(state == FHDesktopState::None) taskbar_->SetProgressState(w,TBPF_NOPROGRESS);
        else if(fraction < 0.0) taskbar_->SetProgressState(w,TBPF_INDETERMINATE);
        else
        {
            taskbar_->SetProgressState(w,state == FHDesktopState::Error? TBPF_ERROR : TBPF_NORMAL);
            taskbar_->SetProgressValue(w,(ULONGLONG)(std::lround(std::clamp(fraction,0.0,1.0) * 1000.0)),1000);
        }
#elif defined(__APPLE__)
        // the Dock tile of the application: a badge with the percentage, or a dot for a run without a known progress
        std::string label;
        if(state == FHDesktopState::Error) label = "!";
        else if(state == FHDesktopState::Running) label = fraction < 0.0? "\xe2\x80\xa2" : std::to_string((int)(std::lround(std::clamp(fraction,0.0,1.0) * 100.0))) + "%";
        id app = ((id (*)(id,SEL))objc_msgSend)((id)(objc_getClass("NSApplication")),sel_registerName("sharedApplication"));
        if(app == nullptr) return;
        id tile = ((id (*)(id,SEL))objc_msgSend)(app,sel_registerName("dockTile"));
        id str = label.empty()? nullptr : ((id (*)(id,SEL,const char *))objc_msgSend)((id)(objc_getClass("NSString")),sel_registerName("stringWithUTF8String:"),label.c_str());
        ((void (*)(id,SEL,id))objc_msgSend)(tile,sel_registerName("setBadgeLabel:"),str);
#elif !defined(__EMSCRIPTEN__)
        // the launcher entry of the desktop: a signal on the session bus, with gdbus when it is there
        fhdesktop_detail::Reap();
        if(!HasProgram("gdbus")) return;
        char props[160];
        bool vis = state != FHDesktopState::None;
        std::snprintf(props,sizeof(props),"{'progress': <%.3f>, 'progress-visible': <%s>, 'urgent': <%s>}",vis && fraction >= 0.0? std::clamp(fraction,0.0,1.0) : 0.0,
                      vis && fraction >= 0.0? "true" : "false",state == FHDesktopState::Error? "true" : "false");
        fhdesktop_detail::Spawn({"gdbus","emit","--session","--object-path","/com/fasthazard/launcherentry","--signal",
                                 "com.canonical.Unity.LauncherEntry.Update","application://" + desktop_id,props});
#else
        (void)(fraction);
#endif
    }

    // a notification of the system (title and text); false when this desktop has none
    bool Notify(const std::string & title, const std::string & text)
    {
#if defined(_WIN32)
        if(native_ == nullptr) return false;
        // a tray icon of the program for the notification; Windows 10 and 11 show it as a toast
        NOTIFYICONDATAW nid = {};
        nid.cbSize = sizeof(nid);
        nid.hWnd = (HWND)(native_);
        nid.uID = 0x4648;
        nid.uFlags = NIF_ICON | NIF_TIP | NIF_INFO;
        nid.hIcon = icon_ != nullptr? icon_ : LoadIcon(nullptr,IDI_APPLICATION);
        Copy(nid.szTip,sizeof(nid.szTip) / sizeof(wchar_t),app_name);
        Copy(nid.szInfoTitle,sizeof(nid.szInfoTitle) / sizeof(wchar_t),title);
        Copy(nid.szInfo,sizeof(nid.szInfo) / sizeof(wchar_t),text);
        nid.dwInfoFlags = NIIF_USER | NIIF_LARGE_ICON;
        if(!tray_) { tray_ = Shell_NotifyIconW(NIM_ADD,&nid) != FALSE; return tray_; }
        return Shell_NotifyIconW(NIM_MODIFY,&nid) != FALSE;
#elif defined(__APPLE__)
        std::string script = "display notification " + AppleQuote(text) + " with title " + AppleQuote(title);
        fhdesktop_detail::Reap();
        return fhdesktop_detail::Spawn({"osascript","-e",script}) > 0;
#elif !defined(__EMSCRIPTEN__)
        fhdesktop_detail::Reap();
        if(!HasProgram("notify-send")) return false;
        return fhdesktop_detail::Spawn({"notify-send","-a",app_name,"-i","fasthazard",title,text}) > 0;
#else
        (void)(title); (void)(text);
        return false;
#endif
    }

    // keeps the computer from sleeping while on (the display may still turn off)
    void KeepAwake(bool on)
    {
        if(on == awake_) return;
        awake_ = on;
#if defined(_WIN32)
        SetThreadExecutionState(on? (ES_CONTINUOUS | ES_SYSTEM_REQUIRED) : ES_CONTINUOUS);
#elif defined(__APPLE__)
        if(on) inhibit_ = fhdesktop_detail::Spawn({"caffeinate","-i","-w",std::to_string((long)(getpid()))});
        else if(inhibit_ > 0) { kill(inhibit_,SIGTERM); inhibit_ = -1; fhdesktop_detail::Reap(); }
#elif !defined(__EMSCRIPTEN__)
        if(on)
        {
            if(HasProgram("systemd-inhibit"))
            {
                // an inhibitor held while sleep waits; ended with it, or when FastHazard ends: the pid it watches
                std::string cmd = "while kill -0 " + std::to_string((long)(getpid())) + " 2>/dev/null; do sleep 5; done";
                inhibit_ = fhdesktop_detail::Spawn({"systemd-inhibit","--what=idle:sleep","--who=" + app_name,"--why=A model is running","sh","-c",cmd});
            }
        }else if(inhibit_ > 0)
        {
            kill(-inhibit_,SIGTERM);
            kill(inhibit_,SIGTERM);
            inhibit_ = -1;
            fhdesktop_detail::Reap();
        }
#endif
    }

    ~FHDesktop()
    {
        KeepAwake(false);
#if defined(_WIN32)
        if(tray_)
        {
            NOTIFYICONDATAW nid = {};
            nid.cbSize = sizeof(nid);
            nid.hWnd = (HWND)(native_);
            nid.uID = 0x4648;
            Shell_NotifyIconW(NIM_DELETE,&nid);
        }
        if(taskbar_) taskbar_->Release();
        if(icon_ != nullptr) DestroyIcon(icon_);
#endif
    }

private:
    void * native_ = nullptr;
    FHDesktopState state_ = FHDesktopState::None;
    double fraction_ = -2.0;
    std::chrono::steady_clock::time_point last_{};
    bool awake_ = false;
#if defined(_WIN32)
    ITaskbarList3 * taskbar_ = nullptr;
    HICON icon_ = nullptr;
    bool tray_ = false;
    static void Copy(wchar_t * dst, size_t n, const std::string & s)
    {
        int k = MultiByteToWideChar(CP_UTF8,0,s.c_str(),-1,dst,(int)(n));
        if(k <= 0 && n > 0) dst[0] = 0;
        dst[n - 1] = 0;
    }
#else
    long inhibit_ = -1;
    std::vector<std::pair<std::string,bool>> have_;
    // a program on the PATH (looked up once)
    bool HasProgram(const std::string & name)
    {
        for(const auto & h : have_) if(h.first == name) return h.second;
        bool found = false;
        if(const char * p = std::getenv("PATH"))
        {
            std::string s = p;
            size_t a = 0;
            while(a <= s.size() && !found)
            {
                size_t b = s.find(':',a);
                if(b == std::string::npos) b = s.size();
                std::string f = s.substr(a,b - a) + "/" + name;
                found = !s.empty() && access(f.c_str(),X_OK) == 0;
                a = b + 1;
            }
        }
        have_.push_back({name,found});
        return found;
    }
#if defined(__APPLE__)
    static std::string AppleQuote(const std::string & s)
    {
        std::string r = "\"";
        for(char ch : s) { if(ch == '"' || ch == '\\') r += '\\'; r += ch; }
        return r + "\"";
    }
#endif
#endif
};

#endif // FHDESKTOP_H
