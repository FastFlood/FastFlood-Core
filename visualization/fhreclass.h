#ifndef FHRECLASS_H
#define FHRECLASS_H

/*
 * Class tables: from a map of classes (land use, soil types, any codes or value ranges) to maps of values through a
 * table, for example land use classes to Manning roughness, infiltration and canopy cover in one go.
 *  - the table: a CSV file (comma, semicolon or tab), text in the form "10=0.12; 20=0.07" or a built-in table
 *    (preset:worldcover, the ESA WorldCover classes with typical roughness values)
 *  - the key: a column of codes, or columns from/to (or min/max) for ranges of values ("0..10" in the key column too)
 *  - values: one map per value column (several at once), a default for classes that are not in the table
 *  - names: a column with the names of the classes is kept with the map, so the value under the mouse shows its class
 */

#include <string>
#include <vector>
#include <map>
#include <fstream>
#include <sstream>
#include <cmath>
#include <limits>
#include <algorithm>
#include <filesystem>
#include "../common/registry/toolregistry.h"
#include "../common/registry/datacatalog.h"
#include "../geospatial/map/map.h"

struct FHClassTable
{
    std::vector<std::string> columns;
    std::vector<std::vector<std::string>> rows;
    int Column(const std::string & n) const
    {
        std::string l = n;
        std::transform(l.begin(),l.end(),l.begin(),[](unsigned char c){ return (char)(std::tolower(c)); });
        for(size_t i = 0; i < columns.size(); i++)
        {
            std::string c = columns[i];
            std::transform(c.begin(),c.end(),c.begin(),[](unsigned char x){ return (char)(std::tolower(x)); });
            if(c == l) return (int)(i);
        }
        //(a number: the column by its position, from 1)
        char * end = nullptr;
        long k = std::strtol(n.c_str(),&end,10);
        if(end != n.c_str() && *end == 0 && k >= 1 && k <= (long)(columns.size())) return (int)(k - 1);
        return -1;
    }
};

inline std::string FHClassTrim(std::string s)
{
    while(!s.empty() && (std::isspace((unsigned char)(s.back())) || s.back() == '"')) s.pop_back();
    while(!s.empty() && (std::isspace((unsigned char)(s.front())) || s.front() == '"')) s.erase(s.begin());
    return s;
}

// the built-in tables
inline std::string FHClassPreset(const std::string & name)
{
    if(name == "worldcover" || name == "esa_worldcover")
    {
        //ESA WorldCover 2021 classes; roughness: typical values of overland flow (Chow 1959, Kalyanapu et al. 2009),
        //impervious: the part of the surface that does not take up water
        return "code,name,manning,impervious\n"
               "10,Tree cover,0.12,0\n"
               "20,Shrubland,0.07,0\n"
               "30,Grassland,0.035,0\n"
               "40,Cropland,0.035,0\n"
               "50,Built-up,0.02,0.7\n"
               "60,Bare / sparse vegetation,0.025,0.1\n"
               "70,Snow and ice,0.015,1\n"
               "80,Permanent water bodies,0.03,1\n"
               "90,Herbaceous wetland,0.06,0\n"
               "95,Mangroves,0.12,0\n"
               "100,Moss and lichen,0.035,0\n";
    }
    return "";
}

