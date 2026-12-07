#ifndef FHPORTFOLIO_H
#define FHPORTFOLIO_H

/*
 * Hazard and damage for a list of addresses or assets (a portfolio):
 *  - addresses from a CSV file (columns with an address, or longitude and latitude; a name and a value are kept) or
 *    from points/polygons in the data; addresses are geocoded with Nominatim (OpenStreetMap, at most one request a
 *    second) or the PDOK locatieserver (the Netherlands)
 *  - hazards: maps in the data or files, each with a return period; the value of every map at every address
 *  - damage: a depth-damage curve (a few from JRC, Huizinga et al. 2017, or your own depth:fraction pairs) times the
 *    value of the asset, and the expected annual damage over the return periods
 *  - results: a point layer, a CSV table and a report (HTML); the map can be kept as a portfolio project to return to
 */

#include <string>
#include <vector>
#include <map>
#include <cmath>
#include <thread>
#include <chrono>
#include <fstream>
#include <sstream>
#include <filesystem>
#include <algorithm>
#include "fhopendata.h"
#include "fhparallel.h"
#include "fhreclass.h"
#include "../common/registry/datacatalog.h"
#include "../geospatial/shape/shapefile.h"
#include <iostream>

namespace fhport
{

namespace fs = std::filesystem;
using json = nlohmann::json;

struct Asset
{
    std::string name, address;
    double lon = std::nan(""), lat = std::nan(""), value = std::nan("");
    std::string geocoded;                     // what the geocoder found
    std::vector<double> hazard;               // per hazard map
    std::vector<double> damage;               // per hazard map
    double ead = std::nan("");
};

struct HazardMap
{
    std::string data;                         // the name of the data, or a file
    double rp = 0;                            // return period (years; 0: not used for the expected annual damage)
    std::string label;
};

// the folder of the settings of the user (portfolios)
inline fs::path UserDir()
{
    std::error_code ec;
#ifdef _WIN32
    const char * a = std::getenv("APPDATA");
    fs::path p = a? fs::path(a) / "FastHazard" : fs::temp_directory_path(ec) / "FastHazard";
#else
    const char * h = std::getenv("HOME");
    fs::path p = h? fs::path(h) / ".fasthazard" : fs::temp_directory_path(ec) / "fasthazard";
#endif
    fs::create_directories(p,ec);
    return p;
}

// depth-damage curves: depth (m) to the part of the value that is lost
inline std::vector<std::pair<double,double>> Curve(const std::string & name)
{
    if(name.find(':') != std::string::npos)
    {
        std::vector<std::pair<double,double>> c;
        for(const std::string & p : fhpar::SplitList(name)) { size_t k = p.find(':'); if(k != std::string::npos) c.push_back({std::atof(p.substr(0,k).c_str()),std::atof(p.substr(k + 1).c_str())}); }
        std::sort(c.begin(),c.end());
        return c;
    }
    //(after the JRC global flood depth-damage functions, Huizinga et al. 2017, Europe; check them for your use)
    if(name == "commercial") return {{0,0},{0.5,0.15},{1,0.3},{1.5,0.45},{2,0.55},{3,0.75},{4,0.9},{5,1.0},{6,1.0}};
    if(name == "industrial") return {{0,0},{0.5,0.15},{1,0.27},{1.5,0.4},{2,0.52},{3,0.7},{4,0.85},{5,1.0},{6,1.0}};
    if(name == "agriculture") return {{0,0},{0.5,0.3},{1,0.55},{1.5,0.65},{2,0.75},{3,0.85},{4,0.95},{5,1.0},{6,1.0}};
    if(name == "none") return {};
    return {{0,0},{0.5,0.25},{1,0.4},{1.5,0.5},{2,0.6},{3,0.75},{4,0.85},{5,0.95},{6,1.0}};    //(residential)
}

inline double CurveAt(const std::vector<std::pair<double,double>> & c, double d)
{
    if(c.empty() || !std::isfinite(d) || d <= c.front().first) return 0.0;
    for(size_t i = 1; i < c.size(); i++)
    {
        if(d <= c[i].first) return c[i - 1].second + (d - c[i - 1].first) / (c[i].first - c[i - 1].first) * (c[i].second - c[i - 1].second);
    }
    return c.back().second;
}

// geocodes an address; service: nominatim, pdok or auto (pdok when the address looks Dutch)
inline bool Geocode(const std::string & address, const std::string & service, double & lon, double & lat, std::string & found, std::string & err)
{
    std::string s = service;
    if(s == "auto")
    {
        std::string l = fhod::Lower(address);
        bool nl = l.find("netherlands") != std::string::npos || l.find("nederland") != std::string::npos;
        //(a Dutch postal code: 4 digits and 2 letters)
        for(size_t i = 0; i + 6 < l.size() + 1 && !nl; i++)
        {
            if(i + 4 <= l.size() && std::isdigit((unsigned char)(l[i])) && std::isdigit((unsigned char)(l[i + 1])) && std::isdigit((unsigned char)(l[i + 2])) && std::isdigit((unsigned char)(l[i + 3])))
            {
                size_t k = i + 4;
                if(k < l.size() && l[k] == ' ') k++;
                if(k + 1 < l.size() && std::isalpha((unsigned char)(l[k])) && std::isalpha((unsigned char)(l[k + 1])) && (k + 2 >= l.size() || !std::isalpha((unsigned char)(l[k + 2])))) nl = true;
            }
        }
        s = nl? "pdok" : "nominatim";
    }
    json j;
    if(s == "pdok")
    {
        if(!fhod::GetJson("https://api.pdok.nl/bzk/locatieserver/search/v3_1/free?rows=1&fq=type:adres&q=" + fhod::UrlEncode(address),j,err)) return false;
        const json & docs = j["response"]["docs"];
        if(docs.empty()) { err = "Not found: " + address; return false; }
        std::string p = docs[0].value("centroide_ll","");
        if(std::sscanf(p.c_str(),"POINT(%lf %lf)",&lon,&lat) != 2) { err = "No place for " + address; return false; }
        found = docs[0].value("weergavenaam","");
        return true;
    }
    //Nominatim: at most one request a second (its usage policy)
    static std::mutex m;
    static std::chrono::steady_clock::time_point last;
    {
        std::lock_guard<std::mutex> lock(m);
        auto wait = std::chrono::milliseconds(1100) - (std::chrono::steady_clock::now() - last);
        if(wait.count() > 0) std::this_thread::sleep_for(wait);
        last = std::chrono::steady_clock::now();
    }
    if(!fhod::GetJson("https://nominatim.openstreetmap.org/search?format=jsonv2&limit=1&q=" + fhod::UrlEncode(address),j,err)) return false;
    if(!j.is_array() || j.empty()) { err = "Not found: " + address; return false; }
    lon = std::atof(j[0].value("lon","nan").c_str());
    lat = std::atof(j[0].value("lat","nan").c_str());
    found = j[0].value("display_name","");
    return std::isfinite(lon) && std::isfinite(lat);
}

// the assets of a CSV file: columns name/id, address (or street, number, postcode, city), lon/lat (or x/y), value
inline bool ReadCsv(const std::string & file, std::vector<Asset> & out, std::string & err)
{
    FHClassTable t;
    if(!FHReadClassTable(file,t,err)) return false;
    auto col = [&t](std::initializer_list<const char *> names){ for(const char * n : names) { int c = t.Column(n); if(c >= 0) return c; } return -1; };
    int cn = col({"name","id","label","naam","asset"});
    int ca = col({"address","adres","full_address","location"});
    int cs = col({"street","straat"}), cnum = col({"number","huisnummer","housenumber"}), cp = col({"postcode","zip","postal_code","postalcode"}), cc = col({"city","plaats","town","woonplaats"});
    int cx = col({"lon","lng","longitude","x"}), cy = col({"lat","latitude","y"});
    int cv = col({"value","waarde","insured_value","exposure"});
    for(const auto & row : t.rows)
    {
        Asset a;
        auto at = [&row](int c){ return c >= 0 && c < (int)(row.size())? row[(size_t)(c)] : std::string(); };
        a.name = at(cn);
        a.address = at(ca);
        if(a.address.empty())
        {
            std::string s = at(cs) + (at(cnum).empty()? "" : " " + at(cnum));
            std::string pc = at(cp) + (at(cc).empty()? "" : " " + at(cc));
            a.address = s + (s.empty() || pc.empty()? "" : ", ") + pc;
        }
        if(!at(cx).empty() && !at(cy).empty()) { a.lon = std::atof(at(cx).c_str()); a.lat = std::atof(at(cy).c_str()); }
        if(!at(cv).empty()) a.value = std::atof(at(cv).c_str());
        if(a.name.empty()) a.name = a.address.empty()? "asset " + std::to_string(out.size() + 1) : a.address;
        out.push_back(a);
    }
    if(out.empty()) err = "No rows in " + file;
    return !out.empty();
}

// the value of a map at a longitude and latitude (any coordinate system of the map)
inline double ValueAt(const GeoMapf * m, double lon, double lat)
{
    double x = lon, y = lat;
    std::string wkt = m->projectionstring();
    if(!wkt.empty())
    {
        OGRSpatialReference a, b;
        a.importFromEPSG(4326);
        a.SetAxisMappingStrategy(OAMS_TRADITIONAL_GIS_ORDER);
        if(b.importFromWkt(wkt.c_str()) == OGRERR_NONE && !b.IsGeographic())
        {
            b.SetAxisMappingStrategy(OAMS_TRADITIONAL_GIS_ORDER);
            OGRCoordinateTransformation * t = OGRCreateCoordinateTransformation(&a,&b);
            if(t) { t->Transform(1,&x,&y); OGRCoordinateTransformation::DestroyCT(t); }
        }
    }
    int c = (int)(std::floor((x - m->west()) / m->cellSizeX()));
    int r = (int)(std::floor((y - m->north()) / m->cellSizeY()));
    if(r < 0 || c < 0 || r >= m->nrRows() || c >= m->nrCols()) return std::nan("");
    float v = m->data[r][c];
    return pcr::isMV(v)? std::nan("") : v;
}

struct Result
{
    std::vector<Asset> assets;
    std::vector<HazardMap> hazards;
    std::string layer, csv, report, summary;
};

inline Result & Last()
{
    static Result r;
    return r;
}

inline std::string Num(double v, int d = 2)
{
    if(!std::isfinite(v)) return "";
    std::ostringstream o;
    o.setf(std::ios::fixed);
    o.precision(d);
    o << v;
    return o.str();
}

inline void WriteCsv(const Result & R, const std::string & file)
{
    std::ofstream f(file);
    f << "name,address,lon,lat,value";
    for(const HazardMap & h : R.hazards) f << ",\"" << h.label << "\",\"damage " << h.label << "\"";
    f << ",ead\n";
    for(const Asset & a : R.assets)
    {
        f << "\"" << a.name << "\",\"" << a.address << "\"," << Num(a.lon,6) << "," << Num(a.lat,6) << "," << Num(a.value,0);
        for(size_t k = 0; k < R.hazards.size(); k++) f << "," << Num(a.hazard[k],3) << "," << Num(a.damage[k],0);
        f << "," << Num(a.ead,0) << "\n";
    }
}

inline std::string Html(std::string s)
{
    std::string o;
    for(char c : s) { if(c == '<') o += "&lt;"; else if(c == '>') o += "&gt;"; else if(c == '&') o += "&amp;"; else o.push_back(c); }
    return o;
}

inline void WriteReport(const Result & R, const std::string & file, const std::string & title)
{
    std::ofstream f(file);
    f << "<!doctype html><html><head><meta charset=\"utf-8\"><title>" << Html(title) << "</title><style>"
         "body{font-family:Segoe UI,Arial,sans-serif;margin:32px;color:#1f2933}h1{font-size:22px}table{border-collapse:collapse;font-size:13px}"
         "th,td{border-bottom:1px solid #d9e2ec;padding:4px 8px;text-align:right}th{background:#f0f4f8}td:first-child,th:first-child,td:nth-child(2){text-align:left}"
         ".hi{background:#ffe3e3}.sum{margin:16px 0;font-size:15px}</style></head><body>";
    f << "<h1>" << Html(title) << "</h1><div class=\"sum\">" << Html(R.summary) << "</div><table><tr><th>Name</th><th>Address</th><th>Value</th>";
    for(const HazardMap & h : R.hazards) f << "<th>" << Html(h.label) << "</th>";
    f << "<th>Expected annual damage</th></tr>";
    for(const Asset & a : R.assets)
    {
        bool hit = false;
        for(double v : a.hazard) if(std::isfinite(v) && v > 0) hit = true;
        f << "<tr" << (hit? " class=\"hi\"" : "") << "><td>" << Html(a.name) << "</td><td>" << Html(a.geocoded.empty()? a.address : a.geocoded) << "</td><td>" << Num(a.value,0) << "</td>";
        for(size_t k = 0; k < R.hazards.size(); k++) f << "<td>" << Num(a.hazard[k],2) << "</td>";
        f << "<td>" << Num(a.ead,0) << "</td></tr>";
    }
    f << "</table><p style=\"color:#829ab1;font-size:12px\">Depth-damage curves after Huizinga et al. (2017, JRC) unless your own curve was given; the expected annual damage is the integral of the damage over the annual exceedance probabilities of the return periods (without the part beyond the longest return period). FastHazard.</p></body></html>";
}

// the full assessment
inline bool Assess(std::vector<Asset> assets, const std::vector<HazardMap> & hazards, const std::map<std::string,std::string> & o, Result & R, std::string & err,
                   const std::function<void(const std::string &)> & log)
{
    std::string geo = o.count("geocoder")? o.at("geocoder") : "auto";
    double defval = o.count("value")? std::atof(o.at("value").c_str()) : std::nan("");
    auto curve = Curve(o.count("curve")? o.at("curve") : "residential");
    int failed = 0;
    for(size_t i = 0; i < assets.size(); i++)
    {
        Asset & a = assets[i];
        if(!std::isfinite(a.value)) a.value = defval;
        if(std::isfinite(a.lon) || geo == "none" || a.address.empty()) continue;
        std::string e;
        if(!Geocode(a.address,geo,a.lon,a.lat,a.geocoded,e)) { failed++; if(log) log(e); }
        if(log && i % 10 == 9) log("Geocoded " + std::to_string(i + 1) + " of " + std::to_string(assets.size()));
        if(fhpar::StopRequested()) { err = "Stopped"; return false; }
    }
    //the hazard maps (data, else a file)
    std::vector<std::shared_ptr<DataItem>> items;
    for(const HazardMap & h : hazards)
    {
        std::shared_ptr<DataItem> it = GetDataCatalog().Find(h.data);
        if(!it || it->As<GeoMapf>() == nullptr) it = GetDataCatalog().Read(h.data,"","");
        if(!it || it->As<GeoMapf>() == nullptr) { err = "No hazard map " + h.data; return false; }
        items.push_back(it);
    }
    for(Asset & a : assets)
    {
        a.hazard.assign(hazards.size(),std::nan(""));
        a.damage.assign(hazards.size(),std::nan(""));
        if(!std::isfinite(a.lon)) continue;
        for(size_t k = 0; k < hazards.size(); k++)
        {
            a.hazard[k] = ValueAt(items[k]->As<GeoMapf>(),a.lon,a.lat);
            if(std::isfinite(a.value) && !curve.empty()) a.damage[k] = a.value * CurveAt(curve,std::isfinite(a.hazard[k])? a.hazard[k] : 0.0);
        }
        //(the expected annual damage: trapezoids over the exceedance probabilities)
        std::vector<std::pair<double,double>> pd;
        for(size_t k = 0; k < hazards.size(); k++) if(hazards[k].rp > 0 && std::isfinite(a.damage[k])) pd.push_back({1.0 / hazards[k].rp,a.damage[k]});
        if(pd.size() >= 1)
        {
            std::sort(pd.begin(),pd.end());
            double ead = 0;
            for(size_t k = 0; k + 1 < pd.size(); k++) ead += 0.5 * (pd[k].second + pd[k + 1].second) * (pd[k + 1].first - pd[k].first);
            //(option zero_rp: the return period without damage, the damage falls to 0 between it and the most
            //frequent return period; without it that part is not counted)
            double zp = o.count("zero_rp") && std::atof(o.at("zero_rp").c_str()) > 0? 1.0 / std::atof(o.at("zero_rp").c_str()) : 0.0;
            if(zp > pd.back().first) ead += 0.5 * pd.back().second * (zp - pd.back().first);
            a.ead = ead;
        }
    }
    R.assets = assets;
    R.hazards = hazards;
    int located = 0, exposed = 0;
    double total_ead = 0;
    for(const Asset & a : assets)
    {
        if(std::isfinite(a.lon)) located++;
        bool hit = false;
        for(double v : a.hazard) if(std::isfinite(v) && v > (o.count("threshold")? std::atof(o.at("threshold").c_str()) : 0.0)) hit = true;
        if(hit) exposed++;
        if(std::isfinite(a.ead)) total_ead += a.ead;
    }
    std::ostringstream s;
    s << assets.size() << " assets, " << located << " located" << (failed? " (" + std::to_string(failed) + " addresses not found)" : std::string()) << ", " << exposed << " exposed to a hazard";
    if(total_ead > 0) s << ", expected annual damage " << Num(total_ead,0);
    R.summary = s.str();
    return true;
}

inline ShapeFile * Layer(const Result & R)
{
    ShapeFile * out = new ShapeFile();
    out->SetProjection(GeoProjection::GetFromEPSG(4326));
    ShapeLayer * ol = new ShapeLayer();
    out->AddLayer(ol);
    ol->AddAttribute("name",ATTRIBUTE_TYPE_STRING);
    ol->AddAttribute("address",ATTRIBUTE_TYPE_STRING);
    ol->AddAttribute("value",ATTRIBUTE_TYPE_FLOAT64);
    std::vector<std::string> hn;
    for(size_t k = 0; k < R.hazards.size(); k++)
    {
        std::string n = "h" + std::to_string(k + 1) + (R.hazards[k].rp > 0? "_rp" + std::to_string((int)(R.hazards[k].rp)) : std::string());
        hn.push_back(n);
        ol->AddAttribute(n,ATTRIBUTE_TYPE_FLOAT64);
        ol->AddAttribute("dmg_" + n,ATTRIBUTE_TYPE_FLOAT64);
    }
    ol->AddAttribute("ead",ATTRIBUTE_TYPE_FLOAT64);
    ol->AddAttribute("max_hazard",ATTRIBUTE_TYPE_FLOAT64);
    for(const Asset & a : R.assets)
    {
        if(!std::isfinite(a.lon)) continue;
        Feature * f = new Feature();
        f->AddShape(new LSMPoint(a.lon,a.lat));
        int id = ol->AddFeature(f);
        ol->SetFeatureAttribute(id,"name",a.name);
        ol->SetFeatureAttribute(id,"address",a.geocoded.empty()? a.address : a.geocoded);
        ol->SetFeatureAttribute(id,"value",a.value);
        double mx = std::nan("");
        for(size_t k = 0; k < hn.size(); k++)
        {
            ol->SetFeatureAttribute(id,hn[k],a.hazard[k]);
            ol->SetFeatureAttribute(id,"dmg_" + hn[k],a.damage[k]);
            if(std::isfinite(a.hazard[k])) mx = std::isfinite(mx)? std::max(mx,a.hazard[k]) : a.hazard[k];
        }
        ol->SetFeatureAttribute(id,"ead",a.ead);
        ol->SetFeatureAttribute(id,"max_hazard",mx);
    }
    return out;
}

// the portfolio projects of the user: name and project file
inline std::vector<std::pair<std::string,std::string>> Projects()
{
    std::vector<std::pair<std::string,std::string>> v;
    try
    {
        std::ifstream f(UserDir() / "portfolios.json");
        if(!f) return v;
        json j = json::parse(f);
        for(const auto & e : j) v.push_back({e.value("name",""),e.value("file","")});
    }catch(const std::exception & e)
    {
        std::cerr << "The list of portfolios could not be read: " << e.what() << std::endl;
    }
    return v;
}

inline void Register(const std::string & name, const std::string & file)
{
    std::vector<std::pair<std::string,std::string>> v = Projects();
    v.erase(std::remove_if(v.begin(),v.end(),[&name](const auto & e){ return e.first == name; }),v.end());
    v.insert(v.begin(),{name,file});
    json j = json::array();
    for(auto & e : v) j.push_back({{"name",e.first},{"file",e.second}});
    std::ofstream(UserDir() / "portfolios.json") << j.dump(1);
}

inline void Unregister(const std::string & name)
{
    std::vector<std::pair<std::string,std::string>> v = Projects();
    v.erase(std::remove_if(v.begin(),v.end(),[&name](const auto & e){ return e.first == name; }),v.end());
    json j = json::array();
    for(auto & e : v) j.push_back({{"name",e.first},{"file",e.second}});
    std::ofstream(UserDir() / "portfolios.json") << j.dump(1);
}

// "file.tif|100; data name|10" -> hazard maps
inline std::vector<HazardMap> ParseHazards(const std::string & text)
{
    std::vector<HazardMap> v;
    for(const std::string & p : fhpar::SplitList(text,';'))
    {
        HazardMap h;
        size_t bar = p.find('|');
        h.data = fhpar::Trim(p.substr(0,bar));
        if(bar != std::string::npos) h.rp = std::atof(p.substr(bar + 1).c_str());
        h.label = fs::path(h.data).stem().string() + (h.rp > 0? " (" + Num(h.rp,0) + " y)" : std::string());
        v.push_back(h);
    }
    return v;
}

} // namespace fhport

#endif // FHPORTFOLIO_H
