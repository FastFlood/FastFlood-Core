#ifndef FHWEBSERVICES_H
#define FHWEBSERVICES_H

/*
 * Web map and feature services: OGC WMS, WMTS and WFS, OGC API Features, and ArcGIS REST (MapServer, ImageServer,
 * FeatureServer and the services directory). Requests are made with libcurl (GDAL may be built without network
 * support); the answers are read with the XML parser of GDAL and nlohmann json, features are downloaded as GeoJSON
 * (in pages) and written to a GeoPackage with GDALVectorTranslate.
 *
 *  - FHDiscoverService(url): the layers of a service, each as
 *      - "tiles": an image layer for the map, as a tile address that AddTileLayer draws ({z}/{x}/{y}, or
 *        {bbox-epsg-3857} for services that draw an image of any area: WMS GetMap, ArcGIS export)
 *      - "features": vector features, downloaded for an area with FHDownloadFeatures (WFS, OGC API Features, ArcGIS
 *        layers of a FeatureServer or MapServer)
 *      - "service": another service or folder (ArcGIS services directory), to discover in turn
 *    The kind of service follows from the address (…/MapServer, …/FeatureServer/0, SERVICE=WMS, WMTSCapabilities.xml,
 *    …/collections) or, when it does not show, from the answer. A path of a local file with capabilities also works.
 *  - the parsers of the answers are separate functions (FHParseWMS, FHParseWMTS, FHParseWFS, FHParseArcGIS), so they can
 *    be tested without a network
 */

#include <string>
#include <vector>
#include <map>
#include <cstdio>
#include <ogr_spatialref.h>
#include <cstring>
#include <algorithm>
#include <cctype>
#include <fstream>
#include <sstream>
#include <curl/curl.h>
#include "../util/platform/fhcurltls.h"
#include <cpl_minixml.h>
#include <cpl_string.h>
#include <gdal.h>
#include <gdal_utils.h>
#include <nlohmann/json.hpp>
#include "../geospatial/shape/boundingbox.h"

// a layer of a service
struct FHServiceLayer
{
    std::string kind;       // tiles, features or service
    std::string title;
    std::string name;       // the identifier in the service
    std::string url;        // tiles: the tile address; features: the GDAL source (WFS:..., OAPIF:..., an ArcGIS query); service: its address
    std::string info;       // what the service says about it (abstract, type)
    std::string crs;        // the coordinate system the image is requested in ("EPSG:3857", or the system of the service,
                            // then the address is "fhservice:..." and the tiles are reprojected, fhservicetiles.h)
};

// --- small helpers ------------------------------------------------------------------------------------------------------

inline std::string FHLower(std::string s)
{
    std::transform(s.begin(),s.end(),s.begin(),[](unsigned char c){ return (char)(std::tolower(c)); });
    return s;
}

// the address without its query and with no / at the end
inline std::string FHServiceBase(const std::string & url)
{
    std::string b = url.substr(0,url.find('?'));
    while(!b.empty() && b.back() == '/') b.pop_back();
    return b;
}

// the address with a parameter added (or replaced when it is there, any case)
inline std::string FHUrlParam(const std::string & url, const std::string & key, const std::string & value)
{
    std::string base = url.substr(0,url.find('?'));
    std::string query = url.find('?') != std::string::npos? url.substr(url.find('?') + 1) : std::string();
    std::vector<std::string> keep;
    std::stringstream ss(query);
    std::string part;
    while(std::getline(ss,part,'&'))
    {
        if(part.empty()) continue;
        std::string k = FHLower(part.substr(0,part.find('=')));
        if(k != FHLower(key)) keep.push_back(part);
    }
    keep.push_back(key + "=" + value);
    std::string out = base + "?";
    for(size_t i = 0; i < keep.size(); i++) out += (i > 0? "&" : "") + keep[i];
    return out;
}

inline size_t FHServiceCurlWrite(char * ptr, size_t size, size_t n, void * user)
{
    std::string * s = (std::string *)(user);
    if(s->size() > (size_t)(400) * 1024 * 1024) return 0;      //(at most 400 MB)
    s->append(ptr,size * n);
    return size * n;
}

