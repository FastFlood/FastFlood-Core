#ifndef MAPVECTORSHADERS_H
#define MAPVECTORSHADERS_H

inline const char *UIDRAW_VECTORL_VS = R""""(
#version 330

layout(location = 0) in vec3 pos;
layout(location = 1) in vec2 texin;
layout(location = 2) in vec3 posorg;
layout(location = 3) in vec3 posorg2;

layout(location = 4) in int index;
layout(location = 5) in float attr;

out Vertex {
    vec4 Position;
    vec2 texcoord;
    flat int v_index;
    float v_attr;
} Out;

uniform int is_legend = 0;
uniform float legend_ulx;
uniform float legend_uly;
uniform float legend_sx;
uniform float legend_sy;
uniform float legend_attr;

uniform mat4 matrix;

uniform float ug_windowpixsizex;
uniform float ug_windowpixsizey;
uniform float ug_windowsizex;
uniform float ug_windowsizey;
uniform float ug_windowhwration;
uniform float ug_windowtransx;
uniform float ug_windowtransy;

uniform int is_transformed;


uniform vec4 Color1;
uniform vec4 Color2;
uniform mat4 pattern;
uniform float patterntotal;
uniform float linewidth;
uniform int is_relative;
uniform float relative_size;

vec2 transform_toscreen(vec2 v)
{
    float tlx = ug_windowtransx - 0.5f * ug_windowsizex;
    float tly = ug_windowtransy - 0.5f * ug_windowsizey;
    float brx = ug_windowtransx + 0.5f * ug_windowsizex;
    float bry = ug_windowtransy + 0.5f * ug_windowsizey;

    vec2 ret;
    ret.x = (2.0 * (v.x - tlx)/(ug_windowsizex) - 1.0);
    ret.y = (2.0 * (v.y - tly)/(ug_windowsizey) - 1.0);

    return ret;
}
vec2 transform_tolegendscreen(vec2 v)
{
    float tlx = legend_ulx/ug_windowpixsizex;
    float tly = legend_uly/ug_windowpixsizey;
    float brx = (legend_ulx + legend_sx)/ug_windowpixsizex;
    float bry = (legend_uly + legend_sy)/ug_windowpixsizey;

    vec2 ret;
    ret.x = (2.0 * (tlx + v.x * (brx - tlx)) - 1.0);
    ret.y = (2.0 * (tly + v.y * (bry - tly)) - 1.0);

    return ret;
}

void main() {
    Out.texcoord = texin;

    vec4 posn = vec4(pos.xy,0.0,1.0);// * matrix;
    vec4 posorgn = vec4(posorg.xy,0.0,1.0);// * matrix;
    vec4 posorgn2 = vec4(posorg2.xy,0.0,1.0);// * matrix;
    vec4 posorgnn = vec4(posorg.xy,0.0,1.0);// * matrix;

    if(is_legend > 0)
    {
        posn.xy = transform_tolegendscreen(posn.xy);
        posorgn.xy = transform_tolegendscreen(posorgn.xy);
        posorgn2.xy = transform_tolegendscreen(posorgn2.xy);
        posorgnn.xy = transform_tolegendscreen(posorgn.xy);

    }else
    {
        posn.xy = transform_toscreen(posn.xy);
        posorgn.xy = transform_toscreen(posorgn.xy);
        posorgn2.xy = transform_toscreen(posorgn2.xy);
        posorgnn.xy = transform_toscreen(posorgn.xy);

    }

    if(is_relative > 0)
    {


        vec2 dif =((posn.xy-posorgn.xy));
        float difnorm = distance(posn.xy,posorgn.xy);

        vec2 dif2 =((posn.xy-posorgn2.xy));
        float difnorm2 = distance(posn.xy,posorgn2.xy);
        vec2 dif2or = (posorgn.xy- posorgn2.xy);
        float difnormor = distance(posorgn.xy,posorgn2.xy);

        vec2 pos_scaled2;
        if(difnorm2 > 1e-20)
        {
            if(difnorm > 1e-20)
            {
                pos_scaled2 = posorgn2.xy + ((dif2)/ difnormor) *relative_size*(vec2(2.0/ug_windowpixsizex,2.0/ug_windowpixsizey));
                posorgnn.xy = posorgn2.xy + ((dif2or)/ difnormor) *relative_size*(vec2(2.0/ug_windowpixsizex,2.0/ug_windowpixsizey));;
            }else
            {
                pos_scaled2 = posorgn2.xy + ((dif2)/ difnormor) *relative_size*(vec2(2.0/ug_windowpixsizex,2.0/ug_windowpixsizey));
                posorgnn.xy = posorgn2.xy + ((dif2or)/ difnormor) *relative_size*(vec2(2.0/ug_windowpixsizex,2.0/ug_windowpixsizey));;
            }
        }else
        {
            pos_scaled2 = posorgn2.xy;
            posorgnn.xy = posorgn2.xy;
        }
        posn.xy = pos_scaled2.xy;


        dif =((posn.xy-posorgnn.xy));
        difnorm = distance(posn.xy,posorgnn.xy);


        vec2 pos_scaled;
        if(difnorm > 1e-20)
        {
            pos_scaled = posorgnn.xy + (dif/difnorm)*linewidth*(vec2(2.0/ug_windowpixsizex,2.0/ug_windowpixsizey));
        }else
        {
            pos_scaled = posorgnn.xy;
        }
        posn.xy = pos_scaled.xy;


    }else
    {
        vec2 dif =((posn.xy-posorgn.xy));
        float difnorm = distance(posn.xy,posorgn.xy);

        vec2 pos_scaled;
        if(difnorm > 0.000002)
        {
            pos_scaled = posorgn.xy + (dif/difnorm)*linewidth*(vec2(2.0/ug_windowpixsizex,2.0/ug_windowpixsizey));
        }else
        {
            pos_scaled = posorgn.xy;
        }

        posn.xy = pos_scaled.xy;

    }


    Out.v_index = index;
    if(is_legend > 0)
    {
        Out.v_attr = legend_attr;
    }else
    {
        Out.v_attr = attr;
    }


    gl_Position = vec4(posn.x, posn.y,0.0,1.0);
    Out.Position = vec4(posn.x, posn.y,pos.z * ug_windowpixsizex/ug_windowsizex,1.0);

}

)"""";

