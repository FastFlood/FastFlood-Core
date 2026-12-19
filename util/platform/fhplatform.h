#ifndef FHPLATFORM_H
#define FHPLATFORM_H

/*
 * The platform layer: what differs between Windows, macOS, Linux and the browser (WebAssembly), behind one interface,
 * so that the rest of the code asks instead of testing _WIN32, __APPLE__ or __EMSCRIPTEN__ itself. A new platform is
 * then this folder, not a search through the code.
 *
 *   fhplatform::Current(), Name()              which system
 *   fhplatform::Caps()                         what it can do: run programs, native file dialogs, open links in other
 *                                              programs, register links, a credential store, GPU compute, ...
 *   fhplatform::Env()                          an environment variable (UTF-8, also on Windows)
 *   fhplatform::HomeDir(), FastHazardDir(),    the folders of the user: <home>, <home>/FastHazard (cache, secrets of
 *     DotDir(), SettingsDir()                  the last resort, trusted scripts), <home>/.fasthazard (history),
 *                                              the settings (%APPDATA%/FastHazard on Windows, ~/.fasthazard elsewhere)
 *   fhplatform::LocalTime(), UtcTime()         a time as calendar fields (localtime_s / localtime_r)
 *   fhplatform::PathKey()                      a path to compare with others (lower case where names are not case
 *                                              sensitive)
 *   fhplatform::ExeSuffix()                    ".exe" or ""
 *   fhplatform::OpenFile()                     fopen of a UTF-8 path
 *
 * The other headers of util/platform are the parts (README.md lists them): processes (processrun.h), file dialogs
 * (filedialog.h), the credential store (fhsecretstore.h), the clipboard (fhclipboard.h), opening links and files
 * (openexternal.h), the program's own path (executablepath.h: getExecutablePath, getExecutableDirectory), DPI (fhdpi.h), the console (fhconsole.h), crash
 * reports (crashhandler.h), TLS of curl (fhcurltls.h), links to scenarios (fhlinkhandler.h).
 * The folders keep the places they always had: data of users stays where it is.
 */

#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <string>
#include <algorithm>
#include <filesystem>
#include <system_error>
// (no <windows.h> here: this header is included widely, and windows.h brings macros such as min and max)

