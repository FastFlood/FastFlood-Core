#ifndef FHLINKHANDLER_H
#define FHLINKHANDLER_H

/*
 * The links fasthazard://open?modelid=... (the website's "Open in FastHazard", see common/registry/scenariolink.h)
 * opened by this program: registered for the user who asks (no administrator rights), pointing at this program, which
 * gets the link as its argument (app/fh/main.cpp) and shows the scenario before anything runs.
 *  - Windows: HKEY_CURRENT_USER\Software\Classes\fasthazard (shell\open\command: "fh.exe" "%1")
 *  - Linux: ~/.local/share/applications/fasthazard-links.desktop with x-scheme-handler/fasthazard, made the default
 *    with xdg-mime
 *  - macOS: the links of an application are declared in its bundle (Info.plist, CFBundleURLTypes) and arrive as an
 *    event, not as an argument: not yet, FHLinkHandlerSupported is false there
 *  - the browser (WebAssembly): the page opens ?modelid=... itself (wasm/app/index.html)
 * fh -registerlinks does it from the command line, the settings of the program from the interface.
 */

#include <string>
#include <fstream>
#include <filesystem>
#include <cstdlib>
#include "executablepath.h"

#if defined(_WIN32)
#include <windows.h>
#endif

inline bool FHLinkHandlerSupported()
{
#if defined(_WIN32) || (defined(__linux__) && !defined(__EMSCRIPTEN__))
    return true;
#else
    return false;
#endif
}

#if defined(_WIN32)
namespace fhlinkhandler_detail
{
inline std::wstring Wide(const std::string & s)
{
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    std::wstring w((size_t)n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), w.data(), n);
    return w;
}
// (the value as a pointer and a length: no std::wstring is made from a literal, which GCC 12-14 warns about with
// -Wstringop-overread, a false positive)
inline bool SetValue(const std::wstring & key, const wchar_t * name, const wchar_t * value, size_t length)
{
    HKEY h = nullptr;
    if(RegCreateKeyExW(HKEY_CURRENT_USER, key.c_str(), 0, nullptr, 0, KEY_SET_VALUE, nullptr, &h, nullptr) != ERROR_SUCCESS)
    {
        return false;
    }
    LONG r = RegSetValueExW(h, name, 0, REG_SZ, reinterpret_cast<const BYTE *>(value), (DWORD)((length + 1) * sizeof(wchar_t)));
    RegCloseKey(h);
    return r == ERROR_SUCCESS;
}
inline bool SetValue(const std::wstring & key, const wchar_t * name, const std::wstring & value)
{
    return SetValue(key, name, value.c_str(), value.size());
}
template<size_t N> inline bool SetValue(const std::wstring & key, const wchar_t * name, const wchar_t (&value)[N])
{
    return SetValue(key, name, value, N - 1);
}
inline std::wstring GetValue(const std::wstring & key)
{
    wchar_t buf[2048];
    DWORD size = sizeof(buf);
    if(RegGetValueW(HKEY_CURRENT_USER, key.c_str(), nullptr, RRF_RT_REG_SZ, nullptr, buf, &size) != ERROR_SUCCESS)
    {
        return std::wstring();      // (not L"": GCC 12-14 warns about copying it, -Wstringop-overread, a false positive)
    }
    return std::wstring(buf);
}
} // namespace fhlinkhandler_detail
#endif

// the command the links start (this program, with the link as its argument)
inline std::string FHLinkHandlerCommand()
{
    std::string exe = getExecutablePath();
    if(exe.empty())
    {
        return "";
    }
#if defined(_WIN32)
    return "\"" + exe + "\" -nosplash \"%1\"";
#else
    return "\"" + exe + "\" -nosplash %u";
#endif
}

// do the links open this program (this one: not another copy or version)
inline bool FHLinkHandlerRegistered()
{
#if defined(_WIN32)
    using namespace fhlinkhandler_detail;
    return !FHLinkHandlerCommand().empty() && GetValue(L"Software\\Classes\\fasthazard\\shell\\open\\command") == Wide(FHLinkHandlerCommand());
#elif defined(__linux__) && !defined(__EMSCRIPTEN__)
    const char * home = std::getenv("HOME");
    if(home == nullptr)
    {
        return false;
    }
    std::ifstream f(std::filesystem::path(home) / ".local/share/applications/fasthazard-links.desktop");
    std::string line;
    while(std::getline(f, line))
    {
        if(line == "Exec=" + FHLinkHandlerCommand()) return true;
    }
    return false;
#else
    return false;
#endif
}

