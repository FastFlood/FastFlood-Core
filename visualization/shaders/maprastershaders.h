#ifndef MAPRASTERSHADERS_H
#define MAPRASTERSHADERS_H


inline const char *UIDRAW_RASTER_VS = R""""(
#version 400

layout(location = 0) in highp vec3 pos;
layout(location = 1) in highp vec2 texin;

out highp vec2 texcoord;


uniform mat4 matrix;

uniform float ul_sizex;
uniform float ul_sizey;
uniform float ul_pixx;
uniform float ul_pixy;
uniform float ul_pixdx;
uniform float ul_pixdy;
uniform float ul_transx;
uniform float ul_transy;

uniform float ul_tr_sizex;
uniform float ul_tr_sizey;
uniform float ul_tr_transx;
uniform float ul_tr_transy;

uniform float tr_sizex;
uniform float tr_sizey;
uniform float tr_transx;
uniform float tr_transy;

uniform float ug_windowpixsizex; //number of cols
uniform float ug_windowpixsizey; //number of rows
uniform float ug_windowsizex; // size of windows in CRS
uniform float ug_windowsizey; // size of window in CRS
uniform float ug_windowhwration; //ratio of screen
uniform float ug_windowtransx; //Cetner position x in CRS
uniform float ug_windowtransy; //Center position y in CRS

uniform int is_transformed;
// (offsets of the layer from the center of the window, in units of the window: worked out in double precision on the
// cpu, so tiles and cells far from the origin of the projection meet exactly, without seams)
uniform vec2 ul_off;
uniform vec2 ul_tr_off;
uniform vec2 ug_tr_rel;
uniform int is_legend;



void main() {


    vec4 posn = vec4(pos,1.0) * matrix;

    if(is_transformed == 0)
    {
        posn.x = posn.x * (ul_sizex/ug_windowsizex) + ul_off.x;
        posn.y = posn.y * (ul_sizey/ug_windowsizey) + ul_off.y;
        texcoord = texin;
    }else
    {
        posn.x = posn.x * (ul_tr_sizex/ug_windowsizex) + ul_tr_off.x;
        posn.y = posn.y * (ul_tr_sizey/ug_windowsizey) + ul_tr_off.y;
        texcoord = texin;
        float rel_posx = (ug_tr_rel.x + (0.5 * posn.x) * ug_windowsizex)/(0.5*tr_sizex);
        float rel_posy = (ug_tr_rel.y + (0.5 * posn.y) * ug_windowsizey)/(0.5*tr_sizey);
        texcoord = vec2(0.5 + 0.5*rel_posx, 0.5 + 0.5*rel_posy);
    }

    gl_Position = posn;


}


)"""";


