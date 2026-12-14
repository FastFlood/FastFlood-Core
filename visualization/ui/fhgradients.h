#ifndef FHGRADIENTS_H
#define FHGRADIENTS_H

/*
 * The color gradients of the application: the rainbow of the application and the gradients of the FastHazard website
 * (water, spectral, elevation, discharge, wind, ...). Gradients with stops in values (for example discharge in m3/s)
 * also give the range of values they are made for.
 *
 * The list is a file in the settings folder (colorscales.json): written from the list in the program when it is not
 * there, so scales can be changed, added and removed; scales of the program that a later version adds and that the file
 * does not have (nor lists as removed) are added to it. Restore one scale or all to those of the program here too.
 */

#include <string>
#include <vector>
#include <cstdio>
#include <cmath>
#include <algorithm>
#include "../colorgradient.h"
#include "../../util/platform/fhplatform.h"
#include <nlohmann/json.hpp>
#include <filesystem>
#include <fstream>
#include <mutex>

struct FHGradientPreset
{
    std::string name;
    std::vector<double> stops;          // relative (0 to 1) or values (absolute)
    std::vector<std::string> colors;    // #rrggbb, #rrggbbaa or rgba(r,g,b,a)
    bool absolute = false;              // stops are values, the range of the layer becomes first to last stop
    std::string unit;
};

// a color of the website as a color (0 to 1)
inline ColorF FHParseColor(const std::string & s)
{
    unsigned int r = 0, g = 0, b = 0, a = 255;
    float fa = 1.0f;
    if(s.size() >= 7 && s[0] == '#')
    {
        std::sscanf(s.c_str() + 1,"%02x%02x%02x",&r,&g,&b);
        if(s.size() >= 9)
        {
            std::sscanf(s.c_str() + 7,"%02x",&a);
        }
        return ColorF(r/255.0f,g/255.0f,b/255.0f,a/255.0f);
    }
    if(std::sscanf(s.c_str(),"rgba(%u,%u,%u,%f)",&r,&g,&b,&fa) >= 3)
    {
        return ColorF(r/255.0f,g/255.0f,b/255.0f,fa);
    }
    return ColorF(0.0f,0.0f,0.0f,1.0f);
}

