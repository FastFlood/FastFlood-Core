/*
    src/screen.cpp -- Top-level widget and interface between NanoGUI and GLFW

    A significant redesign of this code was contributed by Christian Schueller.

    NanoGUI was developed by Wenzel Jakob <wenzel.jakob@epfl.ch>.
    The widget drawing code is based on the NanoVG demo application
    by Mikko Mononen.

    All rights reserved. Use of this source code is governed by a
    BSD-style license that can be found in the LICENSE.txt file.
*/

#include <nanogui/screen.h>
#include <cstdlib>
#include <nanogui/theme.h>
#include <nanogui/opengl.h>
#include <nanogui/window.h>
#include <nanogui/popup.h>
#include <map>
#include <iostream>
#include <nanogui/button.h>
#include <nanogui/popup.h>
#include <nanogui/layout.h>
#include "thread"

#if defined(_WIN32)
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  undef APIENTRY

#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  include <windows.h>

#  define GLFW_EXPOSE_NATIVE_WGL
#  define GLFW_EXPOSE_NATIVE_WIN32
#  include <GLFW/glfw3native.h>
#endif

/* Allow enforcing the GL2 implementation of NanoVG */
#define NANOVG_GL3_IMPLEMENTATION
#include "nanovg/nanovg_gl.h"

NAMESPACE_BEGIN(nanogui)

std::map<GLFWwindow *, Screen *> __nanogui_screens;

#if defined(NANOGUI_GLAD)
static bool gladInitialized = false;

/* FastHazard: in the browser (WebGL 2) the program puts its own glShaderSource and glLinkProgram in the function
   pointers of glad, which rewrite its desktop shaders (and those of NanoVG, #version 150 core) for GLSL ES 3.00
   (InstallPortableShaders, visualization/gl/glutil.cpp). Loading glad again here would put those of the driver back,
   and NanoVG's shaders would not compile: the program's own are kept. */
struct FHKeepPortableShaders {
#if defined(__EMSCRIPTEN__)
    PFNGLSHADERSOURCEPROC shaderSource = glad_glShaderSource;
    PFNGLLINKPROGRAMPROC linkProgram = glad_glLinkProgram;
    ~FHKeepPortableShaders() {
        if (shaderSource != nullptr) glad_glShaderSource = shaderSource;
        if (linkProgram != nullptr) glad_glLinkProgram = linkProgram;
    }
#endif
};
#endif

/* Calculate pixel ratio for hi-dpi devices. */
static float get_pixel_ratio(GLFWwindow *window) {
#if defined(_WIN32)
    HWND hWnd = glfwGetWin32Window(window);
    HMONITOR monitor = nullptr;
    #if defined(MONITOR_DEFAULTTONEAREST)
        monitor = MonitorFromWindow(hWnd, MONITOR_DEFAULTTONEAREST);
    #else
        static HMONITOR (WINAPI *MonitorFromWindow_)(HWND, DWORD) = nullptr;
        static bool MonitorFromWindow_tried = false;
        if (!MonitorFromWindow_tried) {
            auto user32 = LoadLibrary(TEXT("user32"));
            if (user32)
                MonitorFromWindow_ = (decltype(MonitorFromWindow_)) GetProcAddress(user32, "MonitorFromWindow");
            MonitorFromWindow_tried = true;
        }
        if (MonitorFromWindow_)
            monitor = MonitorFromWindow_(hWnd, 2);
    #endif  // defined(MONITOR_DEFAULTTONEAREST)
    /* The following function only exists on Windows 8.1+, but we don't want to make that a dependency */
    static HRESULT (WINAPI *GetDpiForMonitor_)(HMONITOR, UINT, UINT*, UINT*) = nullptr;
    static bool GetDpiForMonitor_tried = false;

    if (!GetDpiForMonitor_tried) {
        auto shcore = LoadLibrary(TEXT("shcore"));
        if (shcore)
            GetDpiForMonitor_ = (decltype(GetDpiForMonitor_)) GetProcAddress(shcore, "GetDpiForMonitor");
        GetDpiForMonitor_tried = true;
    }

    if (GetDpiForMonitor_ && monitor) {
        uint32_t dpiX, dpiY;
        if (GetDpiForMonitor_(monitor, 0 /* effective DPI */, &dpiX, &dpiY) == S_OK)
            return dpiX / 96.0;
    }
    return 1.f;
#elif defined(__linux__)
    (void) window;

    float ratio = 1.0f;
    FILE *fp;
    /* Try to read the pixel ratio from KDEs config */
    auto currentDesktop = std::getenv("XDG_CURRENT_DESKTOP");
    if (currentDesktop && currentDesktop == std::string("KDE")) {
        fp = popen("kreadconfig5 --group KScreen --key ScaleFactor", "r");
        if (!fp)
            return 1;

        if (fscanf(fp, "%f", &ratio) != 1)
            return 1;
    } else {
        /* Try to read the pixel ratio from GTK */
        fp = popen("gsettings get org.gnome.desktop.interface scaling-factor", "r");
        if (!fp)
            return 1;

        int ratioInt = 1;
        if (fscanf(fp, "uint32 %i", &ratioInt) != 1)
            return 1;
        ratio = ratioInt;
    }
    if (pclose(fp) != 0)
        return 1;
    return ratio >= 1 ? ratio : 1;

#else
    Vector2i fbSize, size;
    glfwGetFramebufferSize(window, &fbSize[0], &fbSize[1]);
    glfwGetWindowSize(window, &size[0], &size[1]);
    return (float)fbSize[0] / (float)size[0];
#endif
}

