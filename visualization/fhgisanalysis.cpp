// The registration of the tools of fhgisanalysis.h: compiled once here, not again in every file that includes the header.
#include "../algorithms/rasteralgorithms/derivatives.h"
#include "../algorithms/rasteralgorithms/distancefield.h"
#include "../common/registry/toolregistry.h"
#include "../common/registry/clitools.h"
#include "fhdatasources.h"
#include "fhgisanalysis.h"
#include "fhgismore.h"

void FHRegisterGisTools()
{
    FHRegisterSolarTools();
    FHRegisterLandformTools();
    FHRegisterStreamTools();
    FHRegisterSurfaceTools();
    FHRegisterImageryTools();
    FHRegisterNetworkAnalysisTools();
    FHRegisterVectorCleanTools();
    FHRegisterSeriesTools();
    FHRegisterImageFilterTools();
    FHRegisterRemoteSensingTools();
    FHRegisterHazardTerrainTools();
    FHRegisterPointTools();
    FHRegisterCnnTools();
    FHRegisterModel3DTools();
    FHRegisterNetworkImpactTools();
    FHRegisterPatchMatchTools();
    FHRegisterTerrainInpaintTools();
    FHRegisterGisMoreTools();
}
