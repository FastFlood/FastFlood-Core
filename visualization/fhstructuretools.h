#ifndef FHSTRUCTURETOOLS_H
#define FHSTRUCTURETOOLS_H

// Structures in the hazard models: the layer of structures to meshes, barriers and loads (fhstructuretools.cpp).

#include <string>
#include <vector>
#include "../model/structures/structures.h"

#include "map/map.h"
#include "../geospatial/shape/shapefile.h"

// the structures of a layer, in meters around the middle of the elevation (warnings: features that were left out)
std::vector<fhstruct::Structure> FHStructuresOf(ShapeFile * shapes, const GeoMapf * dem, std::string & err, std::vector<std::string> * warnings);
// what blocks the flow, as shapes in the coordinates of the elevation with the attribute height (above the ground)
ShapeFile * FHStructureBarriers(const std::vector<fhstruct::Structure> & ss, const GeoMapf * dem);
// a 3D object from a file (.obj, .glb, .gltf), in x east, y north, z up (z_up: the file has z up, else y up)
bool FHReadObjectMesh(const std::string & path, bool z_up, fhstruct::Mesh & m, std::string & err);
// a mesh to a file (.obj, else glTF)
bool FHWriteObjectMesh(const fhstruct::Mesh & m, const std::string & file, std::string & err);
void FHRegisterStructureTools();

#endif
