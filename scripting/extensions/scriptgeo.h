#ifndef GEOPROJECTIONSCRIPTING_H
#define GEOPROJECTIONSCRIPTING_H

#include "../scriptengine.h"
#include "../geospatial/geoprojection.h"
#include "fhscriptcall.h"

inline void RegisterGeoProjectionToScriptEngine(asIScriptEngine *engine)
{

    //register object type
    int r = engine->RegisterObjectType("GeoProjection",0,asOBJ_REF);//Shapes
    //register reference counting for garbage collecting
    r = engine->RegisterObjectBehaviour("GeoProjection",asBEHAVE_ADDREF,"void f()",FH_SCRIPT_METHOD(GeoProjection,AddRef)); assert( r >= 0 );
    r = engine->RegisterObjectBehaviour("GeoProjection",asBEHAVE_RELEASE,"void f()",FH_SCRIPT_METHOD(GeoProjection,ReleaseRef)); assert( r >= 0 );
    r = engine->RegisterObjectMethod("GeoProjection", "GeoProjection& opAssign(GeoProjection &in m)", FH_SCRIPT_METHOD(GeoProjection,Assign)); assert( r >= 0 );

    //register constructors by using factory functions
    r = engine->RegisterObjectBehaviour("GeoProjection",asBEHAVE_FACTORY,"GeoProjection@ CSF0()",FH_SCRIPT_FUNCTIONPR(GeoProjectionFactory,(),GeoProjection *)); assert( r >= 0 );
    r = engine->RegisterGlobalFunction("GeoProjection &GeoProjectionFromEPSG(int)", FH_SCRIPT_FUNCTIONPR(GetGeoProjectionFromEPSG,(int),GeoProjection *)); assert( r >= 0 );
    r = engine->RegisterGlobalFunction("GeoProjection &GeoProjectionFromWKT(string)", FH_SCRIPT_FUNCTIONPR(GetGeoProjectionFromWKT,(std::string),GeoProjection *)); assert( r >= 0 );
    r = engine->RegisterGlobalFunction("GeoProjection &GeoProjectionFromWGS84UTM(int,bool)", FH_SCRIPT_FUNCTIONPR(GetGeoProjectionFromWGS84UTM,(int, bool),GeoProjection *)); assert( r >= 0 );
    r = engine->RegisterGlobalFunction("GeoProjection &GeoProjectionGeneric()", FH_SCRIPT_FUNCTIONPR(GetGeoProjectionGeneric,(),GeoProjection *)); assert( r >= 0 );

}
#endif // GEOPROJECTIONSCRIPTING_H
