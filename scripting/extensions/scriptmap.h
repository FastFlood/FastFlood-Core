#ifndef MAPSCRIPTING_H
#define MAPSCRIPTING_H


#include "../geospatial/map/map.h"
#include "../geospatial/map/maptrigonometrics.h"
#include "../algorithms/rasteralgorithms/mapstats.h"

#include "scriptobjectbase.h"
#include "functional"
#include "fhscriptcall.h"
//#include "../../external/asbind20/include/asbind20/asbind.hpp"

class AS_Map : public GeoMapf
{

public:

    inline virtual void OnAssign() override
    {
        if(AS_writeonassign)
        {
            AS_writefunc(this,AS_FileName);
        }
    }
    //file name
    std::string m_FileName;

    //some things related to the script usage of maps
    std::string        AS_FileName          = "";
    bool           AS_writeonassign     = false;


    std::function<void(GeoMap *,std::string)>                AS_writefunc;
    std::function<void(std::vector<GeoMap *>,std::string)>   AS_writefunclist;
    std::function<GeoMap *(std::string)>                     AS_readfunc;
    std::function<GeoMap *(std::string,int)>                 AS_readbandfunc;
    std::function<GeoMap *(std::string,int)>                 AS_readbandabsfunc;
    std::function<std::vector<GeoMap *>(std::string)>              AS_readallfunc;
    std::function<void(GeoMap *,std::string,int)>            AS_writebandfunc;

    bool           AS_Created           = false;
    bool           AS_IsSingleValue     = false;
    bool           AS_IsLDD             = false;

    bool           AS_IsBandLoadable    = false;
    int            AS_TotalNBands       = 1;
    std::string    AS_BandFilePath      = "";
    bool           AS_IsBand            = false;
    int            AS_Bandn             = 0;

};
inline static GeoMapf * MapFactory()
{
    return new GeoMapf(nullptr,1,1, 0,0,1.0,1.0,"");
}
inline static GeoMapf * MapFactory(int rows, int columns)
{
    return new GeoMapf(nullptr,columns, rows, 0,0,1.0,1.0,"");
}
inline static GeoMapf * MapFactory(int rows, int columns, float dx)
{
    return new GeoMapf(nullptr,columns, rows, 0,0,dx,dx,"");
}
inline static GeoMapf * MapFactory(int rows, int columns, float dx, float dy)
{
    return new GeoMapf(nullptr,columns, rows, 0,0,dx,dy,"");
}
inline static GeoMapf * MapFactory(int rows, int columns, float dx, float dy, float north, float west)
{
    return new GeoMapf(nullptr,columns, rows, north,west,dx,dy,"");
}
inline static GeoMapf * MapFactory(int rows, int columns, float dx,  float dy, float north, float west, float val)
{
    GeoMapf*ret = new GeoMapf(nullptr,columns, rows, north,west,dx,dy,"");
    ret->setAllValue(val);
    return ret;
}

