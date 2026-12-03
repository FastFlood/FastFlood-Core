#ifndef GRAPHICSMANAGER_H
#define GRAPHICSMANAGER_H

#include "../common/defines.h"

#if FF_HAS_VISUAL

#include "../external/glad/include/glad/glad.h"
#include <GLFW/glfw3.h>
#include <GLFW/glfw3native.h>
#include "coreupdateable.h"
#include "../common/fferror.h"
#include "gl/openglmsaarendertarget.h"
#include <functional>
#include "fhframepacing.h"
#include "math.h"
#include "gl/gllistener.h"

#include "graphicsresourcemanager.h"

inline void glfw_error_callback(int error, const char* desc)
{
    FF::cout << "glfw error callback " << error << desc << std::endl;
}
inline void GLAPIENTRY
MessageCallback( GLenum source,
                 GLenum type,
                 GLuint id,
                 GLenum severity,
                 GLsizei length,
                 const GLchar* message,
                 const void* userParam )
{
  //fprintf( stderr, "GL CALLBACK: %s type = 0x%x, severity = 0x%x, message = %s\n",
  //         ( type == GL_DEBUG_TYPE_ERROR ? "** GL ERROR **" : "" ),
  //          type, severity, message );
}

typedef struct UI_STATE
{
    float zoom;
    float Scroll;
    float Drag_x;
    float Drag_y;
    float Drag_zoomcomp_x;
    float Drag_zoomcomp_y;
    float Pos_x;
    float Pos_y;
    bool Dragging;
    int Width;
    int Height;
} UI_STATE;



static void glfw_mouse_scroll_callback(GLFWwindow* wind, double scrollx, double scrolly);
static void glfw_key_callback(GLFWwindow* wind, int key, int scancode, int action, int mods);
static void glfw_mouse_callback(GLFWwindow* wind, int key, int action, int mods);
static void glfw_mouse_inout_callback(GLFWwindow* wind, int inout);
static void glfw_mouse_move_callback(GLFWwindow* wind, double x, double y);
static void glfw_framebuffer_size_callback(GLFWwindow* wind, int width, int height);
static void glfw_drop_callback(GLFWwindow* window, int count, const char** paths);
static void glfw_window_close_callback(GLFWwindow* window);
static void glfw_window_content_scale_callback(GLFWwindow* window, float xscale, float yscale);


class GraphicsManager: public CoreUpdateAble
{
public:


    std::array< int, 2 > _wndPos         {0, 0};
    std::array< int, 2 > _wndSize        {0, 0};
    std::array< int, 2 > _vpSize         {0, 0};

    std::vector<GLListener*> m_ListenerList;
    std::vector<std::function<bool(void)>> m_CallBackFrameList;
    std::function<bool(void)> m_CallBackFrame;

    UI_STATE m_CurrentUIState;
    GLFWwindow* m_Window;
    GLFWmonitor* m_Monitor;
    int m_width = 800;
    int m_height = 600;
    bool is_fullscreen = false;


    std::shared_ptr<GraphicsResourceManager> m_GraphicsResourceManager = nullptr;

public:

    GraphicsManager();
    ~GraphicsManager();

    inline std::shared_ptr<GraphicsResourceManager> GetResourceManager() {return m_GraphicsResourceManager;}

    inline void AddListener(GLListener * l)
    {
        m_ListenerList.push_back(l);
    }

    template<typename _Callable, typename... _Args>
    inline void SetCallBackFrame(_Callable&& __f, _Args&&... __args)
    {
        m_CallBackFrame = std::bind(std::forward<_Callable>(__f),std::forward<_Args>(__args)...);
        m_CallBackFrameList.push_back(m_CallBackFrame);
    }

    int CreateWindowAndContext();
    bool AddWindow();
    bool RemoveWindow();
    bool PrepareAndUpdate();
    int ToggleFullScreen(bool switch_mon);

    bool Update(double dt, double t) override;


    bool AddLayer();
    bool RemoveLayer();
    bool DestroyWindowAndContext();


    inline GLFWwindow* GetMainWindow()
    {
        return m_Window;
    }

};


inline static void glfw_mouse_scroll_callback(GLFWwindow* wind, double scrollx, double scrolly)
{
    FHNoteInput();
    GraphicsManager * man = (GraphicsManager *)glfwGetWindowUserPointer(wind);

    if(man == NULL)
    {
        return;
    }
    man->m_CurrentUIState.Scroll = std::min(100000000.0,std::max(-10000000.0,man->m_CurrentUIState.Scroll +scrolly));

    man->m_CurrentUIState.zoom = std::min(10000000.0,std::max(0.00000001,man->m_CurrentUIState.zoom * std::pow(0.95,scrolly)));

    for(int i = 0; i < man->m_ListenerList.size(); i++)
    {
        man->m_ListenerList.at(i)->OnMouseScroll(scrollx,scrolly);
    }
}