Screen::Screen()
    : Widget(nullptr), mGLFWWindow(nullptr), mNVGContext(nullptr),
      mCursor(Cursor::Arrow), mBackground(0.3f, 0.3f, 0.32f, 1.f),
      mShutdownGLFWOnDestruct(false), mFullscreen(false) {
    memset(mCursors, 0, sizeof(GLFWcursor *) * (int) Cursor::CursorCount);
}

Screen::Screen(const Vector2i &size, const std::string &caption, bool resizable,
               bool fullscreen, int colorBits, int alphaBits, int depthBits,
               int stencilBits, int nSamples,
               unsigned int glMajor, unsigned int glMinor)
    : Widget(nullptr), mGLFWWindow(nullptr), mNVGContext(nullptr),
      mCursor(Cursor::Arrow), mBackground(0.3f, 0.3f, 0.32f, 1.f), mCaption(caption),
      mShutdownGLFWOnDestruct(false), mFullscreen(fullscreen) {
    memset(mCursors, 0, sizeof(GLFWcursor *) * (int) Cursor::CursorCount);

    /* Request a forward compatible OpenGL glMajor.glMinor core profile context.
       Default value is an OpenGL 3.3 core profile context. */
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, glMajor);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, glMinor);
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

    glfwWindowHint(GLFW_SAMPLES, nSamples);
    glfwWindowHint(GLFW_RED_BITS, colorBits);
    glfwWindowHint(GLFW_GREEN_BITS, colorBits);
    glfwWindowHint(GLFW_BLUE_BITS, colorBits);
    glfwWindowHint(GLFW_ALPHA_BITS, alphaBits);
    glfwWindowHint(GLFW_STENCIL_BITS, stencilBits);
    glfwWindowHint(GLFW_DEPTH_BITS, depthBits);
    glfwWindowHint(GLFW_VISIBLE, GL_FALSE);
    glfwWindowHint(GLFW_RESIZABLE, resizable ? GL_TRUE : GL_FALSE);

    if (fullscreen) {
        GLFWmonitor *monitor = glfwGetPrimaryMonitor();
        const GLFWvidmode *mode = glfwGetVideoMode(monitor);
        mGLFWWindow = glfwCreateWindow(mode->width, mode->height,
                                       caption.c_str(), monitor, nullptr);
    } else {
        mGLFWWindow = glfwCreateWindow(size.x(), size.y(),
                                       caption.c_str(), nullptr, nullptr);
    }

    if (!mGLFWWindow)
        throw std::runtime_error("Could not create an OpenGL " +
                                 std::to_string(glMajor) + "." +
                                 std::to_string(glMinor) + " context!");

    glfwMakeContextCurrent(mGLFWWindow);

