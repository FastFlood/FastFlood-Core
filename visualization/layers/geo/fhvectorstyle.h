#ifndef FHVECTORSTYLE_H
#define FHVECTORSTYLE_H

/*
 * The style of vector layers as text (scripts: MapVectorStyle(layer, "line_dash=dash; fill_pattern=hatch; icon=tree")):
 *  - lines: line_color, line_width (pixels), line_dash: solid, dash, dot, dashdot, longdash, or pixels on and off
 *    (8,4 or 10,3,2,3)
 *  - polygons: fill_color, fill_pattern: solid, hatch, cross, dots, none (only the outline); pattern_spacing,
 *    pattern_width (pixels), pattern_angle (degrees), pattern_background (a color; transparent by default);
 *    outline_color, outline_width, outline_dash (the outline of polygons; by default the line style)
 *  - points: icon (a built-in icon: circle, square, triangle, diamond, star, cross, pin, house, tree, drop, warning,
 *    hospital, fire, people, flag, gauge; an .svg file; or none), icon_size (pixels), icon_color, point_size
 *  - transparency (0 to 1)
 *  - the 3D view: extrude (an attribute with the height, a height in meters, or none), extrude_scale (the attribute
 *    times this), extrude_height (above_ground or elevation: the value is the height of the top above sea level),
 *    extrude_width (points: the width of the columns, m)
 * Colors: #rrggbb, #rrggbbaa, r,g,b or r,g,b,a (0-255), or a name (red, blue, ...).
 */

#include <string>
#include <vector>
#include <map>
#include <sstream>
#include <cmath>
#include <algorithm>
#include "../maplayerstyle.h"

