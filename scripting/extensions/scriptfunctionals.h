#ifndef SCRIPTFUNCTIONALS_H
#define SCRIPTFUNCTIONALS_H

#include "lsmscriptengine.h"
#include "functionmap.h"
#include "mathfunction.h"
#include "fhscriptcall.h"


inline void RegisterFunctionalsToScriptEngine(asIScriptEngine *engine)
{

        engine->RegisterObjectType("MathExpression", sizeof(MathFunction), asOBJ_VALUE | asOBJ_POD| asOBJ_APP_CLASS_ALLINTS|asGetTypeTraits<MathFunction>());
        engine->RegisterObjectMethod("MathExpression", "double Evaluate(array<double> &in inputs)",FH_SCRIPT_METHODPR(MathFunction,AS_Evaluate,(std::vector<double>),double));
        engine->RegisterObjectMethod("MathExpression", "string GetExpression()",FH_SCRIPT_METHODPR(MathFunction,AS_GetExpression,(),std::string));

        engine->RegisterObjectBehaviour("MathExpression", asBEHAVE_CONSTRUCT, "void CSF1(string)", FH_SCRIPT_OBJLASTPR(AS_MathFunctionC1,(std::string, void*),void));
        engine->RegisterObjectBehaviour("MathExpression", asBEHAVE_CONSTRUCT, "void CSF0()", FH_SCRIPT_OBJLASTPR(AS_MathFunctionC0,(void*),void));

        engine->RegisterObjectMethod("MathExpression", "MathExpression opAssign(string)", FH_SCRIPT_METHODPR(MathFunction,AS_OpAssign,(std::string),MathFunction));

        engine->RegisterGlobalFunction("Map @MapFunction(Map &in val, MathExpression m)", FH_SCRIPT_FUNCTIONPR(AS_MapFunction,(GeoMapf*,MathFunction),GeoMapf*));
        engine->RegisterGlobalFunction("Map @MapFunction(array<Map> &in vals, MathExpression m)", FH_SCRIPT_FUNCTIONPR(AS_MapFunction,(std::vector<GeoMapf*>,MathFunction),GeoMapf*));


}


#endif // SCRIPTFUNCTIONALS_H
