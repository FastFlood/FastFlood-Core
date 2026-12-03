#ifndef OPENGLPROGRAM_H
#define OPENGLPROGRAM_H

#include "../../common/defines.h"
#ifdef OS_WIN
#define GLFW_EXPOSE_NATIVE_WIN32
#define GLFW_EXPOSE_NATIVE_WGL
#endif
#include "../external/glad/include/glad/glad.h"
#include <GLFW/glfw3.h>
#include <GLFW/glfw3native.h>
#include "glutil.h"

#include <string>
#include <vector>
#include <iostream>

class GLShader
{
public:
    std::string m_vshaderpath;
    std::string m_fshaderpath;
    std::string m_gshaderpath;
    std::string m_tcshaderpath;
    std::string m_teshaderpath;

    GLuint m_program = 0;

public:
    inline GLShader(){};


    std::vector<int> m_ErrorLines;
    std::vector<std::string> m_ErrorMessages;


    inline std::vector<int> GetErrorLines()
    {

        return m_ErrorLines;


    }
    inline std::vector<std::string> GetErrorMessages()
    {
        return m_ErrorMessages;

    }

    inline int LoadProgram(std::string vshaderpath, std::string fshaderpath)
    {

        return LoadProgram(vshaderpath.c_str(),fshaderpath.c_str());

        return 0;
    }
    inline int LoadProgram(const char* vshaderpath, const char* fshaderpath)
    {
        m_vshaderpath = std::string(vshaderpath);
        m_fshaderpath = std::string(fshaderpath);

        m_program = initShaders(vshaderpath,fshaderpath);

        return 0;
    }

    inline int LoadProgramcfs(const char* vshaderpath, const char* fshader)
    {
        m_vshaderpath = std::string(vshaderpath);
        m_fshaderpath = std::string(fshader);

        m_program = initShaderscfs(vshaderpath,fshader,m_ErrorLines,m_ErrorMessages);

        return 0;
    }

    inline int LoadProgramFromStrings(const char* vshader, const char* fshader)
    {
        try
        {
            m_program = initShadersFromStrings(vshader,fshader);
        }catch(...)
        {
            return -1;
        }

        return 0;
    }

    inline int LoadProgram(std::string vshaderpath, std::string fshaderpath,std::string gshaderpath,std::string tcshaderpath,std::string teshaderpath)
    {

        return LoadProgram(vshaderpath.c_str(),fshaderpath.c_str(), gshaderpath.c_str(),tcshaderpath.c_str(),teshaderpath.c_str());

    }
    inline int LoadProgram(const char* vshaderpath, const char* fshaderpath,const char* gshaderpath,const char* tcshaderpath,const char* teshaderpath)
    {

        m_vshaderpath = std::string(vshaderpath);
        m_fshaderpath = std::string(fshaderpath);
        m_gshaderpath = std::string(gshaderpath);
        m_teshaderpath = std::string(tcshaderpath);
        m_tcshaderpath = std::string(teshaderpath);

        m_program = initShaders(vshaderpath,fshaderpath,gshaderpath,tcshaderpath,teshaderpath);

        return 0;
    }

    inline void Destroy()
    {

    }


};

#endif // OPENGLPROGRAM_H