// reads a table from a file, a preset or text (10=0.12; 20=0.07 or lines of CSV)
inline bool FHReadClassTable(const std::string & source, FHClassTable & t, std::string & err)
{
    std::string text;
    std::error_code ec;
    if(source.rfind("preset:",0) == 0)
    {
        text = FHClassPreset(source.substr(7));
        if(text.empty()) { err = "No built-in table " + source.substr(7) + " (preset:worldcover)"; return false; }
    }else if(source.find('\n') == std::string::npos && std::filesystem::is_regular_file(std::filesystem::path(source),ec))
    {
        std::ifstream f(source);
        std::stringstream ss;
        ss << f.rdbuf();
        text = ss.str();
    }else if(source.find('=') != std::string::npos && source.find(',') == std::string::npos)
    {
        //10=0.12; 20=0.07
        text = "key,value\n";
        std::string cur;
        for(char c : source + ";")
        {
            if(c == ';' || c == '\n')
            {
                size_t eq = cur.find('=');
                if(eq != std::string::npos) text += FHClassTrim(cur.substr(0,eq)) + "," + FHClassTrim(cur.substr(eq + 1)) + "\n";
                cur.clear();
            }else cur.push_back(c);
        }
    }else
    {
        text = source;
    }
    std::istringstream is(text);
    std::string line;
    char sep = 0;
    while(std::getline(is,line))
    {
        if(!line.empty() && line.back() == '\r') line.pop_back();
        if(FHClassTrim(line).empty() || line[0] == '#') continue;
        if(sep == 0) sep = line.find(';') != std::string::npos? ';' : (line.find('\t') != std::string::npos? '\t' : ',');
        std::vector<std::string> cells;
        std::string cur;
        bool quoted = false;
        for(char c : line)
        {
            if(c == '"') quoted = !quoted;
            if(c == sep && !quoted) { cells.push_back(FHClassTrim(cur)); cur.clear(); }
            else cur.push_back(c);
        }
        cells.push_back(FHClassTrim(cur));
        if(t.columns.empty())
        {
            //(a first line of numbers has no header)
            bool numbers = true;
            for(const std::string & c : cells) { char * e = nullptr; std::strtod(c.c_str(),&e); if(e == c.c_str()) numbers = false; }
            if(numbers)
            {
                for(size_t i = 0; i < cells.size(); i++) t.columns.push_back(i == 0? "key" : "value" + (i > 1? std::to_string(i) : std::string()));
                t.rows.push_back(cells);
            }else t.columns = cells;
        }else
        {
            cells.resize(t.columns.size());
            t.rows.push_back(cells);
        }
    }
    if(t.columns.size() < 2 || t.rows.empty()) { err = "The table needs a key column, a value column and rows"; return false; }
    return true;
}

struct FHClassRule
{
    double lo = 0, hi = 0;   // the key, or a range lo <= v < hi (the last range includes hi)
    bool range = false;
    std::vector<double> values;
    std::string name;
};

inline bool FHClassRules(const FHClassTable & t, const std::string & key, const std::vector<int> & vcols, int namecol, std::vector<FHClassRule> & rules, std::string & err)
{
    int kc = key.empty()? 0 : t.Column(key);
    int fc = t.Column("from"), tc = t.Column("to");
    if(fc < 0) fc = t.Column("min");
    if(tc < 0) tc = t.Column("max");
    if(kc < 0 && (fc < 0 || tc < 0)) { err = "No column " + key; return false; }
    for(const auto & row : t.rows)
    {
        FHClassRule r;
        auto num = [](const std::string & s, double & v){ char * e = nullptr; v = std::strtod(s.c_str(),&e); return e != s.c_str(); };
        if(fc >= 0 && tc >= 0 && (key.empty() || kc == fc))
        {
            if(!num(row[(size_t)(fc)],r.lo) || !num(row[(size_t)(tc)],r.hi)) continue;
            r.range = true;
        }else
        {
            const std::string & k = row[(size_t)(kc)];
            size_t dd = k.find("..");
            if(dd != std::string::npos)
            {
                if(!num(k.substr(0,dd),r.lo) || !num(k.substr(dd + 2),r.hi)) continue;
                r.range = true;
            }else if(!num(k,r.lo)) continue;
            else r.hi = r.lo;
        }
        for(int vc : vcols)
        {
            double v = std::numeric_limits<double>::quiet_NaN();
            if(vc >= 0 && vc < (int)(row.size())) num(row[(size_t)(vc)],v);
            r.values.push_back(v);
        }
        if(namecol >= 0 && namecol < (int)(row.size())) r.name = row[(size_t)(namecol)];
        rules.push_back(r);
    }
    if(rules.empty()) { err = "No rows with a numeric key"; return false; }
    return true;
}

