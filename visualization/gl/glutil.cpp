

#include "../../common/defines.h"
#if FF_HAS_VISUAL

#include "glutil.h"
#include "glslportable.h"

#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>

#include <iostream>
#include <fstream>
#include <sstream>
#include "string"
#include "errno.h"
#include <locale>
#include "../../io/ffio.h"
#include "../../util/stringutil.h"

size_t to_narrow(const wchar_t * src, char * dest, size_t dest_len){
  size_t i;
  wchar_t code;

  i = 0;

  while (src[i] != '\0' && i < (dest_len - 1)){
    code = src[i];
    if (code < 128)
      dest[i] = char(code);
    else{
      dest[i] = '?';
      if (code >= 0xD800 && code <= 0xDBFF)
        // lead surrogate, skip the next code unit, which is the trail
        i++;
    }
    i++;
  }

  dest[i] = '\0';

  return i - 1;

}
// UTF-8 and wide strings (UTF-16 where wchar_t has 16 bits, Windows; UTF-32 elsewhere), without std::wstring_convert
// (deprecated since C++17). Invalid bytes become U+FFFD.
std::wstring s2ws(const std::string& str)
{
    std::wstring out;
    out.reserve(str.size());
    size_t i = 0;
    while(i < str.size())
    {
        unsigned char c = (unsigned char)(str[i]);
        char32_t cp = 0xFFFD;
        size_t n = (c < 0x80)? 1 : ((c >> 5) == 0x6)? 2 : ((c >> 4) == 0xE)? 3 : ((c >> 3) == 0x1E)? 4 : 0;
        if(n == 0 || i + n > str.size())
        {
            i += 1;
        }else
        {
            cp = (n == 1)? c : (n == 2)? (c & 0x1F) : (n == 3)? (c & 0x0F) : (c & 0x07);
            bool ok = true;
            for(size_t k = 1; k < n; k++)
            {
                unsigned char cc = (unsigned char)(str[i + k]);
                if((cc >> 6) != 0x2) { ok = false; break; }
                cp = (cp << 6) | (cc & 0x3F);
            }
            if(!ok || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) { cp = 0xFFFD; i += 1; } else { i += n; }
        }
        if(sizeof(wchar_t) == 2 && cp >= 0x10000)
        {
            cp -= 0x10000;
            out.push_back((wchar_t)(0xD800 + (cp >> 10)));
            out.push_back((wchar_t)(0xDC00 + (cp & 0x3FF)));
        }else
        {
            out.push_back((wchar_t)(cp));
        }
    }
    return out;
}

std::string ws2s(const std::wstring& wstr)
{
    std::string out;
    out.reserve(wstr.size());
    for(size_t i = 0; i < wstr.size(); i++)
    {
        char32_t cp = (char32_t)(wstr[i]);
        if(sizeof(wchar_t) == 2 && cp >= 0xD800 && cp <= 0xDBFF && i + 1 < wstr.size() && (char32_t)(wstr[i + 1]) >= 0xDC00 && (char32_t)(wstr[i + 1]) <= 0xDFFF)
        {
            cp = 0x10000 + ((cp - 0xD800) << 10) + ((char32_t)(wstr[i + 1]) - 0xDC00);
            i++;
        }else if(cp >= 0xD800 && cp <= 0xDFFF)
        {
            cp = 0xFFFD;
        }
        if(cp < 0x80) { out.push_back((char)(cp)); }
        else if(cp < 0x800) { out.push_back((char)(0xC0 | (cp >> 6))); out.push_back((char)(0x80 | (cp & 0x3F))); }
        else if(cp < 0x10000) { out.push_back((char)(0xE0 | (cp >> 12))); out.push_back((char)(0x80 | ((cp >> 6) & 0x3F))); out.push_back((char)(0x80 | (cp & 0x3F))); }
        else { out.push_back((char)(0xF0 | (cp >> 18))); out.push_back((char)(0x80 | ((cp >> 12) & 0x3F))); out.push_back((char)(0x80 | ((cp >> 6) & 0x3F))); out.push_back((char)(0x80 | (cp & 0x3F))); }
    }
    return out;
}
char* loadFile(const char *fname, GLint &fSize)
{
    std::string fnamec = std::string(fname);
#ifdef WIN32
    wchar_t sep = (std::filesystem::path::preferred_separator);
    std::string seps = ws2s(std::wstring(1,sep));
    fnamec = string_replace(fnamec,std::string("/"),seps);
#else
    char sep = (std::filesystem::path::preferred_separator);
    std::string seps = std::string(1,sep);
    fnamec = string_replace(fnamec,"/",seps);
#endif

    std::ifstream file (fnamec,std::ios::in|std::ios::binary|std::ios::ate);
    if (file.is_open())
    {
        unsigned int size = (unsigned int)file.tellg();
        fSize = size;
        char *memblock = new char [size];
        file.seekg (0, std::ios::beg);
        file.read (memblock, size);
        file.close();
        FF_DEBUG(std::string("file ") + fnamec + " loaded");
        return memblock;
    }

    FF_ERROR(std::string("Unable to open file ") +fnamec+  "  "  + std::string(strerror(errno)));
    throw 5;
    return NULL;
}

