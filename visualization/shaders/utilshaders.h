#ifndef UTILSHADERS_H
#define UTILSHADERS_H


inline const char *UIDRAW_COPY_VS = R""""(
#version 400
#extension GL_ARB_separate_shader_objects : enable
#extension GL_ARB_explicit_uniform_location : require

layout(location = 0) in vec3 pos;
layout(location = 1) in vec2 texin;

uniform mat4 matrix;

out vec2 texcoord;

void main() {
    texcoord = texin;
    gl_Position = matrix * vec4(pos,1.0);
}


)"""";


inline const char *UIDRAW_COPY_FS = R""""(
#version 400
#extension GL_ARB_separate_shader_objects : enable
#extension GL_ARB_explicit_uniform_location : require

uniform sampler2D tex;
in vec2 texcoord;

out vec4 fragColor;

void main()
{
    fragColor = vec4(1.0,0.5,0.1,1.0);//texture(tex,texcoord);
}


)"""";


#endif // UTILSHADERS_H
