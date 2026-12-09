#ifndef APP_H
#define APP_H

#include "../common/defines.h"

#if FF_HAS_VISUAL


#include <memory>
#include <thread>

#include <chrono>
#include <thread>
#include <iostream>
#include <mutex>
#include "../visualization/graphicsmanager.h"
#include "../visualization/windowmanager.h"
#include "../visualization/graphicsresourcemanager.h"
#include "../scripting/scriptmanager.h"
#include "nanogui/nanogui.h"
#include "threading/eventdispatcher.h"


class FFApp : public EventDispatcher,public Object
{
private:

    std::mutex m_FFVGLMutex;
    std::mutex m_FFVQuitMutex;
    bool m_FFVQuitSignal = false;
    bool m_FFVQuitDoneSignal = false;
    std::shared_ptr<GraphicsManager> m_Graphics;
    std::thread m_GraphicsThread;
    std::shared_ptr<GraphicsResourceManager> m_GraphicsResourceManager;
    Ref<FFUIWindow> m_FFWindow;

    bool m_Initialized = false;
    bool m_Running = false;

public:

    inline bool IsInitialized(){ return m_Initialized;}
    FFApp();
    ~FFApp();
    // the program: the frames on a thread of their own, the input on the calling thread (AwaitUserQuit). In the
    // browser the frames are callbacks of the browser instead (MainLoop returns at once, the page keeps running)
    virtual int MainLoop();
    bool AwaitUserQuit();
    // one frame: the interface drawn, the events and the resources of the graphics processed (with the context of the
    // window current); false when the window is closing
    bool Frame();

    inline Ref<EventDispatcher> GetEventDispatcher()
    {
        return Ref<EventDispatcher>(dynamic_cast<EventDispatcher*>(this));
    }
    inline Ref<FFUIWindow> GetPrimaryUIWindow()
    {
        return m_FFWindow;
    }
};




inline Ref<FFApp> g_App;

inline Ref<FFApp> GetApp()
{
    return g_App;
}

#endif //FF_HAS_VISUAL
#endif //APP_H