void printShaderInfoLog(GLint shader)
{
    int infoLogLen = 0;
    int charsWritten = 0;
    GLchar *infoLog;

    glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &infoLogLen);

    if (infoLogLen > 1)
    {
        infoLog = new GLchar[infoLogLen];
        glGetShaderInfoLog(shader,infoLogLen, &charsWritten, infoLog);
        FF_ERROR(std::string("Error log for compilation of shader"));
        FF_ERROR(std::string(infoLog));
        FF::cout << "InfoLog:" << std::endl << infoLog << std::endl;
        delete [] infoLog;
    }
}

std::string GetShaderInfoLog(GLint shader)
{
    int infoLogLen = 0;
    int charsWritten = 0;
    GLchar *infoLog;

    glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &infoLogLen);

    if (infoLogLen > 1)
    {
        infoLog = new GLchar[infoLogLen];
        glGetShaderInfoLog(shader,infoLogLen, &charsWritten, infoLog);
        FF_ERROR(std::string("Error log for compilation of shader"));
        FF_ERROR(std::string(infoLog));
        std::string ret = std::string(infoLog);
        FF::cout << "InfoLog:" << std::endl << infoLog << std::endl;
        delete [] infoLog;
        return ret;

    }
    return "unknown error";
}

void printLinkInfoLog(GLint prog)
{
    int infoLogLen = 0;
    int charsWritten = 0;
    GLchar *infoLog;

    glGetProgramiv(prog, GL_INFO_LOG_LENGTH, &infoLogLen);

    if (infoLogLen > 1)
    {
        infoLog = new GLchar[infoLogLen];
        // error check for fail to allocate memory omitted
        glGetProgramInfoLog(prog,infoLogLen, &charsWritten, infoLog);
        FF::cout << "InfoLog:" << std::endl << infoLog << std::endl;
        delete [] infoLog;
    }
}

size_t str_length(const char* myStrChar)
{
    size_t count = 0;
    for (; myStrChar[count] != 0; count++)
        /* Do nothing */;
    return count;
}

