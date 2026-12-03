 #ifndef GEOPROJECTION_H
#define GEOPROJECTION_H

#include "ogr_api.h"
#include "ogrsf_frmts.h"
#include "gdal.h"
#include <iostream>
#include <mutex>

#include "ogr_core.h"
#include "ogr_spatialref.h"

#include "geoprojectiondb.h"
#include "serialization.h"
////
/// \brief The GeoProjection class
///
/// a class containing Coordinate Reference System and Datum
/// as defined through the GDAL OGRSPATIALREFERENCE class
/// It can also be a special type, Generic, which is a unit-less
/// coordinate system that transforms every coordinate point to
/// its original value (thus displaying maps simply based on their
/// coordinates and ignoring the CRS
/// Can be set form EPSG values
class GeoProjection : public Serializable<GeoProjection>
{
public:
    std::string m_ProjectionString;
private:
    OGRSpatialReference m_GDALSpatialReference;


    bool m_IsValid = true;
    bool m_IsGeneric = false;
    bool m_IsProjected = false;
    int m_EPSG = 0;

    // copies of the same projection on several threads at once (maps used by parallel script functions): the
    // spatial reference of GDAL computes parts of itself when it is read, so copies are made one at a time
    static std::mutex & CopyMutex()
    {
        static std::mutex m;
        return m;
    }
    inline void CopyFrom(const GeoProjection & o)
    {
        m_ProjectionString = o.m_ProjectionString;
        m_GDALSpatialReference = o.m_GDALSpatialReference;
        m_IsValid = o.m_IsValid;
        m_IsGeneric = o.m_IsGeneric;
        m_IsProjected = o.m_IsProjected;
        m_EPSG = o.m_EPSG;
    }

public:
    GeoProjection() = default;
    GeoProjection(const GeoProjection & o) : Serializable<GeoProjection>(o)
    {
        std::lock_guard<std::mutex> lock(CopyMutex());
        CopyFrom(o);
    }
    GeoProjection(GeoProjection && o) : Serializable<GeoProjection>(o)
    {
        std::lock_guard<std::mutex> lock(CopyMutex());
        CopyFrom(o);
    }
    GeoProjection & operator=(const GeoProjection & o)
    {
        if(this != &o)
        {
            std::lock_guard<std::mutex> lock(CopyMutex());
            CopyFrom(o);
        }
        return *this;
    }
    GeoProjection & operator=(GeoProjection && o)
    {
        if(this != &o)
        {
            std::lock_guard<std::mutex> lock(CopyMutex());
            CopyFrom(o);
        }
        return *this;
    }

    inline OGRSpatialReference GetOGRRef()
    {
        return m_GDALSpatialReference;
    }
    inline OGRSpatialReference *GetOGRRefP()
    {
        return &m_GDALSpatialReference;
    }


    inline void SetGeneric()
    {
        m_IsGeneric = true;
        m_IsValid = true;
    }
    inline void SetInValid()
    {
        m_IsValid = false;
    }
    inline bool IsGeneric()
    {
        return m_IsGeneric;
    }
    inline bool IsValid()
    {
        return m_IsValid;
    }

    inline bool IsProjected()
    {
        if(m_IsGeneric)
        {
            return true;
        }else {
            return m_GDALSpatialReference.IsProjected();
        }
    }

    //get height multiplier
    inline double GetUnitZMultiplier()
    {

        if(m_IsGeneric)
        {
            return 1.0;
        }else {



            if(IsProjected())
            {
                return m_GDALSpatialReference.GetLinearUnits(nullptr);
            }else {
                double zmult = 1.0/((6371000.0)* (m_GDALSpatialReference.GetAngularUnits(nullptr)));
                return zmult;
            }
        }
        return 1.0;

    }

    //get multiplier to convert to meter or radians (depending on wether it is projected)
    inline double GetUnitMultiplier()
    {

        if(m_IsGeneric)
        {
            return 1.0;
        }else {



            if(IsProjected())
            {
                return m_GDALSpatialReference.GetLinearUnits(nullptr);
            }else {
                return m_GDALSpatialReference.GetAngularUnits(nullptr);
            }
        }
        return 1.0;

    }

    inline std::string GetUnitName()
    {

        if(m_IsGeneric)
        {
            return "(-)";
        }else {

            const char * name1;
            const char * name2;

            if(IsProjected())
            {
                m_GDALSpatialReference.GetLinearUnits(&name1);
                return std::string(name1);
            }else {
                m_GDALSpatialReference.GetAngularUnits(&name2);
                return std::string(name2);
            }
        }
    }