inline const char *UIDRAW_VECTORL_FS = R""""(
#version 330
in Vertex {
    vec4 Position;
    vec2 texcoord;
    flat int v_index;
    float v_attr;
} In;

out vec4 fragColor;

uniform int is_legend = 0;
uniform float legend_ulx;
uniform float legend_uly;
uniform float legend_sx;
uniform float legend_sy;
uniform float legend_attr;


uniform mat4 matrix;

uniform float ug_windowpixsizex;
uniform float ug_windowpixsizey;
uniform float ug_windowsizex;
uniform float ug_windowsizey;
uniform float ug_windowhwration;
uniform float ug_windowtransx;
uniform float ug_windowtransy;

uniform float h_max;
uniform float h_min;

uniform float alpha = 1.0;

uniform vec4 Color1;
uniform vec4 Color2;
uniform mat4 pattern;
uniform float patterntotal;
uniform float linewidth;
uniform int is_relative;
uniform float relative_size;


uniform int is_AttributeColor;
uniform float AttributeColorMin;
uniform float AttributeColorMax;

uniform float colorstop_0 = 0.0;
uniform float colorstop_1 = 0.001;
uniform float colorstop_2 = 0.01;
uniform float colorstop_3 = 0.025;
uniform float colorstop_4 = 0.05;
uniform float colorstop_5 = 0.1;
uniform float colorstop_6 = 0.25;
uniform float colorstop_7 = 0.5;
uniform float colorstop_8 = 0.75;
uniform float colorstop_9 = 1.0;
uniform vec4 colorstop_c0 = vec4(0.9019,0.9764,1.0,0.0);
uniform vec4 colorstop_c1 = vec4(0.9019,0.9764,1.0,0.25);
uniform vec4 colorstop_c2 = vec4(0.0,1.0,1.0,0.5);
uniform vec4 colorstop_c3 = vec4(0.0,0.8,1.0,0.75);
uniform vec4 colorstop_c4 = vec4(0.0,0.6,1.0,1.0);
uniform vec4 colorstop_c5 = vec4(0.0,0.2,0.8,1.0);
uniform vec4 colorstop_c6 = vec4(0.0,0.0,0.5,1.0);
uniform vec4 colorstop_c7 = vec4(1.0,0.0,0.0,1.0);
uniform vec4 colorstop_c8 = vec4(0.5,0.0,0.5,1.0);
uniform vec4 colorstop_c9 = vec4(0.0,0.0,0.0,1.0);

uniform float colorstop2_0 = 0.0;
uniform float colorstop2_1 = 0.001;
uniform float colorstop2_2 = 0.01;
uniform float colorstop2_3 = 0.025;
uniform float colorstop2_4 = 0.05;
uniform float colorstop2_5 = 0.1;
uniform float colorstop2_6 = 0.25;
uniform float colorstop2_7 = 0.5;
uniform float colorstop2_8 = 0.75;
uniform float colorstop2_9 = 1.0;
uniform vec4 colorstop2_c0 = vec4(0.9019,0.9764,1.0,0.0);
uniform vec4 colorstop2_c1 = vec4(0.9019,0.9764,1.0,0.25);
uniform vec4 colorstop2_c2 = vec4(0.0,1.0,1.0,0.5);
uniform vec4 colorstop2_c3 = vec4(0.0,0.8,1.0,0.75);
uniform vec4 colorstop2_c4 = vec4(0.0,0.6,1.0,1.0);
uniform vec4 colorstop2_c5 = vec4(0.0,0.2,0.8,1.0);
uniform vec4 colorstop2_c6 = vec4(0.0,0.0,0.5,1.0);
uniform vec4 colorstop2_c7 = vec4(1.0,0.0,0.0,1.0);
uniform vec4 colorstop2_c8 = vec4(0.5,0.0,0.5,1.0);
uniform vec4 colorstop2_c9 = vec4(0.0,0.0,0.0,1.0);

vec4 GetColorFromRamp(float val)
{
        if(val > colorstop_0)
        {
                if(val < colorstop_1)
                {
                        return mix(colorstop_c0,colorstop_c1,(val - colorstop_0)/(colorstop_1 - colorstop_0));
                }else if(val < colorstop_2)
                {
                        return mix(colorstop_c1,colorstop_c2,(val - colorstop_1)/(colorstop_2 - colorstop_1));
                }else if(val < colorstop_3)
                {
                        return mix(colorstop_c2,colorstop_c3,(val - colorstop_2)/(colorstop_3 - colorstop_2));
                }else if(val < colorstop_4)
                {
                        return mix(colorstop_c3,colorstop_c4,(val - colorstop_3)/(colorstop_4 - colorstop_3));
                }else if(val < colorstop_5)
                {
                        return mix(colorstop_c4,colorstop_c5,(val - colorstop_4)/(colorstop_5 - colorstop_4));
                }else if(val < colorstop_6)
                {
                        return mix(colorstop_c5,colorstop_c6,(val - colorstop_5)/(colorstop_6 - colorstop_5));
                }else if(val < colorstop_7)
                {
                        return mix(colorstop_c6,colorstop_c7,(val - colorstop_6)/(colorstop_7 - colorstop_6));
                }else if(val < colorstop_8)
                {
                        return mix(colorstop_c7,colorstop_c8,(val - colorstop_7)/(colorstop_8 - colorstop_7));
                }else if(val < colorstop_9)
                {
                        return mix(colorstop_c8,colorstop_c9,(val - colorstop_8)/(colorstop_9 - colorstop_8));
                }else
                {
                        return colorstop_c9;
                }
        }else
        {
        return colorstop_c0;
        }
}


vec4 GetColorFromRamp2(float val)
{
        if(val > colorstop2_0)
        {
                if(val < colorstop2_1)
                {
                        return mix(colorstop2_c0,colorstop2_c1,(val - colorstop2_0)/(colorstop2_1 - colorstop2_0));
                }else if(val < colorstop2_2)
                {
                        return mix(colorstop2_c1,colorstop2_c2,(val - colorstop2_1)/(colorstop2_2 - colorstop2_1));
                }else if(val < colorstop2_3)
                {
                        return mix(colorstop2_c2,colorstop2_c3,(val - colorstop2_2)/(colorstop2_3 - colorstop2_2));
                }else if(val < colorstop2_4)
                {
                        return mix(colorstop2_c3,colorstop2_c4,(val - colorstop2_3)/(colorstop2_4 - colorstop2_3));
                }else if(val < colorstop2_5)
                {
                        return mix(colorstop2_c4,colorstop2_c5,(val - colorstop2_4)/(colorstop2_5 - colorstop2_4));
                }else if(val < colorstop2_6)
                {
                        return mix(colorstop2_c5,colorstop2_c6,(val - colorstop2_5)/(colorstop2_6 - colorstop2_5));
                }else if(val < colorstop2_7)
                {
                        return mix(colorstop2_c6,colorstop2_c7,(val - colorstop2_6)/(colorstop2_7 - colorstop2_6));
                }else if(val < colorstop2_8)
                {
                        return mix(colorstop2_c7,colorstop2_c8,(val - colorstop2_7)/(colorstop2_8 - colorstop2_7));
                }else if(val < colorstop2_9)
                {
                        return mix(colorstop2_c8,colorstop2_c9,(val - colorstop2_8)/(colorstop2_9 - colorstop2_8));
                }else
                {
                        return colorstop2_c9;
                }
        }else
        {
        return colorstop2_c0;
        }
}

bool GetPatternIn(float l)
{
    float pat_length = patterntotal * linewidth;
    float pos_mod = mod(l,pat_length);

    if(pos_mod < pattern[0][0]* linewidth)
    {
        return true;
    }
    if(pos_mod < pattern[0][1]* linewidth)
    {
        return false;
    }
    if(pos_mod < pattern[0][2]* linewidth)
    {
        return true;
    }
    if(pos_mod < pattern[0][3]* linewidth)
    {
        return false;
    }
    if(pos_mod < pattern[1][0]* linewidth)
    {
        return true;
    }
    if(pos_mod < pattern[1][1]* linewidth)
    {
        return false;
    }
    if(pos_mod < pattern[1][2]* linewidth)
    {
        return true;
    }
    if(pos_mod < pattern[1][3]* linewidth)
    {
        return false;
    }
    if(pos_mod < pattern[2][0]* linewidth)
    {
        return true;
    }
    if(pos_mod < pattern[2][1]* linewidth)
    {
        return false;
    }
    if(pos_mod < pattern[2][2]* linewidth)
    {
        return true;
    }
    if(pos_mod < pattern[2][3]* linewidth)
    {
        return false;
    }
    if(pos_mod < pattern[3][0]* linewidth)
    {
        return true;
    }
    if(pos_mod < pattern[3][1]* linewidth)
    {
        return false;
    }
    if(pos_mod < pattern[3][2]* linewidth)
    {
        return true;
    }
    if(pos_mod < pattern[3][3]* linewidth)
    {
        return false;
    }

    return false;
}


void main()
{
    //position.xy is the normal screen location
    //Position.z is the length along the line
    bool in_pattern = GetPatternIn(In.Position.z);

    float h_norm = (In.v_attr - AttributeColorMin)/(AttributeColorMax -AttributeColorMin);

    vec4 Color_s1 = Color1;
    vec4 Color_s2 = Color2;

    if(is_AttributeColor > 0)
    {
        Color_s1 = GetColorFromRamp(h_norm);
        Color_s2 = GetColorFromRamp2(h_norm);
    }

    vec4 sampled = in_pattern? Color_s2:Color_s1;
    fragColor = fragColor = vec4(0.0,0.0,0.0,1.0);//vec4(sampled.xyz,sampled.a * alpha );
}

)"""";

