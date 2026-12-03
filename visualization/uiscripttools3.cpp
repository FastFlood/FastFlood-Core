// The tools of the interface in the tool registry (FHRegisterUITools of uiscripthost.h), apart from the script functions
// of uiscriptapi.cpp and in three files (uiscripttools.cpp, uiscripttools2.cpp, uiscripttools3.cpp) that each include
// only the headers of their tools: the parts compile in parallel, each in less time and memory
#include "../algorithms/rasteralgorithms/derivatives.h"
#include "../algorithms/rasteralgorithms/distancefield.h"
#include "../common/registry/toolregistry.h"
#include "../common/registry/clitools.h"
#include "fhdatasources.h"
#include "fhdesignstorm.h"
#include "fhmltools.h"
#include "fhtorch.h"
#include "fhvisibility.h"
#include "fhnetwork.h"
#include "fhgisanalysis.h"
#include "fhstatstools.h"
#include "fhhydrotools.h"

// (fhscriptservices.cpp)
void FHRegisterServiceTools();

void FHRegisterUITools3()
{
    FHRegisterDesignStormTool();
    FHRegisterMLTools();
    FHRegisterTorchTools();
    FHRegisterVisibilityTools();
    FHRegisterNetworkTools();
    FHRegisterGisTools();
    FHRegisterStatisticsTools();
    FHRegisterServiceTools();
    FHRegisterHydroTools();
}
