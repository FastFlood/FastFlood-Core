#ifndef FHCOPERNICUS_H
#define FHCOPERNICUS_H

/*
 * Copernicus data for an area or the grid of a map, from the Sentinel Hub of the Copernicus Data Space Ecosystem
 * (CDSE): the server mosaics, reprojects and cuts the data, so any area comes as maps in one call. It needs an OAuth
 * client of your CDSE account (dataspace.copernicus.eu > your account > Sentinel Hub > OAuth clients: an id and a secret):
 * CopernicusLogin(id, secret), or the variables FH_CDSE_CLIENT_ID and FH_CDSE_CLIENT_SECRET.
 * Data (CopernicusData() lists them):
 *   s2-mosaic   Sentinel-2 quarterly cloudless mosaics: B02 B03 B04 B08 (reflectance x 10000), 10 m
 *   s2-l2a      Sentinel-2 L2A, the least cloudy scenes of a period: B01..B12, B8A (reflectance x 10000), SCL (classes)
 *   s2-l1c      Sentinel-2 L1C (top of atmosphere, x 10000)
 *   s1-grd      Sentinel-1 GRD: VV VH, terrain corrected gamma0 (linear)
 *   dem         Copernicus DEM 30 m (DEM, m); dem90: 90 m
 *   any other collection of the Sentinel Hub by its type: type=<collection>; bands=<bands>
 * Dates: 2024-Q2 (a quarter), 2024-06 (a month), 2024 (a year), 2024-06-15 (a day), or 2024-05-01/2024-07-31.
 * Large areas are cut into requests of at most 2500 x 2500 cells and joined.
 * Sentinel2Model gets the bands a model of the catalog of models needs (fhonnx.h), in its order and scaling, and applies
 * the model: land use, land cover, super resolution, in one call (and the tool Copernicus + AI model).
 */

#include <string>
#include <vector>
#include <map>
#include <cmath>
#include <ctime>
#include <sstream>
#include <algorithm>
#include <nlohmann/json.hpp>
#include "gdal_priv.h"
#include "cpl_vsi.h"
#include "ogr_spatialref.h"
#include "fhopendata.h"
#include "fhonnx.h"
#include "fhgisanalysis.h"
#include "fhparallel.h"
#include "fhscriptcall.h"

