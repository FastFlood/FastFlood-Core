#ifndef GRAPHICSRESOURCEMANAGER_H
#define GRAPHICSRESOURCEMANAGER_H

#include "../common/defines.h"

#if FF_HAS_VISUAL

#include "gl/gltexture.h"
#include "gl/glshader.h"
#include "../geospatial/map/map.h"
#include "../external/nanogui/nanogui.h"
#include "gl/glgeometry.h"


inline const char *SHADER_COPYSIMPLE_VS = R""""(
#version 430

layout(location = 0) in vec3 pos;
layout(location = 1) in vec2 texin;

uniform mat4 matrix;

out vec2 texcoord;

void main() {
    texcoord = texin;
    gl_Position = matrix * vec4(pos,1.0);
}
)"""";

inline const char *SHADER_COPYSIMPLE_FS = R""""(
#version 430

uniform sampler2D tex;
in vec2 texcoord;

out vec4 fragColor;

void main()
{
    fragColor = texture(tex,texcoord);
}
)"""";

static const float g_unitmatrix[16] = {
    1.0f, 0.0f, 0.0f, 0.0f,
    0.0f, 1.0f, 0.0f, 0.0f,
    0.0f, 0.0f, 1.0f, 0.0f,
    0.0f, 0.0f, 0.0f, 1.0f};


//class is not threadsafe, can only be called sequentially, from threads which have gl context currently set
class GraphicsResourceManager{

private:

    std::vector<GLShader*> m_ShaderDestroyList;
    std::vector<GLTexture*> m_TextureDestroyList;
    std::vector<GLGeometry*> m_GeometryDestroyList;
    //cache shaders
    std::vector<std::string> m_ShaderCacheListNames;
    std::vector<std::shared_ptr<GLShader>> m_ShaderCacheList;
    std::vector<std::shared_ptr<GLTexture>> m_TextureCacheList;

    NVGcontext *m_ctx = nullptr;

    std::shared_ptr<GLGeometry> m_Quad;

public:

    //rendering context must be on current thread
    std::shared_ptr<GLShader> GetShaderFromStrings(std::string fs, std::string vs, bool save_cache = false, std::string name = "");
    //rendering context must be on current thread
    std::shared_ptr<GLShader> GetShaderFromFiles(std::string fs, std::string vs, bool save_cache = false, std::string name = "");
    //rendering context must be on current thread
    std::shared_ptr<GLTexture> GetTextureR32FromFile(std::string file);
    //rendering context must be on current thread
    std::shared_ptr<GLTexture> GetTextureR32FromMap(GeoMapf *m);
    //rendering context must be on current thread
    std::shared_ptr<GLTexture> GetTextureR32FromMap(GeoMapf &m);
    std::shared_ptr<GLTexture> GetTextureR32FromMap(std::shared_ptr<GeoMapf>m);
    //rendering context must be on current thread
    std::shared_ptr<GLTexture> GetTextureR32FromSize(unsigned int rows, unsigned int cols, double value = 0);
    //rendering context must be on current thread
    std::shared_ptr<GLTexture> GetTextureRGBA8FromFile(std::string file);
    std::shared_ptr<GLTexture> GetTextureRGBA8FromImage(std::shared_ptr<Image> im);

    std::shared_ptr<GLTexture>  GetRGBA8inearTexture(int width, int height, float value = 0.0, bool rendertarget = false, bool add = false );

    std::shared_ptr<GLTexture>  GetMCLGLLinearTexture(int width, int height, float value = 0.0, bool rendertarget = false, bool add = false );

    std::shared_ptr<GLTexture>  GetMCLGLLinearTexture(int width, int height, float * data, bool rendertarget = false, bool add = false );

    //rendering context must be on current thread
    inline std::shared_ptr<GLShader> GetCopyShader()
    {
        return GetShaderFromStrings(SHADER_COPYSIMPLE_FS,SHADER_COPYSIMPLE_VS,true,"SHADER_RESERVED_COPYSIMPLE");
    }

    inline std::shared_ptr<GLGeometry> GetGeometry()
    {
       std::shared_ptr<GLGeometry> ret;
       {
           ret = std::shared_ptr<GLGeometry>(new GLGeometry(),[this](GLGeometry*s)
           {
                this->m_GeometryDestroyList.push_back(s);
           });
       }
        return ret;
    }

    inline std::shared_ptr<GLGeometry> GetUnitQuad()
    {
       if(!m_Quad)
       {
           m_Quad = std::shared_ptr<GLGeometry>(new GLGeometry(),[this](GLGeometry*s)
           {
                this->m_GeometryDestroyList.push_back(s);
           });

           m_Quad->CreateUnitQuad();
       }
        return m_Quad;
    }
    inline void SetNVGContext(NVGcontext *ctx)
    {
        m_ctx = ctx;
    }
    inline NVGcontext * GetNVGContext()
    {
        return m_ctx;
    }
    //function to clear all objects waiting to be deleted
    inline void Process()
    {
        for(int i = m_ShaderDestroyList.size()-1; i > -1 ; i--)
        {
            m_ShaderDestroyList[i]->Destroy();
        }
        for(int i = m_TextureDestroyList.size()-1; i > -1 ; i--)
        {
            m_TextureDestroyList[i]->Destroy();
        }
        m_ShaderDestroyList.clear();
        m_TextureDestroyList.clear();
    }

    //function to clear all managed objects, including cache
    //rendering context must be on current thread
    //if objects are still used this can be dangerous, normally
    //they should be cleared when all shared_ptr instances go out of scope
    inline void Clear()
    {

        m_Quad = nullptr;


    }


};

#endif

#endif // GRAPHICSRESOURCEMANAGER_H
