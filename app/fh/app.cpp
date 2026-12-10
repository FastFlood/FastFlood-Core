#include "../common/defines.h"

#if FF_HAS_VISUAL


#include "app.h"
#include "../../visualization/fhframepacing.h"


//#include "glbuiscript.h"


FFApp::FFApp()
{


    //opengl and windows glfw stuff
    m_Graphics = std::shared_ptr<GraphicsManager>(new GraphicsManager());
    if(m_Graphics->CreateWindowAndContext() < 0)
    {
        m_Initialized =false;
    }else
    {
        m_GraphicsResourceManager = m_Graphics->GetResourceManager();
        m_FFWindow = new FFUIWindow(m_Graphics->GetMainWindow(),m_Graphics);
        //opencl

        m_Graphics->AddListener(m_FFWindow);
    }

    m_Initialized = true;

}
FFApp::~FFApp()
{
    m_FFVGLMutex.lock();
    glfwPollEvents();
    m_FFVGLMutex.unlock();

    m_FFVQuitMutex.lock();
    m_FFVQuitSignal = true;
    m_FFVQuitMutex.unlock();
    if(m_GraphicsThread.joinable())
    {
        m_GraphicsThread.join();
    }

    m_FFVGLMutex.lock();
    m_GraphicsResourceManager->Clear();
    m_Graphics->DestroyWindowAndContext();
    m_FFWindow = nullptr;
    m_FFVGLMutex.unlock();



}
bool FFApp::Frame()
{
    if(glfwWindowShouldClose(m_Graphics->GetMainWindow()))
    {
        return false;
    }
    std::lock_guard<std::mutex> lock(m_FFVGLMutex);
    glfwMakeContextCurrent(m_Graphics->GetMainWindow());
    m_Graphics->PrepareAndUpdate();
    m_FFWindow->drawAll();
    UpdateEvents();
    m_GraphicsResourceManager->Process();
#if !defined(__EMSCRIPTEN__)
    //(the context is released: the thread of the input takes it between two frames)
    glfwMakeContextCurrent(nullptr);
#endif
    return true;
}

#if defined(__EMSCRIPTEN__)
#include <emscripten/emscripten.h>
#include "imgui.h"

int FFApp::MainLoop()
{
    if(!m_Initialized)
    {
        return -1;
    }
    //the browser calls a frame for every frame of the display, and gives the input to GLFW in between: nothing waits
    //on the thread of the page (the threads of tools and scripts are given back to the pool there)
    emscripten_set_main_loop_arg([](void * app)
    {
        static_cast<FFApp *>(app)->Frame();
        //(a text field of the interface wants the keyboard: on a phone the page shows its keyboard, wasm/app/touch.js)
        static int last = -1;
        int want = ImGui::GetCurrentContext() != nullptr && ImGui::GetIO().WantTextInput? 1 : 0;
        if(want != last)
        {
            last = want;
            EM_ASM({ if(typeof fhTextInput === 'function') fhTextInput($0); },want);
        }
    },this,0,false);
    return 0;
}
#else
int FFApp::MainLoop()
{
    if(!m_Initialized)
    {
        return -1;
    }
    glfwMakeContextCurrent(nullptr);

    m_GraphicsThread = std::thread([this](){

        while(true)
        {
            auto ts = std::chrono::system_clock::now();
            if(!Frame())
            {
                break;
            }

            //the pace of the frames (fhframepacing.h): while the user works or something moves, every frame of the
            //display (vsync paces it; at most 240 a second); else 30 a second
            //(at least a moment without the lock, so the thread of the input gets it between two frames)
            ts += std::chrono::microseconds((long long)((FHFrameActive()? fhpace::MIN_FRAME : fhpace::IDLE_FRAME) * 1e6));
            std::this_thread::sleep_until(std::max(ts,std::chrono::system_clock::now() + std::chrono::microseconds(500)));

            m_FFVQuitMutex.lock();
            if(m_FFVQuitSignal)
            {
                m_FFWindow = nullptr;
                FF_DEBUG("quit gl loop");
                m_FFVQuitSignal = false;
                m_FFVQuitDoneSignal = true;
                m_FFVQuitMutex.unlock();
                return;
            }
            m_FFVQuitMutex.unlock();
        }

        //the window is closing: what it keeps for the next start (the files on the map)
        if(m_FFWindow)
        {
            m_FFVGLMutex.lock();
            glfwMakeContextCurrent(m_Graphics->GetMainWindow());
            m_FFWindow->OnClose();
            glfwMakeContextCurrent(nullptr);
            m_FFVGLMutex.unlock();
        }

        m_FFVQuitMutex.lock();
        FF_DEBUG("quit gl loop");
        m_FFVQuitSignal = false;
        m_FFVQuitDoneSignal = true;
        m_FFVQuitMutex.unlock();
    });
    return 0;
}
#endif
bool FFApp::AwaitUserQuit()
{
    auto start_time = std::chrono::high_resolution_clock::now();
    while(true)
    {
        m_FFVGLMutex.lock();

        glfwMakeContextCurrent(m_Graphics->GetMainWindow());
        glfwPollEvents();

        glfwMakeContextCurrent(nullptr);
        m_FFVGLMutex.unlock();

        auto ts = std::chrono::system_clock::now();
        auto current_time = std::chrono::high_resolution_clock::now();
        float t_sec = std::chrono::duration_cast<std::chrono::seconds>(current_time - start_time).count();
        //FF_DEBUG("main loop iter");
        m_FFVQuitMutex.lock();
        if(m_FFVQuitDoneSignal)
        {
            FF_DEBUG("quit main loop");
            m_FFVQuitDoneSignal = false;
            //(the lock is given back before leaving the loop: the destructor takes it again)
            m_FFVQuitMutex.unlock();
            break;
        }
        m_FFVQuitMutex.unlock();
        //the input is read every few milliseconds while the user works, else 60 times a second (fhframepacing.h)
        ts += std::chrono::microseconds((long long)((FHFrameActive()? fhpace::INPUT_ACTIVE : fhpace::INPUT_IDLE) * 1e6));
        std::this_thread::sleep_until(ts);
    }

    if(m_GraphicsThread.joinable())
    {
        m_GraphicsThread.join();
    }

    m_FFVGLMutex.lock();
    m_Graphics->DestroyWindowAndContext();
    m_FFWindow = nullptr;
    m_FFVGLMutex.unlock();

    return true;



}








#endif