namespace fhcop
{

using json = nlohmann::json;

// --- the account ---------------------------------------------------------------------------------------------------------

struct Account
{
    std::string id, secret, token;
    std::time_t until = 0;
    std::mutex m;
};
inline Account & Acc() { static Account a; return a; }
inline std::string Env(const char * k, const char * def = "") { const char * v = std::getenv(k); return v && *v? std::string(v) : std::string(def); }
inline std::string TokenUrl() { return Env("FH_CDSE_TOKEN_URL","https://identity.dataspace.copernicus.eu/auth/realms/CDSE/protocol/openid-connect/token"); }
inline std::string ProcessUrl() { return Env("FH_CDSE_PROCESS_URL","https://sh.dataspace.copernicus.eu/api/v1/process"); }

inline bool Login(const std::string & id, const std::string & secret)
{
    Account & a = Acc();
    std::lock_guard<std::mutex> l(a.m);
    a.id = id;
    a.secret = secret;
    a.token.clear();
    a.until = 0;
    return !id.empty() && !secret.empty();
}

// a token of the OAuth client (until it expires)
inline std::string Token(std::string & err)
{
    Account & a = Acc();
    std::lock_guard<std::mutex> l(a.m);
    if(!a.token.empty() && a.until > std::time(nullptr) + 60) return a.token;
    std::string id = a.id.empty()? Env("FH_CDSE_CLIENT_ID") : a.id, secret = a.secret.empty()? Env("FH_CDSE_CLIENT_SECRET") : a.secret;
    if(id.empty() || secret.empty())
    {
        err = "Copernicus data needs an OAuth client of your Copernicus Data Space account (free: dataspace.copernicus.eu, then "
              "the dashboard of your account > OAuth clients > create): CopernicusLogin(id, secret), or the variables FH_CDSE_CLIENT_ID and FH_CDSE_CLIENT_SECRET";
        return "";
    }
    fhod::Http h;
    h.method = "POST";
    h.allow_insecure = false;
    h.headers = {"Content-Type: application/x-www-form-urlencoded"};
    h.body = "grant_type=client_credentials&client_id=" + fhod::UrlEncode(id) + "&client_secret=" + fhod::UrlEncode(secret);
    h.timeout = 60;
    std::string t;
    long status = 0;
    if(!fhod::Request(TokenUrl(),h,&t,"",err,&status)) { err = (status == 401 || status == 400? std::string("The OAuth client was not accepted (check its id and secret): ") : std::string("No token from Copernicus: ")) + err; return ""; }
    json j = json::parse(t,nullptr,false);
    if(j.is_discarded() || !j.contains("access_token")) { err = "No token in the answer of Copernicus"; return ""; }
    a.token = j["access_token"].get<std::string>();
    a.until = std::time(nullptr) + (std::time_t)(j.value("expires_in",600));
    return a.token;
}

// --- the data ------------------------------------------------------------------------------------------------------------

struct Preset
{
    std::string name, title, type;
    std::vector<std::string> bands;      // all that can be asked for
    std::vector<std::string> defaults;   // what comes without bands=
    double res = 10;                     // metres per cell (default)
    json filter, processing;             // dataFilter (besides the time), processing
    std::string units;                   // of the evalscript (DN: integers of the product)
    bool time = true, clouds = false;
};
inline const std::vector<Preset> & Presets()
{
    static const std::vector<Preset> p = {
        {"s2-mosaic","Sentinel-2 quarterly cloudless mosaic (B02 B03 B04 B08, reflectance x 10000, 10 m; dates: a quarter, 2024-Q2)","byoc-5460de54-082e-473a-b6ea-d5cbe3c17cca",
         {"B02","B03","B04","B08","observations"},{"B02","B03","B04","B08"},10,json::object(),json::object(),"",true,false},
        {"s2-l2a","Sentinel-2 L2A, least cloudy (reflectance x 10000; SCL: classes of the scene; 10, 20 or 60 m bands at the cell size asked)","sentinel-2-l2a",
         {"B01","B02","B03","B04","B05","B06","B07","B08","B8A","B09","B11","B12","SCL","AOT","WVP"},{"B02","B03","B04","B08"},10,json::object(),{{"harmonizeValues",true}},"DN",true,true},
        {"s2-l1c","Sentinel-2 L1C, least cloudy (top of atmosphere reflectance x 10000)","sentinel-2-l1c",
         {"B01","B02","B03","B04","B05","B06","B07","B08","B8A","B09","B10","B11","B12"},{"B02","B03","B04","B08"},10,json::object(),{{"harmonizeValues",true}},"DN",true,true},
        {"s1-grd","Sentinel-1 GRD, IW (VV VH: terrain corrected gamma0, linear; 10 m)","sentinel-1-grd",
         {"VV","VH","HH","HV"},{"VV","VH"},10,{{"acquisitionMode","IW"},{"polarization","DV"},{"resolution","HIGH"}},{{"backCoeff","GAMMA0_TERRAIN"},{"orthorectify",true},{"demInstance","COPERNICUS_30"}},"",true,false},
        {"dem","Copernicus DEM, 30 m (DEM: height, m)","dem",{"DEM"},{"DEM"},30,{{"demInstance","COPERNICUS_30"}},json::object(),"",false,false},
        {"dem90","Copernicus DEM, 90 m (DEM: height, m)","dem",{"DEM"},{"DEM"},90,{{"demInstance","COPERNICUS_90"}},json::object(),"",false,false},
    };
    return p;
}
inline const Preset * PresetOf(const std::string & n)
{
    for(const Preset & p : Presets()) if(p.name == n) return &p;
    return nullptr;
}

// the start and end of dates: 2024-Q2, 2024-06, 2024, 2024-06-15, a/b
inline bool Dates(const std::string & t0, std::string & from, std::string & to, std::string & err)
{
    std::string t = t0;
    t.erase(std::remove(t.begin(),t.end(),' '),t.end());
    size_t sl = t.find('/');
    auto day_end = [](int y, int m){ static const int d[] = {31,28,31,30,31,30,31,31,30,31,30,31}; return (m == 2 && ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0))? 29 : d[m - 1]; };
    char b[40];
    if(sl != std::string::npos)
    {
        std::string a = t.substr(0,sl), c = t.substr(sl + 1), f1, t1, f2, t2;
        if(!Dates(a,f1,t1,err) || !Dates(c,f2,t2,err)) return false;
        from = f1; to = t2;
        return true;
    }
    int y = 0, m = 0, d = 0, q = 0;
    if(std::sscanf(t.c_str(),"%d-Q%d",&y,&q) == 2 || std::sscanf(t.c_str(),"%d-q%d",&y,&q) == 2)
    {
        if(q < 1 || q > 4) { err = "A quarter is Q1 to Q4: " + t0; return false; }
        std::snprintf(b,sizeof(b),"%04d-%02d-01T00:00:00Z",y,3 * q - 2); from = b;
        std::snprintf(b,sizeof(b),"%04d-%02d-%02dT23:59:59Z",y,3 * q,day_end(y,3 * q)); to = b;
        return true;
    }
    int n = std::sscanf(t.c_str(),"%d-%d-%d",&y,&m,&d);
    if(n == 3 && m >= 1 && m <= 12 && d >= 1 && d <= day_end(y,m))
    {
        std::snprintf(b,sizeof(b),"%04d-%02d-%02dT00:00:00Z",y,m,d); from = b;
        std::snprintf(b,sizeof(b),"%04d-%02d-%02dT23:59:59Z",y,m,d); to = b;
        return true;
    }
    if(n == 2 && m >= 1 && m <= 12)
    {
        std::snprintf(b,sizeof(b),"%04d-%02d-01T00:00:00Z",y,m); from = b;
        std::snprintf(b,sizeof(b),"%04d-%02d-%02dT23:59:59Z",y,m,day_end(y,m)); to = b;
        return true;
    }
    if(n == 1 && y > 1900 && t.size() == 4)
    {
        std::snprintf(b,sizeof(b),"%04d-01-01T00:00:00Z",y); from = b;
        std::snprintf(b,sizeof(b),"%04d-12-31T23:59:59Z",y); to = b;
        return true;
    }
    err = "Dates: 2024-Q2 (a quarter), 2024-06 (a month), 2024 (a year), 2024-06-15 (a day) or 2024-05-01/2024-07-31; not " + t0;
    return false;
}

