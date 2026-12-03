#ifndef FHGRADIENTS_H
#define FHGRADIENTS_H

/*
 * The color gradients of the application: the rainbow of the application and the gradients of the FastHazard website
 * (water, spectral, elevation, discharge, wind, ...). Gradients with stops in values (for example discharge in m3/s)
 * also give the range of values they are made for.
 */

#include <string>
#include <vector>
#include <cstdio>
#include <cmath>
#include <algorithm>
#include "../colorgradient.h"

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

inline const std::vector<FHGradientPreset> & FHGradients()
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
    //(the hazards: the classes of their indices where they have standard ones)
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
    g.push_back({"Factor of safety",{0,1,1.3,1.5,2,3},{"#7f1d1d","#ef4444","#fb923c","#fde047","#86efac","#15803d"},true,""});
    return g;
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
