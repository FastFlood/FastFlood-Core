// The shaders of the program rewritten for WebGL 2 and macOS (visualization/gl/glslportable.h): the version and the
// precisions, blocks of inputs and outputs as single variables (the same names in both stages), the values of uniforms
// taken out for the code to set, double as float, the GLSL of before 1.30. And the shaders of the map, as the
// browser gets them, have nothing left that GLSL ES 3.00 refuses.

#include <gtest/gtest.h>
#include <regex>
#include <string>
#include <vector>
#include "visualization/gl/glslportable.h"
#include "visualization/shaders/maprastershaders.h"
#include "visualization/shaders/mapvectorshaders.h"
#include "visualization/shaders/utilshaders.h"

using fhglsl::Dialect;
using fhglsl::PortableShaderSource;

namespace
{
bool Has(const std::string & s, const char * pattern) { return std::regex_search(s,std::regex(pattern)); }
}

TEST(GLSLPortable, DesktopIsUnchanged)
{
    const char * src = "#version 430\nlayout(binding = 0) uniform sampler2D t;\nvoid main(){}\n";
    EXPECT_EQ(PortableShaderSource(src,1,Dialect::Desktop),src);
}

TEST(GLSLPortable, VertexAndFragmentForWebGL2)
{
    std::string vs = PortableShaderSource(
        "#version 400\n#extension GL_ARB_separate_shader_objects : enable\n"
        "layout(location = 0) in vec3 pos;\nuniform double scale;\nuniform int is_legend = 1;\n"
        "out VS_OUT { flat vec4 color; vec2 uv; } vs_out;\n"
        "void main() { vs_out.color = vec4(1.0); vs_out.uv = pos.xy; gl_Position = vec4(pos * float(scale), 1.0); }\n",0,Dialect::WebGL2);
    EXPECT_EQ(vs.rfind("#version 300 es\n",0),0u);
    EXPECT_TRUE(Has(vs,R"(precision highp float;)"));
    EXPECT_FALSE(Has(vs,R"(#extension|\bdouble\b|VS_OUT\s*\{)"));
    EXPECT_TRUE(Has(vs,R"(flat out vec4 VS_OUT_color;)"));
    EXPECT_TRUE(Has(vs,R"(out vec2 VS_OUT_uv;)"));
    EXPECT_TRUE(Has(vs,R"(VS_OUT_color = vec4\(1\.0\);)"));
    EXPECT_TRUE(Has(vs,R"(layout\(location = 0\) in vec3 pos;)"));
    EXPECT_TRUE(Has(vs,R"(uniform float scale;)"));

    std::vector<fhglsl::UniformInit> inits;
    std::string fs = PortableShaderSource(
        "#version 330 core\nin VS_OUT { flat vec4 color; vec2 uv; } fs_in;\nuniform float alpha = 0.5;\n"
        "uniform vec3 tint = vec3(1.0, 0.5, 0.0);\nlayout(binding = 2) uniform sampler2D tex;\nvarying vec2 old;\n"
        "void main() { gl_FragColor = texture2D(tex, fs_in.uv) * fs_in.color * alpha; }\n",1,Dialect::WebGL2,&inits);
    EXPECT_TRUE(Has(fs,R"(flat in vec4 VS_OUT_color;)"));
    EXPECT_TRUE(Has(fs,R"(in vec2 VS_OUT_uv;)"));
    EXPECT_TRUE(Has(fs,R"(texture\(tex, VS_OUT_uv\) \* VS_OUT_color \* alpha)"));
    EXPECT_TRUE(Has(fs,R"(out vec4 fh_FragColor;)"));
    EXPECT_TRUE(Has(fs,R"(\buniform sampler2D tex;)"));
    EXPECT_TRUE(Has(fs,R"(\bin vec2 old;)"));
    EXPECT_FALSE(Has(fs,R"(=\s*0\.5;|gl_FragColor|texture2D|binding)"));
    ASSERT_EQ(inits.size(),2u);
    EXPECT_EQ(inits[0].type,"float");
    EXPECT_EQ(inits[0].name,"alpha");
    EXPECT_EQ(inits[0].value,"0.5");
    EXPECT_EQ(inits[1].name,"tint");
    EXPECT_EQ(inits[1].value,"vec3(1.0, 0.5, 0.0)");
}

// a fragment shader with its own output and gl_FragColor in a branch that is not compiled (the shader of NanoVG, the
// interface): one output, its own; a second one would need explicit locations in GLSL ES
TEST(GLSLPortable, OwnFragmentOutputIsKept)
{
    std::string fs = PortableShaderSource(
        "#version 150 core\n#define NANOVG_GL3 1\n#ifdef NANOVG_GL3\n\tout vec4 outColor;\n#endif\n"
        "void main() {\n\tvec4 result = vec4(1.0);\n#ifdef NANOVG_GL3\n\toutColor = result;\n#else\n"
        "\tgl_FragColor = result;\n#endif\n}\n",1,Dialect::WebGL2);
    EXPECT_EQ(fs.rfind("#version 300 es\n",0),0u);
    const std::regex out(R"(\bout\s+vec4\b)");
    EXPECT_EQ(std::distance(std::sregex_iterator(fs.begin(),fs.end(),out),std::sregex_iterator()),1);
    EXPECT_FALSE(Has(fs,R"(fh_FragColor|gl_FragColor)"));
    EXPECT_TRUE(Has(fs,R"(outColor = result;)"));
}

TEST(GLSLPortable, MacOSIsGLSL410)
{
    std::string s = PortableShaderSource("#version 430\n#extension GL_ARB_explicit_uniform_location : require\nvoid main(){}\n",2,Dialect::MacOS);
    EXPECT_EQ(s.rfind("#version 410 core\n",0),0u);
    EXPECT_FALSE(Has(s,"GL_ARB_explicit_uniform_location"));
}

TEST(GLSLPortable, TheShadersOfTheMapForWebGL2)
{
    struct S { const char * name; const char * src; int stage; };
    const std::vector<S> all = {
        {"raster vs",UIDRAW_RASTER_VS,0},{"raster fs",UIDRAW_RASTER_FS,1},
        {"vector field vs",UIDRAW_VECTORFIELD_VS,0},{"vector field fs",UIDRAW_VECTORFIELD_FS,1},
        {"lines vs",UIDRAW_VECTORL_VS,0},{"lines fs",UIDRAW_VECTORL_FS,1},
        {"points vs",UIDRAW_VECTORP_VS,0},{"points fs",UIDRAW_VECTORP_FS,1},
        {"copy vs",UIDRAW_COPY_VS,0},{"copy fs",UIDRAW_COPY_FS,1}};
    for(const S & s : all)
    {
        std::string out = PortableShaderSource(s.src,s.stage,Dialect::WebGL2);
        SCOPED_TRACE(s.name);
        EXPECT_EQ(out.rfind("#version 300 es\n",0),0u);
        // what GLSL ES 3.00 refuses: extensions, initialized uniforms, interface blocks, double, binding
        EXPECT_FALSE(Has(out,R"(#extension|\buniform\s+\w+\s+\w+\s*=|\b(in|out)\s+\w+\s*\{|\bdouble\b|\bdvec\d|binding\s*=)"));
        // and the implicit conversions of int and float of desktop GLSL: whole numbers compared with floats
        EXPECT_FALSE(Has(out,R"(floor\([^)]*\)\s*==\s*\d+\b(?!\.))"));
    }
}
