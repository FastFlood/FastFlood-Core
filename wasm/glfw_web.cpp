// The window of the program in the page (fasthazard_app): GLFW of Emscripten draws in the canvas of the page with the
// size the window was made with. Here it follows the size of the page instead: when the page changes size, the window
// of the current context (the main window: FFApp keeps it current, app/fh/app.cpp) gets that size, in pixels of CSS;
// GLFW then sizes the canvas, and the program gets its usual size callbacks. Nothing else of GLFW differs: Emscripten
// has the functions of GLFW 3.3 that the program uses.

#include <emscripten/html5.h>
#include <GLFW/glfw3.h>

namespace
{

EM_BOOL OnPageResize(int, const EmscriptenUiEvent * e, void *)
{
    GLFWwindow * w = glfwGetCurrentContext();
    if(w != nullptr && e != nullptr && e->windowInnerWidth > 0 && e->windowInnerHeight > 0)
    {
        glfwSetWindowSize(w,e->windowInnerWidth,e->windowInnerHeight);
    }
    return EM_FALSE;
}

// (registered when the module starts; the page sends one resize event once the window is there, see app/index.html)
struct FollowThePage
{
    FollowThePage()
    {
        emscripten_set_resize_callback(EMSCRIPTEN_EVENT_TARGET_WINDOW,nullptr,EM_FALSE,OnPageResize);
    }
} g_follow;

} // namespace

// the files the person chose in the file picker of the browser: the page has copied them into /uploads and calls this
// (util/platform/filedialog.h); the shell takes them in its next frame
#include "../util/platform/filedialog.h"
#include <emscripten/emscripten.h>

extern "C" EMSCRIPTEN_KEEPALIVE void fhFileDialogChosen()
{
    FHFileDialogDeliver();
}