inline const char *UIDRAW_RASTER_FS = R""""(
#version 400


in highp vec2 texcoord;

out vec4 fragColor;


uniform mat4 matrix;

uniform float ul_sizex;
uniform float ul_sizey;
uniform float ul_pixx;
uniform float ul_pixy;
uniform float ul_pixdx;
uniform float ul_pixdy;
uniform float ul_transx;
uniform float ul_transy;

uniform float ug_windowpixsizex;
uniform float ug_windowpixsizey;
uniform float ug_windowsizex;
uniform float ug_windowsizey;
uniform float ug_windowhwration;
uniform float ug_windowtransx;
uniform float ug_windowtransy;

uniform float tr_sizex;
uniform float tr_sizey;
uniform float tr_transx;
uniform float tr_transy;

uniform int is_transformedf;
uniform int is_legend;
uniform int is_ldd;
uniform int is_raw;
uniform int is_hs;
uniform int is_rgb;

uniform float hs_angle1;
uniform float hs_angle2;
uniform int hs_mode;
uniform int interp_mode = 1;
uniform vec2 data_frac = vec2(1.0); // the part of the texture with data (a streamed window fills the top left)
uniform float hs_z = 1.0;
uniform float hs_mpux = 1.0;
uniform float hs_mpuy = 1.0;

uniform float h_max;
uniform float h_min;

uniform float zscale;
//actual map values
uniform sampler2D tex;

//transformation properties (texture contains x and y coordinates)
uniform sampler2D texX;
uniform sampler2D texY;

uniform float alpha = 1.0;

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

vec2 GetTexCoords(vec2 vin)
{
    vec2 texcoord = vin;
    vec2 texcoordn = vec2(texcoord.x,1.0-texcoord.y);

    if(ul_sizex < 0.0)
    {
        texcoordn = vec2(1.0-texcoordn.x,texcoordn.y);
    }
    if(ul_sizey < 0.0)
    {
        texcoordn = vec2(texcoordn.x,1.0-texcoordn.y);
    }



    return texcoordn;
}

vec2 GetTexCoordsWithTransform(vec2 vin)
{

    vec2 texcoord = vin;


    vec2 texcoordt = texcoord;
    float xcoordtf = texture2D(texX,texcoordt).r;
    float ycoordtf = texture2D(texY,texcoordt).r;
    // no valid transformation here: far outside the area of the coordinate system; outside every image
    if(isnan(xcoordtf) || isnan(ycoordtf) || abs(xcoordtf) > 1e30 || abs(ycoordtf) > 1e30)
    {
        return vec2(-10.0,-10.0);
    }

    float tf_tlx = tr_transx - 0.5 * tr_sizex;
    float tf_brx = tr_transx + 0.5 * tr_sizex;
    float tf_tly = tr_transy - 0.5 * tr_sizey;
    float tf_bry = tr_transy + 0.5 * tr_sizey;

    float ul_tlx = ul_transx - 0.5 * ul_sizex;
    float ul_brx = ul_transx + 0.5 * ul_sizex;
    float ul_tly = ul_transy - 0.5 * ul_sizey;
    float ul_bry = ul_transy + 0.5 * ul_sizey;

    vec2 texcoordn = vec2(((xcoordtf - ul_tlx)/ul_sizex),((ycoordtf - ul_tly)/ul_sizey));
    texcoordn = vec2(texcoordn.x,1.0-texcoordn.y);
    if(ul_sizex < 0.0)
    {
        texcoordn = vec2(1.0-texcoordn.x,texcoordn.y);
    }
    if(ul_sizey < 0.0)
    {
        texcoordn = vec2(texcoordn.x,1.0-texcoordn.y);
    }

    //float x_coord_tf_norm = (xcoordtf - tf_tlx)/(tf_brx -tf_tlx);
    //float y_coord_tf_norm = (ycoordtf - tf_tly)/(tf_bry -tf_tly);

    //fragColor = vec4(texcoordn.x,texcoordn.y,color.a,1.0);
    //to color the coordinate transformation
    //vec4(0.0,x_coord_tf_norm,y_coord_tf_norm,1.0);


    return texcoordn;
}

vec2 GetCellTexCoords(vec2 vin, int cx, int cy)
{
    vec2 texcoord = vin;
    vec2 texcoordn = vec2(texcoord.x,1.0-texcoord.y);

    if(ul_sizex < 0.0)
    {
        texcoordn = vec2(1.0-texcoordn.x,texcoordn.y);
    }
    if(ul_sizey < 0.0)
    {
        texcoordn = vec2(texcoordn.x,1.0-texcoordn.y);
    }


    texcoordn.x = texcoordn.x - mod(texcoordn.x,1.0/ul_pixx)+ 0.5 * 1.0/ul_pixx + float(cx) * 1.0/ul_pixx;
    texcoordn.y = texcoordn.y - mod(texcoordn.y,1.0/ul_pixy)+ 0.5 * 1.0/ul_pixy- float(cy) * 1.0/ul_pixy;

    return texcoordn;
}

vec2 GetCellTexCoordsWithTransform(vec2 vin, int cx, int cy)
{

    vec2 texcoord = vin;


    vec2 texcoordt = texcoord;
    float xcoordtf = texture2D(texX,texcoordt).r;
    float ycoordtf = texture2D(texY,texcoordt).r;
    // no valid transformation here: far outside the area of the coordinate system; outside every image
    if(isnan(xcoordtf) || isnan(ycoordtf) || abs(xcoordtf) > 1e30 || abs(ycoordtf) > 1e30)
    {
        return vec2(-10.0,-10.0);
    }

    float tf_tlx = tr_transx - 0.5 * tr_sizex;
    float tf_brx = tr_transx + 0.5 * tr_sizex;
    float tf_tly = tr_transy - 0.5 * tr_sizey;
    float tf_bry = tr_transy + 0.5 * tr_sizey;

    float ul_tlx = ul_transx - 0.5 * ul_sizex;
    float ul_brx = ul_transx + 0.5 * ul_sizex;
    float ul_tly = ul_transy - 0.5 * ul_sizey;
    float ul_bry = ul_transy + 0.5 * ul_sizey;

    vec2 texcoordn = vec2(((xcoordtf - ul_tlx)/ul_sizex),((ycoordtf - ul_tly)/ul_sizey));
    texcoordn = vec2(texcoordn.x,1.0-texcoordn.y);
    if(ul_sizex < 0.0)
    {
        texcoordn = vec2(1.0-texcoordn.x,texcoordn.y);
    }
    if(ul_sizey < 0.0)
    {
        texcoordn = vec2(texcoordn.x,1.0-texcoordn.y);
    }

    //float x_coord_tf_norm = (xcoordtf - tf_tlx)/(tf_brx -tf_tlx);
    //float y_coord_tf_norm = (ycoordtf - tf_tly)/(tf_bry -tf_tly);

    //fragColor = vec4(texcoordn.x,texcoordn.y,color.a,1.0);
    //to color the coordinate transformation
    //vec4(0.0,x_coord_tf_norm,y_coord_tf_norm,1.0);


    texcoordn.x = texcoordn.x - mod(texcoordn.x,1.0/ul_pixx)+ 0.5 * 1.0/ul_pixx + float(cx) * 1.0/ul_pixx;
    texcoordn.y = texcoordn.y - mod(texcoordn.y,1.0/ul_pixy)+ 0.5 * 1.0/ul_pixy - float(cy) * 1.0/ul_pixy;

    return texcoordn;
}

vec2 GetLocationWithinCell(vec2 texcoordn)
{
    vec2 texcoord;
    texcoord.x = mod(texcoordn.x,1.0/ul_pixx) * ul_pixx;
    texcoord.y = mod(texcoordn.y,1.0/ul_pixy) * ul_pixy;
    return texcoord;
}

// the number of cells of the data in the texture (a streamed window fills only its top left, data_frac)
ivec2 DataSize()
{
    return max(ivec2(1),ivec2(floor(vec2(textureSize(tex,0)) * data_frac + 0.5)));
}

// a position over the data (0 to 1) as a position in the texture
vec2 DataUV(vec2 uv)
{
    return clamp(uv,0.0,1.0) * data_frac;
}

float GetTexValueAt(vec2 texcoordn)
{
    if(texcoordn.x < 0.0 || texcoordn.x > 1.0 ||texcoordn.y < 0.0 || texcoordn.y > 1.0 )
    {
        return -1.0;
    }else
    {
        ivec2 sz = DataSize();
        ivec2 ij = clamp(ivec2(floor(texcoordn * vec2(sz))),ivec2(0),sz - ivec2(1));
        return texelFetch(tex,ij,0).r;
    }
}

// Catmull-Rom weights of the four texels around a position (t: the fraction between the second and third)
vec4 CubicWeights(float t)
{
    float t2 = t * t;
    float t3 = t2 * t;
    return vec4(-0.5 * t3 + t2 - 0.5 * t,1.5 * t3 - 2.5 * t2 + 1.0,-1.5 * t3 + 2.0 * t2 + 0.5 * t,0.5 * t3 - 0.5 * t2);
}

// the value at a texture position: the nearest cell (interp_mode 0), linear between the cells (1) or bicubic (2, Catmull-
// Rom on the 4 x 4 cells around; next to missing values the nearest cell)
float SampleVal(vec2 uv)
{
    ivec2 sz = DataSize();
    if(interp_mode == 0)
    {
        ivec2 ij = clamp(ivec2(floor(uv * vec2(sz))),ivec2(0),sz - ivec2(1));
        return texelFetch(tex,ij,0).r;
    }
    if(interp_mode == 1)
    {
        // within the data: half a cell from its edge, so nothing outside it is mixed in
        vec2 ts = vec2(textureSize(tex,0));
        vec2 t = clamp(uv * vec2(sz),vec2(0.5),vec2(sz) - vec2(0.5)) / ts;
        return texture2D(tex,t).r;
    }
    vec2 p = uv * vec2(sz) - 0.5;
    vec2 f = fract(p);
    ivec2 i0 = ivec2(floor(p)) - ivec2(1);
    vec4 wx = CubicWeights(f.x);
    vec4 wy = CubicWeights(f.y);
    float sum = 0.0;
    for(int j = 0; j < 4; j++)
    {
        float row = 0.0;
        for(int i = 0; i < 4; i++)
        {
            float v = texelFetch(tex,clamp(i0 + ivec2(i,j),ivec2(0),sz - ivec2(1)),0).r;
            if(isnan(v))
            {
                ivec2 ij = clamp(ivec2(floor(uv * vec2(sz))),ivec2(0),sz - ivec2(1));
                return texelFetch(tex,ij,0).r;
            }
            row += v * wx[i];
        }
        sum += row * wy[j];
    }
    return sum;
}

void main()
{
        if(is_legend > 0)
        {
                float val = pow(texcoord.y,2.0);


                vec4 color = GetColorFromRamp(val);
                fragColor = vec4(mix(vec3(1.0,1.0,1.0),color.rgb,color.a),1.0);

        }else if(is_ldd > 0)
        {

            vec2 texcoordnormal;

            if(is_transformedf == 1)
            {
                texcoordnormal = GetTexCoordsWithTransform(texcoord);
            }else
            {
                texcoordnormal = GetTexCoords(texcoord);
            }

            vec2 texcoordn;
            vec2 texcoordcellnt;
            vec2 texcoordcellnb;
            vec2 texcoordcellnl;
            vec2 texcoordcellnr;
            vec2 texcoordcellntr;
            vec2 texcoordcellntl;
            vec2 texcoordcellnbr;
            vec2 texcoordcellnbl;

            if(is_transformedf == 1)
            {
                texcoordn = GetCellTexCoordsWithTransform(texcoord,0,0);
                texcoordcellnt = GetCellTexCoordsWithTransform(texcoord,0,1);
                texcoordcellnb = GetCellTexCoordsWithTransform(texcoord,0,-1);
                texcoordcellnl = GetCellTexCoordsWithTransform(texcoord,-1,0);
                texcoordcellnr = GetCellTexCoordsWithTransform(texcoord,1,0);
                texcoordcellntr = GetCellTexCoordsWithTransform(texcoord,1,1);
                texcoordcellntl = GetCellTexCoordsWithTransform(texcoord,-1,1);
                texcoordcellnbr = GetCellTexCoordsWithTransform(texcoord,1,-1);
                texcoordcellnbl = GetCellTexCoordsWithTransform(texcoord,-1,-1);
            }else
            {
                texcoordn = GetCellTexCoords(texcoord,0,0);
                texcoordcellnt = GetCellTexCoords(texcoord,0,1);
                texcoordcellnb = GetCellTexCoords(texcoord,0,-1);
                texcoordcellnl = GetCellTexCoords(texcoord,-1,0);
                texcoordcellnr = GetCellTexCoords(texcoord,1,0);
                texcoordcellntr = GetCellTexCoords(texcoord,1,1);
                texcoordcellntl = GetCellTexCoords(texcoord,-1,1);
                texcoordcellnbr = GetCellTexCoords(texcoord,1,-1);
                texcoordcellnbl = GetCellTexCoords(texcoord,-1,-1);
            }

            float val = GetTexValueAt(texcoordn);
            float valt = GetTexValueAt(texcoordcellnt);
            float valb = GetTexValueAt(texcoordcellnb);
            float vall = GetTexValueAt(texcoordcellnl);
            float valr = GetTexValueAt(texcoordcellnr);
            float valtr = GetTexValueAt(texcoordcellntr);
            float valtl = GetTexValueAt(texcoordcellntl);
            float valbr = GetTexValueAt(texcoordcellnbr);
            float valbl = GetTexValueAt(texcoordcellnbl);

            bool is_in = false;
            bool is_in_bound = false;
            bool is_in_bound2 = false;
            vec2 locincell = GetLocationWithinCell(texcoordnormal);

            if(locincell.x < 0.02 || locincell.x > 0.98 ||locincell.y < 0.02 || locincell.y > 0.98 )
            {
                is_in_bound = true;
            }

            float lwidth = 0.05;
            if(floor(val) == 5.0 && abs(locincell.y - 0.5) < lwidth * 3.0 && abs(locincell.x - 0.5) < lwidth * 3.0)
            {
                is_in = true;
            }

            if(floor(val+ 0.1) == 8.0 && locincell.y < 0.5 && abs(locincell.x - 0.5) < lwidth)
            {
                is_in = true;
            }
            if(floor(val+ 0.1) == 2.0 && locincell.y > 0.5 && abs(locincell.x - 0.5) < lwidth)
            {
                is_in = true;
            }
            if(floor(val+ 0.1) == 4.0 && locincell.x < 0.5 && abs(locincell.y - 0.5) < lwidth)
            {
                is_in = true;
            }
            if(floor(val+ 0.1) == 6.0 && locincell.x > 0.5 && abs(locincell.y - 0.5) < lwidth)
            {
                is_in = true;
            }


            if(floor(valt+ 0.1) == 2.0 && locincell.y < 0.5 && abs(locincell.x - 0.5) < lwidth)
            {
                is_in = true;
            }
            if(floor(valb+ 0.1) == 8.0 && locincell.y > 0.5 && abs(locincell.x - 0.5) < lwidth)
            {
                is_in = true;
            }
            if(floor(vall+ 0.1) == 6.0 && locincell.x < 0.5 && abs(locincell.y - 0.5) < lwidth)
            {
                is_in = true;
            }
            if(floor(valr+ 0.1) == 4.0 && locincell.x > 0.5 && abs(locincell.y - 0.5) < lwidth)
            {
                is_in = true;
            }

            if(floor(val+ 0.1) == 7.0 && locincell.x < 0.5 && locincell.y < 0.5 && abs(locincell.x - locincell.y)*sqrt(2.0) < lwidth)
            {
                is_in = true;
            }
            if(floor(val+ 0.1) == 9.0 && locincell.x > 0.5 && locincell.y < 0.5 && abs(locincell.x - (1.0-locincell.y))*sqrt(2.0)  < lwidth)
            {
                is_in = true;
            }
            if(floor(valtl+ 0.1) == 3.0 && locincell.x < 0.5 && locincell.y < 0.5 && abs(locincell.x - locincell.y)*sqrt(2.0) < lwidth)
            {
                is_in = true;
            }
            if(floor(valtr+ 0.1) == 1.0 && locincell.x > 0.5 && locincell.y < 0.5 && abs(locincell.x - (1.0-locincell.y))*sqrt(2.0)  < lwidth)
            {
                is_in = true;
            }


            if(floor(val+ 0.1) == 1.0 && locincell.x < 0.5 && locincell.y > 0.5 && abs(locincell.x - (1.0-locincell.y))*sqrt(2.0)  < lwidth)
            {
                is_in = true;
            }
            if(floor(val+ 0.1) == 3.0 && locincell.x > 0.5 && locincell.y > 0.5 && abs(locincell.x - locincell.y)*sqrt(2.0)  < lwidth)
            {
                is_in = true;
            }
            if(floor(valbl+ 0.1) == 9.0 && locincell.x < 0.5 && locincell.y > 0.5 && abs(locincell.x - (1.0-locincell.y))*sqrt(2.0)  < lwidth)
            {
                is_in = true;
            }
            if(floor(valbr+ 0.1) == 7.0 && locincell.x > 0.5 && locincell.y > 0.5 && abs(locincell.x - locincell.y)*sqrt(2.0)  < lwidth)
            {
                is_in = true;
            }


            float h_norm = (val - h_min)/(h_max -h_min);

            vec4 color = GetColorFromRamp(h_norm);
            if(texcoordn.x < 0.0 || texcoordn.x > 1.0 ||texcoordn.y < 0.0 || texcoordn.y > 1.0 )
            {
                fragColor = vec4(0.975,0.975,0.975,0.0);
            }else if(isnan(val))
            {
                fragColor = vec4(0.90,0.90,0.90,0.0);
            }else
            {
                if(is_in)
                {
                    fragColor = vec4(0.0,0.0,0.0,1.0);
                }else if(is_in_bound)
                {
                    fragColor = vec4(0.7,0.7,0.7,0.7);
                }else if(is_in_bound2)
                {
                    fragColor = vec4(0.4,0.4,0.4,0.7);
                }
                else
                {
                    fragColor = vec4(0.0,0.0,0.0,0.0);
                }
            }

        }else if(is_hs > 0)
        {
            vec2 texcoordnormal;

            if(is_transformedf == 1)
            {
                texcoordnormal = GetTexCoordsWithTransform(texcoord);
            }else
            {
                texcoordnormal = GetTexCoords(texcoord);
            }

            vec2 texcoordn;
            vec2 texcoordcellnt;
            vec2 texcoordcellnb;
            vec2 texcoordcellnl;
            vec2 texcoordcellnr;
            vec2 texcoordcellntr;
            vec2 texcoordcellntl;
            vec2 texcoordcellnbr;
            vec2 texcoordcellnbl;

            if(is_transformedf == 1)
            {
                texcoordn = GetCellTexCoordsWithTransform(texcoord,0,0);
                texcoordcellnt = GetCellTexCoordsWithTransform(texcoord,0,1);
                texcoordcellnb = GetCellTexCoordsWithTransform(texcoord,0,-1);
                texcoordcellnl = GetCellTexCoordsWithTransform(texcoord,-1,0);
                texcoordcellnr = GetCellTexCoordsWithTransform(texcoord,1,0);
                texcoordcellntr = GetCellTexCoordsWithTransform(texcoord,1,1);
                texcoordcellntl = GetCellTexCoordsWithTransform(texcoord,-1,1);
                texcoordcellnbr = GetCellTexCoordsWithTransform(texcoord,1,-1);
                texcoordcellnbl = GetCellTexCoordsWithTransform(texcoord,-1,-1);
            }else
            {
                texcoordn = GetCellTexCoords(texcoord,0,0);
                texcoordcellnt = GetCellTexCoords(texcoord,0,1);
                texcoordcellnb = GetCellTexCoords(texcoord,0,-1);
                texcoordcellnl = GetCellTexCoords(texcoord,-1,0);
                texcoordcellnr = GetCellTexCoords(texcoord,1,0);
                texcoordcellntr = GetCellTexCoords(texcoord,1,1);
                texcoordcellntl = GetCellTexCoords(texcoord,-1,1);
                texcoordcellnbr = GetCellTexCoords(texcoord,1,-1);
                texcoordcellnbl = GetCellTexCoords(texcoord,-1,-1);
            }

            float val = GetTexValueAt(texcoordn);
            float valt = GetTexValueAt(texcoordcellnt);
            float valb = GetTexValueAt(texcoordcellnb);
            float vall = GetTexValueAt(texcoordcellnl);
            float valr = GetTexValueAt(texcoordcellnr);
            float valtr = GetTexValueAt(texcoordcellntr);
            float valtl = GetTexValueAt(texcoordcellntl);
            float valbr = GetTexValueAt(texcoordcellnbr);
            float valbl = GetTexValueAt(texcoordcellnbl);


            //the position (between the cells, unless the cells are drawn as blocks), the value there and at the
            //neighbours one texel away in the texture that is drawn (zoomed out it has fewer cells than the data), with
            //the interpolation of the layer (bicubic: smooth slopes without steps); the cell size in meters (hs_mpu:
            //meters per unit of the coordinates, for longitude and latitude)
            vec2 hc = interp_mode == 0 ? texcoordn : texcoordnormal;
            vec2 tsz = vec2(DataSize());
            vec2 tx = vec2(1.0/max(tsz.x,1.0),0.0);
            vec2 ty = vec2(0.0,1.0/max(tsz.y,1.0));
            float vc = SampleVal(clamp(hc,0.0,1.0));
            if(!isnan(vc)) val = vc;
            valt = SampleVal(clamp(hc - ty,0.0,1.0));
            valb = SampleVal(clamp(hc + ty,0.0,1.0));
            vall = SampleVal(clamp(hc - tx,0.0,1.0));
            valr = SampleVal(clamp(hc + tx,0.0,1.0));
            valtl = SampleVal(clamp(hc - ty - tx,0.0,1.0));
            valtr = SampleVal(clamp(hc - ty + tx,0.0,1.0));
            valbl = SampleVal(clamp(hc + ty - tx,0.0,1.0));
            valbr = SampleVal(clamp(hc + ty + tx,0.0,1.0));
            if(isnan(valt)) valt = val;
            if(isnan(valb)) valb = val;
            if(isnan(vall)) vall = val;
            if(isnan(valr)) valr = val;
            if(isnan(valtl)) valtl = val;
            if(isnan(valtr)) valtr = val;
            if(isnan(valbl)) valbl = val;
            if(isnan(valbr)) valbr = val;
            float dx = abs(ul_sizex/max(tsz.x,1.0)) * hs_mpux;
            float dy = abs(ul_sizey/max(tsz.y,1.0)) * hs_mpuy;

            //the gradient (Sobel, 3 x 3), the vertical exaggeration applied
            float dzdx = ((valtr + 2.0 * valr + valbr) - (valtl + 2.0 * vall + valbl))/(8.0 * dx) * hs_z;
            float dzdy = ((valtl + 2.0 * valt + valtr) - (valbl + 2.0 * valb + valbr))/(8.0 * dy) * hs_z;
            vec3 nrm = normalize(vec3(-dzdx,-dzdy,1.0));

            //the sun: azimuth (degrees clockwise from the north) and altitude (degrees above the horizon)
            float alt = clamp(hs_angle2,1.0,89.0) * 3.14159265/180.0;
            float az = hs_angle1 * 3.14159265/180.0;
            float lmain = max(0.0,dot(nrm,vec3(sin(az) * cos(alt),cos(az) * cos(alt),sin(alt))));
            //multidirectional (as the USGS multidirectional oblique-weighted hillshade): suns at the main direction and
            //-60, -30, +30, +60 degrees from it, each weighted by how much the slope faces it, so ridges and valleys
            //in every direction show while the main light still dominates
            float lmulti = 0.0;
            float wsum = 0.0;
            float aspect = atan(-dzdx,-dzdy);
            for(int k = 0; k < 5; k++)
            {
                float off = (float(k) - 2.0) * 0.5235988;
                float a = az + off;
                float lk = max(0.0,dot(nrm,vec3(sin(a) * cos(alt),cos(a) * cos(alt),sin(alt))));
                float wk = 0.5 + 0.5 * sin(aspect - a + 1.5707963);
                wk = wk * wk + (k == 2 ? 0.5 : 0.1);
                lmulti += lk * wk;
                wsum += wk;
            }
            lmulti /= wsum;
            vec4 color;
            if(hs_mode == 1)
            {
                //two colored lights (a chromatic hillshade): a blue light from the sun and an orange one from 90
                //degrees clockwise of it. Each light is a hillshade of its own relative to flat ground; the shadow of
                //the one is lit by the other, so slopes facing the sun are blue, slopes facing the second light orange,
                //slopes facing away from both dark, and flat ground a light grey-blue
                vec3 l1 = vec3(sin(az) * cos(alt),cos(az) * cos(alt),sin(alt));
                float az2 = az + 1.5707963;
                vec3 l2 = vec3(sin(az2) * cos(alt),cos(az2) * cos(alt),sin(alt));
                float fl = max(sin(alt),0.05);
                float h1 = max(0.0,dot(nrm,l1))/fl, h2 = max(0.0,dot(nrm,l2))/fl;
                vec3 c1 = vec3(0.35,0.62,1.00), c2 = vec3(1.00,0.55,0.20);
                vec3 c = (h1 * c1 + h2 * c2)/(c1 + c2);
                // some light everywhere: no black; flat ground a light grey-blue
                c = vec3(0.86,0.86,0.92) * (0.25 + 0.75 * clamp(c,0.0,1.5));
                color = vec4(clamp(c,0.0,1.0),1.0);
            }else if(hs_mode == 2 || hs_mode == 3)
            {
                //hybrid (and the adaptive terrain view: the same, with the range and exaggeration set for the view): the
                //colors of the elevation, darker on the shaded sides and lighter on the lit ones (a soft overlay)
                float denom = max(h_max - h_min, 1e-12);
                vec4 ec = GetColorFromRamp(clamp((val - h_min)/denom,0.0,1.0));
                //the light relative to flat ground (1 on flat, less on the shaded sides, more on the lit ones), so flat
                //land keeps its color. The shaded sides are multiplied (darker, the color stays: never below 30 %), the
                //lit sides lightened a little with a soft curve (no washed out white); this is what was missing before:
                //the shadows went almost black and the light sides changed hardly at all
                float flatl = max(sin(alt),0.05);
                float f = max(0.0,0.6 * lmulti + 0.4 * lmain)/flatl;
                vec3 c = ec.rgb;
                if(f < 1.0)
                {
                    c *= mix(0.30,1.0,pow(f,0.8));
                }else
                {
                    float up = 0.45 * (1.0 - exp(-2.5 * (f - 1.0)));
                    c = c + (vec3(1.0) - c) * up;
                }
                // the alpha of the colors: Hide lowest
                color = vec4(clamp(c,0.0,1.0),ec.a);
            }else
            {
                color = vec4(vec3(clamp(0.06 + 0.94 * lmain,0.0,1.0)),1.0);
            }

            if(texcoordn.x < 0.0 || texcoordn.x > 1.0 ||texcoordn.y < 0.0 || texcoordn.y > 1.0 )
            {
                fragColor = vec4(0.975,0.975,0.975,0.0);
                discard;
            }else if(isnan(val))
            {
                fragColor = vec4(0.90,0.90,0.90,0.0);
                discard;
            }else
            {

                fragColor = vec4(color.rgb,color.a * alpha);
            }


        }else if(is_rgb > 0)
        {
            vec2 texcoordn;

            if(is_transformedf == 1)
            {
                texcoordn = GetTexCoordsWithTransform(texcoord);
            }else
            {
                texcoordn = GetTexCoords(texcoord);
            }

            // outside the image, or where the transformation of the coordinates has no valid value: nothing, not the
            //edge stretched
            if(isnan(texcoordn.x) || isnan(texcoordn.y) || texcoordn.x < -0.001 || texcoordn.x > 1.001 || texcoordn.y < -0.001 || texcoordn.y > 1.001)
            {
                discard;
            }
            fragColor = vec4(texture2D(tex,DataUV(texcoordn)).rgb,alpha);

        }else
        {

            //fragColor = vec4(texcoord.x,texcoord.y,0.0,1.0);
            //return;
            vec2 texcoordn;

            if(is_transformedf == 1)
            {
                texcoordn = GetTexCoordsWithTransform(texcoord);
            }else
            {
                texcoordn = GetTexCoords(texcoord);
            }

            float val = SampleVal(texcoordn);

            if(is_raw > 0)
            {

                if(texcoordn.x < 0.0 || texcoordn.x > 1.0 ||texcoordn.y < 0.0 || texcoordn.y > 1.0 )
                {
                  fragColor = vec4(-1e30f,-1e30f,-1e30f,0.0);
                }else if(isnan(val))
                {
                    fragColor = vec4(-1e30f,-1e30f,-1e30f,0.0);
                }else
                {
                    fragColor = vec4(val * zscale,val* zscale,val * zscale,1.0);
                }
            }else
            {
                float denom = max(h_max - h_min, 1e-12);
                float h_norm = clamp((val - h_min)/denom, 0.0, 1.0);

                vec4 color = GetColorFromRamp(h_norm);
                if(texcoordn.x < 0.0 || texcoordn.x > 1.0 ||texcoordn.y < 0.0 || texcoordn.y > 1.0 )
                {
                    fragColor = vec4(0.975,0.975,0.975,0.0);
                    discard;
                }else if(isnan(val))
                {
                    fragColor = vec4(0.90,0.90,0.90,0.0);
                    discard;
                }else
                {
                    float out_a = color.a * alpha;
                    if(out_a <= 0.0005)
                    {
                        discard;
                    }
                    fragColor = vec4(color.rgb,out_a);
                }


            }


        }


    //fragColor = vec4(1.0,0.5,0.0,1.0);

}


)"""";