// a grid to fill: the extent (in an EPSG coordinate system), the cell size, rows and columns
struct Grid
{
    int epsg = 4326;
    std::string wkt;
    double west = 0, north = 0, dx = 10, dy = -10;
    int cols = 0, rows = 0;
};

inline std::string WktOf(int epsg)
{
    OGRSpatialReference s;
    if(s.importFromEPSG(epsg) != OGRERR_NONE) return "";
    char * w = nullptr;
    s.exportToWkt(&w);
    std::string r = w? w : "";
    CPLFree(w);
    return r;
}

// the grid of a region of longitudes and latitudes: in UTM of its middle (or crs=EPSG:xxxx), cells of res
inline bool GridOfRegion(const BoundingBox & ll, double res, int epsg, Grid & g, std::string & err)
{
    double w = ll.GetMinX(), e = ll.GetMaxX(), s = ll.GetMinY(), n = ll.GetMaxY();
    if(!(e > w) || !(n > s) || w < -180 || e > 180 || s < -90 || n > 90) { err = "The area is west, east, south, north in degrees (longitude, latitude)"; return false; }
    if(epsg <= 0)
    {
        double lon = 0.5 * (w + e), lat = 0.5 * (s + n);
        int zone = std::clamp((int)(std::floor((lon + 180.0) / 6.0)) + 1,1,60);
        epsg = (lat >= 0? 32600 : 32700) + zone;
    }
    OGRSpatialReference src, dst;
    src.SetWellKnownGeogCS("WGS84");
    src.SetAxisMappingStrategy(OAMS_TRADITIONAL_GIS_ORDER);
    if(dst.importFromEPSG(epsg) != OGRERR_NONE) { err = "Unknown coordinate system EPSG:" + std::to_string(epsg); return false; }
    dst.SetAxisMappingStrategy(OAMS_TRADITIONAL_GIS_ORDER);
    std::unique_ptr<OGRCoordinateTransformation> ct(OGRCreateCoordinateTransformation(&src,&dst));
    if(!ct) { err = "No transformation to EPSG:" + std::to_string(epsg); return false; }
    double x0 = 1e300, x1 = -1e300, y0 = 1e300, y1 = -1e300;
    for(int i = 0; i <= 10; i++) for(int j = 0; j <= 10; j++)
    {
        double x = w + (e - w) * i / 10.0, y = s + (n - s) * j / 10.0;
        if(!ct->Transform(1,&x,&y)) continue;
        x0 = std::min(x0,x); x1 = std::max(x1,x); y0 = std::min(y0,y); y1 = std::max(y1,y);
    }
    if(!(x1 > x0)) { err = "The area can not be transformed to EPSG:" + std::to_string(epsg); return false; }
    if(dst.IsGeographic() && res > 1) res = res / 111320.0;
    g.epsg = epsg;
    g.wkt = WktOf(epsg);
    g.dx = res; g.dy = -res;
    g.west = std::floor(x0 / res) * res;
    g.north = std::ceil(y1 / res) * res;
    g.cols = std::max(1,(int)(std::ceil((x1 - g.west) / res)));
    g.rows = std::max(1,(int)(std::ceil((g.north - y0) / res)));
    return true;
}

