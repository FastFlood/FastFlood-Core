// The splash screen of the application (fhsplash.h): a small window without borders with the logo, shown while the
// interface starts, closed when the main window is ready (after a short minimum, so it does not just flash)
#include "fhsplash.h"
#include <chrono>
#include <string>
#include <vector>
#include <cmath>
#include <filesystem>
#include "../../external/glad/include/glad/glad.h"
#include "../gl/glutil.h"
#include <GLFW/glfw3.h>
#include "../../external/nanovg/stb_image.h"
#include "../../util/platform/executablepath.h"

namespace
{

struct Splash
{
    GLFWwindow * window = nullptr;
    GLuint program = 0, texture = 0, vao = 0, vbo = 0;
    int logo_w = 0, logo_h = 0;
    std::chrono::steady_clock::time_point shown;
};
Splash & S() { static Splash s; return s; }

// the logo: data/img/fasthazard.png, from the folder of the program or the current folder upwards
std::string LogoFile()
{
    std::error_code ec;
    for(const std::filesystem::path & start : {std::filesystem::path(getExecutableDirectory()),std::filesystem::current_path(ec)})
    {
        std::filesystem::path p = start;
        for(int i = 0; i < 6; i++)
        {
            std::filesystem::path f = p / "data" / "img" / "fasthazard.png";
            if(std::filesystem::exists(f,ec)) return f.string();
            if(!p.has_parent_path() || p.parent_path() == p) break;
            p = p.parent_path();
        }
    }
    return "";
}

GLuint Shader(GLenum type, const char * src)
{
    GLuint s = glCreateShader(type);
    glShaderSource(s,1,&src,nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s,GL_COMPILE_STATUS,&ok);
    if(!ok) { glDeleteShader(s); return 0; }
    return s;
}

// a rectangle in pixels of the window: textured (the logo) or one colour
void Quad(float x0, float y0, float x1, float y1, int w, int h, bool textured, const float * color)
{
    Splash & s = S();
    auto nx = [w](float x){ return x / w * 2.0f - 1.0f; };
    auto ny = [h](float y){ return 1.0f - y / h * 2.0f; };
    float v[] = {nx(x0),ny(y0),0,0, nx(x1),ny(y0),1,0, nx(x1),ny(y1),1,1, nx(x0),ny(y0),0,0, nx(x1),ny(y1),1,1, nx(x0),ny(y1),0,1};
    glBindBuffer(GL_ARRAY_BUFFER,s.vbo);
    glBufferData(GL_ARRAY_BUFFER,sizeof(v),v,GL_DYNAMIC_DRAW);
    glUniform1i(glGetUniformLocation(s.program,"textured"),textured? 1 : 0);
    glUniform4fv(glGetUniformLocation(s.program,"color"),1,color);
    glDrawArrays(GL_TRIANGLES,0,6);
}

void Draw(double t)
{
    Splash & s = S();
    int w = 0, h = 0;
    glfwGetFramebufferSize(s.window,&w,&h);
    if(w <= 0 || h <= 0) return;
    glViewport(0,0,w,h);
    glClearColor(1.0f,1.0f,1.0f,1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    if(s.program == 0) { glfwSwapBuffers(s.window); return; }
    glUseProgram(s.program);
    glBindVertexArray(s.vao);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    //the logo in the middle, 70 % of the width
    if(s.texture != 0 && s.logo_w > 0)
    {
        float lw = w * 0.7f, lh = lw * s.logo_h / s.logo_w;
        float x0 = (w - lw) * 0.5f, y0 = (h - lh) * 0.42f;
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D,s.texture);
        glUniform1i(glGetUniformLocation(s.program,"tex"),0);
        const float white[4] = {1,1,1,1};
        Quad(x0,y0,x0 + lw,y0 + lh,w,h,true,white);
    }
    //a thin bar that moves while the program starts, and a border
    const float track[4] = {0.90f,0.92f,0.95f,1.0f};
    const float accent[4] = {0.11f,0.52f,0.87f,1.0f};
    const float border[4] = {0.80f,0.83f,0.87f,1.0f};
    float by = h * 0.86f, bh = std::max(3.0f,h * 0.012f), bx0 = w * 0.2f, bx1 = w * 0.8f;
    Quad(bx0,by,bx1,by + bh,w,h,false,track);
    float f = (float)(std::fmod(t * 0.8,1.0));
    float seg = (bx1 - bx0) * 0.3f, a = bx0 + (bx1 - bx0 + seg) * f - seg;
    Quad(std::max(bx0,a),by,std::min(bx1,a + seg),by + bh,w,h,false,accent);
    Quad(0,0,(float)(w),1,w,h,false,border);
    Quad(0,h - 1.0f,(float)(w),(float)(h),w,h,false,border);
    Quad(0,0,1,(float)(h),w,h,false,border);
    Quad(w - 1.0f,0,(float)(w),(float)(h),w,h,false,border);
    glfwSwapBuffers(s.window);
}

} // namespace

void FHSplashShow()
{
    Splash & s = S();
    if(s.window != nullptr || !glfwInit()) return;
    GLFWmonitor * mon = glfwGetPrimaryMonitor();
    const GLFWvidmode * mode = mon? glfwGetVideoMode(mon) : nullptr;
    glfwDefaultWindowHints();
    glfwWindowHint(GLFW_DECORATED,GLFW_FALSE);
    glfwWindowHint(GLFW_RESIZABLE,GLFW_FALSE);
    glfwWindowHint(GLFW_FLOATING,GLFW_TRUE);
    glfwWindowHint(GLFW_VISIBLE,GLFW_FALSE);
#ifdef GLFW_FOCUS_ON_SHOW
    glfwWindowHint(GLFW_FOCUS_ON_SHOW,GLFW_FALSE);
#endif
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR,3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR,3);
    glfwWindowHint(GLFW_OPENGL_PROFILE,GLFW_OPENGL_CORE_PROFILE);
