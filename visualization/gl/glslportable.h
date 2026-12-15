#ifndef GLSLPORTABLE_H
#define GLSLPORTABLE_H

/*
 * The shaders of the program are written for desktop OpenGL (#version 330 core to 430). Where the GPU speaks another
 * dialect they are rewritten as they are handed to the driver, so that the code that makes them stays as it is:
 *
 *  - macOS: GLSL 4.10 at most: 4.x shaders are compiled as 4.10 core, without the extensions it lacks
 *  - the browser (WebGL 2, Emscripten): GLSL ES 3.00: the version, default precisions, no binding or location of
 *    uniforms, no noperspective, double as float, the functions of old GLSL (texture2D, gl_FragColor, attribute,
 *    varying) as those of GLSL ES 3.00
 *
 * PortableShaderSource(src, stage) does it for one shader (stage: GL_VERTEX_SHADER or GL_FRAGMENT_SHADER); with
 * InstallPortableShaders() after glad is loaded, every glShaderSource of the program goes through it (the function
 * pointer of glad is replaced: no call has to change). Geometry, tessellation and compute shaders are left as they
 * are: WebGL 2 has none, and the code that uses them checks whether they compiled.
 */

#include <regex>
#include <sstream>
#include <string>
#include <vector>

namespace fhglsl
{

enum class Dialect { Desktop, MacOS, WebGL2 };

inline Dialect Target()
{
#if defined(__EMSCRIPTEN__)
    return Dialect::WebGL2;
#elif defined(__APPLE__)
    return Dialect::MacOS;
#else
    return Dialect::Desktop;
#endif
}

// a uniform with a value in the shader (uniform float a = 1.0;): GLSL ES has none, the value is set after the link
struct UniformInit
{
    std::string type, name, value;
};

// stage: 0 vertex, 1 fragment, 2 other (geometry, tessellation, compute)
inline std::string PortableShaderSource(const std::string & src, int stage, Dialect d = Target(), std::vector<UniformInit> * inits = nullptr)
{
    if(d == Dialect::Desktop) return src;
    std::istringstream in(src);
    std::string line, head, body;
    bool seen_version = false;
    int version = 110;
    while(std::getline(in,line))
    {
        std::string t = line.substr(std::min(line.size(),line.find_first_not_of(" \t") == std::string::npos? line.size() : line.find_first_not_of(" \t")));
        if(t.rfind("#version",0) == 0)
        {
            seen_version = true;
            std::istringstream v(t.substr(8));
            v >> version;
            continue;
        }
        if(t.rfind("#extension",0) == 0)
        {
            // the extensions of desktop GLSL: those of 4.x are part of the 4.10 of macOS where it has them; none in ES
            if(d == Dialect::WebGL2 || t.find("GL_ARB_explicit_uniform_location") != std::string::npos || t.find("GL_ARB_separate_shader_objects") != std::string::npos) continue;
            head += line + "\n";
            continue;
        }
        body += line + "\n";
    }
    if(d == Dialect::MacOS)
    {
        std::string v = !seen_version? "" : version >= 400? "#version 410 core\n" : "#version " + std::to_string(version) + (version >= 150? " core\n" : "\n");
        return v + head + body;
    }
    if(stage == 2) return src;

    //GLSL ES 3.00
    std::string s = body;
    auto re = [&s](const char * pattern, const char * with) { s = std::regex_replace(s,std::regex(pattern),with); };
    // the binding and location of uniforms and blocks are set by the code instead; locations of inputs and outputs stay
    re(R"(layout\s*\(\s*(binding|location)\s*=\s*\d+\s*\)\s*uniform)","uniform");
    re(R"(,\s*binding\s*=\s*\d+)","");
    re(R"(binding\s*=\s*\d+\s*,)","");
    re(R"(\bnoperspective\b)","");
    re(R"(\bprecise\b)","");
    // blocks of inputs and outputs: single variables, named after the block, which is what the stages match on
    {
        std::regex block(R"((?:layout\s*\([^)]*\)\s*)?\b(in|out)\s+(\w+)\s*\{([^}]*)\}\s*(\w*)\s*;)");
        std::smatch m;
        std::string rest = s, done;
        while(std::regex_search(rest,m,block))
        {
            std::string dir = m[1], name = m[2], members = m[3], inst = m[4];
            std::string flat;
            std::istringstream ms(members);
            std::string decl;
            std::vector<std::string> renamed;
            while(std::getline(ms,decl,';'))
            {
                std::smatch dm;
                if(!std::regex_search(decl,dm,std::regex(R"(^\s*((?:(?:flat|smooth|centroid|highp|mediump|lowp)\s+)*)(\w+)\s+(\w+)\s*(\[[^\]]*\])?\s*$)"))) continue;
                std::string member = dm[3];
                std::string var = inst.empty()? member : name + "_" + member;
                flat += std::string(dm[1]) + dir + " " + std::string(dm[2]) + " " + var + std::string(dm[4]) + ";\n";
                if(!inst.empty()) renamed.push_back(member);
            }
            done += std::string(m.prefix()) + flat;
            rest = m.suffix();
            for(const std::string & member : renamed)
            {
                rest = std::regex_replace(rest,std::regex("\\b" + inst + "\\s*\\.\\s*" + member + "\\b"),name + "_" + member);
            }
        }
        s = done + rest;
    }
    // the values of uniforms: taken out, and given to the caller
    {
        std::regex ui(R"(\buniform\s+((?:(?:highp|mediump|lowp)\s+)?)(\w+)\s+(\w+)\s*=\s*([^;]+);)");
        std::smatch m;
        std::string rest = s, done;
        while(std::regex_search(rest,m,ui))
        {
            if(inits) inits->push_back({m[2],m[3],m[4]});
            done += std::string(m.prefix()) + "uniform " + std::string(m[1]) + std::string(m[2]) + " " + std::string(m[3]) + ";";
            rest = m.suffix();
        }
        s = done + rest;
    }
    // double precision: float, the most a browser has
    re(R"(\bdmat([234])\b)","mat$1");
    re(R"(\bdvec([234])\b)","vec$1");
    re(R"(\bdouble\b)","float");
    re(R"((\d)(lf|LF)\b)","$1");
    // the GLSL of before 1.30
    re(R"(\btexture2D\s*\()","texture(");
    re(R"(\btexture3D\s*\()","texture(");
    re(R"(\btextureCube\s*\()","texture(");
    re(R"(\btexture2DLod\s*\()","textureLod(");
    std::string outs;
    if(stage == 0)
    {
        re(R"(\battribute\b)","in");
        re(R"(\bvarying\b)","out");
    }else
    {
        re(R"(\bvarying\b)","in");
        // gl_FragColor and gl_FragData[0] become the output of the shader: its own if it declares one (NanoVG has
        // out vec4 outColor, and gl_FragColor in a branch of the preprocessor that is not compiled: a second output
        // would need explicit locations in GLSL ES), else fh_FragColor
        std::smatch own;
        const bool has_own = std::regex_search(s,own,std::regex(R"(\bout\s+(?:(?:lowp|mediump|highp)\s+)?vec4\s+(\w+)\s*;)"));
        const std::string color = has_own? own[1].str() : std::string("fh_FragColor");
        const bool uses = std::regex_search(s,std::regex(R"(\bgl_FragColor\b|\bgl_FragData\s*\[\s*0\s*\])"));
        if(uses)
        {
            re(R"(\bgl_FragColor\b)",color.c_str());
            re(R"(\bgl_FragData\s*\[\s*0\s*\])",color.c_str());
            if(!has_own) outs = "out vec4 fh_FragColor;\n";
        }
    }
    // a precision for everything that has one: what desktop GLSL does by default
    const char * precision =
        "precision highp float;\nprecision highp int;\nprecision highp sampler2D;\nprecision highp sampler3D;\n"
        "precision highp samplerCube;\nprecision highp sampler2DArray;\nprecision highp isampler2D;\nprecision highp usampler2D;\n"
        "precision highp sampler2DShadow;\n";
    return std::string("#version 300 es\n") + precision + outs + s;
}

} // namespace fhglsl

#endif // GLSLPORTABLE_H
