// Fingers on the touch screen of a desktop (FHInstallTouchGestures, called once for the main window):
//  - one finger is the mouse already (the system makes the presses and drags of a mouse, holding is the right button);
//    lists and panels then scroll by a swipe (FHShell::TouchScroll: Dear ImGui sees that the mouse is a finger)
//  - two fingers pinch to zoom the map: on Windows the system says so with WM_GESTURE (GID_ZOOM), which GLFW 3.2 does
//    not pass on, so the window procedure is extended here: every 1.25 times that the fingers move apart or together is a
//    step of the wheel at the point between them, the step the map zooms for a wheel
// Elsewhere nothing is needed or possible here (macOS turns a pinch of the trackpad into scrolling, X11 has no gestures).
// The window procedure runs on the thread of the window, as the callbacks of GLFW, so the steps go the same way they do.
// In a file of its own: the native handle needs GLFW_EXPOSE_NATIVE_WIN32 before the first include of GLFW (see
// fhdesktopattention.cpp), and the file is built without the precompiled header (visualization/CMakeLists.txt).
#if defined(_WIN32) && !defined(GLFW_EXPOSE_NATIVE_WIN32)
    #ifndef NOMINMAX
        #define NOMINMAX
    #endif
    #define GLFW_EXPOSE_NATIVE_WIN32
#endif

#include "../../common/defines.h"

#if FF_HAS_VISUAL

#if defined(_WIN32)
    // (the gestures of Windows 7 and later)
    #if !defined(_WIN32_WINNT) || _WIN32_WINNT < 0x0601
        #undef _WIN32_WINNT
        #define _WIN32_WINNT 0x0601
    #endif
    #include <windows.h>
    #include <GLFW/glfw3.h>
    #include <GLFW/glfw3native.h>
    #include <cmath>

namespace
{
GLFWwindow * g_Window = nullptr;
WNDPROC g_Previous = nullptr;
double g_Distance0 = 0.0;   // between the fingers when the pinch began
int g_Steps = 0;            // steps of the wheel given for this pinch

LRESULT CALLBACK TouchWindowProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam)
{
    if(msg == WM_GESTURE && g_Window != nullptr)
    {
        GESTUREINFO gi = {};
        gi.cbSize = sizeof(gi);
        if(GetGestureInfo((HGESTUREINFO)(lparam),&gi) && gi.dwID == GID_ZOOM)
        {
            double d = (double)(gi.ullArguments & 0xFFFFFFFFull);
            if((gi.dwFlags & GF_BEGIN) || g_Distance0 <= 0.0)
            {
                g_Distance0 = d;
                g_Steps = 0;
            }else if(d > 0.0)
            {
                POINT p = {gi.ptsLocation.x,gi.ptsLocation.y};
                ScreenToClient(hwnd,&p);
                // (the callbacks the program gave GLFW: asked and given back, so they stay as they are)
                GLFWcursorposfun pos = glfwSetCursorPosCallback(g_Window,nullptr);
                glfwSetCursorPosCallback(g_Window,pos);
                GLFWscrollfun wheel = glfwSetScrollCallback(g_Window,nullptr);
                glfwSetScrollCallback(g_Window,wheel);
                int target = (int)(std::lround(std::log(d / g_Distance0) / std::log(1.25)));
                if(target != g_Steps && pos != nullptr) pos(g_Window,(double)(p.x),(double)(p.y));
                while(target != g_Steps)
                {
                    int dir = target > g_Steps? 1 : -1;
                    if(wheel != nullptr) wheel(g_Window,0.0,(double)(dir));
                    g_Steps += dir;
                }
            }
            if(gi.dwFlags & GF_END) g_Distance0 = 0.0;
            CloseGestureInfoHandle((HGESTUREINFO)(lparam));
            return 0;
        }
    }
    return CallWindowProcW(g_Previous,hwnd,msg,wparam,lparam);
}
}

void FHInstallTouchGestures(GLFWwindow * win)
{
    if(win == nullptr || g_Window != nullptr) return;
    HWND hwnd = glfwGetWin32Window(win);
    if(hwnd == nullptr) return;
    // only the pinch: a drag of one finger stays the drag of the mouse (no pan gesture, which would scroll instead), and
    //no rotation or two finger taps
    GESTURECONFIG gc[] = {
        {GID_ZOOM,GC_ZOOM,0},
        {GID_PAN,0,GC_PAN},
        {GID_ROTATE,0,GC_ROTATE},
        {GID_TWOFINGERTAP,0,GC_TWOFINGERTAP},
        {GID_PRESSANDTAP,0,GC_PRESSANDTAP},
    };
    SetGestureConfig(hwnd,0,(UINT)(sizeof(gc) / sizeof(gc[0])),gc,sizeof(GESTURECONFIG));
    g_Window = win;
    g_Previous = (WNDPROC)(SetWindowLongPtrW(hwnd,GWLP_WNDPROC,(LONG_PTR)(TouchWindowProc)));
}

#else

struct GLFWwindow;
void FHInstallTouchGestures(GLFWwindow *)
{
}

#endif

#endif
