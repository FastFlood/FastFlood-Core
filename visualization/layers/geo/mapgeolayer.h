#ifndef MAPGEOLAYER_H
#define MAPGEOLAYER_H

#include "../common/defines.h"
#if FF_HAS_VISUAL

#include "../maplayer.h"
#include "string"
#include "vector"
#include "../math/boundingbox.h"

class MapGeoLayer : public UILayer
{
private:

    GeoProjection m_Projection;
    BoundingBox m_BoundingBox;


public:
    inline MapGeoLayer(GeoProjection p, BoundingBox b) : UILayer()
    {
        FF::cout << "MapGeoLayer made: " << b.toString() << std::endl;
        m_BoundingBox = b;
        m_Projection = p;
        m_IsGeo = true;
    }
    //empty constructor, requires the implementing layer type to still do some of the setup and call
    //SetProjection and SetExtent
    inline MapGeoLayer() : UILayer()
    {

        m_IsGeo = true;
    }
    inline virtual void SetProjection(GeoProjection p)
    {
        m_Projection = p;
    }
    inline virtual void SetExtent(BoundingBox b)
    {
        m_BoundingBox = b;
    }
    inline virtual GeoProjection GetProjection()
    {
        return m_Projection;
    }

    inline virtual BoundingBox GetExtent()
    {

        return m_BoundingBox;
    }




};

#endif

#endif