shaders_t loadShaderscfs(const char * vert_path, const char * frag_path, std::vector<int> &el, std::vector<std::string> &em) {
    GLuint f, v,g,tc,te;

    char *gs,*tcs,*tes;

    v = glCreateShader(GL_VERTEX_SHADER);
    f = glCreateShader(GL_FRAGMENT_SHADER);
    // load shaders & get length of each
    GLint vlen;
    const char *vs = loadFile(vert_path,vlen);
    std::string fss = std::string(frag_path);
    const char *fs = fss.c_str();


    GLint flen =str_length(fs);

    const char * vv = vs;
    const char * ff = fs;

    FF::cout << "compile shader " << vlen << vv << std::endl;
    FF::cout << "compile shader2 " << flen <<  ff  << std::endl;

    glShaderSource(v, 1, &vv,&vlen);
    glShaderSource(f, 1, &ff,&flen);

    GLint compiled;

    glCompileShader(v);
    glGetShaderiv(v, GL_COMPILE_STATUS, &compiled);
    if (!compiled)
    {
        FF::cout << "Vertex shader not compiled." <<std::endl;
        FF_ERROR("Vertex shader not compiled.");

        printShaderInfoLog(v);
        throw 4;
    }

    glCompileShader(f);
    glGetShaderiv(f, GL_COMPILE_STATUS, &compiled);
    if (!compiled)
    {
        FF::cout << "Fragment shader not compiled." <<std::endl;
        FF_ERROR("Fragment shader not compiled.");
        std::string ferror = GetShaderInfoLog(f);

        //split ferror into line number and error messages

        el.push_back(-1);
        em.push_back(ferror);

        throw 2;
    }
    shaders_t out; out.vertex = v; out.fragment = f;

    delete [] vs; // dont forget to free allocated memory

    return out;
}

shaders_t loadShaders(const char * vert_path, const char * frag_path) {
    GLuint f, v,g,tc,te;

    char *vs,*fs,gs,tcs,tes;

    v = glCreateShader(GL_VERTEX_SHADER);
    f = glCreateShader(GL_FRAGMENT_SHADER);
    // load shaders & get length of each
    GLint vlen;
    GLint flen;
    vs = loadFile(vert_path,vlen);
    fs = loadFile(frag_path,flen);

    const char * vv = vs;
    const char * ff = fs;

    glShaderSource(v, 1, &vv,&vlen);
    glShaderSource(f, 1, &ff,&flen);

    GLint compiled;

    glCompileShader(v);
    glGetShaderiv(v, GL_COMPILE_STATUS, &compiled);
    if (!compiled)
    {
        FF_ERROR("Vertex shader not compiled.");

        printShaderInfoLog(v);
        throw 4;
    }

    glCompileShader(f);
    glGetShaderiv(f, GL_COMPILE_STATUS, &compiled);
    if (!compiled)
    {
        FF_ERROR("Fragment shader not compiled.");
        printShaderInfoLog(f);

        throw 2;
    }
    shaders_t out; out.vertex = v; out.fragment = f;

    delete [] vs; // dont forget to free allocated memory
    delete [] fs; // we allocated this in the loadFile function...

    return out;
}


#if defined(__APPLE__)
//macOS has GLSL 4.10 at most: shaders written for 4.x are compiled as 4.10 core, without the extensions it lacks
static std::string FHPortableShader(const char * src)
{
    return fhglsl::PortableShaderSource(src,2,fhglsl::Dialect::MacOS);
}
#endif