// a GET with libcurl; false with an error (also for an http error status)
inline bool FHHttpGet(const std::string & url, std::string & out, std::string & err)
{
    CURL * c = curl_easy_init();
    if(c == nullptr)
    {
        err = "No http client";
        return false;
    }
    out.clear();
    curl_easy_setopt(c,CURLOPT_URL,url.c_str());
    curl_easy_setopt(c,CURLOPT_FOLLOWLOCATION,1L);
    curl_easy_setopt(c,CURLOPT_WRITEFUNCTION,FHServiceCurlWrite);
    curl_easy_setopt(c,CURLOPT_WRITEDATA,&out);
    curl_easy_setopt(c,CURLOPT_TIMEOUT,120L);
    curl_easy_setopt(c,CURLOPT_CONNECTTIMEOUT,20L);
    curl_easy_setopt(c,CURLOPT_USERAGENT,"FastHazard");
    curl_easy_setopt(c,CURLOPT_ACCEPT_ENCODING,"");
    FHCurlTls(c);
    CURLcode rc = curl_easy_perform(c);
    if(FHCurlIsCertificateError(rc))
    {
        //(public map data: when this computer can not check the certificate, the request is repeated without the check,
        //as the other downloads of map data do)
        out.clear();
        curl_easy_setopt(c,CURLOPT_SSL_VERIFYPEER,0L);
        curl_easy_setopt(c,CURLOPT_SSL_VERIFYHOST,0L);
        rc = curl_easy_perform(c);
    }
    long status = 0;
    curl_easy_getinfo(c,CURLINFO_RESPONSE_CODE,&status);
    curl_easy_cleanup(c);
    if(rc != CURLE_OK)
    {
        err = std::string("No answer from ") + url + ": " + curl_easy_strerror(rc);
        return false;
    }
    if(status >= 400)
    {
        err = "The server answered " + std::to_string(status) + " for " + url + (out.empty()? std::string() : ": " + out.substr(0,200));
        return false;
    }
    return true;
}

// the text at an address (http, https) or of a local file; empty with an error when it fails
inline std::string FHFetchText(const std::string & url, std::string & err)
{
    if(url.rfind("http://",0) != 0 && url.rfind("https://",0) != 0)
    {
        std::ifstream f(url,std::ios::binary);
        if(!f.good())
        {
            err = "Not an address and not a file: " + url;
            return "";
        }
        std::stringstream b;
        b << f.rdbuf();
        return b.str();
    }
    std::string out;
    if(!FHHttpGet(url,out,err))
    {
        return "";
    }
    return out;
}

// the text of a child element (namespaces and case are ignored: "Title" matches "ows:Title")
inline std::string FHXmlText(const CPLXMLNode * n, const char * child)
{
    for(const CPLXMLNode * c = n? n->psChild : nullptr; c != nullptr; c = c->psNext)
    {
        if(c->eType != CXT_Element) continue;
        const char * nm = std::strchr(c->pszValue,':')? std::strchr(c->pszValue,':') + 1 : c->pszValue;
        if(EQUAL(nm,child))
        {
            for(const CPLXMLNode * t = c->psChild; t != nullptr; t = t->psNext)
            {
                if(t->eType == CXT_Text) return t->pszValue;
            }
            return "";
        }
    }
    return "";
}

// the child elements with a name (namespaces ignored)
inline std::vector<const CPLXMLNode *> FHXmlChildren(const CPLXMLNode * n, const char * child)
{
    std::vector<const CPLXMLNode *> r;
    for(const CPLXMLNode * c = n? n->psChild : nullptr; c != nullptr; c = c->psNext)
    {
        if(c->eType != CXT_Element) continue;
        const char * nm = std::strchr(c->pszValue,':')? std::strchr(c->pszValue,':') + 1 : c->pszValue;
        if(EQUAL(nm,child)) r.push_back(c);
    }
    return r;
}

// the first element with a name anywhere below (namespaces ignored)
inline const CPLXMLNode * FHXmlFind(const CPLXMLNode * n, const char * name)
{
    for(const CPLXMLNode * c = n; c != nullptr; c = c->psNext)
    {
        if(c->eType == CXT_Element)
        {
            const char * nm = std::strchr(c->pszValue,':')? std::strchr(c->pszValue,':') + 1 : c->pszValue;
            if(EQUAL(nm,name)) return c;
            const CPLXMLNode * f = FHXmlFind(c->psChild,name);
            if(f != nullptr) return f;
        }
    }
    return nullptr;
}

// an attribute of an element ("" when it has none)
inline std::string FHXmlAttr(const CPLXMLNode * n, const char * attr)
{
    for(const CPLXMLNode * c = n? n->psChild : nullptr; c != nullptr; c = c->psNext)
    {
        if(c->eType == CXT_Attribute && EQUAL(c->pszValue,attr) && c->psChild) return c->psChild->pszValue;
    }
    return "";
}

// --- coordinate systems of services -------------------------------------------------------------------------------------

// "urn:ogc:def:crs:EPSG::28992", "EPSG:28992", "http://www.opengis.net/def/crs/EPSG/0/28992" -> "EPSG:28992"
inline std::string FHServiceCrsName(const std::string & in)
{
    std::string s = in;
    while(!s.empty() && (s.back() == ' ' || s.back() == '\n')) s.pop_back();
    while(!s.empty() && (s.front() == ' ' || s.front() == '\n')) s.erase(s.begin());
    std::string low = FHLower(s);
    if(low == "crs:84" || low.find("crs84") != std::string::npos) return "CRS:84";
    size_t p = low.find("epsg");
    if(p != std::string::npos)
    {
        size_t e = s.find_last_not_of("0123456789");
        std::string code = e == std::string::npos? s : s.substr(e + 1);
        if(!code.empty()) return "EPSG:" + code;
    }
    return s;
}

