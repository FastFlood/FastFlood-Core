#ifndef MAPLAYER_H
#define MAPLAYER_H

#include "../../common/defines.h"
#if FF_HAS_VISUAL

#include "../../util/lsm_vector2.h"
#include "../../util/lsm_vector3.h"
#include "../../util/lsm_vector4.h"
#include "string"
#include "vector"

#include "maplayerstyle.h"

#include "../gl/glrendertarget.h"
#include "mapdrawstate.h"
#include "MapWidgetCRSManager.h"
#include "../graphicsresourcemanager.h"


class UIDistanceEstimator3DView
{
public:
    virtual double GetNormalizedSmoothVertWeight(LSMVector3 p)
    {

        return 0.0;
    }


    virtual double GetNormalizedSmoothSize(LSMVector3 p)
    {

        return 1e31;
    }

    virtual double GetNormalizedSmoothDistance(LSMVector3 p)
    {

        return 1e31;
    }

};
class UIDistanceEstimator
{

public:
    virtual inline double CalculatePixelDistance(double x_p, double y_p)
    {
        return 0.0;
    }
};

class UILayer : public UIDistanceEstimator, public Object
{
    //private members
protected:
    int m_Type;
    size_t m_ID=-1;
    size_t m_UID=-1;

    MapLayerStyle m_Style;

    std::string m_TypeName;
    std::string m_Name;
    std::vector<std::string> m_FileNames;


    LSMVector3 m_Position = LSMVector3(0.0,0.0,0.0);
    LSMVector3 m_Scale = LSMVector3(1.0,1.0,1.0);
    LSMVector3 m_Rotation = LSMVector3(0.0,0.0,0.0);

    //some flags set internally by the layer, or its subclasses,
    //to indicate that some things are required to be called or set along the way

    bool m_ShadowCaster = false;
    bool m_Exists = true;
    bool m_Draw = true;
    bool m_IsDynamic = true;
    bool m_IsGeo = false;
    bool m_IsNative = false;
    bool m_IsModel = false;
    bool m_IsPrepared = false;
    bool m_DoRemove =false;
    bool m_DoReplace =false;
    bool m_IsUser = true;
    bool m_RequiresCRSGLTransform = false;
    bool m_IsCRSChanged = false;
    bool m_HasLegend = false;
    bool m_Editable = false;
    bool m_Editing = false;
    bool m_NonRemovable = false;
    bool m_DrawLegend = true;
    bool m_CouldBeDEM = false;
    bool m_DrawAsDEM = false;
    bool m_DrawAsHillShade = false;
    bool m_IsSaveAble = false;
    bool m_IsLayerSaveAble = false;
    bool m_HasStyle = false;
    bool m_HasStyleChangeFromExternalThread = false;
    bool m_HasParameters = false;
    bool m_IsPostProcessDrawer = false;
    bool m_IsPostPostProcessDrawer = false;
    bool m_is3D = false;
    bool m_IsMovable = false;
    bool m_IsScaleable = false;
    bool m_IsRotateable = false;
    bool m_IsTimeSeriesAble = false;
    bool m_IsSpectraAble = false;
    bool m_IsProfileAble = false;
    bool m_IsRequired = false;
public:
    inline UILayer()
    {

    }

    virtual ~UILayer();

    inline virtual float MinimumLegendHeight() { return 0.0; }
    inline virtual float MaximumLegendHeight() { return 0.0; }