// the value columns: given (names, comma separated) or every numeric column other than the key, ranges and names
inline std::vector<int> FHClassValueColumns(const FHClassTable & t, const std::string & values, const std::string & key, int namecol, std::string & err)
{
    std::vector<int> v;
    if(!values.empty())
    {
        std::string cur;
        for(char c : values + ",")
        {
            if(c == ',' || c == ';')
            {
                std::string n = FHClassTrim(cur);
                cur.clear();
                if(n.empty()) continue;
                int k = t.Column(n);
                if(k < 0) { err = "No column " + n + " in the table (" + std::to_string(t.columns.size()) + " columns)"; return {}; }
                v.push_back(k);
            }else cur.push_back(c);
        }
        return v;
    }
    int kc = key.empty()? 0 : t.Column(key);
    for(size_t i = 0; i < t.columns.size(); i++)
    {
        int c = (int)(i);
        if(c == kc || c == namecol || c == t.Column("from") || c == t.Column("to") || c == t.Column("min") || c == t.Column("max")) continue;
        bool numeric = true;
        for(const auto & row : t.rows) { char * e = nullptr; std::strtod(row[i].c_str(),&e); if(e == row[i].c_str() && !row[i].empty()) numeric = false; }
        if(numeric) v.push_back(c);
    }
    if(v.empty()) err = "The table has no value column";
    return v;
}

inline int FHClassNameColumn(const FHClassTable & t, const std::string & name)
{
    if(!name.empty()) return t.Column(name);
    for(const char * n : {"name","class","label","description","klasse","naam"})
    {
        int c = t.Column(n);
        if(c >= 0) return c;
    }
    return -1;
}

// "10=Tree cover;20=Shrubland" for the meta data of a map (shown under the mouse)
inline std::string FHClassNamesText(const std::vector<FHClassRule> & rules)
{
    std::string s;
    for(const FHClassRule & r : rules)
    {
        if(r.name.empty()) continue;
        std::ostringstream o;
        o.precision(10);
        if(r.range) o << r.lo << ".." << r.hi; else o << r.lo;
        s += (s.empty()? "" : ";") + o.str() + "=" + r.name;
    }
    return s;
}

// the name of the class of a value from "10=Tree cover;20=Shrubland" (or ranges a..b=name)
inline std::string FHClassNameOf(const std::string & names, double v)
{
    std::string cur;
    for(char c : names + ";")
    {
        if(c != ';') { cur.push_back(c); continue; }
        size_t eq = cur.find('=');
        if(eq != std::string::npos)
        {
            std::string k = cur.substr(0,eq);
            size_t dd = k.find("..");
            if(dd != std::string::npos)
            {
                double lo = std::atof(k.substr(0,dd).c_str()), hi = std::atof(k.substr(dd + 2).c_str());
                if(v >= lo && v <= hi) return cur.substr(eq + 1);
            }else if(std::fabs(std::atof(k.c_str()) - v) < 1e-6) return cur.substr(eq + 1);
        }
        cur.clear();
    }
    return "";
}

// maps of values from a map of classes; the rules apply in order (the first match)
inline std::vector<GeoMapf *> FHReclassify(const GeoMapf * m, const std::vector<FHClassRule> & rules, size_t nvalues, double def, int & unmatched)
{
    std::vector<GeoMapf *> out;
    for(size_t k = 0; k < nvalues; k++) out.push_back(m->GetCopy());
    unmatched = 0;
    //(exact keys through a lookup, ranges in order)
    std::map<long long,size_t> exact;
    std::vector<size_t> ranges;
    for(size_t i = 0; i < rules.size(); i++)
    {
        if(rules[i].range) ranges.push_back(i);
        else if(!exact.count((long long)(std::llround(rules[i].lo * 1000.0)))) exact[(long long)(std::llround(rules[i].lo * 1000.0))] = i;
    }
    for(int r = 0; r < m->nrRows(); r++)
    {
        for(int c = 0; c < m->nrCols(); c++)
        {
            float v = m->data[r][c];
            if(pcr::isMV(v)) continue;
            const FHClassRule * hit = nullptr;
            auto it = exact.find((long long)(std::llround((double)(v) * 1000.0)));
            if(it != exact.end()) hit = &rules[it->second];
            else
            {
                for(size_t i : ranges)
                {
                    const FHClassRule & q = rules[i];
                    if(v >= q.lo && (v < q.hi || (v == q.hi && i == ranges.back()))) { hit = &q; break; }
                }
            }
            if(hit == nullptr) unmatched++;
            for(size_t k = 0; k < nvalues; k++)
            {
                double x = hit? hit->values[k] : def;
                if(std::isfinite(x)) out[k]->data[r][c] = (float)(x); else pcr::setMV(out[k]->data[r][c]);
            }
        }
    }
    return out;
}

// (defined in fhreclass.cpp: the tools are registered in one file, not compiled in every file that includes
// this one)
void FHRegisterClassTools();

#endif // FHRECLASS_H