inline const char *UIDRAW_VECTORFIELD_VS = R""""(
#version 400

layout(location = 0) in highp vec3 pos;
layout(location = 1) in highp vec2 texin;

out highp vec2 texcoord;

uniform mat4 matrix;

uniform float ul_sizex;
uniform float ul_sizey;
uniform float ul_transx;
uniform float ul_transy;

uniform float ul_tr_sizex;
uniform float ul_tr_sizey;
uniform float ul_tr_transx;
uniform float ul_tr_transy;

uniform float tr_sizex;
uniform float tr_sizey;
uniform float tr_transx;
uniform float tr_transy;

uniform float ug_windowsizex;
uniform float ug_windowsizey;
uniform float ug_windowtransx;
uniform float ug_windowtransy;

uniform int is_transformed;
// (offsets of the layer from the center of the window, in units of the window: worked out in double precision on the
// cpu, so tiles and cells far from the origin of the projection meet exactly, without seams)
uniform vec2 ul_off;
uniform vec2 ul_tr_off;
uniform vec2 ug_tr_rel;

void main() {
    vec4 posn = vec4(pos, 1.0) * matrix;
    if (is_transformed == 0) {
        posn.x = posn.x * (ul_sizex / ug_windowsizex) + ul_off.x;
        posn.y = posn.y * (ul_sizey / ug_windowsizey) + ul_off.y;
        texcoord = texin;
    } else {
        posn.x = posn.x * (ul_tr_sizex / ug_windowsizex) + ul_tr_off.x;
        posn.y = posn.y * (ul_tr_sizey / ug_windowsizey) + ul_tr_off.y;
        float rel_posx = (ug_tr_rel.x + (0.5 * posn.x) * ug_windowsizex) / (0.5 * tr_sizex);
        float rel_posy = (ug_tr_rel.y + (0.5 * posn.y) * ug_windowsizey) / (0.5 * tr_sizey);
        texcoord = vec2(0.5 + 0.5 * rel_posx, 0.5 + 0.5 * rel_posy);
    }
    gl_Position = posn;
}
)"""";