inline bool FHRegisterLinkHandler(std::string & err)
{
    std::string cmd = FHLinkHandlerCommand();
    if(!FHLinkHandlerSupported() || cmd.empty())
    {
        err = "Not on this system: on macOS the program opens the links when its bundle declares them";
        return false;
    }
#if defined(_WIN32)
    using namespace fhlinkhandler_detail;
    std::wstring base = L"Software\\Classes\\fasthazard";
    bool ok = SetValue(base, nullptr, L"URL:FastHazard scenario")
           && SetValue(base, L"URL Protocol", L"")
           && SetValue(base + L"\\DefaultIcon", nullptr, Wide("\"" + getExecutablePath() + "\",0"))
           && SetValue(base + L"\\shell\\open\\command", nullptr, Wide(cmd));
    if(!ok)
    {
        err = "Could not write the registry (HKEY_CURRENT_USER\\Software\\Classes\\fasthazard)";
    }
    return ok;
#else
    const char * home = std::getenv("HOME");
    if(home == nullptr)
    {
        err = "No home folder";
        return false;
    }
    std::error_code ec;
    std::filesystem::path dir = std::filesystem::path(home) / ".local/share/applications";
    std::filesystem::create_directories(dir, ec);
    std::ofstream f(dir / "fasthazard-links.desktop");
    f << "[Desktop Entry]\nType=Application\nName=FastHazard\nComment=Opens scenarios of fastflood.org\n"
      << "Exec=" << cmd << "\nTerminal=false\nNoDisplay=true\nMimeType=x-scheme-handler/fasthazard;\n";
    f.close();
    if(!f)
    {
        err = "Could not write " + (dir / "fasthazard-links.desktop").string();
        return false;
    }
    // the default for the scheme; without xdg-mime the desktop may still pick it up from the file
    int r = std::system("xdg-mime default fasthazard-links.desktop x-scheme-handler/fasthazard >/dev/null 2>&1");
    (void)r;
    return true;
#endif
}

// the program the links of this user open now (the registration of this or another copy), empty when none
inline std::string FHLinkHandlerProgram()
{
    std::string cmd;
#if defined(_WIN32)
    using namespace fhlinkhandler_detail;
    std::wstring w = GetValue(L"Software\\Classes\\fasthazard\\shell\\open\\command");
    if(!w.empty())
    {
        int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
        cmd.assign((size_t)n, '\0');
        WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), cmd.data(), n, nullptr, nullptr);
    }
#elif defined(__linux__) && !defined(__EMSCRIPTEN__)
    const char * home = std::getenv("HOME");
    if(home == nullptr)
    {
        return "";
    }
    std::ifstream f(std::filesystem::path(home) / ".local/share/applications/fasthazard-links.desktop");
    std::string line;
    while(std::getline(f, line))
    {
        if(line.rfind("Exec=", 0) == 0) { cmd = line.substr(5); break; }
    }
#endif
    // the command starts with the program, in quotes ("C:\...\fh.exe" -nosplash "%1")
    if(cmd.size() > 2 && cmd[0] == '"')
    {
        size_t e = cmd.find('"', 1);
        if(e != std::string::npos) return cmd.substr(1, e - 1);
    }
    return "";
}

// at the start: links registered for a copy of the program that is no longer there (its folder moved or removed, a
// new version unpacked elsewhere) are registered for this one. Links of another copy that is there are left to it,
// and nothing is registered when the user never asked for it (the settings, or fh -registerlinks)
inline void FHLinkHandlerRepair()
{
    if(!FHLinkHandlerSupported() || FHLinkHandlerRegistered())
    {
        return;
    }
    std::string other = FHLinkHandlerProgram();
    std::error_code ec;
#if defined(__cpp_char8_t)
    const std::filesystem::path there(std::u8string(other.begin(), other.end()));
#else
    const std::filesystem::path there = std::filesystem::u8path(other);
#endif
    if(other.empty() || std::filesystem::exists(there, ec))
    {
        return;
    }
    std::string err;
    FHRegisterLinkHandler(err);
}

#endif // FHLINKHANDLER_H
