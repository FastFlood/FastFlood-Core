#ifndef MAPVECTORLAYER_H
#define MAPVECTORLAYER_H


#include "defines.h"
#if FF_HAS_VISUAL

#include "map/map.h"
#include "../maplayerstyle.h"
#include "../mapdrawstate.h"
#include "mapgeolayer.h"
#include "mapvectordataprovider.h"
#include "shape/shapefile.h"
#include "shape/vectorgeometrylist.h"
#include "vectorlayerbuffer.h"
#include "fhvectortiledraw.h"
#include "fhvectorextrude.h"


// a vector layer on the map: shapes in memory, or a large file drawn from its display cache (VectorDataProvider)
class MapVectorLayer : public MapGeoLayer
{
public:
    std::shared_ptr<VectorDataProvider>  m_VectorDataProvider;

    // the shapes changed (editing, tools): the drawing is made again
    bool m_DoDirectReplaceBufferUpdate =false;
    std::unique_ptr<FHExtrusion> m_Extrusion;     // the shapes standing up in the 3D view (style m_Extrude3D)

private:
    VectorShapesDraw m_ShapesDraw;                // the shapes in memory (a large layer: its working set)
    VectorShapesDraw m_OverlayDraw;               // a large layer: the features changed since its cache was made
    std::unique_ptr<FHVectorTileDraw> m_Tiles;    // a large layer: the tiles of its display cache
    uint64_t m_ShapesVersion = 1;
    bool m_LargeExtentSet = false;
    std::shared_ptr<GeoCoordTransformer> m_ViewToData;   // a large layer: the map to its data, for its working set
    std::string m_ViewToDataKey;

    void DrawLarge(std::shared_ptr<GLMSAARenderTarget> target, GeoWindowState s, const BoundingBox & view);

public:
    inline MapVectorLayer(ShapeFile m) : MapGeoLayer(m.GetProjection(),m.GetAndCalcBoundingBox())
    {
        ShapeFile * mh = new ShapeFile(std::move(m));
        m_VectorDataProvider = std::make_shared<VectorDataProvider>(std::vector<ShapeFile *>{mh},true);
    }
    inline MapVectorLayer(ShapeFile *m) : MapGeoLayer(m->GetProjection(),m->GetAndCalcBoundingBox())
    {
        m_VectorDataProvider = std::make_shared<VectorDataProvider>(std::vector<ShapeFile *>{m},true);
    }
    // a large file (fhlargevector.h): its extent is set once its file is open
    inline MapVectorLayer(std::shared_ptr<fhvec::LargeVector> large) : MapGeoLayer(GeoProjection(),BoundingBox())
    {
        m_VectorDataProvider = std::make_shared<VectorDataProvider>(std::move(large));
        SetProjection(m_VectorDataProvider->GetProjection());
        SetExtent(m_VectorDataProvider->GetBoundingBox());
    }

    inline bool IsLarge() const { return m_VectorDataProvider && m_VectorDataProvider->IsLarge(); }

    // the shapes standing up in the 3D view (polygons as blocks, lines as walls, points as columns), when the style
    // says so: made again when the shapes or the settings change (shapes in memory only)
    inline void Draw3DExtrusion(const float * mvp, double cx, double cy, double kscale, bool curved, double view_width, const FHTerrain3DRef & terrain)
    {
        MapLayerStyle & st = GetStyle();
        if(!st.m_Extrude3D || curved || view_width > 2.0e5 || !IsActive() || !m_VectorDataProvider || IsLarge())
        {
            return;
        }
        ShapeFile * sf = m_VectorDataProvider->GetShapeFile(0);
        if(sf == nullptr)
        {
            return;
        }
        if(!m_Extrusion)
        {
            m_Extrusion = std::make_unique<FHExtrusion>();
        }
        std::string key = FHExtrusion::KeyOf(sf,st);
        if(key != m_Extrusion->m_Key)
        {
            m_Extrusion->Build(sf,m_VectorDataProvider->GetProjection(),st);
            m_Extrusion->m_Key = key;
        }
        m_Extrusion->Draw(mvp,cx,cy,kscale,terrain,st.m_ExtrudeAbsolute,(float)(std::clamp(1.0 - st.m_transparency,0.0,1.0)));
    }

    virtual float MinimumLegendHeight() override{     return 0.0;  }
    virtual float MaximumLegendHeight() override{     return 0.0;  }
    virtual bool RequiresRedraw() override{   return false;   }

    virtual bool DirectReplace(std::vector<ShapeFile*>);

    inline virtual bool HasDirectReplace() override{ return true; }
    inline virtual std::string GetTypeName() override{ return "vectorlayer";}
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

};

// the large data of a layer (nullptr: not a large vector layer)
inline fhvec::LargeVector * FHLargeOf(UILayer * l)
{
    MapVectorLayer * v = l != nullptr? dynamic_cast<MapVectorLayer *>(l) : nullptr;
    return v != nullptr && v->IsLarge()? v->m_VectorDataProvider->GetLarge().get() : nullptr;
}

#endif
#endif
