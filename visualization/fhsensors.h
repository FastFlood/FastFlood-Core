#ifndef FHSENSORS_H
#define FHSENSORS_H

/*
 * Live sensors: the latest measurements of stations in an area, and the series of a station, from
 *  - any OGC SensorThings API (Things at Locations with Datastreams of Observations; for example the hydrometry of
 *    BRGM, the water data of USGS, the groundwater of BGS, air quality of Fraunhofer)
 *  - the flood monitoring API of the Environment Agency (England): river levels, flows, tides, rainfall
 *  - PEGELONLINE (the waterways of Germany): water levels and discharges
 *  - USGS Water Data (the United States): water levels and discharges (the OGC API of api.waterdata.usgs.gov)
 * The stations become a vector layer (points with the station, the quantity, the value, the unit, the time and the
 * state against a threshold); the Live sensors window refreshes them now and then.
 */

#include <string>
#include <vector>
#include <map>
#include <ctime>
#include <sstream>
#include <algorithm>
#include "fhopendata.h"
#include "fhparallel.h"

namespace fhsens
{

using json = nlohmann::json;

struct Provider
{
    std::string id, title, kind, url, note;   // kind: sensorthings, ea, pegelonline, usgs
};

inline std::vector<Provider> & Providers()
{
    static std::vector<Provider> p = {
        {"ea","Environment Agency (England): flood monitoring","ea","https://environment.data.gov.uk/flood-monitoring","River levels, flows, tides and rainfall every 15 minutes (Open Government Licence)."},
        {"pegelonline","PEGELONLINE (Germany, federal waterways)","pegelonline","https://www.pegelonline.wsv.de/webservices/rest-api/v2","Water levels and discharges of the waterways (WSV, DL-DE->Zero-2.0)."},
        {"usgs","USGS Water Data (United States)","usgs","https://api.waterdata.usgs.gov/ogcapi/v0","Gage height (00065) and discharge (00060), the latest values (public domain)."},
        {"brgm-hydrometry","BRGM surface water (France), SensorThings","sensorthings","https://sta4hydrometry.brgm-rec.fr/FROST-Server/v1.1","Hydrometry through the OGC SensorThings API."},
        {"usgs-sta","USGS (SensorThings)","sensorthings","https://labs.waterdata.usgs.gov/sta/v1.1","Surface, atmospheric and groundwater data through the OGC SensorThings API."},
        {"bgs-groundwater","British Geological Survey groundwater, SensorThings","sensorthings","https://sensors.bgs.ac.uk/FROST-Server/v1.1","Groundwater levels."},
        {"fraunhofer-airquality","Air quality in Europe (Fraunhofer), SensorThings","sensorthings","https://airquality-frost.k8s.ilt-dmz.iosb.fraunhofer.de/v1.1","Air quality of the European Environment Agency stations."},
    };
    return p;
}

inline const Provider * FindProvider(const std::string & id)
{
    for(const Provider & p : Providers()) if(p.id == id || p.url == id || p.title == id) return &p;
    return nullptr;
}

struct Reading
{
    std::string station_id, station, quantity, unit, time, provider, series;   // series: how to ask for the series of it
    double lon = 0, lat = 0, value = std::numeric_limits<double>::quiet_NaN();
    double high = std::numeric_limits<double>::quiet_NaN();                    // a threshold (typical high) when known
};

inline double Num(const json & j)
{
    if(j.is_number()) return j.get<double>();
    if(j.is_string()) { char * e = nullptr; std::string s = j.get<std::string>(); double v = std::strtod(s.c_str(),&e); if(e != s.c_str()) return v; }
    return std::numeric_limits<double>::quiet_NaN();
}

inline std::string Str(const json & j, const char * k)
{
    if(!j.is_object() || !j.contains(k)) return "";
    const json & v = j[k];
    if(v.is_string()) return v.get<std::string>();
    if(v.is_number()) return v.dump();
    if(v.is_array() && !v.empty() && v[0].is_string()) return v[0].get<std::string>();
    return "";
}

inline std::string Wkt(const BoundingBox & b)
{
    char t[400];
    std::snprintf(t,sizeof(t),"POLYGON((%.6f %.6f, %.6f %.6f, %.6f %.6f, %.6f %.6f, %.6f %.6f))",b.GetMinX(),b.GetMinY(),b.GetMaxX(),b.GetMinY(),b.GetMaxX(),b.GetMaxY(),b.GetMinX(),b.GetMaxY(),b.GetMinX(),b.GetMinY());
    return t;
}

// --- the providers -----------------------------------------------------------------------------------------------------

inline void ParseSensorThings(const json & j, const Provider & p, const std::string & filter, std::vector<Reading> & out);

inline std::vector<Reading> SensorThings(const Provider & p, const BoundingBox & area, const std::string & filter, int max, std::string & err)
{
    std::vector<Reading> out;
    std::string url = p.url + "/Locations?$top=200&$filter=" + fhod::UrlEncode("st_intersects(location,geography'" + Wkt(area) + "')") +
                      "&$expand=" + fhod::UrlEncode("Things($expand=Datastreams($expand=ObservedProperty,Observations($orderby=phenomenonTime desc;$top=1)))");
    for(int page = 0; page < 20 && !url.empty() && (int)(out.size()) < max; page++)
    {
        json j;
        if(!fhod::GetJson(url,j,err)) break;
        ParseSensorThings(j,p,filter,out);
        url = j.value("@iot.nextLink","");
    }
    return out;
}

// the readings of a page of Locations (with their Things, Datastreams and latest Observations) of a SensorThings API
inline void ParseSensorThings(const json & j, const Provider & p, const std::string & filter, std::vector<Reading> & out)
{
    {
        for(const auto & loc : j.value("value",json::array()))
        {
            double lon = std::nan(""), lat = std::nan("");
            const json & g = loc.value("location",json::object());
            const json & geo = g.contains("geometry")? g["geometry"] : g;
            if(geo.value("type","") == "Point" && geo["coordinates"].size() >= 2) { lon = Num(geo["coordinates"][0]); lat = Num(geo["coordinates"][1]); }
            for(const auto & th : loc.value("Things",json::array()))
            {
                for(const auto & ds : th.value("Datastreams",json::array()))
                {
                    Reading r;
                    r.provider = p.id;
                    r.station_id = th.contains("@iot.id")? th["@iot.id"].dump() : "";
                    r.station = th.value("name","");
                    r.quantity = ds.contains("ObservedProperty")? ds["ObservedProperty"].value("name",ds.value("name","")) : ds.value("name","");
                    if(!filter.empty() && fhod::Lower(r.quantity + " " + ds.value("name","")).find(fhod::Lower(filter)) == std::string::npos) continue;
                    const json & uom = ds.value("unitOfMeasurement",json::object());
                    r.unit = uom.value("symbol",uom.value("name",""));
                    r.lon = lon; r.lat = lat;
                    const json & obs = ds.value("Observations",json::array());
                    if(!obs.empty()) { r.value = Num(obs[0].value("result",json())); r.time = Str(obs[0],"phenomenonTime"); }
                    r.series = p.url + "/Datastreams(" + (ds.contains("@iot.id")? ds["@iot.id"].dump() : std::string("0")) + ")";
                    out.push_back(r);
                }
            }
        }
    }
}

// the readings of the Environment Agency: the measures (with their latest reading) and the stations (places, typical
// high levels)
inline std::vector<Reading> ParseEA(const json & j, const json & st, const Provider & p, const std::string & filter)
{
    std::vector<Reading> out;
    std::map<std::string,std::pair<double,double>> where;
    std::map<std::string,std::string> label;
    std::map<std::string,double> high;
    for(const auto & s : st.value("items",json::array()))
    {
        std::string ref = Str(s,"stationReference");
        where[ref] = {Num(s.value("long",json())),Num(s.value("lat",json()))};
        label[ref] = Str(s,"label");
        if(s.contains("stageScale") && s["stageScale"].is_object()) high[ref] = Num(s["stageScale"].value("typicalRangeHigh",json()));
    }
    for(const auto & m : j.value("items",json::array()))
    {
        Reading r;
        r.provider = p.id;
        r.station_id = Str(m,"stationReference");
        r.station = label.count(r.station_id)? label[r.station_id] : Str(m,"label");
        r.quantity = Str(m,"parameterName") + (Str(m,"qualifier").empty()? std::string() : " (" + Str(m,"qualifier") + ")");
        if(!filter.empty() && fhod::Lower(r.quantity).find(fhod::Lower(filter)) == std::string::npos) continue;
        r.unit = Str(m,"unitName");
        if(m.contains("latestReading") && m["latestReading"].is_object()) { r.value = Num(m["latestReading"].value("value",json())); r.time = Str(m["latestReading"],"dateTime"); }
        r.lon = std::nan(""); r.lat = std::nan("");
        if(where.count(r.station_id)) { r.lon = where[r.station_id].first; r.lat = where[r.station_id].second; }
        if(high.count(r.station_id) && Str(m,"parameter") == "level") r.high = high[r.station_id];
        r.series = Str(m,"@id");
        if(std::isfinite(r.lon)) out.push_back(r);
    }
    return out;
}

inline std::vector<Reading> EnvironmentAgency(const Provider & p, const BoundingBox & area, const std::string & filter, int max, std::string & err)
{
    double lat = 0.5 * (area.GetMinY() + area.GetMaxY()), lon = 0.5 * (area.GetMinX() + area.GetMaxX());
    double dist = std::max(1.0,0.5 * std::hypot((area.GetMaxX() - area.GetMinX()) * 111.0 * std::cos(lat * 3.14159265 / 180.0),(area.GetMaxY() - area.GetMinY()) * 111.0));
    char q[256];
    std::snprintf(q,sizeof(q),"/id/measures?lat=%.5f&long=%.5f&dist=%.1f&_limit=%d",lat,lon,dist,std::max(10,max));
    json j;
    if(!fhod::GetJson(p.url + q,j,err)) return {};
    std::snprintf(q,sizeof(q),"/id/stations?lat=%.5f&long=%.5f&dist=%.1f&_limit=2000&_view=full",lat,lon,dist);
    json st = json::object();
    std::string e2;
    fhod::GetJson(p.url + q,st,e2);
    return ParseEA(j,st,p,filter);
}

// the stations of PEGELONLINE in an area, with their current measurements
inline std::vector<Reading> ParsePegel(const json & j, const Provider & p, const BoundingBox & area, const std::string & filter)
{
    std::vector<Reading> out;
    for(const auto & s : j)
    {
        double lon = Num(s.value("longitude",json())), lat = Num(s.value("latitude",json()));
        if(!std::isfinite(lon) || lon < area.GetMinX() || lon > area.GetMaxX() || lat < area.GetMinY() || lat > area.GetMaxY()) continue;
        for(const auto & ts : s.value("timeseries",json::array()))
        {
            Reading r;
            r.provider = p.id;
            r.station_id = Str(s,"uuid");
            r.station = Str(s,"longname") + (s.contains("water")? " (" + Str(s["water"],"longname") + ")" : std::string());
            r.quantity = Str(ts,"longname");
            if(!filter.empty() && fhod::Lower(r.quantity + " " + Str(ts,"shortname")).find(fhod::Lower(filter)) == std::string::npos) continue;
            r.unit = Str(ts,"unit");
            r.lon = lon; r.lat = lat;
            if(ts.contains("currentMeasurement")) { r.value = Num(ts["currentMeasurement"].value("value",json())); r.time = Str(ts["currentMeasurement"],"timestamp"); }
            r.series = p.url + "/stations/" + r.station_id + "/" + Str(ts,"shortname");
            out.push_back(r);
        }
    }
    return out;
}

inline std::vector<Reading> Pegelonline(const Provider & p, const BoundingBox & area, const std::string & filter, std::string & err)
{
    json j;
    if(!fhod::GetJson(p.url + "/stations.json?includeTimeseries=true&includeCurrentMeasurement=true",j,err)) return {};
    return ParsePegel(j,p,area,filter);
}

// the latest values of USGS (features of the collection latest-continuous) of one parameter code
inline std::vector<Reading> ParseUsgs(const json & j, const Provider & p, const std::string & code)
{
    std::vector<Reading> out;
    for(const auto & f : j.value("features",json::array()))
    {
        const json & pr = f.value("properties",json::object());
        Reading r;
        r.provider = p.id;
        r.station_id = Str(pr,"monitoring_location_id");
        r.station = r.station_id;
        r.quantity = code == "00065"? "Gage height" : (code == "00060"? "Discharge" : "parameter " + code);
        r.unit = Str(pr,"unit_of_measure");
        r.value = Num(pr.value("value",json()));
        r.time = Str(pr,"time");
        r.lon = std::nan(""); r.lat = std::nan("");
        const json & g = f.value("geometry",json::object());
        if(g.value("type","") == "Point" && g.contains("coordinates") && g["coordinates"].size() >= 2) { r.lon = Num(g["coordinates"][0]); r.lat = Num(g["coordinates"][1]); }
        r.series = p.url + "/collections/continuous/items?f=json&monitoring_location_id=" + r.station_id + "&parameter_code=" + code;
        if(std::isfinite(r.lon)) out.push_back(r);
    }
    return out;
}

inline std::vector<Reading> Usgs(const Provider & p, const BoundingBox & area, const std::string & filter, int max, std::string & err)
{
    std::vector<Reading> out;
    char bb[200];
    std::snprintf(bb,sizeof(bb),"%.5f,%.5f,%.5f,%.5f",area.GetMinX(),area.GetMinY(),area.GetMaxX(),area.GetMaxY());
    std::string codes = filter.empty()? std::string("00065,00060") : filter;
    for(const std::string & code : fhpar::SplitList(codes))
    {
        std::string url = p.url + "/collections/latest-continuous/items?f=json&limit=" + std::to_string(std::max(10,max)) + "&bbox=" + bb + "&parameter_code=" + code;
        json j;
        if(!fhod::GetJson(url,j,err)) continue;
        for(Reading & r : ParseUsgs(j,p,code)) out.push_back(r);
    }
    if(!out.empty()) err.clear();
    return out;
}

// the latest readings of the stations of a provider in an area (longitude and latitude); filter: a part of the name of
// the quantity (or the parameter codes of USGS)
inline std::vector<Reading> Latest(const std::string & provider, const BoundingBox & area, const std::string & filter, int max, std::string & err)
{
    const Provider * p = FindProvider(provider);
    Provider custom;
    if(p == nullptr)
    {
        if(provider.rfind("http",0) != 0) { err = "Unknown provider " + provider + " (or give the address of a SensorThings API)"; return {}; }
        custom = {provider,provider,"sensorthings",provider,""};
        p = &custom;
    }
    if(p->kind == "ea") return EnvironmentAgency(*p,area,filter,max,err);
    if(p->kind == "pegelonline") return Pegelonline(*p,area,filter,err);
    if(p->kind == "usgs") return Usgs(*p,area,filter,max,err);
    return SensorThings(*p,area,filter,max,err);
}

// the series of a reading (time, value), over the last days
inline std::vector<std::pair<std::string,double>> Series(const Reading & r, int days, std::string & err)
{
    std::vector<std::pair<std::string,double>> out;
    const Provider * p = FindProvider(r.provider);
    std::string kind = p? p->kind : "sensorthings";
    std::time_t since = std::time(nullptr) - (std::time_t)(days) * 86400;
    std::string iso = fhod::DateOf(since,"%Y-%m-%dT%H:%M:%SZ");
    json j;
    if(kind == "ea")
    {
        if(!fhod::GetJson(r.series + "/readings?_sorted&_limit=10000&since=" + iso,j,err)) return out;
        for(const auto & x : j.value("items",json::array())) out.push_back({Str(x,"dateTime"),Num(x.value("value",json()))});
        std::reverse(out.begin(),out.end());
    }else if(kind == "pegelonline")
    {
        if(!fhod::GetJson(r.series + "/measurements.json?start=P" + std::to_string(days) + "D",j,err)) return out;
        for(const auto & x : j) out.push_back({Str(x,"timestamp"),Num(x.value("value",json()))});
    }else if(kind == "usgs")
    {
        if(!fhod::GetJson(r.series + "&limit=10000&datetime=" + iso + "/..",j,err)) return out;
        for(const auto & f : j.value("features",json::array())) out.push_back({Str(f["properties"],"time"),Num(f["properties"].value("value",json()))});
        std::sort(out.begin(),out.end());
    }else
    {
        std::string url = r.series + "/Observations?$orderby=phenomenonTime%20asc&$top=1000&$filter=" + fhod::UrlEncode("phenomenonTime ge " + iso);
        for(int page = 0; page < 20 && !url.empty(); page++)
        {
            if(!fhod::GetJson(url,j,err)) break;
            for(const auto & x : j.value("value",json::array())) out.push_back({Str(x,"phenomenonTime"),Num(x.value("result",json()))});
            url = j.value("@iot.nextLink","");
        }
    }
    return out;
}

} // namespace fhsens

#endif // FHSENSORS_H
