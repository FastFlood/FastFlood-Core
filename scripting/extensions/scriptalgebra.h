#ifndef LINEARALGEBRASCRIPTING_H
#define LINEARALGEBRASCRIPTING_H

#include "../scriptengine.h"
#include "../../util/vec.h"
#include "fhscriptcall.h"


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
    engine->RegisterObjectBehaviour("vec2", asBEHAVE_LIST_CONSTRUCT, "void f(int &in) {float,float}", FH_SCRIPT_METHODPR(LSMVector2,FromCSList, (void*),void));
    engine->RegisterObjectBehaviour("vec2", asBEHAVE_CONSTRUCT, "void CSF0()", FH_SCRIPT_OBJFIRSTPR(AS_ASVector2C0,(void*),void));
    engine->RegisterObjectBehaviour("vec2", asBEHAVE_CONSTRUCT, "void CSF1(float x, float y)", FH_SCRIPT_OBJFIRSTPR(AS_ASVector2C1,(void*,float,float),void));

    engine->RegisterObjectMethod("vec2", "vec2 opAdd(const vec2 &in m) const", FH_SCRIPT_METHODPR(LSMVector2,operator+,(const LSMVector2 &) const , LSMVector2)); assert( r >= 0 );
    engine->RegisterObjectMethod("vec2", "vec2 opSub(const vec2 &in m) const", FH_SCRIPT_METHODPR(LSMVector2,operator-,(const LSMVector2 &) const , LSMVector2)); assert( r >= 0 );
    engine->RegisterObjectMethod("vec2", "vec2 opMul(float m) const", FH_SCRIPT_METHODPR(LSMVector2,operator*,(float) const , LSMVector2)); assert( r >= 0 );
    engine->RegisterObjectMethod("vec2", "vec2 opDiv(float m) const", FH_SCRIPT_METHODPR(LSMVector2,operator/,(float) const , LSMVector2)); assert( r >= 0 );
    engine->RegisterObjectMethod("vec2", "vec2 opMul_r(float m) const", FH_SCRIPT_METHODPR(LSMVector2,operator*,(float) const , LSMVector2)); assert( r >= 0 );

    //vec3
    engine->RegisterObjectType("vec3", sizeof(LSMVector3), asOBJ_VALUE | asOBJ_POD| asOBJ_APP_CLASS_ALLFLOATS| asGetTypeTraits<LSMVector3>()); assert( r >= 0 );
    engine->RegisterObjectBehaviour("vec3", asBEHAVE_LIST_CONSTRUCT, "void f(int &in) {float,float,float}", FH_SCRIPT_METHODPR(LSMVector3,AS_FromList, (void*),void));
    engine->RegisterObjectBehaviour("vec3", asBEHAVE_CONSTRUCT, "void CSF0()", FH_SCRIPT_OBJFIRSTPR(AS_ASVector3C0,(void*),void));
    engine->RegisterObjectBehaviour("vec3", asBEHAVE_CONSTRUCT, "void CSF1(float x, float y, float z)", FH_SCRIPT_OBJFIRSTPR(AS_ASVector3C1,(void*,float,float,float),void));


    engine->RegisterObjectProperty("vec3", "float x", asOFFSET(LSMVector3,x)); assert( r >= 0 );
    engine->RegisterObjectProperty("vec3", "float y", asOFFSET(LSMVector3,y)); assert( r >= 0 );
    engine->RegisterObjectProperty("vec3", "float z", asOFFSET(LSMVector3,z)); assert( r >= 0 );

    engine->RegisterObjectMethod("vec3", "vec3 opAdd(const vec3 &in m) const", FH_SCRIPT_METHODPR(LSMVector3,operator+,(const LSMVector3 &) const , LSMVector3)); assert( r >= 0 );
    engine->RegisterObjectMethod("vec3", "vec3 opSub(const vec3 &in m) const", FH_SCRIPT_METHODPR(LSMVector3,operator-,(const LSMVector3 &) const , LSMVector3)); assert( r >= 0 );
    engine->RegisterObjectMethod("vec3", "vec3 opMul(float m) const", FH_SCRIPT_METHODPR(LSMVector3,operator*,(const float &) const , LSMVector3)); assert( r >= 0 );
    engine->RegisterObjectMethod("vec3", "vec3 opDiv(float m) const", FH_SCRIPT_METHODPR(LSMVector3,operator/,(const float &) const , LSMVector3)); assert( r >= 0 );
    engine->RegisterObjectMethod("vec3", "vec3 opMul_r(float m) const", FH_SCRIPT_METHODPR(LSMVector3,operator*,(const float &) const , LSMVector3)); assert( r >= 0 );

    //dot product
    //r = sm->m_Engine->RegisterGlobalFunction("Table @LoadTable(const string &in s)", asFUNCTION( AS_LoadTableFromFile), asCALL_CDECL); assert( r >= 0 );
    engine->RegisterGlobalFunction("vec3 cross(const vec3 &in v1, const vec3 &in v2)",FH_SCRIPT_FUNCTION(LSMVector3::CrossProduct));
    //cross product
    engine->RegisterGlobalFunction("float dot(const vec3 &in v1,const vec3 &in v2)",FH_SCRIPT_FUNCTION(LSMVector3::VDot));
    //normalization
    engine->RegisterGlobalFunction("vec3 normalize(const vec3 &in v1)",FH_SCRIPT_FUNCTION(LSMVector3::VNormalize));
    //length
    engine->RegisterGlobalFunction("float length(const vec3 &in v1)",FH_SCRIPT_FUNCTION(LSMVector3::VLength));
    //distance
    engine->RegisterGlobalFunction("float distance(const vec3 &in v1, const vec3 &in v2)",FH_SCRIPT_FUNCTION(LSMVector3::VDistance));
    //reflect
    engine->RegisterGlobalFunction("float reflect(const vec3 &in v1, const vec3 &in v2)",FH_SCRIPT_FUNCTION(LSMVector3::VReflect));
    //refract
    engine->RegisterGlobalFunction("float refract(const vec3 &in v1, const vec3 &in v2, float eta)",FH_SCRIPT_FUNCTION(LSMVector3::VRefract));
    //


    engine->RegisterGlobalFunction("float dot(const vec2 &in v1,const vec2 &in v2)",FH_SCRIPT_FUNCTION(LSMVector2::VDot));
    //normalization
    engine->RegisterGlobalFunction("vec2 normalize(const vec2 &in v1)",FH_SCRIPT_FUNCTION(LSMVector2::VNormalize));
    //length
    engine->RegisterGlobalFunction("float length(const vec2 &in v1)",FH_SCRIPT_FUNCTION(LSMVector2::VLength));
    //distance
    engine->RegisterGlobalFunction("float distance(const vec2 &in v1, const vec2 &in v2)",FH_SCRIPT_FUNCTION(LSMVector2::VDistance));

    //vec4
    engine->RegisterObjectType("vec4", sizeof(LSMVector4), asOBJ_VALUE | asOBJ_APP_CLASS_ALLFLOATS| asOBJ_POD| asGetTypeTraits<LSMVector4>()); assert( r >= 0 );
    engine->RegisterObjectProperty("vec4", "float x", asOFFSET(LSMVector4,x)); assert( r >= 0 );
    engine->RegisterObjectProperty("vec4", "float y", asOFFSET(LSMVector4,y)); assert( r >= 0 );
    engine->RegisterObjectProperty("vec4", "float z", asOFFSET(LSMVector4,z)); assert( r >= 0 );
    engine->RegisterObjectProperty("vec4", "float w", asOFFSET(LSMVector4,w)); assert( r >= 0 );

    engine->RegisterObjectBehaviour("vec4", asBEHAVE_CONSTRUCT, "void CSF0()", FH_SCRIPT_OBJFIRSTPR(AS_ASVector4C0,(void*),void));
    engine->RegisterObjectBehaviour("vec4", asBEHAVE_CONSTRUCT, "void CSF1(float x, float y, float z, float w)", FH_SCRIPT_OBJFIRSTPR(AS_ASVector4C1,(void*,float,float,float,float),void));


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
            FH_SCRIPT_METHODPR(LSMVector4, operator+, (float) const, LSMVector4)); assert(r >= 0);

    r = engine->RegisterObjectMethod("vec4",
            "vec4 opSub(float s) const",
            FH_SCRIPT_METHODPR(LSMVector4, operator-, (float) const, LSMVector4)); assert(r >= 0);

    r = engine->RegisterObjectMethod("vec4",
            "vec4 opMul(const vec4 &in v) const",
            FH_SCRIPT_METHODPR(LSMVector4, operator*, (const LSMVector4 &) const, LSMVector4)); assert(r >= 0);

    r = engine->RegisterObjectMethod("vec4",
            "vec4 opDiv(const vec4 &in v) const",
            FH_SCRIPT_METHODPR(LSMVector4, operator/, (const LSMVector4 &) const, LSMVector4)); assert(r >= 0);

    r = engine->RegisterObjectMethod("vec4",
            "vec4 opNeg() const",
            FH_SCRIPT_METHODPR(LSMVector4, operator-, () const, LSMVector4)); assert(r >= 0);

    // assignment operators --------------------------------------------------------
    r = engine->RegisterObjectMethod("vec4",
            "vec4& opAddAssign(const vec4 &in)",
            FH_SCRIPT_METHODPR(LSMVector4, operator+=, (const LSMVector4 &), LSMVector4&)); assert(r >= 0);

    r = engine->RegisterObjectMethod("vec4",
            "vec4& opAddAssign(float)",
            FH_SCRIPT_METHODPR(LSMVector4, operator+=, (float), LSMVector4&)); assert(r >= 0);

    r = engine->RegisterObjectMethod("vec4",
            "vec4& opSubAssign(const vec4 &in)",
            FH_SCRIPT_METHODPR(LSMVector4, operator-=, (const LSMVector4 &), LSMVector4&)); assert(r >= 0);

    r = engine->RegisterObjectMethod("vec4",
            "vec4& opSubAssign(float)",
            FH_SCRIPT_METHODPR(LSMVector4, operator-=, (float), LSMVector4&)); assert(r >= 0);

    r = engine->RegisterObjectMethod("vec4",
            "vec4& opMulAssign(const vec4 &in)",
            FH_SCRIPT_METHODPR(LSMVector4, operator*=, (const LSMVector4 &), LSMVector4&)); assert(r >= 0);

    r = engine->RegisterObjectMethod("vec4",
            "vec4& opMulAssign(float)",
            FH_SCRIPT_METHODPR(LSMVector4, operator*=, (float), LSMVector4&)); assert(r >= 0);

    r = engine->RegisterObjectMethod("vec4",
            "vec4& opDivAssign(const vec4 &in)",
            FH_SCRIPT_METHODPR(LSMVector4, operator/=, (const LSMVector4 &), LSMVector4&)); assert(r >= 0);

    r = engine->RegisterObjectMethod("vec4",
            "vec4& opDivAssign(float)",
            FH_SCRIPT_METHODPR(LSMVector4, operator/=, (float), LSMVector4&)); assert(r >= 0);

    // ------------------------------------------------------------------
    // utility methods
    // ------------------------------------------------------------------
    r = engine->RegisterObjectMethod("vec4", "void Normalize()",  FH_SCRIPT_METHOD(LSMVector4, Normalize)); assert(r >= 0);
    r = engine->RegisterObjectMethod("vec4", "vec4 normalized() const",
                                     FH_SCRIPT_METHOD(LSMVector4, normalized));            assert(r >= 0);
    r = engine->RegisterObjectMethod("vec4", "float length() const",
                                     FH_SCRIPT_METHOD(LSMVector4, length));            assert(r >= 0);
    r = engine->RegisterObjectMethod("vec4", "float lengthSquared() const",
                                     FH_SCRIPT_METHOD(LSMVector4, lengthSquared));        assert(r >= 0);
    r = engine->RegisterObjectMethod("vec4", "vec3 xyz() const",
                                     FH_SCRIPT_METHOD(LSMVector4, xyz));            assert(r >= 0);
    r = engine->RegisterObjectMethod("vec4", "vec3 toEuler() const",
                                     FH_SCRIPT_METHOD(LSMVector4, ToEulerAngles));         assert(r >= 0);

    // ------------------------------------------------------------------
    // global helper functions (quaternion & interpolation)
    // ------------------------------------------------------------------
    r = engine->RegisterGlobalFunction("vec4 quatMultiply(const vec4 &in, const vec4 &in)",
           FH_SCRIPT_FUNCTIONPR(LSMVector4::QMultiply,(const LSMVector4&,const LSMVector4&),LSMVector4)); assert(r >= 0);

    r = engine->RegisterGlobalFunction("vec4 quatFromEuler(double roll,double pitch,double yaw)",
           FH_SCRIPT_FUNCTIONPR(LSMVector4::QFromEulerAngles,(double,double,double),LSMVector4));         assert(r >= 0);

    r = engine->RegisterGlobalFunction("vec4 quatFromAxisAngle(double x,double y,double z,double  angle)",
           FH_SCRIPT_FUNCTIONPR(LSMVector4::QFromAxisAngle,(double,double,double,double),LSMVector4)); assert(r >= 0);

    r = engine->RegisterGlobalFunction("vec4 lerp(const vec4 &in, const vec4 &in, float)",
           FH_SCRIPT_FUNCTIONPR(LSMVector4::Lerp,(const LSMVector4&,const LSMVector4&,float),LSMVector4));   assert(r >= 0);

    r = engine->RegisterGlobalFunction("vec4 slerp(const vec4 &in, const vec4 &in, float)",
           FH_SCRIPT_FUNCTIONPR(LSMVector4::Slerp,(const LSMVector4&,const LSMVector4&,float),LSMVector4));  assert(r >= 0);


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
            FH_SCRIPT_OBJFIRST(AS_ASMatrix4C0));     assert(r >= 0);

    r = engine->RegisterObjectBehaviour("mat4x4", asBEHAVE_CONSTRUCT,
            "void CSFcp(const mat4x4 &in)",
            FH_SCRIPT_OBJFIRST(AS_ASMatrix4Copy));   assert(r >= 0);

    // -----------------------------------------------------------------------------
    //  arithmetic operators
    // -----------------------------------------------------------------------------
    r = engine->RegisterObjectMethod("mat4x4",
            "mat4x4 opMul(const mat4x4 &in m) const",
            FH_SCRIPT_METHODPR(LSMMatrix4x4, operator*, (const LSMMatrix4x4 &), LSMMatrix4x4)); assert(r >= 0);

    r = engine->RegisterObjectMethod("mat4x4",
            "vec4 opMul(const vec4 &in v) const",
            FH_SCRIPT_METHODPR(LSMMatrix4x4, operator*, (const LSMVector4 &), LSMVector4)); assert(r >= 0);

    r = engine->RegisterObjectMethod("mat4x4",
            "vec3 opMul(const vec3 &in v) const",
            FH_SCRIPT_METHODPR(LSMMatrix4x4, operator*, (const LSMVector3 &), LSMVector3)); assert(r >= 0);

    // -----------------------------------------------------------------------------
    //  in‑place helpers
    // -----------------------------------------------------------------------------
    r = engine->RegisterObjectMethod("mat4x4", "void setIdentity()",
            FH_SCRIPT_METHOD(LSMMatrix4x4, SetIdentity));  assert(r >= 0);

    r = engine->RegisterObjectMethod("mat4x4", "void transpose()",
            FH_SCRIPT_METHOD(LSMMatrix4x4, Transpose));   assert(r >= 0);

    r = engine->RegisterObjectMethod("mat4x4", "void invert()",
            FH_SCRIPT_METHOD(LSMMatrix4x4, Invert));   assert(r >= 0);

    r = engine->RegisterObjectMethod("mat4x4", "void multiplyBy(const mat4x4 &in)",
            FH_SCRIPT_METHOD(LSMMatrix4x4, MultiplyBy));   assert(r >= 0);

    // -----------------------------------------------------------------------------
    //  transform builders
    // -----------------------------------------------------------------------------
    r = engine->RegisterObjectMethod("mat4x4",
            "void setTranslation(float x, float y, float z)",
            FH_SCRIPT_METHOD(LSMMatrix4x4, SetTranslation));                   assert(r >= 0);

    r = engine->RegisterObjectMethod("mat4x4",
            "void setScaling(float sx, float sy, float sz)",
            FH_SCRIPT_METHOD(LSMMatrix4x4, SetScaling));                   assert(r >= 0);

    r = engine->RegisterObjectMethod("mat4x4",
            "void setRotation(const vec3 &in axis, float angle)",
            FH_SCRIPT_METHOD(LSMMatrix4x4, SetRotation));                   assert(r >= 0);

    r = engine->RegisterObjectMethod("mat4x4",
            "void setPerspective(float verticalFov, float aspect, float nearPlane, float farPlane)",
            FH_SCRIPT_METHOD(LSMMatrix4x4, SetPerspective));                   assert(r >= 0);

    r = engine->RegisterObjectMethod("mat4x4",
            "void setOrtho(float left, float right, float bottom, float top, float nearPlane, float farPlane)",
            FH_SCRIPT_METHOD(LSMMatrix4x4, SetOrtho));                   assert(r >= 0);

    r = engine->RegisterObjectMethod("mat4x4",
            "void setLookAt(const vec3 &in from, const vec3 &in to, const vec3 &in up)",
            FH_SCRIPT_METHOD(LSMMatrix4x4, SetLookAt));                   assert(r >= 0);

    // -----------------------------------------------------------------------------
    //  miscellaneous helpers
    // -----------------------------------------------------------------------------
    r = engine->RegisterObjectMethod("mat4x4",
            "void setCoefficient(uint r, uint c, float v)",
            FH_SCRIPT_METHOD(LSMMatrix4x4, SetCoefficient));                   assert(r >= 0);


    //matrixnxn



    //helper functions





}




#endif // LINEARALGEBRASCRIPTING_H
