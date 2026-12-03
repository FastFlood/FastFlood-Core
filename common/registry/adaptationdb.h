#ifndef ADAPTATIONDB_H
#define ADAPTATIONDB_H

/*
 * The database of adaptation options (shared with the website, data/adaptation/adaptation_options.json)
 *  - per hazard the measures (green, gray, model inputs): what they are, the layer of the models they go in (barriers,
 *    adaptations, channels, ...), the shape they are drawn as, their parameters with defaults, units and the names an
 *    imported attribute may have, an indicative cost per unit and the maintenance, and examples of projects
 *  - the land cover measures (conservation, restoration): roughness, infiltration and soil per land cover
 * The program has the database built in; a file adaptation_options.json next to the program replaces it (for your own
 * options or costs).
 */

#include <string>
#include <vector>
#include <map>
#include <fstream>
#include <sstream>
#include <filesystem>
#include <cmath>
#include <algorithm>
#include "json/json.hpp"
#include "adaptationdb_data.h"
#include "../../util/platform/executablepath.h"

struct FHAdaptParam
{
    std::string key;
    std::string label;
    std::string unit;
    std::string description;
    double value = 0.0;
    std::string text;                     // a value that is not a number
    bool numeric = true;
    std::vector<std::string> aliases;     // lower case
};

struct FHAdaptExample
{
    std::string project, country, document, url;
};

struct FHAdaptOption
{
    std::string id;
    std::string name;
    std::string hazard;
    std::string kind;                     // green, gray, model
    bool expert = false;
    std::string description;
    std::string layer;                    // the option of the models (barriers, adaptations, ...)
    std::string geometry;                 // line, polygon, point (empty: not drawn)
    std::vector<FHAdaptParam> params;
    bool has_cost = false;
    double cost_low = 0.0, cost_high = 0.0;
    std::string cost_unit;                // m, km, m², m³, ha, each, project
    std::string cost_text;
    std::string maintenance;
    std::string image;
    std::vector<FHAdaptExample> examples;
};

struct FHAdaptLayer
{
    std::string key;
    std::string name;
    std::string option;
    std::string description;
};

struct FHAdaptLandCover
{
    std::string id, name, category, applies_to;
    std::map<std::string,double> values;
};

class FHAdaptationDB
{
public:
    static FHAdaptationDB & Get()
    {
        static FHAdaptationDB db;
        return db;
    }

    const std::vector<FHAdaptOption> & Options() const { return m_Options; }
    const std::vector<FHAdaptLandCover> & LandCover() const { return m_LandCover; }
    const std::map<std::string,FHAdaptLayer> & Layers() const { return m_Layers; }
    const std::string & Source() const { return m_Source; }
    const std::string & Error() const { return m_Error; }

    std::vector<std::string> Hazards() const
    {
        std::vector<std::string> h;
        for(const FHAdaptOption & o : m_Options)
        {
            if(std::find(h.begin(),h.end(),o.hazard) == h.end()) h.push_back(o.hazard);
        }
        return h;
    }

    const FHAdaptOption * Find(const std::string & id) const
    {
        for(const FHAdaptOption & o : m_Options)
        {
            if(o.id == id) return &o;
        }
        return nullptr;
    }

    const FHAdaptLayer * Layer(const std::string & key) const
    {
        auto it = m_Layers.find(key);
        return it == m_Layers.end()? nullptr : &it->second;
    }

    // label and unit of a parameter
    FHAdaptParam Parameter(const std::string & key) const
    {
        auto it = m_Params.find(key);
        if(it != m_Params.end()) return it->second;
        FHAdaptParam p;
        p.key = key;
        p.label = key;
        p.aliases = {key};
        return p;
    }

