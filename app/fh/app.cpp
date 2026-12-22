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
#if defined(__EMSCRIPTEN__)
    // the steps of the first frame in a page, for the start log of the Android app (where it stops, if it does)
    static bool first = true;
    auto step = [](const char * what) { if(first) FF::coutI << "Frame 1: " << what << std::endl; };
#else
    auto step = [](const char *) {};
#endif
    step("the lock of the graphics");
    std::lock_guard<std::mutex> lock(m_FFVGLMutex);
    glfwMakeContextCurrent(m_Graphics->GetMainWindow());
    step("prepare");
    m_Graphics->PrepareAndUpdate();
    step("draw the windows");
    m_FFWindow->drawAll();
    step("events");
    UpdateEvents();
    step("graphics resources");
    m_GraphicsResourceManager->Process();
#if defined(__EMSCRIPTEN__)
    first = false;
#endif
#if !defined(__EMSCRIPTEN__)
    // the context is released: the thread of the input takes it between two frames
    glfwMakeContextCurrent(nullptr);
#endif
    return true;
}

#if defined(__EMSCRIPTEN__)
#include <emscripten/emscripten.h>
#include "imgui.h"
#include "imgui_internal.h"
#include "../../visualization/uicommands.h"
#include <utility>

// whether the pointer was on a text field in the last frame (for the keyboard of a phone, see FHPageFrame)
static int g_FHTextUnderPointer = 0;
static FFApp * g_FHPageApp = nullptr;

// a frame in the page: the browser calls it for every frame of the display, and gives the input to GLFW in between
static void FHPageFrame(void * app)
{
    // (the first frames say that they start and end, for the start log of the Android app: a frame that does not end
    // shows where the program stops)
    static int frames = 0;
    if(frames < 2) FF::coutI << "Frame " << frames + 1 << ": starts" << std::endl;
    static_cast<FFApp *>(app)->Frame();
    if(frames < 2) FF::coutI << "Frame " << frames + 1 << ": drawn" << std::endl;
    frames++;
    g_FHTextUnderPointer = ImGui::GetCurrentContext() != nullptr && ImGui::GetMouseCursor() == ImGuiMouseCursor_TextInput? 1 : 0;
    // a text field of the interface wants the keyboard: on a phone the page shows its keyboard, wasm/app/touch.js
    // (0: none, 1: text, 2: a password or key, so that the keyboard does not show or suggest what is typed, 3 and 4: the
    // user name and the password of the account, that a password manager can fill in)
    static int last = -1;
    int want = 0;
    const UISignInField sign_in = std::exchange(UIActiveSignInField(),UISignInField::None);
    if(sign_in != UISignInField::None)
    {
        want = sign_in == UISignInField::UserName? 3 : 4;
    }else if(ImGui::GetCurrentContext() != nullptr && ImGui::GetIO().WantTextInput)
    {
        const ImGuiInputTextState * st = ImGui::GetInputTextState(ImGui::GetActiveID());
        want = (st != nullptr && (st->Flags & ImGuiInputTextFlags_Password))? 2 : 1;
    }
    if(want != last)
    {
        last = want;
        EM_ASM({ if(typeof fhTextInput === 'function') fhTextInput($0); },want);
    }
}

// a link to a scenario of fastflood.org from the page (wasm/app/links.js: the fasthazard:// links the Android app gets,
// MainActivity): shown by the window as any link (uicommands.h UIOpenLink; checked there, fhlink::Parse)
extern "C" EMSCRIPTEN_KEEPALIVE void fhOpenLink(const char * link)
{
    if(link != nullptr) UIOpenLink(link);
}

// the back of the Android app or of the browser (wasm/app/back.js): the interface closes what is open on top of the map
// (uicommands.h GetBackReceiver); 1 when it did, 0 when nothing was open (the app or the page goes back itself).
// fhCanGoBack: whether it would
extern "C" EMSCRIPTEN_KEEPALIVE int fhBack()
{
    return GetBackReceiver() && GetBackReceiver()(true)? 1 : 0;
}

extern "C" EMSCRIPTEN_KEEPALIVE int fhCanGoBack()
{
    return GetBackReceiver() && GetBackReceiver()(false)? 1 : 0;
}

// at the end of a tap (wasm/app/touch.js): whether the finger is on a text field. A frame is drawn first, so the
// interface has seen where the finger is (a quick tap ends before the next frame of the display); the page then gives
// its hidden field the focus during the touch itself, the only moment a phone opens its keyboard for a page
extern "C" EMSCRIPTEN_KEEPALIVE int fhTextUnderPointer()
{
    if(g_FHPageApp != nullptr)
    {
        FHPageFrame(g_FHPageApp);
    }
    return g_FHTextUnderPointer;
}

int FFApp::MainLoop()
{
    if(!m_Initialized)
    {
        return -1;
    }
    //the browser calls a frame for every frame of the display, and gives the input to GLFW in between: nothing waits
    //on the thread of the page (the threads of tools and scripts are given back to the pool there)
    g_FHPageApp = this;
    emscripten_set_main_loop_arg(FHPageFrame,this,0,false);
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

    m_GraphicsThread = FFRunThread([this](){

        while(true)
        {
            auto ts = std::chrono::system_clock::now();
            if(!Frame())
            {
                break;
            }

            //the pace of the frames (fhframepacing.h): while the user works or something moves, every frame of the
            //display (vsync paces it; at most 240 a second); else 30 a second
            // at least a moment without the lock, so the thread of the input gets it between two frames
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
            // the lock is given back before leaving the loop: the destructor takes it again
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
