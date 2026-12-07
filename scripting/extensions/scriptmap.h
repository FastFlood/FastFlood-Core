#ifndef MAPSCRIPTING_H
#define MAPSCRIPTING_H


#include "../geospatial/map/map.h"
#include "../geospatial/map/maptrigonometrics.h"
#include "../algorithms/rasteralgorithms/mapstats.h"

#include "scriptobjectbase.h"
#include "functional"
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
    r = engine->RegisterObjectBehaviour("Map",asBEHAVE_FACTORY,"Map@+ C0()",asFUNCTIONPR(MapFactory,(),GeoMapf *),asCALL_CDECL); assert( r >= 0 );
    r = engine->RegisterObjectBehaviour("Map",asBEHAVE_FACTORY,"Map@+ C1(int rows, int columns)",asFUNCTIONPR(MapFactory,(),GeoMapf *),asCALL_CDECL); assert( r >= 0 );
    r = engine->RegisterObjectBehaviour("Map",asBEHAVE_FACTORY,"Map@+ C1(int rows, int columns)",asFUNCTIONPR(MapFactory,(int,int),GeoMapf *),asCALL_CDECL); assert( r >= 0 );
    r = engine->RegisterObjectBehaviour("Map",asBEHAVE_FACTORY,"Map@+ C2(int rows, int columns, float dx)",asFUNCTIONPR(MapFactory,(int,int,float),GeoMapf *),asCALL_CDECL); assert( r >= 0 );
    r = engine->RegisterObjectBehaviour("Map",asBEHAVE_FACTORY,"Map@+ C3(int rows, int columns, float dx, float dy)",asFUNCTIONPR(MapFactory,(int, int, float,float),GeoMapf *),asCALL_CDECL); assert( r >= 0 );
    r = engine->RegisterObjectBehaviour("Map",asBEHAVE_FACTORY,"Map@+ C4(int rows, int columns, float dx, float dy, float north, float west)",asFUNCTIONPR(MapFactory,(int,int,float,float,float,float),GeoMapf *),asCALL_CDECL);  assert( r >= 0 );
    r = engine->RegisterObjectBehaviour("Map",asBEHAVE_FACTORY,"Map@+ C7(int rows, int columns, float dx, float dy, float north, float west,float value)",asFUNCTIONPR(MapFactory,(int,int,float,float,float,float,float),GeoMapf *),asCALL_CDECL);  assert( r >= 0 );
    /*r = engine->RegisterObjectBehaviour("Map",asBEHAVE_FACTORY,"Map@+ C8(int rows, int columns, float dx, float dy,float value, float north, float west, string proj)",asFUNCTIONPR(MapFactory,(int,int,float,float,float,float,float, std::string),GeoMapf *),asCALL_CDECL);  assert( r >= 0 );
    r = engine->RegisterObjectBehaviour("Map",asBEHAVE_FACTORY,"Map@+ C5(int)",asFUNCTIONPR(MapFactory,(int),GeoMapf *),asCALL_CDECL); assert( r >= 0 );
    r = engine->RegisterObjectBehaviour("Map",asBEHAVE_FACTORY,"Map@+ C6(float)",asFUNCTIONPR(MapFactory,(float),GeoMapf *),asCALL_CDECL); assert( r >= 0 );
    r = engine->RegisterObjectBehaviour("Map",asBEHAVE_FACTORY,"Map@+ C6(Region r, int rows, int cols)",asFUNCTIONPR(MapFactory,(BoundingBox,int,int),GeoMapf *),asCALL_CDECL); assert( r >= 0 );
    r = engine->RegisterObjectBehaviour("Map",asBEHAVE_FACTORY,"Map@+ C6(Region r, int rows, int cols, GeoProjection &in p)",asFUNCTIONPR(MapFactory,(BoundingBox, int,int,GeoProjection*),GeoMapf *),asCALL_CDECL); assert( r >= 0 );
    //r = engine->RegisterObjectBehaviour("Map",asBEHAVE_FACTORY,"Map& C7(int rows, int columns, BoundingBox &in extent)",asFUNCTIONPR(MapFactory,(float),GeoMapf *),asCALL_CDECL); assert( r >= 0 );
*/
    //register reference counting for garbage collecting
    //(through free functions, see ObjectAddRef: GeoMap has two base classes)
    r = engine->RegisterObjectBehaviour("Map",asBEHAVE_ADDREF,"void f()",asFUNCTION(ObjectAddRef<GeoMapf>),asCALL_CDECL_OBJLAST); assert( r >= 0 );
    r = engine->RegisterObjectBehaviour("Map",asBEHAVE_RELEASE,"void f()",asFUNCTION(ObjectRelease<GeoMapf>),asCALL_CDECL_OBJLAST); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map& opAssign(const Map &in m)", asMETHODPR(GeoMapf,Assign,(const GeoMapf &),GeoMapf&), asCALL_THISCALL); assert( r >= 0 );


    //register member functions
    r = engine->RegisterObjectMethod("Map", "int Rows()", asMETHOD(GeoMapf,nrRows), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "int Cols()", asMETHOD(GeoMapf,nrCols), asCALL_THISCALL); assert( r >= 0 );

    r = engine->RegisterObjectMethod("Map", "double CellSizeX()", asMETHOD(GeoMapf,cellSizeX), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "double CellSizeY()", asMETHOD(GeoMapf,cellSizeY), asCALL_THISCALL); assert( r >= 0 );


    r = engine->RegisterObjectMethod("Map", "float North()", asMETHOD(GeoMapf,North), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "float West()", asMETHOD(GeoMapf,West), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "float& opIndex(int, int)", asMETHOD(GeoMapf,Value), asCALL_THISCALL); assert( r >= 0 );

    //operators acting on reference types take a special class method that takes and returns a pointer
    r = engine->RegisterObjectMethod("Map", "Map@+ opAdd(const Map &in m) const", asMETHODPR(GeoMapf,OpAdd,(const GeoMapf *) const,GeoMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opSub(const Map &in m) const", asMETHODPR(GeoMapf,OpSub,(const GeoMapf *) const,GeoMapf*), asCALL_THISCALL); assert( r >= 0 );//r = engine->RegisterObjectMethod("Map", "Map opSub(const Map &in m)", asMETHODPR(GeoMapf,operator-,(const GeoMapf &),GeoMapf), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opMul(const Map &in m) const", asMETHODPR(GeoMapf,OpMul,(const GeoMapf *) const,GeoMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opDiv(const Map &in m) const", asMETHODPR(GeoMapf,OpDiv,(const GeoMapf *) const,GeoMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opPow(const Map &in m) const", asMETHODPR(GeoMapf,OpPow,(const GeoMapf *) const,GeoMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opMod(const Map &in m) const", asMETHODPR(GeoMapf,OpMod,(const GeoMapf *) const,GeoMapf*), asCALL_THISCALL); assert( r >= 0 );

    r = engine->RegisterObjectMethod("Map", "Map@+ opAdd(const float &in v) const", asMETHODPR(GeoMapf,OpAdd,(const float&) const,GeoMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opMul(const float &in v) const", asMETHODPR(GeoMapf,OpMul,(const float&) const,GeoMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opSub(const float &in v) const", asMETHODPR(GeoMapf,OpSub,(const float&) const,GeoMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opDiv(const float &in v) const", asMETHODPR(GeoMapf,OpDiv,(const float&) const,GeoMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opPow(const float &in v) const", asMETHODPR(GeoMapf,OpPow,(const float&) const,GeoMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opMod(const float &in v) const", asMETHODPR(GeoMapf,OpMod,(const float&) const,GeoMapf*), asCALL_THISCALL); assert( r >= 0 );

    //assignment operators

    r = engine->RegisterObjectMethod("Map", "Map& opAddAssign(const Map &in m)", asMETHODPR(GeoMapf,OpAddAssign,(const GeoMapf *),GeoMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map& opMulAssign(const Map &in m)", asMETHODPR(GeoMapf,OpMulAssign,(const GeoMapf *),GeoMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map& opSubAssign(const Map &in m)", asMETHODPR(GeoMapf,OpSubAssign,(const GeoMapf *),GeoMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map& opDivAssign(const Map &in m)", asMETHODPR(GeoMapf,OpDivAssign,(const GeoMapf *),GeoMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map& opPowAssign(const Map &in m)", asMETHODPR(GeoMapf,OpPowAssign,(const GeoMapf *),GeoMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map& opModAssign(const Map &in m)", asMETHODPR(GeoMapf,OpModAssign,(const GeoMapf *),GeoMapf*), asCALL_THISCALL); assert( r >= 0 );

    r = engine->RegisterObjectMethod("Map", "Map& opAddAssign(const float &in v)", asMETHODPR(GeoMapf,OpAddAssign,(const float &),GeoMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map& opMulAssign(const float &in v)", asMETHODPR(GeoMapf,OpMulAssign,(const float &),GeoMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map& opSubAssign(const float &in v)", asMETHODPR(GeoMapf,OpSubAssign,(const float &),GeoMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map& opDivAssign(const float &in v)", asMETHODPR(GeoMapf,OpDivAssign,(const float &),GeoMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map& opPowAssign(const float &in v)", asMETHODPR(GeoMapf,OpPowAssign,(const float &),GeoMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map& opModAssign(const float &in v)", asMETHODPR(GeoMapf,OpModAssign,(const float &),GeoMapf*), asCALL_THISCALL); assert( r >= 0 );

    //register comparison operators

    r = engine->RegisterObjectMethod("Map", "Map@+ eq(const Map &in m) const", asMETHODPR(GeoMapf,EqualTo,(const GeoMapf *) const ,GeoMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ neq(const Map &in m) const", asMETHODPR(GeoMapf,NotEqualTo,(const GeoMapf *) const,GeoMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opShl(const Map &in m) const", asMETHODPR(GeoMapf,SmallerThen,(const GeoMapf *) const,GeoMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opShr(const Map &in m) const", asMETHODPR(GeoMapf,LargerThen,(const GeoMapf *) const,GeoMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opShlAssign(const Map &in m) const", asMETHODPR(GeoMapf,SmallerEqualThen,(const GeoMapf *) const,GeoMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opShrAssign(const Map &in m) const", asMETHODPR(GeoMapf,LargerEqualThen,(const GeoMapf *) const,GeoMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ eq(const float &in v) const", asMETHODPR(GeoMapf,EqualTo,(const float&) const,GeoMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ neq(const float &in v) const", asMETHODPR(GeoMapf,NotEqualTo,(const float&) const,GeoMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opShl(const float &in v) const", asMETHODPR(GeoMapf,SmallerThen,(const float&) const,GeoMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opShr(const float &in v) const", asMETHODPR(GeoMapf,LargerThen,(const float&) const,GeoMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opShlAssign(const float &in v) const", asMETHODPR(GeoMapf,SmallerEqualThen,(const float&) const,GeoMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opShrAssign(const float &in v) const", asMETHODPR(GeoMapf,LargerEqualThen,(const float&) const,GeoMapf*), asCALL_THISCALL); assert( r >= 0 );

    //comparisons as operators (a map of 1 where the comparison holds, 0 where not): m < 2.0, a >= b, 2.0 < m, m == 0;
    //the compiler calls opLt, opLe, opGt, opGe, opEq, opNe (and the reversed _r versions) with any return type
    r = engine->RegisterObjectMethod("Map", "Map@+ opLt(const Map &in m) const", asMETHODPR(GeoMapf,SmallerThen,(const GeoMapf *) const,GeoMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opLt(const float &in v) const", asMETHODPR(GeoMapf,SmallerThen,(const float&) const,GeoMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opLt_r(const float &in v) const", asMETHODPR(GeoMapf,LargerThen,(const float&) const,GeoMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opLe(const Map &in m) const", asMETHODPR(GeoMapf,SmallerEqualThen,(const GeoMapf *) const,GeoMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opLe(const float &in v) const", asMETHODPR(GeoMapf,SmallerEqualThen,(const float&) const,GeoMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opLe_r(const float &in v) const", asMETHODPR(GeoMapf,LargerEqualThen,(const float&) const,GeoMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opGt(const Map &in m) const", asMETHODPR(GeoMapf,LargerThen,(const GeoMapf *) const,GeoMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opGt(const float &in v) const", asMETHODPR(GeoMapf,LargerThen,(const float&) const,GeoMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opGt_r(const float &in v) const", asMETHODPR(GeoMapf,SmallerThen,(const float&) const,GeoMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opGe(const Map &in m) const", asMETHODPR(GeoMapf,LargerEqualThen,(const GeoMapf *) const,GeoMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opGe(const float &in v) const", asMETHODPR(GeoMapf,LargerEqualThen,(const float&) const,GeoMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opGe_r(const float &in v) const", asMETHODPR(GeoMapf,SmallerEqualThen,(const float&) const,GeoMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opEq(const Map &in m) const", asMETHODPR(GeoMapf,EqualTo,(const GeoMapf *) const,GeoMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opEq(const float &in v) const", asMETHODPR(GeoMapf,EqualTo,(const float&) const,GeoMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opEq_r(const float &in v) const", asMETHODPR(GeoMapf,EqualTo,(const float&) const,GeoMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opNe(const Map &in m) const", asMETHODPR(GeoMapf,NotEqualTo,(const GeoMapf *) const,GeoMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opNe(const float &in v) const", asMETHODPR(GeoMapf,NotEqualTo,(const float&) const,GeoMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opNe_r(const float &in v) const", asMETHODPR(GeoMapf,NotEqualTo,(const float&) const,GeoMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opNot() const", asMETHODPR(GeoMapf,Negate,() const,GeoMapf*), asCALL_THISCALL); assert( r >= 0 );

    //register logical operators
    r = engine->RegisterObjectMethod("Map", "Map@+ opCom() const", asMETHODPR(GeoMapf,Negate,() const,GeoMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opAnd(const Map &in m) const", asMETHODPR(GeoMapf,And,(const GeoMapf *) const,GeoMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opOr(const Map &in m) const", asMETHODPR(GeoMapf,Or,(const GeoMapf *) const,GeoMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opXor(const Map &in m) const", asMETHODPR(GeoMapf,Xor,(const GeoMapf *) const,GeoMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opAnd( const float &in v) const", asMETHODPR(GeoMapf,And,(const float&) const,GeoMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opOr( const float &in v) const", asMETHODPR(GeoMapf,Or,(const float&) const,GeoMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opXor( const float &in v) const", asMETHODPR(GeoMapf,Xor,(const float&) const,GeoMapf*), asCALL_THISCALL); assert( r >= 0 );
    //register logical assignment operators
    r = engine->RegisterObjectMethod("Map", "Map& opAndAssign(const Map &in m)", asMETHODPR(GeoMapf,AndAssign,(const GeoMapf *),GeoMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map& opOrAssign(const Map &in m)", asMETHODPR(GeoMapf,OrAssign,(const GeoMapf *),GeoMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map& opXorAssign(const Map &in m)", asMETHODPR(GeoMapf,XorAssign,(const GeoMapf *),GeoMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map& opAndAssign(const float &in v)", asMETHODPR(GeoMapf,AndAssign,(const float&),GeoMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map& opOrAssign(const float &in v)", asMETHODPR(GeoMapf,OrAssign,(const float&),GeoMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map& opXorAssign(const float &in v)", asMETHODPR(GeoMapf,XorAssign,(const float&),GeoMapf*), asCALL_THISCALL); assert( r >= 0 );

    //reverse mathematical operators
    r = engine->RegisterObjectMethod("Map", "Map@+ opAdd_r(const float &in v)", asMETHODPR(GeoMapf,OpAdd_r,(const float&) const,GeoMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opMul_r(const float &in v)", asMETHODPR(GeoMapf,OpMul_r,(const float&) const,GeoMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opSub_r(const float &in v)", asMETHODPR(GeoMapf,OpSub_r,(const float&) const,GeoMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opDiv_r(const float &in v)", asMETHODPR(GeoMapf,OpDiv_r,(const float&) const,GeoMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opPow_r(const float &in v)", asMETHODPR(GeoMapf,OpPow_r,(const float&) const,GeoMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opMod_r(const float &in v)", asMETHODPR(GeoMapf,OpMod_r,(const float&) const,GeoMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opAnd_r(const float &in v)", asMETHODPR(GeoMapf,And_r,(const float&) const,GeoMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opOr_r(const float &in v)", asMETHODPR(GeoMapf,Or_r,(const float&) const,GeoMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opXor_r(const float &in v)", asMETHODPR(GeoMapf,Xor_r,(const float&) const,GeoMapf*), asCALL_THISCALL); assert( r >= 0 );

    r = engine->RegisterObjectMethod("Map", "Map@+ eq_r(const float &in v)", asMETHODPR(GeoMapf,EqualTo_r,(const float&) const,GeoMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ neq_r(const float &in v)", asMETHODPR(GeoMapf,NotEqualTo_r,(const float&) const,GeoMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opShl_r(const float &in v)", asMETHODPR(GeoMapf,SmallerThen_r,(const float&) const,GeoMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opShr_r(const float &in v)", asMETHODPR(GeoMapf,LargerThen_r,(const float&) const,GeoMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map& opShlAssign_r(const float &in v)", asMETHODPR(GeoMapf,SmallerEqualThen_r,(const float&) const,GeoMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map& opShrAssign_r(const float &in v)", asMETHODPR(GeoMapf,LargerEqualThen_r,(const float&) const,GeoMapf*), asCALL_THISCALL); assert( r >= 0 );


    r =engine->RegisterGlobalFunction("Map @+sin(const Map &in s)", asFUNCTIONPR( sin,(const GeoMapf*),GeoMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+cos(const Map &in s)", asFUNCTIONPR( cos,(const GeoMapf*),GeoMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+sinh(const Map &in s)", asFUNCTIONPR( sinh,(const GeoMapf*),GeoMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+cosh(const Map &in s)", asFUNCTIONPR( cosh,(const GeoMapf*),GeoMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @atan2(const Map &in s,const Map &in s2)", asFUNCTIONPR( atan2,(const GeoMapf*,const GeoMapf*),GeoMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+tan(const Map &in s)", asFUNCTIONPR( tan,(const GeoMapf*),GeoMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+tanh(const Map &in s)", asFUNCTIONPR( tanh,(const GeoMapf*),GeoMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+acos(const Map &in s)", asFUNCTIONPR( acos,(const GeoMapf*),GeoMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+asin(const Map &in s)", asFUNCTIONPR( asin,(const GeoMapf*),GeoMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+acosh(const Map &in s)", asFUNCTIONPR( acosh,(const GeoMapf*),GeoMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+asinh(const Map &in s)", asFUNCTIONPR( asinh,(const GeoMapf*),GeoMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+atan(const Map &in s)", asFUNCTIONPR( atan,(const GeoMapf*),GeoMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+atanh(const Map &in s)", asFUNCTIONPR( atanh,(const GeoMapf*),GeoMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+sqrt(const Map &in s)", asFUNCTIONPR( sqrt,(const GeoMapf*),GeoMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+abs(const Map &in s)", asFUNCTIONPR( abs,(const GeoMapf*),GeoMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+exp(const Map &in s)", asFUNCTIONPR( exp,(const GeoMapf*),GeoMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+log(const Map &in s)", asFUNCTIONPR( log,(const GeoMapf*),GeoMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @log10(const Map &in s)", asFUNCTIONPR( log10,(const GeoMapf*),GeoMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @log2(const Map &in s)", asFUNCTIONPR( log2,(const GeoMapf*),GeoMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+round(const Map &in s)", asFUNCTIONPR( round,(const GeoMapf*),GeoMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+floor(const Map &in s)", asFUNCTIONPR( floor,(const GeoMapf*),GeoMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+ceil(const Map &in s)", asFUNCTIONPR( ceil,(const GeoMapf*),GeoMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+erf(const Map &in s)", asFUNCTIONPR( erf,(const GeoMapf*),GeoMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+hypot(const Map &in s,const Map &in s2)", asFUNCTIONPR( hypot,(const GeoMapf*,const GeoMapf*),GeoMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+lgamma(const Map &in s)", asFUNCTIONPR( lgamma,(const GeoMapf*),GeoMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+gamma(const Map &in s)", asFUNCTIONPR( tgamma,(const GeoMapf*),GeoMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+min(const Map &in s,const Map &in s2)", asFUNCTIONPR( min,(const GeoMapf*,const GeoMapf*),GeoMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+max(const Map &in s,const Map &in s2)", asFUNCTIONPR( max,(const GeoMapf*,const GeoMapf*),GeoMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+sign(const Map &in s)", asFUNCTIONPR( sign,(const GeoMapf*),GeoMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+IsMV(const Map &in s)", asFUNCTIONPR( IsMV,(const GeoMapf*),GeoMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+SetMV(const Map &in s)", asFUNCTIONPR( SetMV,(const GeoMapf*),GeoMapf*), asCALL_CDECL); assert(r >= 0);

    r =engine->RegisterGlobalFunction("Map @+MapAverage(const Map &in s)", asFUNCTIONPR( MapAverage,(const GeoMapf*),GeoMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+WindowAverage(const Map &in s, const double windowsize)", asFUNCTIONPR( MapWindowAverage,(const GeoMapf*, const double),GeoMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("double Average(const Map &in s)", asFUNCTIONPR( MapAverageRed,(const GeoMapf*),double), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+MapTotal(const Map &in s)", asFUNCTIONPR( MapTotal,(const GeoMapf*),GeoMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+WindowTotal(const Map &in s, const double windowsize)", asFUNCTIONPR( MapWindowTotal,(const GeoMapf*, const double),GeoMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("double Total(const Map &in s)", asFUNCTIONPR( MapTotalRed,(const GeoMapf*),double), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+MapMinimum(const Map &in s)", asFUNCTIONPR( MapMinimum,(const GeoMapf*),GeoMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+WindowMinimum(const Map &in s, const double windowsize)", asFUNCTIONPR( MapWindowMinimum,(const GeoMapf*, const double),GeoMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("double Minimum(const Map &in s)", asFUNCTIONPR( MapMinimumRed,(const GeoMapf*),double), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+MapMaximum(const Map &in s)", asFUNCTIONPR( MapMaximum,(const GeoMapf*),GeoMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+WindowMaximum(const Map &in s, const double windowsize)", asFUNCTIONPR( MapWindowMaximum,(const GeoMapf*, const double),GeoMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("double Maximum(const Map &in s)", asFUNCTIONPR( MapMaximumRed,(const GeoMapf*),double), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+MapVariance(const Map &in s)", asFUNCTIONPR( MapVariance,(const GeoMapf*),GeoMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+WindowVariance(const Map &in s, const double windowsize)", asFUNCTIONPR( MapWindowVariance,(const GeoMapf*, const double),GeoMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("double Variance(const Map &in s)", asFUNCTIONPR( MapVarianceRed,(const GeoMapf*),double), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+MapStandardDeviation(const Map &in s)", asFUNCTIONPR( MapStandardDeviation,(const GeoMapf*),GeoMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+WindowStandardDeviation(const Map &in s, const double windowsize)", asFUNCTIONPR( MapWindowStandardDeviation,(const GeoMapf*, const double),GeoMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("double StandardDeviation(const Map &in s)", asFUNCTIONPR( MapStandardDeviationRed,(const GeoMapf*),double), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+MapMajority(const Map &in s)", asFUNCTIONPR( MapMajority,(const GeoMapf*),GeoMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+WindowMajority(const Map &in s, const double windowsize)", asFUNCTIONPR( MapWindowMajority,(const GeoMapf*, const double ),GeoMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("double Majority(const Map &in s)", asFUNCTIONPR( MapMajorityRed,(const GeoMapf*),double), asCALL_CDECL); assert(r >= 0);



}

#endif // MAPSCRIPTING_H
