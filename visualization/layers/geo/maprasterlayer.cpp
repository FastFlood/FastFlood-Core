
#include "maprasterlayer.h"
#include "../maplayerstyle.h"
#include "rasterlayerdrawutils.h"
#include "../../shaders/utilshaders.h"

bool MapRasterLayer::DirectReplace(std::vector<GeoMapf*> maps)
{

    //
    unsigned int bands = m_RasterDataProvider->GetBandCount();
    if(maps.size() == bands &&  m_RasterDataProvider->IsMemoryMap())
    {
        //(only maps of the same size: the data is copied cell by cell into the maps of the layer)
        for(unsigned int i = 0; i < bands; i++)
        {
            GeoMapf * own = m_RasterDataProvider->GetMemoryMap(i,0);
            if(maps[i] == nullptr || own == nullptr || own->nrRows() != maps[i]->nrRows() || own->nrCols() != maps[i]->nrCols())
            {
                return false;
            }
        }

        m_RasterDataProvider->DirectReplace({maps});
        SetProjection(m_RasterDataProvider->GetProjection());
        SetExtent(m_RasterDataProvider->GetBoundingBox());
        m_DoDirectReplaceBufferUpdate =true;
        return true;
    }else
    {
        return false;
    }
}


void MapRasterLayer::PrepareChannelBufferArray(std::vector<std::shared_ptr<RasterGPUBuffer>> & channelbufferarray, std::vector<bool> &cba_used )
{

    //if there are more than 1 buffer in this channel buffer array, remove if unused intill 1 is left
    //(never the last one: FillChannelBufferArray only updates the buffers there are, without one nothing is drawn again)

    for(int i = channelbufferarray.size() -1; i > -1 ; i--)
    {
        if(cba_used[i] == false && channelbufferarray.size() > 1){
            channelbufferarray.erase(channelbufferarray.begin() + i);
            cba_used.erase(cba_used.begin() + i);
        }
    }

    for(int i = channelbufferarray.size() -1; i > -1 ; i--)
    {
        cba_used[i] = false;
    }
}


void MapRasterLayer::FillChannelBufferArray(std::vector<std::shared_ptr<RasterGPUBuffer>> & channelbufferarray, std::vector<bool> & cba_used,GeoWindowState s,std::shared_ptr<GraphicsResourceManager> rm,std::shared_ptr<WorldGLTransformManager> crsmanager, int band, bool can_async )
{

    BoundingBox bbload = BoundingBox(s.map_crs_tlx,s.map_crs_brx,s.map_crs_bry,s.map_crs_tly);
    std::shared_ptr<WorldGLTransform> tf = crsmanager->Get(s.projection,GetProjection());
    if(tf)
    {
        if(!tf->IsGeneric() && tf->IsCreated())
        {
            bbload = tf->GetBoundingBoxTarget();
        }
    }


    //see if we can use an existing buffer
    for(int i = 0; i < channelbufferarray.size(); i++)
    {
        if(channelbufferarray[i]->IsOrGoingToBeApplicableForRegion(bbload) && !m_DoDirectReplaceBufferUpdate)
        {
            cba_used[i] = true;
        }
    }

    //if not, we add a buffer for this channell
    for(int i = 0; i < channelbufferarray.size(); i++)
    {
        if(!cba_used[i])
        {
            channelbufferarray[i]->UpdateTexture(bbload,m_RasterDataProvider,rm,band,0,can_async,m_DoDirectReplaceBufferUpdate);
            cba_used[i] = true;
        }
    }
}