inline bool FHIsMercator(const std::string & crs)
{
    return crs == "EPSG:3857" || crs == "EPSG:900913" || crs == "EPSG:102100" || crs == "EPSG:102113" || crs == "EPSG:3785";
}

// whether a system has latitude (northing) first in the official axis order (WMS 1.3, WMTS corners)
inline bool FHCrsLatitudeFirst(const std::string & crs)
{
    if(crs == "CRS:84") return false;
    OGRSpatialReference r;
    if(r.SetFromUserInput(crs.c_str()) != OGRERR_NONE) return false;
    return r.EPSGTreatsAsLatLong() || r.EPSGTreatsAsNorthingEasting();
}

// the meters of a unit of a system (degrees: at the equator)
inline double FHCrsMetersPerUnit(const std::string & crs)
{
    if(crs == "CRS:84") return 111319.49079327357;
    OGRSpatialReference r;
    if(r.SetFromUserInput(crs.c_str()) != OGRERR_NONE) return 1.0;
    if(r.IsGeographic()) return 111319.49079327357;
    double u = r.GetLinearUnits();
    return u > 0.0? u : 1.0;
}

// --- WMS ----------------------------------------------------------------------------------------------------------------

// the layers of WMS capabilities (every layer with a name; the GetMap address of the capabilities, else url)
inline bool FHParseWMS(const std::string & xml, const std::string & url, std::vector<FHServiceLayer> & out, std::string & err)
{
    CPLXMLNode * root = CPLParseXMLString(xml.c_str());
    if(root == nullptr)
    {
        err = "The answer is not XML";
        return false;
    }
    const CPLXMLNode * caps = FHXmlFind(root,"WMS_Capabilities");
    if(caps == nullptr) caps = FHXmlFind(root,"WMT_MS_Capabilities");
    if(caps == nullptr)
    {
        CPLDestroyXMLNode(root);
        err = "Not WMS capabilities";
        return false;
    }
    std::string version = FHXmlAttr(caps,"version");
    bool v13 = version.rfind("1.3",0) == 0;
    //(the address of GetMap)
    std::string getmap = FHServiceBase(url) + "?";
    if(const CPLXMLNode * gm = FHXmlFind(caps->psChild,"GetMap"))
    {
        if(const CPLXMLNode * res = FHXmlFind(gm->psChild,"OnlineResource"))
        {
            std::string href = FHXmlAttr(res,"xlink:href");
            if(!href.empty())
            {
                getmap = href;
                if(getmap.find('?') == std::string::npos) getmap += "?";
                else if(getmap.back() != '?' && getmap.back() != '&') getmap += "&";
            }
        }
    }
    //(the image formats: png when there is, it has transparency)
    std::string format = "image/png";
    const CPLXMLNode * capab = FHXmlFind(caps->psChild,"Capability");
    //(the layers with the coordinate systems they offer, which the layers below inherit)
    std::vector<std::pair<const CPLXMLNode *,std::vector<std::string>>> stack;
    if(capab) for(const CPLXMLNode * l : FHXmlChildren(capab,"Layer")) stack.push_back({l,{}});
    while(!stack.empty())
    {
        const CPLXMLNode * l = stack.back().first;
        std::vector<std::string> crs = stack.back().second;
        stack.pop_back();
        for(const char * tag : {"CRS","SRS"})
        {
            for(const CPLXMLNode * c : FHXmlChildren(l,tag))
            {
                for(const CPLXMLNode * t = c->psChild; t != nullptr; t = t->psNext)
                {
                    if(t->eType != CXT_Text) continue;
                    std::stringstream ss(t->pszValue);
                    std::string w;
                    while(ss >> w) crs.push_back(FHServiceCrsName(w));
                }
            }
        }
        std::vector<const CPLXMLNode *> subs = FHXmlChildren(l,"Layer");
        for(auto it = subs.rbegin(); it != subs.rend(); ++it) stack.push_back({*it,crs});
        std::string name = FHXmlText(l,"Name");
        if(name.empty()) continue;
        FHServiceLayer s;
        s.kind = "tiles";
        s.name = name;
        s.title = FHXmlText(l,"Title");
        if(s.title.empty()) s.title = name;
        s.info = FHXmlText(l,"Abstract");
        char * esc = CPLEscapeString(name.c_str(),-1,CPLES_URL);
        std::string ename = esc? esc : name;
        CPLFree(esc);
        bool mercator = crs.empty();
        for(const std::string & c : crs) if(FHIsMercator(c)) mercator = true;
        std::string base = getmap + "SERVICE=WMS&VERSION=" + (v13? std::string("1.3.0") : std::string("1.1.1")) + "&REQUEST=GetMap&LAYERS=" + ename + "&STYLES=&" + (v13? "CRS" : "SRS") + "=";
        if(mercator)
        {
            s.crs = "EPSG:3857";
            s.url = base + "EPSG:3857&BBOX={bbox-epsg-3857}&WIDTH=256&HEIGHT=256&FORMAT=" + format + "&TRANSPARENT=TRUE";
        }else
        {
            //(no web mercator: the images in a system of the service, reprojected to the tiles of the map; longitude and
            //latitude when it has them, else its first system)
            std::string pick;
            for(const std::string & c : crs) if(c == "CRS:84" && v13) pick = c;
            for(const std::string & c : crs) if(pick.empty() && c == "EPSG:4326") pick = c;
            for(const std::string & c : crs) if(pick.empty() && c.rfind("EPSG:",0) == 0) pick = c;
            if(pick.empty()) pick = crs.front();
            nlohmann::json spec = {{"kind","wms"},{"crs",pick == "CRS:84"? std::string("EPSG:4326") : pick},
                                   {"getmap",base + pick + "&BBOX={bbox}&WIDTH={width}&HEIGHT={height}&FORMAT=" + format + "&TRANSPARENT=TRUE"},
                                   {"axis_latlon",v13 && pick != "CRS:84" && FHCrsLatitudeFirst(pick)}};
            s.crs = pick == "CRS:84"? "EPSG:4326" : pick;
            s.url = "fhservice:" + spec.dump();
            s.info = "In " + s.crs + ", reprojected. " + s.info;
        }
        out.push_back(s);
    }
    CPLDestroyXMLNode(root);
    if(out.empty())
    {
        err = "The WMS has no layers with a name";
        return false;
    }
    return true;
}