// the grid of a map (its rows and columns exactly; its coordinate system needs an EPSG code)
inline bool GridOfMap(const GeoMapf * m, Grid & g, std::string & err)
{
    OGRSpatialReference s;
    std::string wkt = m->projectionstring();
    if(wkt.empty() || s.importFromWkt(wkt.c_str()) != OGRERR_NONE) { err = "The map has no coordinate system"; return false; }
    //(the code of the system, or of a system GDAL recognises as the same)
    const char * code = s.GetAuthorityCode(nullptr);
    if(code == nullptr && s.AutoIdentifyEPSG() == OGRERR_NONE) code = s.GetAuthorityCode(nullptr);
    if(code == nullptr) { err = "The coordinate system of the map has no EPSG code (needed by Copernicus): warp the map to one first"; return false; }
    g.epsg = std::atoi(code);
    g.wkt = wkt;
    g.west = m->west(); g.north = m->north(); g.dx = m->cellSizeX(); g.dy = m->cellSizeY();
    g.cols = m->nrCols(); g.rows = m->nrRows();
    return true;
}

// the request of a part of the grid
inline json Body(const Preset & p, const std::string & type, const std::vector<std::string> & bands, const std::string & from, const std::string & to,
                 const std::map<std::string,std::string> & o, const Grid & g, int c0, int r0, int nc, int nr)
{
    std::string bl, ret;
    for(size_t i = 0; i < bands.size(); i++)
    {
        bl += (i? "," : "") + std::string("\"") + bands[i] + "\"";
        ret += (i? "," : "") + std::string("s.") + bands[i];
    }
    std::string nan;
    for(size_t i = 0; i < bands.size(); i++) nan += (i? "," : "") + std::string("NaN");
    std::string units = o.count("units")? o.at("units") : p.units;
    std::string es = "//VERSION=3\nfunction setup() {\n  return {\n    input: [{ bands: [" + bl + ",\"dataMask\"]" + (units.empty()? std::string() : ", units: \"" + units + "\"") + " }],\n"
                     "    output: { bands: " + std::to_string(bands.size()) + ", sampleType: \"FLOAT32\" }\n  };\n}\n"
                     "function evaluatePixel(s) {\n  return s.dataMask === 0 ? [" + nan + "] : [" + ret + "];\n}\n";
    json d;
    d["type"] = type;
    json f = p.filter.is_object()? p.filter : json::object();
    if(p.time) f["timeRange"] = {{"from",from},{"to",to}};
    if(p.clouds)
    {
        f["maxCloudCoverage"] = o.count("cloud")? std::atof(o.at("cloud").c_str()) : 30.0;
        f["mosaickingOrder"] = o.count("order")? o.at("order") : std::string("leastCC");
    }
    else if(o.count("order")) f["mosaickingOrder"] = o.at("order");
    if(!f.empty()) d["dataFilter"] = f;
    if(p.processing.is_object() && !p.processing.empty())
    {
        json pr = p.processing;
        for(auto & kv : pr.items()) if(kv.value().is_boolean()) kv.value() = kv.value().get<bool>()? "true" : "false";
        if(o.count("resampling")) { pr["upsampling"] = o.at("resampling"); pr["downsampling"] = o.at("resampling"); }
        d["processing"] = pr;
    }
    double x0 = g.west + c0 * g.dx, x1 = g.west + (c0 + nc) * g.dx, y0 = g.north + (r0 + nr) * g.dy, y1 = g.north + r0 * g.dy;
    json b;
    b["input"]["bounds"]["bbox"] = {std::min(x0,x1),std::min(y0,y1),std::max(x0,x1),std::max(y0,y1)};
    b["input"]["bounds"]["properties"]["crs"] = "http://www.opengis.net/def/crs/EPSG/0/" + std::to_string(g.epsg);
    b["input"]["data"] = json::array({d});
    b["output"]["width"] = nc;
    b["output"]["height"] = nr;
    b["output"]["responses"] = json::array({{{"identifier","default"},{"format",{{"type","image/tiff"}}}}});
    b["evalscript"] = es;
    return b;
}

