#ifndef FHWINDOWSTATE_H
#define FHWINDOWSTATE_H

/*
 * The place and size of the main window: at the start as it was when the program closed (when it still fits on the
 * screen it was on), else, and the first time, maximized on the main screen (and 85 % of it, centred, when it is
 * restored); never across two screens. While the
 * program runs the place and size are kept in the settings (WindowX, WindowY, WindowWidth, WindowHeight,
 * WindowMaximized), at most once a second and only when they changed.
 */

#include <algorithm>
#include <chrono>
#include <GLFW/glfw3.h>
#include "../util/platform/generalsettingsmanager.h"

struct FHWindowPlace
{
    int x = 0, y = 0, w = 1280, h = 800;
    bool maximized = true;
};

// the area of a screen (the whole screen: this version of GLFW does not know the task bar)
inline void FHScreenArea(GLFWmonitor * m, int & x, int & y, int & w, int & h)
{
    x = 0; y = 0; w = 0; h = 0;
    if(m == nullptr) return;
    glfwGetMonitorPos(m,&x,&y);
    const GLFWvidmode * mode = glfwGetVideoMode(m);
    if(mode != nullptr) { w = mode->width; h = mode->height; }
}

// the screen with a point (its area), false when the point is on none
inline bool FHScreenAt(int px, int py, int & x, int & y, int & w, int & h)
{
    int n = 0;
    GLFWmonitor ** ms = glfwGetMonitors(&n);
    for(int i = 0; i < n; i++)
    {
        FHScreenArea(ms[i],x,y,w,h);
        if(px >= x && py >= y && px < x + w && py < y + h)
        {
            return true;
        }
    }
    return false;
}
inline bool FHOnAScreen(int px, int py)
{
    int x, y, w, h;
    return FHScreenAt(px,py,x,y,w,h);
}

// where the window opens
inline FHWindowPlace FHWindowStartPlace()
{
    FHWindowPlace p;
    GeneralSettingsManager & s = GeneralSettingsManager::getInstance();
    //the default: 85 % of the main screen, centred, and maximized
    GLFWmonitor * m = glfwGetPrimaryMonitor();
    int ax = 0, ay = 0, aw = 0, ah = 0;
    FHScreenArea(m,ax,ay,aw,ah);
    if(aw <= 0 || ah <= 0)
    {
        aw = 1280;
        ah = 800;
    }
    p.w = std::max(800,(int)(aw * 0.85));
    p.h = std::max(600,(int)(ah * 0.85));
    p.x = ax + (aw - p.w) / 2;
    p.y = ay + (ah - p.h) / 2;
    p.maximized = true;
    //as it was, when it fits on the screen with its middle (never across two screens: then the default)
    int w = s.getSetting<int>("WindowWidth",0), h = s.getSetting<int>("WindowHeight",0);
    if(w >= 400 && h >= 300)
    {
        int x = s.getSetting<int>("WindowX",0), y = s.getSetting<int>("WindowY",0);
        int sx, sy, sw, sh;
        if(FHScreenAt(x + w / 2,y + h / 2,sx,sy,sw,sh) && w <= sw && h <= sh)
        {
            p.w = w; p.h = h;
            p.x = std::clamp(x,sx,sx + sw - w);
            p.y = std::clamp(y,sy,sy + sh - h);
        }
        p.maximized = s.getSetting<int>("WindowMaximized",1) != 0;
    }
    return p;
}

// keeps the place and size of the window (called every frame, does something at most once a second)
inline void FHWindowRemember(GLFWwindow * win)
{
    static std::chrono::steady_clock::time_point last;
    auto now = std::chrono::steady_clock::now();
    if(win == nullptr || now - last < std::chrono::seconds(1))
    {
        return;
    }
    last = now;
    if(glfwGetWindowAttrib(win,GLFW_ICONIFIED))
    {
        return;
    }
    GeneralSettingsManager & s = GeneralSettingsManager::getInstance();
    bool maximized = glfwGetWindowAttrib(win,GLFW_MAXIMIZED) != 0;
    s.setSetting<int>("WindowMaximized",maximized? 1 : 0);
    if(!maximized)
    {
        int x, y, w, h;
        glfwGetWindowPos(win,&x,&y);
        glfwGetWindowSize(win,&w,&h);
        if(w >= 400 && h >= 300)
        {
            s.setSetting<int>("WindowX",x);
            s.setSetting<int>("WindowY",y);
            s.setSetting<int>("WindowWidth",w);
            s.setSetting<int>("WindowHeight",h);
        }
    }
}

#endif