void MapRasterLayer::PrepareBuffers(GeoWindowState s,std::shared_ptr<GraphicsResourceManager> rm, std::shared_ptr<WorldGLTransformManager> crsmanager, bool can_async )
{

    //if needed update the gpu buffers
    if(m_GPUBufferR.size() > 0)
    {
        FillChannelBufferArray(m_GPUBufferR,m_GPUBufferRUsed,s,rm,crsmanager,0, can_async);
    }
    if(m_GPUBufferG.size() > 0)
    {
        FillChannelBufferArray(m_GPUBufferG,m_GPUBufferGUsed,s,rm,crsmanager, 1, can_async);
    }
    if(m_GPUBufferB.size() > 0)
    {
        FillChannelBufferArray(m_GPUBufferB,m_GPUBufferBUsed,s,rm,crsmanager,2, can_async);
    }
    if(m_GPUBufferA.size() > 0)
    {
        FillChannelBufferArray(m_GPUBufferA,m_GPUBufferAUsed,s,rm,crsmanager,3, can_async);
    }

    m_DoDirectReplaceBufferUpdate =false;


}
//called at most once per frame:
void MapRasterLayer::OnDraw(GeoWindowState s,std::shared_ptr<WorldGLTransformManager> crsmanager,std::shared_ptr<GraphicsResourceManager> rm )
{
    //(the wide outer drawing of the 3D view is a second drawing in the same frame: the buffers are prepared once, by the
    //main drawing; preparing them here as well dropped them all before the main drawing could use them, so the raster
    //was not drawn in 3D)
    if(s.cascade)
    {
        return;
    }
    if(m_GPUBufferR.size() > 0)
    {
        PrepareChannelBufferArray(m_GPUBufferR,m_GPUBufferRUsed);
    }
    if(m_GPUBufferG.size() > 0)
    {
        PrepareChannelBufferArray(m_GPUBufferG,m_GPUBufferGUsed);
    }
    if(m_GPUBufferB.size() > 0)
    {
        PrepareChannelBufferArray(m_GPUBufferB,m_GPUBufferBUsed);
    }
    if(m_GPUBufferA.size() > 0)
    {
        PrepareChannelBufferArray(m_GPUBufferA,m_GPUBufferAUsed);
    }
}