// --- WMTS ---------------------------------------------------------------------------------------------------------------

// the layers of WMTS capabilities that have a tile matrix set in web mercator (EPSG:3857, GoogleMapsCompatible)
inline bool FHParseWMTS(const std::string & xml, const std::string & url, std::vector<FHServiceLayer> & out, std::string & err)
{
    CPLXMLNode * root = CPLParseXMLString(xml.c_str());
    if(root == nullptr)
    {
        err = "The answer is not XML";
        return false;
    }
    const CPLXMLNode * caps = FHXmlFind(root,"Capabilities");
    const CPLXMLNode * contents = caps? FHXmlFind(caps->psChild,"Contents") : nullptr;
    if(contents == nullptr)
    {
        CPLDestroyXMLNode(root);
        err = "Not WMTS capabilities";
        return false;
    }
    //(the tile matrix sets in web mercator, and the prefix of the names of their levels: "", "EPSG:3857:", ...)
    std::map<std::string,std::string> mercator;
    for(const CPLXMLNode * tms : FHXmlChildren(contents,"TileMatrixSet"))
    {
        std::string id = FHXmlText(tms,"Identifier");
        std::string crs = FHLower(FHXmlText(tms,"SupportedCRS"));
        std::string wk = FHLower(FHXmlText(tms,"WellKnownScaleSet"));
        bool merc = crs.find("3857") != std::string::npos || crs.find("900913") != std::string::npos || crs.find("102100") != std::string::npos ||
                    wk.find("googlemapscompatible") != std::string::npos;
        if(!merc) continue;
        std::string prefix;
        std::vector<const CPLXMLNode *> levels = FHXmlChildren(tms,"TileMatrix");
        if(!levels.empty())
        {
            std::string l0 = FHXmlText(levels[0],"Identifier");
            //(levels named with a prefix and their number, such as EPSG:3857:0)
            size_t k = l0.size();
            while(k > 0 && std::isdigit((unsigned char)(l0[k - 1]))) k--;
            prefix = l0.substr(0,k);
            if(l0.substr(k) != "0")
            {
                continue;     //(a set that does not start at the level of the whole world is not drawn as {z})
            }
        }
        mercator[id] = prefix;
    }
    //(the other tile matrix sets: their levels, for tiles made by reprojecting, fhservicetiles.h)
    std::map<std::string,nlohmann::json> other;
    for(const CPLXMLNode * tms : FHXmlChildren(contents,"TileMatrixSet"))
    {
        std::string id = FHXmlText(tms,"Identifier");
        if(mercator.count(id)) continue;
        std::string crs = FHServiceCrsName(FHXmlText(tms,"SupportedCRS"));
        if(crs == "CRS:84") crs = "EPSG:4326";
        if(crs.empty()) continue;
        bool latfirst = FHCrsLatitudeFirst(crs);
        nlohmann::json mats = nlohmann::json::array();
        for(const CPLXMLNode * m : FHXmlChildren(tms,"TileMatrix"))
        {
            std::stringstream tl(FHXmlText(m,"TopLeftCorner"));
            double a = 0.0, b = 0.0;
            tl >> a >> b;
            try
            {
                mats.push_back({{"id",FHXmlText(m,"Identifier")},{"scale",std::stod(FHXmlText(m,"ScaleDenominator"))},
                                {"x0",latfirst? b : a},{"y0",latfirst? a : b},
                                {"tw",std::stoi(FHXmlText(m,"TileWidth"))},{"th",std::stoi(FHXmlText(m,"TileHeight"))},
                                {"mw",std::stoi(FHXmlText(m,"MatrixWidth"))},{"mh",std::stoi(FHXmlText(m,"MatrixHeight"))}});
            }catch(...)
            {
            }
        }
        if(!mats.empty()) other[id] = {{"crs",crs},{"matrices",mats},{"mpu",FHCrsMetersPerUnit(crs)}};
    }
    std::string base = FHServiceBase(url);
    for(const CPLXMLNode * l : FHXmlChildren(contents,"Layer"))
    {
        std::string id = FHXmlText(l,"Identifier");
        std::string set, prefix, other_set;
        for(const CPLXMLNode * link : FHXmlChildren(l,"TileMatrixSetLink"))
        {
            std::string t = FHXmlText(link,"TileMatrixSet");
            if(mercator.count(t))
            {
                set = t;
                prefix = mercator[t];
                break;
            }
            if(other_set.empty() && other.count(t)) other_set = t;
        }
        bool reproject = set.empty() && !other_set.empty();
        if(reproject) set = other_set;
        if(id.empty() || set.empty()) continue;
        std::string style = "default";
        for(const CPLXMLNode * st : FHXmlChildren(l,"Style"))
        {
            if(FHLower(FHXmlAttr(st,"isDefault")) == "true" || style == "default") style = FHXmlText(st,"Identifier");
        }
        std::string format = FHXmlText(l,"Format");
        std::string tmpl;
        for(const CPLXMLNode * r : FHXmlChildren(l,"ResourceURL"))
        {
            if(FHLower(FHXmlAttr(r,"resourceType")) == "tile")
            {
                tmpl = FHXmlAttr(r,"template");
                std::string f = FHXmlAttr(r,"format");
                if(f.find("png") != std::string::npos) break;
            }
        }
        if(tmpl.empty())
        {
            //(key value pairs)
            tmpl = base + "?SERVICE=WMTS&REQUEST=GetTile&VERSION=1.0.0&LAYER=" + id + "&STYLE=" + style + "&TILEMATRIXSET=" + set +
                   "&TILEMATRIX={TileMatrix}&TILEROW={TileRow}&TILECOL={TileCol}&FORMAT=" + (format.empty()? std::string("image/png") : format);
        }
        auto rep = [&tmpl](const std::string & a, const std::string & b)
        {
            for(size_t p = tmpl.find(a); p != std::string::npos; p = tmpl.find(a,p + b.size())) tmpl.replace(p,a.size(),b);
        };
        rep("{TileMatrixSet}",set);
        rep("{Style}",style);
        rep("{style}",style);
        if(!reproject)
        {
            rep("{TileMatrix}",prefix + "{z}");
            rep("{TileRow}","{y}");
            rep("{TileCol}","{x}");
        }
        //(dimensions such as {Time}: the default of the layer)
        for(const CPLXMLNode * d : FHXmlChildren(l,"Dimension"))
        {
            rep("{" + FHXmlText(d,"Identifier") + "}",FHXmlText(d,"Default"));
        }
        FHServiceLayer s;
        s.kind = "tiles";
        s.name = id;
        s.title = FHXmlText(l,"Title");
        if(s.title.empty()) s.title = id;
        s.info = FHXmlText(l,"Abstract");
        if(reproject)
        {
            const nlohmann::json & o = other[set];
            nlohmann::json spec = {{"kind","wmts"},{"crs",o["crs"]},{"template",tmpl},{"matrices",o["matrices"]},{"mpu",o["mpu"]}};
            s.crs = o["crs"].get<std::string>();
            s.url = "fhservice:" + spec.dump();
            s.info = "In " + s.crs + ", reprojected. " + s.info;
        }else
        {
            s.crs = "EPSG:3857";
            s.url = tmpl;
        }
        out.push_back(s);
    }
    CPLDestroyXMLNode(root);
    if(out.empty())
    {
        err = "The WMTS has no layers with tile matrix sets that can be read";
        return false;
    }
    return true;
}

