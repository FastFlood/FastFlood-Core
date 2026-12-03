#ifndef OPENGLGEOMETRY_H
#define OPENGLGEOMETRY_H

#include "../../common/defines.h"
#ifdef OS_WIN
#define GLFW_EXPOSE_NATIVE_WIN32
#define GLFW_EXPOSE_NATIVE_WGL
#endif

#ifdef OS_LNX
//#define GLFW_EXPOSE_NATIVE_X11
//#define GLFW_EXPOSE_NATIVE_GLX
#endif



#include "../external/glad/include/glad/glad.h"

#include <GLFW/glfw3.h>
#include <GLFW/glfw3native.h>
#include "glutil.h"
#include "math.h"
#include <vector>
#include <string>

#include "iostream"

static const float quad_vertices[12] =
{
    -1.0f,-1.0f, 0.0,
     1.0f,-1.0f, 0.0,
     1.0f, 1.0f, 0.0,
    -1.0f, 1.0f, 0.0
};

static const float quad_texcords[8] =
{
    0.0, 0.0,
    1.0, 0.0,
    1.0, 1.0,
    0.0, 1.0
};

static const unsigned int quad_indices[6] = {0,2,1,0,3,2};


class GLGeometry
{
public:
    std::vector<float> m_vertexdata;
    std::vector<float> m_colordata;
    std::vector<float> m_texcoorddata;
    std::vector<float> m_vertexorgdata;
    std::vector<float> m_vertexorg2data;
    std::vector<float> m_attributedata;
    std::vector<float> m_normaldata;
    std::vector<int> m_indices;
    std::vector<float> m_numberattributes;
    std::vector<int> m_numberindex;

    GLuint m_vao = 0; //array object describing the buffers
    GLuint m_vbo = 0; //vertex
    GLuint m_vbocolor = 0; //vertex color
    GLuint m_vboorg = 0; //origin of the line
    GLuint m_vboorg2 = 0; //origin of the shape
    GLuint m_tbo = 0; //texture buffer object
    GLuint m_ibo = 0; //index buffer object (for rendering)

    int m_indexlength;

    bool m_hasattribute;
    GLuint m_nbo; //index buffer object (for shape recognition)
    GLuint m_abo; //attribute buffer object


public:
    inline GLGeometry()
    {

    }

    int CreateUnitQuad();

    int CreateFromPoints(float * x, float *y, int length, bool with_attribute, float*a = nullptr, int*n = nullptr);
    int CreateFrom3DPointsWithColor(float * x, float *y, float * z, float * r, float * g, float * b, int length, float*a = nullptr, int*n = nullptr);
    int CreateFromTriangles(float * x, float *y, int length, bool with_attribute, float*a = nullptr, int*n = nullptr);
    int CreateFromLines(float *x, float * y, int * connect, int length, int width, bool with_attribute, float*a = nullptr, int*n = nullptr);
    int CreateFromTrianglesWithOrigin(float * x, float *y, float * xr, float *yr, int length, bool with_attribute, float*a = nullptr, int*n = nullptr );
    int CreateFromLinesWithOrigin(float *x, float * y, int * connect,float *xr, float * yr, int length, int width, bool with_attribute, float*a = nullptr, int*n = nullptr);
    int FillFromPoints(float * x, float *y, int length, bool with_attribute, float*a = nullptr, int*n = nullptr);
    int FillFromPoints3DWithColor(float * x, float *y, float *z, float * r, float *g, float * b, int length);
    int FillFromTriangles(float * x, float *y, int length, bool with_attribute, float*a = nullptr, int*n = nullptr);
    int FillFromLines(float *x, float * y, int * connect, int length, int width, bool with_attribute, float*a = nullptr, int*n = nullptr);
    int FillFromTrianglesWithOrigin(float * x, float *y, float * xr, float * yr,int length, bool with_attribute, float*a = nullptr, int*n = nullptr);
    int FillFromLinesWithOrigin(float *x, float * y, int * connect,float *xr, float * yr, int length, int width, bool with_attribute, float*a = nullptr, int*n = nullptr);
    int CreateFromData(float * vertices, int length_v, float * texcoords, int length_t, int * indices, int length_i);
    void Destroy();

};

#endif // OPENGLGEOMETRY_H