inline static void glfw_key_callback(GLFWwindow* wind, int key, int scancode, int action, int mods)
{
    FHNoteInput();
    GraphicsManager * man = (GraphicsManager *)glfwGetWindowUserPointer(wind);
    if(man == NULL)
    {
        return;
    }
    if (key == GLFW_KEY_ESCAPE && action == GLFW_PRESS) {
        //glfwSetWindowShouldClose(wind, GL_TRUE);
    }
    if (key == GLFW_KEY_F11 && action == GLFW_PRESS) {
        man->ToggleFullScreen(false);
    }
    if (key == GLFW_KEY_F12 && action == GLFW_PRESS) {
        man->ToggleFullScreen(true);
    }


    for(int i = 0; i < man->m_ListenerList.size(); i++)
    {
        man->m_ListenerList.at(i)->OnKey(key,action,mods);
    }
}

inline static void glfw_mouse_callback(GLFWwindow* wind, int key, int action, int mods)
{
    FHNoteInput();
    GraphicsManager * man = (GraphicsManager *)glfwGetWindowUserPointer(wind);
    if(man == NULL)
    {
        return;
    }
    if (key == GLFW_MOUSE_BUTTON_1  && action == GLFW_PRESS) {
        man->m_CurrentUIState.Dragging = true;
    }else if(key == GLFW_MOUSE_BUTTON_1  && action == GLFW_RELEASE) {
        man->m_CurrentUIState.Dragging = false;
    }
    if (key == GLFW_MOUSE_BUTTON_2  && action == GLFW_PRESS) {
    }

    for(int i = 0; i < man->m_ListenerList.size(); i++)
    {
        man->m_ListenerList.at(i)->OnMouseKey(key,action,mods);
    }
}

inline static void glfw_mouse_inout_callback(GLFWwindow* wind, int inout)
{
    GraphicsManager * man = (GraphicsManager *)glfwGetWindowUserPointer(wind);
    if(man == NULL)
    {
        return;
    }

    for(int i = 0; i < man->m_ListenerList.size(); i++)
    {
        man->m_ListenerList.at(i)->OnMouseInOut(inout? true:false);
    }

}

inline static void glfw_mouse_move_callback(GLFWwindow* wind, double x, double y)
{
    FHNoteInput();
    GraphicsManager * man = (GraphicsManager *)glfwGetWindowUserPointer(wind);
    if(man == NULL)
    {
        return;
    }
    if(man->m_CurrentUIState.Dragging)
    {
        double dx = x - man->m_CurrentUIState.Pos_x;
        double dy = y - man->m_CurrentUIState.Pos_y;

        man->m_CurrentUIState.Drag_x += dx;
        man->m_CurrentUIState.Drag_y += dy;

        man->m_CurrentUIState.Drag_zoomcomp_x += man->m_CurrentUIState.zoom * dx;
        man->m_CurrentUIState.Drag_zoomcomp_y += man->m_CurrentUIState.zoom * dy;
    }
    man->m_CurrentUIState.Pos_x = x;
    man->m_CurrentUIState.Pos_y = y;

    for(int i = 0; i < man->m_ListenerList.size(); i++)
    {
        man->m_ListenerList.at(i)->OnMouseMove(x,y);
    }
}

inline static void glfw_framebuffer_size_callback(GLFWwindow* wind, int width, int height)
{
    FHNoteInput();
    glad_glViewport(0,0,width,height);
    GraphicsManager * man = (GraphicsManager *)glfwGetWindowUserPointer(wind);
    if(man == NULL)
    {
        return;
    }
    man->m_width = width;
    man->m_height = height;
    man->m_CurrentUIState.Width = width;
    man->m_CurrentUIState.Height = height;

    for(int i = 0; i < man->m_ListenerList.size(); i++)
    {
        man->m_ListenerList.at(i)->OnFrameBufferSize(width,height);
    }
}

inline static void glfw_drop_callback(GLFWwindow* window, int count, const char** paths)
{
    FHNoteInput();
    GraphicsManager * man = (GraphicsManager *)glfwGetWindowUserPointer(window);
    if(man == NULL)
    {
        return;
    }

    // every dropped file goes to every listener
    for(int f = 0; f < count; f++)
    {
        for(size_t l = 0; l < man->m_ListenerList.size(); l++)
        {
            man->m_ListenerList.at(l)->OnFileDrop(std::string(paths[f]));
        }
    }

}

static void glfw_window_close_callback(GLFWwindow* window)
{



}
static void glfw_window_content_scale_callback(GLFWwindow* window, float xscale, float yscale)
{


}


#endif

#endif // GRAPHICSMANAGER_H
