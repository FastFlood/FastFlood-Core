#ifndef RASTERLAYERDRAWUTILS_H
#define RASTERLAYERDRAWUTILS_H


#include "../common/defines.h"
#if FF_HAS_VISUAL

#include "../geospatial/shape/boundingbox.h"
#include "maprasterlayer.h"
#include "../maplayerstyle.h"
#include "../../gl/glrendertarget.h"
#include "../../gl/gltexture.h"
#include "../../gl/glshader.h"
#include "../../shaders/maprastershaders.h"

enum RASTERLAYERMEMORYTYPE
{
    DRAW_DIRECTGPU,
    DRAW_BUFFER
};

inline void DrawRasterBufferToScreenSinglePseudoColor(std::shared_ptr<GLMSAARenderTarget> rendertarget, unsigned int GLTextR, BoundingBox bufferextent, BoundingBox Screen)
{



}


// the place of a layer in the window for the vertex shaders of the rasters (ul_off, ul_tr_off, ug_tr_rel): the
// differences of large coordinates (web mercator is up to 2e7 m) are taken here in double precision; in the shader in
// single precision they were off by up to a meter, a pixel when zoomed in, which showed as seams between map tiles
inline void FHSetRasterOffsets(unsigned int program, const BoundingBox & bufferextent, const BoundingBox & screen, const std::shared_ptr<WorldGLTransform> & gltransform)
{
    double sx = screen.GetSizeX() != 0.0? screen.GetSizeX() : 1.0, sy = screen.GetSizeY() != 0.0? screen.GetSizeY() : 1.0;
    glad_glUniform2f(glad_glGetUniformLocation(program,"ul_off"),(float)(2.0 * (bufferextent.GetCenterX() - screen.GetCenterX())/sx),(float)(2.0 * (bufferextent.GetCenterY() - screen.GetCenterY())/sy));
    float trx = 0.0f, try_ = 0.0f, relx = 0.0f, rely = 0.0f;
    if(gltransform != nullptr && !gltransform->IsGeneric())
    {
        if(std::shared_ptr<GeoCoordTransformer> tr = gltransform->GetTransformerInv())
        {
            BoundingBox bt = tr->Transform(bufferextent);
            trx = (float)(2.0 * (bt.GetCenterX() - screen.GetCenterX())/sx);
            try_ = (float)(2.0 * (bt.GetCenterY() - screen.GetCenterY())/sy);
        }
        BoundingBox b = gltransform->GetBoundingBox();
        relx = (float)(screen.GetCenterX() - b.GetCenterX());
        rely = (float)(screen.GetCenterY() - b.GetCenterY());
    }
    glad_glUniform2f(glad_glGetUniformLocation(program,"ul_tr_off"),trx,try_);
    glad_glUniform2f(glad_glGetUniformLocation(program,"ug_tr_rel"),relx,rely);
}