    inline int GetEPSG()
    {
        if(m_IsGeneric)
        {
            return -1;
        }else if( !m_GDALSpatialReference.IsEmpty())
        {


            // 1. Force GDAL to inspect its database and find the match
            if (m_GDALSpatialReference.AutoIdentifyEPSG() == OGRERR_NONE) {
                // 2. Query the ROOT node ("") to get the overall Projected CRS code
                const char* pszCode = m_GDALSpatialReference.GetAuthorityCode(nullptr);
                if (pszCode != nullptr) {
                    int nProjCode = atoi(pszCode); // Will correctly return 3857
                    if (nProjCode > 0) {
                        return nProjCode;
                    }else {
                        return m_GDALSpatialReference.GetEPSGGeogCS();
                    }

                }
            }else {
                return m_GDALSpatialReference.GetEPSGGeogCS();
            }
        }else {
            return -1;
        }

    }
    bool operator==(const GeoProjection& rhs) const
      {
         return IsEqualTo(rhs);
      }

    inline bool IsEqualTo(const GeoProjection &p) const
    {
        if((!p.m_IsValid || !m_IsValid) && !(!p.m_IsValid && !m_IsValid))
        {
            return false;
        }else if(m_IsGeneric && p.m_IsGeneric)
        {
            return true;
        }else if(m_GDALSpatialReference.IsSame(&(p.m_GDALSpatialReference)))
        {
            return true;
        }else
        {
            return false;
        }
    }
    inline std::string toString()
    {
        if(m_ProjectionString.size() > 0)
        {
            return m_ProjectionString;
        }else if(!m_GDALSpatialReference.IsEmpty())
        {
            return m_GDALSpatialReference.GetName();
        }else
        {
            return "LISEM_GENERIC";
        }
    }
    inline std::string GetName() const
    {
        if(m_IsGeneric)
        {
            return "LISEM_GENERIC";
        }else if( !m_GDALSpatialReference.IsEmpty())
        {
            return std::string(m_GDALSpatialReference.GetName());
        }else {
            return "";
        }
    }
    inline std::string GetWKT()
    {
        if(m_IsGeneric)
        {
            return "LISEM_GENERIC";
        }else if( !m_GDALSpatialReference.IsEmpty())
        {
            char * refc;
            m_GDALSpatialReference.exportToWkt(&refc);
            return std::string(refc);
        }else {
            return "";
        }
    }
    // a system from what a user types: EPSG:28992, a PROJ string, WKT, ... (OGRSpatialReference::SetFromUserInput);
    // an invalid projection when it is not understood
    static inline GeoProjection FromUserInput(const std::string & text)
    {
        OGRSpatialReference ref;
        if(text.empty() || ref.SetFromUserInput(text.c_str()) != OGRERR_NONE)
        {
            GeoProjection gp;
            gp.m_IsGeneric = true;
            gp.m_IsValid = false;
            return gp;
        }
        return FromGDALRef(&ref);
    }

    static inline GeoProjection FromString(std::string refc)
    {
        GeoProjection gp;

        if(!(refc.size() == 0))
        {
            OGRSpatialReference * ref = new OGRSpatialReference();
            ref->importFromWkt(refc.data());
            gp = FromGDALRef(ref);

            delete ref;
        }else {
            gp.m_IsGeneric = true;
            gp.m_IsValid = true;
        }

        return gp;
    }

    static inline GeoProjection FromGDALRef(const OGRSpatialReference ref)
    {
        char * refc;
        ref.exportToWkt(&refc);


        GeoProjection gp;
        gp.m_GDALSpatialReference = ref;
        gp.m_GDALSpatialReference.SetAxisMappingStrategy(OAMS_TRADITIONAL_GIS_ORDER);
        gp.m_ProjectionString = std::string(refc);
        gp.m_EPSG = ref.GetEPSGGeogCS();
        gp.m_IsProjected = ref.IsProjected();
        gp.m_IsValid = true;
        gp.m_IsGeneric = false;
        return gp;

    }
    static inline GeoProjection FromGDALRef(const OGRSpatialReference * ref)
    {
        if(ref != nullptr)
        {
            char * refc;
            ref->exportToWkt(&refc);

            GeoProjection gp;
            gp.m_GDALSpatialReference = *ref;
            gp.m_GDALSpatialReference.SetAxisMappingStrategy(OAMS_TRADITIONAL_GIS_ORDER);
            gp.m_ProjectionString = std::string(refc);
            gp.m_EPSG = ref->GetEPSGGeogCS();
            gp.m_IsProjected = ref->IsProjected();
            gp.m_IsValid = true;
            gp.m_IsGeneric = false;
            return gp;


        }
        GeoProjection gp;
        gp.m_IsGeneric = true;
        gp.m_IsValid = true;
        return gp;

    }

