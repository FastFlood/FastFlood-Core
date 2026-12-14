#ifndef FHMODELPIECES_H
#define FHMODELPIECES_H

/*
 * The building blocks of the hazard models as tools, for scripts (RunTool, or the tool as a function), Python
 * (fh.tools) and the forms of the interface, each on maps of its own (in the category of its model, Hazard models/...):
 *  - Landslide: SlopeStability (the infinite slope, or the iterative failure method of FastSlide), SoilDepth (the
 *    steady state of FastSlide, with the rapid calibration to a regional soil depth), FlowDebrisFast (the rapid runout
 *    of FastSlide), SeismicAmplification (the soil on the bedrock) and NewmarkDisplacement (co-seismic landslides)
 *  - Flood: GreenAndAmpt (infiltration), FlowKinematic (the kinematic wave in channels along a drainage network)
 *  - Heat: MeanRadiantTemperature (SOLWEIG), UTCI and PET (as FastHeat)
 *  - Wildfire: FireRiskIndex (the index of FastWildfire from the Fosberg and the McArthur indices)
 *  - Noise: NoiseRayTrace (the propagation of FastNoise from sources of your own)
 * The models compute the same inside (model/fastslide, model/fastheat, model/fastwildfire, model/fastnoise).
 */

#include <string>
#include <vector>
#include <memory>
#include <cmath>
#include "fhgisutil.h"

namespace fhpieces
{

// a value of a tool that is a number or a map: the parameter <name> (the number) and <name>_map (a map on the grid of
// the elevation, used where it has values)
struct Field
{
    const GeoMapf * map = nullptr;
    float value = 0.0f;
    std::shared_ptr<GeoMapf> owned;     // (a copy of the map in the units of the kernel)
    float At(int r, int c) const
    {
        if(map != nullptr)
        {
            float v = map->data[r][c];
            if(!fhgis::IsMV(v)) return v;
        }
        return value;
    }
};

// the two parameters of a value as a number or a map
inline std::vector<ToolParam> NumberOrMap(const std::string & name, const std::string & description, double def, double min, double max, const std::string & unit = "")
{
    ToolParam m = ParamData(name + "_map",description + ", as a map (instead of the number)","Map",true);
    m.group = "Maps";
    return {ParamNumber(name,description,def,min,max,unit),m};
}

// the parameters of a tool, from groups of them
inline std::vector<ToolParam> Params(std::initializer_list<std::vector<ToolParam>> groups)
{
    std::vector<ToolParam> v;
    for(const auto & g : groups) v.insert(v.end(),g.begin(),g.end());
    return v;
}

// the value <name> of the arguments (false: the map is not on the grid of like)
inline bool GetField(ToolContext & ctx, const std::string & name, const GeoMapf * like, Field & f, double def, double scale = 1.0)
{
    f.value = (float)(ctx.args.GetNumber(name,def) * scale);
    f.map = ctx.args.GetData<GeoMapf>(name + "_map");
    if(f.map != nullptr && !fhgis::SameGrid(f.map,like))
    {
        ctx.error = "The map " + name + "_map needs the rows and columns of the elevation (resample it first)";
        return false;
    }
    if(f.map != nullptr && scale != 1.0)
    {
        // a scaled copy: the units of the kernel
        GeoMapf * s = f.map->GetCopy();
        for(int r = 0; r < s->nrRows(); r++) for(int c = 0; c < s->nrCols(); c++) if(!fhgis::IsMV(s->data[r][c])) s->data[r][c] = (float)(s->data[r][c] * scale);
        f.owned.reset(s);
        f.map = s;
    }
    return true;
}

// a value as a whole map on the grid of like (the kernels that take maps)
inline std::unique_ptr<GeoMapf> FieldMap(const Field & f, const GeoMapf * like)
{
    std::unique_ptr<GeoMapf> m(like->GetCopy0());
    for(int r = 0; r < m->nrRows(); r++) for(int c = 0; c < m->nrCols(); c++) m->data[r][c] = pcr::isMV(like->data[r][c])? m->data[r][c] : f.At(r,c);
    return m;
}

// an elevation in meters for the kernels that take the size of a cell as a distance (a copy for maps in degrees)
struct Metric
{
    std::unique_ptr<GeoMapf> copy;
    GeoMapf * map = nullptr;
    explicit Metric(GeoMapf * m)
    {
        if(fhgis::Geographic(m))
        {
            copy.reset(fhgis::MetricCopy(m));
            map = copy.get();
        }else
        {
            map = m;
        }
    }
};

// a result of a kernel on the grid of like (with its place and projection), missing where like is missing
inline GeoMapf * OnGrid(GeoMapf * result, const GeoMapf * like)
{
    GeoMapf * o = like->GetCopy0();
    for(int r = 0; r < o->nrRows(); r++) for(int c = 0; c < o->nrCols(); c++)
    {
        float v = result->data[r][c];
        if(pcr::isMV(like->data[r][c]) || fhgis::IsMV(v)) pcr::setMV(o->data[r][c]);
        else o->data[r][c] = v;
    }
    delete result;
    return o;
}

}

// (fhmodelpieces.cpp: landslide, earthquake, flood; fhmodelpieces2.cpp: heat, wildfire, noise)
void FHRegisterModelPieceTools();
void FHRegisterModelPieceTools2();
void FHRegisterTsunamiTools();

#endif