#if defined(NANOGUI_GLAD)
    if (!gladInitialized) {
        gladInitialized = true;
        [[maybe_unused]] FHKeepPortableShaders keep;
        if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress))
            throw std::runtime_error("Could not initialize GLAD!");
        glGetError(); // pull and ignore unhandled errors like GL_INVALID_ENUM
    }
#endif

    glfwGetFramebufferSize(mGLFWWindow, &mFBSize[0], &mFBSize[1]);
    glViewport(0, 0, mFBSize[0], mFBSize[1]);
    glClearColor(mBackground[0], mBackground[1], mBackground[2], mBackground[3]);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
    glfwSwapInterval(0);
    glfwSwapBuffers(mGLFWWindow);

#if defined(__APPLE__)
    /* Poll for events once before starting a potentially
       lengthy loading process. This is needed to be
       classified as "interactive" by other software such
       as iTerm2 */

    glfwPollEvents();
#endif

    SetCallBacksInternal(mGLFWWindow);


    initialize(mGLFWWindow, true);
}

void Screen::SetCallBacksInternal(GLFWwindow *GLFWWindow, bool onlychar)
{
    if(!onlychar)
    {
        /* Propagate GLFW events to the appropriate Screen instance */
        glfwSetCursorPosCallback(GLFWWindow,
            [](GLFWwindow *w, double x, double y) {
                auto it = __nanogui_screens.find(w);
                if (it == __nanogui_screens.end())
                    return;
                Screen *s = it->second;
                if (!s->mProcessEvents)
                    return;
                s->cursorPosCallbackEvent(x, y);
            }
        );

        glfwSetMouseButtonCallback(GLFWWindow,
            [](GLFWwindow *w, int button, int action, int modifiers) {
                auto it = __nanogui_screens.find(w);
                if (it == __nanogui_screens.end())
                    return;
                Screen *s = it->second;
                if (!s->mProcessEvents)
                    return;
                s->mouseButtonCallbackEvent(button, action, modifiers);
            }
        );

        glfwSetKeyCallback(GLFWWindow,
            [](GLFWwindow *w, int key, int scancode, int action, int mods) {
                auto it = __nanogui_screens.find(w);
                if (it == __nanogui_screens.end())
                    return;
                Screen *s = it->second;
                if (!s->mProcessEvents)
                    return;
                s->keyCallbackEvent(key, scancode, action, mods);
            }
        );
    }

    glfwSetCharCallback(GLFWWindow,
        [](GLFWwindow *w, unsigned int codepoint) {
            auto it = __nanogui_screens.find(w);
            if (it == __nanogui_screens.end())
                return;
            Screen *s = it->second;
            if (!s->mProcessEvents)
                return;
            s->charCallbackEvent(codepoint);
        }
    );

    if(!onlychar)
    {
        glfwSetDropCallback(GLFWWindow,
            [](GLFWwindow *w, int count, const char **filenames) {
                auto it = __nanogui_screens.find(w);
                if (it == __nanogui_screens.end())
                    return;
                Screen *s = it->second;
                if (!s->mProcessEvents)
                    return;
                s->dropCallbackEvent(count, filenames);
            }
        );

        glfwSetScrollCallback(GLFWWindow,
            [](GLFWwindow *w, double x, double y) {
                auto it = __nanogui_screens.find(w);
                if (it == __nanogui_screens.end())
                    return;
                Screen *s = it->second;
                if (!s->mProcessEvents)
                    return;
                s->scrollCallbackEvent(x, y);
            }
        );

        /* React to framebuffer size events -- includes window
           size events and also catches things like dragging
           a window from a Retina-capable screen to a normal
           screen on Mac OS X */
        glfwSetFramebufferSizeCallback(GLFWWindow,
            [](GLFWwindow *w, int width, int height) {
                auto it = __nanogui_screens.find(w);
                if (it == __nanogui_screens.end())
                    return;
                Screen *s = it->second;

                if (!s->mProcessEvents)
                    return;

                s->resizeCallbackEvent(width, height);
            }
        );

        // notify when the screen has lost focus (e.g. application switch)
        glfwSetWindowFocusCallback(GLFWWindow,
            [](GLFWwindow *w, int focused) {
                auto it = __nanogui_screens.find(w);
                if (it == __nanogui_screens.end())
                    return;

                Screen *s = it->second;
                // focused: 0 when false, 1 when true
                s->focusEvent(focused != 0);
            }
        );
    }
}


