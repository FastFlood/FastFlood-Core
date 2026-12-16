// the native handle of the window (glfwGetWin32Window): GLFW declares it only when this is defined before its native
// header is first included, which other headers do (graphicsmanager.h), so it comes first here, and this file is
// built without the precompiled header (visualization/CMakeLists.txt)
#if defined(_WIN32) && !defined(GLFW_EXPOSE_NATIVE_WIN32)
    #ifndef NOMINMAX
        #define NOMINMAX
    #endif
    #define GLFW_EXPOSE_NATIVE_WIN32
#endif
// The window asks for attention when a run ends while FastHazard is not in front (fhdesktopui.cpp). GLFW 3.2 has no
// call for it: the taskbar button flashes until the window is in front (Windows), the Dock icon bounces once (macOS),
// the X11 window is marked urgent (Linux). In a file of its own: the headers of X11 define names such as None.

#include "../../common/defines.h"

#if FF_HAS_VISUAL

#if defined(_WIN32)
    #ifndef NOMINMAX
        #define NOMINMAX
    #endif
    #include <windows.h>
    #include <GLFW/glfw3.h>
    #include <GLFW/glfw3native.h>
#elif defined(__APPLE__)
    #include <GLFW/glfw3.h>
    #include <objc/objc.h>
    #include <objc/runtime.h>
    #include <objc/message.h>
#elif !defined(__EMSCRIPTEN__)
    #include <GLFW/glfw3.h>
    #define GLFW_EXPOSE_NATIVE_X11
    #include <GLFW/glfw3native.h>
    #include <X11/Xutil.h>
#else
    #include <GLFW/glfw3.h>
#endif

// whether the window is the one in front. Asked from the interface thread: on Windows GLFW compares with the active
//window of the calling thread, which is never this one (the window belongs to the main thread), so it asks the system
bool FHWindowInFront(GLFWwindow * win)
{
    if(win == nullptr) return false;
#if defined(_WIN32)
    return GetForegroundWindow() == glfwGetWin32Window(win);
#else
    return glfwGetWindowAttrib(win,GLFW_FOCUSED) != 0;
#endif
}

void FHRequestWindowAttention(GLFWwindow * win)
{
    if(win == nullptr) return;
#if defined(_WIN32)
    FLASHWINFO fi = {};
    fi.cbSize = sizeof(fi);
    fi.hwnd = glfwGetWin32Window(win);
    fi.dwFlags = FLASHW_TRAY | FLASHW_TIMERNOFG;
    fi.uCount = 3;
    FlashWindowEx(&fi);
#elif defined(__APPLE__)
    id app = ((id (*)(id,SEL))objc_msgSend)((id)(objc_getClass("NSApplication")),sel_registerName("sharedApplication"));
    if(app != nullptr) ((long (*)(id,SEL,unsigned long))objc_msgSend)(app,sel_registerName("requestUserAttention:"),10UL);  // NSInformationalRequest
#elif !defined(__EMSCRIPTEN__)
    Display * dpy = glfwGetX11Display();
    Window w = glfwGetX11Window(win);
    if(dpy == nullptr || w == 0) return;
    XWMHints * h = XGetWMHints(dpy,w);
    if(h == nullptr) h = XAllocWMHints();
    if(h == nullptr) return;
    h->flags |= XUrgencyHint;
    XSetWMHints(dpy,w,h);
    XFree(h);
    XFlush(dpy);
#endif
}

#endif