    // the indicative cost of a measure from its size: low, high (USD) and how it was found
    static bool Cost(const FHAdaptOption & o, double length_m, double area_m2, int count, double height_m, double & low, double & high, std::string & basis)
    {
        low = high = 0.0;
        basis.clear();
        if(!o.has_cost || !(o.cost_high > 0.0))
        {
            return false;
        }
        std::string u = o.cost_unit;
        double q = 0.0;
        char b[160];
        if(u.rfind("m³",0) == 0 || u.rfind("m3",0) == 0)
        {
            double h = std::fabs(height_m) > 0.0? std::fabs(height_m) : 1.0;
            q = area_m2 > 0.0? area_m2 * h : length_m * h;
            std::snprintf(b,sizeof(b),"%.0f m³ (%s x %.1f m)",q,area_m2 > 0.0? "area" : "length",h);
        }else if(u.rfind("m²",0) == 0 || u.rfind("m2",0) == 0)
        {
            q = area_m2;
            std::snprintf(b,sizeof(b),"%.0f m²",q);
        }else if(u == "km")
        {
            q = length_m/1000.0;
            std::snprintf(b,sizeof(b),"%.2f km",q);
        }else if(u == "m")
        {
            q = length_m > 0.0? length_m : std::sqrt(std::max(0.0,area_m2)) * 4.0;
            std::snprintf(b,sizeof(b),length_m > 0.0? "%.0f m" : "%.0f m (perimeter estimate)",q);
        }else if(u.rfind("ha",0) == 0 || u.rfind("hectare",0) == 0)
        {
            q = area_m2/1.0e4;
            std::snprintf(b,sizeof(b),"%.2f ha%s",q,u.find("yr") != std::string::npos? " per year" : "");
        }else
        {
            q = count;
            std::snprintf(b,sizeof(b),"%d %s",count,count == 1? "unit" : "units");
        }
        if(!(q > 0.0))
        {
            return false;
        }
        low = o.cost_low * q;
        high = o.cost_high * q;
        basis = b;
        return true;
    }

    // (re)reads the database: adaptation_options.json next to the program, else the one built in
    void Load()
    {
        m_Options.clear();
        m_LandCover.clear();
        m_Layers.clear();
        m_Params.clear();
        m_Error.clear();
        std::string text;
        std::string file = (std::filesystem::path(getExecutableDirectory()) / "adaptation_options.json").string();
        std::error_code ec;
        if(std::filesystem::exists(file,ec))
        {
            std::ifstream f(file,std::ios::binary);
            std::stringstream ss;
            ss << f.rdbuf();
            text = ss.str();
            m_Source = file;
        }
        if(text.empty() || !Parse(text))
        {
            if(!text.empty())
            {
                m_Error = "adaptation_options.json could not be read (" + m_Error + "), the built in options are used";
            }
            m_Source = "built in";
            Parse(FHAdaptationDatabaseText());
        }
    }

private:
    std::vector<FHAdaptOption> m_Options;
    std::vector<FHAdaptLandCover> m_LandCover;
    std::map<std::string,FHAdaptLayer> m_Layers;
    std::map<std::string,FHAdaptParam> m_Params;
    std::string m_Source;
    std::string m_Error;

    FHAdaptationDB()
    {
        Load();
    }

    static std::string Text(const nlohmann::json & j, const char * key)
    {
        auto it = j.find(key);
        return (it != j.end() && it->is_string())? it->get<std::string>() : std::string();
    }