std::string Screen::GetClipBoardText()
{
    return std::string(glfwGetClipboardString(glfwWindow()));
}
void Screen::SetClipBoardText(std::string s)
{
    glfwSetClipboardString(glfwWindow(), s.c_str());
}

void Screen::initialize(GLFWwindow *window, bool shutdownGLFWOnDestruct) {
    mGLFWWindow = window;
    mShutdownGLFWOnDestruct = shutdownGLFWOnDestruct;
    glfwGetWindowSize(mGLFWWindow, &mSize[0], &mSize[1]);
    glfwGetFramebufferSize(mGLFWWindow, &mFBSize[0], &mFBSize[1]);

    mPixelRatio = get_pixel_ratio(window);

#if defined(_WIN32) || defined(__linux__)
    if (mPixelRatio != 1 && !mFullscreen)
        glfwSetWindowSize(window, mSize.x() * mPixelRatio, mSize.y() * mPixelRatio);
#endif

#if defined(NANOGUI_GLAD)
    if (!gladInitialized) {
        gladInitialized = true;
        [[maybe_unused]] FHKeepPortableShaders keep;
        if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress))
            throw std::runtime_error("Could not initialize GLAD!");
        glGetError(); // pull and ignore unhandled errors like GL_INVALID_ENUM
    }
#endif

    /* Detect framebuffer properties and set up compatible NanoVG context */
    GLint nStencilBits = 0, nSamples = 0;
    glGetFramebufferAttachmentParameteriv(GL_DRAW_FRAMEBUFFER,
        GL_STENCIL, GL_FRAMEBUFFER_ATTACHMENT_STENCIL_SIZE, &nStencilBits);
    glGetIntegerv(GL_SAMPLES, &nSamples);

    int flags = 0;
    if (nStencilBits >= 8)
       flags |= NVG_STENCIL_STROKES;
    if (nSamples <= 1)
       flags |= NVG_ANTIALIAS;
    //opengl checks of nanovg only when asked for (they print every error)
    if(std::getenv("FH_GL_DEBUG") != nullptr)
    {
        flags |= NVG_DEBUG;
    }

    mNVGContext = nvgCreateGL3(flags);
    if (mNVGContext == nullptr)
        throw std::runtime_error("Could not initialize NanoVG!");

    mVisible = glfwGetWindowAttrib(window, GLFW_VISIBLE) != 0;
    setTheme(new Theme(mNVGContext));
    mMousePos = Vector2i::Zero();
    mMouseState = mModifiers = 0;
    mDragActive = false;
    mLastInteraction = glfwGetTime();
    mProcessEvents = true;
    __nanogui_screens[mGLFWWindow] = this;

    for (int i=0; i < (int) Cursor::CursorCount; ++i)
        mCursors[i] = glfwCreateStandardCursor(GLFW_ARROW_CURSOR + i);

    /// Fixes retina display-related font rendering issue (#185)
    nvgBeginFrame(mNVGContext, mSize[0], mSize[1], mPixelRatio);
    nvgEndFrame(mNVGContext);
}

Screen::~Screen() {
    if(__nanogui_screens.count(mGLFWWindow))
    {
        __nanogui_screens.erase(mGLFWWindow);
    }
    for (int i=0; i < (int) Cursor::CursorCount; ++i) {
        if (mCursors[i])
            glfwDestroyCursor(mCursors[i]);
    }
    if (mNVGContext)
        nvgDeleteGL3(mNVGContext);
    if (mGLFWWindow && mShutdownGLFWOnDestruct)
        glfwDestroyWindow(mGLFWWindow);
}

void Screen::setVisible(bool visible) {
    if (mVisible != visible) {
        mVisible = visible;

        if (visible)
            glfwShowWindow(mGLFWWindow);
        else
            glfwHideWindow(mGLFWWindow);
    }
}

void Screen::setCaption(const std::string &caption) {
    if (caption != mCaption) {
        glfwSetWindowTitle(mGLFWWindow, caption.c_str());
        mCaption = caption;
    }
}