    inline virtual std::string GetTypeName(){ return "layer";}
    inline virtual bool RequiresRedraw()  { return false; }
    inline virtual void OnDraw(GeoWindowState s,std::shared_ptr<WorldGLTransformManager> crsmanager,std::shared_ptr<GraphicsResourceManager> rm )  { }
    inline virtual void OnDraw3D(GeoWindowState s,std::shared_ptr<WorldGLTransformManager> crsmanager,std::shared_ptr<GraphicsResourceManager> rm )  { }
    inline virtual void OnDrawGeo(std::shared_ptr<GLMSAARenderTarget> RenderTargetMain2D, GeoWindowState s,std::shared_ptr<WorldGLTransformManager> crsmanager,std::shared_ptr<GraphicsResourceManager> rm )  { }
    inline virtual void OnDrawGeoElevation(GeoWindowState s,std::shared_ptr<WorldGLTransformManager> crsmanager,std::shared_ptr<GraphicsResourceManager> rm )  { }
    inline virtual void OnDraw3DTransparantLayer(GeoWindowState s,std::shared_ptr<WorldGLTransformManager> crsmanager,std::shared_ptr<GraphicsResourceManager> rm )  { }
    inline virtual void OnPrepare(std::shared_ptr<WorldGLTransformManager> crsmanager,std::shared_ptr<GraphicsResourceManager> rm )  { m_IsPrepared = true; }
    inline virtual void OnDestroy(GeoWindowState s,std::shared_ptr<WorldGLTransformManager> crsmanager,std::shared_ptr<GraphicsResourceManager> rm )  { }
    inline virtual void OnDrawLegend(GeoWindowState s,std::shared_ptr<WorldGLTransformManager> crsmanager,std::shared_ptr<GraphicsResourceManager> rm )  { }
    inline virtual void OnCRSChanged(GeoWindowState s,std::shared_ptr<WorldGLTransformManager> crsmanager,std::shared_ptr<GraphicsResourceManager> rm )  { }

    inline virtual bool IsSaveAble(){ return m_IsSaveAble;}
    inline virtual MapLayerStyle &GetStyle() { return m_Style;}
    inline virtual MapLayerStyle *GetStyleRP() { return &m_Style;}
    inline virtual bool HasDirectReplace(){ return false; }
    inline virtual bool IsHillshade(){ return m_DrawAsHillShade; }
    inline virtual void SetHillshade(bool x ){ m_DrawAsHillShade = x;}
    inline virtual bool IsHillshadeAble(){ return false;}
    inline virtual bool IsActive(){ return m_Draw;}
    inline virtual void SetActive(bool x){ m_Draw = x;}
    inline virtual std::string GetLayerType(){ return "layer";}
    inline bool IsRemoveRequired(){ return m_DoRemove;}
    inline void SetRequireRemove(bool x) {  m_DoRemove = x;   }
    inline std::string GetName(){ return m_Name;}
    inline void SetName(std::string s)    {        m_Name = s;    }
    inline const std::vector<std::string> & GetFileNames() const { return m_FileNames; }
    inline void SetFileNames(const std::vector<std::string> & f) { m_FileNames = f; }
    inline bool IsRequired()    {        return m_IsRequired;    }
    inline bool Is3D()    {        return m_is3D;    }
    inline bool IsShadowCaster()    {        return m_ShadowCaster;    }
    virtual inline bool IsMovable()    {        return m_IsMovable;    }
    virtual inline bool IsScaleAble()    {        return m_IsScaleable;    }
    virtual inline bool IsRotateAble()    {        return m_IsRotateable;    }
    inline virtual LSMVector3 GetPosition()    {        return m_Position;    }
    inline virtual LSMVector3 GetScale()    {        return m_Scale;    }
    inline virtual LSMVector3 GetRotation()    {        return m_Rotation;    }
    inline virtual void Scale(LSMVector3 s){  m_Scale*=s; }
    inline virtual void Move(LSMVector3 m){  m_Position += m;  }

    inline virtual void SetUID(size_t id) { m_UID = id;}
    inline virtual size_t GetUID(){return m_UID;}
    inline virtual std::vector<std::pair<std::string,std::string>> SampleInfo(LSMVector2 p){return {};}

    inline virtual bool IsPrepared(){ return m_IsPrepared;}
    inline virtual bool IsGeo(){return m_IsGeo;}
};


#endif

#endif