// maps of data for a grid (one per band), from requests of at most tile x tile cells
inline bool Load(const std::string & data, const Grid & g, const std::string & dates, const std::map<std::string,std::string> & o, std::vector<GeoMapf *> & maps,
                 std::vector<std::string> & names, std::string & err, const std::function<bool(double)> & progress = nullptr)
{
    Preset custom;
    const Preset * p = PresetOf(data);
    std::string type = p? p->type : std::string();
    if(o.count("type")) type = o.at("type");
    if(!p)
    {
        if(!o.count("type"))
        {
            err = "No data " + data + ":";
            for(const Preset & x : Presets()) err += " " + x.name;
            err += " (or any collection of the Sentinel Hub with type=<collection>; bands=...)";
            return false;
        }
        custom.name = data; custom.type = type; custom.time = !o.count("notime");
        p = &custom;
    }
    std::vector<std::string> bands = o.count("bands")? fhpar::SplitList(o.at("bands")) : p->defaults;
    if(bands.empty()) { err = "Give the bands: bands=B04,B03,B02"; return false; }
    if(!p->bands.empty()) for(const std::string & b : bands) if(std::find(p->bands.begin(),p->bands.end(),b) == p->bands.end())
    {
        err = data + " has no band " + b + "; it has:";
        for(const std::string & x : p->bands) err += " " + x;
        return false;
    }
    std::string from, to;
    if(p->time && !Dates(dates,from,to,err)) return false;
    std::string token = Token(err);
    if(token.empty()) return false;
    int tile = o.count("tile")? std::clamp(std::atoi(o.at("tile").c_str()),16,2500) : 2500;
    long long cells = (long long)(g.cols) * g.rows;
    if(cells > 400000000LL) { err = "The area has " + std::to_string(cells) + " cells: use a larger cell size (res=) or a smaller area"; return false; }
    std::vector<std::vector<float>> v(bands.size(),std::vector<float>((size_t)(cells),NAN));
    int nt = ((g.cols + tile - 1) / tile) * ((g.rows + tile - 1) / tile), done = 0;
    static std::atomic<int> counter{0};
    for(int r0 = 0; r0 < g.rows; r0 += tile) for(int c0 = 0; c0 < g.cols; c0 += tile)
    {
        int nc = std::min(tile,g.cols - c0), nr = std::min(tile,g.rows - r0);
        json body = Body(*p,type,bands,from,to,o,g,c0,r0,nc,nr);
        fhod::Http h;
        h.method = "POST";
        h.allow_insecure = false;
        h.headers = {"Authorization: Bearer " + token,"Content-Type: application/json","Accept: image/tiff"};
        h.body = body.dump();
        h.timeout = 600;
        std::string out;
        long status = 0;
        if(!fhod::Request(ProcessUrl(),h,&out,"",err,&status))
        {
            if(status == 401 || status == 403) err = "Copernicus refused the request (" + std::to_string(status) + "): check the OAuth client and its quota. " + err;
            else if(status == 400) err = "Copernicus did not understand the request (" + err + "): check bands, dates and the area";
            return false;
        }
        std::string mem = "/vsimem/fhcop_" + std::to_string(counter++) + ".tif";
        VSILFILE * f = VSIFileFromMemBuffer(mem.c_str(),(GByte *)(out.data()),(vsi_l_offset)(out.size()),FALSE);
        if(f) VSIFCloseL(f);
        GDALDataset * ds = (GDALDataset *)(GDALOpen(mem.c_str(),GA_ReadOnly));
        if(ds == nullptr || ds->GetRasterXSize() != nc || ds->GetRasterYSize() != nr || ds->GetRasterCount() < (int)(bands.size()))
        {
            std::string t = out.size() < 400? out : out.substr(0,400);
            if(ds) GDALClose(ds);
            VSIUnlink(mem.c_str());
            err = "The answer of Copernicus is not an image of " + std::to_string(nc) + " x " + std::to_string(nr) + " cells: " + t;
            return false;
        }
        std::vector<float> buf((size_t)(nc) * nr);
        for(size_t k = 0; k < bands.size(); k++)
        {
            CPLErr e = ds->GetRasterBand((int)(k) + 1)->RasterIO(GF_Read,0,0,nc,nr,buf.data(),nc,nr,GDT_Float32,0,0);
            if(e != CE_None) continue;
            for(int r = 0; r < nr; r++) std::copy(buf.begin() + (size_t)(r) * nc,buf.begin() + (size_t)(r + 1) * nc,v[k].begin() + (size_t)(r0 + r) * g.cols + c0);
        }
        GDALClose(ds);
        VSIUnlink(mem.c_str());
        done++;
        if(progress && !progress((double)(done) / nt)) { err = "Cancelled"; return false; }
    }
    for(size_t k = 0; k < bands.size(); k++)
    {
        GeoMapf * m = new GeoMapf(MaskedRaster<float>(g.rows,g.cols,g.north,g.west,g.dx,g.dy),g.wkt,"");
        size_t valid = 0;
        for(int r = 0; r < g.rows; r++) for(int c = 0; c < g.cols; c++)
        {
            float x = v[k][(size_t)(r) * g.cols + c];
            if(std::isfinite(x)) { m->data[r][c] = x; valid++; } else pcr::setMV(m->data[r][c]);
        }
        maps.push_back(m);
        names.push_back(data + " " + bands[k] + (p->time? " " + dates : std::string()));
        v[k].clear(); v[k].shrink_to_fit();
        if(k == 0 && valid == 0) err = "No data of " + data + " for " + dates + " in the area (clouds, or no acquisitions: another period or cloud=)";
    }
    return true;
}