inline const char *UIDRAW_VECTORP_VS = R""""(
#version 330

layout(location = 0) in vec3 pos;
layout(location = 1) in vec2 texin;
layout(location = 2) in vec3 posorg2;

layout(location = 3) in int index;
layout(location = 4) in float attr;

out Vertex {
    vec4 Position;
    vec2 texcoord;
    flat int v_index;
    float v_attr;
} Out;


uniform int is_legend = 0;
uniform float legend_ulx;
uniform float legend_uly;
uniform float legend_sx;
uniform float legend_sy;
uniform float legend_attr;

uniform mat4 matrix;

uniform float ug_windowpixsizex;
uniform float ug_windowpixsizey;
uniform float ug_windowsizex;
uniform float ug_windowsizey;
uniform float ug_windowhwration;
uniform float ug_windowtransx;
uniform float ug_windowtransy;

uniform int is_transformed;

uniform vec4 Color1;
uniform vec4 Color2;
uniform float linewidth;
uniform float lineangle;
uniform float lineseperation;
uniform int is_relative;
uniform float relative_size;

vec2 transform_toscreen(vec2 v)
{
    float tlx = ug_windowtransx - 0.5f * ug_windowsizex;
    float tly = ug_windowtransy - 0.5f * ug_windowsizey;
    float brx = ug_windowtransx + 0.5f * ug_windowsizex;
    float bry = ug_windowtransy + 0.5f * ug_windowsizey;

    vec2 ret;
    ret.x = (2.0 * (v.x - tlx)/(ug_windowsizex) - 1.0);
    ret.y = (2.0 * (v.y - tly)/(ug_windowsizey) - 1.0);

    return ret;
}

vec2 transform_tolegendscreen(vec2 v)
{
    float tlx = legend_ulx/ug_windowpixsizex;
    float tly = legend_uly/ug_windowpixsizey;
    float brx = (legend_ulx + legend_sx)/ug_windowpixsizex;
    float bry = (legend_uly + legend_sy)/ug_windowpixsizey;

    vec2 ret;
    ret.x = (2.0 * (tlx + v.x * (brx - tlx)) - 1.0);
    ret.y = (2.0 * (tly + v.y * (bry - tly)) - 1.0);

    return ret;
}

void main() {
    Out.texcoord = texin;

    vec4 posn = vec4(pos,1.0);// * matrix;
    vec4 posorgn = vec4(posorg2.xy,0.0,1.0);// * matrix;

    if(is_legend > 0)
    {
        posn.xy = transform_tolegendscreen(posn.xy);
        posorgn.xy = transform_tolegendscreen(posorgn.xy);

    }else
    {
        posn.xy = transform_toscreen(posn.xy);
        posorgn.xy = transform_toscreen(posorgn.xy);

        if(is_relative > 0)
        {
            vec2 dif =((posn.xy-posorgn.xy));
            float difnorm = distance(posn.xy,posorgn.xy);

            vec2 pos_scaled;
            if(difnorm > 1e-20)
            {
                pos_scaled = posorgn.xy + (dif/difnorm)*relative_size*(vec2(2.0/ug_windowpixsizex,2.0/ug_windowpixsizey));
            }else
            {
                pos_scaled = posorgn.xy;
            }
            posn.xy = pos_scaled.xy;
        }

    }

    gl_Position = posn;
    Out.Position = vec4(posn.x,posn.y,0.0,0.0);


    Out.v_index = index;
    if(is_legend > 0)
    {
        Out.v_attr = legend_attr;
    }else
    {
        Out.v_attr = attr;
    }


}

)"""";