#if defined(__EMSCRIPTEN__)
namespace
{
PFNGLSHADERSOURCEPROC g_DriverShaderSource = nullptr;
PFNGLLINKPROGRAMPROC g_DriverLinkProgram = nullptr;
std::mutex g_UniformInitsMutex;
std::map<GLuint,std::vector<fhglsl::UniformInit>> g_UniformInits;

void APIENTRY PortableShaderSource(GLuint shader, GLsizei count, const GLchar * const * string, const GLint * length)
{
    std::string src;
    for(GLsizei i = 0; i < count; i++)
    {
        if(string[i] == nullptr) continue;
        src.append(string[i],(length != nullptr && length[i] >= 0)? (size_t)(length[i]) : std::strlen(string[i]));
    }
    GLint type = 0;
    glGetShaderiv(shader,GL_SHADER_TYPE,&type);
    int stage = type == GL_VERTEX_SHADER? 0 : type == GL_FRAGMENT_SHADER? 1 : 2;
    std::vector<fhglsl::UniformInit> inits;
    std::string out = fhglsl::PortableShaderSource(src,stage,fhglsl::Target(),&inits);
    {
        std::lock_guard<std::mutex> l(g_UniformInitsMutex);
        g_UniformInits[shader] = inits;
    }
    const GLchar * p = out.c_str();
    g_DriverShaderSource(shader,1,&p,nullptr);
}

// the values that uniforms had in the shader (uniform float a = 1.0;), set once the program is linked
void APIENTRY PortableLinkProgram(GLuint program)
{
    g_DriverLinkProgram(program);
    GLint ok = 0;
    glGetProgramiv(program,GL_LINK_STATUS,&ok);
    if(!ok) return;
    GLuint shaders[8];
    GLsizei n = 0;
    glGetAttachedShaders(program,8,&n,shaders);
    std::vector<fhglsl::UniformInit> inits;
    {
        std::lock_guard<std::mutex> l(g_UniformInitsMutex);
        for(GLsizei i = 0; i < n; i++)
        {
            auto it = g_UniformInits.find(shaders[i]);
            if(it != g_UniformInits.end()) inits.insert(inits.end(),it->second.begin(),it->second.end());
        }
    }
    if(inits.empty()) return;
    GLint current = 0;
    glGetIntegerv(GL_CURRENT_PROGRAM,&current);
    glUseProgram(program);
    for(const fhglsl::UniformInit & u : inits)
    {
        GLint loc = glGetUniformLocation(program,u.name.c_str());
        if(loc < 0) continue;
        //(the numbers of the value: 1.0, vec3(1.0, 0.5, 0.0), true)
        std::vector<float> v;
        std::string t = u.value;
        size_t open = t.find('(');
        if(open != std::string::npos) t = t.substr(open + 1,t.rfind(')') - open - 1);
        std::istringstream ts(t);
        std::string part;
        while(std::getline(ts,part,','))
        {
            part.erase(0,part.find_first_not_of(" \t"));
            v.push_back(part.rfind("true",0) == 0? 1.0f : part.rfind("false",0) == 0? 0.0f : std::strtof(part.c_str(),nullptr));
        }
        if(v.empty()) continue;
        if(u.type == "float") glUniform1f(loc,v[0]);
        else if(u.type == "int" || u.type == "bool" || u.type == "uint") glUniform1i(loc,(GLint)(v[0]));
        else if(u.type.size() == 4 && u.type.rfind("vec",0) == 0)
        {
            size_t k = (size_t)(u.type[3] - '0');
            v.resize(k,v.size() == 1? v[0] : 0.0f);
            if(k == 2) glUniform2fv(loc,1,v.data()); else if(k == 3) glUniform3fv(loc,1,v.data()); else glUniform4fv(loc,1,v.data());
        }else if(u.type.size() == 5 && u.type.rfind("ivec",0) == 0)
        {
            size_t k = (size_t)(u.type[4] - '0');
            std::vector<GLint> iv;
            for(float x : v) iv.push_back((GLint)(x));
            iv.resize(k,iv.size() == 1? iv[0] : 0);
            if(k == 2) glUniform2iv(loc,1,iv.data()); else if(k == 3) glUniform3iv(loc,1,iv.data()); else glUniform4iv(loc,1,iv.data());
        }
    }
    glUseProgram((GLuint)(current));
}
} // namespace

void InstallPortableShaders()
{
    //(again after every load of glad, which puts the functions of the driver back)
    if(glad_glShaderSource == nullptr || glad_glShaderSource == PortableShaderSource) return;
    g_DriverShaderSource = glad_glShaderSource;
    g_DriverLinkProgram = glad_glLinkProgram;
    glad_glShaderSource = PortableShaderSource;
    glad_glLinkProgram = PortableLinkProgram;
}
#else
void InstallPortableShaders()
{
}
#endif

