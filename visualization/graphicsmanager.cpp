#include "graphicsmanager.h"
#include "ui/fhmodule.h"
#include <algorithm>
#include "../common/defines.h"
#if FF_HAS_VISUAL

#include "../external/glad/include/glad/glad.h"
#include "gl/glutil.h"
#include <GLFW/glfw3.h>
#include <GLFW/glfw3native.h>
#include "../util/stringutil.h"
#include "../common/assets.h"
#include "fhwindowstate.h"

// pinch to zoom on the touch screen of a desktop (ui/fhdesktoptouch.cpp)
void FHInstallTouchGestures(GLFWwindow * win);
GraphicsManager::GraphicsManager()
{
  m_GraphicsResourceManager = std::make_shared<GraphicsResourceManager>();

}
GraphicsManager::~GraphicsManager()
{



}

// the window in the background colour of the theme (FHUI::SetTheme), before the interface draws
static void ClearWindow(GLFWwindow * window)
{
    const bool light = GeneralSettingsManager::getInstance().getSetting<std::string>("Theme","light") != "dark";
    int w = 0, h = 0;
    glfwGetFramebufferSize(window,&w,&h);
    glad_glViewport(0,0,w,h);
    glad_glClearColor(light? 0.945f : 0.067f,light? 0.961f : 0.094f,light? 0.976f : 0.153f,1.0f);
    glad_glClear(GL_COLOR_BUFFER_BIT);
    glfwSwapBuffers(window);
}

int GraphicsManager::CreateWindowAndContext()
{

    m_CurrentUIState.zoom = 1.0;
    m_CurrentUIState.Drag_zoomcomp_x = 0.0;
    m_CurrentUIState.Drag_zoomcomp_y = 0.0;
    m_CurrentUIState.Scroll = 0;
    m_CurrentUIState.Drag_x = 0;
    m_CurrentUIState.Drag_y = 0;
    m_CurrentUIState.Pos_x = 0;
    m_CurrentUIState.Pos_y = 0;
    m_CurrentUIState.Dragging = false;
    m_CurrentUIState.Width = m_width;
    m_CurrentUIState.Height = m_height;

    //m_KernelDir = QCoreApplication::applicationDirPath() + FH_FOLDER_KERNELS;
    //m_AssetDir = QCoreApplication::applicationDirPath() + FH_FOLDER_ASSETS;
    FF_DEBUG("init glcl manager");
    if (!glfwInit())
    {
        FF_ERROR("glfwInit failed!");

        return -1;
    }

    glfwSetErrorCallback(glfw_error_callback);

    m_Monitor = glfwGetPrimaryMonitor();
    const GLFWvidmode* mode    = glfwGetVideoMode(m_Monitor);

    // the window is shown once it has its place and size, see fhwindowstate.h
    glfwWindowHint(GLFW_VISIBLE, GL_FALSE);
    FHWindowPlace place = FHWindowStartPlace();
    m_width = place.w;
    m_height = place.h;

    glfwWindowHint(GLFW_OPENGL_DEBUG_CONTEXT, GL_TRUE);

    glfwWindowHint(GLFW_RED_BITS    , mode->redBits    );
    glfwWindowHint(GLFW_GREEN_BITS  , mode->greenBits  );
    glfwWindowHint(GLFW_BLUE_BITS   , mode->blueBits   );
    glfwWindowHint(GLFW_REFRESH_RATE, mode->refreshRate);

    FF_DEBUG("Creating Window");

#if defined(__APPLE__)
    //macOS has OpenGL 4.1 at most, as a forward compatible core profile (no GPU flood solver there)
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 1);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
#else
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 4);
#endif
#if defined(__EMSCRIPTEN__)
    // in a page: the canvas gets the pixels of the screen (devicePixelRatio, 3.5 on a phone) and the window stays in the
    // pixels of the page, as a window on a Retina screen; else every pixel is drawn 3.5 times as large, and the text is
    // blurred (Dear ImGui draws its fonts at the density of the framebuffer)
