#ifndef GEOOBJECT_H
#define GEOOBJECT_H
#include "../common/defines.h"
#ifndef FASTFLOOD_WASM
#include "ogr_api.h"
#include "ogrsf_frmts.h"
#include "gdal.h"
#include "shape/boundingbox.h"
#include <iostream>
#include "geoprojection.h"
#endif
////
/// \brief The GeoObject class
///
///
///
///


class GeoObject
{
protected:
    GeoProjection m_Projection;
    BoundingBox m_BoundingBox;

public:

    inline GeoObject()
    {


    }


    inline virtual GeoProjection GetProjection()
    {
        return m_Projection;
    }
    inline virtual void SetProjection(std::string proj)
    {
        m_Projection = GeoProjection::FromString(proj);

    }
    inline virtual void SetProjection(GeoProjection proj)
    {
        m_Projection = proj;

    }

    inline void SetProjection(const OGRSpatialReference * ref)
    {
        m_Projection = GeoProjection::FromGDALRef(ref);

    }

    inline BoundingBox GetBoundingBox()
    {
        return m_BoundingBox;
    }


};

#endif // GEOOBJECT_H
