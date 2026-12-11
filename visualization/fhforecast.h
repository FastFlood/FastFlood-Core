#ifndef FHFORECAST_H
#define FHFORECAST_H

/*
 * ECMWF forecasts in scripts and tools (model/fastmodeldata/fastmodelforecast.h): the runs of FastDataProcessing on
 * the cogdata worker (with the data token) or a local copy of them, as maps on the grid of a map, as series at a point,
 * and as animations (the tool ForecastMaps).
 */

#include <string>
#include <functional>
#include "../model/fastmodeldata/fastmodelforecast.h"

class asIScriptEngine;
struct asSFuncPtr;
using FHScriptReg = std::function<void(const char *, const asSFuncPtr &, const char *, const char *)>;

// the reader of the forecasts: the cloud (cogdata with the data token), or a folder set by ForecastSource
FFForecast::RegionReader FHForecastReader();
// the folder of a local copy of the bucket set by ForecastSource (empty: the cloud)
std::string FHForecastFolder();
void FHRegisterForecastScripting(asIScriptEngine * engine, const FHScriptReg & reg);
void FHRegisterForecastTools();

#endif
