#ifndef GLBUISCRIPT_H
#define GLBUISCRIPT_H




#include <string>
#include "widgets/mapwidget.h"
#include "mutex"
#include "map/map.h"
#include "shape/shapefile.h"
#include "shape/boundingbox.h"
#include "geoprojection.h"
#include "scriptmanager.h"

extern std::vector<std::string> g_MapTargetNames;
extern std::vector<std::weak_ptr<MapWidget*>> g_MapTargets;


size_t AddFileLayer(std::string &name,std::string &file);
size_t AddOrUpdateMapLayer(std::string &name, ShapeFile * data);
size_t AddOrUpdateMapLayer(std::string &name, GeoMapf * data);
size_t AddOrUpdateMapLayer(size_t lin, GeoMapf * data );

std::map<std::string,std::string> GetLayerStyle(std::string l);
std::map<std::string,std::string> GetLayerStyle(size_t l);

void SetMapLayerStyle(size_t l, std::map<std::string, std::string> style);
void SetMapLayerStyle(std::string l, std::map<std::string, std::string> style);
size_t GetLayerByName(std::string name);

void SetMapCRS(GeoProjection &P);
void SetMapRegion(BoundingBox b);

void MenuDestroy(std::string name);
void AddAction(std::string name, std::vector<std::string> options,
                         void * lambda);
void AddVariableListener(std::string name,
                         void * lambda);
void MenuAddVariable(std::string name,
                     std::string type,
                     std::string def,
                     bool required);
std::string GetMenuValues(std::string name);
void SetMenuValue(std::string name, std::string var, GeoMapf*value);
void SetMenuValue(std::string name, std::string var, ShapeFile*value);
void SetMenuValue(std::string name, std::string var, BoundingBox value);
void SetMenuValue(std::string name, std::string var, GeoProjection*value);
void SetMenuValue(std::string name, std::string var, double value);
void SetMenuValue(std::string name, std::string var, bool value);
void SetMenuValue(std::string name, std::string var, std::string value);

GeoMapf* GetMenuValueMap(std::string name, std::string var);
ShapeFile* GetMenuValueShapes(std::string name, std::string var);
BoundingBox GetMenuValueRegion(std::string name, std::string var);
GeoProjection GetMenuValueProjection(std::string name, std::string var);
bool GetMenuValueBool(std::string name, std::string var);
double GetMenuValueDouble(std::string name, std::string var);
std::string GetMenuValueString(std::string name, std::string var);


void RegisterUIToScriptEngine(ScriptEngine *engine);
#endif // GLBUISCRIPT_H