#if defined(__APPLE__)
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT,GLFW_TRUE);
#endif
    //(about a quarter of the width of the screen)
    float xs = 1.0f, ys = 1.0f;
#if GLFW_VERSION_MAJOR * 100 + GLFW_VERSION_MINOR >= 303
    if(mon) glfwGetMonitorContentScale(mon,&xs,&ys);
#endif
    int w = (int)(520 * xs), h = (int)(300 * ys);
    s.window = glfwCreateWindow(w,h,"FastHazard",nullptr,nullptr);
    //(the hints back to the defaults: the main window sets its own)
    glfwDefaultWindowHints();
    if(s.window == nullptr) return;
    if(mode) glfwSetWindowPos(s.window,(mode->width - w) / 2,(mode->height - h) / 2);
    glfwMakeContextCurrent(s.window);
    if(!gladLoadGLLoader((GLADloadproc)(glfwGetProcAddress)))
    {
        glfwDestroyWindow(s.window);
        s.window = nullptr;
        return;
    }
    InstallPortableShaders();
    //a shader for the textured and coloured rectangles
    const char * vs = "#version 330 core\nlayout(location=0) in vec2 p; layout(location=1) in vec2 uv; out vec2 t;\nvoid main(){ t = uv; gl_Position = vec4(p,0.0,1.0); }\n";
    const char * fs = "#version 330 core\nin vec2 t; out vec4 o; uniform sampler2D tex; uniform int textured; uniform vec4 color;\nvoid main(){ o = textured == 1? texture(tex,t) : color; }\n";
    GLuint a = Shader(GL_VERTEX_SHADER,vs), b = Shader(GL_FRAGMENT_SHADER,fs);
    if(a != 0 && b != 0)
    {
        s.program = glCreateProgram();
        glAttachShader(s.program,a);
        glAttachShader(s.program,b);
        glLinkProgram(s.program);
        GLint ok = 0;
        glGetProgramiv(s.program,GL_LINK_STATUS,&ok);
        if(!ok) { glDeleteProgram(s.program); s.program = 0; }
    }
    if(a) glDeleteShader(a);
    if(b) glDeleteShader(b);
    glGenVertexArrays(1,&s.vao);
    glGenBuffers(1,&s.vbo);
    glBindVertexArray(s.vao);
    glBindBuffer(GL_ARRAY_BUFFER,s.vbo);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0,2,GL_FLOAT,GL_FALSE,4 * sizeof(float),(void *)(0));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1,2,GL_FLOAT,GL_FALSE,4 * sizeof(float),(void *)(2 * sizeof(float)));
    //the logo
    std::string file = LogoFile();
    int n = 0;
    unsigned char * px = file.empty()? nullptr : stbi_load(file.c_str(),&s.logo_w,&s.logo_h,&n,4);
    if(px != nullptr)
    {
        glGenTextures(1,&s.texture);
        glBindTexture(GL_TEXTURE_2D,s.texture);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
        glPixelStorei(GL_UNPACK_ALIGNMENT,1);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,s.logo_w,s.logo_h,0,GL_RGBA,GL_UNSIGNED_BYTE,px);
        glGenerateMipmap(GL_TEXTURE_2D);
        stbi_image_free(px);
    }
    glfwShowWindow(s.window);
    s.shown = std::chrono::steady_clock::now();
    Draw(0.0);
    glfwPollEvents();
    glfwMakeContextCurrent(nullptr);
}

void FHSplashUpdate()
{
    Splash & s = S();
    if(s.window == nullptr) return;
    GLFWwindow * prev = glfwGetCurrentContext();
    glfwMakeContextCurrent(s.window);
    Draw(std::chrono::duration<double>(std::chrono::steady_clock::now() - s.shown).count());
    glfwMakeContextCurrent(prev);
}

void FHSplashClose(double min_seconds)
{
    Splash & s = S();
    if(s.window == nullptr) return;
    GLFWwindow * prev = glfwGetCurrentContext();
    //(at least min_seconds on the screen, so it does not just flash)
    while(std::chrono::duration<double>(std::chrono::steady_clock::now() - s.shown).count() < min_seconds)
    {
        glfwMakeContextCurrent(s.window);
        Draw(std::chrono::duration<double>(std::chrono::steady_clock::now() - s.shown).count());
        glfwPollEvents();
        glfwWaitEventsTimeout(0.016);
    }
    glfwMakeContextCurrent(s.window);
    if(s.texture) glDeleteTextures(1,&s.texture);
    if(s.vbo) glDeleteBuffers(1,&s.vbo);
    if(s.vao) glDeleteVertexArrays(1,&s.vao);
    if(s.program) glDeleteProgram(s.program);
    glfwMakeContextCurrent(nullptr);
    glfwDestroyWindow(s.window);
    s = Splash();
    if(prev != nullptr && prev != s.window)
    {
        glfwMakeContextCurrent(prev);
        //(the functions of OpenGL of the main window again)
        gladLoadGLLoader((GLADloadproc)(glfwGetProcAddress));
        InstallPortableShaders();
    }
}