void Screen::setSize(const Vector2i &size) {
    Widget::setSize(size);

#if defined(_WIN32) || defined(__linux__)
    glfwSetWindowSize(mGLFWWindow, size.x() * mPixelRatio, size.y() * mPixelRatio);
#else
    glfwSetWindowSize(mGLFWWindow, size.x(), size.y());
#endif
}

void Screen::drawAll() {
    glClearColor(mBackground[0], mBackground[1], mBackground[2], mBackground[3]);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);

    drawContents();
    drawWidgets();

    glfwSwapBuffers(mGLFWWindow);
}

void Screen::drawWidgets() {
    if (!mVisible)
        return;

    glfwMakeContextCurrent(mGLFWWindow);

    glfwGetFramebufferSize(mGLFWWindow, &mFBSize[0], &mFBSize[1]);
    glfwGetWindowSize(mGLFWWindow, &mSize[0], &mSize[1]);

#if defined(_WIN32) || defined(__linux__)
    mSize = (mSize.cast<float>() / mPixelRatio).cast<int>();
    mFBSize = (mSize.cast<float>() * mPixelRatio).cast<int>();
#else
    /* Recompute pixel ratio on OSX */
    if (mSize[0])
        mPixelRatio = (float) mFBSize[0] / (float) mSize[0];
#endif

    glViewport(0, 0, mFBSize[0], mFBSize[1]);
    glBindSampler(0, 0);
    nvgBeginFrame(mNVGContext, mSize[0], mSize[1], mPixelRatio);

    draw(mNVGContext);

    double elapsed = glfwGetTime() - mLastInteraction;

    if (elapsed > 0.5f) {
        /* Draw tooltips */
        const Widget *widget = findWidget(mMousePos);
        if (widget && !widget->tooltip().empty()) {
            int tooltipWidth = 150;

            float bounds[4];
            nvgFontFace(mNVGContext, "sans");
            nvgFontSize(mNVGContext, 15.0f);
            nvgTextAlign(mNVGContext, NVG_ALIGN_LEFT | NVG_ALIGN_TOP);
            nvgTextLineHeight(mNVGContext, 1.1f);
            Vector2i pos = widget->absolutePosition() +
                           Vector2i(widget->width() / 2, widget->height() + 10);

            nvgTextBounds(mNVGContext, pos.x(), pos.y(),
                            widget->tooltip().c_str(), nullptr, bounds);
            int h = (bounds[2] - bounds[0]) / 2;
            if (h > tooltipWidth / 2) {
                nvgTextAlign(mNVGContext, NVG_ALIGN_CENTER | NVG_ALIGN_TOP);
                nvgTextBoxBounds(mNVGContext, pos.x(), pos.y(), tooltipWidth,
                                widget->tooltip().c_str(), nullptr, bounds);

                h = (bounds[2] - bounds[0]) / 2;
            }
            nvgGlobalAlpha(mNVGContext,
                           std::min(1.0, 2 * (elapsed - 0.5f)) * 0.8);

            nvgBeginPath(mNVGContext);
            nvgFillColor(mNVGContext, Color(0, 255));
            nvgRoundedRect(mNVGContext, bounds[0] - 4 - h, bounds[1] - 4,
                           (int) (bounds[2] - bounds[0]) + 8,
                           (int) (bounds[3] - bounds[1]) + 8, 3);

            int px = (int) ((bounds[2] + bounds[0]) / 2) - h;
            nvgMoveTo(mNVGContext, px, bounds[1] - 10);
            nvgLineTo(mNVGContext, px + 7, bounds[1] + 1);
            nvgLineTo(mNVGContext, px - 7, bounds[1] + 1);
            nvgFill(mNVGContext);

            nvgFillColor(mNVGContext, Color(255, 255));
            nvgFontBlur(mNVGContext, 0.0f);
            nvgTextBox(mNVGContext, pos.x() - h, pos.y(), tooltipWidth,
                       widget->tooltip().c_str(), nullptr);
        }
    }

    nvgEndFrame(mNVGContext);
}

