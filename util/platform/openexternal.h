#ifndef OPENEXTERNAL_H
#define OPENEXTERNAL_H

/*
 * Opens a web page, a file or a folder with the program the system uses for it, and shows a file in the file manager
 *  - Windows: ShellExecute (the browser, Explorer); explorer /select for a file,
 *  - macOS: open, and open -R for a file (Finder),
 *  - Linux and others: xdg-open; a file is shown by opening its folder.
 * Nothing waits for the program that opens.
 *
 * Safety: only web pages (http, https) and e-mail (mailto) are opened as links; other kinds of links (file:, the
 * protocols of programs such as ms-msdt: or search-ms:) are refused, as are files that would run a program when opened
 * (programs, scripts of the system, shortcuts, installers; on Linux and macOS also files that may be executed). A
 * folder is opened, a file is shown in its folder. FHOpenExternalProblem says why a target is refused.
 */

#include <string>
#include <filesystem>
#include <cstdlib>
#include <cctype>
#include <set>
#include <sys/stat.h>
#if defined(_WIN32)
    #ifndef NOMINMAX
        #define NOMINMAX
    #endif
    #include <windows.h>
    #include <shellapi.h>
#else
    #include <unistd.h>
    #include <sys/types.h>
    #include <sys/wait.h>
#endif

#if defined(_WIN32)
inline std::wstring FHWide(const std::string & s)
{
    if(s.empty())
    {
        return std::wstring();
    }
    int n = MultiByteToWideChar(CP_UTF8,0,s.c_str(),(int)(s.size()),nullptr,0);
    std::wstring w((size_t)(n),L'\0');
    MultiByteToWideChar(CP_UTF8,0,s.c_str(),(int)(s.size()),&w[0],n);
    return w;
}
#else
// starts a program without a shell (no quoting problems) and without waiting for it
inline bool FHSpawnDetached(const std::string & program, const std::string & a1, const std::string & a2 = "")
{
    pid_t pid = fork();
    if(pid < 0)
    {
        return false;
    }
    if(pid == 0)
    {
        //a second fork so the program is not a child of this process (no zombie)
        if(fork() == 0)
        {
            if(a2.empty())
            {
                execlp(program.c_str(),program.c_str(),a1.c_str(),(char *)nullptr);
            }else
            {
                execlp(program.c_str(),program.c_str(),a1.c_str(),a2.c_str(),(char *)nullptr);
            }
            _exit(127);
        }
        _exit(0);
    }
    int status = 0;
    waitpid(pid,&status,0);
    return true;
}
#endif

// a path of the file system from UTF-8 text
inline std::filesystem::path FHOpenPath(const std::string & s)
{
#if defined(_WIN32)
    return std::filesystem::path(FHWide(s));
#else
    return std::filesystem::path(s);
#endif
}

// the kinds of files that run a program when they are opened (lower case, with the dot)
inline const std::set<std::string> & FHRunnableExtensions()
{
    static const std::set<std::string> ext = {
        ".exe",".com",".bat",".cmd",".ps1",".psm1",".psd1",".ps1xml",".pif",".scr",".msi",".msp",".mst",".msix",".msixbundle",
        ".appx",".appxbundle",".appinstaller",".application",".appref-ms",".vb",".vbs",".vbe",".js",".jse",".ws",".wsf",".wsc",
        ".wsh",".hta",".cpl",".msc",".jar",".lnk",".url",".scf",".reg",".inf",".chm",".dll",".sys",".gadget",".library-ms",
        ".settingcontent-ms",".search-ms",".searchconnector-ms",".diagcab",".xll",".iqy",".slk",".website",
        ".sh",".bash",".zsh",".csh",".ksh",".command",".tool",".desktop",".app",".run",".bin",".appimage",".deb",".rpm",
        ".pkg",".mpkg",".dmg",".py",".pyw",".pl",".rb",".workflow",".scpt",".applescript",".terminal"};
    return ext;
}