inline const char *UIDRAW_VECTORP_FS = R""""(
#version 330

in Vertex {
    vec4 Position;
    vec2 texcoord;
    flat int v_index;
    float v_attr;
} In;


out vec4 fragColor;

uniform int is_legend = 0;
uniform float legend_ulx;
uniform float legend_uly;
uniform float legend_sx;
uniform float legend_sy;
uniform float legend_attr;

uniform mat4 matrix;

uniform float ug_windowpixsizex;
uniform float ug_windowpixsizey;
uniform float ug_windowsizex;
uniform float ug_windowsizey;
uniform float ug_windowhwration;
uniform float ug_windowtransx;
uniform float ug_windowtransy;

uniform float h_max;
uniform float h_min;

uniform float alpha = 1.0;


uniform vec4 Color1;
uniform vec4 Color2;
uniform float linewidth;
uniform float lineangle;
uniform float lineseperation;
uniform int type;
uniform int is_relative;
uniform float relative_size;


uniform int is_AttributeColor;
uniform float AttributeColorMin;
uniform float AttributeColorMax;


uniform float colorstop_0 = 0.0;
uniform float colorstop_1 = 0.001;
uniform float colorstop_2 = 0.01;
uniform float colorstop_3 = 0.025;
uniform float colorstop_4 = 0.05;
uniform float colorstop_5 = 0.1;
uniform float colorstop_6 = 0.25;
uniform float colorstop_7 = 0.5;
uniform float colorstop_8 = 0.75;
uniform float colorstop_9 = 1.0;
uniform vec4 colorstop_c0 = vec4(0.9019,0.9764,1.0,0.0);
uniform vec4 colorstop_c1 = vec4(0.9019,0.9764,1.0,0.25);
uniform vec4 colorstop_c2 = vec4(0.0,1.0,1.0,0.5);
uniform vec4 colorstop_c3 = vec4(0.0,0.8,1.0,0.75);
uniform vec4 colorstop_c4 = vec4(0.0,0.6,1.0,1.0);
uniform vec4 colorstop_c5 = vec4(0.0,0.2,0.8,1.0);
uniform vec4 colorstop_c6 = vec4(0.0,0.0,0.5,1.0);
uniform vec4 colorstop_c7 = vec4(1.0,0.0,0.0,1.0);
uniform vec4 colorstop_c8 = vec4(0.5,0.0,0.5,1.0);
uniform vec4 colorstop_c9 = vec4(0.0,0.0,0.0,1.0);

uniform float colorstop2_0 = 0.0;
uniform float colorstop2_1 = 0.001;
uniform float colorstop2_2 = 0.01;
uniform float colorstop2_3 = 0.025;
uniform float colorstop2_4 = 0.05;
uniform float colorstop2_5 = 0.1;
uniform float colorstop2_6 = 0.25;
uniform float colorstop2_7 = 0.5;
uniform float colorstop2_8 = 0.75;
uniform float colorstop2_9 = 1.0;
uniform vec4 colorstop2_c0 = vec4(0.9019,0.9764,1.0,0.0);
uniform vec4 colorstop2_c1 = vec4(0.9019,0.9764,1.0,0.25);
uniform vec4 colorstop2_c2 = vec4(0.0,1.0,1.0,0.5);
uniform vec4 colorstop2_c3 = vec4(0.0,0.8,1.0,0.75);
uniform vec4 colorstop2_c4 = vec4(0.0,0.6,1.0,1.0);
uniform vec4 colorstop2_c5 = vec4(0.0,0.2,0.8,1.0);
uniform vec4 colorstop2_c6 = vec4(0.0,0.0,0.5,1.0);
uniform vec4 colorstop2_c7 = vec4(1.0,0.0,0.0,1.0);
uniform vec4 colorstop2_c8 = vec4(0.5,0.0,0.5,1.0);
uniform vec4 colorstop2_c9 = vec4(0.0,0.0,0.0,1.0);


vec4 GetColorFromRamp(float val)
{
        if(val > colorstop_0)
        {
                if(val < colorstop_1)
                {
                        return mix(colorstop_c0,colorstop_c1,(val - colorstop_0)/(colorstop_1 - colorstop_0));
                }else if(val < colorstop_2)
                {
                        return mix(colorstop_c1,colorstop_c2,(val - colorstop_1)/(colorstop_2 - colorstop_1));
                }else if(val < colorstop_3)
                {
                        return mix(colorstop_c2,colorstop_c3,(val - colorstop_2)/(colorstop_3 - colorstop_2));
                }else if(val < colorstop_4)
                {
                        return mix(colorstop_c3,colorstop_c4,(val - colorstop_3)/(colorstop_4 - colorstop_3));
                }else if(val < colorstop_5)
                {
                        return mix(colorstop_c4,colorstop_c5,(val - colorstop_4)/(colorstop_5 - colorstop_4));
                }else if(val < colorstop_6)
                {
                        return mix(colorstop_c5,colorstop_c6,(val - colorstop_5)/(colorstop_6 - colorstop_5));
                }else if(val < colorstop_7)
                {
                        return mix(colorstop_c6,colorstop_c7,(val - colorstop_6)/(colorstop_7 - colorstop_6));
                }else if(val < colorstop_8)
                {
                        return mix(colorstop_c7,colorstop_c8,(val - colorstop_7)/(colorstop_8 - colorstop_7));
                }else if(val < colorstop_9)
                {
                        return mix(colorstop_c8,colorstop_c9,(val - colorstop_8)/(colorstop_9 - colorstop_8));
                }else
                {
                        return colorstop_c9;
                }
        }else
        {
        return colorstop_c0;
        }
}


vec4 GetColorFromRamp2(float val)
{
        if(val > colorstop2_0)
        {
                if(val < colorstop2_1)
                {
                        return mix(colorstop2_c0,colorstop2_c1,(val - colorstop2_0)/(colorstop2_1 - colorstop2_0));
                }else if(val < colorstop2_2)
                {
                        return mix(colorstop2_c1,colorstop2_c2,(val - colorstop2_1)/(colorstop2_2 - colorstop2_1));
                }else if(val < colorstop2_3)
                {
                        return mix(colorstop2_c2,colorstop2_c3,(val - colorstop2_2)/(colorstop2_3 - colorstop2_2));
                }else if(val < colorstop2_4)
                {
                        return mix(colorstop2_c3,colorstop2_c4,(val - colorstop2_3)/(colorstop2_4 - colorstop2_3));
                }else if(val < colorstop2_5)
                {
                        return mix(colorstop2_c4,colorstop2_c5,(val - colorstop2_4)/(colorstop2_5 - colorstop2_4));
                }else if(val < colorstop2_6)
                {
                        return mix(colorstop2_c5,colorstop2_c6,(val - colorstop2_5)/(colorstop2_6 - colorstop2_5));
                }else if(val < colorstop2_7)
                {
                        return mix(colorstop2_c6,colorstop2_c7,(val - colorstop2_6)/(colorstop2_7 - colorstop2_6));
                }else if(val < colorstop2_8)
                {
                        return mix(colorstop2_c7,colorstop2_c8,(val - colorstop2_7)/(colorstop2_8 - colorstop2_7));
                }else if(val < colorstop2_9)
                {
                        return mix(colorstop2_c8,colorstop2_c9,(val - colorstop2_8)/(colorstop2_9 - colorstop2_8));
                }else
                {
                        return colorstop2_c9;
                }
        }else
        {
        return colorstop2_c0;
        }
}



void main()
{
    vec2 loc_pix = ((In.Position.xy/2.0)+vec2(0.5,0.5))*vec2(ug_windowpixsizex,ug_windowpixsizey);
    vec2 dir_line_perp = vec2(-cos(lineangle*3.14159/180.0),sin(lineangle*3.14159/180.0));
    float line_dot = dot(loc_pix,dir_line_perp);


    float h_norm = (In.v_attr - AttributeColorMin)/(AttributeColorMax -AttributeColorMin);

    vec4 Color_s1 = Color1;
    vec4 Color_s2 = Color2;

    if(is_AttributeColor > 0)
    {
        Color_s1 = GetColorFromRamp(h_norm);
        Color_s2 = GetColorFromRamp2(h_norm);
    }

    //fragColor = vec4(h_norm,h_norm,h_norm,1.0);

    vec4 sampled;
    if(type == 1)
    {
        sampled = mod(line_dot,lineseperation) > lineseperation -linewidth? Color_s2:Color_s1;
    }else
    {
        sampled = Color_s1;
    }
    fragColor = vec4(1.0,0.0,0.0,1.0);//vec4(sampled.xyz,sampled.w * alpha);
}

)"""";

#endif // MAPVECTORSHADERS_H
