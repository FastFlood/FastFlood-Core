#ifndef FHOPENDATA_H
#define FHOPENDATA_H

/*
 * Open data on the web, in scripts and in the Open data window (ui/fhopendata.cpp):
 *  - STAC catalogs (SpatioTemporal Asset Catalogs: Sentinel, Landsat, DEMs, ...): Microsoft Planetary Computer (no
 *    account: access tokens are fetched automatically), Earth Search on AWS, Copernicus Data Space (searching is open,
 *    downloads need a free account: the variables FH_CDSE_USER and FH_CDSE_PASSWORD, or CdseLogin), USGS Landsat and any
 *    STAC API you add. Search by collection, area, dates and cloud cover; assets that are cloud optimized geotiffs are
 *    read for the area only, others are downloaded.
 *  - the Registry of Open Data on AWS (the datasets of github.com/awslabs/open-data-registry, read once and kept),
 *    browsing of public S3 buckets (also buckets you add) and loading or downloading their files
 *  - forecasts: ECMWF open data (IFS and AIFS: the copies on Azure and AWS, and data.ecmwf.int) and NOAA GFS (AWS): only
 *    the fields that are asked for are downloaded (byte ranges of the index files), cut to an area
 * All downloads go through libcurl (the GDAL of some builds has no network support).
 */

#include <string>
#include <vector>
#include <map>
#include <set>
#include <mutex>
#include <ctime>
#include <chrono>
#include <fstream>
#include <sstream>
#include <filesystem>
#include <functional>
#include <curl/curl.h>
#include <nlohmann/json.hpp>
#include <gdal_priv.h>
#include <gdal_utils.h>
#include <cpl_string.h>
#include <cpl_vsi.h>
#include "../util/platform/fhcurltls.h"
#include "fhunicode.h"
#include "../geospatial/shape/boundingbox.h"
#include "../geospatial/map/map.h"
#include "../web/cogtif/cogtif.h"
#include "../common/registry/datacatalog.h"