// --- WFS ----------------------------------------------------------------------------------------------------------------

inline bool FHParseWFS(const std::string & xml, const std::string & url, std::vector<FHServiceLayer> & out, std::string & err)
{
    CPLXMLNode * root = CPLParseXMLString(xml.c_str());
    const CPLXMLNode * list = root? FHXmlFind(root,"FeatureTypeList") : nullptr;
    if(list == nullptr)
    {
        if(root) CPLDestroyXMLNode(root);
        err = "Not WFS capabilities";
        return false;
    }
    for(const CPLXMLNode * ft : FHXmlChildren(list,"FeatureType"))
    {
        FHServiceLayer s;
        s.kind = "features";
        s.name = FHXmlText(ft,"Name");
        s.title = FHXmlText(ft,"Title");
        if(s.title.empty()) s.title = s.name;
        s.info = FHXmlText(ft,"Abstract");
        s.url = "WFS:" + FHServiceBase(url);
        if(!s.name.empty()) out.push_back(s);
    }
    CPLDestroyXMLNode(root);
    if(out.empty())
    {
        err = "The WFS has no feature types";
        return false;
    }
    return true;
}

// --- ArcGIS REST --------------------------------------------------------------------------------------------------------

// the layers of an ArcGIS REST answer (f=json) of the services directory, a folder, a MapServer, ImageServer or
// FeatureServer, or of one layer of these
inline bool FHParseArcGIS(const std::string & text, const std::string & url, std::vector<FHServiceLayer> & out, std::string & err)
{
    nlohmann::json j;
    try
    {
        j = nlohmann::json::parse(text);
    }catch(...)
    {
        err = "The answer is not JSON";
        return false;
    }
    if(j.contains("error"))
    {
        err = "ArcGIS: " + j["error"].value("message",std::string("error"));
        return false;
    }
    std::string base = FHServiceBase(url);
    std::string lb = FHLower(base);
    //(the services directory or a folder: its folders and services)
    if(j.contains("services") || j.contains("folders"))
    {
        //(the root of rest/services, to which the names of the services are relative)
        size_t p = lb.find("/rest/services");
        std::string root = p != std::string::npos? base.substr(0,p + 14) : base;
        for(const auto & f : j.value("folders",nlohmann::json::array()))
        {
            if(!f.is_string()) continue;
            out.push_back({"service",f.get<std::string>() + " (folder)",f.get<std::string>(),root + "/" + f.get<std::string>(),"folder"});
        }
        for(const auto & s : j.value("services",nlohmann::json::array()))
        {
            std::string name = s.value("name",std::string()), type = s.value("type",std::string());
            if(type != "MapServer" && type != "ImageServer" && type != "FeatureServer") continue;
            out.push_back({"service",name + " (" + type + ")",name,root + "/" + name + "/" + type,type});
        }
        if(out.empty()) err = "No map, image or feature services here";
        return !out.empty();
    }
    auto tiled = [&j]()
    {
        if(!j.contains("tileInfo") || !j["tileInfo"].is_object()) return false;
        const nlohmann::json & sr = j["tileInfo"].value("spatialReference",nlohmann::json::object());
        int wkid = sr.value("latestWkid",sr.value("wkid",0));
        return wkid == 3857 || wkid == 102100 || wkid == 102113 || wkid == 900913;
    };
    bool mapserver = lb.size() >= 10 && lb.compare(lb.size() - 10,10,"/mapserver") == 0;
    bool imageserver = lb.size() >= 12 && lb.compare(lb.size() - 12,12,"/imageserver") == 0;
    bool featureserver = lb.size() >= 14 && lb.compare(lb.size() - 14,14,"/featureserver") == 0;
    std::string title = j.value("documentInfo",nlohmann::json::object()).value("Title",std::string());
    if(title.empty()) title = j.value("mapName",j.value("name",std::string()));
    if(title.empty()) title = base.substr(base.find_last_of('/') + 1);
    if(mapserver || imageserver)
    {
        FHServiceLayer s;
        s.kind = "tiles";
        s.title = title + (imageserver? " (image)" : " (map)");
        s.name = title;
        s.info = j.value("serviceDescription",j.value("description",std::string()));
        if(tiled())
        {
            s.url = base + "/tile/{z}/{y}/{x}";
        }else if(imageserver)
        {
            s.url = base + "/exportImage?bbox={bbox-epsg-3857}&bboxSR=3857&imageSR=3857&size=256,256&format=png&transparent=true&f=image";
        }else
        {
            s.url = base + "/export?bbox={bbox-epsg-3857}&bboxSR=3857&imageSR=3857&size=256,256&format=png32&transparent=true&f=image";
        }
        out.push_back(s);
    }
    //(the layers of a MapServer or FeatureServer: features, and for a MapServer also the image of one layer)
    if(mapserver || featureserver)
    {
        for(const auto & l : j.value("layers",nlohmann::json::array()))
        {
            int id = l.value("id",-1);
            if(id < 0 || (l.contains("subLayerIds") && l["subLayerIds"].is_array() && !l["subLayerIds"].empty())) continue;
            std::string ln = l.value("name",std::string("layer ") + std::to_string(id));
            std::string gt = l.value("geometryType",std::string());
            out.push_back({"features",ln + (gt.empty()? std::string() : " (" + gt.substr(gt.find("Geometry") != std::string::npos? 12 : 0) + ")"),std::to_string(id),
                           base + "/" + std::to_string(id),"features of layer " + std::to_string(id)});
            if(mapserver && !tiled())
            {
                out.push_back({"tiles",ln + " (image)",std::to_string(id),base + "/export?bbox={bbox-epsg-3857}&bboxSR=3857&imageSR=3857&size=256,256&format=png32&transparent=true&f=image&layers=show:" + std::to_string(id),"image of layer " + std::to_string(id)});
            }
        }
    }
    //(one layer: …/FeatureServer/3 or …/MapServer/3)
    if(out.empty() && (j.contains("geometryType") || j.value("type",std::string()) == "Feature Layer"))
    {
        out.push_back({"features",j.value("name",title),std::to_string(j.value("id",0)),base,j.value("description",std::string())});
    }
    if(out.empty())
    {
        err = "No layers found in the ArcGIS answer";
        return false;
    }
    return true;
}