// --- with models of the catalog --------------------------------------------------------------------------------------------

// the Sentinel-2 band of a name of a band of a model (red, green, blue, nir, or B04 ...)
inline std::string S2Band(const std::string & n)
{
    std::string l = fhonnx::Lower(n);
    static const std::map<std::string,std::string> m = {{"blue","B02"},{"green","B03"},{"red","B04"},{"nir","B08"},{"rededge1","B05"},{"rededge2","B06"},{"rededge3","B07"},
        {"nir08","B8A"},{"nir2","B8A"},{"swir1","B11"},{"swir16","B11"},{"swir2","B12"},{"swir22","B12"},{"coastal","B01"},{"wv","B09"},{"cirrus","B10"},{"luminance","B04"}};
    auto it = m.find(l);
    if(it != m.end()) return it->second;
    std::string u = n;
    for(char & c : u) c = (char)(std::toupper((unsigned char)(c)));
    if(u.size() == 2 && u[0] == 'B') u = "B0" + u.substr(1);
    return u;
}

struct ModelRun
{
    std::vector<GeoMapf *> bands;           // the Sentinel-2 bands
    std::vector<fhonnx::Output> outs;      // the results of the model
    std::string report;
};

// the bands of Sentinel-2 that a model needs for a grid, the conversion to its range, the model applied
inline bool Sentinel2Model(const Grid & g, const std::string & dates, const std::string & model, const std::map<std::string,std::string> & o, ModelRun & run, std::string & err,
                           const std::function<bool(double)> & progress = nullptr)
{
    std::string file = fhonnx::ModelFile(model,err);
    if(file.empty()) return false;
    fhonnx::Spec s;
    std::map<std::string,std::string> mo;
    for(auto & kv : o) if(kv.first != "source" && kv.first != "cloud" && kv.first != "order" && kv.first != "stretch" && kv.first != "res" && kv.first != "crs" && kv.first != "tile" && kv.first != "keep_bands") mo[kv.first] = kv.second;
    if(!fhonnx::Resolve(file,mo,s,err)) return false;
    if(s.task == "detection") { err = "Object detection needs images of less than 1 m: Sentinel-2 has 10 m"; return false; }
    if(s.band_names.empty()) { err = "The model does not name its bands (red, green, blue or B02 ...): give bands= in its description or the options"; return false; }
    std::vector<std::string> want;
    for(const std::string & b : s.band_names) want.push_back(S2Band(b));
    //(the source: the quarterly mosaic when it has the bands and the dates are a quarter, else the least cloudy L2A)
    std::string source = o.count("source")? o.at("source") : "";
    if(source.empty())
    {
        bool in_mosaic = true;
        for(const std::string & b : want) if(b != "B02" && b != "B03" && b != "B04" && b != "B08") in_mosaic = false;
        source = in_mosaic && (dates.find('Q') != std::string::npos || dates.find('q') != std::string::npos)? "s2-mosaic" : "s2-l2a";
    }
    std::map<std::string,std::string> lo;
    for(const char * k : {"cloud","order","tile","resampling"}) if(o.count(k)) lo[k] = o.at(k);
    std::string bl;
    for(size_t i = 0; i < want.size(); i++) bl += (i? "," : "") + want[i];
    lo["bands"] = bl;
    std::vector<std::string> names;
    if(!Load(source,g,dates,lo,run.bands,names,err,[&](double f){ return progress? progress(0.5 * f) : true; })) { for(GeoMapf * m : run.bands) delete m; run.bands.clear(); return false; }
    if(!err.empty()) { for(GeoMapf * m : run.bands) delete m; run.bands.clear(); return false; }
    //(reflectance x 10000 to what the model expects: 8-bit colour by a stretch, 0 to 1, or as it is)
    std::string conv = "reflectance x 10000 as it is";
    if(std::isfinite(s.range_hi))
    {
        double stretch = o.count("stretch")? std::atof(o.at("stretch").c_str()) : 2750.0;
        double k = 1.0;
        if(s.range_hi <= 1.5) { k = 1.0 / 10000.0; conv = "reflectance x 10000 to 0-1 (/ 10000)"; }
        else if(s.range_hi <= 300) { k = s.range_hi / stretch; conv = "reflectance to " + std::to_string((int)(s.range_hi)) + " (reflectance x 10000 of " + std::to_string((int)(stretch)) + " and more: the brightest; stretch= to change)"; }
        if(k != 1.0) for(GeoMapf * m : run.bands) for(int r = 0; r < m->nrRows(); r++) for(int c = 0; c < m->nrCols(); c++)
        {
            float & v = m->data[r][c];
            if(pcr::isMV(v)) continue;
            v = (float)(std::clamp(v * k,s.range_lo,s.range_hi));
        }
    }
    std::vector<const GeoMapf *> b(run.bands.begin(),run.bands.end());
    std::string r2;
    if(!fhonnx::Apply(file,b,mo,run.outs,r2,err,[&](double f){ return progress? progress(0.5 + 0.5 * f) : true; })) return false;
    run.report = "Sentinel-2 from " + source + " for " + dates + " (" + bl + "; " + conv + "), " + std::to_string(g.cols) + " x " + std::to_string(g.rows) + " cells\n" + r2;
    return true;
}

