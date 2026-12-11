#ifndef FHWEATHERLAYER_H
#define FHWEATHERLAYER_H

/*
 * The layer of the weather view (ui/fhweatherui.cpp): a color image of a forecast on a longitude/latitude extent,
 * replaced as the time or the region of the view changes (only on the thread of the frames).
 */

#include "../../../common/defines.h"

#if FF_HAS_VISUAL

#include <memory>
#include <algorithm>
#include "mapgeolayer.h"
#include "rasterlayerdrawutils.h"
#include "../../../util/Image.h"

class FHWeatherLayer : public MapGeoLayer
{
    std::shared_ptr<Image> m_Image;
    std::shared_ptr<GLTexture> m_Texture;
    BoundingBox m_Extent;
    int m_Cols = 0, m_Rows = 0;

public:
    inline FHWeatherLayer() : MapGeoLayer(GeoProjection::GetFromEPSG(4326),BoundingBox(-180.0,180.0,-85.0,85.0))
    {
        m_IsGeo = true;
        m_Style.m_IsRGB = true;
        m_Extent = BoundingBox(-180.0,180.0,-85.0,85.0);
    }

    // a new picture (rgba, rows from the north, malloc'ed: the layer frees it) over a longitude/latitude extent
    void Set(unsigned char * rgba, int cols, int rows, double west, double east, double south, double north)
    {
        if(rgba == nullptr || cols < 1 || rows < 1)
        {
            return;
        }
        m_Image = std::make_shared<Image>(rgba,4,(unsigned int)(cols),(unsigned int)(rows));
        m_Cols = cols;
        m_Rows = rows;
        m_Extent = BoundingBox(west,east,south,north);
        SetExtent(m_Extent);
        m_Texture.reset();
    }
    bool HasPicture() const { return m_Image != nullptr; }

    inline virtual std::string GetTypeName() override { return "weatherlayer"; }

    virtual void OnDrawGeo(std::shared_ptr<GLMSAARenderTarget> RenderTargetMain2D,GeoWindowState s,std::shared_ptr<WorldGLTransformManager> crsmanager,std::shared_ptr<GraphicsResourceManager> rm) override
    {
        if(!m_Texture && m_Image)
        {
            m_Texture = rm->GetTextureRGBA8FromImage(m_Image);
        }
        if(!m_Texture)
        {
            return;
        }
        BoundingBox bbload = BoundingBox(s.map_crs_tlx,s.map_crs_brx,s.map_crs_bry,s.map_crs_tly);
        std::shared_ptr<WorldGLTransform> tf = crsmanager->Get(s.projection,GetProjection());
        if(tf && !tf->IsGeneric() && tf->IsCreated())
        {
            bbload = tf->GetBoundingBoxTarget();
        }
        MapLayerStyle style = m_Style;
        style.m_IsRGB = true;
        double dx = m_Extent.GetSizeX()/std::max(1,m_Cols), dy = m_Extent.GetSizeY()/std::max(1,m_Rows);
        DrawRasterBufferToScreen(RenderTargetMain2D,m_Texture,m_Extent,bbload,style,rm,Interval(0.0,1.0),m_Extent,tf,false,
                                 m_Cols,m_Rows,dx,dy,s.map_scr_pixwidth,s.map_scr_pixheight,
                                 BoundingBox(s.map_crs_tlx,s.map_crs_brx,s.map_crs_bry,s.map_crs_tly));
    }
};

#endif // FF_HAS_VISUAL
#endif // FHWEATHERLAYER_H
