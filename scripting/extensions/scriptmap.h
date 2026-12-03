#ifndef MAPSCRIPTING_H
#define MAPSCRIPTING_H


#include "../geospatial/map/map.h"
#include "../geospatial/map/maptrigonometrics.h"
#include "../algorithms/rasteralgorithms/mapstats.h"

#include "scriptobjectbase.h"
#include "functional"
//#include "../../external/asbind20/include/asbind20/asbind.hpp"

class AS_Map : public cTMapf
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


    std::function<void(cTMap *,std::string)>                AS_writefunc;
    std::function<void(std::vector<cTMap *>,std::string)>   AS_writefunclist;
    std::function<cTMap *(std::string)>                     AS_readfunc;
    std::function<cTMap *(std::string,int)>                 AS_readbandfunc;
    std::function<cTMap *(std::string,int)>                 AS_readbandabsfunc;
    std::function<std::vector<cTMap *>(std::string)>              AS_readallfunc;
    std::function<void(cTMap *,std::string,int)>            AS_writebandfunc;

    bool           AS_Created           = false;
    bool           AS_IsSingleValue     = false;
    bool           AS_IsLDD             = false;

    bool           AS_IsBandLoadable    = false;
    int            AS_TotalNBands       = 1;
    std::string    AS_BandFilePath      = "";
    bool           AS_IsBand            = false;
    int            AS_Bandn             = 0;

};
inline static cTMapf * MapFactory()
{
    return new cTMapf(nullptr,1,1, 0,0,1.0,1.0,"");
}
inline static cTMapf * MapFactory(int rows, int columns)
{
    return new cTMapf(nullptr,columns, rows, 0,0,1.0,1.0,"");
}
inline static cTMapf * MapFactory(int rows, int columns, float dx)
{
    return new cTMapf(nullptr,columns, rows, 0,0,dx,dx,"");
}
inline static cTMapf * MapFactory(int rows, int columns, float dx, float dy)
{
    return new cTMapf(nullptr,columns, rows, 0,0,dx,dy,"");
}
inline static cTMapf * MapFactory(int rows, int columns, float dx, float dy, float north, float west)
{
    return new cTMapf(nullptr,columns, rows, north,west,dx,dy,"");
}
inline static cTMapf * MapFactory(int rows, int columns, float dx,  float dy, float north, float west, float val)
{
    cTMapf*ret = new cTMapf(nullptr,columns, rows, north,west,dx,dy,"");
    ret->setAllValue(val);
    return ret;
}