// --- script functions ---------------------------------------------------------------------------------------------------

inline std::map<std::string,std::string> Opts(const std::string & t) { return fhonnx::Opts(t); }
inline int EpsgOf(const std::map<std::string,std::string> & o)
{
    if(!o.count("crs")) return 0;
    std::string c = o.at("crs");
    size_t q = c.find(':');
    return std::atoi((q == std::string::npos? c : c.substr(q + 1)).c_str());
}

inline bool CopernicusLogin(const std::string & id, const std::string & secret)
{
    Login(id,secret);
    std::string err;
    if(Token(err).empty()) { ScriptSetException("CopernicusLogin: " + err); return false; }
    return true;
}
inline std::string CopernicusData()
{
    std::ostringstream o;
    for(const Preset & p : Presets())
    {
        o << p.name << "\t" << p.title << "\tbands:";
        for(const std::string & b : p.bands) o << " " << b;
        o << "\n";
    }
    std::string err;
    bool have = !(Env("FH_CDSE_CLIENT_ID").empty() && Acc().id.empty());
    o << (have? "An OAuth client is set." : "No OAuth client yet: CopernicusLogin(id, secret) or FH_CDSE_CLIENT_ID and FH_CDSE_CLIENT_SECRET.") << "\n";
    return o.str();
}
inline CScriptArray * MapsArray(std::vector<GeoMapf *> & m) { return fhgisapi::Array(m); }

inline CScriptArray * CopernicusLoad(const std::string & data, const BoundingBox & area, const std::string & dates, const std::string & options)
{
    std::map<std::string,std::string> o = Opts(options);
    const Preset * p = PresetOf(data);
    Grid g;
    std::string err;
    double res = o.count("res")? std::atof(o["res"].c_str()) : (p? p->res : 10.0);
    if(!GridOfRegion(area,res,EpsgOf(o),g,err)) { ScriptSetException("CopernicusLoad: " + err); return nullptr; }
    std::vector<GeoMapf *> maps;
    std::vector<std::string> names;
    if(!Load(data,g,dates,o,maps,names,err)) { for(GeoMapf * m : maps) delete m; ScriptSetException("CopernicusLoad: " + err); return nullptr; }
    if(!err.empty()) AS_PRINT_STRING("Warning: " + err);
    return MapsArray(maps);
}
inline CScriptArray * CopernicusLoadFor(const std::string & data, const GeoMapf * domain, const std::string & dates, const std::string & options)
{
    Grid g;
    std::string err;
    if(!GridOfMap(domain,g,err)) { ScriptSetException("CopernicusLoadFor: " + err); return nullptr; }
    std::vector<GeoMapf *> maps;
    std::vector<std::string> names;
    if(!Load(data,g,dates,Opts(options),maps,names,err)) { for(GeoMapf * m : maps) delete m; ScriptSetException("CopernicusLoadFor: " + err); return nullptr; }
    if(!err.empty()) AS_PRINT_STRING("Warning: " + err);
    return MapsArray(maps);
}
inline CScriptArray * ModelResult(ModelRun & run, bool keep)
{
    std::vector<GeoMapf *> m;
    for(fhonnx::Output & x : run.outs) if(x.map) m.push_back(x.map);
    if(keep) for(GeoMapf * b : run.bands) m.push_back(b); else for(GeoMapf * b : run.bands) delete b;
    if(!run.report.empty()) AS_PRINT_STRING(run.report.back() == '\n'? run.report.substr(0,run.report.size() - 1) : run.report);
    return MapsArray(m);
}
inline CScriptArray * Sentinel2ModelArea(const BoundingBox & area, const std::string & dates, const std::string & model, const std::string & options)
{
    std::map<std::string,std::string> o = Opts(options);
    Grid g;
    std::string err;
    if(!GridOfRegion(area,o.count("res")? std::atof(o["res"].c_str()) : 10.0,EpsgOf(o),g,err)) { ScriptSetException("Sentinel2Model: " + err); return nullptr; }
    ModelRun run;
    if(!Sentinel2Model(g,dates,model,o,run,err)) { for(GeoMapf * b : run.bands) delete b; ScriptSetException("Sentinel2Model: " + err); return nullptr; }
    return ModelResult(run,o.count("keep_bands") && o["keep_bands"] != "false");
}
inline CScriptArray * Sentinel2ModelFor(const GeoMapf * domain, const std::string & dates, const std::string & model, const std::string & options)
{
    std::map<std::string,std::string> o = Opts(options);
    Grid g;
    std::string err;
    if(!GridOfMap(domain,g,err)) { ScriptSetException("Sentinel2Model: " + err); return nullptr; }
    //(the bands at 10 m over the extent of the domain, unless res= is given: the model works at its own cell size)
    double res = o.count("res")? std::atof(o["res"].c_str()) : 10.0;
    if(std::fabs(std::fabs(g.dx) - res) > 1e-6 && !(g.epsg == 4326))
    {
        double x1 = g.west + g.cols * g.dx, y1 = g.north + g.rows * g.dy;
        g.dx = res; g.dy = -res;
        g.cols = std::max(1,(int)(std::ceil((x1 - g.west) / res)));
        g.rows = std::max(1,(int)(std::ceil((g.north - y1) / res)));
    }
    ModelRun run;
    if(!Sentinel2Model(g,dates,model,o,run,err)) { for(GeoMapf * b : run.bands) delete b; ScriptSetException("Sentinel2Model: " + err); return nullptr; }
    return ModelResult(run,o.count("keep_bands") && o["keep_bands"] != "false");
}

} // namespace fhcop

