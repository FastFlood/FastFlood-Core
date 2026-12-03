
#include "mapvectorlayer.h"
#include <cmath>
#include "mapvectordataprovider.h"
#include "../../fhframepacing.h"

void MapVectorLayer::OnPrepare(std::shared_ptr<WorldGLTransformManager> crsmanager,std::shared_ptr<GraphicsResourceManager> rm )
{
    MapGeoLayer::OnPrepare(crsmanager,rm);
}

void MapVectorLayer::OnDraw(GeoWindowState s,std::shared_ptr<WorldGLTransformManager> crsmanager,std::shared_ptr<GraphicsResourceManager> rm )
{

}

void MapVectorLayer::OnDraw3D(GeoWindowState s,std::shared_ptr<WorldGLTransformManager> crsmanager,std::shared_ptr<GraphicsResourceManager> rm )
{

}

void MapVectorLayer::DrawLarge(std::shared_ptr<GLMSAARenderTarget> target, GeoWindowState s, const BoundingBox & view)
{
    const std::shared_ptr<fhvec::LargeVector> & lv = m_VectorDataProvider->GetLarge();
    lv->Poll();
    //(the coordinate system and the extent once the file is open)
    if(!m_LargeExtentSet && lv->GetSource())
    {
        m_VectorDataProvider->RefreshLarge();
        SetProjection(m_VectorDataProvider->GetProjection());
        SetExtent(m_VectorDataProvider->GetBoundingBox());
        m_LargeExtentSet = true;
    }
    GeoProjection data = m_VectorDataProvider->GetProjection();
    MapLayerStyle & st = GetStyle();
    fhvec::LargeVector * lvp = lv.get();
    VectorShapesDraw::RangeOf range = [lvp](const std::string & a, double & mn, double & mx){ return lvp->AttributeRange(a,mn,mx); };

    //(the working set follows the view, in the coordinates of the data)
    BoundingBox vd = view;
    if(!data.IsEqualTo(s.projection) && !data.IsGeneric() && !s.projection.IsGeneric())
    {
        std::string key = s.projection.GetWKT();
        if(key != m_ViewToDataKey)
        {
            m_ViewToData = GeoCoordTransformer::GetCoordTransformerSP(s.projection,data);
            m_ViewToDataKey = key;
        }
        if(m_ViewToData) vd = m_ViewToData->Transform(view);
    }
    lv->RequestView(fhvec::Box(vd.GetMinX(),vd.GetMinY(),vd.GetMaxX(),vd.GetMaxY()));

    if(!m_Tiles)
    {
        m_Tiles = std::make_unique<FHVectorTileDraw>(lv);
    }
    if(m_DoDirectReplaceBufferUpdate)
    {
        m_ShapesVersion++;
        m_DoDirectReplaceBufferUpdate = false;
    }
    if(lv->GetCache())
    {
        m_Tiles->Draw(target,view,st,s.projection);
        //(tiles on their way: full speed for a moment, so they appear as they come)
        if(m_Tiles->Loading()) FHRequestFrames(0.1);
        uint64_t ov = 0;
        ShapeFile * changed = lv->JournalOverlay(ov);
        if(changed != nullptr && changed->GetFeatureCount() > 0)
        {
            m_OverlayDraw.Draw(changed,data,ov,target,view,st,s.projection,range);
        }
        if(lv->IsEditing())
        {
            m_ShapesDraw.Draw(lv->GetWorkingSet(),data,lv->WorkingSetVersion() * 1000003ull + m_ShapesVersion,target,view,st,s.projection,range);
        }
    }else
    {
        //(while the display cache is made: the working set, when the view is small enough for it)
        m_ShapesDraw.Draw(lv->GetWorkingSet(),data,lv->WorkingSetVersion() * 1000003ull + m_ShapesVersion,target,view,st,s.projection,range);
    }
}

void MapVectorLayer::OnDrawGeo(std::shared_ptr<GLMSAARenderTarget> RenderTargetMain2D,GeoWindowState s,std::shared_ptr<WorldGLTransformManager> crsmanager,std::shared_ptr<GraphicsResourceManager> rm )
{
    if(!m_VectorDataProvider)
    {
        return;
    }
    BoundingBox view = BoundingBox(s.map_crs_tlx,s.map_crs_brx,s.map_crs_bry,s.map_crs_tly);
    if(IsLarge())
    {
        //(the wide outer drawing of the 3D view: not for large layers, it would read the whole file)
        if(s.cascade)
        {
            return;
        }
        DrawLarge(RenderTargetMain2D,s,view);
        return;
    }
    if(m_DoDirectReplaceBufferUpdate)
    {
        m_ShapesVersion++;
        m_DoDirectReplaceBufferUpdate = false;
    }
    m_ShapesDraw.Draw(m_VectorDataProvider->GetShapeFile(0),m_VectorDataProvider->GetProjection(),m_ShapesVersion,RenderTargetMain2D,view,GetStyle(),s.projection);
}

void MapVectorLayer::OnDrawGeoElevation(GeoWindowState s,std::shared_ptr<WorldGLTransformManager> crsmanager,std::shared_ptr<GraphicsResourceManager> rm )
{

}

void MapVectorLayer::OnDraw3DTransparantLayer(GeoWindowState s,std::shared_ptr<WorldGLTransformManager> crsmanager,std::shared_ptr<GraphicsResourceManager> rm )
{

}

void MapVectorLayer::OnDestroy(GeoWindowState s,std::shared_ptr<WorldGLTransformManager> crsmanager,std::shared_ptr<GraphicsResourceManager> rm )
{
    //(the meshes go with the gl context of this thread)
    m_Tiles.reset();
    m_ShapesDraw.Invalidate();
    m_OverlayDraw.Invalidate();
}

void MapVectorLayer::OnDrawLegend(GeoWindowState s,std::shared_ptr<WorldGLTransformManager> crsmanager,std::shared_ptr<GraphicsResourceManager> rm )
{

}

void MapVectorLayer::OnCRSChanged(GeoWindowState s,std::shared_ptr<WorldGLTransformManager> crsmanager,std::shared_ptr<GraphicsResourceManager> rm )
{

}

bool MapVectorLayer::DirectReplace(std::vector<ShapeFile*>)
{
    return false;
}

std::vector<std::pair<std::string,std::string>> MapVectorLayer::SampleInfo(LSMVector2 p)
{
    std::vector<std::pair<std::string,std::string>> ret;
    return ret;
}
