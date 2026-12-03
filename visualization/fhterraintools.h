#ifndef FHTERRAINTOOLS_H
#define FHTERRAINTOOLS_H

/*
 * Tools for elevation models: the terrain model filter (removes vegetation and buildings with canopy and building
 * heights downloaded for the area) and the hydrological cut (opens channels under bridges and roads). Both take a map and
 * give a map, so they also run tiled for large areas (see fhtiling.h).
 */

#include <string>
#include <vector>
#include "../geospatial/map/map.h"
#include "../web/gendownload.h"
#include "../algorithms/rasteralgorithms/datafill.h"
#include "../common/registry/toolregistry.h"
#include "../common/registry/clitools.h"
#include "../util/session.h"
#include "../model/inputprepare/elevationbuild.h"
#include "fhissues.h"
#include "fhdatatoken.h"


// (defined in fhterraintools.cpp: the tools are registered in one file, not compiled in every file that includes
// this one)
void FHRegisterTerrainTools();

#endif // FHTERRAINTOOLS_H