inline void RegisterScriptMap(asIScriptEngine* engine)
{
    int r = engine->RegisterObjectType("Map",0,asOBJ_REF );  assert( r >= 0 );

    //register constructors by using factory functions
    r = engine->RegisterObjectBehaviour("Map",asBEHAVE_FACTORY,"Map@+ C0()",asFUNCTIONPR(MapFactory,(),cTMapf *),asCALL_CDECL); assert( r >= 0 );
    r = engine->RegisterObjectBehaviour("Map",asBEHAVE_FACTORY,"Map@+ C1(int rows, int columns)",asFUNCTIONPR(MapFactory,(),cTMapf *),asCALL_CDECL); assert( r >= 0 );
    r = engine->RegisterObjectBehaviour("Map",asBEHAVE_FACTORY,"Map@+ C1(int rows, int columns)",asFUNCTIONPR(MapFactory,(int,int),cTMapf *),asCALL_CDECL); assert( r >= 0 );
    r = engine->RegisterObjectBehaviour("Map",asBEHAVE_FACTORY,"Map@+ C2(int rows, int columns, float dx)",asFUNCTIONPR(MapFactory,(int,int,float),cTMapf *),asCALL_CDECL); assert( r >= 0 );
    r = engine->RegisterObjectBehaviour("Map",asBEHAVE_FACTORY,"Map@+ C3(int rows, int columns, float dx, float dy)",asFUNCTIONPR(MapFactory,(int, int, float,float),cTMapf *),asCALL_CDECL); assert( r >= 0 );
    r = engine->RegisterObjectBehaviour("Map",asBEHAVE_FACTORY,"Map@+ C4(int rows, int columns, float dx, float dy, float north, float west)",asFUNCTIONPR(MapFactory,(int,int,float,float,float,float),cTMapf *),asCALL_CDECL);  assert( r >= 0 );
    r = engine->RegisterObjectBehaviour("Map",asBEHAVE_FACTORY,"Map@+ C7(int rows, int columns, float dx, float dy, float north, float west,float value)",asFUNCTIONPR(MapFactory,(int,int,float,float,float,float,float),cTMapf *),asCALL_CDECL);  assert( r >= 0 );
    /*r = engine->RegisterObjectBehaviour("Map",asBEHAVE_FACTORY,"Map@+ C8(int rows, int columns, float dx, float dy,float value, float north, float west, string proj)",asFUNCTIONPR(MapFactory,(int,int,float,float,float,float,float, std::string),cTMapf *),asCALL_CDECL);  assert( r >= 0 );
    r = engine->RegisterObjectBehaviour("Map",asBEHAVE_FACTORY,"Map@+ C5(int)",asFUNCTIONPR(MapFactory,(int),cTMapf *),asCALL_CDECL); assert( r >= 0 );
    r = engine->RegisterObjectBehaviour("Map",asBEHAVE_FACTORY,"Map@+ C6(float)",asFUNCTIONPR(MapFactory,(float),cTMapf *),asCALL_CDECL); assert( r >= 0 );
    r = engine->RegisterObjectBehaviour("Map",asBEHAVE_FACTORY,"Map@+ C6(Region r, int rows, int cols)",asFUNCTIONPR(MapFactory,(BoundingBox,int,int),cTMapf *),asCALL_CDECL); assert( r >= 0 );
    r = engine->RegisterObjectBehaviour("Map",asBEHAVE_FACTORY,"Map@+ C6(Region r, int rows, int cols, GeoProjection &in p)",asFUNCTIONPR(MapFactory,(BoundingBox, int,int,GeoProjection*),cTMapf *),asCALL_CDECL); assert( r >= 0 );
    //r = engine->RegisterObjectBehaviour("Map",asBEHAVE_FACTORY,"Map& C7(int rows, int columns, BoundingBox &in extent)",asFUNCTIONPR(MapFactory,(float),cTMapf *),asCALL_CDECL); assert( r >= 0 );
*/
    //register reference counting for garbage collecting
    //(through free functions, see ObjectAddRef: cTMap has two base classes)
    r = engine->RegisterObjectBehaviour("Map",asBEHAVE_ADDREF,"void f()",asFUNCTION(ObjectAddRef<cTMapf>),asCALL_CDECL_OBJLAST); assert( r >= 0 );
    r = engine->RegisterObjectBehaviour("Map",asBEHAVE_RELEASE,"void f()",asFUNCTION(ObjectRelease<cTMapf>),asCALL_CDECL_OBJLAST); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map& opAssign(const Map &in m)", asMETHODPR(cTMapf,Assign,(const cTMapf &),cTMapf&), asCALL_THISCALL); assert( r >= 0 );


    //register member functions
    r = engine->RegisterObjectMethod("Map", "int Rows()", asMETHOD(cTMapf,nrRows), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "int Cols()", asMETHOD(cTMapf,nrCols), asCALL_THISCALL); assert( r >= 0 );

    r = engine->RegisterObjectMethod("Map", "double CellSizeX()", asMETHOD(cTMapf,cellSizeX), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "double CellSizeY()", asMETHOD(cTMapf,cellSizeY), asCALL_THISCALL); assert( r >= 0 );


    r = engine->RegisterObjectMethod("Map", "float North()", asMETHOD(cTMapf,North), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "float West()", asMETHOD(cTMapf,West), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "float& opIndex(int, int)", asMETHOD(cTMapf,Value), asCALL_THISCALL); assert( r >= 0 );

    //operators acting on reference types take a special class method that takes and returns a pointer
    r = engine->RegisterObjectMethod("Map", "Map@+ opAdd(const Map &in m) const", asMETHODPR(cTMapf,OpAdd,(const cTMapf *) const,cTMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opSub(const Map &in m) const", asMETHODPR(cTMapf,OpSub,(const cTMapf *) const,cTMapf*), asCALL_THISCALL); assert( r >= 0 );//r = engine->RegisterObjectMethod("Map", "Map opSub(const Map &in m)", asMETHODPR(cTMapf,operator-,(const cTMapf &),cTMapf), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opMul(const Map &in m) const", asMETHODPR(cTMapf,OpMul,(const cTMapf *) const,cTMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opDiv(const Map &in m) const", asMETHODPR(cTMapf,OpDiv,(const cTMapf *) const,cTMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opPow(const Map &in m) const", asMETHODPR(cTMapf,OpPow,(const cTMapf *) const,cTMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opMod(const Map &in m) const", asMETHODPR(cTMapf,OpMod,(const cTMapf *) const,cTMapf*), asCALL_THISCALL); assert( r >= 0 );

    r = engine->RegisterObjectMethod("Map", "Map@+ opAdd(const float &in v) const", asMETHODPR(cTMapf,OpAdd,(const float&) const,cTMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opMul(const float &in v) const", asMETHODPR(cTMapf,OpMul,(const float&) const,cTMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opSub(const float &in v) const", asMETHODPR(cTMapf,OpSub,(const float&) const,cTMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opDiv(const float &in v) const", asMETHODPR(cTMapf,OpDiv,(const float&) const,cTMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opPow(const float &in v) const", asMETHODPR(cTMapf,OpPow,(const float&) const,cTMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opMod(const float &in v) const", asMETHODPR(cTMapf,OpMod,(const float&) const,cTMapf*), asCALL_THISCALL); assert( r >= 0 );

    //assignment operators

    r = engine->RegisterObjectMethod("Map", "Map& opAddAssign(const Map &in m)", asMETHODPR(cTMapf,OpAddAssign,(const cTMapf *),cTMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map& opMulAssign(const Map &in m)", asMETHODPR(cTMapf,OpMulAssign,(const cTMapf *),cTMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map& opSubAssign(const Map &in m)", asMETHODPR(cTMapf,OpSubAssign,(const cTMapf *),cTMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map& opDivAssign(const Map &in m)", asMETHODPR(cTMapf,OpDivAssign,(const cTMapf *),cTMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map& opPowAssign(const Map &in m)", asMETHODPR(cTMapf,OpPowAssign,(const cTMapf *),cTMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map& opModAssign(const Map &in m)", asMETHODPR(cTMapf,OpModAssign,(const cTMapf *),cTMapf*), asCALL_THISCALL); assert( r >= 0 );

    r = engine->RegisterObjectMethod("Map", "Map& opAddAssign(const float &in v)", asMETHODPR(cTMapf,OpAddAssign,(const float &),cTMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map& opMulAssign(const float &in v)", asMETHODPR(cTMapf,OpMulAssign,(const float &),cTMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map& opSubAssign(const float &in v)", asMETHODPR(cTMapf,OpSubAssign,(const float &),cTMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map& opDivAssign(const float &in v)", asMETHODPR(cTMapf,OpDivAssign,(const float &),cTMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map& opPowAssign(const float &in v)", asMETHODPR(cTMapf,OpPowAssign,(const float &),cTMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map& opModAssign(const float &in v)", asMETHODPR(cTMapf,OpModAssign,(const float &),cTMapf*), asCALL_THISCALL); assert( r >= 0 );

    //register comparison operators

    r = engine->RegisterObjectMethod("Map", "Map@+ eq(const Map &in m) const", asMETHODPR(cTMapf,EqualTo,(const cTMapf *) const ,cTMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ neq(const Map &in m) const", asMETHODPR(cTMapf,NotEqualTo,(const cTMapf *) const,cTMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opShl(const Map &in m) const", asMETHODPR(cTMapf,SmallerThen,(const cTMapf *) const,cTMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opShr(const Map &in m) const", asMETHODPR(cTMapf,LargerThen,(const cTMapf *) const,cTMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opShlAssign(const Map &in m) const", asMETHODPR(cTMapf,SmallerEqualThen,(const cTMapf *) const,cTMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opShrAssign(const Map &in m) const", asMETHODPR(cTMapf,LargerEqualThen,(const cTMapf *) const,cTMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ eq(const float &in v) const", asMETHODPR(cTMapf,EqualTo,(const float&) const,cTMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ neq(const float &in v) const", asMETHODPR(cTMapf,NotEqualTo,(const float&) const,cTMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opShl(const float &in v) const", asMETHODPR(cTMapf,SmallerThen,(const float&) const,cTMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opShr(const float &in v) const", asMETHODPR(cTMapf,LargerThen,(const float&) const,cTMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opShlAssign(const float &in v) const", asMETHODPR(cTMapf,SmallerEqualThen,(const float&) const,cTMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opShrAssign(const float &in v) const", asMETHODPR(cTMapf,LargerEqualThen,(const float&) const,cTMapf*), asCALL_THISCALL); assert( r >= 0 );

    //comparisons as operators (a map of 1 where the comparison holds, 0 where not): m < 2.0, a >= b, 2.0 < m, m == 0;
    //the compiler calls opLt, opLe, opGt, opGe, opEq, opNe (and the reversed _r versions) with any return type
    r = engine->RegisterObjectMethod("Map", "Map@+ opLt(const Map &in m) const", asMETHODPR(cTMapf,SmallerThen,(const cTMapf *) const,cTMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opLt(const float &in v) const", asMETHODPR(cTMapf,SmallerThen,(const float&) const,cTMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opLt_r(const float &in v) const", asMETHODPR(cTMapf,LargerThen,(const float&) const,cTMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opLe(const Map &in m) const", asMETHODPR(cTMapf,SmallerEqualThen,(const cTMapf *) const,cTMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opLe(const float &in v) const", asMETHODPR(cTMapf,SmallerEqualThen,(const float&) const,cTMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opLe_r(const float &in v) const", asMETHODPR(cTMapf,LargerEqualThen,(const float&) const,cTMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opGt(const Map &in m) const", asMETHODPR(cTMapf,LargerThen,(const cTMapf *) const,cTMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opGt(const float &in v) const", asMETHODPR(cTMapf,LargerThen,(const float&) const,cTMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opGt_r(const float &in v) const", asMETHODPR(cTMapf,SmallerThen,(const float&) const,cTMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opGe(const Map &in m) const", asMETHODPR(cTMapf,LargerEqualThen,(const cTMapf *) const,cTMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opGe(const float &in v) const", asMETHODPR(cTMapf,LargerEqualThen,(const float&) const,cTMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opGe_r(const float &in v) const", asMETHODPR(cTMapf,SmallerEqualThen,(const float&) const,cTMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opEq(const Map &in m) const", asMETHODPR(cTMapf,EqualTo,(const cTMapf *) const,cTMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opEq(const float &in v) const", asMETHODPR(cTMapf,EqualTo,(const float&) const,cTMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opEq_r(const float &in v) const", asMETHODPR(cTMapf,EqualTo,(const float&) const,cTMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opNe(const Map &in m) const", asMETHODPR(cTMapf,NotEqualTo,(const cTMapf *) const,cTMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opNe(const float &in v) const", asMETHODPR(cTMapf,NotEqualTo,(const float&) const,cTMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opNe_r(const float &in v) const", asMETHODPR(cTMapf,NotEqualTo,(const float&) const,cTMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opNot() const", asMETHODPR(cTMapf,Negate,() const,cTMapf*), asCALL_THISCALL); assert( r >= 0 );

    //register logical operators
    r = engine->RegisterObjectMethod("Map", "Map@+ opCom() const", asMETHODPR(cTMapf,Negate,() const,cTMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opAnd(const Map &in m) const", asMETHODPR(cTMapf,And,(const cTMapf *) const,cTMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opOr(const Map &in m) const", asMETHODPR(cTMapf,Or,(const cTMapf *) const,cTMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opXor(const Map &in m) const", asMETHODPR(cTMapf,Xor,(const cTMapf *) const,cTMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opAnd( const float &in v) const", asMETHODPR(cTMapf,And,(const float&) const,cTMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opOr( const float &in v) const", asMETHODPR(cTMapf,Or,(const float&) const,cTMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opXor( const float &in v) const", asMETHODPR(cTMapf,Xor,(const float&) const,cTMapf*), asCALL_THISCALL); assert( r >= 0 );
    //register logical assignment operators
    r = engine->RegisterObjectMethod("Map", "Map& opAndAssign(const Map &in m)", asMETHODPR(cTMapf,AndAssign,(const cTMapf *),cTMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map& opOrAssign(const Map &in m)", asMETHODPR(cTMapf,OrAssign,(const cTMapf *),cTMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map& opXorAssign(const Map &in m)", asMETHODPR(cTMapf,XorAssign,(const cTMapf *),cTMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map& opAndAssign(const float &in v)", asMETHODPR(cTMapf,AndAssign,(const float&),cTMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map& opOrAssign(const float &in v)", asMETHODPR(cTMapf,OrAssign,(const float&),cTMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map& opXorAssign(const float &in v)", asMETHODPR(cTMapf,XorAssign,(const float&),cTMapf*), asCALL_THISCALL); assert( r >= 0 );

    //reverse mathematical operators
    r = engine->RegisterObjectMethod("Map", "Map@+ opAdd_r(const float &in v)", asMETHODPR(cTMapf,OpAdd_r,(const float&) const,cTMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opMul_r(const float &in v)", asMETHODPR(cTMapf,OpMul_r,(const float&) const,cTMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opSub_r(const float &in v)", asMETHODPR(cTMapf,OpSub_r,(const float&) const,cTMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opDiv_r(const float &in v)", asMETHODPR(cTMapf,OpDiv_r,(const float&) const,cTMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opPow_r(const float &in v)", asMETHODPR(cTMapf,OpPow_r,(const float&) const,cTMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opMod_r(const float &in v)", asMETHODPR(cTMapf,OpMod_r,(const float&) const,cTMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opAnd_r(const float &in v)", asMETHODPR(cTMapf,And_r,(const float&) const,cTMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opOr_r(const float &in v)", asMETHODPR(cTMapf,Or_r,(const float&) const,cTMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opXor_r(const float &in v)", asMETHODPR(cTMapf,Xor_r,(const float&) const,cTMapf*), asCALL_THISCALL); assert( r >= 0 );

    r = engine->RegisterObjectMethod("Map", "Map@+ eq_r(const float &in v)", asMETHODPR(cTMapf,EqualTo_r,(const float&) const,cTMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ neq_r(const float &in v)", asMETHODPR(cTMapf,NotEqualTo_r,(const float&) const,cTMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opShl_r(const float &in v)", asMETHODPR(cTMapf,SmallerThen_r,(const float&) const,cTMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map@+ opShr_r(const float &in v)", asMETHODPR(cTMapf,LargerThen_r,(const float&) const,cTMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map& opShlAssign_r(const float &in v)", asMETHODPR(cTMapf,SmallerEqualThen_r,(const float&) const,cTMapf*), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectMethod("Map", "Map& opShrAssign_r(const float &in v)", asMETHODPR(cTMapf,LargerEqualThen_r,(const float&) const,cTMapf*), asCALL_THISCALL); assert( r >= 0 );


    r =engine->RegisterGlobalFunction("Map @+sin(const Map &in s)", asFUNCTIONPR( sin,(const cTMapf*),cTMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+cos(const Map &in s)", asFUNCTIONPR( cos,(const cTMapf*),cTMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+sinh(const Map &in s)", asFUNCTIONPR( sinh,(const cTMapf*),cTMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+cosh(const Map &in s)", asFUNCTIONPR( cosh,(const cTMapf*),cTMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @atan2(const Map &in s,const Map &in s2)", asFUNCTIONPR( atan2,(const cTMapf*,const cTMapf*),cTMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+tan(const Map &in s)", asFUNCTIONPR( tan,(const cTMapf*),cTMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+tanh(const Map &in s)", asFUNCTIONPR( tanh,(const cTMapf*),cTMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+acos(const Map &in s)", asFUNCTIONPR( acos,(const cTMapf*),cTMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+asin(const Map &in s)", asFUNCTIONPR( asin,(const cTMapf*),cTMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+acosh(const Map &in s)", asFUNCTIONPR( acosh,(const cTMapf*),cTMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+asinh(const Map &in s)", asFUNCTIONPR( asinh,(const cTMapf*),cTMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+atan(const Map &in s)", asFUNCTIONPR( atan,(const cTMapf*),cTMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+atanh(const Map &in s)", asFUNCTIONPR( atanh,(const cTMapf*),cTMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+sqrt(const Map &in s)", asFUNCTIONPR( sqrt,(const cTMapf*),cTMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+abs(const Map &in s)", asFUNCTIONPR( abs,(const cTMapf*),cTMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+exp(const Map &in s)", asFUNCTIONPR( exp,(const cTMapf*),cTMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+log(const Map &in s)", asFUNCTIONPR( log,(const cTMapf*),cTMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @log10(const Map &in s)", asFUNCTIONPR( log10,(const cTMapf*),cTMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @log2(const Map &in s)", asFUNCTIONPR( log2,(const cTMapf*),cTMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+round(const Map &in s)", asFUNCTIONPR( round,(const cTMapf*),cTMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+floor(const Map &in s)", asFUNCTIONPR( floor,(const cTMapf*),cTMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+ceil(const Map &in s)", asFUNCTIONPR( ceil,(const cTMapf*),cTMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+erf(const Map &in s)", asFUNCTIONPR( erf,(const cTMapf*),cTMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+hypot(const Map &in s,const Map &in s2)", asFUNCTIONPR( hypot,(const cTMapf*,const cTMapf*),cTMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+lgamma(const Map &in s)", asFUNCTIONPR( lgamma,(const cTMapf*),cTMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+gamma(const Map &in s)", asFUNCTIONPR( tgamma,(const cTMapf*),cTMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+min(const Map &in s,const Map &in s2)", asFUNCTIONPR( min,(const cTMapf*,const cTMapf*),cTMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+max(const Map &in s,const Map &in s2)", asFUNCTIONPR( max,(const cTMapf*,const cTMapf*),cTMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+sign(const Map &in s)", asFUNCTIONPR( sign,(const cTMapf*),cTMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+IsMV(const Map &in s)", asFUNCTIONPR( IsMV,(const cTMapf*),cTMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+SetMV(const Map &in s)", asFUNCTIONPR( SetMV,(const cTMapf*),cTMapf*), asCALL_CDECL); assert(r >= 0);

    r =engine->RegisterGlobalFunction("Map @+MapAverage(const Map &in s)", asFUNCTIONPR( MapAverage,(const cTMapf*),cTMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+WindowAverage(const Map &in s, const double windowsize)", asFUNCTIONPR( MapWindowAverage,(const cTMapf*, const double),cTMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("double Average(const Map &in s)", asFUNCTIONPR( MapAverageRed,(const cTMapf*),double), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+MapTotal(const Map &in s)", asFUNCTIONPR( MapTotal,(const cTMapf*),cTMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+WindowTotal(const Map &in s, const double windowsize)", asFUNCTIONPR( MapWindowTotal,(const cTMapf*, const double),cTMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("double Total(const Map &in s)", asFUNCTIONPR( MapTotalRed,(const cTMapf*),double), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+MapMinimum(const Map &in s)", asFUNCTIONPR( MapMinimum,(const cTMapf*),cTMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+WindowMinimum(const Map &in s, const double windowsize)", asFUNCTIONPR( MapWindowMinimum,(const cTMapf*, const double),cTMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("double Minimum(const Map &in s)", asFUNCTIONPR( MapMinimumRed,(const cTMapf*),double), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+MapMaximum(const Map &in s)", asFUNCTIONPR( MapMaximum,(const cTMapf*),cTMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+WindowMaximum(const Map &in s, const double windowsize)", asFUNCTIONPR( MapWindowMaximum,(const cTMapf*, const double),cTMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("double Maximum(const Map &in s)", asFUNCTIONPR( MapMaximumRed,(const cTMapf*),double), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+MapVariance(const Map &in s)", asFUNCTIONPR( MapVariance,(const cTMapf*),cTMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+WindowVariance(const Map &in s, const double windowsize)", asFUNCTIONPR( MapWindowVariance,(const cTMapf*, const double),cTMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("double Variance(const Map &in s)", asFUNCTIONPR( MapVarianceRed,(const cTMapf*),double), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+MapStandardDeviation(const Map &in s)", asFUNCTIONPR( MapStandardDeviation,(const cTMapf*),cTMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+WindowStandardDeviation(const Map &in s, const double windowsize)", asFUNCTIONPR( MapWindowStandardDeviation,(const cTMapf*, const double),cTMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("double StandardDeviation(const Map &in s)", asFUNCTIONPR( MapStandardDeviationRed,(const cTMapf*),double), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+MapMajority(const Map &in s)", asFUNCTIONPR( MapMajority,(const cTMapf*),cTMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("Map @+WindowMajority(const Map &in s, const double windowsize)", asFUNCTIONPR( MapWindowMajority,(const cTMapf*, const double ),cTMapf*), asCALL_CDECL); assert(r >= 0);
    r =engine->RegisterGlobalFunction("double Majority(const Map &in s)", asFUNCTIONPR( MapMajorityRed,(const cTMapf*),double), asCALL_CDECL); assert(r >= 0);



}

#endif // MAPSCRIPTING_H