#ifndef GLFW_SCALE_TO_MONITOR
#define GLFW_SCALE_TO_MONITOR 0x0002200C   // (GLFW 3.3, as Emscripten has it)
#endif
    glfwWindowHint(GLFW_SCALE_TO_MONITOR, GLFW_TRUE);
    // the canvas is always shown: GLFW of Emscripten keeps the attribute of the hint (glfwShowWindow does not change it),
    //and nanogui draws its widgets, the map among them, only in a window that says it is visible
    glfwWindowHint(GLFW_VISIBLE, GLFW_TRUE);
#endif

    m_Window = glfwCreateWindow(m_width, m_height,FHGetAppConfig().name.c_str(),NULL,NULL);

    /*int code = glGetError();

    if (code != GLFW_NO_ERROR)
    {
        FF_ERROR("Error when making window " + to_string<int>(code));

    }else
    {
        FF_DEBUG("Succesfully created window");

    }*/


    if (!m_Window) {

        FF_ERROR("Could not open window, terminating glfw!");
        glfwTerminate();
        return -1;
    }
    glfwSetWindowUserPointer(m_Window, this);
    glfwSetWindowPos(m_Window, place.x, place.y);
    glfwSetWindowSize(m_Window, place.w, place.h);
    glfwSetWindowSizeLimits(m_Window, 200, 200, GLFW_DONT_CARE, GLFW_DONT_CARE);

    GLFWimage image;
    image.width = 64;
    image.height = 64;
    image.pixels = ff_core_logo_image_data.data();
    glfwSetWindowIcon(m_Window,1,&image);
    FHInstallTouchGestures(m_Window);


    glfwMakeContextCurrent(m_Window);

    int suc = gladLoadGLLoader((GLADloadproc) glfwGetProcAddress);

    if(!suc) {
        FF_ERROR("gladLoadGL failed!");
        FF_ERROR("Error Code " + to_string<int>(suc));
        return -1;
    }
    InstallPortableShaders();

    // shown at once, in the background colour of the interface: the first frame of the interface comes a moment later.
    // Maximized after it is shown, so on the screen it is on: maximizing a hidden window can take the whole desktop
    ClearWindow(m_Window);
    glfwShowWindow(m_Window);
    if(place.maximized)
    {
        glfwMaximizeWindow(m_Window);
    }
    ClearWindow(m_Window);

    glfwSwapInterval(1);
    const GLubyte* vendor = glad_glGetString(GL_VENDOR); // Returns the vendor
    const GLubyte* renderer = glad_glGetString(GL_RENDERER);

    FF_DEBUG(std::string("Found OpenGL Device ") +(const char*)(vendor) + "  "  + (const char*)(renderer));


    glad_glEnable(GL_BLEND);
    glad_glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glad_glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);


    glad_glEnable(GL_MULTISAMPLE);

    //LoadPreferredCLContext();

    glfwSetErrorCallback(glfw_error_callback);
    glfwSetKeyCallback(m_Window,glfw_key_callback);
    glfwSetMouseButtonCallback(m_Window,glfw_mouse_callback);
    glfwSetCursorPosCallback(m_Window,glfw_mouse_move_callback);
    glfwSetScrollCallback(m_Window,glfw_mouse_scroll_callback);
    glfwSetCursorEnterCallback(m_Window,glfw_mouse_inout_callback);

    glfwSetFramebufferSizeCallback(m_Window,glfw_framebuffer_size_callback);
    glfwSetDropCallback(m_Window,glfw_drop_callback);
    glfwSetWindowCloseCallback(m_Window, glfw_window_close_callback);
    //glfwSetWindowContentScaleCallback(m_Window,glfw_window_content_scale_callback);


    // During init, enable debug output: OpenGL 4.3 or KHR_debug, which macOS (OpenGL 4.1) and WebGL do not have
    // (glDebugMessageCallback is then a null pointer)
    if(glad_glDebugMessageCallback != nullptr)
    {
        glad_glEnable              ( GL_DEBUG_OUTPUT );
        glad_glDebugMessageCallback( MessageCallback, 0 );
    }

    return 0;



}

