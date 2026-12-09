#ifndef GLUTIL_H
#define GLUTIL_H

#include "../common/defines.h"
#include "../external/glad/include/glad/glad.h"

struct shaders_t {
    GLuint vertex = 0;
    GLuint fragment = 0;
    GLuint geometry = 0;
    GLuint tc = 0;
    GLuint te = 0;
};


char* loadFile(const char *fname, GLint &fSize);

// printShaderInfoLog
// From OpenGL Shading Language 3rd Edition, p215-216
// Display (hopefully) useful error messages if shader fails to compile
void printShaderInfoLog(GLint shader);

void printLinkInfoLog(GLint prog);

shaders_t loadShaderscfs(const char * vert_path, const char * frag_path);
shaders_t loadShaders(const char * vert_path, const char * frag_path);
shaders_t loadShadersFromStrings(const char * vert_path, const char * frag_path);

void attachAndLinkProgram( GLuint program, shaders_t shaders);

// after glad is loaded: every shader of the program is rewritten for the GLSL of the platform as it is handed to the
// driver (WebGL 2 in the browser; nothing on desktop), see glslportable.h
void InstallPortableShaders();

GLuint initShadersFromStrings(const char* vshaderpath, const char* fshaderpath);
GLuint initShaders(const char* vshaderpath, const char* fshaderpath);
GLuint initShaderscfs(const char* vshaderpath, const char* fshaderpath, std::vector<int> &el, std::vector<std::string> &em);
GLuint initShaders(const char* vshaderpath, const char* fshaderpath,const char* gshaderpath,const char* tcshaderpath,const char* teshaderpath);

GLuint createTexture2D(int width, int height, void * const data=0, int component = GL_RGBA, int datatype = GL_FLOAT, int format =GL_RGBA);
GLuint createTexture2DLinear(int width, int height, void* data=0,int component = GL_RGBA, int datatype = GL_FLOAT, int format =GL_RGBA);

GLuint createBuffer(int size, const float* data, GLenum usage);
GLuint createBuffer(int size, const int* data, GLenum usage);


#endif // GLUTIL_H