namespace fhod
{

namespace fs = std::filesystem;
using json = nlohmann::json;

// --- http ------------------------------------------------------------------------------------------------------------

inline size_t WriteString(char * p, size_t s, size_t n, void * d) { ((std::string *)(d))->append(p,s * n); return s * n; }
inline size_t WriteFile(char * p, size_t s, size_t n, void * d) { return std::fwrite(p,s,n,(FILE *)(d)) * s; }
// a file opened for writing by its UTF-8 name (Windows: wide characters, so any name works)
inline FILE * OpenWrite(const std::string & file)
{
#ifdef _WIN32
    return _wfopen(fhutf8::U8Path(file).c_str(),L"wb");
#else
    return std::fopen(file.c_str(),"wb");
#endif
}

struct Http
{
    std::string method = "GET";
    std::string body;
    std::vector<std::string> headers;
    std::string range;            // "a-b"
    long timeout = 300;
    std::function<bool(double,double)> progress;   // downloaded, total; false stops
    bool allow_insecure = true;   // public data: repeated without checking the certificate when this computer can not
};

inline int ProgressCb(void * p, curl_off_t total, curl_off_t now, curl_off_t, curl_off_t)
{
    Http * h = (Http *)(p);
    return h->progress && !h->progress((double)(now),(double)(total))? 1 : 0;
}

// a request; out (text) or file (written there); err with the reason when it fails
inline bool Request(const std::string & url, const Http & h, std::string * out, const std::string & file, std::string & err, long * status_out = nullptr)
{
    CURL * c = curl_easy_init();
    if(c == nullptr) { err = "No http client"; return false; }
    FILE * f = nullptr;
    if(!file.empty())
    {
        std::error_code ec;
        if(!fhutf8::U8Path(file).parent_path().empty()) fs::create_directories(fhutf8::U8Path(file).parent_path(),ec);
        f = OpenWrite(file);
        if(f == nullptr) { curl_easy_cleanup(c); err = "Could not write " + file; return false; }
    }
    std::string buf;
    curl_easy_setopt(c,CURLOPT_URL,url.c_str());
    curl_easy_setopt(c,CURLOPT_FOLLOWLOCATION,1L);
    curl_easy_setopt(c,CURLOPT_USERAGENT,"FastHazard (fasthazard.com)");
    curl_easy_setopt(c,CURLOPT_ACCEPT_ENCODING,"");
    curl_easy_setopt(c,CURLOPT_CONNECTTIMEOUT,30L);
    curl_easy_setopt(c,CURLOPT_TIMEOUT,h.timeout);
    if(f) { curl_easy_setopt(c,CURLOPT_WRITEFUNCTION,WriteFile); curl_easy_setopt(c,CURLOPT_WRITEDATA,f); }
    else { curl_easy_setopt(c,CURLOPT_WRITEFUNCTION,WriteString); curl_easy_setopt(c,CURLOPT_WRITEDATA,&buf); }
    struct curl_slist * hl = nullptr;
    for(const std::string & x : h.headers) hl = curl_slist_append(hl,x.c_str());
    if(h.method == "POST")
    {
        curl_easy_setopt(c,CURLOPT_POST,1L);
        curl_easy_setopt(c,CURLOPT_POSTFIELDS,h.body.c_str());
        curl_easy_setopt(c,CURLOPT_POSTFIELDSIZE,(long)(h.body.size()));
    }else if(h.method == "HEAD") curl_easy_setopt(c,CURLOPT_NOBODY,1L);
    else if(h.method != "GET")
    {
        //(PUT, PATCH, DELETE: with the body, when there is one)
        curl_easy_setopt(c,CURLOPT_CUSTOMREQUEST,h.method.c_str());
        if(!h.body.empty())
        {
            curl_easy_setopt(c,CURLOPT_POSTFIELDS,h.body.c_str());
            curl_easy_setopt(c,CURLOPT_POSTFIELDSIZE,(long)(h.body.size()));
        }
    }
    if(hl) curl_easy_setopt(c,CURLOPT_HTTPHEADER,hl);
    if(!h.range.empty()) curl_easy_setopt(c,CURLOPT_RANGE,h.range.c_str());
    if(h.progress)
    {
        curl_easy_setopt(c,CURLOPT_NOPROGRESS,0L);
        curl_easy_setopt(c,CURLOPT_XFERINFOFUNCTION,ProgressCb);
        curl_easy_setopt(c,CURLOPT_XFERINFODATA,(void *)(&h));
    }
    FHCurlTls(c);
    CURLcode rc = curl_easy_perform(c);
    if(FHCurlIsCertificateError(rc) && h.allow_insecure)
    {
        //(public data: when this computer can not check certificates the request is repeated without the check)
        if(f) { std::fclose(f); f = OpenWrite(file); curl_easy_setopt(c,CURLOPT_WRITEDATA,f); }
        buf.clear();
        curl_easy_setopt(c,CURLOPT_SSL_VERIFYPEER,0L);
        curl_easy_setopt(c,CURLOPT_SSL_VERIFYHOST,0L);
        rc = curl_easy_perform(c);
    }
    long status = 0;
    curl_easy_getinfo(c,CURLINFO_RESPONSE_CODE,&status);
    if(status_out) *status_out = status;
    if(hl) curl_slist_free_all(hl);
    curl_easy_cleanup(c);
    if(f) std::fclose(f);
    if(rc != CURLE_OK)
    {
        err = rc == CURLE_ABORTED_BY_CALLBACK? std::string("Stopped") : std::string("No answer from ") + url.substr(0,120) + ": " + curl_easy_strerror(rc);
        if(!file.empty()) { std::error_code ec; fs::remove(fhutf8::U8Path(file),ec); }
        return false;
    }
    if(status >= 400)
    {
        std::string text = buf;
        if(!file.empty()) { std::ifstream in(fhutf8::U8Path(file)); std::stringstream ss; ss << in.rdbuf(); text = ss.str(); std::error_code ec; fs::remove(file,ec); }
        err = "The server answered " + std::to_string(status) + " for " + url.substr(0,120) + (text.empty()? std::string() : ": " + text.substr(0,300));
        return false;
    }
    if(out) *out = buf;
    return true;
}

inline bool Get(const std::string & url, std::string & out, std::string & err) { Http h; return Request(url,h,&out,"",err); }
inline bool GetJson(const std::string & url, json & j, std::string & err, const std::vector<std::string> & headers = {})
{
    Http h;
    h.headers = headers;
    std::string t;
    if(!Request(url,h,&t,"",err)) return false;
    try { j = json::parse(t); return true; } catch(const std::exception & e) { err = std::string("Not JSON from ") + url.substr(0,120) + ": " + e.what(); return false; }
}
inline bool PostJson(const std::string & url, const json & body, json & j, std::string & err, std::vector<std::string> headers = {})
{
    Http h;
    h.method = "POST";
    h.body = body.dump();
    headers.push_back("Content-Type: application/json");
    h.headers = headers;
    std::string t;
    if(!Request(url,h,&t,"",err)) return false;
    try { j = json::parse(t); return true; } catch(const std::exception & e) { err = std::string("Not JSON: ") + e.what(); return false; }
}

inline std::string UrlEncode(const std::string & s)
{
    std::string o;
    char b[4];
    for(unsigned char c : s)
    {
        if(std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') o.push_back((char)(c));
        else { std::snprintf(b,sizeof(b),"%%%02X",c); o += b; }
    }
    return o;
}

inline fs::path CacheDir()
{
    std::error_code ec;
    fs::path p = fs::temp_directory_path(ec) / "fasthazard" / "opendata";
    fs::create_directories(p,ec);
    return p;
}

inline std::string Lower(std::string s) { std::transform(s.begin(),s.end(),s.begin(),[](unsigned char c){ return (char)(std::tolower(c)); }); return s; }

// --- STAC ------------------------------------------------------------------------------------------------------------

struct StacCatalog
{
    std::string id, title, url;
    std::string signing;      // pc (Planetary Computer tokens), cdse (Copernicus account), or empty
    std::string note;
};

inline std::vector<StacCatalog> & Catalogs()
{
    static std::vector<StacCatalog> c = {
        {"planetary-computer","Microsoft Planetary Computer","https://planetarycomputer.microsoft.com/api/stac/v1","pc","Sentinel-1 (RTC, GRD), Sentinel-2, Landsat, Copernicus DEM, ESA WorldCover, ERA5, ... No account needed; access tokens are fetched automatically."},
        {"earth-search","Earth Search (AWS, Element 84)","https://earth-search.aws.element84.com/v1","","Sentinel-2 (L2A COGs), Landsat, Copernicus DEM, NAIP. Open."},
        {"cdse","Copernicus Data Space Ecosystem","https://stac.dataspace.copernicus.eu/v1","cdse","All Sentinel missions. Searching is open; downloads need a free account (FH_CDSE_USER, FH_CDSE_PASSWORD or CdseLogin)."},
        {"usgs-landsat","USGS Landsat","https://landsatlook.usgs.gov/stac-server","","Landsat Collection 2."},
    };
    return c;
}

inline const StacCatalog * FindCatalog(const std::string & id)
{
    for(const StacCatalog & c : Catalogs()) if(c.id == id || c.url == id || c.title == id) return &c;
    return nullptr;
}

// the cached items of searches, by key catalog|collection|id
struct StacItem
{
    std::string key, catalog, collection, id, datetime;
    double cloud = -1;
    BoundingBox bbox;
    json raw;
};

inline std::map<std::string,StacItem> & Items()
{
    static std::map<std::string,StacItem> m;
    return m;
}
inline std::mutex & ItemsMutex() { static std::mutex m; return m; }

// Planetary Computer: a token per collection (until it expires)
inline std::string PcToken(const std::string & collection, std::string & err)
{
    static std::mutex m;
    static std::map<std::string,std::pair<std::string,std::time_t>> cache;
    std::lock_guard<std::mutex> lock(m);
    auto it = cache.find(collection);
    std::time_t now = std::time(nullptr);
    if(it != cache.end() && it->second.second > now + 300) return it->second.first;
    json j;
    if(!GetJson("https://planetarycomputer.microsoft.com/api/sas/v1/token/" + collection,j,err)) return "";
    std::string t = j.value("token","");
    cache[collection] = {t,now + 45 * 60};
    return t;
}

// Copernicus Data Space: a token of the account
inline std::string & CdseUser() { static std::string s; return s; }
inline std::string & CdsePassword() { static std::string s; return s; }
inline std::string CdseToken(std::string & err)
{
    static std::mutex m;
    static std::string token;
    static std::time_t until = 0;
    std::lock_guard<std::mutex> lock(m);
    if(!token.empty() && until > std::time(nullptr) + 60) return token;
    std::string user = CdseUser(), pw = CdsePassword();
    if(user.empty()) { if(const char * e = std::getenv("FH_CDSE_USER")) user = e; }
    if(pw.empty()) { if(const char * e = std::getenv("FH_CDSE_PASSWORD")) pw = e; }
    if(user.empty() || pw.empty()) { err = "Copernicus Data Space needs a (free) account: set FH_CDSE_USER and FH_CDSE_PASSWORD, or CdseLogin(user, password)"; return ""; }
    Http h;
    h.method = "POST";
    h.body = "grant_type=password&client_id=cdse-public&username=" + UrlEncode(user) + "&password=" + UrlEncode(pw);
    h.headers = {"Content-Type: application/x-www-form-urlencoded"};
    std::string t;
    if(!Request("https://identity.dataspace.copernicus.eu/auth/realms/CDSE/protocol/openid-connect/token",h,&t,"",err)) return "";
    try
    {
        json j = json::parse(t);
        token = j.value("access_token","");
        until = std::time(nullptr) + j.value("expires_in",600);
    }catch(...) { err = "No token from Copernicus Data Space"; return ""; }
    if(token.empty()) err = "No token from Copernicus Data Space (check the account)";
    return token;
}

// the address of an asset that can be read (signed for Planetary Computer)
inline std::string AssetUrl(const StacItem & it, const std::string & href, std::string & err)
{
    const StacCatalog * c = FindCatalog(it.catalog);
    std::string u = href;
    if(u.rfind("s3://",0) == 0)
    {
        //(public buckets over https)
        std::string rest = u.substr(5);
        size_t sl = rest.find('/');
        u = "https://" + rest.substr(0,sl) + ".s3.amazonaws.com/" + (sl == std::string::npos? std::string() : rest.substr(sl + 1));
    }
    if(c && c->signing == "pc" && u.find(".blob.core.windows.net") != std::string::npos && u.find("sig=") == std::string::npos)
    {
        std::string t = PcToken(it.collection,err);
        if(!t.empty()) u += (u.find('?') == std::string::npos? "?" : "&") + t;
    }
    return u;
}

inline std::vector<std::pair<std::string,std::string>> Collections(const std::string & catalog, std::string & err)
{
    std::vector<std::pair<std::string,std::string>> out;
    const StacCatalog * c = FindCatalog(catalog);
    std::string url = (c? c->url : catalog) + "/collections";
    for(int page = 0; page < 20 && !url.empty(); page++)
    {
        json j;
        if(!GetJson(url,j,err)) break;
        for(const auto & col : j.value("collections",json::array())) out.push_back({col.value("id",""),col.value("title",col.value("id",""))});
        url.clear();
        for(const auto & l : j.value("links",json::array())) if(l.value("rel","") == "next") url = l.value("href","");
    }
    std::sort(out.begin(),out.end());
    return out;
}

struct StacQuery
{
    std::string catalog;
    std::vector<std::string> collections;
    BoundingBox area;                 // longitude and latitude
    std::string datetime;             // "2024-01-01/2024-02-01", or a single date
    double max_cloud = -1;            // eo:cloud_cover below
    int limit = 50;
};

// the items of an answer of a STAC search (kept for StacLoad); max_cloud: items above it are left out (-1: all)
inline std::vector<StacItem> ItemsFromJson(const json & j, const std::string & catalog, double max_cloud)
{
    std::vector<StacItem> out;
    StacQuery q;
    q.max_cloud = max_cloud;
    std::lock_guard<std::mutex> lock(ItemsMutex());
    for(const auto & f : j.value("features",json::array()))
    {
        StacItem it;
        it.catalog = catalog;
        it.collection = f.value("collection","");
        it.id = f.value("id","");
        const json & p = f.value("properties",json::object());
        it.datetime = p.contains("datetime") && p["datetime"].is_string()? p["datetime"].get<std::string>() : p.value("start_datetime","");
        if(p.contains("eo:cloud_cover") && p["eo:cloud_cover"].is_number()) it.cloud = p["eo:cloud_cover"].get<double>();
        if(q.max_cloud >= 0 && it.cloud > q.max_cloud) continue;
        if(f.contains("bbox") && f["bbox"].size() >= 4) it.bbox = BoundingBox(f["bbox"][0],f["bbox"][2],f["bbox"][1],f["bbox"][3]);
        it.raw = f;
        it.key = it.catalog + "|" + it.collection + "|" + it.id;
        Items()[it.key] = it;
        out.push_back(it);
    }
    return out;
}

inline std::vector<StacItem> Search(const StacQuery & q, std::string & err)
{
    std::vector<StacItem> out;
    const StacCatalog * c = FindCatalog(q.catalog);
    std::string base = c? c->url : q.catalog;
    json body = {{"limit",std::min(q.limit,250)}};
    if(!q.collections.empty()) body["collections"] = q.collections;
    body["bbox"] = {q.area.GetMinX(),q.area.GetMinY(),q.area.GetMaxX(),q.area.GetMaxY()};
    if(!q.datetime.empty())
    {
        std::string d = q.datetime;
        auto full = [](std::string s){ if(s.size() == 10) s += "T00:00:00Z"; return s; };
        size_t sl = d.find('/');
        if(sl == std::string::npos) d = full(d) + "/" + d + "T23:59:59Z";
        else d = (d.substr(0,sl) == ".."? std::string("..") : full(d.substr(0,sl))) + "/" + (d.substr(sl + 1) == ".."? std::string("..") : (d.substr(sl + 1).size() == 10? d.substr(sl + 1) + "T23:59:59Z" : d.substr(sl + 1)));
        body["datetime"] = d;
    }
    if(q.max_cloud >= 0) body["query"] = {{"eo:cloud_cover",{{"lt",q.max_cloud}}}};
    json j;
    if(!PostJson(base + "/search",body,j,err))
    {
        //(a catalog without query extension: without the cloud filter, filtered here)
        if(q.max_cloud < 0) return out;
        body.erase("query");
        err.clear();
        if(!PostJson(base + "/search",body,j,err)) return out;
    }
    for(StacItem & it : ItemsFromJson(j,c? c->id : q.catalog,q.max_cloud)) out.push_back(it);
    return out;
}

inline bool ItemOf(const std::string & key, StacItem & it)
{
    std::lock_guard<std::mutex> lock(ItemsMutex());
    auto i = Items().find(key);
    if(i == Items().end()) return false;
    it = i->second;
    return true;
}

inline std::vector<std::pair<std::string,std::string>> Assets(const StacItem & it)
{
    std::vector<std::pair<std::string,std::string>> a;
    //(a local copy: items() of a temporary would point to a destroyed object)
    const json assets = it.raw.value("assets",json::object());
    for(const auto & kv : assets.items())
    {
        std::string t = kv.value().value("title","");
        std::string ty = kv.value().value("type","");
        a.push_back({kv.key(),t + (ty.empty()? std::string() : " [" + ty + "]")});
    }
    return a;
}

inline bool IsCog(const json & asset)
{
    std::string t = asset.value("type","");
    std::string h = Lower(asset.value("href",""));
    return t.find("geotiff") != std::string::npos || t.find("tiff") != std::string::npos || h.find(".tif") != std::string::npos;
}

// a region of a cloud optimized geotiff (url) for an area (longitude, latitude); res: the cell size in the coordinates
// of the file (0: as the file, at most max_cells on the longest side)
inline std::vector<GeoMapf *> ReadCogArea(const std::string & url, const BoundingBox & lonlat, double res, int max_cells, std::string & err)
{
    std::vector<GeoMapf *> out;
    auto cog = std::make_shared<COG::COGTiff>(url,"");
    if(!cog->Initialize()) { err = "Could not read " + url.substr(0,url.find('?')); return out; }
    double gt[6];
    cog->GetGeoTransform(gt);
    OGRSpatialReference a, b;
    a.importFromEPSG(4326);
    a.SetAxisMappingStrategy(OAMS_TRADITIONAL_GIS_ORDER);
    std::string wkt = cog->GetProjection();
    double x[4] = {lonlat.GetMinX(),lonlat.GetMaxX(),lonlat.GetMinX(),lonlat.GetMaxX()}, y[4] = {lonlat.GetMinY(),lonlat.GetMinY(),lonlat.GetMaxY(),lonlat.GetMaxY()};
    if(!wkt.empty() && b.importFromWkt(wkt.c_str()) == OGRERR_NONE)
    {
        b.SetAxisMappingStrategy(OAMS_TRADITIONAL_GIS_ORDER);
        OGRCoordinateTransformation * t = OGRCreateCoordinateTransformation(&a,&b);
        if(t) { t->Transform(4,x,y); OGRCoordinateTransformation::DestroyCT(t); }
    }
    double x0 = std::min({x[0],x[1],x[2],x[3]}), x1 = std::max({x[0],x[1],x[2],x[3]});
    double y0 = std::min({y[0],y[1],y[2],y[3]}), y1 = std::max({y[0],y[1],y[2],y[3]});
    //(clipped to the file)
    double fx0 = gt[0], fx1 = gt[0] + gt[1] * cog->GetWidth(), fy1 = gt[3], fy0 = gt[3] + gt[5] * cog->GetHeight();
    x0 = std::max(x0,std::min(fx0,fx1)); x1 = std::min(x1,std::max(fx0,fx1));
    y0 = std::max(y0,std::min(fy0,fy1)); y1 = std::min(y1,std::max(fy0,fy1));
    if(x1 <= x0 || y1 <= y0) { err = "The area is outside the file"; return out; }
    double cs = res > 0? res : std::fabs(gt[1]);
    int nx = std::max(1,(int)(std::ceil((x1 - x0) / cs))), ny = std::max(1,(int)(std::ceil((y1 - y0) / cs)));
    if(std::max(nx,ny) > max_cells)
    {
        double f = (double)(max_cells) / std::max(nx,ny);
        nx = std::max(1,(int)(nx * f)); ny = std::max(1,(int)(ny * f));
    }
    for(int band = 1; band <= std::max(1,cog->GetBands()); band++)
    {
        std::shared_ptr<GeoMapf> m = cog->GetRegion(x0,y1,x1,y0,nx,ny,-1,band);
        if(m) out.push_back(m->GetCopy());
    }
    if(out.empty()) err = "No data of the file for the area";
    return out;
}

// downloads a file (with a progress callback), into the cache when no folder is given; returns the path
inline std::string Download(const std::string & url, const std::string & folder, std::string & err, const std::vector<std::string> & headers = {},
                            const std::function<bool(double,double)> & progress = nullptr)
{
    std::string name = url.substr(0,url.find('?'));
    name = name.substr(name.find_last_of('/') + 1);
    if(name.empty()) name = "download";
    fs::path dir = folder.empty()? CacheDir() / "files" : fs::path(folder);
    fs::path f = dir / name;
    std::error_code ec;
    if(folder.empty() && fs::exists(f,ec) && fs::file_size(f,ec) > 0) return f.string();
    Http h;
    h.headers = headers;
    h.timeout = 0;
    h.progress = progress;
    if(!Request(url,h,nullptr,f.string() + ".part",err)) return "";
    fs::rename(f.string() + ".part",f,ec);
    return f.string();
}

// --- AWS: the registry of open data and public S3 buckets ----------------------------------------------------------

struct AwsDataset
{
    std::string name, description, license, update, file;
    std::vector<std::string> tags;
    struct Resource { std::string description, arn, region, type, explore; };
    std::vector<Resource> resources;
    std::string Bucket(size_t i = 0) const
    {
        if(i >= resources.size()) return "";
        std::string a = resources[i].arn;
        if(a.rfind("arn:aws:s3:::",0) == 0) return a.substr(13);
        return "";
    }
};

// the YAML of a dataset of the registry (the keys of the registry only: scalars, lists, block text, list of maps)
inline AwsDataset ParseAwsYaml(const std::string & text)
{
    AwsDataset d;
    std::istringstream is(text);
    std::string line, key, block;
    bool in_block = false, in_res = false;
    int block_indent = 0;
    AwsDataset::Resource * cur = nullptr;
    auto unq = [](std::string s){ while(!s.empty() && std::isspace((unsigned char)(s.back()))) s.pop_back(); while(!s.empty() && std::isspace((unsigned char)(s.front()))) s.erase(s.begin()); if(s.size() >= 2 && (s[0] == '"' || s[0] == '\'') && s.back() == s[0]) s = s.substr(1,s.size() - 2); return s; };
    auto set = [&](const std::string & k, const std::string & v)
    {
        if(in_res && cur)
        {
            if(k == "Description") cur->description = v; else if(k == "ARN") cur->arn = v; else if(k == "Region") cur->region = v; else if(k == "Type") cur->type = v; else if(k == "Explore") cur->explore = v;
            return;
        }
        if(k == "Name") d.name = v; else if(k == "Description") d.description = v; else if(k == "License") d.license = v; else if(k == "UpdateFrequency") d.update = v;
    };
    while(std::getline(is,line))
    {
        if(!line.empty() && line.back() == '\r') line.pop_back();
        int indent = 0;
        while(indent < (int)(line.size()) && line[(size_t)(indent)] == ' ') indent++;
        std::string t = line.substr((size_t)(indent));
        if(in_block)
        {
            if(t.empty() || indent > block_indent) { block += (block.empty()? "" : " ") + unq(t); continue; }
            set(key,block);
            in_block = false;
        }
        if(t.empty() || t[0] == '#') continue;
        if(indent == 0) { in_res = false; cur = nullptr; }
        bool item = t.rfind("- ",0) == 0;
        if(item) t = t.substr(2);
        size_t col = t.find(':');
        if(col == std::string::npos)
        {
            if(item && key == "Tags") d.tags.push_back(unq(t));
            continue;
        }
        std::string k = unq(t.substr(0,col)), v = unq(t.substr(col + 1));
        if(indent == 0) key = k;
        if(indent == 0 && k == "Resources") { in_res = true; continue; }
        if(in_res && item) { d.resources.emplace_back(); cur = &d.resources.back(); }
        if(v == "|" || v == ">" || v == "|-" || v == ">-") { in_block = true; block.clear(); block_indent = indent; key = k; continue; }
        if(in_res && !cur) continue;
        set(k,v);
    }
    if(in_block) set(key,block);
    return d;
}

inline std::vector<AwsDataset> & AwsRegistry(bool refresh, std::string & err)
{
    static std::vector<AwsDataset> reg;
    static std::mutex m;
    std::lock_guard<std::mutex> lock(m);
    if(!reg.empty() && !refresh) return reg;
    fs::path zip = CacheDir() / "open-data-registry.zip";
    std::error_code ec;
    bool old = !fs::exists(zip,ec) || std::chrono::duration_cast<std::chrono::hours>(fs::file_time_type::clock::now() - fs::last_write_time(zip,ec)).count() > 24 * 7;
    if(refresh || old)
    {
        Http h;
        h.timeout = 300;
        std::string e;
        if(!Request("https://codeload.github.com/awslabs/open-data-registry/zip/refs/heads/main",h,nullptr,zip.string() + ".part",e))
        {
            if(!fs::exists(zip,ec)) { err = "The registry of open data could not be read: " + e; return reg; }
        }else fs::rename(zip.string() + ".part",zip,ec);
    }
    reg.clear();
    std::string root = "/vsizip/" + zip.generic_string();
    char ** top = VSIReadDir(root.c_str());
    std::string dir;
    for(int i = 0; top && top[i]; i++) if(std::string(top[i]).find("open-data-registry") != std::string::npos) dir = root + "/" + top[i] + "/datasets";
    CSLDestroy(top);
    char ** files = dir.empty()? nullptr : VSIReadDir(dir.c_str());
    for(int i = 0; files && files[i]; i++)
    {
        std::string f = files[i];
        if(f.size() < 5 || f.substr(f.size() - 5) != ".yaml") continue;
        VSILFILE * fp = VSIFOpenL((dir + "/" + f).c_str(),"rb");
        if(!fp) continue;
        std::string text;
        char buf[8192];
        size_t n;
        while((n = VSIFReadL(buf,1,sizeof(buf),fp)) > 0) text.append(buf,n);
        VSIFCloseL(fp);
        AwsDataset d = ParseAwsYaml(text);
        d.file = f.substr(0,f.size() - 5);
        if(!d.name.empty()) reg.push_back(d);
    }
    CSLDestroy(files);
    std::sort(reg.begin(),reg.end(),[](const AwsDataset & a, const AwsDataset & b){ return Lower(a.name) < Lower(b.name); });
    if(reg.empty()) err = "The registry of open data has no datasets (" + zip.string() + ")";
    return reg;
}

// the buckets you added (bucket/prefix and region)
inline std::vector<std::pair<std::string,std::string>> & UserBuckets()
{
    static std::vector<std::pair<std::string,std::string>> b;
    return b;
}

inline std::string S3Https(const std::string & bucket, const std::string & region, const std::string & key)
{
    std::string r = region.empty()? "us-east-1" : region;
    return "https://" + bucket + ".s3." + r + ".amazonaws.com/" + key;
}

struct S3Entry { std::string key; bool dir = false; double size = 0; };

// the folders and files of an answer of ListObjectsV2; next: the continuation token (empty: the last page)
inline void ParseS3List(const std::string & xml, const std::string & prefix, std::vector<S3Entry> & out, std::string & next)
{
    auto all = [&xml](const std::string & tag, size_t from, size_t to)
    {
        std::vector<std::string> v;
        size_t p0 = from;
        while(true)
        {
            size_t a = xml.find("<" + tag + ">",p0);
            if(a == std::string::npos || a > to) break;
            size_t b = xml.find("</" + tag + ">",a);
            if(b == std::string::npos) break;
            v.push_back(xml.substr(a + tag.size() + 2,b - a - tag.size() - 2));
            p0 = b;
        }
        return v;
    };
    size_t pos = 0;
    while(true)
    {
        size_t a = xml.find("<CommonPrefixes>",pos);
        if(a == std::string::npos) break;
        size_t b = xml.find("</CommonPrefixes>",a);
        for(const std::string & s : all("Prefix",a,b)) out.push_back({s,true,0});
        pos = b;
    }
    pos = 0;
    while(true)
    {
        size_t a = xml.find("<Contents>",pos);
        if(a == std::string::npos) break;
        size_t b = xml.find("</Contents>",a);
        std::vector<std::string> k = all("Key",a,b), sz = all("Size",a,b);
        if(!k.empty() && k[0] != prefix) out.push_back({k[0],false,sz.empty()? 0 : std::atof(sz[0].c_str())});
        pos = b;
    }
    std::vector<std::string> nt = all("NextContinuationToken",0,xml.size());
    next = nt.empty()? std::string() : nt[0];
}

// s3://bucket/prefix (or bucket/prefix): the folders and files below the prefix (anonymous ListObjectsV2)
inline std::vector<S3Entry> S3List(const std::string & path, const std::string & region, std::string & err, int max = 2000)
{
    std::vector<S3Entry> out;
    std::string p = path.rfind("s3://",0) == 0? path.substr(5) : path;
    std::string bucket = p.substr(0,p.find('/'));
    std::string prefix = p.find('/') == std::string::npos? std::string() : p.substr(p.find('/') + 1);
    std::string token;
    std::string reg = region;
    for(int page = 0; page < 20 && (int)(out.size()) < max; page++)
    {
        std::string url = S3Https(bucket,reg,"") + "?list-type=2&delimiter=%2F&max-keys=1000&prefix=" + UrlEncode(prefix) + (token.empty()? std::string() : "&continuation-token=" + UrlEncode(token));
        std::string xml;
        long status = 0;
        Http h;
        if(!Request(url,h,&xml,"",err,&status))
        {
            //(a bucket in another region answers 301 with its region)
            size_t a = err.find("<Region>");
            if(a != std::string::npos && reg.empty()) { reg = err.substr(a + 8,err.find("</Region>") - a - 8); err.clear(); page--; continue; }
            return out;
        }
        std::string next;
        ParseS3List(xml,prefix,out,next);
        if(next.empty()) break;
        token = next;
    }
    return out;
}

// --- forecasts: ECMWF open data and NOAA GFS -------------------------------------------------------------------------

struct ForecastField
{
    std::string var;       // tp, 2t, 10u, ... (ECMWF) or APCP:surface, TMP:2 m above ground (GFS)
    int step = 0;          // hours after the run
};

inline std::string DateOf(std::time_t t, const char * fmt)
{
    std::tm tm{};
#ifdef _WIN32
    gmtime_s(&tm,&t);
#else
    gmtime_r(&t,&tm);
#endif
    char b[32];
    std::strftime(b,sizeof(b),fmt,&tm);
    return b;
}

// the copies of the ECMWF open data, tried in this order (as FastDataProcessing: Azure, AWS, ECMWF itself)
inline const std::vector<std::string> & EcmwfMirrors()
{
    static const std::vector<std::string> m = {"https://ai4edataeuwest.blob.core.windows.net/ecmwf","https://ecmwf-forecasts.s3.eu-central-1.amazonaws.com","https://data.ecmwf.int/forecasts"};
    return m;
}

// the address of an ECMWF file (model: ifs or aifs-single)
inline std::string EcmwfUrl(const std::string & base, const std::string & model, const std::string & day, int hour, int step)
{
    char hh[8];
    std::snprintf(hh,sizeof(hh),"%02d",hour);
    std::string stream = model == "ifs" && (hour == 6 || hour == 18)? "scda" : "oper";
    return base + "/" + day + "/" + hh + "z/" + model + "/0p25/" + stream + "/" + day + hh + "0000-" + std::to_string(step) + "h-" + stream + "-fc";
}

inline std::string GfsUrl(const std::string & day, int hour, int step)
{
    char hh[16], ff[16];   //(room for any int, also when hour and step are not checked)
    std::snprintf(hh,sizeof(hh),"%02d",hour);
    std::snprintf(ff,sizeof(ff),"%03d",step);
    return "https://noaa-gfs-bdp-pds.s3.amazonaws.com/gfs." + day + "/" + hh + "/atmos/gfs.t" + hh + "z.pgrb2.0p25.f" + ff;
}

struct ForecastRun
{
    std::string source, base, model, day;
    int hour = 0;
    std::string Text() const { char b[64]; std::snprintf(b,sizeof(b),"%s %02d UTC",day.c_str(),hour); return b; }
};

// the latest run that has a file of the step (searched back from now)
inline bool LatestRun(const std::string & source, int step, ForecastRun & run, std::string & err)
{
    std::time_t now = std::time(nullptr);
    run.source = source;
    bool gfs = Lower(source) == "gfs";
    run.model = gfs? "gfs" : (Lower(source).find("aifs") != std::string::npos? "aifs-single" : "ifs");
    for(int back = 0; back < 48; back += 6)
    {
        std::time_t t = now - back * 3600;
        int h = (std::stoi(DateOf(t,"%H")) / 6) * 6;
        std::string day = DateOf(t,"%Y%m%d");
        std::vector<std::string> bases = gfs? std::vector<std::string>{""} : EcmwfMirrors();
        for(const std::string & b : bases)
        {
            std::string idx = gfs? GfsUrl(day,h,step) + ".idx" : EcmwfUrl(b,run.model,day,h,step) + ".index";
            Http hd;
            hd.method = "HEAD";
            hd.timeout = 30;
            std::string e;
            long st = 0;
            if(Request(idx,hd,nullptr,"",e,&st) && st < 400)
            {
                run.day = day;
                run.hour = h;
                run.base = b;
                return true;
            }
        }
    }
    err = "No recent " + source + " run was found (check the connection)";
    return false;
}

// the byte ranges of the fields of an index file (ECMWF: lines of JSON; GFS: n:offset:date:VAR:LEVEL:...); the last
// range of GFS is open (-1: to the end of the file)
inline void ParseIndex(const std::string & idx, bool gfs, const std::vector<std::string> & vars, std::vector<std::pair<long long,long long>> & ranges, std::vector<std::string> & got)
{
    std::istringstream is(idx);
    std::string line;
    std::vector<std::string> lines;
    while(std::getline(is,line)) if(!line.empty()) lines.push_back(line);
    for(size_t i = 0; i < lines.size(); i++)
    {
        if(gfs)
        {
            //1:0:d=2026111900:PRMSL:mean sea level:anl:
            std::vector<std::string> p;
            std::stringstream ss(lines[i]);
            std::string x;
            while(std::getline(ss,x,':')) p.push_back(x);
            if(p.size() < 5) continue;
            std::string id = p[3] + ":" + p[4];
            for(const std::string & v : vars)
            {
                if(Lower(v) == Lower(id) || Lower(v) == Lower(p[3]))
                {
                    long long a = std::atoll(p[1].c_str());
                    long long b = -1;
                    if(i + 1 < lines.size()) { std::stringstream s2(lines[i + 1]); std::string y; std::getline(s2,y,':'); std::getline(s2,y,':'); b = std::atoll(y.c_str()) - 1; }
                    ranges.push_back({a,b});
                    got.push_back(id);
                    break;
                }
            }
        }else
        {
            try
            {
                json j = json::parse(lines[i]);
                std::string param = j.value("param","");
                std::string lev = j.value("levtype","");
                std::string lvl = j.contains("levelist")? (j["levelist"].is_string()? j["levelist"].get<std::string>() : std::to_string(j["levelist"].get<long long>())) : std::string();
                std::string id = param + (lev == "sfc"? std::string() : ":" + lev + (lvl.empty()? std::string() : ":" + lvl));
                for(const std::string & v : vars)
                {
                    if(v == param || v == id)
                    {
                        long long o = j.value("_offset",0LL), l = j.value("_length",0LL);
                        ranges.push_back({o,o + l - 1});
                        got.push_back(id);
                        break;
                    }
                }
            }catch(...) {}
        }
    }
}

// downloads the fields of one step of a run into a GRIB2 file (the byte ranges of the index); false when none matched
inline bool FetchStep(const ForecastRun & run, int step, const std::vector<std::string> & vars, const std::string & file, std::vector<std::string> & got, std::string & err)
{
    bool gfs = run.model == "gfs";
    std::string url = gfs? GfsUrl(run.day,run.hour,step) : EcmwfUrl(run.base,run.model,run.day,run.hour,step) + ".grib2";
    std::string idx;
    if(!Get(gfs? url + ".idx" : url.substr(0,url.size() - 6) + ".index",idx,err)) return false;
    std::vector<std::pair<long long,long long>> ranges;
    ParseIndex(idx,gfs,vars,ranges,got);
    if(ranges.empty()) { err = "None of the fields " + std::to_string(vars.size()) + " is in the " + run.source + " files (step " + std::to_string(step) + ")"; return false; }
    std::ofstream out(file,std::ios::binary);
    for(const auto & r : ranges)
    {
        Http h;
        h.range = std::to_string(r.first) + "-" + (r.second >= 0? std::to_string(r.second) : std::string());
        std::string part;
        if(!Request(url,h,&part,"",err)) return false;
        out.write(part.data(),(std::streamsize)(part.size()));
    }
    return true;
}

// the bands of a GRIB file cut to an area (longitude, latitude); names: a description of every band
inline std::vector<GeoMapf *> GribArea(const std::string & file, const BoundingBox & area, std::vector<std::string> & names, std::string & err)
{
    std::vector<GeoMapf *> out;
    //(global grids from 0 to 360 degrees are shifted to -180..180)
    CPLSetConfigOption("GRIB_ADJUST_LONGITUDE_RANGE","YES");
    GDALDatasetH src = GDALOpen(file.c_str(),GA_ReadOnly);
    if(src == nullptr) { err = "This GDAL can not read GRIB files (" + file + ")"; return out; }
    std::string vrt = file + ".cut.tif";
    char ** argv = nullptr;
    argv = CSLAddString(argv,"-of"); argv = CSLAddString(argv,"GTiff");
    argv = CSLAddString(argv,"-t_srs"); argv = CSLAddString(argv,"EPSG:4326");
    argv = CSLAddString(argv,"-te");
    for(double v : {area.GetMinX(),area.GetMinY(),area.GetMaxX(),area.GetMaxY()}) argv = CSLAddString(argv,std::to_string(v).c_str());
    argv = CSLAddString(argv,"-r"); argv = CSLAddString(argv,"bilinear");
    argv = CSLAddString(argv,"-overwrite");
    GDALWarpAppOptions * wo = GDALWarpAppOptionsNew(argv,nullptr);
    CSLDestroy(argv);
    int usage = 0;
    GDALDatasetH w = GDALWarp(vrt.c_str(),nullptr,1,&src,wo,&usage);
    GDALWarpAppOptionsFree(wo);
    int nb = GDALGetRasterCount(src);
    std::vector<std::string> desc;
    for(int b = 1; b <= nb; b++)
    {
        GDALRasterBandH bh = GDALGetRasterBand(src,b);
        const char * el = GDALGetMetadataItem(bh,"GRIB_ELEMENT",nullptr);
        const char * sl = GDALGetMetadataItem(bh,"GRIB_SHORT_NAME",nullptr);
        const char * un = GDALGetMetadataItem(bh,"GRIB_UNIT",nullptr);
        desc.push_back(std::string(el? el : "band") + (sl? std::string(" ") + sl : std::string()) + (un? std::string(" ") + un : std::string()));
    }
    GDALClose(src);
    if(w == nullptr) { err = std::string("The forecast could not be cut to the area: ") + CPLGetLastErrorMsg(); return out; }
    GDALClose(w);
    for(int b = 1; b <= nb; b++)
    {
        GeoMapf * m = nullptr;
        GDALDataset * d = (GDALDataset *)(GDALOpen(vrt.c_str(),GA_ReadOnly));
        if(d == nullptr) break;
        int W = d->GetRasterXSize(), H = d->GetRasterYSize();
        double gt[6];
        d->GetGeoTransform(gt);
        MaskedRaster<float> raster((size_t)(H),(size_t)(W),gt[3],gt[0],gt[1],gt[5]);
        GeoMapf tm(std::move(raster),d->GetProjectionRef()? d->GetProjectionRef() : "","",false);
        m = new GeoMapf(std::move(tm));
        GDALRasterBand * band = d->GetRasterBand(b);
        std::vector<float> buf((size_t)(W) * (size_t)(H));
        if(band->RasterIO(GF_Read,0,0,W,H,buf.data(),W,H,GDT_Float32,0,0) != CE_None)
        {
            err = std::string("The forecast band ") + std::to_string(b) + " could not be read: " + CPLGetLastErrorMsg();
            delete m;
            GDALClose(d);
            break;
        }
        int has = 0;
        double nd = band->GetNoDataValue(&has);
        for(int r = 0; r < H; r++) for(int c = 0; c < W; c++)
        {
            float v = buf[(size_t)(r) * (size_t)(W) + (size_t)(c)];
            if(!std::isfinite(v) || (has && v == (float)(nd))) pcr::setMV(m->data[r][c]); else m->data[r][c] = v;
        }
        GDALClose(d);
        out.push_back(m);
        names.push_back((size_t)(b - 1) < desc.size()? desc[(size_t)(b - 1)] : "band " + std::to_string(b));
    }
    std::error_code ec;
    fs::remove(vrt,ec);
    return out;
}

} // namespace fhod

#endif // FHOPENDATA_H