int GraphicsManager::ToggleFullScreen(bool alt_monitor)
{
    int moncount = 0;

    GLFWmonitor** monitors = glfwGetMonitors(&moncount);

    GLFWmonitor *monitor = glfwGetPrimaryMonitor();

    //the monitor the window is on (the one with the most of the window)
    int wx = 0, wy = 0, ww = 0, wh = 0;
    glfwGetWindowPos(m_Window,&wx,&wy);
    glfwGetWindowSize(m_Window,&ww,&wh);
    long best = -1;
    for(int i = 0; i < moncount; i++)
    {
        int mx = 0, my = 0;
        glfwGetMonitorPos(monitors[i],&mx,&my);
        const GLFWvidmode * mm = glfwGetVideoMode(monitors[i]);
        if(mm == nullptr)
        {
            continue;
        }
        long ox = std::max(0,std::min(wx + ww,mx + mm->width) - std::max(wx,mx));
        long oy = std::max(0,std::min(wy + wh,my + mm->height) - std::max(wy,my));
        if(ox * oy > best)
        {
            best = ox * oy;
            monitor = monitors[i];
        }
    }
    if(moncount > 1 && alt_monitor)
    {
        monitor = monitors[0] == monitor? monitors[1] : monitors[0];
    }

    const GLFWvidmode *mode = glfwGetVideoMode(monitor);



    if ( !is_fullscreen )
    {
        // backup window position and window size
        glfwGetWindowPos(m_Window, &_wndPos[0], &_wndPos[1] );
        glfwGetWindowSize(m_Window,&_wndSize[0], &_wndSize[1] );


        // switch to full screen
        glfwSetWindowMonitor(m_Window, monitor, 0, 0, mode->width, mode->height, mode->refreshRate );

        is_fullscreen= true;
    }
    else
    {
        // restore last window size and position
        glfwSetWindowMonitor(m_Window, nullptr,  _wndPos[0], _wndPos[1], _wndSize[0], _wndSize[1], 0 );


        is_fullscreen= false;
    }

    return 0;

}


bool GraphicsManager::DestroyWindowAndContext()
{

    glfwDestroyWindow(m_Window);

    glfwTerminate();

    return 0;
}
bool GraphicsManager::PrepareAndUpdate()
{

    int widtht = 0;
    int heightt = 0;
    glfwGetFramebufferSize(m_Window,&widtht, &heightt);
    FHWindowRemember(m_Window);

    if(widtht > 2 && heightt > 2)
    {
        //do we need to update our render target?
        if(widtht != m_width || heightt != m_height)
        {

        }
        m_width = widtht;
        m_height = heightt;

        //otherwise nog big deal,
    }

    // -------------------------------------------------------------
    // 1) Did we make the context current *before* gladLoadGLLoader?
    // -------------------------------------------------------------
    glfwMakeContextCurrent(m_Window);              // or SDL/wglMakeCurrent

    // -------------------------------------------------------------
    // 2) Did the loader succeed?
    // -------------------------------------------------------------
    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) {
        std::cerr << "gladLoadGLLoader FAILED\n";
        std::abort();
    }
    InstallPortableShaders();

    // -------------------------------------------------------------
    // 3) Is glViewport really non-null?
    // -------------------------------------------------------------
    assert(glViewport && "glViewport is NULL - context not ready?");

    //FF::cout << "wh " << widtht << " " << heightt << " " << m_width << " " << m_height << std::endl;

    glViewport(0, 0, m_width, m_height);
    glad_glClearColor(0.961,0.963,0.5,1.0);
    //glad_glClearColor(1.0,0.0,0.0,1.0);
    glad_glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    for(int i = 0; i < this->m_ListenerList.size(); i++)
    {
        this->m_ListenerList.at(i)->OnFrame();
    }

    return true;
}
bool GraphicsManager::AddWindow()
{

    return true;
}
bool GraphicsManager::RemoveWindow()
{

    return true;
}


bool GraphicsManager::Update(double dt, double t)
{
    return true;

}


bool GraphicsManager::AddLayer()
{

    return true;
}
bool GraphicsManager::RemoveLayer()
{

    return true;
}
#endif