inline const char *UIDRAW_VECTORFIELD_FS = R""""(
#version 400

in highp vec2 texcoord;
layout(location = 0) out vec4 fragColor;

uniform sampler2D tex_vx;
uniform sampler2D tex_vy;
uniform vec2 data_frac = vec2(1.0); // the part of the textures with data (a streamed window fills the top left)
uniform sampler2D texX;
uniform sampler2D texY;

uniform int is_transformedf;
uniform float ul_sizex;
uniform float ul_sizey;
uniform float ul_transx;
uniform float ul_transy;
uniform float ul_pixx;
uniform float ul_pixy;
uniform float ul_pixdx;
uniform float ul_pixdy;

uniform float tile_size;
uniform float v_ref;
uniform float min_speed;
uniform float alpha;
uniform int flip_y;

const float PI = 3.1415927;
const float ARROW_HEAD_ANGLE = 45.0 * PI / 180.0;
const float ARROW_SHAFT_THICKNESS = 2.6;

// Signed distance arrow based on Morgan McGuire's 2D vector field visualization; p relative to the center of the arrow
float arrowDist(vec2 p, vec2 v, float tsize) {
    float mag_v = length(v);
    float mag_p = length(p);
    if (mag_v <= 0.0) {
        return 0.2 - mag_p;
    }
    vec2 dir_v = v / mag_v;
    mag_v = clamp(mag_v, 5.0, tsize * 0.95);
    v = dir_v * mag_v;
    // the arrow spans [-0.5*v, +0.5*v] around the center
    p += 0.5 * v;
    float headLen = clamp(mag_v * 0.34, 4.0, tsize * 0.2);
    float shaft = mix(1.6, ARROW_SHAFT_THICKNESS, clamp(mag_v / (tsize * 0.6), 0.0, 1.0));
    float dist = max(
        shaft / 4.0 -
            max(abs(dot(p, vec2(dir_v.y, -dir_v.x))),
                abs(dot(p, dir_v)) - mag_v + headLen * 0.5),
        min(0.0, dot(v - p, dir_v) - cos(ARROW_HEAD_ANGLE * 0.5) * length(v - p)) * 2.0 +
        min(0.0, dot(p, dir_v) + headLen - mag_v)
    );
    return dist;
}

vec2 sampleTransformedUV(vec2 tc) {
    vec2 texcoordn;
    if (is_transformedf != 0) {
        float xcoordtf = texture(texX, tc).r;
        float ycoordtf = texture(texY, tc).r;
        float ul_tlx = ul_transx - 0.5 * ul_sizex;
        float ul_tly = ul_transy - 0.5 * ul_sizey;
        texcoordn = vec2((xcoordtf - ul_tlx) / ul_sizex, (ycoordtf - ul_tly) / ul_sizey);
        texcoordn = vec2(texcoordn.x, 1.0 - texcoordn.y);
    } else {
        texcoordn = vec2(tc.x, 1.0 - tc.y);
    }
    if (ul_sizex < 0.0) {
        texcoordn.x = 1.0 - texcoordn.x;
    }
    if (ul_sizey < 0.0) {
        texcoordn.y = 1.0 - texcoordn.y;
    }
    return texcoordn;
}

void main() {
    float tsize = max(16.0, tile_size);
    vec2 fragCoord = gl_FragCoord.xy;
    //the arrows sit on a grid of the data (the cells of the map), not of the screen: they move with the map, and when
    //zooming the grid changes in steps of powers of two of the cells (about one arrow per tile_size pixels)
    vec2 uv0 = sampleTransformedUV(texcoord);
    vec2 ddx = dFdx(uv0);
    vec2 ddy = dFdy(uv0);
    float det = ddx.x * ddy.y - ddx.y * ddy.x;
    if (abs(det) < 1e-24) {
        discard;
    }
    float uvPerPx = sqrt(abs(det));
    vec2 cellUV = vec2(1.0 / max(1.0, ul_pixx), 1.0 / max(1.0, ul_pixy));
    float cells = tsize * uvPerPx / cellUV.x;
    float cellsSnap = exp2(floor(log2(max(1.0, cells)) + 0.5));
    vec2 tileUV = cellUV * cellsSnap;
    vec2 centerUV = (floor(uv0 / tileUV) + 0.5) * tileUV;
    //the center on the screen (the inverse of the derivatives of the data coordinates)
    vec2 duv = centerUV - uv0;
    vec2 dpx = vec2((duv.x * ddy.y - duv.y * ddy.x) / det, (ddx.x * duv.y - ddx.y * duv.x) / det);
    float tilePx = max(8.0, cellsSnap * cellUV.x / uvPerPx);
    if (centerUV.x < 0.0 || centerUV.x > 1.0 || centerUV.y < 0.0 || centerUV.y > 1.0) {
        discard;
    }
    vec2 uv = centerUV;

    float vx = texture(tex_vx, uv * data_frac).r;
    float vy = texture(tex_vy, uv * data_frac).r;
    if (isnan(vx) || isnan(vy) || abs(vx) > 1e15 || abs(vy) > 1e15) {
        discard;
    }
    if (flip_y != 0) {
        vy = -vy;
    }

    float mag = length(vec2(vx, vy));
    if (mag < min_speed) {
        discard;
    }

    //length and color by the speed (square root: slow and fast flow both readable)
    float ref = max(1e-4, v_ref);
    float tVis = sqrt(clamp(mag / ref, 0.0, 1.0));
    // the length follows the speed itself, so slow and fast flow differ clearly; the color its square root
    float lenPx = mix(tilePx * 0.14, tilePx * 0.95, clamp(mag / ref, 0.0, 1.0));
    vec2 vPx = (vec2(vx, vy) / mag) * lenPx;

    float dist = arrowDist(-dpx, vPx, tilePx);
    float fillA = clamp(1.0 + dist, 0.0, 1.0);
    float haloA = clamp(1.8 + dist, 0.0, 1.0);
    if (haloA <= 0.002) {
        discard;
    }

    // Color by speed: cyan-white -> yellow -> orange -> red, with subtle dark halo for contrast
    vec3 c0 = vec3(0.75, 0.96, 1.00);
    vec3 c1 = vec3(1.00, 0.92, 0.25);
    vec3 c2 = vec3(1.00, 0.48, 0.08);
    vec3 c3 = vec3(0.95, 0.12, 0.15);
    vec3 arrowCol = tVis < 0.35 ? mix(c0, c1, tVis / 0.35)
                  : (tVis < 0.70 ? mix(c1, c2, (tVis - 0.35) / 0.35)
                                 : mix(c2, c3, (tVis - 0.70) / 0.30));
    vec3 haloCol = vec3(0.04, 0.08, 0.18);
    vec3 col = mix(haloCol, arrowCol, fillA);
    fragColor = vec4(col, haloA * alpha);
}
)"""";



#endif