// the scales of the program
inline const std::vector<FHGradientPreset> & FHBuiltinGradients()
{
    static std::vector<FHGradientPreset> g;
    if(!g.empty())
    {
        return g;
    }
    //the rainbow of the application
    {
        FHGradientPreset p;
        p.name = "Rainbow";
        ColorGradient r = GetDefaultGradient(GRADIENT_UI);
        for(size_t i = 0; i < r.m_Gradient_Stops.size() && i < r.m_Gradient_Colors.size(); i++)
        {
            const ColorF & c = r.m_Gradient_Colors[i];
            char b[64];
            std::snprintf(b,sizeof(b),"rgba(%d,%d,%d,%f)",(int)(c.r * 255.0f + 0.5f),(int)(c.g * 255.0f + 0.5f),(int)(c.b * 255.0f + 0.5f),c.a);
            p.stops.push_back(r.m_Gradient_Stops[i]);
            p.colors.push_back(b);
        }
        g.push_back(p);
    }
    //the gradients of the website (defaultGradients.ts)
    g.push_back({"Water",{0.0,0.001,0.01,0.025,0.05,0.1,0.25,0.5,0.75,1.0},{"rgba(230,249,255,0.0)","rgba(230,249,255,0.25)","rgba(0,255,255,0.5)","rgba(0,204,255,0.75)","rgba(0,153,255,1.0)","rgba(0,51,204,1.0)","rgba(0,0,127,1.0)","rgba(255,0,0,1.0)","rgba(127,0,127,1.0)","rgba(0,0,0,1.0)"},false,"m"});
    g.push_back({"Spectral",{0.0,0.1,0.2,0.3,0.4,0.5,0.6,0.725,0.85,1.0},{"rgba(53,3,255,1.0)","rgba(33,101,112,1.0)","rgba(115,238,255,1.0)","rgba(11,255,3,1.0)","rgba(171,255,3,1.0)","rgba(255,221,3,1.0)","rgba(255,150,3,1.0)","rgba(255,11,3,1.0)","rgba(255,3,255,1.0)","rgba(50,50,50,1.0)"},false,""});
    g.push_back({"Hillshade",{0.0,1.0},{"rgba(0,0,0,1.0)","rgba(255,255,255,1.0)"},false,""});
    g.push_back({"RYG",{0.0,0.5,1.0},{"rgba(255,0,0,1.0)","rgba(255,255,0,1.0)","rgba(0,255,0,1.0)"},false,""});
    //elevation: a soft hypsometric scale (low green, through pale yellow and tan, to light high ground), good under a
    //hillshade; the one with the sea at the middle of the range is kept as "Elevation (sea)"
    g.push_back({"Elevation",{0.0,0.12,0.3,0.5,0.68,0.82,0.93,1.0},{"#1f6f5c","#3f9a6b","#8cc17a","#d9e3a0","#f0d79a","#d9a77a","#b88a72","#f4efe8"},false,"m"});
    g.push_back({"Elevation (sea)",{0.0,0.499999,0.50001,0.505,0.65,0.75,1.0},{"rgba(3,5,20,1.0)","rgba(28,71,130,1.0)","rgba(20,36,8,1.0)","rgba(46,66,20,1.0)","rgba(133,99,66,1.0)","rgba(82,77,51,1.0)","rgba(255,255,255,1.0)"},false,"m"});
    g.push_back({"RBGB",{0.0,0.33,0.66,1.0},{"rgba(255,0,0,1.0)","rgba(204,51,51,1.0)","rgba(0,255,0,1.0)","rgba(0,0,255,1.0)"},false,""});
    g.push_back({"Blues",{0.0,1.0},{"rgba(255,255,255,1.0)","rgba(255,0,0,1.0)"},false,""});
    g.push_back({"Reds",{0.0,1.0},{"rgba(255,255,255,1.0)","rgba(0,0,255,1.0)"},false,""});
    g.push_back({"Magma",{0.0,0.2,0.4,0.6,0.8,1.0},{"rgba(0,0,0,1.0)","rgba(51,26,102,1.0)","rgba(166,31,77,1.0)","rgba(242,102,31,1.0)","rgba(245,247,191,1.0)","rgba(255,255,255,1.0)"},false,""});
    g.push_back({"Fluids",{0.0,0.001,0.05,0.15,0.3,0.6,1.0},{"rgba(230,249,255,0.0)","rgba(230,249,255,0.25)","rgba(0,255,255,0.5)","rgba(0,204,255,0.75)","rgba(0,153,255,1.0)","rgba(0,51,204,1.0)","rgba(0,0,127,1.0)"},false,"m"});
    g.push_back({"Solids",{0.0,0.1,0.3,0.5,0.75,1.0},{"rgba(255,255,255,0.0)","rgba(255,255,0,1.0)","rgba(255,153,0,1.0)","rgba(166,102,0,1.0)","rgba(255,0,0,1.0)","rgba(0,0,0,1.0)"},false,"m"});
    g.push_back({"Vel White",{0.0,1.0},{"rgba(255,255,255,0.0)","rgba(255,255,255,1.0)"},false,"m/s"});
    //the schemes of the website with stops in values
    g.push_back({"Discharge",{0.0,1,10,100,1000},{"#FFFFFF00","#a6d8ff","#4575b4","#313695","#d73027"},true,"m3/s"});
    g.push_back({"Discharge (rivers)",{0.0,0.5,250,10000,100000},{"#FFFFFF00","#a6d8ffFF","#4575b4","#313695","#d73027"},true,"m3/s"});
    g.push_back({"Flow",{0,1,5,20,100,500},{"#e0f2fe","#7dd3fc","#0ea5e9","#0369a1","#1e3a8a","#172554"},true,"m3/s"});
    g.push_back({"Velocity",{0,0.25,0.5,1,2,4},{"#fef9c3","#fde047","#fb923c","#ef4444","#991b1b","#450a0a"},true,"m/s"});
    g.push_back({"Wind",{0,3,5.4,8,10.8,13.9,17.2,24.5},{"#f1f5f9","#cfe3f1","#a1d0e6","#6baed6","#3182bd","#f59e0b","#dc2626","#7f1d1d"},true,"m/s"});
    g.push_back({"Debris",{0,0.1,0.5,1,2,5},{"#fff7ed","#fed7aa","#fb923c","#ea580c","#9a3412","#431407"},true,"m"});
    g.push_back({"Heat island",{0,1,2,3,4,6},{"#fff7ed","#fed7aa","#fdba74","#f97316","#c2410c","#7c2d12"},true,"C"});
    g.push_back({"Pressure",{0,50,100,200,400,800},{"#f1f5f9","#cbd5e1","#94a3b8","#f59e0b","#dc2626","#7f1d1d"},true,"Pa"});
    g.push_back({"Difference",{-1,-0.3,-0.05,0,0.05,0.3,1},{"#1d4ed8","#60a5fa","#dbeafe","#ffffff","#fee2e2","#f87171","#b91c1c"},true,""});
    // the hazards: the classes of their indices where they have standard ones
    g.push_back({"UTCI",{-40,-27,-13,0,9,26,32,38,46},{"#1e3a8a","#2563eb","#60a5fa","#bfdbfe","#86efac","#fde047","#fb923c","#dc2626","#7f1d1d"},true,"C"});
    g.push_back({"WBGT",{18,23,25,28,30,33},{"#86efac","#fde047","#fbbf24","#fb923c","#dc2626","#7f1d1d"},true,"C"});
    g.push_back({"Temperature",{0,10,20,25,30,35,40,45},{"#1e3a8a","#60a5fa","#a7f3d0","#fde047","#fb923c","#ef4444","#b91c1c","#4c0519"},true,"C"});
    g.push_back({"Noise",{40,45,50,55,60,65,70,75},{"#d9f99d","#86efac","#22c55e","#fde047","#fb923c","#ef4444","#b91c1c","#6b21a8"},true,"dB"});
    g.push_back({"SPEI",{-2.5,-2,-1.5,-1,0,1,1.5,2,2.5},{"#7f1d1d","#b91c1c","#f97316","#fde68a","#ffffff","#bae6fd","#38bdf8","#1d4ed8","#1e3a8a"},true,""});
    g.push_back({"Drought",{0.0,0.05,0.25,0.5,0.75,1.0},{"rgba(255,255,255,0.0)","#fef3c7","#fdba74","#ea580c","#9a3412","#431407"},false,""});
    g.push_back({"Fire danger",{0.0,0.2,0.4,0.6,0.8,1.0},{"#dcfce7","#fde047","#fb923c","#ef4444","#991b1b","#3f0d12"},false,""});
    g.push_back({"Hail",{0.0,0.01,0.2,0.4,0.6,0.8,1.0},{"rgba(255,255,255,0.0)","#e0f2fe","#7dd3fc","#fde047","#fb923c","#ef4444","#7e22ce"},false,""});
    g.push_back({"Erosion",{0.0,0.02,0.2,0.45,0.7,1.0},{"rgba(255,255,255,0.0)","#fef3c7","#fbbf24","#d97706","#92400e","#451a03"},false,""});
    g.push_back({"Risk",{0.0,0.02,0.25,0.5,0.75,1.0},{"rgba(255,255,255,0.0)","#fef9c3","#fde047","#fb923c","#ef4444","#7f1d1d"},false,""});
    g.push_back({"Tsunami",{0,0.1,0.5,1,2,5,10},{"#FFFFFF00","#bae6fd","#38bdf8","#0284c7","#f59e0b","#dc2626","#4c0519"},true,"m"});
    g.push_back({"Arrival",{0,10,20,30,60,120,240},{"#7f1d1d","#dc2626","#fb923c","#fde047","#86efac","#38bdf8","#1e3a8a"},true,"min"});
    g.push_back({"Factor of safety",{0,1,1.3,1.5,2,3},{"#7f1d1d","#ef4444","#fb923c","#fde047","#86efac","#15803d"},true,""});
    return g;
}