inline void RegisterScriptMap(asIScriptEngine* engine)
{
    int r = engine->RegisterObjectType("Map",0,asOBJ_REF );  assert( r >= 0 );

    //register constructors by using factory functions
    r = engine->RegisterObjectBehaviour("Map",asBEHAVE_FACTORY,"Map@+ C0()",FH_SCRIPT_FUNCTIONPR(MapFactory,(),GeoMapf *)); assert( r >= 0 );
    r = engine->RegisterObjectBehaviour("Map",asBEHAVE_FACTORY,"Map@+ C1(int rows, int columns)",FH_SCRIPT_FUNCTIONPR(MapFactory,(),GeoMapf *)); assert( r >= 0 );
    r = engine->RegisterObjectBehaviour("Map",asBEHAVE_FACTORY,"Map@+ C1(int rows, int columns)",FH_SCRIPT_FUNCTIONPR(MapFactory,(int,int),GeoMapf *)); assert( r >= 0 );
    r = engine->RegisterObjectBehaviour("Map",asBEHAVE_FACTORY,"Map@+ C2(int rows, int columns, float dx)",FH_SCRIPT_FUNCTIONPR(MapFactory,(int,int,float),GeoMapf *)); assert( r >= 0 );
    r = engine->RegisterObjectBehaviour("Map",asBEHAVE_FACTORY,"Map@+ C3(int rows, int columns, float dx, float dy)",FH_SCRIPT_FUNCTIONPR(MapFactory,(int, int, float,float),GeoMapf *)); assert( r >= 0 );
    r = engine->RegisterObjectBehaviour("Map",asBEHAVE_FACTORY,"Map@+ C4(int rows, int columns, float dx, float dy, float north, float west)",FH_SCRIPT_FUNCTIONPR(MapFactory,(int,int,float,float,float,float),GeoMapf *));  assert( r >= 0 );
    r = engine->RegisterObjectBehaviour("Map",asBEHAVE_FACTORY,"Map@+ C7(int rows, int columns, float dx, float dy, float north, float west,float value)",FH_SCRIPT_FUNCTIONPR(MapFactory,(int,int,float,float,float,float,float),GeoMapf *));  assert( r >= 0 );
    /*r = engine->RegisterObjectBehaviour("Map",asBEHAVE_FACTORY,"Map@+ C8(int rows, int columns, float dx, float dy,float value, float north, float west, string proj)",asFUNCTIONPR(MapFactory,(int,int,float,float,float,float,float, std::string),GeoMapf *),asCALL_CDECL);  assert( r >= 0 );
    r = engine->RegisterObjectBehaviour("Map",asBEHAVE_FACTORY,"Map@+ C5(int)",asFUNCTIONPR(MapFactory,(int),GeoMapf *),asCALL_CDECL); assert( r >= 0 );
    r = engine->RegisterObjectBehaviour("Map",asBEHAVE_FACTORY,"Map@+ C6(float)",asFUNCTIONPR(MapFactory,(float),GeoMapf *),asCALL_CDECL); assert( r >= 0 );
    r = engine->RegisterObjectBehaviour("Map",asBEHAVE_FACTORY,"Map@+ C6(Region r, int rows, int cols)",asFUNCTIONPR(MapFactory,(BoundingBox,int,int),GeoMapf *),asCALL_CDECL); assert( r >= 0 );
    r = engine->RegisterObjectBehaviour("Map",asBEHAVE_FACTORY,"Map@+ C6(Region r, int rows, int cols, GeoProjection &in p)",asFUNCTIONPR(MapFactory,(BoundingBox, int,int,GeoProjection*),GeoMapf *),asCALL_CDECL); assert( r >= 0 );
    //r = engine->RegisterObjectBehaviour("Map",asBEHAVE_FACTORY,"Map& C7(int rows, int columns, BoundingBox &in extent)",asFUNCTIONPR(MapFactory,(float),GeoMapf *),asCALL_CDECL); assert( r >= 0 );
*/
    //register reference counting for garbage collecting
    //(through free functions, see ObjectAddRef: GeoMap has two base classes)
    r = engine->RegisterObjectBehaviour("Map",asBEHAVE_ADDREF,"void f()",FH_SCRIPT_OBJLAST(ObjectAddRef<GeoMapf>)); assert( r >= 0 );
    r = engine->RegisterObjectBehaviour("Map",asBEHAVE_RELEASE,"void f()",FH_SCRIPT_OBJLAST(ObjectRelease<GeoMapf>)); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map& opAssign(const Map &in m)", FH_SCRIPT_METHODPR(GeoMapf,Assign,(const GeoMapf &),GeoMapf&)); assert( r >= 0 );


    //register member functions
    r = engine->RegisterObjectMethod("Map", "int Rows()", FH_SCRIPT_METHOD(GeoMapf,nrRows)); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "int Cols()", FH_SCRIPT_METHOD(GeoMapf,nrCols)); assert( r >= 0 );

    r = engine->RegisterObjectMethod("Map", "double CellSizeX()", FH_SCRIPT_METHOD(GeoMapf,cellSizeX)); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "double CellSizeY()", FH_SCRIPT_METHOD(GeoMapf,cellSizeY)); assert( r >= 0 );


    r = engine->RegisterObjectMethod("Map", "float North()", FH_SCRIPT_METHOD(GeoMapf,North)); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "float West()", FH_SCRIPT_METHOD(GeoMapf,West)); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "float& opIndex(int, int)", FH_SCRIPT_METHOD(GeoMapf,Value)); assert( r >= 0 );

    //operators acting on reference types take a special class method that takes and returns a pointer
    r = engine->RegisterObjectMethod("Map", "Map@+ opAdd(const Map &in m) const", FH_SCRIPT_METHODPR(GeoMapf,OpAdd,(const GeoMapf *) const,GeoMapf*)); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opSub(const Map &in m) const", FH_SCRIPT_METHODPR(GeoMapf,OpSub,(const GeoMapf *) const,GeoMapf*)); assert( r >= 0 );//r = engine->RegisterObjectMethod("Map", "Map opSub(const Map &in m)", asMETHODPR(GeoMapf,operator-,(const GeoMapf &),GeoMapf), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opMul(const Map &in m) const", FH_SCRIPT_METHODPR(GeoMapf,OpMul,(const GeoMapf *) const,GeoMapf*)); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opDiv(const Map &in m) const", FH_SCRIPT_METHODPR(GeoMapf,OpDiv,(const GeoMapf *) const,GeoMapf*)); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opPow(const Map &in m) const", FH_SCRIPT_METHODPR(GeoMapf,OpPow,(const GeoMapf *) const,GeoMapf*)); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opMod(const Map &in m) const", FH_SCRIPT_METHODPR(GeoMapf,OpMod,(const GeoMapf *) const,GeoMapf*)); assert( r >= 0 );

    r = engine->RegisterObjectMethod("Map", "Map@+ opAdd(const float &in v) const", FH_SCRIPT_METHODPR(GeoMapf,OpAdd,(const float&) const,GeoMapf*)); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opMul(const float &in v) const", FH_SCRIPT_METHODPR(GeoMapf,OpMul,(const float&) const,GeoMapf*)); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opSub(const float &in v) const", FH_SCRIPT_METHODPR(GeoMapf,OpSub,(const float&) const,GeoMapf*)); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opDiv(const float &in v) const", FH_SCRIPT_METHODPR(GeoMapf,OpDiv,(const float&) const,GeoMapf*)); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opPow(const float &in v) const", FH_SCRIPT_METHODPR(GeoMapf,OpPow,(const float&) const,GeoMapf*)); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opMod(const float &in v) const", FH_SCRIPT_METHODPR(GeoMapf,OpMod,(const float&) const,GeoMapf*)); assert( r >= 0 );

    //assignment operators

    r = engine->RegisterObjectMethod("Map", "Map& opAddAssign(const Map &in m)", FH_SCRIPT_METHODPR(GeoMapf,OpAddAssign,(const GeoMapf *),GeoMapf*)); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map& opMulAssign(const Map &in m)", FH_SCRIPT_METHODPR(GeoMapf,OpMulAssign,(const GeoMapf *),GeoMapf*)); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map& opSubAssign(const Map &in m)", FH_SCRIPT_METHODPR(GeoMapf,OpSubAssign,(const GeoMapf *),GeoMapf*)); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map& opDivAssign(const Map &in m)", FH_SCRIPT_METHODPR(GeoMapf,OpDivAssign,(const GeoMapf *),GeoMapf*)); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map& opPowAssign(const Map &in m)", FH_SCRIPT_METHODPR(GeoMapf,OpPowAssign,(const GeoMapf *),GeoMapf*)); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map& opModAssign(const Map &in m)", FH_SCRIPT_METHODPR(GeoMapf,OpModAssign,(const GeoMapf *),GeoMapf*)); assert( r >= 0 );

    r = engine->RegisterObjectMethod("Map", "Map& opAddAssign(const float &in v)", FH_SCRIPT_METHODPR(GeoMapf,OpAddAssign,(const float &),GeoMapf*)); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map& opMulAssign(const float &in v)", FH_SCRIPT_METHODPR(GeoMapf,OpMulAssign,(const float &),GeoMapf*)); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map& opSubAssign(const float &in v)", FH_SCRIPT_METHODPR(GeoMapf,OpSubAssign,(const float &),GeoMapf*)); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map& opDivAssign(const float &in v)", FH_SCRIPT_METHODPR(GeoMapf,OpDivAssign,(const float &),GeoMapf*)); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map& opPowAssign(const float &in v)", FH_SCRIPT_METHODPR(GeoMapf,OpPowAssign,(const float &),GeoMapf*)); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map& opModAssign(const float &in v)", FH_SCRIPT_METHODPR(GeoMapf,OpModAssign,(const float &),GeoMapf*)); assert( r >= 0 );

    //register comparison operators

    r = engine->RegisterObjectMethod("Map", "Map@+ eq(const Map &in m) const", FH_SCRIPT_METHODPR(GeoMapf,EqualTo,(const GeoMapf *) const ,GeoMapf*)); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ neq(const Map &in m) const", FH_SCRIPT_METHODPR(GeoMapf,NotEqualTo,(const GeoMapf *) const,GeoMapf*)); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opShl(const Map &in m) const", FH_SCRIPT_METHODPR(GeoMapf,SmallerThen,(const GeoMapf *) const,GeoMapf*)); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opShr(const Map &in m) const", FH_SCRIPT_METHODPR(GeoMapf,LargerThen,(const GeoMapf *) const,GeoMapf*)); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opShlAssign(const Map &in m) const", FH_SCRIPT_METHODPR(GeoMapf,SmallerEqualThen,(const GeoMapf *) const,GeoMapf*)); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opShrAssign(const Map &in m) const", FH_SCRIPT_METHODPR(GeoMapf,LargerEqualThen,(const GeoMapf *) const,GeoMapf*)); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ eq(const float &in v) const", FH_SCRIPT_METHODPR(GeoMapf,EqualTo,(const float&) const,GeoMapf*)); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ neq(const float &in v) const", FH_SCRIPT_METHODPR(GeoMapf,NotEqualTo,(const float&) const,GeoMapf*)); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opShl(const float &in v) const", FH_SCRIPT_METHODPR(GeoMapf,SmallerThen,(const float&) const,GeoMapf*)); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opShr(const float &in v) const", FH_SCRIPT_METHODPR(GeoMapf,LargerThen,(const float&) const,GeoMapf*)); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opShlAssign(const float &in v) const", FH_SCRIPT_METHODPR(GeoMapf,SmallerEqualThen,(const float&) const,GeoMapf*)); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opShrAssign(const float &in v) const", FH_SCRIPT_METHODPR(GeoMapf,LargerEqualThen,(const float&) const,GeoMapf*)); assert( r >= 0 );

    //comparisons as operators (a map of 1 where the comparison holds, 0 where not): m < 2.0, a >= b, 2.0 < m, m == 0;
    //the compiler calls opLt, opLe, opGt, opGe, opEq, opNe (and the reversed _r versions) with any return type
    r = engine->RegisterObjectMethod("Map", "Map@+ opLt(const Map &in m) const", FH_SCRIPT_METHODPR(GeoMapf,SmallerThen,(const GeoMapf *) const,GeoMapf*)); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opLt(const float &in v) const", FH_SCRIPT_METHODPR(GeoMapf,SmallerThen,(const float&) const,GeoMapf*)); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opLt_r(const float &in v) const", FH_SCRIPT_METHODPR(GeoMapf,LargerThen,(const float&) const,GeoMapf*)); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opLe(const Map &in m) const", FH_SCRIPT_METHODPR(GeoMapf,SmallerEqualThen,(const GeoMapf *) const,GeoMapf*)); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opLe(const float &in v) const", FH_SCRIPT_METHODPR(GeoMapf,SmallerEqualThen,(const float&) const,GeoMapf*)); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opLe_r(const float &in v) const", FH_SCRIPT_METHODPR(GeoMapf,LargerEqualThen,(const float&) const,GeoMapf*)); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opGt(const Map &in m) const", FH_SCRIPT_METHODPR(GeoMapf,LargerThen,(const GeoMapf *) const,GeoMapf*)); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opGt(const float &in v) const", FH_SCRIPT_METHODPR(GeoMapf,LargerThen,(const float&) const,GeoMapf*)); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opGt_r(const float &in v) const", FH_SCRIPT_METHODPR(GeoMapf,SmallerThen,(const float&) const,GeoMapf*)); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opGe(const Map &in m) const", FH_SCRIPT_METHODPR(GeoMapf,LargerEqualThen,(const GeoMapf *) const,GeoMapf*)); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opGe(const float &in v) const", FH_SCRIPT_METHODPR(GeoMapf,LargerEqualThen,(const float&) const,GeoMapf*)); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opGe_r(const float &in v) const", FH_SCRIPT_METHODPR(GeoMapf,SmallerEqualThen,(const float&) const,GeoMapf*)); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opEq(const Map &in m) const", FH_SCRIPT_METHODPR(GeoMapf,EqualTo,(const GeoMapf *) const,GeoMapf*)); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opEq(const float &in v) const", FH_SCRIPT_METHODPR(GeoMapf,EqualTo,(const float&) const,GeoMapf*)); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opEq_r(const float &in v) const", FH_SCRIPT_METHODPR(GeoMapf,EqualTo,(const float&) const,GeoMapf*)); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opNe(const Map &in m) const", FH_SCRIPT_METHODPR(GeoMapf,NotEqualTo,(const GeoMapf *) const,GeoMapf*)); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opNe(const float &in v) const", FH_SCRIPT_METHODPR(GeoMapf,NotEqualTo,(const float&) const,GeoMapf*)); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opNe_r(const float &in v) const", FH_SCRIPT_METHODPR(GeoMapf,NotEqualTo,(const float&) const,GeoMapf*)); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opNot() const", FH_SCRIPT_METHODPR(GeoMapf,Negate,() const,GeoMapf*)); assert( r >= 0 );

    //register logical operators
    r = engine->RegisterObjectMethod("Map", "Map@+ opCom() const", FH_SCRIPT_METHODPR(GeoMapf,Negate,() const,GeoMapf*)); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opAnd(const Map &in m) const", FH_SCRIPT_METHODPR(GeoMapf,And,(const GeoMapf *) const,GeoMapf*)); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opOr(const Map &in m) const", FH_SCRIPT_METHODPR(GeoMapf,Or,(const GeoMapf *) const,GeoMapf*)); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opXor(const Map &in m) const", FH_SCRIPT_METHODPR(GeoMapf,Xor,(const GeoMapf *) const,GeoMapf*)); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opAnd( const float &in v) const", FH_SCRIPT_METHODPR(GeoMapf,And,(const float&) const,GeoMapf*)); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opOr( const float &in v) const", FH_SCRIPT_METHODPR(GeoMapf,Or,(const float&) const,GeoMapf*)); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opXor( const float &in v) const", FH_SCRIPT_METHODPR(GeoMapf,Xor,(const float&) const,GeoMapf*)); assert( r >= 0 );
    //register logical assignment operators
    r = engine->RegisterObjectMethod("Map", "Map& opAndAssign(const Map &in m)", FH_SCRIPT_METHODPR(GeoMapf,AndAssign,(const GeoMapf *),GeoMapf*)); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map& opOrAssign(const Map &in m)", FH_SCRIPT_METHODPR(GeoMapf,OrAssign,(const GeoMapf *),GeoMapf*)); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map& opXorAssign(const Map &in m)", FH_SCRIPT_METHODPR(GeoMapf,XorAssign,(const GeoMapf *),GeoMapf*)); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map& opAndAssign(const float &in v)", FH_SCRIPT_METHODPR(GeoMapf,AndAssign,(const float&),GeoMapf*)); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map& opOrAssign(const float &in v)", FH_SCRIPT_METHODPR(GeoMapf,OrAssign,(const float&),GeoMapf*)); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map& opXorAssign(const float &in v)", FH_SCRIPT_METHODPR(GeoMapf,XorAssign,(const float&),GeoMapf*)); assert( r >= 0 );

    //reverse mathematical operators
    r = engine->RegisterObjectMethod("Map", "Map@+ opAdd_r(const float &in v)", FH_SCRIPT_METHODPR(GeoMapf,OpAdd_r,(const float&) const,GeoMapf*)); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opMul_r(const float &in v)", FH_SCRIPT_METHODPR(GeoMapf,OpMul_r,(const float&) const,GeoMapf*)); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opSub_r(const float &in v)", FH_SCRIPT_METHODPR(GeoMapf,OpSub_r,(const float&) const,GeoMapf*)); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opDiv_r(const float &in v)", FH_SCRIPT_METHODPR(GeoMapf,OpDiv_r,(const float&) const,GeoMapf*)); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opPow_r(const float &in v)", FH_SCRIPT_METHODPR(GeoMapf,OpPow_r,(const float&) const,GeoMapf*)); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opMod_r(const float &in v)", FH_SCRIPT_METHODPR(GeoMapf,OpMod_r,(const float&) const,GeoMapf*)); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opAnd_r(const float &in v)", FH_SCRIPT_METHODPR(GeoMapf,And_r,(const float&) const,GeoMapf*)); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opOr_r(const float &in v)", FH_SCRIPT_METHODPR(GeoMapf,Or_r,(const float&) const,GeoMapf*)); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opXor_r(const float &in v)", FH_SCRIPT_METHODPR(GeoMapf,Xor_r,(const float&) const,GeoMapf*)); assert( r >= 0 );

    r = engine->RegisterObjectMethod("Map", "Map@+ eq_r(const float &in v)", FH_SCRIPT_METHODPR(GeoMapf,EqualTo_r,(const float&) const,GeoMapf*)); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ neq_r(const float &in v)", FH_SCRIPT_METHODPR(GeoMapf,NotEqualTo_r,(const float&) const,GeoMapf*)); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opShl_r(const float &in v)", FH_SCRIPT_METHODPR(GeoMapf,SmallerThen_r,(const float&) const,GeoMapf*)); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opShr_r(const float &in v)", FH_SCRIPT_METHODPR(GeoMapf,LargerThen_r,(const float&) const,GeoMapf*)); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map& opShlAssign_r(const float &in v)", FH_SCRIPT_METHODPR(GeoMapf,SmallerEqualThen_r,(const float&) const,GeoMapf*)); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map& opShrAssign_r(const float &in v)", FH_SCRIPT_METHODPR(GeoMapf,LargerEqualThen_r,(const float&) const,GeoMapf*)); assert( r >= 0 );


    r =engine->RegisterGlobalFunction("Map @+sin(const Map &in s)", FH_SCRIPT_FUNCTIONPR( sin,(const GeoMapf*),GeoMapf*)); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+cos(const Map &in s)", FH_SCRIPT_FUNCTIONPR( cos,(const GeoMapf*),GeoMapf*)); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+sinh(const Map &in s)", FH_SCRIPT_FUNCTIONPR( sinh,(const GeoMapf*),GeoMapf*)); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+cosh(const Map &in s)", FH_SCRIPT_FUNCTIONPR( cosh,(const GeoMapf*),GeoMapf*)); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @atan2(const Map &in s,const Map &in s2)", FH_SCRIPT_FUNCTIONPR( atan2,(const GeoMapf*,const GeoMapf*),GeoMapf*)); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+tan(const Map &in s)", FH_SCRIPT_FUNCTIONPR( tan,(const GeoMapf*),GeoMapf*)); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+tanh(const Map &in s)", FH_SCRIPT_FUNCTIONPR( tanh,(const GeoMapf*),GeoMapf*)); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+acos(const Map &in s)", FH_SCRIPT_FUNCTIONPR( acos,(const GeoMapf*),GeoMapf*)); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+asin(const Map &in s)", FH_SCRIPT_FUNCTIONPR( asin,(const GeoMapf*),GeoMapf*)); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+acosh(const Map &in s)", FH_SCRIPT_FUNCTIONPR( acosh,(const GeoMapf*),GeoMapf*)); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+asinh(const Map &in s)", FH_SCRIPT_FUNCTIONPR( asinh,(const GeoMapf*),GeoMapf*)); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+atan(const Map &in s)", FH_SCRIPT_FUNCTIONPR( atan,(const GeoMapf*),GeoMapf*)); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+atanh(const Map &in s)", FH_SCRIPT_FUNCTIONPR( atanh,(const GeoMapf*),GeoMapf*)); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+sqrt(const Map &in s)", FH_SCRIPT_FUNCTIONPR( sqrt,(const GeoMapf*),GeoMapf*)); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+abs(const Map &in s)", FH_SCRIPT_FUNCTIONPR( abs,(const GeoMapf*),GeoMapf*)); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+exp(const Map &in s)", FH_SCRIPT_FUNCTIONPR( exp,(const GeoMapf*),GeoMapf*)); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+log(const Map &in s)", FH_SCRIPT_FUNCTIONPR( log,(const GeoMapf*),GeoMapf*)); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @log10(const Map &in s)", FH_SCRIPT_FUNCTIONPR( log10,(const GeoMapf*),GeoMapf*)); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @log2(const Map &in s)", FH_SCRIPT_FUNCTIONPR( log2,(const GeoMapf*),GeoMapf*)); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+round(const Map &in s)", FH_SCRIPT_FUNCTIONPR( round,(const GeoMapf*),GeoMapf*)); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+floor(const Map &in s)", FH_SCRIPT_FUNCTIONPR( floor,(const GeoMapf*),GeoMapf*)); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+ceil(const Map &in s)", FH_SCRIPT_FUNCTIONPR( ceil,(const GeoMapf*),GeoMapf*)); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+erf(const Map &in s)", FH_SCRIPT_FUNCTIONPR( erf,(const GeoMapf*),GeoMapf*)); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+hypot(const Map &in s,const Map &in s2)", FH_SCRIPT_FUNCTIONPR( hypot,(const GeoMapf*,const GeoMapf*),GeoMapf*)); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+lgamma(const Map &in s)", FH_SCRIPT_FUNCTIONPR( lgamma,(const GeoMapf*),GeoMapf*)); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+gamma(const Map &in s)", FH_SCRIPT_FUNCTIONPR( tgamma,(const GeoMapf*),GeoMapf*)); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+min(const Map &in s,const Map &in s2)", FH_SCRIPT_FUNCTIONPR( min,(const GeoMapf*,const GeoMapf*),GeoMapf*)); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+max(const Map &in s,const Map &in s2)", FH_SCRIPT_FUNCTIONPR( max,(const GeoMapf*,const GeoMapf*),GeoMapf*)); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+sign(const Map &in s)", FH_SCRIPT_FUNCTIONPR( sign,(const GeoMapf*),GeoMapf*)); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+IsMV(const Map &in s)", FH_SCRIPT_FUNCTIONPR( IsMV,(const GeoMapf*),GeoMapf*)); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+SetMV(const Map &in s)", FH_SCRIPT_FUNCTIONPR( SetMV,(const GeoMapf*),GeoMapf*)); assert(r >= 0);

    r =engine->RegisterGlobalFunction("Map @+MapAverage(const Map &in s)", FH_SCRIPT_FUNCTIONPR( MapAverage,(const GeoMapf*),GeoMapf*)); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+WindowAverage(const Map &in s, const double windowsize)", FH_SCRIPT_FUNCTIONPR( MapWindowAverage,(const GeoMapf*, const double),GeoMapf*)); assert(r >= 0);
    r =engine->RegisterGlobalFunction("double Average(const Map &in s)", FH_SCRIPT_FUNCTIONPR( MapAverageRed,(const GeoMapf*),double)); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+MapTotal(const Map &in s)", FH_SCRIPT_FUNCTIONPR( MapTotal,(const GeoMapf*),GeoMapf*)); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+WindowTotal(const Map &in s, const double windowsize)", FH_SCRIPT_FUNCTIONPR( MapWindowTotal,(const GeoMapf*, const double),GeoMapf*)); assert(r >= 0);
    r =engine->RegisterGlobalFunction("double Total(const Map &in s)", FH_SCRIPT_FUNCTIONPR( MapTotalRed,(const GeoMapf*),double)); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+MapMinimum(const Map &in s)", FH_SCRIPT_FUNCTIONPR( MapMinimum,(const GeoMapf*),GeoMapf*)); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+WindowMinimum(const Map &in s, const double windowsize)", FH_SCRIPT_FUNCTIONPR( MapWindowMinimum,(const GeoMapf*, const double),GeoMapf*)); assert(r >= 0);
    r =engine->RegisterGlobalFunction("double Minimum(const Map &in s)", FH_SCRIPT_FUNCTIONPR( MapMinimumRed,(const GeoMapf*),double)); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+MapMaximum(const Map &in s)", FH_SCRIPT_FUNCTIONPR( MapMaximum,(const GeoMapf*),GeoMapf*)); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+WindowMaximum(const Map &in s, const double windowsize)", FH_SCRIPT_FUNCTIONPR( MapWindowMaximum,(const GeoMapf*, const double),GeoMapf*)); assert(r >= 0);
    r =engine->RegisterGlobalFunction("double Maximum(const Map &in s)", FH_SCRIPT_FUNCTIONPR( MapMaximumRed,(const GeoMapf*),double)); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+MapVariance(const Map &in s)", FH_SCRIPT_FUNCTIONPR( MapVariance,(const GeoMapf*),GeoMapf*)); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+WindowVariance(const Map &in s, const double windowsize)", FH_SCRIPT_FUNCTIONPR( MapWindowVariance,(const GeoMapf*, const double),GeoMapf*)); assert(r >= 0);
    r =engine->RegisterGlobalFunction("double Variance(const Map &in s)", FH_SCRIPT_FUNCTIONPR( MapVarianceRed,(const GeoMapf*),double)); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+MapStandardDeviation(const Map &in s)", FH_SCRIPT_FUNCTIONPR( MapStandardDeviation,(const GeoMapf*),GeoMapf*)); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+WindowStandardDeviation(const Map &in s, const double windowsize)", FH_SCRIPT_FUNCTIONPR( MapWindowStandardDeviation,(const GeoMapf*, const double),GeoMapf*)); assert(r >= 0);
    r =engine->RegisterGlobalFunction("double StandardDeviation(const Map &in s)", FH_SCRIPT_FUNCTIONPR( MapStandardDeviationRed,(const GeoMapf*),double)); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+MapMajority(const Map &in s)", FH_SCRIPT_FUNCTIONPR( MapMajority,(const GeoMapf*),GeoMapf*)); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+WindowMajority(const Map &in s, const double windowsize)", FH_SCRIPT_FUNCTIONPR( MapWindowMajority,(const GeoMapf*, const double ),GeoMapf*)); assert(r >= 0);
    r =engine->RegisterGlobalFunction("double Majority(const Map &in s)", FH_SCRIPT_FUNCTIONPR( MapMajorityRed,(const GeoMapf*),double)); assert(r >= 0);



}

#endif // MAPSCRIPTING_H