void MapRasterLayer::OnDraw3D(GeoWindowState s,std::shared_ptr<WorldGLTransformManager> crsmanager,std::shared_ptr<GraphicsResourceManager> rm )
{




}
void MapRasterLayer::OnDrawGeo(std::shared_ptr<GLMSAARenderTarget> RenderTargetMain2D,GeoWindowState s,std::shared_ptr<WorldGLTransformManager> crsmanager,std::shared_ptr<GraphicsResourceManager> rm )
{
    BoundingBox bbload = BoundingBox(s.map_crs_tlx,s.map_crs_brx,s.map_crs_bry,s.map_crs_tly);
    std::shared_ptr<WorldGLTransform> tf = crsmanager->Get(s.projection,GetProjection());
    if(tf)
    {
        if(!tf->IsGeneric() && tf->IsCreated())
        {
            bbload = tf->GetBoundingBoxTarget();
        }
    }

    //(the wide outer drawing of the 3D view: the data that is loaded, nothing loaded for it)
    if(!s.cascade)
    {
        PrepareBuffers(s,rm,crsmanager);
    }

    std::shared_ptr<RasterGPUBuffer> BestBufferR = GetBestBuffer(m_GPUBufferR,bbload);
    std::shared_ptr<RasterGPUBuffer> BestBufferG = GetBestBuffer(m_GPUBufferG,bbload);
    //the style of the layer (colors, range, opacity) as it is now, so changes show right away
    MapLayerStyle style = m_Style;
    style.m_IsHS = style.m_IsHS || IsHillshade();
    if(style.m_IsRasterDualVector && BestBufferR && BestBufferG)
    {
        std::shared_ptr<WorldGLTransform> gltransform = crsmanager->Get(s.projection,this->GetProjection());
        Interval iv = BestBufferR->GetCurrentDataInterval();
        DrawVectorFieldBufferToScreen(
            RenderTargetMain2D,
            BestBufferR->GetGLTexture(),
            BestBufferG->GetGLTexture(),
            BestBufferR->GetCurrentBufferExtent(),
            style,
            rm,
            iv,
            gltransform,
            BestBufferR->GetCurrentOriginalRows(),
            BestBufferR->GetCurrentOriginalCols(),
            BestBufferR->GetCurrentOriginalDX(),
            BestBufferR->GetCurrentOriginalDY(),
            BoundingBox(s.map_crs_tlx,s.map_crs_brx,s.map_crs_bry,s.map_crs_tly),
            56.0f,0.01f,true,
            BestBufferR->GetDataFracX(),BestBufferR->GetDataFracY()
        );
        return;
    }
    //FF::cout << "has best buffer?  " << (BestBufferR? 1:0) << std::endl;
    if(BestBufferR)
    {
        BoundingBox bbmaporg = BestBufferR->GetCurrentMapExtent();
        Interval buffermapdatainterval = BestBufferR->GetCurrentDataInterval();
        //a raster read from its file as needed, in the adaptive terrain view or with a range that follows the view: the
        //range of the colors from the part that is loaded (about the view; in memory: UpdateAdaptiveTerrain does this
        //from the cells in view), unless a range was set by hand
        bool adaptive = style.m_IsHS && style.m_HSMode == 3;
        bool keep_range = style.m_RangeManual && !style.m_RangeFollowView;
        if((adaptive || style.m_RangeFollowView) && !keep_range)
        {
            std::vector<float> pct = BestBufferR->GetViewPercentiles();
            if(pct.size() == 101)
            {
                auto at = [&pct](double q)
                {
                    q = std::clamp(q,0.0,100.0);
                    int k = std::min(99,(int)(q));
                    double f = q - k;
                    return (double)(pct[k]) * (1.0 - f) + (double)(pct[k + 1]) * f;
                };
                double mn = at(style.m_RangeFollowView? style.m_RangePLow : 1.0);
                double mx = at(style.m_RangeFollowView? style.m_RangePHigh : 99.0);
                if(mx > mn)
                {
                    style.m_Intervalb1 = Interval(mn,mx);
                    m_Style.m_Intervalb1 = style.m_Intervalb1;
                    buffermapdatainterval = style.m_Intervalb1;
                }
            }
        }
        std::shared_ptr<WorldGLTransform> gltransform =  crsmanager->Get(s.projection,this->GetProjection());
        //cells as blocks or smooth
        if(BestBufferR->GetGLTexture())
        {
            //(bicubic is done in the shader from the cells themselves)
            GLenum f = style.m_Interpolation == 1? GL_LINEAR : GL_NEAREST;
            glad_glBindTexture(GL_TEXTURE_2D,BestBufferR->GetGLTexture()->m_texgl);
            glad_glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,f);
            glad_glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,f);
            glad_glBindTexture(GL_TEXTURE_2D,0);
        }
        DrawRasterBufferToScreen(
                    RenderTargetMain2D,BestBufferR->GetGLTexture(),BestBufferR->GetCurrentBufferExtent(),
                    bbload,style,rm,buffermapdatainterval,bbmaporg,gltransform,
                    false,
                    BestBufferR->GetCurrentOriginalRows(),BestBufferR->GetCurrentOriginalCols(),
                    BestBufferR->GetCurrentOriginalDX(),BestBufferR->GetCurrentOriginalDY(),
                    s.map_scr_pixwidth, s.map_scr_pixheight,
                    BoundingBox(s.map_crs_tlx,s.map_crs_brx,s.map_crs_bry,s.map_crs_tly),
                    BestBufferR->GetDataFracX(),BestBufferR->GetDataFracY()
                    );
    }


    /*
    std::shared_ptr<GLShader> program = rm->GetShaderFromStrings(UIDRAW_COPY_FS, UIDRAW_COPY_VS, true,"COPY");

    // bind shader
    glad_glUseProgram(program->m_program);

    // set project matrix
    int mat_loc = glad_glGetUniformLocation(program->m_program,"matrix");
    glad_glUniformMatrix4fv(mat_loc,1,GL_FALSE,g_unitmatrix);

    // now render stuff
    glad_glBindVertexArray(rm->GetUnitQuad()->m_vao);
    glad_glDrawElements(GL_TRIANGLES,6,GL_UNSIGNED_INT,0);
    glad_glBindVertexArray(0);
    */

}
bool MapRasterLayer::DrawRaw(std::shared_ptr<GLMSAARenderTarget> target, GeoWindowState s, std::shared_ptr<WorldGLTransformManager> crsmanager, std::shared_ptr<GraphicsResourceManager> rm)
{
    if(!m_RasterDataProvider || m_Style.m_IsRasterDualVector || m_GPUBufferR.empty())
    {
        return false;
    }
    BoundingBox bbload = BoundingBox(s.map_crs_tlx,s.map_crs_brx,s.map_crs_bry,s.map_crs_tly);
    std::shared_ptr<WorldGLTransform> tf = crsmanager->Get(s.projection,GetProjection());
    if(tf && !tf->IsGeneric() && tf->IsCreated())
    {
        bbload = tf->GetBoundingBoxTarget();
    }
    PrepareBuffers(s,rm,crsmanager);
    std::shared_ptr<RasterGPUBuffer> buf = GetBestBuffer(m_GPUBufferR,bbload);
    if(!buf || !buf->GetGLTexture())
    {
        return false;
    }
    //(the values themselves: no height scale, no hillshade, colors or transparency)
    MapLayerStyle style = m_Style;
    style.m_ZScale = 1.0;
    style.m_IsHS = false;
    style.m_IsRGB = false;
    style.m_IsLDD = false;
    style.m_transparency = 0.0;
    std::shared_ptr<WorldGLTransform> gltransform = crsmanager->Get(s.projection,this->GetProjection());
    DrawRasterBufferToScreen(target,buf->GetGLTexture(),buf->GetCurrentBufferExtent(),bbload,style,rm,buf->GetCurrentDataInterval(),
                             buf->GetCurrentMapExtent(),gltransform,true,
                             buf->GetCurrentOriginalRows(),buf->GetCurrentOriginalCols(),buf->GetCurrentOriginalDX(),buf->GetCurrentOriginalDY(),
                             s.map_scr_pixwidth,s.map_scr_pixheight,BoundingBox(s.map_crs_tlx,s.map_crs_brx,s.map_crs_bry,s.map_crs_tly),
                             buf->GetDataFracX(),buf->GetDataFracY());
    //(the cells themselves, not smoothed: no values mixed with the cells around them)
    glad_glBindTexture(GL_TEXTURE_2D,buf->GetGLTexture()->m_texgl);
    GLenum f = m_Style.m_Interpolation == 1? GL_LINEAR : GL_NEAREST;
    glad_glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,f);
    glad_glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,f);
    glad_glBindTexture(GL_TEXTURE_2D,0);
    return true;
}

