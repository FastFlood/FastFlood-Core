#ifndef FHCONSOLE_H
#define FHCONSOLE_H

/*
 * The console of the visual application.
 * On Windows the visual application is a window program (no console window opens with it). When it is started from a
 * console (cmd, PowerShell, a script), FHAttachParentConsole connects the output of the program to that console again,
 * so that the messages, -help and the output of -run scripts are still seen there. On other systems nothing changes.
 */

#include <cstdio>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

// connects stdout, stderr and stdin to the console of the parent process (Windows); true when a console is connected
inline bool FHAttachParentConsole()
{
#ifdef _WIN32
    // (text in any language: the console reads and writes UTF-8, as the program does)
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
    // a program built as a console program already has its console
    if(GetConsoleWindow() != nullptr)
    {
        return true;
    }
    // output sent to a file or a pipe (a test runner, "fh -run x.as > log.txt") stays there
    auto redirected = [](DWORD which)
    {
        HANDLE h = GetStdHandle(which);
        return h != nullptr && h != INVALID_HANDLE_VALUE && GetFileType(h) != FILE_TYPE_UNKNOWN;
    };
    bool out_redirected = redirected(STD_OUTPUT_HANDLE);
    bool err_redirected = redirected(STD_ERROR_HANDLE);
    if(!AttachConsole(ATTACH_PARENT_PROCESS))
    {
        return out_redirected;
    }
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
    // (the streams of a window program point nowhere: reopen them on the console)
    FILE * f = nullptr;
    if(!out_redirected)
    {
        freopen_s(&f,"CONOUT$","w",stdout);
        std::setvbuf(stdout,nullptr,_IONBF,0);
    }
    if(!err_redirected)
    {
        freopen_s(&f,"CONOUT$","w",stderr);
    }
    freopen_s(&f,"CONIN$","r",stdin);
    // (the prompt of the console was already written: start the output on a new line)
    if(!out_redirected)
    {
        std::fputs("\n",stdout);
    }
    return true;
#else
    return true;
#endif
}

#endif // FHCONSOLE_H
