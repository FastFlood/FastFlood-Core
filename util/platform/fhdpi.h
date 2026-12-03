#ifndef FHDPI_H
#define FHDPI_H

/*
 * DPI awareness of the program on Windows: Per-Monitor v2, set at the very start (before GLFW, which would declare the
 * older per-monitor v1). With v1 Windows does not scale the frame of the window (title bar, borders) to the DPI of the
 * screen it is on: a maximized window on a screen with another scale than the main one got the frame metrics of the
 * main screen, and its client area was off by the difference (a strip of ~20 px at the bottom that flickered black).
 * With v2 Windows scales the frame per screen. Windows 10 1703 and later; older Windows keep what GLFW sets.
 */

#if defined(_WIN32)
#include <windows.h>

inline bool FHSetPerMonitorDpiAwareV2()
{
    typedef BOOL (WINAPI * SetCtxFn)(HANDLE);
    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    if(user32 == nullptr)
    {
        return false;
    }
    SetCtxFn fn = (SetCtxFn)(void *)GetProcAddress(user32,"SetProcessDpiAwarenessContext");
    if(fn == nullptr)
    {
        return false;
    }
    //DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2 is ((DPI_AWARENESS_CONTEXT)-4)
    return fn((HANDLE)(intptr_t)(-4)) != FALSE;
}
#else
inline bool FHSetPerMonitorDpiAwareV2()
{
    return false;
}
#endif

#endif // FHDPI_H
