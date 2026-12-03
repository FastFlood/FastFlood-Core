// The tools of the interface in the tool registry (FHRegisterUITools of uiscripthost.h), apart from the script functions
// of uiscriptapi.cpp and in three files (uiscripttools.cpp, uiscripttools2.cpp, uiscripttools3.cpp) that each include
// only the headers of their tools: the parts compile in parallel, each in less time and memory
#include "../algorithms/rasteralgorithms/derivatives.h"
#include "../algorithms/rasteralgorithms/distancefield.h"
#include "../common/registry/toolregistry.h"
#include "../common/registry/clitools.h"
#include "fhdatasources.h"
#include "fhtiling.h"
#include "fhterraintools.h"
#include "fhstations.h"
#include "fhrivertools.h"
#include "fhterrainanalysis.h"
#include "fhinterpolation.h"
#include "fhmodeldatatools.h"
#include "uiscripthost.h"

void FHRegisterUITools2();
void FHRegisterUITools3();

// (in the order they always had)
void FHRegisterUITools()
{
    FHRegisterTiledRunTool();
    FHRegisterTerrainTools();
    FHRegisterStationTools();
    FHRegisterRiverTools();
    FHRegisterTerrainAnalysisTools();
    FHRegisterInterpolationTools();
    FHRegisterModelDataTools();
    FHRegisterUITools2();
    FHRegisterUITools3();
}