shaders_t loadShadersFromStrings(const char * vert_path, const char * frag_path) {
#if defined(__APPLE__)
    std::string fh_pv = FHPortableShader(vert_path);
    std::string fh_pf = FHPortableShader(frag_path);
    vert_path = fh_pv.c_str();
    frag_path = fh_pf.c_str();
#endif
    GLuint f, v,g,tc,te;


    v = glCreateShader(GL_VERTEX_SHADER);
    f = glCreateShader(GL_FRAGMENT_SHADER);
    // load shaders & get length of each
    GLint vlen = strlen(vert_path);
    GLint flen = strlen(frag_path);

    std::string qvs = std::string(vert_path);
    std::string qfs = std::string(frag_path);

    glShaderSource(v, 1, &vert_path,&vlen);
    glShaderSource(f, 1, &frag_path,&flen);

    GLint compiled;

    glCompileShader(v);
    glGetShaderiv(v, GL_COMPILE_STATUS, &compiled);
    if (!compiled)
    {
        FF_ERROR("Vertex shader not compiled.");

        printShaderInfoLog(v);
        throw 4;
    }

    glCompileShader(f);
    glGetShaderiv(f, GL_COMPILE_STATUS, &compiled);
    if (!compiled)
    {
        FF_ERROR("Fragment shader not compiled.");
        printShaderInfoLog(f);

        throw 2;
    }
    shaders_t out; out.vertex = v; out.fragment = f;

    return out;
}


shaders_t loadShaders(const char * vert_path, const char * frag_path, const char * geom_path, const char * tc_path, const char * te_path) {
    GLuint f, v,g,tc,te;

    char *vs,*fs,*gs,*tcs,*tes;

    v = glCreateShader(GL_VERTEX_SHADER);
    f = glCreateShader(GL_FRAGMENT_SHADER);
    g = glCreateShader(GL_GEOMETRY_SHADER);
    tc = glCreateShader(GL_TESS_CONTROL_SHADER);
    te = glCreateShader(GL_TESS_EVALUATION_SHADER);

    // load shaders & get length of each
    GLint vlen;
    GLint flen;
    GLint glen;
    GLint tclen;
    GLint telen;
    vs = loadFile(vert_path,vlen);
    fs = loadFile(frag_path,flen);
    gs = loadFile(geom_path,glen);
    tcs = loadFile(tc_path,tclen);
    tes = loadFile(te_path,telen);

    const char * vv = vs;
    const char * ff = fs;
    const char * gg = gs;
    const char * tctc = tcs;
    const char * tete = tes;

    glShaderSource(v, 1, &vv,&vlen);
    glShaderSource(f, 1, &ff,&flen);
    glShaderSource(g, 1, &gg,&glen);
    glShaderSource(tc, 1, &tctc,&tclen);
    glShaderSource(te, 1, &tete,&telen);

    GLint compiled;

    glCompileShader(v);
    glGetShaderiv(v, GL_COMPILE_STATUS, &compiled);
    if (!compiled)
    {
        FF_ERROR("Vertex shader not compiled.");

        printShaderInfoLog(v);
        throw 4;
    }

    glCompileShader(f);
    glGetShaderiv(f, GL_COMPILE_STATUS, &compiled);
    if (!compiled)
    {
        FF_ERROR("Fragment shader not compiled.");
        printShaderInfoLog(f);

        throw 2;
    }

    glCompileShader(g);
    glGetShaderiv(g, GL_COMPILE_STATUS, &compiled);
    if (!compiled)
    {
        FF_ERROR("Geometry shader not compiled.");
        printShaderInfoLog(g);

        throw 2;
    }

    glCompileShader(tc);
    glGetShaderiv(tc, GL_COMPILE_STATUS, &compiled);
    if (!compiled)
    {
        FF_ERROR("Tesselation Control shader not compiled.");
        printShaderInfoLog(tc);

        throw 2;
    }

    glCompileShader(te);
    glGetShaderiv(te, GL_COMPILE_STATUS, &compiled);
    if (!compiled)
    {
        FF_ERROR("Tesselation Evaulation shader not compiled.");
        printShaderInfoLog(te);

        throw 2;
    }
    shaders_t out; out.vertex = v; out.fragment = f; out.geometry = g; out.tc = tc; out.te = te;

    delete [] vs; // dont forget to free allocated memory
    delete [] fs; // we allocated this in the loadFile function...
    delete [] gs;
    delete [] tcs;
    delete [] tes;

    return out;
}
void attachAndLinkProgramtess( GLuint program, shaders_t shaders) {
    glAttachShader(program, shaders.vertex);
    glAttachShader(program, shaders.tc);
    glAttachShader(program, shaders.te);
    glAttachShader(program, shaders.geometry);
    glAttachShader(program, shaders.fragment);

    glLinkProgram(program);
    GLint linked;
    glGetProgramiv(program,GL_LINK_STATUS, &linked);
    if (!linked)
    {
        FF_ERROR("Program did not link.");

        printLinkInfoLog(program);
        throw 3;
    }
}