bool Screen::keyboardEvent(int key, int scancode, int action, int modifiers) {
    // If context menu is open and ESC is pressed, close:
    if (mContextMenu && key == GLFW_KEY_ESCAPE && action == GLFW_PRESS) {
        closeContextMenu();
        return true; // Event handled
    }

        if (mFocusPath.size() > 0) {
        for (auto it = mFocusPath.rbegin() + 1; it != mFocusPath.rend(); ++it)
            if ((*it)->focused() && (*it)->keyboardEvent(key, scancode, action, modifiers))
                return true;
    }

    return false;
}

bool Screen::keyboardCharacterEvent(unsigned int codepoint) {
    if (mFocusPath.size() > 0) {
        for (auto it = mFocusPath.rbegin() + 1; it != mFocusPath.rend(); ++it)
            if ((*it)->focused() && (*it)->keyboardCharacterEvent(codepoint))
                return true;
    }
    return false;
}

bool Screen::resizeEvent(const Vector2i& size) {
    if (mResizeCallback) {
        mResizeCallback(size);
        return true;
    }
    return false;
}

bool Screen::cursorPosCallbackEvent(double x, double y) {
    Vector2i p((int) x, (int) y);

#if defined(_WIN32) || defined(__linux__)
    p = (p.cast<float>() / mPixelRatio).cast<int>();
#endif

    bool ret = false;
    mLastInteraction = glfwGetTime();
    try {
        p -= Vector2i(1, 2);

        if (!mDragActive) {
            Widget *widget = findWidget(p);
            if (widget != nullptr && widget->cursor() != mCursor) {
                mCursor = widget->cursor();
                glfwSetCursor(mGLFWWindow, mCursors[(int) mCursor]);
            }
        } else {
            if(mDragWidget->parent())
            {
                ret = mDragWidget->mouseDragEvent(
                    p - mDragWidget->parent()->absolutePosition(), p - mMousePos,
                    mMouseState, mModifiers);
            }
        }

        if (!ret)
            ret = mouseMotionEvent(p, p - mMousePos, mMouseState, mModifiers);

        mMousePos = p;

        return ret;
    } catch (const std::exception &e) {
        std::cerr << "Caught exception in event handler: " << e.what() << std::endl;
        return false;
    }
}

bool Screen::mouseButtonCallbackEvent(int button, int action, int modifiers) {

    // If context menu is open and user clicks outside, close it.
    if (mContextMenu && action ==GLFW_PRESS) {
        // Compute bounding box of the popup in screen coordinates
        if(mContextMenu != nullptr)
        {
            nanogui::Vector2i absPos = mContextMenu->absolutePosition();
            nanogui::Vector2i menuSize = mContextMenu->size();

            nanogui::Vector2i p = mMousePos;
            // Check if the click is outside the bounding box
            bool insideX = (p.x() >= absPos.x() && p.x() <= absPos.x() + menuSize.x());
            bool insideY = (p.y() >= absPos.y() && p.y() <= absPos.y() + menuSize.y());

            if (!insideX || !insideY) {
                // Click is outside the popup
                closeContextMenu();
                return true; // We consumed this click
            }
        }
    }

    mModifiers = modifiers;
    mLastInteraction = glfwGetTime();
    try {
        if (mFocusPath.size() > 1) {

            nanogui::Widget *windoww = (mFocusPath[mFocusPath.size() - 2]);

                //dynamic_cast<const nanogui::Window *>(mFocusPath[mFocusPath.size() - 2]);
            if (windoww->isWindow())
            {
                nanogui::Window *window = (nanogui::Window*)windoww;

                if(window->modal()) {
                    if (!window->contains(mMousePos))
                    {
                        return false;
                    }
                }
            }
        }

        if (action == GLFW_PRESS)
            mMouseState |= 1 << button;
        else
            mMouseState &= ~(1 << button);

        nanogui::Widget *dropWidget = findWidget(mMousePos);

        //first check cursor, during mousebuttonEvent, a dropwiget could have been deleted
        if (dropWidget != nullptr && dropWidget->cursor() != mCursor) {
            mCursor = dropWidget->cursor();
            //mCursor = std::max(0,std::min((int) Cursor::CursorCount,(int)mCursor));
            glfwSetCursor(mGLFWWindow, mCursors[(int) mCursor]);
        }

        if (mDragActive && action == GLFW_RELEASE &&
            dropWidget != mDragWidget)
        {
            if(mDragWidget->parent())
            {

                mDragWidget->mouseButtonEvent(
                    mMousePos - mDragWidget->parent()->absolutePosition(), button,
                    false, mModifiers);
            }
        }


        if (action == GLFW_PRESS && (button == GLFW_MOUSE_BUTTON_1 || button == GLFW_MOUSE_BUTTON_2)) {
            mDragWidget = findWidget(mMousePos);
            if (mDragWidget == this)
                mDragWidget = nullptr;
            mDragActive = mDragWidget != nullptr;
            if (!mDragActive)
                updateFocus(nullptr);
        } else {
            mDragActive = false;
            mDragWidget = nullptr;
        }

        return mouseButtonEvent(mMousePos, button, action == GLFW_PRESS,
                                mModifiers);
    } catch (const std::exception &e) {
        std::cerr << "Caught exception in event handler: " << e.what() << std::endl;
        return false;
    }
}

