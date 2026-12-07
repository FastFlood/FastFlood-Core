#ifndef FHHYDROTOOLS_H
#define FHHYDROTOOLS_H

/*
 * Hydrology and terrain tools (and so script functions of the same name):
 *  Terrain:   Slope, HydroFill, MonotonicDEM (and DTMFilter, HydroCut in fhterraintools.h)
 *  Network:   Ldd, Ldd4, LddInf (the 4 gradient grids of FastFlood), LddPit, LddStreamOrder, LddDistance
 *  Flow:      Accuflux (along a drain direction map), AccufluxInf (over the 4 gradient network of an elevation model),
 *             UpstreamArea
 *  Areas:     Catchment, Subcatchments
 *  Distance:  Spread (cost distance over a friction map)
 * The algorithms are in algorithms/rasteralgorithms/hydrology.h, spread.h (monotonic reconstruction) and dinfinite.h.
 */

#include <string>
#include <vector>
#include <functional>
#include "../geospatial/map/map.h"
#include "../algorithms/rasteralgorithms/hydrology.h"
#include "../algorithms/rasteralgorithms/spread.h"
#include "../algorithms/rasteralgorithms/spreadflow.h"
#include "../algorithms/rasteralgorithms/derivatives.h"
#include "../algorithms/rasteralgorithms/dinfinite.h"
#include "../common/registry/toolregistry.h"

namespace fhhydrotools
{

// a map parameter, or an error that names it
inline GeoMapf * Need(ToolContext & ctx, const char * name, const char * what)
{
    GeoMapf * m = ctx.args.GetData<GeoMapf>(name);
    if(m == nullptr)
    {
        ctx.error = std::string("No ") + what + " (" + name + ")";
    }
    return m;
}

// runs an algorithm with its errors as the error of the tool, and the loops of a drain direction map as a warning
inline bool Guard(ToolContext & ctx, const std::function<void(size_t &)> & f)
{
    size_t loops = 0;
    try
    {
        f(loops);
    }catch(const std::exception & e)
    {
        ctx.error = e.what();
        return false;
    }
    if(loops > 0)
    {
        ctx.Log("Warning: " + std::to_string(loops) + " cells of the drain direction map are in loops (they flow in a circle); they got a missing value");
    }
    return true;
}

inline void Add(const char * id, const char * name, const char * category, const char * description, std::vector<std::string> keywords, std::vector<ToolParam> params, std::vector<ToolOutputInfo> outputs, std::function<bool(ToolContext &)> run)
{
    if(GetToolRegistry().Find(id) != nullptr)
    {
        return;
    }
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

} // namespace fhhydrotools

// (defined in fhhydrotools.cpp: the tools are registered in one file, not compiled in every file that includes
// this one)
void FHRegisterHydroTools();

#endif // FHHYDROTOOLS_H