void attachAndLinkProgram( GLuint program, shaders_t shaders) {
    glAttachShader(program, shaders.vertex);
    glAttachShader(program, shaders.fragment);

    glLinkProgram(program);
    GLint linked;
    glGetProgramiv(program,GL_LINK_STATUS, &linked);
    if (!linked)
    {
        FF_ERROR("Program did not link.");

        printLinkInfoLog(program);
        throw 3;
    }
}

GLuint initShadersFromStrings(const char* vshaderpath, const char* fshaderpath)
{
    FF_DEBUG("Compiling shaders");
    shaders_t shaders = loadShadersFromStrings(vshaderpath, fshaderpath);
    GLuint shader_program = glCreateProgram();
    attachAndLinkProgram(shader_program, shaders);
    return shader_program;
}

GLuint initShaders(const char* vshaderpath, const char* fshaderpath)
{
    shaders_t shaders = loadShaders(vshaderpath, fshaderpath);
    GLuint shader_program = glCreateProgram();
    attachAndLinkProgram(shader_program, shaders);
    return shader_program;
}

GLuint initShaderscfs(const char* vshaderpath, const char* fshaderpath, std::vector<int> &el, std::vector<std::string> &em)
{
    shaders_t shaders = loadShaderscfs(vshaderpath, fshaderpath,el,em);
    GLuint shader_program = glCreateProgram();
    attachAndLinkProgram(shader_program, shaders);
    return shader_program;
}
GLuint initShaders(const char* vshaderpath, const char* fshaderpath, const char* gshaderpath, const char* tcshaderpath, const char* teshaderpath)
{
    shaders_t shaders = loadShaders(vshaderpath, fshaderpath,gshaderpath,tcshaderpath,teshaderpath);

    GLuint shader_program = glCreateProgram();
    attachAndLinkProgramtess(shader_program, shaders);
    return shader_program;
}

GLuint createTexture2D(int width, int height, void* const data,int component, int datatype, int format)
{
    GLuint ret_val = 0;
    glGenTextures(1,&ret_val);
    glBindTexture(GL_TEXTURE_2D,ret_val);
    glTexImage2D(GL_TEXTURE_2D,0,format,width,height,0,component,datatype,data);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    //glGenerateMipmap(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D,0);
    return ret_val;
}

GLuint createTexture2DLinear(int width, int height, void* data,int component, int datatype, int format)
{
    GLuint ret_val = 0;
    glGenTextures(1,&ret_val);
    glBindTexture(GL_TEXTURE_2D,ret_val);
    glTexImage2D(GL_TEXTURE_2D,0,format,width,height,0,component,datatype,data);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    //glGenerateMipmap(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D,0);
    return ret_val;
}

GLuint createBuffer(int size, const int* data, GLenum usage)
{
    GLuint ret_val = 0;
    glGenBuffers(1,&ret_val);
    glBindBuffer(GL_ARRAY_BUFFER,ret_val);
    glBufferData(GL_ARRAY_BUFFER,size*sizeof(int),data,usage);
    glBindBuffer(GL_ARRAY_BUFFER,0);
    return ret_val;
}


GLuint createBuffer(int size, const float* data, GLenum usage)
{
    GLuint ret_val = 0;
    glGenBuffers(1,&ret_val);
    glBindBuffer(GL_ARRAY_BUFFER,ret_val);
    glBufferData(GL_ARRAY_BUFFER,size*sizeof(float),data,usage);
    glBindBuffer(GL_ARRAY_BUFFER,0);
    return ret_val;
}

#endif