// --- the file of the scales ------------------------------------------------------------------------------------------

// the file (another one for tests: FHGradientsFileOverride())
inline std::filesystem::path & FHGradientsFileOverride() { static std::filesystem::path p; return p; }
inline std::filesystem::path FHGradientsFile()
{
    if(!FHGradientsFileOverride().empty()) return FHGradientsFileOverride();
    return fhplatform::SettingsDir(false) / "colorscales.json";
}

struct FHGradientStore
{
    std::vector<FHGradientPreset> list;
    std::vector<std::string> removed;     // scales of the program the user removed
    std::string error;                    // the file could not be read: the scales of the program are used
    bool loaded = false;
};
inline FHGradientStore & FHGradientsStore() { static FHGradientStore s; return s; }

inline nlohmann::json FHGradientJson(const FHGradientPreset & p)
{
    nlohmann::json j;
    j["name"] = p.name;
    j["stops"] = p.stops;
    j["colors"] = p.colors;
    j["absolute"] = p.absolute;
    j["unit"] = p.unit;
    return j;
}

inline bool FHSaveGradients()
{
    FHGradientStore & st = FHGradientsStore();
    nlohmann::json j;
    j["about"] = "The color scales of FastHazard: edit, add or remove them (name, stops, colors as #rrggbb, #rrggbbaa or rgba(r,g,b,a), absolute: the stops are values in unit, else 0 to 1). Delete this file to get those of the program back.";
    j["scales"] = nlohmann::json::array();
    for(const FHGradientPreset & p : st.list) j["scales"].push_back(FHGradientJson(p));
    j["removed"] = st.removed;
    std::error_code ec;
    std::filesystem::create_directories(FHGradientsFile().parent_path(),ec);
    std::ofstream o(FHGradientsFile(),std::ios::binary);
    if(!o) return false;
    o << j.dump(2);
    return (bool)(o);
}

