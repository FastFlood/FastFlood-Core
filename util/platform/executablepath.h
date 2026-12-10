#ifndef EXECUTABLEPATH_H
#define EXECUTABLEPATH_H
#include <iostream>
#include <string>

#if defined(_WIN32)
    #include <windows.h>
    #include <libloaderapi.h>
#elif defined(__APPLE__)
    #include <mach-o/dyld.h>
#elif defined(__linux__)
    #include <unistd.h>
#elif defined(__EMSCRIPTEN__)
    #include <emscripten.h>
#endif

#include <cstdlib>
#include <string>

inline std::string GetHomeDirectory() {
#ifdef _WIN32
    // Try the USERPROFILE environment variable first.
    if (const char* homeDir = std::getenv("USERPROFILE")) {
        return std::string(homeDir);
    }
    // Fallback: combine HOMEDRIVE and HOMEPATH if available.
    const char* drive = std::getenv("HOMEDRIVE");
    const char* path  = std::getenv("HOMEPATH");
    if (drive && path) {
        return std::string(drive) + std::string(path);
    }
    return ""; // Unable to determine home directory.
#else
    // For Unix-like systems (macOS, Linux, etc.)
    if (const char* homeDir = std::getenv("HOME")) {
        return std::string(homeDir);
    }
#ifdef __EMSCRIPTEN__
    // Emscripten may not have the HOME environment variable set.
    // Provide a reasonable default for the simulated filesystem.
    return std::string("/home/web_user");
#else
    return ""; // Unable to determine home directory.
#endif
#endif
}


// the full path of the program itself (UTF-8); empty where there is none (the browser)
inline std::string getExecutablePath() {
#if defined(_WIN32)
    static wchar_t wpath[32768];
    DWORD wn = GetModuleFileNameW(nullptr, wpath, 32768);
    if (wn > 0 && wn < 32768) {
        int n = WideCharToMultiByte(CP_UTF8, 0, wpath, (int)wn, nullptr, 0, nullptr, nullptr);
        std::string fullPath((size_t)n, '\0');
        WideCharToMultiByte(CP_UTF8, 0, wpath, (int)wn, fullPath.data(), n, nullptr, nullptr);
        return fullPath;
    }
#elif defined(__APPLE__)
    char path[4096] = {0};
    uint32_t size = sizeof(path);
    if (_NSGetExecutablePath(path, &size) == 0) {
        return std::string(path);
    }
#elif defined(__linux__)
    char path[4096] = {0};
    ssize_t len = readlink("/proc/self/exe", path, sizeof(path) - 1);
    if (len > 0) {
        return std::string(path, (size_t)len);
    }
#endif
    return "";
}

inline std::string getExecutableDirectory() {
    char path[1024] = {0};

#if defined(_WIN32)
    //(UTF-8, so folders with names in any language work; long paths)
    static wchar_t wpath[32768];
    DWORD wn = GetModuleFileNameW(nullptr, wpath, 32768);
    if (wn > 0 && wn < 32768) {
        int n = WideCharToMultiByte(CP_UTF8, 0, wpath, (int)wn, nullptr, 0, nullptr, nullptr);
        std::string fullPath((size_t)n, '\0');
        WideCharToMultiByte(CP_UTF8, 0, wpath, (int)wn, fullPath.data(), n, nullptr, nullptr);
        size_t pos = fullPath.find_last_of("\\/");
        return (pos == std::string::npos) ? fullPath : fullPath.substr(0, pos);
    }
#elif defined(__APPLE__)
    uint32_t size = sizeof(path);
    if (_NSGetExecutablePath(path, &size) == 0) {
        std::string fullPath(path);
        size_t pos = fullPath.find_last_of("/");
        return (pos == std::string::npos) ? fullPath : fullPath.substr(0, pos);
    }
#elif defined(__linux__)
    ssize_t len = readlink("/proc/self/exe", path, sizeof(path) - 1);
    if (len != -1) {
        path[len] = '\0';
        std::string fullPath(path);
        size_t pos = fullPath.find_last_of("/");
        return (pos == std::string::npos) ? fullPath : fullPath.substr(0, pos);
    }
#elif defined(__EMSCRIPTEN__)
    return ".";  // WebAssembly runs in a virtual filesystem; no real executable path exists.
#endif

    return "";
}
#endif
