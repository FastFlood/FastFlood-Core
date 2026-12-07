#ifndef SCRIPTFLOWMODELS_H
#define SCRIPTFLOWMODELS_H


#include "../geospatial/map/map.h"
#include "../algorithms/rasteralgorithms/ldd.h"

#include "../../model/fullflood/fullflood.h"
#include "../../model/fastflood/fastflood.h"
#include "../model/fullflood/regularflood.h"

#include "../scriptengine.h"
#include "../../algorithms/rasteralgorithms/rasterflow.h"
#include "../../algorithms/rasteralgorithms/rasterflowtwophase.h"
#include "scriptarrayhelpers.h"



inline void RegisterScriptFlowModels(ScriptEngine *engine)
{
    int r = engine->RegisterGlobalFunction("Map @+FlowDiffusiveMax(const Map &in DEM,const Map &in H,int iter = 10,float courant = 0.1)", asFUNCTIONPR( DiffusiveMaxWave,(GeoMapf*,GeoMapf*,int,float),GeoMapf*),  asCALL_CDECL); assert( r >= 0 );
    r = engine->RegisterGlobalFunction("Map @+FlowDiffusiveMaxCG(const Map &in DEM,const Map &in H, const Map &in DEMSlope, float slopefactor, int iter = 10,float courant = 0.1)", asFUNCTIONPR( DiffusiveMaxWaveCG,(GeoMapf*,GeoMapf*,GeoMapf*,float, int,float),GeoMapf*),  asCALL_CDECL); assert( r >= 0 );

    r = engine->RegisterGlobalSTDFunction("array<Map> @FlowDynamic(const Map &in DEM, const Map &in N, const Map &in H, const Map &in VX, const Map &in VY, float dt, float courant = 0.1, float dt_min = 0.0)",GetFuncConvert(DynamicWave));
    r = engine->RegisterGlobalSTDFunction("Map @+FlowDynamicSuspendedTransport(const Map &in S, const Map &in DEM, const Map &in N, const Map &in H, const Map &in VX, const Map &in VY, float dt, float courant = 0.1)",GetFuncConvert(DynamicWaveSuspendedTransport));
    r = engine->RegisterGlobalSTDFunction("array<Map> @FlowDynamicRigid(const Map &in DEM, const Map &in N, const Map &in H, const Map &in VX, const Map &in VY, const Map &in BlockX,const Map &in BlockY, const Map &in BlockFx, const Map &in BlockFy, const Map &in Blockvelx, const Map &in Blockvely, const Map &in HCorrect, float dt, float courant = 0.1)",GetFuncConvert(DynamicWaveRigid));
    r = engine->RegisterGlobalSTDFunction("array<Map> @FlowDebris(const Map &in DEM, const Map &in N, const Map &in H, const Map &in VX, const Map &in VY, const Map &in HS, const Map &in VXS, const Map&in VYS, const Map &in IFA, const Map &in RS, const Map&in D, float dragmult, float dt, float courant = 0.1)",GetFuncConvert(DebrisWave));

    r = engine->RegisterGlobalSTDFunction("array<Map> @FlowBoussinesq(const Map &in DEM, const Map &in N, const Map &in H, const Map &in VX, const Map &in VY, float dt, float courant = 0.1)", GetFuncConvert(BoussinesqWave));
    r = engine->RegisterGlobalFunction("Map @+FlowSteady(const Map &in DEM, const Map &in N, const Map &in Source, const Map &in Sink, int iter = 100, float courant = 0.1)", asFUNCTIONPR(    SteadyStateWave,(GeoMapf *,GeoMapf *,GeoMapf *,GeoMapf *,int,float),GeoMapf *),  asCALL_CDECL); assert( r >= 0 );;


    r = engine->RegisterObjectType("FullFloodState",0,asOBJ_REF );  assert( r >= 0 );
    r = engine->RegisterObjectBehaviour("FullFloodState",asBEHAVE_ADDREF,"void f()",asMETHOD(FF_FULLFLOODT,incRef),asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectBehaviour("FullFloodState",asBEHAVE_RELEASE,"void f()",asMETHOD(FF_FULLFLOODT,decRef),asCALL_THISCALL); assert( r >= 0 );
    //r = engine->RegisterObjectMethod("FullFloodState", "FullFloodState& opAssign(const FullFloodState &in m)", asMETHODPR(FF_FULLFLOODT,Assign,(const FF_FULLFLOODT &),GeoMapf&), asCALL_THISCALL); assert( r >= 0 );
    r = engine->RegisterObjectBehaviour("FullFloodState",asBEHAVE_FACTORY,"FullFloodState@ C0()",asFUNCTIONPR(FullFloodStateFactory,(),FF_FULLFLOODT *),asCALL_CDECL); assert( r >= 0 );

    r = engine->RegisterGlobalSTDFunction("FullFloodState @+CreateFullFloodModel(const Map &in Dem, const Map &in Manning, const Map &in KSAT, const Map &in Rain, double duration, bool do_sdt = true, bool do_cache = true)",GetFuncConvert(InitFullFloodModel));
    r = engine->RegisterGlobalSTDFunction("void StepFullFlood(const FullFloodState &in State, double dt, double courant = 0.1,double courant_forced =0.25, double refinement_scale=1.0, bool use_openmp =false, bool do_flow = true)",GetFuncConvert(StepFullFlood));




}

#endif // SCRIPTFLOWMODELS_H