namespace fhplatform
{

enum class System { Windows, MacOS, Linux, Browser, Other };

constexpr System Current()
{
#if defined(__EMSCRIPTEN__)
    return System::Browser;
#elif defined(_WIN32)
    return System::Windows;
#elif defined(__APPLE__)
    return System::MacOS;
#elif defined(__linux__)
    return System::Linux;
#else
    return System::Other;
#endif
}

inline const char * Name()
{
    switch(Current())
    {
    case System::Windows: return "Windows";
    case System::MacOS: return "macOS";
    case System::Linux: return "Linux";
    case System::Browser: return "browser";
    default: return "other";
    }
}

// what the platform can do; the interface shows only what works (a menu item that can not work is not there)
struct Capabilities
{
    bool run_programs = true;          // start other programs (the command line models, Python, scripts of the system)
    bool run_models = true;            // run the hazard models: their programs on a computer; in the browser and the
                                       // Android app the models module, a run in a worker of its own (processrunweb.h)
    bool native_file_dialogs = true;   // the open and save dialogs of the system (the browser: upload and download)
    bool real_files = true;            // files and folders of the computer (the browser: its own file system)
    bool open_external = true;         // open a link or file in another program (the browser: a new tab, no files)
    bool link_handler = true;          // fasthazard:// links start this program (fhlinkhandler.h)
    bool secret_store = true;          // a credential store of the system
    bool gpu_compute = true;           // compute shaders (OpenGL 4.3): the GPU flood solver, GPU kernels
    bool background_tasks = true;      // scheduled tasks of the system (fhscheduler.h)
    bool local_server = true;          // a server on a port of this computer (fhserver.cpp)
    bool screenshots_to_clipboard = false; // an image on the clipboard (Windows)
    size_t memory_limit = 0;           // bytes the program can use at most (0: the computer's)
};

inline const Capabilities & Caps()
{
    static const Capabilities c = []()
    {
        Capabilities k;
#if defined(__EMSCRIPTEN__)
        k.run_programs = false;
        // (the page sets FH_MODELS when the models module is next to the program, wasm/app/models.js)
        const char * models = std::getenv("FH_MODELS");
        k.run_models = models != nullptr && std::string(models) == "1";
        k.native_file_dialogs = false;
        k.real_files = false;
        k.link_handler = false;
        k.secret_store = false;
        k.gpu_compute = false;         // WebGL 2 has no compute shaders (see documentation/rendering-and-gpu.md)
        k.background_tasks = false;
        k.local_server = false;
        // -sMAXIMUM_MEMORY of wasm/CMakeLists.txt: 4 GB (the last page less, size_t has 32 bits here), or what the page
        // could reserve on this device (FH_MEMORY_LIMIT, bytes, set by wasm/app/index.html)
        k.memory_limit = (size_t)0xFFFF0000u;
        if(const char * e = std::getenv("FH_MEMORY_LIMIT"))
        {
            unsigned long long v = std::strtoull(e,nullptr,10);
            if(v >= ((unsigned long long)256 << 20) && v < k.memory_limit) k.memory_limit = (size_t)v;
        }
#elif defined(__APPLE__)
        k.link_handler = false;        // declared by the bundle (Info.plist), not registered at run time
        k.gpu_compute = false;         // OpenGL 4.1: no compute shaders
#elif defined(_WIN32)
        k.screenshots_to_clipboard = true;
#endif
        return k;
    }();
    return c;
}

// an environment variable as UTF-8 (on Windows getenv gives the code page of the system: names with other letters break)
inline std::string Env(const char * name)
{
#if defined(_WIN32)
    std::wstring wname;
    for(const char * p = name; *p; ++p) wname.push_back((wchar_t)(unsigned char)*p);
    const wchar_t * w = _wgetenv(wname.c_str());
    std::string s;
    // UTF-16 to UTF-8
    for(const wchar_t * q = w; q != nullptr && *q; ++q)
    {
        unsigned int c = (unsigned int)*q;
        if(c >= 0xD800 && c <= 0xDBFF && q[1] >= 0xDC00 && q[1] <= 0xDFFF)
        {
            c = 0x10000 + ((c - 0xD800) << 10) + ((unsigned int)q[1] - 0xDC00);
            ++q;
        }
        if(c < 0x80) s.push_back((char)c);
        else if(c < 0x800) { s.push_back((char)(0xC0 | (c >> 6))); s.push_back((char)(0x80 | (c & 0x3F))); }
        else if(c < 0x10000) { s.push_back((char)(0xE0 | (c >> 12))); s.push_back((char)(0x80 | ((c >> 6) & 0x3F))); s.push_back((char)(0x80 | (c & 0x3F))); }
        else { s.push_back((char)(0xF0 | (c >> 18))); s.push_back((char)(0x80 | ((c >> 12) & 0x3F))); s.push_back((char)(0x80 | ((c >> 6) & 0x3F))); s.push_back((char)(0x80 | (c & 0x3F))); }
    }
    return s;
#else
    const char * v = std::getenv(name);
    return v? std::string(v) : std::string();
#endif
}

// a path from UTF-8 text
inline std::filesystem::path Path(const std::string & utf8)
{
#if defined(__cpp_char8_t)
    return std::filesystem::path(std::u8string(utf8.begin(), utf8.end()));
#else
    return std::filesystem::u8path(utf8);
#endif
}

// a path as UTF-8 text
inline std::string Utf8(const std::filesystem::path & p)
{
#if defined(__cpp_char8_t)
    std::u8string u = p.u8string();
    return std::string(u.begin(), u.end());
#else
    return p.u8string();
#endif
}

// the home folder of the user (USERPROFILE on Windows, HOME elsewhere; the browser: /home/web_user); "." when unknown
inline std::filesystem::path HomeDir()
{
    std::string h = Env("USERPROFILE");
    if(h.empty()) h = Env("HOME");
#if defined(__EMSCRIPTEN__)
    if(h.empty()) h = "/home/web_user";
#endif
    return Path(h.empty()? std::string(".") : h);
}

namespace detail
{
inline std::filesystem::path Made(const std::filesystem::path & p, bool create)
{
    if(create)
    {
        std::error_code ec;
        std::filesystem::create_directories(p, ec);
    }
    return p;
}
} // namespace detail

// <home>/FastHazard: the cache of tiles, the secrets of the last resort, the trusted scripts, the runs
inline std::filesystem::path FastHazardDir(bool create = true)
{
    return detail::Made(HomeDir() / "FastHazard", create);
}

// <home>/.fasthazard: the history of simulations
inline std::filesystem::path DotDir(bool create = true)
{
    return detail::Made(HomeDir() / ".fasthazard", create);
}

// the settings of the user: %APPDATA%/FastHazard on Windows, ~/.fasthazard elsewhere (portfolios, models); without
// either the temporary folder
inline std::filesystem::path SettingsDir(bool create = true)
{
    std::error_code ec;
#if defined(_WIN32)
    std::string a = Env("APPDATA");
    std::filesystem::path p = !a.empty()? Path(a) / "FastHazard" : std::filesystem::temp_directory_path(ec) / "FastHazard";
#else
    std::string h = Env("HOME");
    std::filesystem::path p = !h.empty()? Path(h) / ".fasthazard" : std::filesystem::temp_directory_path(ec) / "fasthazard";
#endif
    return detail::Made(p, create);
}

// a time as the fields of the calendar, in the time zone of the computer
inline std::tm LocalTime(std::time_t t)
{
    std::tm r{};
#if defined(_WIN32)
    localtime_s(&r, &t);
#else
    localtime_r(&t, &r);
#endif
    return r;
}

// a time as the fields of the calendar, in UTC
inline std::tm UtcTime(std::time_t t)
{
    std::tm r{};
#if defined(_WIN32)
    gmtime_s(&r, &t);
#else
    gmtime_r(&t, &r);
#endif
    return r;
}

// a path as a key to compare paths: lower case on Windows, where C:\Data and c:\data are the same folder
inline std::string PathKey(std::string p)
{
#if defined(_WIN32)
    std::transform(p.begin(), p.end(), p.begin(), [](unsigned char c){ return (char)std::tolower(c); });
#endif
    return p;
}

constexpr const char * ExeSuffix()
{
#if defined(_WIN32)
    return ".exe";
#else
    return "";
#endif
}

// fopen of a UTF-8 path (on Windows the wide version: names with any letters)
inline std::FILE * OpenFile(const std::string & utf8, const char * mode)
{
#if defined(_WIN32)
    std::wstring wmode;
    for(const char * m = mode; *m; ++m) wmode.push_back((wchar_t)*m);
    return _wfopen(Path(utf8).wstring().c_str(), wmode.c_str());
#else
    return std::fopen(utf8.c_str(), mode);
#endif
}

} // namespace fhplatform

#endif // FHPLATFORM_H