bool Screen::keyCallbackEvent(int key, int scancode, int action, int mods) {
    mLastInteraction = glfwGetTime();
    try {
        return keyboardEvent(key, scancode, action, mods);
    } catch (const std::exception &e) {
        std::cerr << "Caught exception in event handler: " << e.what() << std::endl;
        return false;
    }
}

bool Screen::charCallbackEvent(unsigned int codepoint) {
    mLastInteraction = glfwGetTime();
    try {
        return keyboardCharacterEvent(codepoint);
    } catch (const std::exception &e) {
        std::cerr << "Caught exception in event handler: " << e.what()
                  << std::endl;
        return false;
    }
}

bool Screen::dropCallbackEvent(int count, const char **filenames) {
    std::vector<std::string> arg(count);
    for (int i = 0; i < count; ++i)
        arg[i] = filenames[i];
    return dropEvent(arg);
}

bool Screen::scrollCallbackEvent(double x, double y) {
    mLastInteraction = glfwGetTime();
    try {
        if (mFocusPath.size() > 1) {

            nanogui::Widget *windoww = (mFocusPath[mFocusPath.size() - 2]);

                //dynamic_cast<const nanogui::Window *>(mFocusPath[mFocusPath.size() - 2]);
            if (windoww->isWindow())
            {
                nanogui::Window *window = (nanogui::Window*)windoww;

                if (window && window->modal()) {
                    if (!window->contains(mMousePos))
                        return false;
                }
            }
        }
        return scrollEvent(mMousePos, Vector2f(x, y));
    } catch (const std::exception &e) {
        std::cerr << "Caught exception in event handler: " << e.what()
                  << std::endl;
        return false;
    }
}

bool Screen::resizeCallbackEvent(int, int) {
    Vector2i fbSize, size;
    glfwGetFramebufferSize(mGLFWWindow, &fbSize[0], &fbSize[1]);
    glfwGetWindowSize(mGLFWWindow, &size[0], &size[1]);

#if defined(_WIN32) || defined(__linux__)
    size = (size.cast<float>() / mPixelRatio).cast<int>();
#endif

    if (fbSize == Vector2i(0, 0) || size == Vector2i(0, 0))
        return false;

    mFBSize = fbSize; mSize = size;
    mLastInteraction = glfwGetTime();

    try {
        return resizeEvent(mSize);
    } catch (const std::exception &e) {
        std::cerr << "Caught exception in event handler: " << e.what()
                  << std::endl;
        return false;
    }
}


void Screen::SetWindowOnTop(Window * t)
{
    if(mChildren.size() > 0)
    {

        for(int i = 0; i < mChildren.size(); i++)
        {
            if(mChildren[i] == t)
            {
                Widget * temp = mChildren[mChildren.size()-1];
                mChildren[mChildren.size()-1] = t;
                mChildren[i] =temp;
                return;
            }
        }
    }
}

void Screen::updateFocus(Widget *widget) {
    for (auto w: mFocusPath) {
        if (!w->focused())
            continue;
        w->focusEvent(false);
    }
    mFocusPath.clear();
    Widget *window = nullptr;
    while (widget) {
        mFocusPath.push_back(widget);
        if (dynamic_cast<Window *>(widget))
        {
            window = widget;
        }
        widget = widget->parent();
    }
    for (auto it = mFocusPath.rbegin(); it != mFocusPath.rend(); ++it)
        (*it)->focusEvent(true);

    if (window)
        moveWindowToFront((Window *) window);
}