    bool Parse(const std::string & text)
    {
        nlohmann::json j;
        try
        {
            j = nlohmann::json::parse(text);
        }catch(const std::exception & e)
        {
            m_Error = e.what();
            return false;
        }
        try
        {
            if(j.contains("parameters"))
            {
                for(auto it = j["parameters"].begin(); it != j["parameters"].end(); ++it)
                {
                    FHAdaptParam p;
                    p.key = it.key();
                    p.label = Text(it.value(),"label");
                    p.unit = Text(it.value(),"unit");
                    p.description = Text(it.value(),"description");
                    if(it.value().contains("aliases"))
                    {
                        for(const auto & a : it.value()["aliases"]) if(a.is_string()) p.aliases.push_back(a.get<std::string>());
                    }
                    m_Params[p.key] = p;
                }
            }
            if(j.contains("layers"))
            {
                for(auto it = j["layers"].begin(); it != j["layers"].end(); ++it)
                {
                    FHAdaptLayer l;
                    l.key = it.key();
                    l.name = Text(it.value(),"name");
                    l.option = Text(it.value(),"option");
                    l.description = Text(it.value(),"description");
                    if(l.option.empty()) l.option = l.key;
                    m_Layers[l.key] = l;
                }
            }
            for(const auto & oj : j.value("options",nlohmann::json::array()))
            {
                FHAdaptOption o;
                o.id = Text(oj,"id");
                o.name = Text(oj,"name");
                o.hazard = Text(oj,"hazard");
                o.kind = Text(oj,"kind");
                o.expert = oj.value("expert",false);
                o.description = Text(oj,"description");
                o.layer = Text(oj,"layer");
                o.geometry = Text(oj,"geometry");
                o.maintenance = Text(oj,"maintenance");
                o.image = Text(oj,"image");
                if(oj.contains("parameters") && oj["parameters"].is_object())
                {
                    for(auto it = oj["parameters"].begin(); it != oj["parameters"].end(); ++it)
                    {
                        FHAdaptParam p = Parameter(it.key());
                        const auto & pj = it.value();
                        if(pj.contains("label")) p.label = Text(pj,"label");
                        if(pj.contains("unit")) p.unit = Text(pj,"unit");
                        if(pj.contains("description") && !Text(pj,"description").empty()) p.description = Text(pj,"description");
                        if(pj.contains("aliases"))
                        {
                            p.aliases.clear();
                            for(const auto & a : pj["aliases"]) if(a.is_string()) p.aliases.push_back(a.get<std::string>());
                        }
                        if(pj.contains("default"))
                        {
                            const auto & d = pj["default"];
                            if(d.is_number())
                            {
                                p.value = d.get<double>();
                                p.numeric = true;
                            }else if(d.is_string())
                            {
                                p.text = d.get<std::string>();
                                p.numeric = false;
                            }
                        }
                        o.params.push_back(p);
                    }
                }
                if(oj.contains("cost") && oj["cost"].is_object())
                {
                    const auto & c = oj["cost"];
                    o.cost_text = Text(c,"text");
                    o.cost_unit = Text(c,"unit");
                    if(c.contains("low") && c["low"].is_number() && c.contains("high") && c["high"].is_number())
                    {
                        o.cost_low = c["low"].get<double>();
                        o.cost_high = c["high"].get<double>();
                        o.has_cost = std::isfinite(o.cost_low) && std::isfinite(o.cost_high);
                    }
                }
                for(const auto & e : oj.value("examples",nlohmann::json::array()))
                {
                    o.examples.push_back({Text(e,"project"),Text(e,"country"),Text(e,"document"),Text(e,"url")});
                }
                if(!o.id.empty())
                {
                    m_Options.push_back(o);
                }
            }
            for(const auto & lj : j.value("landcover",nlohmann::json::array()))
            {
                FHAdaptLandCover l;
                l.id = Text(lj,"id");
                l.name = Text(lj,"name");
                l.category = Text(lj,"category");
                l.applies_to = Text(lj,"applies_to");
                if(lj.contains("values") && lj["values"].is_object())
                {
                    for(auto it = lj["values"].begin(); it != lj["values"].end(); ++it)
                    {
                        if(it.value().is_number()) l.values[it.key()] = it.value().get<double>();
                    }
                }
                m_LandCover.push_back(l);
            }
        }catch(const std::exception & e)
        {
            m_Error = e.what();
            return false;
        }
        return !m_Options.empty();
    }
};

#endif // ADAPTATIONDB_H