void MapRasterLayer::OnDrawGeoElevation(GeoWindowState s,std::shared_ptr<WorldGLTransformManager> crsmanager,std::shared_ptr<GraphicsResourceManager> rm )
{




}
void MapRasterLayer::OnDraw3DTransparantLayer(GeoWindowState s,std::shared_ptr<WorldGLTransformManager> crsmanager,std::shared_ptr<GraphicsResourceManager> rm ){




}
void MapRasterLayer::OnPrepare(std::shared_ptr<WorldGLTransformManager> crsmanager,std::shared_ptr<GraphicsResourceManager> rm ){


    MapGeoLayer::OnPrepare(crsmanager,rm);


    //Initialize the GPU Buffers
    unsigned int bands = m_RasterDataProvider->GetBandCount();

    //at most 3 bands (for rgb) otherwise 2 (dual color/vector) or single (hillshade/pseudocolor)
    for(int i = 0; i < std::min(bands,(unsigned int)4); i++)
    {
        GeoMapProps props = m_RasterDataProvider->GetBandProps(i);
        unsigned int sx = props.sizex;
        unsigned int sy = props.sizey;

        //tell the buffer to uplaod the data for the current view
        if(i == 0)
        {
            m_GPUBufferR.push_back(std::unique_ptr<RasterGPUBuffer>(new RasterGPUBuffer()));
            m_GPUBufferRUsed.push_back(true);
        }
        if(i == 1)
        {
            m_GPUBufferG.push_back(std::unique_ptr<RasterGPUBuffer>(new RasterGPUBuffer()));
            m_GPUBufferGUsed.push_back(true);
        }
        if(i == 2)
        {
            m_GPUBufferB.push_back(std::unique_ptr<RasterGPUBuffer>(new RasterGPUBuffer()));
            m_GPUBufferBUsed.push_back(true);
        }
        if(i == 3)
        {
            m_GPUBufferA.push_back(std::unique_ptr<RasterGPUBuffer>(new RasterGPUBuffer()));
            m_GPUBufferAUsed.push_back(true);
        }
    }

}
void MapRasterLayer::OnDestroy(GeoWindowState s,std::shared_ptr<WorldGLTransformManager> crsmanager,std::shared_ptr<GraphicsResourceManager> rm ){




}
void MapRasterLayer::OnDrawLegend(GeoWindowState s,std::shared_ptr<WorldGLTransformManager> crsmanager,std::shared_ptr<GraphicsResourceManager> rm ){




}
void MapRasterLayer::OnCRSChanged(GeoWindowState s,std::shared_ptr<WorldGLTransformManager> crsmanager,std::shared_ptr<GraphicsResourceManager> rm ){




}


std::vector<std::pair<std::string,std::string>> MapRasterLayer::SampleInfo(LSMVector2 p)
{
    std::vector<std::pair<std::string,std::string>> ret;
    if(!this->GetExtent().Contains(p.x,p.y))
    {
        return ret;
    }
    if(m_RasterDataProvider)
    {
         size_t nbands = m_RasterDataProvider->GetBandCount();
         for(size_t i = 0; i < nbands; i++)
         {

             double val = m_RasterDataProvider->GetValueAtLocation(p,FH_RASTER_SAMPLE_NEAREST,i);
             ret.push_back(std::make_pair<std::string,std::string>("b"+to_string<int>(i),to_string<double>(val)));
         }
    }
    return ret;

}


