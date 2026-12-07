#ifndef MAPRASTERLAYER_H
#define MAPRASTERLAYER_H


#include "../geospatial/map/map.h"
#include "../maplayerstyle.h"
#include "../mapdrawstate.h"
#include "mapgeolayer.h"
#include "maprasterdataprovider.h"
#include "rasterlayerbuffer.h"



//layer that handles the visualization of the georaster data
class MapRasterLayer : public MapGeoLayer
{
public:


    std::shared_ptr<RasterDataProvider>  m_RasterDataProvider;


    std::vector<std::shared_ptr<RasterGPUBuffer>> m_GPUBufferR; //used also for single pseudo-color or ldd/velocity y component and dualcolor
    std::vector<std::shared_ptr<RasterGPUBuffer>> m_GPUBufferG; //used also for dualcolor/velocity y compnent
    std::vector<std::shared_ptr<RasterGPUBuffer>> m_GPUBufferB; //used in rgb three band visualization
    std::vector<std::shared_ptr<RasterGPUBuffer>> m_GPUBufferA; //used in rga four band visualization

    std::vector<bool> m_GPUBufferRUsed; //used also for single pseudo-color or ldd/velocity y component and dualcolor
    std::vector<bool> m_GPUBufferGUsed; //used also for dualcolor/velocity y compnent
    std::vector<bool> m_GPUBufferBUsed; //used in rgb three band visualization
    std::vector<bool> m_GPUBufferAUsed; //used in rga four band visualization

    bool m_DoDirectReplaceBufferUpdate =false;
public:
    inline MapRasterLayer(GeoMapf m) : MapGeoLayer(GeoProjection::FromString(m.projectionstring()),BoundingBox(m.west(),m.west()+((double)m.nrCols() * m.cellSizeX()),m.north(),m.north() + ((double)m.Rows()) *m.cellSizeY() ))
    {
        GeoMapf * mh = new GeoMapf(std::move(m));
        m_RasterDataProvider = std::shared_ptr<RasterDataProvider>(new RasterDataProvider({{mh}},false,true));

    }
    inline MapRasterLayer(GeoMapf m, GeoMapf m2) : MapGeoLayer(GeoProjection::FromString(m.projectionstring()),BoundingBox(m.west(),m.west()+((double)m.nrCols() * m.cellSizeX()),m.north(),m.north() + ((double)m.Rows()) * m.cellSizeY()))
    {
        GeoMapf * mh1 = new GeoMapf(std::move(m));
        GeoMapf * mh2 = new GeoMapf(std::move(m2));
        m_RasterDataProvider = std::shared_ptr<RasterDataProvider>(new RasterDataProvider({{mh1,mh2}},true,true));
        m_Style.m_IsRasterDualVector = true;
    }
    inline MapRasterLayer(std::string file1, std::string file2) : MapGeoLayer()
    {
        m_RasterDataProvider = std::shared_ptr<RasterDataProvider>(new RasterDataProvider(std::vector<std::string>{file1,file2},true));
        if(m_RasterDataProvider)
        {
            SetProjection(m_RasterDataProvider->GetProjection());
            SetExtent(m_RasterDataProvider->GetBoundingBox());
        }
        m_Style.m_IsRasterDualVector = true;
    }
    inline MapRasterLayer(GeoMapf * m,GeoMapf * m2,GeoMapf *m3) : MapGeoLayer()
    {

    }
    inline MapRasterLayer(std::vector<GeoMapf *> timeseries) : MapGeoLayer()
    {

    }
    inline MapRasterLayer(std::vector<std::vector<GeoMapf *>> bandseries) : MapGeoLayer()
    {

    }
    inline MapRasterLayer(RasterDataProvider * m ) : MapGeoLayer(m->GetProjection(),m->GetBoundingBox())
    {
        m_RasterDataProvider = std::shared_ptr<RasterDataProvider>(m);
    }
    inline MapRasterLayer(std::string file ) : MapGeoLayer()
    {

    }

    virtual float MinimumLegendHeight() override{     return 0.0;  }
    virtual float MaximumLegendHeight() override{     return 0.0;  }
    virtual bool RequiresRedraw() override{   return false;   }

    void PrepareChannelBufferArray(std::vector<std::shared_ptr<RasterGPUBuffer>> & channelbufferarray, std::vector<bool> &used);
    void FillChannelBufferArray(std::vector<std::shared_ptr<RasterGPUBuffer>> & channelbufferarray,std::vector<bool> &used, GeoWindowState s,std::shared_ptr<GraphicsResourceManager> rm,std::shared_ptr<WorldGLTransformManager> crsmanager,int band = 0, bool can_async =true );
    void PrepareBuffers(GeoWindowState s,std::shared_ptr<GraphicsResourceManager> rm,std::shared_ptr<WorldGLTransformManager> crsmanager, bool can_async =true );

    virtual bool DirectReplace(std::vector<GeoMapf*>);

    inline virtual bool HasDirectReplace() override{ return true; }
    inline virtual std::string GetTypeName() override{ return "rasterlayer";}
    inline virtual bool IsHillshadeAble() override { return true; }
    virtual void OnDraw(GeoWindowState s,std::shared_ptr<WorldGLTransformManager> crsmanager,std::shared_ptr<GraphicsResourceManager> rm ) override;
    virtual void OnDraw3D(GeoWindowState s,std::shared_ptr<WorldGLTransformManager> crsmanager,std::shared_ptr<GraphicsResourceManager> rm ) override ;
    virtual void OnDrawGeo(std::shared_ptr<GLMSAARenderTarget> RenderTargetMain2D,GeoWindowState s,std::shared_ptr<WorldGLTransformManager> crsmanager,std::shared_ptr<GraphicsResourceManager> rm )  override;
    virtual void OnDrawGeoElevation(GeoWindowState s,std::shared_ptr<WorldGLTransformManager> crsmanager,std::shared_ptr<GraphicsResourceManager> rm )  override;
    virtual void OnDraw3DTransparantLayer(GeoWindowState s,std::shared_ptr<WorldGLTransformManager> crsmanager,std::shared_ptr<GraphicsResourceManager> rm )  override;
    virtual void OnPrepare(std::shared_ptr<WorldGLTransformManager> crsmanager,std::shared_ptr<GraphicsResourceManager> rm )  override;
    virtual void OnDestroy(GeoWindowState s,std::shared_ptr<WorldGLTransformManager> crsmanager,std::shared_ptr<GraphicsResourceManager> rm )  override;
    virtual void OnDrawLegend(GeoWindowState s,std::shared_ptr<WorldGLTransformManager> crsmanager,std::shared_ptr<GraphicsResourceManager> rm )  override;
    virtual void OnCRSChanged(GeoWindowState s,std::shared_ptr<WorldGLTransformManager> crsmanager,std::shared_ptr<GraphicsResourceManager> rm )  override;

    virtual std::vector<std::pair<std::string,std::string>> SampleInfo(LSMVector2 p) override;

    // the values (not the colors) of the first band for the view into a float target (no value: what the target had,
    // cleared to -1e30 by the caller); for the live difference of two rasters (fhcompare.h). Loads the data of the view
    // as the drawing does; the preparation of the frame (OnDraw) must have been called. False without data.
    bool DrawRaw(std::shared_ptr<GLMSAARenderTarget> target, GeoWindowState s, std::shared_ptr<WorldGLTransformManager> crsmanager, std::shared_ptr<GraphicsResourceManager> rm);

};
#endif

