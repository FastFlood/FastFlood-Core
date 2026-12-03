#ifndef FHSCRIPTSERVICES_H
#define FHSCRIPTSERVICES_H

// The services of scripts, compiled once in fhscriptservices.cpp instead of in every file that includes
// uiscriptapi.h: downloads and schedules (fhscriptweb.h, fhscheduler.h), distributions and data assimilation
// (fhstatsextra.h), the server and dashboards (fhserverscript.h), text in any language (fhunicodescript.h), 3D models
// (fh3dscript.h), AI models (fhonnx.h) and Copernicus data (fhcopernicus.h).

#include <functional>

class asIScriptEngine;
struct asSFuncPtr;
using FHScriptReg = std::function<void(const char *, const asSFuncPtr &, const char *, const char *)>;

// the tools (frequency analysis, AI models, Copernicus) in the registry of tools
void FHRegisterServiceTools();
// the types and functions of scripts
void FHRegisterServiceScripting(asIScriptEngine * engine, const FHScriptReg & reg);

#endif // FHSCRIPTSERVICES_H