// reads the file (written first when it is not there)
inline void FHLoadGradients()
{
    FHGradientStore & st = FHGradientsStore();
    st.loaded = true;
    st.error.clear();
    st.list.clear();
    st.removed.clear();
    std::error_code ec;
    std::filesystem::path f = FHGradientsFile();
    bool ok = false;
    if(std::filesystem::exists(f,ec))
    {
        std::ifstream in(f,std::ios::binary);
        nlohmann::json j = nlohmann::json::parse(in,nullptr,false);
        if(!j.is_discarded() && j.is_object() && j.contains("scales") && j["scales"].is_array())
        {
            ok = true;
            for(const auto & e : j["scales"])
            {
                if(!e.is_object() || !e.contains("name")) continue;
                FHGradientPreset p;
                p.name = e.value("name","");
                p.stops = e.value("stops",std::vector<double>());
                p.colors = e.value("colors",std::vector<std::string>());
                p.absolute = e.value("absolute",false);
                p.unit = e.value("unit","");
                if(p.name.empty() || p.stops.size() < 2 || p.stops.size() != p.colors.size()) { st.error += (st.error.empty()? "" : "; ") + std::string("scale ") + p.name + " left out (it needs as many stops as colors, at least 2)"; continue; }
                st.list.push_back(p);
            }
            st.removed = j.value("removed",std::vector<std::string>());
        }else st.error = f.string() + " can not be read (not a JSON with \"scales\"): the scales of the program are used";
    }
    if(!ok)
    {
        st.list = FHBuiltinGradients();
        if(st.error.empty()) FHSaveGradients();
        return;
    }
    // scales of the program the file does not have yet
    bool added = false;
    for(const FHGradientPreset & b : FHBuiltinGradients())
    {
        bool have = std::find(st.removed.begin(),st.removed.end(),b.name) != st.removed.end();
        for(const FHGradientPreset & p : st.list) have = have || p.name == b.name;
        if(!have) { st.list.push_back(b); added = true; }
    }
    if(added) FHSaveGradients();
}