// --- discovery ----------------------------------------------------------------------------------------------------------

inline bool FHDiscoverService(const std::string & url_in, std::vector<FHServiceLayer> & out, std::string & err)
{
    std::string url = url_in;
    while(!url.empty() && (url.back() == ' ' || url.back() == '\n' || url.back() == '\r')) url.pop_back();
    while(!url.empty() && url.front() == ' ') url.erase(url.begin());
    std::string low = FHLower(url);
    bool local = low.rfind("http://",0) != 0 && low.rfind("https://",0) != 0;
    //ArcGIS REST
    if(low.find("/rest/services") != std::string::npos || low.find("/mapserver") != std::string::npos || low.find("/featureserver") != std::string::npos ||
       low.find("/imageserver") != std::string::npos)
    {
        std::string q = local? url : FHUrlParam(FHServiceBase(url),"f","json");
        std::string text = FHFetchText(q,err);
        return !text.empty() && FHParseArcGIS(text,url,out,err);
    }
    //OGC API Features (…/collections): GDAL reads it
    if(low.find("/collections") != std::string::npos || low.find("ogcapi") != std::string::npos)
    {
        std::string base = FHServiceBase(url);
        if(FHLower(base).find("/collections/") != std::string::npos)
        {
            out.push_back({"features",base.substr(base.find_last_of('/') + 1),base.substr(base.find_last_of('/') + 1),"OAPIF:" + base,"OGC API Features collection"});
            return true;
        }
        std::string text = FHFetchText(FHUrlParam(base,"f","json"),err);
        try
        {
            nlohmann::json j = nlohmann::json::parse(text);
            for(const auto & c : j.value("collections",nlohmann::json::array()))
            {
                std::string id = c.value("id",std::string());
                if(!id.empty()) out.push_back({"features",c.value("title",id),id,"OAPIF:" + base + "/" + id,c.value("description",std::string())});
            }
        }catch(...)
        {
            err = "Not an OGC API Features answer";
        }
        return !out.empty();
    }
    //OGC services: the kind from the address, else the root element of the answer
    std::string kind;
    if(low.find("service=wmts") != std::string::npos || low.find("wmtscapabilities") != std::string::npos || low.find("/wmts") != std::string::npos) kind = "WMTS";
    else if(low.find("service=wfs") != std::string::npos || low.find("/wfs") != std::string::npos) kind = "WFS";
    else if(low.find("service=wms") != std::string::npos || low.find("/wms") != std::string::npos) kind = "WMS";
    std::string q = url;
    if(!local && low.find("request=getcapabilities") == std::string::npos && low.find("capabilities.xml") == std::string::npos)
    {
        q = FHUrlParam(FHUrlParam(url,"SERVICE",kind.empty()? std::string("WMS") : kind),"REQUEST","GetCapabilities");
    }
    std::string text = FHFetchText(q,err);
    if(text.empty())
    {
        return false;
    }
    std::string head = FHLower(text.substr(0,4000));
    if(head.find("wms_capabilities") != std::string::npos || head.find("wmt_ms_capabilities") != std::string::npos) kind = "WMS";
    else if(head.find("wfs_capabilities") != std::string::npos) kind = "WFS";
    else if(head.find("<capabilities") != std::string::npos || head.find(":capabilities") != std::string::npos) kind = "WMTS";
    err.clear();
    if(kind == "WMTS") return FHParseWMTS(text,url,out,err);
    if(kind == "WFS") return FHParseWFS(text,url,out,err);
    return FHParseWMS(text,url,out,err);
}