// why a target is not opened (empty: it can be opened)
inline std::string FHOpenExternalProblem(const std::string & target)
{
    if(target.empty())
    {
        return "Nothing to open";
    }
    for(char c : target)
    {
        if((unsigned char)(c) < 32)
        {
            return "The link has control characters in it";
        }
    }
    if(target[0] == '-')
    {
        return "Not a link or a file: " + target;
    }
    //a link: the scheme before the first colon (not a drive letter of Windows, C:\...)
    size_t colon = target.find(':');
    if(colon != std::string::npos && colon > 1)
    {
        bool scheme = std::isalpha((unsigned char)(target[0])) != 0;
        for(size_t i = 1; i < colon && scheme; i++)
        {
            char c = target[i];
            scheme = std::isalnum((unsigned char)(c)) || c == '+' || c == '-' || c == '.';
        }
        if(scheme)
        {
            std::string s = target.substr(0,colon);
            for(char & c : s) c = (char)(std::tolower((unsigned char)(c)));
            if(s == "http" || s == "https" || s == "mailto")
            {
                return "";
            }
            return "Links of the kind " + s + ": are not opened (only web pages and e-mail)";
        }
    }
    //a file or a folder: it must be there; files that run something are not opened
    std::error_code ec;
    std::filesystem::path p = FHOpenPath(target);
    if(!std::filesystem::exists(p,ec))
    {
        return "There is no file or folder " + target;
    }
    std::string ext = p.extension().string();
    for(char & c : ext) c = (char)(std::tolower((unsigned char)(c)));
    //(trailing dots and spaces are dropped by Windows: program.exe. is program.exe)
    while(!ext.empty() && (ext.back() == '.' || ext.back() == ' ')) ext.pop_back();
    if(std::filesystem::is_directory(p,ec))
    {
        //(a folder is opened in the file manager, but bundles of macOS, program.app, are programs)
        if(ext == ".app" || ext == ".workflow" || ext == ".pkg" || ext == ".mpkg" || ext == ".prefpane" || ext == ".saver")
        {
            return "Not opened: " + p.filename().string() + " is a program (show it in its folder instead)";
        }
        return "";
    }
    if(FHRunnableExtensions().count(ext) > 0)
    {
        return "Not opened: " + p.filename().string() + " would run a program (show it in its folder instead)";
    }
#if !defined(_WIN32)
    struct stat st;
    if(::stat(target.c_str(),&st) == 0 && (st.st_mode & (S_IXUSR | S_IXGRP | S_IXOTH)) != 0)
    {
        return "Not opened: " + p.filename().string() + " can be executed (show it in its folder instead)";
    }
#endif
    return "";
}

// opens an url (http, https, mailto) or a file or folder with its program; false when it is refused (see
// FHOpenExternalProblem) or could not be opened
inline bool FHOpenExternal(const std::string & target)
{
    if(!FHOpenExternalProblem(target).empty())
    {
        return false;
    }
#if defined(_WIN32)
    HINSTANCE r = ShellExecuteW(nullptr,L"open",FHWide(target).c_str(),nullptr,nullptr,SW_SHOWNORMAL);
    return (INT_PTR)(r) > 32;
#elif defined(__APPLE__)
    return FHSpawnDetached("open",target);
#else
    return FHSpawnDetached("xdg-open",target);
#endif
}

// shows a file (selected) or a folder in the file manager of the system
inline bool FHRevealFile(const std::string & path)
{
    std::error_code ec;
    std::filesystem::path p = std::filesystem::absolute(FHOpenPath(path),ec);
    if(ec || !std::filesystem::exists(p,ec))
    {
        return false;
    }
    bool dir = std::filesystem::is_directory(p,ec);
#if defined(_WIN32)
    if(dir)
    {
        HINSTANCE r = ShellExecuteW(nullptr,L"open",p.wstring().c_str(),nullptr,nullptr,SW_SHOWNORMAL);
        return (INT_PTR)(r) > 32;
    }
    std::wstring args = L"/select,\"" + p.wstring() + L"\"";
    HINSTANCE r = ShellExecuteW(nullptr,L"open",L"explorer.exe",args.c_str(),nullptr,SW_SHOWNORMAL);
    return (INT_PTR)(r) > 32;
#elif defined(__APPLE__)
    //(a bundle, program.app, is shown in Finder, not started)
    return (dir && FHOpenExternalProblem(p.string()).empty())? FHSpawnDetached("open",p.string()) : FHSpawnDetached("open","-R",p.string());
#else
    return FHSpawnDetached("xdg-open",dir? p.string() : p.parent_path().string());
#endif
}

#endif // OPENEXTERNAL_H
