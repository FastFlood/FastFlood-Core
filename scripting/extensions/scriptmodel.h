#ifndef SCRIPTMODEL_H
#define SCRIPTMODEL_H


#include "../scriptengine.h"
#include "../../io/ffio.h"
#include "../../io/iogdal.h"

#include "scriptarrayhelpers.h"
#include "../../util/platform/pathutils.h"
#include "../workingdirectory.h"

#include "scriptmap.h"
#include "../model/floodmodelcalls.h"


inline static void RegisterScriptModels(ScriptEngine * sm)
{
    int r = sm->RegisterGlobalFunction("Map @+GetFFDEM(Region s, float resolution =20,string dem_name = \"cop30\")", asFUNCTION( GetFastFloodDEM),  asCALL_CDECL);
    r = sm->RegisterGlobalFunction("Map @+GetFFManning(const Map &in DEM)", asFUNCTION( GetFastFloodManning),  asCALL_CDECL);
    r = sm->RegisterGlobalFunction("Map @+GetFFInfil(const Map &in DEM)", asFUNCTION( GetFastFloodKSat),  asCALL_CDECL);


}

#endif // SCRIPTMODEL_H
