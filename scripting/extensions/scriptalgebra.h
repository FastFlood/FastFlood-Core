#ifndef LINEARALGEBRASCRIPTING_H
#define LINEARALGEBRASCRIPTING_H

#include "../scriptengine.h"
#include "../../util/vec.h"


static inline void AS_ASVector2C0(void * mem)
{

    new(mem)  LSMVector2();
}

static inline void AS_ASVector2C1(void * mem, float x, float y)
{

    new(mem)  LSMVector2(x,y);
}

static inline void AS_ASVector3C0(void * mem)
{

    new(mem)  LSMVector3();
}

static inline void AS_ASVector3C1(void * mem, float x, float y, float z)
{

    new(mem)  LSMVector3(x,y,z);
}

static inline void AS_ASVector4C0(void * mem)
{

    new(mem)  LSMVector4();
}

static inline void AS_ASVector4C1(void * mem, float x, float y, float z, float w)
{

    new(mem)  LSMVector4(x,y,z,w);
}


static void AS_ASMatrix4C0(void *mem)                          { new(mem) LSMMatrix4x4(); }
static void AS_ASMatrix4Copy(void *mem, const LSMMatrix4x4 &o) { new(mem) LSMMatrix4x4(o); }

inline void RegisterLinearAlgebraScripting(asIScriptEngine *engine)
{
    //lifetime tracking with custom constructor, destructor and assign operator
    //int r = sm->m_Engine->RegisterObjectType("UILayer", sizeof(ASUILayer), asOBJ_VALUE | asOBJ_POD| asOBJ_APP_CLASS_ALLINTS|asGetTypeTraits<ASUILayer>());
    //sm->m_Engine->RegisterObjectBehaviour("UILayer", asBEHAVE_CONSTRUCT, "void CSF0()", asFUNCTIONPR(AS_ASUILayerC0,(void*),void), asCALL_CDECL_OBJLAST);
    //sm->m_Engine->RegisterObjectBehaviour("UILayer", asBEHAVE_DESTRUCT, "void f()", asFUNCTION(AS_ASUILayerD0), asCALL_CDECL_OBJLAST);
    //sm->m_Engine->RegisterObjectMethod("UILayer", "UILayer& opAssign(const UILayer &in m)", asMETHODPR(ASUILayer,Assign,(ASUILayer *),ASUILayer*), asCALL_THISCALL); assert( r >= 0 );


    //vec2
    int r = 1;
    engine->RegisterObjectType("vec2", sizeof(LSMVector2), asOBJ_VALUE | asOBJ_POD| asOBJ_APP_CLASS_ALLFLOATS | asGetTypeTraits<LSMVector2>()); assert( r >= 0 );
    engine->RegisterObjectProperty("vec2", "float x", asOFFSET(LSMVector2,x)); assert( r >= 0 );
    engine->RegisterObjectProperty("vec2", "float y", asOFFSET(LSMVector2,y)); assert( r >= 0 );
    engine->RegisterObjectBehaviour("vec2", asBEHAVE_LIST_CONSTRUCT, "void f(int &in) {float,float}", asMETHODPR(LSMVector2,FromCSList, (void*),void), asCALL_THISCALL);
    engine->RegisterObjectBehaviour("vec2", asBEHAVE_CONSTRUCT, "void CSF0()", asFUNCTIONPR(AS_ASVector2C0,(void*),void), asCALL_CDECL_OBJFIRST);
    engine->RegisterObjectBehaviour("vec2", asBEHAVE_CONSTRUCT, "void CSF1(float x, float y)", asFUNCTIONPR(AS_ASVector2C1,(void*,float,float),void), asCALL_CDECL_OBJFIRST);

    engine->RegisterObjectMethod("vec2", "vec2 opAdd(const vec2 &in m) const", asMETHODPR(LSMVector2,operator+,(const LSMVector2 &) const , LSMVector2), asCALL_THISCALL); assert( r >= 0 );
    engine->RegisterObjectMethod("vec2", "vec2 opSub(const vec2 &in m) const", asMETHODPR(LSMVector2,operator-,(const LSMVector2 &) const , LSMVector2), asCALL_THISCALL); assert( r >= 0 );
    engine->RegisterObjectMethod("vec2", "vec2 opMul(float m) const", asMETHODPR(LSMVector2,operator*,(float) const , LSMVector2), asCALL_THISCALL); assert( r >= 0 );
    engine->RegisterObjectMethod("vec2", "vec2 opDiv(float m) const", asMETHODPR(LSMVector2,operator/,(float) const , LSMVector2), asCALL_THISCALL); assert( r >= 0 );
    engine->RegisterObjectMethod("vec2", "vec2 opMul_r(float m) const", asMETHODPR(LSMVector2,operator*,(float) const , LSMVector2), asCALL_THISCALL); assert( r >= 0 );

    //vec3
    engine->RegisterObjectType("vec3", sizeof(LSMVector3), asOBJ_VALUE | asOBJ_POD| asOBJ_APP_CLASS_ALLFLOATS| asGetTypeTraits<LSMVector3>()); assert( r >= 0 );
    engine->RegisterObjectBehaviour("vec3", asBEHAVE_LIST_CONSTRUCT, "void f(int &in) {float,float,float}", asMETHODPR(LSMVector3,AS_FromList, (void*),void), asCALL_THISCALL);
    engine->RegisterObjectBehaviour("vec3", asBEHAVE_CONSTRUCT, "void CSF0()", asFUNCTIONPR(AS_ASVector3C0,(void*),void), asCALL_CDECL_OBJFIRST);
    engine->RegisterObjectBehaviour("vec3", asBEHAVE_CONSTRUCT, "void CSF1(float x, float y, float z)", asFUNCTIONPR(AS_ASVector3C1,(void*,float,float,float),void), asCALL_CDECL_OBJFIRST);


    engine->RegisterObjectProperty("vec3", "float x", asOFFSET(LSMVector3,x)); assert( r >= 0 );
    engine->RegisterObjectProperty("vec3", "float y", asOFFSET(LSMVector3,y)); assert( r >= 0 );
    engine->RegisterObjectProperty("vec3", "float z", asOFFSET(LSMVector3,z)); assert( r >= 0 );

    engine->RegisterObjectMethod("vec3", "vec3 opAdd(const vec3 &in m) const", asMETHODPR(LSMVector3,operator+,(const LSMVector3 &) const , LSMVector3), asCALL_THISCALL); assert( r >= 0 );
    engine->RegisterObjectMethod("vec3", "vec3 opSub(const vec3 &in m) const", asMETHODPR(LSMVector3,operator-,(const LSMVector3 &) const , LSMVector3), asCALL_THISCALL); assert( r >= 0 );
    engine->RegisterObjectMethod("vec3", "vec3 opMul(float m) const", asMETHODPR(LSMVector3,operator*,(const float &) const , LSMVector3), asCALL_THISCALL); assert( r >= 0 );
    engine->RegisterObjectMethod("vec3", "vec3 opDiv(float m) const", asMETHODPR(LSMVector3,operator/,(const float &) const , LSMVector3), asCALL_THISCALL); assert( r >= 0 );
    engine->RegisterObjectMethod("vec3", "vec3 opMul_r(float m) const", asMETHODPR(LSMVector3,operator*,(const float &) const , LSMVector3), asCALL_THISCALL); assert( r >= 0 );

    //dot product
    //r = sm->m_Engine->RegisterGlobalFunction("Table @LoadTable(const string &in s)", asFUNCTION( AS_LoadTableFromFile), asCALL_CDECL); assert( r >= 0 );
    engine->RegisterGlobalFunction("vec3 cross(const vec3 &in v1, const vec3 &in v2)",asFUNCTION(LSMVector3::CrossProduct),asCALL_CDECL);
    //cross product
    engine->RegisterGlobalFunction("float dot(const vec3 &in v1,const vec3 &in v2)",asFUNCTION(LSMVector3::VDot),asCALL_CDECL);
    //normalization
    engine->RegisterGlobalFunction("vec3 normalize(const vec3 &in v1)",asFUNCTION(LSMVector3::VNormalize),asCALL_CDECL);
    //length
    engine->RegisterGlobalFunction("float length(const vec3 &in v1)",asFUNCTION(LSMVector3::VLength),asCALL_CDECL);
    //distance
    engine->RegisterGlobalFunction("float distance(const vec3 &in v1, const vec3 &in v2)",asFUNCTION(LSMVector3::VDistance),asCALL_CDECL);
    //reflect
    engine->RegisterGlobalFunction("float reflect(const vec3 &in v1, const vec3 &in v2)",asFUNCTION(LSMVector3::VReflect),asCALL_CDECL);
    //refract
    engine->RegisterGlobalFunction("float refract(const vec3 &in v1, const vec3 &in v2, float eta)",asFUNCTION(LSMVector3::VRefract),asCALL_CDECL);
    //


    engine->RegisterGlobalFunction("float dot(const vec2 &in v1,const vec2 &in v2)",asFUNCTION(LSMVector2::VDot),asCALL_CDECL);
    //normalization
    engine->RegisterGlobalFunction("vec2 normalize(const vec2 &in v1)",asFUNCTION(LSMVector2::VNormalize),asCALL_CDECL);
    //length
    engine->RegisterGlobalFunction("float length(const vec2 &in v1)",asFUNCTION(LSMVector2::VLength),asCALL_CDECL);
    //distance
    engine->RegisterGlobalFunction("float distance(const vec2 &in v1, const vec2 &in v2)",asFUNCTION(LSMVector2::VDistance),asCALL_CDECL);

    //vec4
    engine->RegisterObjectType("vec4", sizeof(LSMVector4), asOBJ_VALUE | asOBJ_APP_CLASS_ALLFLOATS| asOBJ_POD| asGetTypeTraits<LSMVector4>()); assert( r >= 0 );
    engine->RegisterObjectProperty("vec4", "float x", asOFFSET(LSMVector4,x)); assert( r >= 0 );
    engine->RegisterObjectProperty("vec4", "float y", asOFFSET(LSMVector4,y)); assert( r >= 0 );
    engine->RegisterObjectProperty("vec4", "float z", asOFFSET(LSMVector4,z)); assert( r >= 0 );
    engine->RegisterObjectProperty("vec4", "float w", asOFFSET(LSMVector4,w)); assert( r >= 0 );

    engine->RegisterObjectBehaviour("vec4", asBEHAVE_CONSTRUCT, "void CSF0()", asFUNCTIONPR(AS_ASVector4C0,(void*),void), asCALL_CDECL_OBJFIRST);
    engine->RegisterObjectBehaviour("vec4", asBEHAVE_CONSTRUCT, "void CSF1(float x, float y, float z, float w)", asFUNCTIONPR(AS_ASVector4C1,(void*,float,float,float,float),void), asCALL_CDECL_OBJFIRST);


    // -----------------------------------------------------------------------------
    //  vec4 ‑ extended registration
    // -----------------------------------------------------------------------------
    /*  NOTE
     *  – keep this grouped with the existing vec4 block
     *  – uses the same wrapper ctors (AS_ASVector4C0 / C1) you already defined
     */

    // ------------------------------------------------------------------
    // extra arithmetic operators
    // ------------------------------------------------------------------
    r = engine->RegisterObjectMethod("vec4",
            "vec4 opAdd(float s) const",
            asMETHODPR(LSMVector4, operator+, (float) const, LSMVector4), asCALL_THISCALL); assert(r >= 0);

    r = engine->RegisterObjectMethod("vec4",
            "vec4 opSub(float s) const",
            asMETHODPR(LSMVector4, operator-, (float) const, LSMVector4), asCALL_THISCALL); assert(r >= 0);

    r = engine->RegisterObjectMethod("vec4",
            "vec4 opMul(const vec4 &in v) const",
            asMETHODPR(LSMVector4, operator*, (const LSMVector4 &) const, LSMVector4), asCALL_THISCALL); assert(r >= 0);

    r = engine->RegisterObjectMethod("vec4",
            "vec4 opDiv(const vec4 &in v) const",
            asMETHODPR(LSMVector4, operator/, (const LSMVector4 &) const, LSMVector4), asCALL_THISCALL); assert(r >= 0);

    r = engine->RegisterObjectMethod("vec4",
            "vec4 opNeg() const",
            asMETHODPR(LSMVector4, operator-, () const, LSMVector4), asCALL_THISCALL); assert(r >= 0);

    // assignment operators --------------------------------------------------------
    r = engine->RegisterObjectMethod("vec4",
            "vec4& opAddAssign(const vec4 &in)",
            asMETHODPR(LSMVector4, operator+=, (const LSMVector4 &), LSMVector4&), asCALL_THISCALL); assert(r >= 0);

    r = engine->RegisterObjectMethod("vec4",
            "vec4& opAddAssign(float)",
            asMETHODPR(LSMVector4, operator+=, (float), LSMVector4&), asCALL_THISCALL); assert(r >= 0);

    r = engine->RegisterObjectMethod("vec4",
            "vec4& opSubAssign(const vec4 &in)",
            asMETHODPR(LSMVector4, operator-=, (const LSMVector4 &), LSMVector4&), asCALL_THISCALL); assert(r >= 0);

    r = engine->RegisterObjectMethod("vec4",
            "vec4& opSubAssign(float)",
            asMETHODPR(LSMVector4, operator-=, (float), LSMVector4&), asCALL_THISCALL); assert(r >= 0);

    r = engine->RegisterObjectMethod("vec4",
            "vec4& opMulAssign(const vec4 &in)",
            asMETHODPR(LSMVector4, operator*=, (const LSMVector4 &), LSMVector4&), asCALL_THISCALL); assert(r >= 0);

    r = engine->RegisterObjectMethod("vec4",
            "vec4& opMulAssign(float)",
            asMETHODPR(LSMVector4, operator*=, (float), LSMVector4&), asCALL_THISCALL); assert(r >= 0);

    r = engine->RegisterObjectMethod("vec4",
            "vec4& opDivAssign(const vec4 &in)",
            asMETHODPR(LSMVector4, operator/=, (const LSMVector4 &), LSMVector4&), asCALL_THISCALL); assert(r >= 0);

    r = engine->RegisterObjectMethod("vec4",
            "vec4& opDivAssign(float)",
            asMETHODPR(LSMVector4, operator/=, (float), LSMVector4&), asCALL_THISCALL); assert(r >= 0);

    // ------------------------------------------------------------------
    // utility methods
    // ------------------------------------------------------------------
    r = engine->RegisterObjectMethod("vec4", "void Normalize()",  asMETHOD(LSMVector4, Normalize),  asCALL_THISCALL); assert(r >= 0);
    r = engine->RegisterObjectMethod("vec4", "vec4 normalized() const",
                                     asMETHOD(LSMVector4, normalized), asCALL_THISCALL);            assert(r >= 0);
    r = engine->RegisterObjectMethod("vec4", "float length() const",
                                     asMETHOD(LSMVector4, length),     asCALL_THISCALL);            assert(r >= 0);
    r = engine->RegisterObjectMethod("vec4", "float lengthSquared() const",
                                     asMETHOD(LSMVector4, lengthSquared), asCALL_THISCALL);        assert(r >= 0);
    r = engine->RegisterObjectMethod("vec4", "vec3 xyz() const",
                                     asMETHOD(LSMVector4, xyz),        asCALL_THISCALL);            assert(r >= 0);
    r = engine->RegisterObjectMethod("vec4", "vec3 toEuler() const",
                                     asMETHOD(LSMVector4, ToEulerAngles), asCALL_THISCALL);         assert(r >= 0);

    // ------------------------------------------------------------------
    // global helper functions (quaternion & interpolation)
    // ------------------------------------------------------------------
    r = engine->RegisterGlobalFunction("vec4 quatMultiply(const vec4 &in, const vec4 &in)",
           asFUNCTIONPR(LSMVector4::QMultiply,(const LSMVector4&,const LSMVector4&),LSMVector4), asCALL_CDECL); assert(r >= 0);

    r = engine->RegisterGlobalFunction("vec4 quatFromEuler(double roll,double pitch,double yaw)",
           asFUNCTIONPR(LSMVector4::QFromEulerAngles,(double,double,double),LSMVector4), asCALL_CDECL);         assert(r >= 0);

    r = engine->RegisterGlobalFunction("vec4 quatFromAxisAngle(double x,double y,double z,double  angle)",
           asFUNCTIONPR(LSMVector4::QFromAxisAngle,(double,double,double,double),LSMVector4), asCALL_CDECL); assert(r >= 0);

    r = engine->RegisterGlobalFunction("vec4 lerp(const vec4 &in, const vec4 &in, float)",
           asFUNCTIONPR(LSMVector4::Lerp,(const LSMVector4&,const LSMVector4&,float),LSMVector4), asCALL_CDECL);   assert(r >= 0);

    r = engine->RegisterGlobalFunction("vec4 slerp(const vec4 &in, const vec4 &in, float)",
           asFUNCTIONPR(LSMVector4::Slerp,(const LSMVector4&,const LSMVector4&,float),LSMVector4), asCALL_CDECL);  assert(r >= 0);


    //matrix4x4
    // -----------------------------------------------------------------------------
    //  type
    // -----------------------------------------------------------------------------
    r = engine->RegisterObjectType("mat4x4",
            sizeof(LSMMatrix4x4),
            asOBJ_VALUE | asOBJ_APP_CLASS_ALLFLOATS | asOBJ_POD | asGetTypeTraits<LSMMatrix4x4>());  assert(r >= 0);

    // -----------------------------------------------------------------------------
    //  behaviours (ctors / dtor  –  trivial POD so only ctors are needed)
    // -----------------------------------------------------------------------------
    r = engine->RegisterObjectBehaviour("mat4x4", asBEHAVE_CONSTRUCT,
            "void CSF0()",
            asFUNCTION(AS_ASMatrix4C0), asCALL_CDECL_OBJFIRST);     assert(r >= 0);

    r = engine->RegisterObjectBehaviour("mat4x4", asBEHAVE_CONSTRUCT,
            "void CSFcp(const mat4x4 &in)",
            asFUNCTION(AS_ASMatrix4Copy), asCALL_CDECL_OBJFIRST);   assert(r >= 0);

    // -----------------------------------------------------------------------------
    //  arithmetic operators
    // -----------------------------------------------------------------------------
    r = engine->RegisterObjectMethod("mat4x4",
            "mat4x4 opMul(const mat4x4 &in m) const",
            asMETHODPR(LSMMatrix4x4, operator*, (const LSMMatrix4x4 &), LSMMatrix4x4), asCALL_THISCALL); assert(r >= 0);

    r = engine->RegisterObjectMethod("mat4x4",
            "vec4 opMul(const vec4 &in v) const",
            asMETHODPR(LSMMatrix4x4, operator*, (const LSMVector4 &), LSMVector4),      asCALL_THISCALL); assert(r >= 0);

    r = engine->RegisterObjectMethod("mat4x4",
            "vec3 opMul(const vec3 &in v) const",
            asMETHODPR(LSMMatrix4x4, operator*, (const LSMVector3 &), LSMVector3),      asCALL_THISCALL); assert(r >= 0);

    // -----------------------------------------------------------------------------
    //  in‑place helpers
    // -----------------------------------------------------------------------------
    r = engine->RegisterObjectMethod("mat4x4", "void setIdentity()",
            asMETHOD(LSMMatrix4x4, SetIdentity), asCALL_THISCALL);  assert(r >= 0);

    r = engine->RegisterObjectMethod("mat4x4", "void transpose()",
            asMETHOD(LSMMatrix4x4, Transpose),  asCALL_THISCALL);   assert(r >= 0);

    r = engine->RegisterObjectMethod("mat4x4", "void invert()",
            asMETHOD(LSMMatrix4x4, Invert),     asCALL_THISCALL);   assert(r >= 0);

    r = engine->RegisterObjectMethod("mat4x4", "void multiplyBy(const mat4x4 &in)",
            asMETHOD(LSMMatrix4x4, MultiplyBy), asCALL_THISCALL);   assert(r >= 0);

    // -----------------------------------------------------------------------------
    //  transform builders
    // -----------------------------------------------------------------------------
    r = engine->RegisterObjectMethod("mat4x4",
            "void setTranslation(float x, float y, float z)",
            asMETHOD(LSMMatrix4x4, SetTranslation), asCALL_THISCALL);                   assert(r >= 0);

    r = engine->RegisterObjectMethod("mat4x4",
            "void setScaling(float sx, float sy, float sz)",
            asMETHOD(LSMMatrix4x4, SetScaling),     asCALL_THISCALL);                   assert(r >= 0);

    r = engine->RegisterObjectMethod("mat4x4",
            "void setRotation(const vec3 &in axis, float angle)",
            asMETHOD(LSMMatrix4x4, SetRotation),    asCALL_THISCALL);                   assert(r >= 0);

    r = engine->RegisterObjectMethod("mat4x4",
            "void setPerspective(float verticalFov, float aspect, float nearPlane, float farPlane)",
            asMETHOD(LSMMatrix4x4, SetPerspective), asCALL_THISCALL);                   assert(r >= 0);

    r = engine->RegisterObjectMethod("mat4x4",
            "void setOrtho(float left, float right, float bottom, float top, float nearPlane, float farPlane)",
            asMETHOD(LSMMatrix4x4, SetOrtho),       asCALL_THISCALL);                   assert(r >= 0);

    r = engine->RegisterObjectMethod("mat4x4",
            "void setLookAt(const vec3 &in from, const vec3 &in to, const vec3 &in up)",
            asMETHOD(LSMMatrix4x4, SetLookAt),      asCALL_THISCALL);                   assert(r >= 0);

    // -----------------------------------------------------------------------------
    //  miscellaneous helpers
    // -----------------------------------------------------------------------------
    r = engine->RegisterObjectMethod("mat4x4",
            "void setCoefficient(uint r, uint c, float v)",
            asMETHOD(LSMMatrix4x4, SetCoefficient), asCALL_THISCALL);                   assert(r >= 0);


    //matrixnxn



    //helper functions





}




#endif // LINEARALGEBRASCRIPTING_H