inline void DrawRasterBufferToScreen(std::shared_ptr<GLMSAARenderTarget> rendertarget,
                                     std::shared_ptr<GLTexture> texture,
                                     BoundingBox bufferextent,
                                     BoundingBox Screen,
                                     MapLayerStyle s,
                                     std::shared_ptr<GraphicsResourceManager> rm,
                                     Interval buffermapdatainterval,
                                     BoundingBox bbmaporg,
                                     std::shared_ptr<WorldGLTransform> gltransform,
                                     bool rawval,
                                     int rowsorg,
                                     int colsorg,
                                     float dxorg,
                                     float dyorg,
                                     float scr_pixwidth,
                                     float scr_pixheight,
                                     BoundingBox screen_org,
                                     float data_frac_x = 1.0f,
                                     float data_frac_y = 1.0f)
{
    if(rendertarget)
    {
        rendertarget->SetPrimaryAsTarget();
    }
    std::shared_ptr<GLShader> program = rm->GetShaderFromStrings(UIDRAW_RASTER_FS, UIDRAW_RASTER_VS, true,"MAPDRAWSHADER");
    //Get style
    BoundingBox b = bufferextent;

    float hmax = buffermapdatainterval.GetMax();
    float hmin = buffermapdatainterval.GetMin();

    if(!(s.m_Intervalb1.GetMax()  == 0.0f && s.m_Intervalb1.GetMin()  == 0.0f) && s.m_Intervalb1.GetMax()  > s.m_Intervalb1.GetMin() )
    {
        hmax = s.m_Intervalb1.GetMax() ;
        hmin = s.m_Intervalb1.GetMin() ;
    }
    if(hmax <= hmin)
    {
        hmax = hmin + 1.0f;
    }

    //layer geometry
    float l_width = b.GetSizeX();
    float l_height = b.GetSizeY();
    float l_cx = b.GetCenterX();
    float l_cy = b.GetCenterY();

    // bind shader
    glad_glUseProgram(program->m_program);

    //if transform, we want to warp our bounding box as well
    if(gltransform != nullptr)
    {
        if(!gltransform->IsGeneric())
        {
            std::shared_ptr<GeoCoordTransformer> tr = gltransform->GetTransformerInv();
            if(tr)
            {
                BoundingBox btransf = tr->Transform(bufferextent);

                glad_glUniform1f(glad_glGetUniformLocation(program->m_program,"ul_tr_sizex"),btransf.GetSizeX());
                glad_glUniform1f(glad_glGetUniformLocation(program->m_program,"ul_tr_sizey"),btransf.GetSizeY());
                glad_glUniform1f(glad_glGetUniformLocation(program->m_program,"ul_tr_transx"),btransf.GetCenterX());
                glad_glUniform1f(glad_glGetUniformLocation(program->m_program,"ul_tr_transy"),btransf.GetCenterY());
            }

        }
    }

    // get uniform locations

    int h_max_loc = glad_glGetUniformLocation(program->m_program,"h_max");
    int h_min_loc = glad_glGetUniformLocation(program->m_program,"h_min");
    int mat_loc = glad_glGetUniformLocation(program->m_program,"matrix");
    int tex_loc = glad_glGetUniformLocation(program->m_program,"tex");
    int tex_x_loc = glad_glGetUniformLocation(program->m_program,"texX");
    int tex_y_loc = glad_glGetUniformLocation(program->m_program,"texY");
    int islegend_loc = glad_glGetUniformLocation(program->m_program,"is_legend");
    int alpha_loc = glad_glGetUniformLocation(program->m_program,"alpha");
    int istransformed_loc = glad_glGetUniformLocation(program->m_program,"is_transformed");
    int istransformedf_loc = glad_glGetUniformLocation(program->m_program,"is_transformedf");
    int israw_loc = glad_glGetUniformLocation(program->m_program,"is_raw");
    int ishs_loc = glad_glGetUniformLocation(program->m_program,"is_hs");
    int hsa1_loc = glad_glGetUniformLocation(program->m_program,"hs_angle1");
    int hsa2_loc = glad_glGetUniformLocation(program->m_program,"hs_angle2");

    glad_glUniform1f(hsa1_loc,s.m_HSAngleHor);
    glad_glUniform1f(hsa2_loc,s.m_HSAngleVer);
    glad_glUniform1i(ishs_loc,s.m_IsHS? 1:0);
    glad_glUniform1i(glad_glGetUniformLocation(program->m_program,"hs_mode"),s.m_HSMode);
    glad_glUniform1i(glad_glGetUniformLocation(program->m_program,"interp_mode"),std::clamp(s.m_Interpolation,0,2));
    //(the part of the texture with the data: a streamed window fills its top left)
    glad_glUniform2f(glad_glGetUniformLocation(program->m_program,"data_frac"),std::clamp(data_frac_x,1e-6f,1.0f),std::clamp(data_frac_y,1e-6f,1.0f));
    {
        //meters per unit of the coordinates: longitude and latitude (a layer in degrees) need a scale for the slopes
        float mpux = 1.0f, mpuy = 1.0f;
        if(std::fabs(dxorg) < 0.05 && std::fabs(l_cx) <= 360.0 && std::fabs(l_cy) <= 90.0 && l_width <= 400.0f)
        {
            mpuy = 110540.0f;
            mpux = (float)(111320.0 * std::max(0.05,std::cos(l_cy * 3.14159265358979/180.0)));
        }
        glad_glUniform1f(glad_glGetUniformLocation(program->m_program,"hs_mpux"),mpux);
        glad_glUniform1f(glad_glGetUniformLocation(program->m_program,"hs_mpuy"),mpuy);
        //the vertical exaggeration; the adaptive terrain view adds one for the relief in view: from the cells in view
        //(UpdateAdaptiveTerrain, data in memory), else from the cells that are drawn now (a raster read from its file
        //as needed: the loaded part is about the view). A relief of 5 % of the width shows as it is, less gets more.
        double z = s.m_HSZ > 0.0? s.m_HSZ : 1.0;
        if(s.m_HSMode == 3)
        {
            double auto_z = s.m_HSAutoZ;
            if(!(auto_z > 0.0))
            {
                double width_m = std::fabs((double)(l_width) * mpux);
                double relief = std::max(0.25,(double)(buffermapdatainterval.GetMax()) - (double)(buffermapdatainterval.GetMin()));
                auto_z = std::isfinite(width_m) && width_m > 0.0? std::clamp(0.05 * width_m/relief,1.0,12.0) : 1.0;
            }
            z *= auto_z;
        }
        glad_glUniform1f(glad_glGetUniformLocation(program->m_program,"hs_z"),(float)(z));
    }

    glad_glUniform1i(glad_glGetUniformLocation(program->m_program,"is_rgb"),s.m_IsRGB? 1:0);
    glad_glUniform1i(glad_glGetUniformLocation(program->m_program,"is_ldd"),s.m_IsLDD? 1:0);
    glad_glUniform1f(glad_glGetUniformLocation(program->m_program,"ul_sizex"),l_width);
    glad_glUniform1f(glad_glGetUniformLocation(program->m_program,"ul_sizey"),l_height);
    glad_glUniform1f(glad_glGetUniformLocation(program->m_program,"ul_pixx"),(float)(colsorg));
    glad_glUniform1f(glad_glGetUniformLocation(program->m_program,"ul_pixy"),(float)(rowsorg));
    glad_glUniform1f(glad_glGetUniformLocation(program->m_program,"ul_pixdx"),(float)(dxorg));
    glad_glUniform1f(glad_glGetUniformLocation(program->m_program,"ul_pixdy"),(float)(dyorg));
    glad_glUniform1f(glad_glGetUniformLocation(program->m_program,"ul_transx"),l_cx);
    glad_glUniform1f(glad_glGetUniformLocation(program->m_program,"ul_transy"),l_cy);


    glad_glUniform1f(glad_glGetUniformLocation(program->m_program,"ug_windowpixsizex"),scr_pixwidth);
    glad_glUniform1f(glad_glGetUniformLocation(program->m_program,"ug_windowpixsizey"),scr_pixheight);
    glad_glUniform1f(glad_glGetUniformLocation(program->m_program,"ug_windowsizex"),screen_org.GetSizeX());
    glad_glUniform1f(glad_glGetUniformLocation(program->m_program,"ug_windowsizey"),screen_org.GetSizeY());
    glad_glUniform1f(glad_glGetUniformLocation(program->m_program,"ug_windowhwration"),scr_pixheight/std::max(1.0f,scr_pixwidth));
    glad_glUniform1f(glad_glGetUniformLocation(program->m_program,"ug_windowtransx"),screen_org.GetCenterX());
    glad_glUniform1f(glad_glGetUniformLocation(program->m_program,"ug_windowtransy"),screen_org.GetCenterY());
    glad_glUniform1f(glad_glGetUniformLocation(program->m_program,"ug_scrwidth"),scr_pixwidth);
    glad_glUniform1f(glad_glGetUniformLocation(program->m_program,"ug_scrheight"),scr_pixheight);
    FHSetRasterOffsets(program->m_program,bufferextent,screen_org,gltransform);


    for(int i = 0; i <GRADIENT_NCOLORS; i++)
    {
        std::string is = to_string<int>(i);
        int colorstop_i_loc = glad_glGetUniformLocation(program->m_program,std::string("colorstop_"+ is).c_str());
        int colorstop_ci_loc = glad_glGetUniformLocation(program->m_program,std::string("colorstop_c"+ is).c_str());

        if(i < s.m_ColorGradientb1.m_Gradient_Stops.size())
        {
            glad_glUniform1f(colorstop_i_loc,s.m_ColorGradientb1.m_Gradient_Stops[i]);
            ColorF c = s.m_ColorGradientb1.m_Gradient_Colors[i];
            glad_glUniform4f(colorstop_ci_loc,c.r,c.g,c.b,c.a);
        }else {
            glad_glUniform1f(colorstop_i_loc,1e30f);
            glad_glUniform4f(colorstop_ci_loc,1.0,1.0,1.0,1.0);
        }
    }


    // bind texture
    glad_glUniform1i(tex_loc,0);
    glad_glActiveTexture(GL_TEXTURE0);
    glad_glBindTexture(GL_TEXTURE_2D,texture->m_texgl);

    if(gltransform != nullptr)
    {
        if(!gltransform->IsGeneric())
        {
            BoundingBox b = gltransform->GetBoundingBox();

            glad_glUniform1f(glad_glGetUniformLocation(program->m_program,"tr_sizex"),b.GetSizeX());
            glad_glUniform1f(glad_glGetUniformLocation(program->m_program,"tr_sizey"),b.GetSizeY());
            glad_glUniform1f(glad_glGetUniformLocation(program->m_program,"tr_transx"),b.GetCenterX());
            glad_glUniform1f(glad_glGetUniformLocation(program->m_program,"tr_transy"),b.GetCenterY());

            glad_glUniform1i(istransformed_loc,1);
            glad_glUniform1i(istransformedf_loc,1);

            glad_glUniform1i(tex_x_loc,1);
            glad_glActiveTexture(GL_TEXTURE1);
            glad_glBindTexture(GL_TEXTURE_2D,gltransform->GetTextureX()->m_texgl);

            glad_glUniform1i(tex_y_loc,2);
            glad_glActiveTexture(GL_TEXTURE2);
            glad_glBindTexture(GL_TEXTURE_2D,gltransform->GetTextureY()->m_texgl);
        }else {

            glad_glUniform1i(istransformed_loc,0);
            glad_glUniform1i(istransformedf_loc,0);
        }

    }else
    {
        glad_glUniform1i(istransformed_loc,0);
        glad_glUniform1i(istransformedf_loc,0);
    }

    //put a seperate scale for dem 3D vis vs 2D hillshading?
    glad_glUniform1f(glad_glGetUniformLocation(program->m_program,"zscale"),rawval?s.m_ZScale:s.m_ZScale);

    if(rawval)
    {
        glad_glUniform1i(tex_loc,0);
        glad_glActiveTexture(GL_TEXTURE0);
        glad_glBindTexture(GL_TEXTURE_2D,texture->m_texgl);
        glad_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glad_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);

        glad_glUniform1i(israw_loc,1);
    }else {
        glad_glUniform1i(israw_loc,0);
    }


    glad_glUniform1f(h_max_loc,hmax);
    glad_glUniform1f(h_min_loc,hmin);

    // set project matrix
    glad_glUniformMatrix4fv(mat_loc,1,GL_FALSE,g_unitmatrix);
    glad_glUniform1i(islegend_loc,0);
    glad_glUniform1f(alpha_loc,1.0f-s.m_transparency );

    // now render stuff
    glad_glEnable(GL_BLEND);
    glad_glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glad_glBindVertexArray(rm->GetUnitQuad()->m_vao);
    glad_glDrawElements(GL_TRIANGLES,6,GL_UNSIGNED_INT,0);
    glad_glBindVertexArray(0);

    if(rawval)
    {
        glad_glBindTexture(GL_TEXTURE_2D,texture->m_texgl);
        glad_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glad_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);

    }


}