inline const std::vector<FHGradientPreset> & FHGradients()
{
    FHGradientStore & st = FHGradientsStore();
    if(!st.loaded) FHLoadGradients();
    if(st.list.empty()) return FHBuiltinGradients();
    return st.list;
}

// a scale added or replaced (by name), saved
inline bool FHSetGradient(const FHGradientPreset & p)
{
    FHGradients();
    FHGradientStore & st = FHGradientsStore();
    st.removed.erase(std::remove(st.removed.begin(),st.removed.end(),p.name),st.removed.end());
    for(FHGradientPreset & q : st.list) if(q.name == p.name) { q = p; return FHSaveGradients(); }
    st.list.push_back(p);
    return FHSaveGradients();
}
inline bool FHRemoveGradient(const std::string & name)
{
    FHGradients();
    FHGradientStore & st = FHGradientsStore();
    st.list.erase(std::remove_if(st.list.begin(),st.list.end(),[&](const FHGradientPreset & p) { return p.name == name; }),st.list.end());
    for(const FHGradientPreset & b : FHBuiltinGradients()) if(b.name == name) st.removed.push_back(name);
    return FHSaveGradients();
}
// one scale (or all, name empty) back as in the program
inline bool FHRestoreGradients(const std::string & name = "")
{
    FHGradientStore & st = FHGradientsStore();
    if(name.empty()) { st.list = FHBuiltinGradients(); st.removed.clear(); st.loaded = true; st.error.clear(); return FHSaveGradients(); }
    for(const FHGradientPreset & b : FHBuiltinGradients()) if(b.name == name) return FHSetGradient(b);
    return false;
}
// a scale from a gradient of a layer (stops 0 to 1; with a range: stops in values)
inline FHGradientPreset FHGradientFrom(const std::string & name, const ColorGradient & g, double mn = 0.0, double mx = 0.0, const std::string & unit = "")
{
    FHGradientPreset p;
    p.name = name;
    p.unit = unit;
    p.absolute = mx > mn;
    for(size_t i = 0; i < g.m_Gradient_Stops.size() && i < g.m_Gradient_Colors.size(); i++)
    {
        const ColorF & c = g.m_Gradient_Colors[i];
        char b[64];
        std::snprintf(b,sizeof(b),"rgba(%d,%d,%d,%.3f)",(int)(c.r * 255.0f + 0.5f),(int)(c.g * 255.0f + 0.5f),(int)(c.b * 255.0f + 0.5f),c.a);
        p.stops.push_back(p.absolute? mn + g.m_Gradient_Stops[i] * (mx - mn) : g.m_Gradient_Stops[i]);
        p.colors.push_back(b);
    }
    return p;
}

// the gradient (stops 0 to 1) of a preset; for presets with stops in values the range is returned in min and max
inline ColorGradient FHGradientOf(const FHGradientPreset & p, double * min = nullptr, double * max = nullptr)
{
    std::vector<float> stops;
    std::vector<ColorF> colors;
    double a = p.stops.empty()? 0.0 : p.stops.front();
    double b = p.stops.empty()? 1.0 : p.stops.back();
    for(size_t i = 0; i < p.stops.size() && i < p.colors.size(); i++)
    {
        stops.push_back(p.absolute? (float)((p.stops[i] - a)/std::max(1e-12,b - a)) : (float)(p.stops[i]));
        colors.push_back(FHParseColor(p.colors[i]));
    }
    if(p.absolute)
    {
        if(min != nullptr) *min = a;
        if(max != nullptr) *max = b;
    }
    return ColorGradient(stops,colors);
}

inline const FHGradientPreset * FHFindGradient(const std::string & name)
{
    auto low = [](std::string s){ std::transform(s.begin(),s.end(),s.begin(),[](unsigned char c){ return (char)(std::tolower(c)); }); return s; };
    for(const FHGradientPreset & p : FHGradients())
    {
        if(low(p.name) == low(name))
        {
            return &p;
        }
    }
    return nullptr;
}

#endif // FHGRADIENTS_H
