#ifndef ALGORITHMSCRIPTING_H
#define ALGORITHMSCRIPTING_H

#include "../scriptengine.h"
#include "../../io/ffio.h"
#include "../../io/iogdal.h"

#include "scriptarrayhelpers.h"
#include "../../util/platform/pathutils.h"
#include "../workingdirectory.h"

#include "scriptmap.h"


inline static void RegisterScriptAlgorithms(ScriptEngine * sm)
{
    //int r =sm->RegisterGlobalFunction("Map @LoadMap(const string &in s)", asFUNCTION( LoadMapFromFile), asCALL_CDECL); assert(r >= 0);
}

#endif // ALGORITHMSCRIPTING_H