namespace fhvstyle
{

inline std::string Lower(std::string s) { for(char & c : s) c = (char)(std::tolower((unsigned char)(c))); return s; }
inline std::string Trim(const std::string & x)
{
    size_t a = x.find_first_not_of(" \t\r\n");
    size_t b = x.find_last_not_of(" \t\r\n");
    return a == std::string::npos? std::string() : x.substr(a,b - a + 1);
}

// a color of text; false when it is not one
inline bool ColorOf(const std::string & text, ColorF & c)
{
    std::string t = Lower(Trim(text));
    static const std::map<std::string,std::vector<int>> names = {
        {"black",{0,0,0}},{"white",{255,255,255}},{"red",{228,87,46}},{"green",{60,141,64}},{"blue",{46,134,222}},{"yellow",{242,177,52}},
        {"orange",{232,89,12}},{"purple",{142,68,173}},{"grey",{128,128,128}},{"gray",{128,128,128}},{"brown",{122,82,48}},{"cyan",{0,188,212}},
        {"pink",{232,121,169}},{"darkblue",{33,47,90}},{"lightblue",{150,200,240}},{"darkgreen",{30,90,40}},{"transparent",{0,0,0,0}},
    };
    auto it = names.find(t);
    if(it != names.end()) { c = ColorF(it->second[0] / 255.0f,it->second[1] / 255.0f,it->second[2] / 255.0f,it->second.size() > 3? it->second[3] / 255.0f : 1.0f); return true; }
    if(!t.empty() && t[0] == '#' && (t.size() == 7 || t.size() == 9))
    {
        unsigned v[4] = {0,0,0,255};
        for(size_t k = 0; k < (t.size() - 1) / 2; k++) v[k] = (unsigned)(std::stoul(t.substr(1 + 2 * k,2),nullptr,16));
        c = ColorF(v[0] / 255.0f,v[1] / 255.0f,v[2] / 255.0f,v[3] / 255.0f);
        return true;
    }
    std::vector<double> n;
    std::stringstream ss(t);
    std::string part;
    while(std::getline(ss,part,',')) { char * e = nullptr; double x = std::strtod(Trim(part).c_str(),&e); if(e == Trim(part).c_str()) return false; n.push_back(x); }
    if(n.size() == 3 || n.size() == 4)
    {
        c = ColorF((float)(n[0] / 255.0),(float)(n[1] / 255.0),(float)(n[2] / 255.0),n.size() == 4? (float)(n[3] / 255.0) : 1.0f);
        return true;
    }
    return false;
}

// a dash pattern of text: pixels on and off; empty: solid
inline bool DashOf(const std::string & text, std::vector<int> & d)
{
    std::string t = Lower(Trim(text));
    d.clear();
    if(t.empty() || t == "solid" || t == "none") return true;
    if(t == "dash") { d = {10,6}; return true; }
    if(t == "longdash") { d = {18,6}; return true; }
    if(t == "dot") { d = {2,4}; return true; }
    if(t == "dashdot") { d = {10,4,2,4}; return true; }
    std::stringstream ss(t);
    std::string part;
    while(std::getline(ss,part,','))
    {
        char * e = nullptr;
        double x = std::strtod(Trim(part).c_str(),&e);
        if(e == Trim(part).c_str() || x <= 0) return false;
        d.push_back(std::max(1,(int)(std::lround(x))));
    }
    if(d.size() % 2 == 1) d.push_back(d.back());
    if(d.size() > 4) d.resize(4);
    return true;
}
inline std::string DashName(const std::vector<int> & d)
{
    if(d.empty()) return "solid";
    if(d == std::vector<int>{10,6}) return "dash";
    if(d == std::vector<int>{18,6}) return "longdash";
    if(d == std::vector<int>{2,4}) return "dot";
    if(d == std::vector<int>{10,4,2,4}) return "dashdot";
    std::string s;
    for(int x : d) s += (s.empty()? "" : ",") + std::to_string(x);
    return s;
}

inline const std::vector<std::string> & PatternNames() { static std::vector<std::string> v = {"solid","hatch","cross","dots","none"}; return v; }

// applies a style text to a style; err names what was not understood
inline bool Apply(MapLayerStyle & st, const std::string & text, std::string & err)
{
    std::stringstream ss(text);
    std::string part;
    bool ok = true;
    auto bad = [&](const std::string & what) { err += (err.empty()? "" : "; ") + what; ok = false; };
    while(std::getline(ss,part,';'))
    {
        size_t eq = part.find('=');
        if(Trim(part).empty()) continue;
        if(eq == std::string::npos) { bad("not name=value: " + Trim(part)); continue; }
        std::string k = Lower(Trim(part.substr(0,eq))), v = Trim(part.substr(eq + 1));
        auto num = [&](double & out, double lo, double hi) { char * e = nullptr; double x = std::strtod(v.c_str(),&e); if(e == v.c_str()) { bad(k + " is a number"); return; } out = std::max(lo,std::min(hi,x)); };
        double x = 0;
        ColorF c;
        if(k == "line_color") { if(ColorOf(v,c)) st.m_LineStyle.m_Color1 = c; else bad("color " + v); }
        else if(k == "line_width") { num(x,0.1,100.0); st.m_LineStyle.m_Size = (float)(x); }
        else if(k == "line_dash") { if(!DashOf(v,st.m_LineStyle.m_Pattern.m_Pattern)) bad("dash " + v); }
        else if(k == "fill_color") { if(ColorOf(v,c)) st.m_FillStyle.m_Color1 = c; else bad("color " + v); }
        else if(k == "fill_pattern")
        {
            auto it = std::find(PatternNames().begin(),PatternNames().end(),Lower(v));
            if(it == PatternNames().end()) bad("pattern " + v + " (solid, hatch, cross, dots, none)");
            else st.m_FillStyle.m_PatternKind = (int)(it - PatternNames().begin());
        }
        else if(k == "pattern_spacing") { num(x,2.0,500.0); st.m_FillStyle.m_LineSpacing = (float)(x); }
        else if(k == "pattern_width") { num(x,0.3,100.0); st.m_FillStyle.m_LineSize = (float)(x); }
        else if(k == "pattern_angle") { num(x,-360.0,360.0); st.m_FillStyle.m_LineAngle = (float)(x); }
        else if(k == "pattern_background") { if(ColorOf(v,c)) st.m_FillStyle.m_Color2 = c; else bad("color " + v); }
        else if(k == "outline_color") { if(ColorOf(v,c)) { st.m_OutlineStyle.m_Color1 = c; st.m_OwnOutline = true; } else bad("color " + v); }
        else if(k == "outline_width") { num(x,0.0,100.0); st.m_OutlineStyle.m_Size = (float)(x); st.m_OwnOutline = true; }
        else if(k == "outline_dash") { if(DashOf(v,st.m_OutlineStyle.m_Pattern.m_Pattern)) st.m_OwnOutline = true; else bad("dash " + v); }
        else if(k == "outline") { if(Lower(v) == "line" || Lower(v) == "default") st.m_OwnOutline = false; else bad("outline=line (the line style)"); }
        else if(k == "icon") st.m_PointIcon = (Lower(v) == "none" || Lower(v) == "dot")? std::string() : v;
        else if(k == "icon_size") { num(x,4.0,256.0); st.m_IconSize = x; }
        else if(k == "icon_color") { ColorF t; if(v.empty() || ColorOf(v,t)) st.m_IconColor = v; else bad("color " + v); }
        else if(k == "point_size") { num(x,1.0,200.0); st.m_PointSize = x; }
        else if(k == "transparency") { num(x,0.0,1.0); st.m_transparency = x; }
        else if(k == "extrude")
        {
            //(an attribute, a height in meters, or none)
            char * e = nullptr;
            double h = std::strtod(v.c_str(),&e);
            if(Lower(v) == "none" || Lower(v) == "off" || v.empty()) st.m_Extrude3D = false;
            else if(e != v.c_str() && *e == 0) { st.m_Extrude3D = true; st.m_ExtrudeAttribute.clear(); st.m_ExtrudeHeight = h; }
            else { st.m_Extrude3D = true; st.m_ExtrudeAttribute = v; }
        }
        else if(k == "extrude_scale") { num(x,-1e6,1e6); st.m_ExtrudeScale = x; }
        else if(k == "extrude_height")
        {
            std::string l = Lower(v);
            if(l == "elevation" || l == "absolute" || l == "above_sea_level") st.m_ExtrudeAbsolute = true;
            else if(l == "above_ground" || l == "ground" || l == "relative") st.m_ExtrudeAbsolute = false;
            else bad("extrude_height " + v + " (above_ground, elevation)");
        }
        else if(k == "extrude_width") { num(x,0.1,10000.0); st.m_ExtrudeWidth = x; }
        else bad("unknown " + k);
    }
    return ok;
}

// a color as #rrggbbaa (for icons)
inline std::string Hex(const ColorF & c, bool alpha = false)
{
    char b[16];
    auto u = [](float f){ return (unsigned)(std::lround(std::max(0.0f,std::min(1.0f,f)) * 255.0f)); };
    if(alpha) std::snprintf(b,sizeof(b),"#%02x%02x%02x%02x",u(c.r),u(c.g),u(c.b),u(c.a));
    else std::snprintf(b,sizeof(b),"#%02x%02x%02x",u(c.r),u(c.g),u(c.b));
    return b;
}

} // namespace fhvstyle

#endif // FHVECTORSTYLE_H
