#ifndef FHMODELDATATOOLS_H
#define FHMODELDATATOOLS_H

/*
 * The data of the hazard models as tools (so also in scripts, RunTool, and in Python, fasthazard.tools): the same
 * functions the command lines use (model/fastmodeldata), for the area of an elevation model.
 *  Data/Land and soil:   ModelLandUse, ModelSoil, ModelSoilMoisture, ModelSoilDepth
 *  Data/Climate extremes: ExtremeTemperature, TemperatureChange, ExtremeWind, WindChange, ExtremeHail, StormWind
 *  FastFloodData: any of these (and the elevation, the sea level at the coast) for an area, as the input fields of the
 *  forms load them
 * The data comes from the data server of FastFlood with the data key of the account (FHDataToken).
 */

#include <string>
#include <memory>
#include <functional>
#include <stdexcept>
#include <cstdio>
#include <cstdlib>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <vector>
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

// the data of FastFlood an input of a form or a script can be filled with (the tool FastFloodData, and the menus of the
// input fields of the forms): which tool makes it, which of its outputs, and the words of the inputs it fits
struct Layer
{
    std::string id, label, tool, output, unit;
    std::vector<std::string> words;   // words of the name, label or description of a parameter it fits
    bool return_period = false;       // of a return period (the climate extremes, the sea level)
    bool map = true;                  // a map (else only a value for the area: the sea level at the coast)
};

inline const std::vector<Layer> & Layers()
{
    static const std::vector<Layer> l = {
        {"elevation","elevation","FastFloodElevation","elevation","m",{"elevation","dem","dtm","dsm","terrain","height model"}},
        {"landuse","land use","ModelLandUse","landuse","class",{"land use","landuse","landcover","land cover","lu","worldcover"}},
        {"manning","Manning roughness","ModelLandUse","manning","s/m^(1/3)",{"manning","man","roughness coefficient","friction","n value"}},
        {"ksat","infiltration (ksat)","ModelSoil","infiltration","mm/h",{"ksat","infiltration","inf","conductivity"}},
        {"porosity","porosity","ModelSoil","porosity","m3/m3",{"porosity","thetas","saturated water content"}},
        {"moisture","soil moisture","ModelSoilMoisture","moisture","m3/m3",{"soil moisture","moisture","sm","wetness","antecedent"}},
        {"soildepth","soil depth","ModelSoilDepth","depth","m",{"soil depth","soildepth","regolith"}},
        {"clay","clay fraction","ModelSoil","clay","%",{"clay"}},
        {"sand","sand fraction","ModelSoil","sand","%",{"sand"}},
        {"wind","extreme wind speed","ExtremeWind","speed","m/s",{"wind","wind speed","windspeed","gust","vx","vy","windvx","winduy","speed of the wind"},true},
        {"temperature","extreme temperature","ExtremeTemperature","temperature","C",{"temperature","tmax","air temperature","heat"},true},
        {"hail","extreme hail size","ExtremeHail","size","cm",{"hail","hailstone"},true},
        {"sealevel","sea level at the coast","","","m",{"ocean","sea level","surge","tide","coastal boundary","boundary condition height"},true,false}};
    return l;
}

inline const Layer * FindLayer(const std::string & id)
{
    for(const Layer & x : Layers()) if(x.id == id) return &x;
    return nullptr;
}

// how well a layer fits a parameter (0: not): a word of the layer as a whole word of the name (best), the label or the
// description; words of up to 3 letters only as a part of the name (man, sm, lu)
inline int LayerFit(const Layer & layer, const std::string & name, const std::string & label, const std::string & description)
{
    auto lower = [](std::string x) { for(char & c : x) c = (char)(std::tolower((unsigned char)(c))); return x; };
    auto whole = [](const std::string & text, const std::string & w)
    {
        for(size_t k = text.find(w); k != std::string::npos; k = text.find(w,k + 1))
        {
            bool before = k == 0 || !std::isalpha((unsigned char)(text[k - 1]));
            bool after = k + w.size() >= text.size() || !std::isalpha((unsigned char)(text[k + w.size()]));
            if(before && after) return true;
        }
        return false;
    };
    std::string n = lower(name), l = lower(label), d = lower(description);
    for(char & c : n) if(c == '_' || c == '-') c = ' ';
    int best = 0;
    for(const std::string & w : layer.words)
    {
        if(whole(n,w)) best = std::max(best,3);
        else if(w.size() > 3 && whole(l,w)) best = std::max(best,2);
        else if(w.size() > 3 && whole(d,w)) best = std::max(best,1);
    }
    return best;
}

// a grid over an area of longitude and latitude in web mercator with cells of about cell_m (at most max_cells a side),
// for values of the data over an area without an elevation model
inline std::shared_ptr<GeoMapf> AreaGrid(const BoundingBox & wgs84, double cell_m = 100.0, int max_cells = 400)
{
    const double R = 6378137.0, pi = 3.14159265358979323846;
    auto mx = [&](double lon) { return R * lon * pi / 180.0; };
    auto my = [&](double lat) { lat = std::clamp(lat,-85.0,85.0); return R * std::log(std::tan(pi / 4.0 + lat * pi / 360.0)); };
    double w = mx(wgs84.GetMinX()), e = mx(wgs84.GetMaxX()), s = my(wgs84.GetMinY()), n = my(wgs84.GetMaxY());
    // (web mercator meters are longer than ground meters away from the equator)
    double scale = 1.0 / std::max(0.05,std::cos(0.5 * (wgs84.GetMinY() + wgs84.GetMaxY()) * pi / 180.0));
    double cell = std::max(cell_m * scale,std::max(e - w,n - s) / max_cells);
    int nc = std::max(2,(int)(std::ceil((e - w) / cell))), nr = std::max(2,(int)(std::ceil((n - s) / cell)));
    auto m = std::make_shared<GeoMapf>(nullptr,nc,nr,(float)(n),(float)(w),(float)(cell),(float)(-cell),GeoProjection::GetFromEPSG(3857).GetWKT());
    m->setnorth(n); m->setwest(w); m->setcellSizeX(cell); m->setcellSizeY(-cell);
    for(int r = 0; r < nr; r++) for(int c = 0; c < nc; c++) m->data[r][c] = 0.0f;
    return m;
}

// the values of a map: how many cells have one, and their mean and spread
struct Stats
{
    size_t n = 0;
    double mean = 0.0, min = 0.0, p10 = 0.0, median = 0.0, p90 = 0.0, max = 0.0;
};
inline Stats StatsOf(const GeoMapf & m)
{
    Stats st;
    std::vector<float> v;
    v.reserve((size_t)(m.nrRows()) * m.nrCols());
    for(int r = 0; r < m.nrRows(); r++) for(int c = 0; c < m.nrCols(); c++)
    {
        float x = m.data[r][c];
        if(!pcr::isMV(x) && std::isfinite(x)) v.push_back(x);
    }
    st.n = v.size();
    if(v.empty()) return st;
    std::sort(v.begin(),v.end());
    double sum = 0.0;
    for(float x : v) sum += x;
    auto q = [&](double f) { return (double)(v[std::min(v.size() - 1,(size_t)(f * (double)(v.size() - 1) + 0.5))]); };
    st.mean = sum / (double)(v.size());
    st.min = v.front(); st.max = v.back();
    st.p10 = q(0.1); st.median = q(0.5); st.p90 = q(0.9);
    return st;
}

} // namespace fhmdt

// (defined in fhmodeldatatools.cpp: the tools are registered in one file, not compiled in every file that includes
// this one)
void FHRegisterModelDataTools();

#endif // FHMODELDATATOOLS_H