// --- tools and script functions ------------------------------------------------------------------------------------------------

// (defined in fhcopernicus.cpp: the tools are registered in one file, not compiled in every file that includes
// this one)
void FHRegisterCopernicusTools();

inline void FHRegisterCopernicusScripting(const FHScriptReg & reg)
{
    using namespace fhcop;
    const char * c = "Open data/Copernicus";
    reg("bool CopernicusLogin(const string &in client_id, const string &in client_secret)",FH_SCRIPT_PTR_FUNCTION(CopernicusLogin),c,
        "Signs in with an OAuth client of your Copernicus Data Space account (dashboard of the account > OAuth clients); also the variables FH_CDSE_CLIENT_ID and FH_CDSE_CLIENT_SECRET.");
    reg("string CopernicusData()",FH_SCRIPT_PTR_FUNCTION(CopernicusData),c,"The data of Copernicus that can be loaded (name, what it is, its bands), and whether an OAuth client is set.");
    reg("array<Map@>@ CopernicusLoad(const string &in data, const Region &in area, const string &in dates, const string &in options = \"\")",FH_SCRIPT_PTR_FUNCTION(CopernicusLoad),c,
        "Maps of Copernicus data (s2-mosaic, s2-l2a, s2-l1c, s1-grd, dem, dem90) for an area in degrees (west, east, south, north), in UTM of its middle (crs=EPSG:xxxx for another): one map per band. "
        "Dates: 2024-Q2, 2024-06, 2024, 2024-06-15 or a/b. Options: bands=B04,B03,B02, res= (m), cloud= (%), order=leastCC or mostRecent, type= and bands= for any other collection.");
    reg("array<Map@>@ CopernicusLoadFor(const string &in data, const Map &in domain, const string &in dates, const string &in options = \"\")",FH_SCRIPT_PTR_FUNCTION(CopernicusLoadFor),c,
        "Maps of Copernicus data on the grid of a map (its coordinate system, cells, rows and columns exactly).");
    reg("array<Map@>@ Sentinel2Model(const Region &in area, const string &in dates, const string &in model, const string &in options = \"\")",FH_SCRIPT_PTR_FUNCTION(Sentinel2ModelArea),"AI models",
        "Sentinel-2 for an area (degrees) with a model of the catalog of models in one step: land use (eurosat-rgb), super resolution (s2-esrgan-x4, s2-carn-x2), ... The bands the model needs, "
        "from the quarterly mosaic (dates a quarter: 2024-Q2) or the least cloudy L2A scenes, converted to its range (stretch= for 8-bit colour models). Options: source=, cloud=, keep_bands=true, output=all, and the options of OnnxApply.");
    reg("array<Map@>@ Sentinel2Model(const Map &in domain, const string &in dates, const string &in model, const string &in options = \"\")",FH_SCRIPT_PTR_FUNCTION(Sentinel2ModelFor),"AI models",
        "As Sentinel2Model for an area, over the extent of a domain map (at 10 m, or res=; the coordinate system of the map).");
}

#endif // FHCOPERNICUS_H