inline void DrawVectorFieldBufferToScreen(std::shared_ptr<GLMSAARenderTarget> rendertarget,
                                          std::shared_ptr<GLTexture> tex_vx,
                                          std::shared_ptr<GLTexture> tex_vy,
                                          BoundingBox bufferextent,
                                          MapLayerStyle s,
                                          std::shared_ptr<GraphicsResourceManager> rm,
                                          Interval buffermapdatainterval,
                                          std::shared_ptr<WorldGLTransform> gltransform,
                                          int rowsorg,
                                          int colsorg,
                                          float dxorg,
                                          float dyorg,
                                          BoundingBox screen_org,
                                          float tile_size = 56.0f,
                                          float min_speed = 0.01f,
                                          bool flip_y = true,
                                          float data_frac_x = 1.0f,
                                          float data_frac_y = 1.0f)
{
    if(!tex_vx || !tex_vy)
    {
        return;
    }
    if(rendertarget)
    {
        rendertarget->SetPrimaryAsTarget();
    }
    std::shared_ptr<GLShader> program = rm->GetShaderFromStrings(UIDRAW_VECTORFIELD_FS, UIDRAW_VECTORFIELD_VS, true, "MAPVECTORFIELDSHADER");

    float vref = buffermapdatainterval.GetMax();
    if(!(s.m_Intervalb1.GetMax() == 0.0f && s.m_Intervalb1.GetMin() == 0.0f) && s.m_Intervalb1.GetMax() > s.m_Intervalb1.GetMin())
    {
        vref = s.m_Intervalb1.GetMax();
    }else
    {
        //(the largest speed of the view, between 0.5 and 5 m/s: faster flow is the longest and reddest arrow)
        vref = std::max(0.5f, std::min(5.0f, vref));
    }
    if(!(vref > 0.01f) || !std::isfinite(vref))
    {
        vref = 2.0f;
    }

    glad_glUseProgram(program->m_program);
    glad_glUniform2f(glad_glGetUniformLocation(program->m_program,"data_frac"),std::clamp(data_frac_x,1e-6f,1.0f),std::clamp(data_frac_y,1e-6f,1.0f));

    if(gltransform != nullptr && !gltransform->IsGeneric())
    {
        std::shared_ptr<GeoCoordTransformer> tr = gltransform->GetTransformerInv();
        if(tr)
        {
            BoundingBox btransf = tr->Transform(bufferextent);
            glad_glUniform1f(glad_glGetUniformLocation(program->m_program,"ul_tr_sizex"),btransf.GetSizeX());
            glad_glUniform1f(glad_glGetUniformLocation(program->m_program,"ul_tr_sizey"),btransf.GetSizeY());
            glad_glUniform1f(glad_glGetUniformLocation(program->m_program,"ul_tr_transx"),btransf.GetCenterX());
            glad_glUniform1f(glad_glGetUniformLocation(program->m_program,"ul_tr_transy"),btransf.GetCenterY());
        }
    }

    glad_glUniform1f(glad_glGetUniformLocation(program->m_program,"ul_sizex"),bufferextent.GetSizeX());
    glad_glUniform1f(glad_glGetUniformLocation(program->m_program,"ul_sizey"),bufferextent.GetSizeY());
    glad_glUniform1f(glad_glGetUniformLocation(program->m_program,"ul_pixx"),(float)(colsorg));
    glad_glUniform1f(glad_glGetUniformLocation(program->m_program,"ul_pixy"),(float)(rowsorg));
    glad_glUniform1f(glad_glGetUniformLocation(program->m_program,"ul_pixdx"),(float)(dxorg));
    glad_glUniform1f(glad_glGetUniformLocation(program->m_program,"ul_pixdy"),(float)(dyorg));
    glad_glUniform1f(glad_glGetUniformLocation(program->m_program,"ul_transx"),bufferextent.GetCenterX());
    glad_glUniform1f(glad_glGetUniformLocation(program->m_program,"ul_transy"),bufferextent.GetCenterY());

    glad_glUniform1f(glad_glGetUniformLocation(program->m_program,"ug_windowsizex"),screen_org.GetSizeX());
    glad_glUniform1f(glad_glGetUniformLocation(program->m_program,"ug_windowsizey"),screen_org.GetSizeY());
    glad_glUniform1f(glad_glGetUniformLocation(program->m_program,"ug_windowtransx"),screen_org.GetCenterX());
    glad_glUniform1f(glad_glGetUniformLocation(program->m_program,"ug_windowtransy"),screen_org.GetCenterY());
    FHSetRasterOffsets(program->m_program,bufferextent,screen_org,gltransform);

    glad_glUniform1i(glad_glGetUniformLocation(program->m_program,"tex_vx"),0);
    glad_glActiveTexture(GL_TEXTURE0);
    glad_glBindTexture(GL_TEXTURE_2D,tex_vx->m_texgl);
    glad_glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
    glad_glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);

    glad_glUniform1i(glad_glGetUniformLocation(program->m_program,"tex_vy"),1);
    glad_glActiveTexture(GL_TEXTURE1);
    glad_glBindTexture(GL_TEXTURE_2D,tex_vy->m_texgl);
    glad_glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
    glad_glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);

    int istransformed_loc = glad_glGetUniformLocation(program->m_program,"is_transformed");
    int istransformedf_loc = glad_glGetUniformLocation(program->m_program,"is_transformedf");
    if(gltransform != nullptr && !gltransform->IsGeneric())
    {
        BoundingBox b = gltransform->GetBoundingBox();
        glad_glUniform1f(glad_glGetUniformLocation(program->m_program,"tr_sizex"),b.GetSizeX());
        glad_glUniform1f(glad_glGetUniformLocation(program->m_program,"tr_sizey"),b.GetSizeY());
        glad_glUniform1f(glad_glGetUniformLocation(program->m_program,"tr_transx"),b.GetCenterX());
        glad_glUniform1f(glad_glGetUniformLocation(program->m_program,"tr_transy"),b.GetCenterY());
        glad_glUniform1i(istransformed_loc,1);
        glad_glUniform1i(istransformedf_loc,1);
        glad_glUniform1i(glad_glGetUniformLocation(program->m_program,"texX"),2);
        glad_glActiveTexture(GL_TEXTURE2);
        glad_glBindTexture(GL_TEXTURE_2D,gltransform->GetTextureX()->m_texgl);
        glad_glUniform1i(glad_glGetUniformLocation(program->m_program,"texY"),3);
        glad_glActiveTexture(GL_TEXTURE3);
        glad_glBindTexture(GL_TEXTURE_2D,gltransform->GetTextureY()->m_texgl);
    }else
    {
        glad_glUniform1i(istransformed_loc,0);
        glad_glUniform1i(istransformedf_loc,0);
    }

    glad_glUniformMatrix4fv(glad_glGetUniformLocation(program->m_program,"matrix"),1,GL_FALSE,g_unitmatrix);
    glad_glUniform1f(glad_glGetUniformLocation(program->m_program,"tile_size"),tile_size);
    glad_glUniform1f(glad_glGetUniformLocation(program->m_program,"v_ref"),vref);
    glad_glUniform1f(glad_glGetUniformLocation(program->m_program,"min_speed"),min_speed);
    glad_glUniform1f(glad_glGetUniformLocation(program->m_program,"alpha"),1.0f - (float)s.m_transparency);
    glad_glUniform1i(glad_glGetUniformLocation(program->m_program,"flip_y"),flip_y? 1 : 0);

    glad_glEnable(GL_BLEND);
    glad_glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glad_glBindVertexArray(rm->GetUnitQuad()->m_vao);
    glad_glDrawElements(GL_TRIANGLES,6,GL_UNSIGNED_INT,0);
    glad_glBindVertexArray(0);
    glad_glActiveTexture(GL_TEXTURE0);
}

#endif



#endif // RASTERLAYERDRAWUTILS_H