void Screen::disposeWindow(Window *window) {
    if (std::find(mFocusPath.begin(), mFocusPath.end(), window) != mFocusPath.end())
        mFocusPath.clear();
    if (mDragWidget == window)
        mDragWidget = nullptr;
    removeChild(window);
}

void Screen::centerWindow(Window *window) {
    if (window->size() == Vector2i::Zero()) {
        window->setSize(window->preferredSize(mNVGContext));
        window->performLayout(mNVGContext);
    }
    window->setPosition((mSize - window->size()) / 2);
}

void Screen::moveWindowToFront(Window *window) {
    mChildren.erase(std::remove(mChildren.begin(), mChildren.end(), window), mChildren.end());
    mChildren.push_back(window);
    /* Brute force topological sort (no problem for a few windows..) */
    bool changed = false;
    do {
        size_t baseIndex = 0;
        for (size_t index = 0; index < mChildren.size(); ++index)
            if (mChildren[index] == window)
                baseIndex = index;
        changed = false;
        for (size_t index = 0; index < mChildren.size(); ++index) {
            Popup *pw = dynamic_cast<Popup *>(mChildren[index]);
            if (pw && pw->parentWindow() == window && index < baseIndex) {
                moveWindowToFront(pw);
                changed = true;
                break;
            }
        }
    } while (changed);
}

void Screen::openContextMenu(std::vector<std::string> names,
                             nanogui::Vector2i pos,
                             std::function<void(std::string)> callback) {
    // If there's already a context menu open, close it first.
    closeContextMenu();

    if(names.size() == 0)
    {
        return;
    }
    // Create a new Window to serve as the context menu.
    // Since only a Window can be added directly to a Screen, we use a Window
    // with an empty title.
    mContextMenu = new nanogui::Window(this, "");
    // Make sure the window is undraggable so it behaves like a popup.
   // mContextMenu->setDraggable(false);
    // (Optional) Remove the window border or title bar if your style permits.
    // For example, if your version of NanoGUI allows:
    // mContextMenu->setTitle("");

    // Set a vertical BoxLayout with no margins and no spacing.
    mContextMenu->setLayout(new nanogui::BoxLayout(
        nanogui::Orientation::Vertical,
        nanogui::Alignment::Fill,
        /* margin */ 0,
        /* spacing */ 0
    ));

    // Add a button for each name in the context menu.
    for (const auto &name : names) {
        auto btn = new nanogui::Button(mContextMenu, name);
        btn->setCallback([this, callback, name]() {
            // Call the provided callback with the chosen string.
            callback(name);
            // Close the context menu.
            closeContextMenu();
        });
    }

    // Set an initial position near 'pos'
    mContextMenu->setPosition(pos);
    mContextMenu->setVisible(true);

    // Update layout so that the window computes its preferred size.
    performLayout();

    // Adjust the position so the context menu fits inside the screen.
    nanogui::Vector2i menuSize   = mContextMenu->preferredSize(mNVGContext);
    nanogui::Vector2i screenSize = this->size();
    nanogui::Vector2i finalPos = nanogui::Vector2i(pos.x(),pos.y());
    if (finalPos.x() + menuSize.x() > screenSize.x())
        finalPos.x() = screenSize.x() - menuSize.x();
    if (finalPos.y() + menuSize.y() > screenSize.y())
        finalPos.y() = screenSize.y() - menuSize.y();
    mContextMenu->setPosition(finalPos);

    // One more layout pass.
    performLayout();
}

void Screen::closeContextMenu()
{
    //if there is a context menu open, close it now
    if (mContextMenu) {

        std::cout << "remove context menu "<< std::this_thread::get_id() << std::endl;
            mFocusPath.clear();
            // Remove from the hierarchy
            mContextMenu->dispose();
            // Make sure to delete or set invisible:
            mContextMenu = nullptr;
        }

}



NAMESPACE_END(nanogui)
