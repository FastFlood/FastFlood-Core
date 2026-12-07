#ifndef FHMODELDATATOOLS_H
#define FHMODELDATATOOLS_H

/*
 * The data of the hazard models as tools (so also in scripts, RunTool, and in Python, fasthazard.tools): the same
 * functions the command lines use (model/fastmodeldata), for the area of an elevation model.
 *  Data/Land and soil:   ModelLandUse, ModelSoil, ModelSoilMoisture, ModelSoilDepth
 *  Data/Climate extremes: ExtremeTemperature, TemperatureChange, ExtremeWind, WindChange, ExtremeHail, StormWind
 * The data comes from the data server of FastFlood with the data key of the account (FHDataToken).
 */

#include <string>
#include <memory>
#include <functional>
#include <stdexcept>
#include <cstdio>
#include <cstdlib>
#include "../common/registry/toolregistry.h"
#include "../model/fastmodeldata/fastmodeldata.h"
#include "../model/fastmodeldata/fastmodelheat.h"
#include "../model/fastmodeldata/fastmodelwind.h"
#include "../model/fastmodeldata/fastmodelhail.h"
#include "fhdatatoken.h"

namespace fhmdt
{

// a number for the names of the outputs (no trailing zeros)
inline std::string Num(double v)
{
    char b[32];
    std::snprintf(b,sizeof(b),"%g",v);
    return b;
}

// the elevation model of a tool, as the shared pointer the fetch functions take (not owned: the data stays where it is)
inline std::shared_ptr<GeoMapf> DemRef(ToolContext & ctx, const std::string & name)
{
    GeoMapf * m = ctx.args.GetData<GeoMapf>(name);
    if(m == nullptr)
    {
        ctx.error = "No elevation model (" + name + ")";
        return nullptr;
    }
    return std::shared_ptr<GeoMapf>(m,[](GeoMapf *){});
}

// runs a download: false with the error in ctx when it fails or throws (the data server, the network)
inline bool Fetch(ToolContext & ctx, const std::string & what, const std::function<bool()> & f)
{
    try
    {
        if(f()) return true;
        if(ctx.error.empty()) ctx.error = what + ": no data for this area (or the data server could not be reached)";
    }catch(const std::exception & e)
    {
        ctx.error = what + ": " + e.what();
    }
    return false;
}

// a map of a fetch to the outputs (a copy: the fetch functions share theirs)
inline bool Out(ToolContext & ctx, const std::shared_ptr<GeoMapf> & m, const std::string & name, const std::string & what, const std::string & tool)
{
    if(!m) return false;
    ctx.Output(m->GetCopy(),name,what,tool);
    return true;
}

inline void Add(const std::string & id, const std::string & name, const std::string & category, const std::string & description,
                const std::vector<std::string> & keywords, const std::vector<ToolParam> & params, const std::vector<ToolOutputInfo> & outputs,
                const std::function<bool(ToolContext &)> & run)
{
    if(GetToolRegistry().Find(id) != nullptr) return;
    ToolInfo t;
    t.id = id;
    t.name = name;
    t.category = category;
    t.description = description;
    t.keywords = keywords;
    t.origin = "C++";
    t.params = params;
    t.outputs = outputs;
    t.run = run;
    GetToolRegistry().Register(t);
}

} // namespace fhmdt

// (defined in fhmodeldatatools.cpp: the tools are registered in one file, not compiled in every file that includes
// this one)
void FHRegisterModelDataTools();

#endif // FHMODELDATATOOLS_H
