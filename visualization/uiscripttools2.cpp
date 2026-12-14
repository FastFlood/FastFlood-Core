// The tools of the interface in the tool registry (FHRegisterUITools of uiscripthost.h), apart from the script functions
// of uiscriptapi.cpp and in three files (uiscripttools.cpp, uiscripttools2.cpp, uiscripttools3.cpp) that each include
// only the headers of their tools: the parts compile in parallel, each in less time and memory
#include "../algorithms/rasteralgorithms/derivatives.h"
#include "../algorithms/rasteralgorithms/distancefield.h"
#include "../common/registry/toolregistry.h"
#include "../common/registry/clitools.h"
#include "fhdatasources.h"
#include "fhgistools.h"
#include "fhtiletools.h"
#include "fhparallel.h"
#include "fhreclass.h"
#include "fhdemcondition.h"
#include "fhstructuretools.h"
#include "fhwindtools.h"
#include "fhmodelpieces.h"

void FHRegisterUITools2()
{
    FHRegisterGISTools();
    FHRegisterTileTools();
    FHRegisterCalibrationTool();
    FHRegisterClassTools();
    FHRegisterDEMConditioningTools();
    FHRegisterWindTools();
    FHRegisterModelPieceTools();
    FHRegisterModelPieceTools2();
    FHRegisterTsunamiTools();
    FHRegisterStructureTools();
}
