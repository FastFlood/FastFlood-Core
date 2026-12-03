#include "mapwidget.h"


#include "../../common/defines.h"
#if FF_HAS_VISUAL

GeoWindowState MapWidget::GetCurrentGeoWindowState()
{
    //the state of the last frame (set by PrepareDrawState2D)
    return m_CurrentWindowState;
}


void MapWidget::Draw2DToRenderTarget(NVGcontext *ctx,GeoWindowState s,std::shared_ptr<GLMSAARenderTarget> target)
{
    std::shared_ptr<GLMSAARenderTarget> rt = target? target : this->RenderTargetMain2D;

    for(int i = 0; i < m_Layers.size(); i++)
    {
        if(m_Layers[i]->IsPrepared() && m_Layers[i]->IsActive())
        {
            m_Layers[i]->OnDraw(s,m_WorldTransformManager,m_GraphicsManager->GetResourceManager());
        }
    }

    for(int i = 0; i < m_Layers.size(); i++)
    {
        if(m_Layers[i]->IsPrepared() && m_Layers[i]->IsActive())
        {
            m_Layers[i]->OnDrawGeo(rt,s,m_WorldTransformManager,m_GraphicsManager->GetResourceManager());
        }
    }

}


void MapWidget::Draw3DToRenderTarget(NVGcontext *ctx,GeoWindowState s)
{




}

#endif