    static inline GeoProjection GetGeneric()
    {
        GeoProjection gp;
        gp.m_IsGeneric = true;
        gp.m_IsValid = true;
        return gp;
    }
    inline OGRSpatialReference ToGDALRef()
    {
        OGRSpatialReference oSRS;

        if(!m_IsGeneric)
        {
            oSRS.importFromWkt(this->GetWKT().data());
        }else
        {

        }

        return oSRS;
    }

    static inline GeoProjection GetFromEPSG(int code)
    {
        OGRSpatialReference oSRS;
        if(oSRS.importFromEPSG(code) == OGRERR_NONE)
        {
            return FromGDALRef(oSRS);
        }
        else
        {
            GeoProjection gp;
            gp.m_IsValid = false;
            gp.m_IsGeneric = true;
            return gp;
        }
    }

    static inline GeoProjection GetFromWKT(std::string wkt)
    {
        OGRSpatialReference oSRS;
        if(oSRS.importFromWkt(wkt.data()) == OGRERR_NONE)
        {
            return FromGDALRef(oSRS);
        }
        else
        {
            GeoProjection gp;
            gp.m_IsValid = false;
            gp.m_IsGeneric = true;
            return gp;
        }
    }

    static inline GeoProjection GetFromWGS84UTM(int zone, bool north)
    {
        OGRSpatialReference oSRS;

        int err1 = oSRS.SetProjCS( std::string(std::string("UTM ") + std::to_string(zone) + (north?"N":"S") + " WGS84 in northern hemisphere.").data() );
        int err2 = oSRS.SetWellKnownGeogCS( "WGS84" );
        int err3 = oSRS.SetUTM( zone, north? TRUE:FALSE );

        if(err1 == OGRERR_NONE && err2 == OGRERR_NONE && err3 == OGRERR_NONE)
        {
            return FromGDALRef(oSRS);
        }
        else
        {
            GeoProjection gp;
            gp.m_IsValid = false;
            gp.m_IsGeneric = true;
            return gp;
        }
    }

//Angelscript related functions
public:

    int            m_refcount          = 1;
    void           AddRef            ();
    void           ReleaseRef        ();
    GeoProjection* Assign            (GeoProjection*);

};


SERIALIZABLE_FIELDS_BEGIN(GeoProjection)

SERIALIZABLE_FIELD(GeoProjection,
                        "WKT",
                        m_ProjectionString,
                        std::string,
                        "std::string",
                        "",
                        false,
                        "CRS WKT representation")

SERIALIZABLE_FIELDS_END()


//Angelscript related functionality

inline void GeoProjection::AddRef()
{
    m_refcount = m_refcount + 1;

}

inline void GeoProjection::ReleaseRef()
{
    m_refcount = m_refcount - 1;
    if(m_refcount == 0)
    {
        delete this;
    }

}

inline GeoProjection* GeoProjection::Assign(GeoProjection* sh)
{
    *this = *sh;
    return this;
}

inline GeoProjection* GeoProjectionFactory()
{
    return new GeoProjection();

}


inline GeoProjection* GetGeoProjectionFromEPSG(int epsg)
{
    GeoProjection * ret = new GeoProjection(GeoProjection::GetFromEPSG(epsg));
    if(!(ret->IsValid()))
    {
        delete ret;
        ret = new GeoProjection();
    }
    if(ret->IsGeneric())
    {

    }
    return ret;
}
inline GeoProjection* GetGeoProjectionFromWKT(std::string wkt)
{
    GeoProjection * ret = new GeoProjection(GeoProjection::GetFromWKT(std::string(wkt.c_str())));
    if(!(ret->IsValid()))
    {
        delete ret;
        ret = new GeoProjection();
    }
    if(ret->IsGeneric())
    {

    }
    return ret;
}
inline GeoProjection* GetGeoProjectionFromWGS84UTM(int zone, bool north)
{
    GeoProjection * ret = new GeoProjection(GeoProjection::GetFromWGS84UTM(zone,north));
    if(!(ret->IsValid()))
    {
        delete ret;
        ret = new GeoProjection();
    }
    if(ret->IsGeneric())
    {

    }
    return ret;
}
inline GeoProjection* GetGeoProjectionGeneric()
{
    GeoProjection * ret = new GeoProjection();
    return ret;
}






#endif // GEOPROJECTION_H
