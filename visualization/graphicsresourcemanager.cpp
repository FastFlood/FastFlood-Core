#include "../common/defines.h"

#if FF_HAS_VISUAL

#include "graphicsresourcemanager.h"
#include "../util/vectorutil.h"

//rendering context must be on current thread
std::shared_ptr<GLShader> GraphicsResourceManager::GetShaderFromStrings(std::string fs, std::string vs, bool do_cache, std::string name )
{
    //if(vector_contains(m_ShaderCacheListNames,name))
    {
        for(int i = 0; i < m_ShaderCacheListNames.size(); i++)
        {
            if(m_ShaderCacheListNames[i] == name)
            {
                return m_ShaderCacheList[i];
            }
        }
    }

    GLShader * s = new GLShader();
    s->LoadProgramFromStrings(vs.c_str(),fs.c_str());


    std::shared_ptr<GLShader> shader = std::shared_ptr<GLShader>(s,[this](GLShader *s){

        //add to clean up list of the resource manager
        this->m_ShaderDestroyList.push_back(s);
    });

    m_ShaderCacheList.push_back(shader);
    m_ShaderCacheListNames.push_back(name);
    return shader;
}
//rendering context must be on current thread
std::shared_ptr<GLShader> GraphicsResourceManager::GetShaderFromFiles(std::string fs, std::string vs, bool do_cache, std::string name )
{
    //if(vector_contains(m_ShaderCacheListNames,name))
    {
        for(int i = 0; i < m_ShaderCacheListNames.size(); i++)
        {
            if(m_ShaderCacheListNames[i] == name)
            {
                return m_ShaderCacheList[i];
            }
        }
    }

    GLShader * s = new GLShader();
    s->LoadProgramcfs(vs.c_str(),fs.c_str());

    std::shared_ptr<GLShader> shader = std::shared_ptr<GLShader>(s,[this](GLShader *s){

        //add to clean up list of the resource manager
        this->m_ShaderDestroyList.push_back(s);
    });

    m_ShaderCacheList.push_back(shader);
    m_ShaderCacheListNames.push_back(name);
    return shader;


}

std::shared_ptr<GLTexture>  GraphicsResourceManager::GetRGBA8inearTexture(int width, int height, float value, bool rendertarget, bool add )
{
    GLTexture * _T = new GLTexture();

    _T->Create2DRGBA8Linear(width,height,rendertarget);

    std::shared_ptr<GLTexture> texture = std::shared_ptr<GLTexture>(_T,[this,add](GLTexture *s){

            if(add)
        {

        //add to clean up list of the resource manager
        this->m_TextureDestroyList.push_back(s);
        }
    });
    return texture;
}

std::shared_ptr<GLTexture>  GraphicsResourceManager::GetMCLGLLinearTexture(int width, int height, float value, bool rendertarget, bool add )
{
    GLTexture * _T = new GLTexture();

    _T->Create2DRF32Linear(width,height,value,rendertarget);

    std::shared_ptr<GLTexture> texture = std::shared_ptr<GLTexture>(_T,[this,add](GLTexture *s){

            if(add)
        {

        //add to clean up list of the resource manager
        this->m_TextureDestroyList.push_back(s);
        }
    });
    return texture;
}

std::shared_ptr<GLTexture>  GraphicsResourceManager::GetMCLGLLinearTexture(int width, int height, float * data, bool rendertarget, bool add)
{
    GLTexture * _T = new GLTexture();

    _T->Create2DRF32Linear(width,height,0.0,rendertarget);
    _T->FillData2DRF32(data);

    std::shared_ptr<GLTexture> texture = std::shared_ptr<GLTexture>(_T,[this,add](GLTexture *s){
    if(add)
    {

        //add to clean up list of the resource manager
        this->m_TextureDestroyList.push_back(s);
    }
    });
    return texture;

}
//rendering context must be on current thread
std::shared_ptr<GLTexture> GraphicsResourceManager::GetTextureR32FromMap(GeoMapf &m)
{
    GLTexture * _T = new GLTexture();
    _T->Create2DFromMap(&(m.data));
    std::shared_ptr<GLTexture> texture = std::shared_ptr<GLTexture>(_T,[this](GLTexture *s){

        //add to clean up list of the resource manager
        this->m_TextureDestroyList.push_back(s);
    });
    return texture;

}
//rendering context must be on current thread
std::shared_ptr<GLTexture> GraphicsResourceManager::GetTextureR32FromMap(std::shared_ptr<GeoMapf>m)
{
    GLTexture * _T = new GLTexture();
    _T->Create2DFromMap(&(m->data));
    std::shared_ptr<GLTexture> texture = std::shared_ptr<GLTexture>(_T,[this](GLTexture *s){

        //add to clean up list of the resource manager
        this->m_TextureDestroyList.push_back(s);
    });
    return texture;

}

//rendering context must be on current thread
std::shared_ptr<GLTexture> GraphicsResourceManager::GetTextureR32FromMap(GeoMapf *m)
{
    GLTexture * _T = new GLTexture();
    _T->Create2DFromMap(&(m->data));
    std::shared_ptr<GLTexture> texture = std::shared_ptr<GLTexture>(_T,[this](GLTexture *s){

        //add to clean up list of the resource manager
        this->m_TextureDestroyList.push_back(s);
    });
    return texture;

}
//rendering context must be on current thread
std::shared_ptr<GLTexture> GraphicsResourceManager::GetTextureR32FromSize(unsigned int rows, unsigned int cols, double value)
{
    GLTexture * _T = new GLTexture();

    _T->Create2DRF32Linear(cols,rows,0.0,false);

    if(value!= 0)
    {
        float * ptr = (float*)malloc(sizeof(float) * rows*cols);
        for(int i = 0; i < rows*cols; i++)
        {
            ptr[i] = value;
        }
        _T->FillData2DRF32(ptr);
        delete ptr;
    }

    std::shared_ptr<GLTexture> texture = std::shared_ptr<GLTexture>(_T,[this](GLTexture *s){

        //add to clean up list of the resource manager
        this->m_TextureDestroyList.push_back(s);
    });
    return texture;

}

//rendering context must be on current thread
std::shared_ptr<GLTexture> GraphicsResourceManager::GetTextureRGBA8FromImage(std::shared_ptr<Image> im)
{
    GLTexture * t = new GLTexture();

    t->CreateFromImage(im);

    return std::shared_ptr<GLTexture>(t,[this](GLTexture*s)
    {
        //add to clean up list of the resource manager
        this->m_TextureDestroyList.push_back(s);

    });
}

//rendering context must be on current thread
std::shared_ptr<GLTexture> GraphicsResourceManager::GetTextureRGBA8FromFile(std::string file)
{
    std::shared_ptr<Image> im = std::shared_ptr<Image>(new Image(file));
    return GetTextureRGBA8FromImage(im);
}


//rendering context must be on current thread
/*std::shared_ptr<GLTexture> GraphicsResourceManager::GetTextureR32FromFile(std::string file)
{


}

*/

#endif
