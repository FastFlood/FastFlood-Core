// The services of scripts (fhscriptservices.h), compiled once
#include "fhanimation.h"
#include "fhforecast.h"
#include "fhscriptservices.h"
#include "../io/iogdal.h"
#include "fhgistools.h"
#include "fhgisanalysis.h"
#include "fhscriptweb.h"
#include "fhscheduler.h"
#include "fhstatsextra.h"
#include "fhserverscript.h"
#include "fhunicodescript.h"
#include "fh3dscript.h"
#include "fhonnx.h"
#include "fhcopernicus.h"
#include "fhtimeseries.h"

void FHRegisterServiceTools()
{
    FHRegisterFrequencyTool();
    FHRegisterOnnxTools();
    FHRegisterCopernicusTools();
    FHRegisterTimeSeriesTools();
}

void FHRegisterServiceScripting(asIScriptEngine * engine, const FHScriptReg & reg)
{
    FHRegisterWebScripting(reg);
    FHRegisterSchedulerScripting(engine,reg);
    FHRegisterStatsExtraScripting(engine,reg);
    FHRegisterServerScripting(engine,reg);
    FHRegisterUnicodeScripting(reg);
    FHRegisterModel3DScripting(engine,reg);
    FHRegisterOnnxScripting(reg);
    FHRegisterCopernicusScripting(reg);
    FHRegisterTimeSeriesScripting(engine,reg);
    FHRegisterAnimationScripting(engine,reg);
    FHRegisterForecastScripting(engine,reg);
}
