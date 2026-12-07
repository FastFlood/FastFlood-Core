#ifndef FHWINDTOOLS_H
#define FHWINDTOOLS_H

/*
 * WindField: the wind model of FastWind (model/fastwind/fastwind.h) with all its inputs as maps and numbers, for
 * scripts (RunTool) and Python: the elevation, the building heights and the roughness as maps, the wind at the
 * boundaries as maps or as a speed and an angle, the layers and their cell sizes. It gives the whole 3D wind field
 * back: per layer the three components of the velocity, the gust speed and the pressure (u_<z>m, v_<z>m, w_<z>m,
 * gust_<z>m, pressure_<z>m), the higher layers on coarser grids. The hazard model FastWind (Hazard models) does the
 * same with downloaded data and the extreme winds.
 */

#include <string>
#include <vector>
#include <memory>
#include <sstream>
#include <cmath>
#include <stdexcept>
#include "../common/registry/toolregistry.h"
//(fastwind.h needs the cascades of gridresample.h before it)
#include "../algorithms/rasteralgorithms/gridresample.h"
#include "../model/fastwind/fastwind.h"

namespace fhwt
{

// numbers of a list "2, 6, 12" (empty or invalid: def)
template<typename T>
inline std::vector<T> List(const std::string & s, const std::vector<T> & def)
{
    std::vector<T> v;
    std::string t = s;
    for(char & c : t) if(c == ',' || c == ';') c = ' ';
    std::istringstream is(t);
    double x;
    while(is >> x) v.push_back((T)(x));
    return v.empty()? def : v;
}

// a map like the elevation with one value
inline std::shared_ptr<GeoMapf> Constant(const GeoMapf * like, float v)
{
    std::shared_ptr<GeoMapf> m(like->GetCopy0());
    for(int r = 0; r < m->nrRows(); r++) for(int c = 0; c < m->nrCols(); c++) m->data[r][c] = v;
    return m;
}

// a map of the tool on the grid of the elevation (a copy, so the model can not change the input; missing cells: fill)
inline std::shared_ptr<GeoMapf> OnGrid(ToolContext & ctx, const std::string & name, const GeoMapf * dem, float fill, bool & ok)
{
    GeoMapf * m = ctx.args.GetData<GeoMapf>(name);
    if(m == nullptr) return nullptr;
    if(m->nrRows() != dem->nrRows() || m->nrCols() != dem->nrCols())
    {
        ctx.error = "The map " + name + " is not on the grid of the elevation (resample it first)";
        ok = false;
        return nullptr;
    }
    std::shared_ptr<GeoMapf> c(m->GetCopy());
    for(int r = 0; r < c->nrRows(); r++) for(int k = 0; k < c->nrCols(); k++) if(pcr::isMV(c->data[r][k]) || !std::isfinite(c->data[r][k])) c->data[r][k] = fill;
    return c;
}

inline std::string Height(float z)
{
    std::ostringstream o;
    o << z;
    return o.str() + "m";
}

} // namespace fhwt

// (defined in fhwindtools.cpp: the tools are registered in one file, not compiled in every file that includes
// this one)
void FHRegisterWindTools();

#endif // FHWINDTOOLS_H
