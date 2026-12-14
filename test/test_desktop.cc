// The desktop while models run (util/platform/fhdesktop.h). On Linux the calls go to programs of the desktop (gdbus,
// notify-send, systemd-inhibit): here stand-ins on the PATH record how they are called. Windows and macOS use calls of
// the system that need a desktop session; they are built on those platforms (CI) and not run here.

#include <gtest/gtest.h>
#include "../util/platform/fhdesktop.h"
#include <filesystem>
#include <fstream>
#include <sstream>
#include <thread>
#include <chrono>

#if !defined(_WIN32) && !defined(__APPLE__) && !defined(__EMSCRIPTEN__)
#include <sys/stat.h>

namespace
{
struct FakeDesktop
{
    std::filesystem::path dir, log;
    std::string old_path;
    FakeDesktop()
    {
        dir = std::filesystem::temp_directory_path() / ("fh_fake_desktop_" + std::to_string((long)(getpid())));
        std::filesystem::create_directories(dir);
        log = dir / "calls.log";
        // each stand-in writes its name and arguments, one per line; systemd-inhibit then runs what it was given
        for(const char * prog : {"gdbus","notify-send","systemd-inhibit"})
        {
            std::filesystem::path p = dir / prog;
            std::ofstream o(p);
            o << "#!/bin/sh\necho \"" << prog << " $*\" >> '" << log.string() << "'\n";
            if(std::string(prog) == "systemd-inhibit") o << "sleep 30\n";
            o.close();
            chmod(p.c_str(),0755);
        }
        const char * pa = std::getenv("PATH");
        old_path = pa? pa : "";
        setenv("PATH",(dir.string() + ":" + old_path).c_str(),1);
    }
    ~FakeDesktop()
    {
        setenv("PATH",old_path.c_str(),1);
        std::error_code ec;
        std::filesystem::remove_all(dir,ec);
    }
    // the calls so far (waits a moment for the programs started in the background)
    std::string Calls(const std::string & expect, int ms = 3000)
    {
        std::string s;
        for(int t = 0; t < ms; t += 50)
        {
            std::ifstream in(log);
            std::stringstream b;
            b << in.rdbuf();
            s = b.str();
            if(s.find(expect) != std::string::npos) break;
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
        return s;
    }
};
}

TEST(DesktopSuite, ProgressGoesToTheLauncher)
{
    FakeDesktop fake;
    FHDesktop d;
    d.Progress(FHDesktopState::Running,0.42);
    std::string c = fake.Calls("progress");
    EXPECT_NE(c.find("gdbus emit --session"),std::string::npos) << c;
    EXPECT_NE(c.find("com.canonical.Unity.LauncherEntry.Update"),std::string::npos) << c;
    EXPECT_NE(c.find("application://fasthazard.desktop"),std::string::npos) << c;
    EXPECT_NE(c.find("'progress': <0.420>"),std::string::npos) << c;
    EXPECT_NE(c.find("'progress-visible': <true>"),std::string::npos) << c;
    // the same again within the throttle: no new call; the end: hidden
    d.Progress(FHDesktopState::Running,0.42);
    std::this_thread::sleep_for(std::chrono::milliseconds(450));
    d.Progress(FHDesktopState::None,0.0);
    c = fake.Calls("'progress-visible': <false>");
    EXPECT_NE(c.find("'progress-visible': <false>"),std::string::npos) << c;
    size_t n = 0, p = 0;
    while((p = c.find("gdbus emit",p)) != std::string::npos) { n++; p++; }
    EXPECT_EQ(n,(size_t)(2)) << c;
}

TEST(DesktopSuite, NotificationAndKeepingAwake)
{
    FakeDesktop fake;
    {
        FHDesktop d;
        EXPECT_TRUE(d.Notify("Flood finished","Done in 1 min 12 s. The results are on the map."));
        std::string c = fake.Calls("notify-send");
        EXPECT_NE(c.find("notify-send -a FastHazard -i fasthazard Flood finished Done in 1 min 12 s"),std::string::npos) << c;
        d.KeepAwake(true);
        c = fake.Calls("systemd-inhibit");
        EXPECT_NE(c.find("systemd-inhibit --what=idle:sleep --who=FastHazard --why=A model is running"),std::string::npos) << c;
        // the inhibitor runs until it is let go
        d.KeepAwake(false);
    }
    // the stand-in of systemd-inhibit sleeps 30 s: it was ended, not left running
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    // the pattern with [s]: it does not match the shell that runs pgrep, whose command line holds the pattern itself
    int alive = std::system(("pgrep -f '" + fake.dir.string() + "/[s]ystemd-inhibit' > /dev/null").c_str());
    EXPECT_NE(alive,0);
}
#endif