// --- features -----------------------------------------------------------------------------------------------------------

// the features of a layer of a service in an area (longitude, latitude) written to a file (GeoPackage, in EPSG:4326);
// max: the most features that are read. The features are requested with libcurl as GeoJSON (in pages for ArcGIS and
// OGC API Features; GML when a WFS gives no GeoJSON) and converted with GDAL from a temporary file.
inline bool FHDownloadFeatures(const FHServiceLayer & l, const BoundingBox & area, const std::string & out_file, std::string & err, int max = 50000)
{
    using json = nlohmann::json;
    char bb[256];
    std::string src = l.url;
    std::string tmp = out_file + ".download";
    nlohmann::json all = {{"type","FeatureCollection"},{"features",json::array()}};
    std::string raw_other;          //(an answer that is not GeoJSON: GML of a WFS)
    auto add_features = [&](const std::string & text) -> int
    {
        json j = json::parse(text,nullptr,false);
        if(j.is_discarded() || !j.contains("features") || !j["features"].is_array()) return -1;
        int n = 0;
        for(auto & f : j["features"])
        {
            if((int)(all["features"].size()) >= max) break;
            all["features"].push_back(f);
            n++;
        }
        return n;
    };
    if(src.rfind("WFS:",0) == 0)
    {
        std::string base = src.substr(4);
        //(WFS 2.0 with the bbox in EPSG:4326 as latitude, longitude)
        std::snprintf(bb,sizeof(bb),"%.8f,%.8f,%.8f,%.8f,urn:ogc:def:crs:EPSG::4326",area.GetMinY(),area.GetMinX(),area.GetMaxY(),area.GetMaxX());
        std::string url = base + "?SERVICE=WFS&VERSION=2.0.0&REQUEST=GetFeature&TYPENAMES=" + l.name + "&COUNT=" + std::to_string(max) +
                          "&OUTPUTFORMAT=application/json&SRSNAME=urn:ogc:def:crs:EPSG::4326&BBOX=" + bb;
        std::string text;
        if(!FHHttpGet(url,text,err)) return false;
        if(add_features(text) < 0)
        {
            //(no GeoJSON: GML, which GDAL reads)
            std::string url2 = base + "?SERVICE=WFS&VERSION=2.0.0&REQUEST=GetFeature&TYPENAMES=" + l.name + "&COUNT=" + std::to_string(max) + "&BBOX=" + bb;
            if(!FHHttpGet(url2,raw_other,err)) return false;
        }
    }else if(src.rfind("OAPIF:",0) == 0)
    {
        std::snprintf(bb,sizeof(bb),"%.8f,%.8f,%.8f,%.8f",area.GetMinX(),area.GetMinY(),area.GetMaxX(),area.GetMaxY());
        std::string url = src.substr(6) + "/items?bbox=" + bb + "&limit=" + std::to_string(std::min(max,1000)) + "&f=json";
        for(int page = 0; page < 200 && !url.empty() && (int)(all["features"].size()) < max; page++)
        {
            std::string text;
            if(!FHHttpGet(url,text,err)) return false;
            if(add_features(text) <= 0) break;
            //(the next page)
            std::string next;
            json j = json::parse(text,nullptr,false);
            for(const auto & lk : j.value("links",json::array()))
            {
                if(lk.value("rel",std::string()) == "next") next = lk.value("href",std::string());
            }
            url = next;
        }
    }else
    {
        //an ArcGIS layer: its query in pages
        std::snprintf(bb,sizeof(bb),"%.8f,%.8f,%.8f,%.8f",area.GetMinX(),area.GetMinY(),area.GetMaxX(),area.GetMaxY());
        for(int offset = 0; offset < max;)
        {
            std::string url = src + "/query?where=1%3D1&outFields=*&outSR=4326&f=geojson&returnGeometry=true&geometryType=esriGeometryEnvelope&inSR=4326"
                                    "&spatialRel=esriSpatialRelIntersects&geometry=" + std::string(bb) + "&resultOffset=" + std::to_string(offset) +
                                    "&resultRecordCount=" + std::to_string(std::min(1000,max - offset));
            std::string text;
            if(!FHHttpGet(url,text,err)) return false;
            int n = add_features(text);
            if(n < 0)
            {
                json j = json::parse(text,nullptr,false);
                err = !j.is_discarded() && j.contains("error")? "ArcGIS: " + j["error"].value("message",std::string("error")) : "The service gave no GeoJSON";
                return false;
            }
            if(n == 0) break;
            offset += n;
            json j = json::parse(text,nullptr,false);
            //(more pages only when the service says the limit was reached)
            bool more = !j.is_discarded() && (j.value("exceededTransferLimit",false) || (j.contains("properties") && j["properties"].value("exceededTransferLimit",false)));
            if(!more) break;
        }
    }
    //the downloaded features to a temporary file, and from there to the GeoPackage
    std::string tmpfile = tmp + (raw_other.empty()? ".geojson" : ".gml");
    {
        std::ofstream o(tmpfile,std::ios::binary);
        if(!o.good())
        {
            err = "Could not write " + tmpfile;
            return false;
        }
        if(raw_other.empty()) o << all.dump();
        else o << raw_other;
    }
    if(raw_other.empty() && all["features"].empty())
    {
        std::remove(tmpfile.c_str());
        err = "No features in the area in view";
        return false;
    }
    std::vector<std::string> args = {"-f","GPKG","-t_srs","EPSG:4326","-nln",l.name.empty()? std::string("features") : l.name,"-overwrite","-nlt","PROMOTE_TO_MULTI"};
    std::vector<char *> argv;
    for(std::string & s : args) argv.push_back(s.data());
    argv.push_back(nullptr);
    GDALDatasetH in = GDALOpenEx(tmpfile.c_str(),GDAL_OF_VECTOR | GDAL_OF_READONLY,nullptr,nullptr,nullptr);
    if(in == nullptr)
    {
        std::remove(tmpfile.c_str());
        err = std::string("Could not read the features: ") + CPLGetLastErrorMsg();
        return false;
    }
    GDALVectorTranslateOptions * o = GDALVectorTranslateOptionsNew(argv.data(),nullptr);
    int usage = 0;
    GDALDatasetH r = o? GDALVectorTranslate(out_file.c_str(),nullptr,1,&in,o,&usage) : nullptr;
    if(o) GDALVectorTranslateOptionsFree(o);
    GDALClose(in);
    std::remove(tmpfile.c_str());
    if(r == nullptr)
    {
        err = std::string("The features could not be written: ") + CPLGetLastErrorMsg();
        return false;
    }
    GDALClose(r);
    return true;
}

#endif // FHWEBSERVICES_H
