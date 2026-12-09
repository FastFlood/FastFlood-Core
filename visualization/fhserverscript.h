#ifndef FHSERVERSCRIPT_H
#define FHSERVERSCRIPT_H

/*
 * The web server and dashboards in scripts (fhserver.h): ServeStart, ServeMap, ServeShapes, ServeFolder, ServeHandler,
 * ServeWait, ServeStop; Dashboard, DashboardValue, DashboardText, DashboardChart, DashboardTable, DashboardMap,
 * DashboardSlider, DashboardButton, DashboardSelect, DashboardRemove, DashboardUrl.
 * The data is copied when it is served (later changes in the script need another ServeMap). Maps are put in web
 * mercator once (GDAL), so tiles are quick.
 */

#include <string>
#include <vector>
#include <map>
#include <memory>
#include <sstream>
#include "fhserver.h"
#include "fhscheduler.h"
#include "fhgisanalysis.h"
#include "fhparallel.h"
#include "../io/iogdalshape.h"
#include "../algorithms/rasteralgorithms/vectorwarp.h"
#include "gdal_priv.h"
#include "gdalwarper.h"
#include "cpl_vsi.h"
#include "../external/json/json.hpp"
#include "fhscriptcall.h"

namespace fhsrvs
{

using json = nlohmann::json;

inline std::map<std::string,std::string> Opts(const std::string & text)
{
    std::map<std::string,std::string> o;
    std::stringstream ss(text);
    std::string p;
    while(std::getline(ss,p,';'))
    {
        size_t e = p.find('=');
        std::string k = p.substr(0,e), v = e == std::string::npos? "true" : p.substr(e + 1);
        k.erase(0,k.find_first_not_of(" ")); k.erase(k.find_last_not_of(" ") + 1);
        v.erase(0,v.find_first_not_of(" ")); v.erase(v.find_last_not_of(" ") + 1);
        if(!k.empty()) o[k] = v;
    }
    return o;
}
inline bool Flag(const std::map<std::string,std::string> & o, const std::string & k, bool def) { auto it = o.find(k); if(it == o.end()) return def; return !(it->second == "false" || it->second == "0" || it->second == "no"); }

// --- colors ---------------------------------------------------------------------------------------------------------------

inline bool Hex(const std::string & s, std::array<unsigned char,4> & c)
{
    if(s.size() != 7 && s.size() != 9) return false;
    if(s[0] != '#') return false;
    unsigned v[4] = {0,0,0,255};
    for(size_t k = 0; k < (s.size() - 1) / 2; k++) v[k] = (unsigned)(std::stoul(s.substr(1 + 2 * k,2),nullptr,16));
    c = {(unsigned char)(v[0]),(unsigned char)(v[1]),(unsigned char)(v[2]),(unsigned char)(v[3])};
    return true;
}
inline std::vector<std::array<unsigned char,4>> Lut(const std::string & spec, double opacity)
{
    static const std::map<std::string,std::vector<std::string>> ramps = {
        {"viridis",{"#440154","#3b528b","#21918c","#5ec962","#fde725"}},{"magma",{"#000004","#51127c","#b73779","#fc8961","#fcfdbf"}},
        {"blues",{"#f7fbff","#c6dbef","#6baed6","#2171b5","#08306b"}},{"reds",{"#fff5f0","#fcbba1","#fb6a4a","#cb181d","#67000d"}},
        {"greens",{"#f7fcf5","#c7e9c0","#74c476","#238b45","#00441b"}},{"greys",{"#ffffff","#bdbdbd","#737373","#252525","#000000"}},
        {"spectral",{"#2b83ba","#abdda4","#ffffbf","#fdae61","#d7191c"}},{"terrain",{"#1a9850","#a6d96a","#fee08b","#a6611a","#ffffff"}},
        {"flood",{"#c6e2ff","#6baed6","#2171b5","#08519c","#08306b"}},{"risk",{"#1a9641","#a6d96a","#ffffbf","#fdae61","#d7191c"}}};
    std::vector<std::array<unsigned char,4>> stops;
    auto it = ramps.find(spec.empty()? "viridis" : spec);
    std::vector<std::string> names;
    if(it != ramps.end()) names = it->second;
    else { std::stringstream ss(spec); std::string c; while(std::getline(ss,c,',')) names.push_back(c); }
    for(const std::string & n : names) { std::array<unsigned char,4> c; if(Hex(n,c)) stops.push_back(c); }
    if(stops.size() < 2) { stops.clear(); for(const std::string & n : ramps.at("viridis")) { std::array<unsigned char,4> c; Hex(n,c); stops.push_back(c); } }
    std::vector<std::array<unsigned char,4>> lut(256);
    for(int i = 0; i < 256; i++)
    {
        double t = i / 255.0 * (stops.size() - 1);
        size_t k = std::min(stops.size() - 2,(size_t)(t));
        double f = t - k;
        for(int c = 0; c < 4; c++) lut[(size_t)(i)][(size_t)(c)] = (unsigned char)(std::lround(stops[k][(size_t)(c)] * (1 - f) + stops[k + 1][(size_t)(c)] * f));
        lut[(size_t)(i)][3] = (unsigned char)(std::lround(lut[(size_t)(i)][3] * std::max(0.0,std::min(1.0,opacity))));
    }
    return lut;
}

// --- publishing -----------------------------------------------------------------------------------------------------------

// a map in web mercator with colors (style: colors=viridis or #rrggbb,...; min=; max=; opacity=)
inline std::shared_ptr<fhserve::Raster> RasterOf(const GeoMapf * m, const std::string & style, std::string & err)
{
    GeoProjection p = GeoProjection::FromString(m->projectionstring());
    if(!p.IsValid() || p.IsGeneric()) { err = "The map needs a coordinate system to be served as tiles"; return nullptr; }
    GDALDriver * mem = GetGDALDriverManager()->GetDriverByName("MEM");
    GDALDataset * src = mem? mem->Create("",m->nrCols(),m->nrRows(),1,GDT_Float32,nullptr) : nullptr;
    if(src == nullptr) { err = "No memory"; return nullptr; }
    double gt[6] = {m->west(),m->cellSizeX(),0,m->north(),0,m->cellSizeY()};
    src->SetGeoTransform(gt);
    std::string wkt = m->projectionstring();
    src->SetProjection(wkt.c_str());
    GDALRasterBand * b = src->GetRasterBand(1);
    b->SetNoDataValue(-3.4e38);
    std::vector<float> row((size_t)(m->nrCols()));
    for(int r = 0; r < m->nrRows(); r++)
    {
        for(int c = 0; c < m->nrCols(); c++) { float v = m->data[r][c]; row[(size_t)(c)] = (pcr::isMV(v) || !std::isfinite(v))? -3.4e38f : v; }
        if(b->RasterIO(GF_Write,0,r,m->nrCols(),1,row.data(),m->nrCols(),1,GDT_Float32,0,0) != CE_None) { GDALClose(src); err = "No memory"; return nullptr; }
    }
    OGRSpatialReference merc;
    merc.importFromEPSG(3857);
    char * mwkt = nullptr;
    merc.exportToWkt(&mwkt);
    GDALDatasetH vrt = GDALAutoCreateWarpedVRT(src,wkt.c_str(),mwkt,GRA_NearestNeighbour,0.125,nullptr);
    CPLFree(mwkt);
    if(vrt == nullptr) { GDALClose(src); err = "The map can not be put in web mercator"; return nullptr; }
    auto r = std::make_shared<fhserve::Raster>();
    r->w = GDALGetRasterXSize(vrt);
    r->h = GDALGetRasterYSize(vrt);
    if((double)(r->w) * r->h > 2.5e8) { GDALClose(vrt); GDALClose(src); err = "The map is too large to serve (more than 250 million cells in web mercator)"; return nullptr; }
    GDALGetGeoTransform(vrt,r->gt);
    r->v.resize((size_t)(r->w) * r->h);
    GDALRasterBandH vb = GDALGetRasterBand(vrt,1);
    GDALSetRasterNoDataValue(vb,-3.4e38);
    CPLErr e = GDALRasterIO(vb,GF_Read,0,0,r->w,r->h,r->v.data(),r->w,r->h,GDT_Float32,0,0);
    GDALClose(vrt);
    GDALClose(src);
    if(e != CE_None) { err = "The map can not be put in web mercator"; return nullptr; }
    std::vector<float> sample;
    for(float & v : r->v) { if(v < -3e38f || !std::isfinite(v)) v = NAN; else if(sample.size() < 2000000) sample.push_back(v); }
    std::map<std::string,std::string> o = Opts(style);
    if(sample.empty()) { err = "The map has no values"; return nullptr; }
    std::sort(sample.begin(),sample.end());
    r->vmin = o.count("min")? std::atof(o["min"].c_str()) : sample[(size_t)(0.02 * (sample.size() - 1))];
    r->vmax = o.count("max")? std::atof(o["max"].c_str()) : sample[(size_t)(0.98 * (sample.size() - 1))];
    if(!(r->vmax > r->vmin)) r->vmax = r->vmin + 1;
    r->lut = Lut(o.count("colors")? o["colors"] : "",o.count("opacity")? std::atof(o["opacity"].c_str()) : 1.0);
    const double R = 6378137.0, D = 180.0 / 3.14159265358979;
    double x0 = r->gt[0], x1 = r->gt[0] + r->w * r->gt[1], y1 = r->gt[3], y0 = r->gt[3] + r->h * r->gt[5];
    r->west = x0 / R * D; r->east = x1 / R * D;
    r->south = (2 * std::atan(std::exp(y0 / R)) - 3.14159265358979 / 2) * D;
    r->north = (2 * std::atan(std::exp(y1 / R)) - 3.14159265358979 / 2) * D;
    return r;
}

inline bool ServeMap(const std::string & name, const GeoMapf * m, const std::string & style)
{
    if(m == nullptr) { ScriptSetException("No map"); return false; }
    std::string err;
    std::shared_ptr<fhserve::Raster> r = RasterOf(m,style,err);
    if(!r) { ScriptSetException(err); return false; }
    fhserve::PublishRaster(name,r);
    return true;
}

// shapes as GeoJSON in longitude and latitude (style for dashboards: color, weight, fillColor, fillOpacity, ...)
inline bool ServeShapes(const std::string & name, const ShapeFile * s, const std::string & style)
{
    if(s == nullptr) { ScriptSetException("No shapes"); return false; }
    ShapeFile * sf = const_cast<ShapeFile *>(s);
    ShapeFile * w = sf;
    bool warped = false;
    GeoProjection p = sf->GetProjection();
    if(p.IsValid() && !p.IsGeneric() && !p.IsEqualTo(GeoProjection::GetFromEPSG(4326))) { w = VectorWarp(sf,GeoProjection::GetFromEPSG(4326)); warped = true; }
    if(w == nullptr) { ScriptSetException("The shapes can not be put in longitude and latitude"); return false; }
    static std::atomic<long> n{0};
    std::string f = "/vsimem/fhserve_shapes_" + std::to_string(n++) + ".geojson";
    try { SaveVector(w,f,"GeoJSON"); } catch(...) { }
    BoundingBox bb = w->GetBoundingBox();
    if(warped) { w->Destroy(); delete w; }
    vsi_l_offset len = 0;
    GByte * buf = VSIGetMemFileBuffer(f.c_str(),&len,FALSE);
    std::string text = buf? std::string((const char *)(buf),(size_t)(len)) : std::string();
    VSIUnlink(f.c_str());
    if(text.empty()) { ScriptSetException("The shapes can not be written as GeoJSON"); return false; }
    json st = json::object();
    for(auto & kv : Opts(style))
    {
        char * e = nullptr;
        double v = std::strtod(kv.second.c_str(),&e);
        if(e != kv.second.c_str() && *e == 0) st[kv.first] = v; else st[kv.first] = kv.second;
    }
    fhserve::PublishGeoJson(name,text,st.dump(),{bb.GetMinX(),bb.GetMinY(),bb.GetMaxX(),bb.GetMaxY()});
    return true;
}

inline bool ServeFolder(const std::string & folder, const std::string & prefix)
{
    std::string err;
    if(!fhserve::PublishFolder(prefix,fhgisapi::ScriptPath(folder),err)) { ScriptSetException(err); return false; }
    return true;
}

// --- callbacks of the script -------------------------------------------------------------------------------------------

struct Callbacks
{
    std::map<std::string,asIScriptFunction *> handlers, controls;
    asIScriptModule * module = nullptr;
};
inline Callbacks & CB() { static Callbacks c; return c; }

// the functions of another (ended) script are released
inline void Own()
{
    asIScriptModule * m = fhsched::ActiveModule();
    Callbacks & c = CB();
    if(c.module == m) return;
    for(auto & kv : c.handlers) kv.second->Release();
    for(auto & kv : c.controls) kv.second->Release();
    c.handlers.clear();
    c.controls.clear();
    fhserve::ClearScriptParts();
    c.module = m;
}

inline bool ServeStart(int port, const std::string & options)
{
    std::map<std::string,std::string> o = Opts(options);
    fhserve::Options so;
    so.port = port;
    so.bind = o.count("bind")? o["bind"] : (Flag(o,"public",false)? "0.0.0.0" : "127.0.0.1");
    so.token = o.count("token")? o["token"] : "";
    //(token=none or open=true: no token, for this computer only)
    so.open = so.token == "none" || Flag(o,"open",false);
    if(so.token == "none") so.token.clear();
    //(cors=true: any web page may read the data; cors=<origins>: these pages may also use handlers and controls)
    auto list = [](const std::string & v)
    {
        std::vector<std::string> out;
        std::stringstream ss(v);
        std::string t;
        while(std::getline(ss,t,','))
        {
            t.erase(0,t.find_first_not_of(" "));
            t.erase(t.find_last_not_of(" ") + 1);
            if(!t.empty()) out.push_back(t);
        }
        return out;
    };
    if(o.count("cors") && (o["cors"].find("://") != std::string::npos))
    {
        so.cors_origins = list(o["cors"]);
    }else
    {
        so.cors = Flag(o,"cors",false);
    }
    if(o.count("cors_origins")) so.cors_origins = list(o["cors_origins"]);
    if(o.count("allow")) so.allow = list(o["allow"]);
    if(o.count("hosts")) so.hosts = list(o["hosts"]);
    so.threads = o.count("threads")? std::atoi(o["threads"].c_str()) : 8;
    if(o.count("max_requests")) so.max_requests = std::atoi(o["max_requests"].c_str());
    bool local = so.bind == "127.0.0.1" || so.bind == "localhost" || so.bind == "::1";
    if(!local && so.open) { ScriptSetException("A server that other computers can reach always needs a token (token=<at least 16 characters>, or leave it out for a random one: ServeToken())"); return false; }
    std::string err;
    if(!fhserve::Start(so,err)) { ScriptSetException(err); return false; }
    return true;
}

inline void ServeHandler(const std::string & name, asIScriptFunction * f)
{
    Own();
    for(char c : name) if(!(std::isalnum((unsigned char)(c)) || c == '_' || c == '-')) { if(f) f->Release(); ScriptSetException("A handler name has letters, digits, - and _"); return; }
    Callbacks & c = CB();
    if(c.handlers.count(name)) c.handlers[name]->Release();
    if(f == nullptr) { c.handlers.erase(name); fhserve::AllowHandler(name,false); return; }
    c.handlers[name] = f;
    fhserve::AllowHandler(name,true);
}

// a script function with two strings, returning a string or nothing
inline bool Call(asIScriptFunction * f, const std::string & a, const std::string & b, std::string * out, std::string & err)
{
    asIScriptContext * ctx = asGetActiveContext();
    if(ctx == nullptr || ctx->PushState() < 0) { err = "The function can not be called here"; return false; }
    bool ok = false;
    std::string sa = a, sb = b;
    if(ctx->Prepare(f) >= 0)
    {
        ctx->SetArgObject(0,&sa);
        ctx->SetArgObject(1,&sb);
        int r = ctx->Execute();
        if(r == asEXECUTION_FINISHED) { if(out) { std::string * s = (std::string *)(ctx->GetReturnObject()); *out = s? *s : ""; } ok = true; }
        else if(r == asEXECUTION_EXCEPTION) err = std::string(ctx->GetExceptionString()? ctx->GetExceptionString() : "error") + " (line " + std::to_string(ctx->GetExceptionLineNumber()) + ")";
        else err = fhpar::StopRequested()? "Stopped" : "The function did not finish";
    }else err = "The function could not be prepared";
    ctx->PopState();
    return ok;
}

// handles the requests of the server and runs the schedules until hours have passed (0: until stopped); returns the
// number of requests and runs
inline int ServeWait(double hours)
{
    Own();
    auto t0 = std::chrono::steady_clock::now();
    int n = 0;
    while(!fhpar::StopRequested())
    {
        if(hours > 0 && std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() > hours * 3600.0) break;
        std::string err;
        int due = fhsched::RunDue(err);
        if(due < 0) { ScriptSetException("Scheduled function: " + err); return n; }
        n += due;
        fhserve::Pending p;
        if(!fhserve::Take(p,200)) continue;
        n++;
        Callbacks & c = CB();
        if(p.kind == "handler")
        {
            auto it = c.handlers.find(p.name);
            if(it == c.handlers.end()) { p.reply(404,"No handler " + p.name,"text/plain"); continue; }
            std::string out;
            if(Call(it->second,p.body,p.query,&out,err))
            {
                std::string t = !out.empty() && (out[0] == '{' || out[0] == '[')? "application/json" : (out.rfind("<",0) == 0? "text/html; charset=utf-8" : "text/plain; charset=utf-8");
                p.reply(200,out,t);
            }else
            {
                p.reply(500,err,"text/plain");
                if(err == "Stopped") break;
            }
        }else if(p.kind == "control")
        {
            auto it = c.controls.find(p.dash + "\n" + p.name);
            if(it == c.controls.end()) { p.reply(404,"No control","text/plain"); continue; }
            if(Call(it->second,p.name,p.value,nullptr,err)) p.reply(200,"ok","text/plain");
            else { p.reply(500,err,"text/plain"); if(err == "Stopped") break; }
        }
    }
    return n;
}

inline void ServeStop()
{
    fhserve::Stop();
}
inline std::string ServeUrl() { return fhserve::Url(); }
inline std::string ServeToken() { return fhserve::Token(); }
inline bool ServeRemove(const std::string & name) { return fhserve::Unpublish(name); }

// --- dashboards ----------------------------------------------------------------------------------------------------------------

inline bool Id(const std::string & id)
{
    if(id.empty() || id.size() > 64) { ScriptSetException("A dashboard id has 1 to 64 letters, digits, - and _"); return false; }
    for(char c : id) if(!(std::isalnum((unsigned char)(c)) || c == '_' || c == '-')) { ScriptSetException("A dashboard id has letters, digits, - and _"); return false; }
    return true;
}
inline int Width(const std::map<std::string,std::string> & o) { auto it = o.find("width"); return it == o.end()? 1 : std::atoi(it->second.c_str()); }

inline void Dashboard(const std::string & id, const std::string & title) { if(Id(id)) fhserve::Dashboard(id,title,""); }
inline void DashboardValue(const std::string & id, const std::string & name, const std::string & value, const std::string & options)
{
    if(!Id(id)) return;
    auto o = Opts(options);
    json j = {{"value",value},{"unit",o.count("unit")? o["unit"] : ""},{"color",o.count("color")? o["color"] : ""}};
    fhserve::Widget(id,name,"value",j.dump(),Width(o));
}
inline void DashboardText(const std::string & id, const std::string & name, const std::string & text, const std::string & options)
{
    if(!Id(id)) return;
    fhserve::Widget(id,name,"text",json({{"text",text}}).dump(),Width(Opts(options)));
}
inline void DashboardChart(const std::string & id, const std::string & name, const std::string & csv, const std::string & options)
{
    if(!Id(id)) return;
    auto o = Opts(options);
    json j = {{"csv",csv},{"type",o.count("type")? o["type"] : "line"},{"xlabel",o.count("xlabel")? o["xlabel"] : ""},{"options",options}};
    fhserve::Widget(id,name,"chart",j.dump(),Width(o) == 1 && !o.count("width")? 2 : Width(o));
}
inline void DashboardTable(const std::string & id, const std::string & name, const std::string & csv, const std::string & options)
{
    if(!Id(id)) return;
    auto o = Opts(options);
    fhserve::Widget(id,name,"table",json({{"csv",csv}}).dump(),o.count("width")? Width(o) : 2);
}
inline void DashboardMap(const std::string & id, const std::string & name, const std::string & layers, const std::string & options)
{
    if(!Id(id)) return;
    auto o = Opts(options);
    json ls = json::array();
    std::vector<std::string> served = fhserve::Published();
    std::stringstream ss(layers);
    std::string l;
    while(std::getline(ss,l,','))
    {
        l.erase(0,l.find_first_not_of(" ")); l.erase(l.find_last_not_of(" ") + 1);
        if(l.empty()) continue;
        if(std::find(served.begin(),served.end(),l) == served.end()) { ScriptSetException("Serve " + l + " first (ServeMap or ServeShapes)"); return; }
        ls.push_back({{"name",l}});
    }
    //(the type, bounds and style of the layers: from the server)
    fhserve::Widget(id,name,"map",json({{"layers",ls},{"basemap",o.count("basemap")? o["basemap"] : "osm"}}).dump(),o.count("width")? Width(o) : 2);
}
inline void Control(const std::string & id, const std::string & name, const std::string & kind, const json & data, asIScriptFunction * f, int width)
{
    Own();
    if(!Id(id)) { if(f) f->Release(); return; }
    Callbacks & c = CB();
    std::string key = id + "\n" + name;
    if(c.controls.count(key)) c.controls[key]->Release();
    if(f) { c.controls[key] = f; fhserve::AllowControl(id,name,true); }
    else { c.controls.erase(key); fhserve::AllowControl(id,name,false); }
    fhserve::Widget(id,name,kind,data.dump(),width);
}
inline void DashboardSlider(const std::string & id, const std::string & name, double mn, double mx, double value, double step, asIScriptFunction * f)
{
    Control(id,name,"slider",{{"min",mn},{"max",mx},{"value",value},{"step",step > 0? step : (mx - mn) / 100.0}},f,1);
}
inline void DashboardButton(const std::string & id, const std::string & name, const std::string & label, asIScriptFunction * f)
{
    Control(id,name,"button",{{"label",label}},f,1);
}
inline void DashboardSelect(const std::string & id, const std::string & name, const std::string & choices, const std::string & value, asIScriptFunction * f)
{
    json ch = json::array();
    std::stringstream ss(choices);
    std::string c;
    while(std::getline(ss,c,',')) ch.push_back(c);
    Control(id,name,"select",{{"choices",ch},{"value",value}},f,1);
}
inline bool DashboardRemove(const std::string & id, const std::string & name)
{
    Callbacks & c = CB();
    auto it = c.controls.find(id + "\n" + name);
    if(it != c.controls.end()) { it->second->Release(); c.controls.erase(it); fhserve::AllowControl(id,name,false); }
    return fhserve::RemoveWidget(id,name);
}
inline std::string DashboardUrl(const std::string & id)
{
    std::string u = fhserve::Url();
    return u.empty()? std::string() : u + "/dash/" + id;
}

} // namespace fhsrvs

inline void FHRegisterServerScripting(asIScriptEngine * engine, const FHScriptReg & reg)
{
    using namespace fhsrvs;
    engine->RegisterFuncdef("string ServeHandlerFunction(const string &in body, const string &in query)");
    engine->RegisterFuncdef("void DashboardControlFunction(const string &in control, const string &in value)");
    const char * cs = "Server";
    reg("bool ServeStart(int port = 8080, const string &in options = \"\")",FH_SCRIPT_PTR_FUNCTION(ServeStart),cs,"Starts the web server of the program: map tiles, WMS, OGC API Features, files, handlers and dashboards of this script. Options: token=<secret> (needed for every request; left out: a random one, see ServeToken; token=none: no token, this computer only), public=true (other computers can connect, with a token of at least 16 characters), allow=<addresses and ranges, a.b.c.d/n, comma separated> (who may connect), hosts=<names> (names of a proxy in front of it), cors=true (any web page may read tiles, maps, features and files), cors=<origins> (these web pages may also call handlers and controls), threads=8, max_requests=3000 (per address per minute). Only this computer can connect by default; requests of other web pages are refused.");
    reg("void ServeStop()",FH_SCRIPT_PTR_FUNCTION(ServeStop),cs,"Stops the web server.");
    reg("string ServeToken()",FH_SCRIPT_PTR_FUNCTION(ServeToken),cs,"The token of the requests to the server (the one given, or the random one made at the start; empty: no token or not running). Send it as the header Authorization: Bearer <token>, or for reading as ?token=<token>.");
    reg("string ServeUrl()",FH_SCRIPT_PTR_FUNCTION(ServeUrl),cs,"The address of the server, without a / at the end (http://127.0.0.1:8080; empty: not running): ServeUrl() + \"/tiles/name/{z}/{x}/{y}.png\".");
    reg("bool ServeMap(const string &in name, const Map &in map, const string &in style = \"\")",FH_SCRIPT_PTR_FUNCTION(ServeMap),cs,"Serves a map as tiles (/tiles/<name>/{z}/{x}/{y}.png) and in the WMS. Style: colors=viridis, magma, blues, reds, greens, greys, spectral, terrain, flood, risk or #rrggbb,#rrggbb,...; min=; max=; opacity=. A copy is served: serve it again after a change.");
    reg("bool ServeShapes(const string &in name, const Shapes &in shapes, const string &in style = \"\")",FH_SCRIPT_PTR_FUNCTION(ServeShapes),cs,"Serves shapes as GeoJSON (OGC API Features: /collections/<name>/items). Style for dashboards: color=#rrggbb; weight=2; fillColor=; fillOpacity=0.4; radius=5.");
    reg("bool ServeFolder(const string &in folder, const string &in prefix = \"files\")",FH_SCRIPT_PTR_FUNCTION(ServeFolder),cs,"Serves the files of a folder read-only under /files/<prefix>/ (with range requests: cloud optimized GeoTIFFs).");
    reg("bool ServeRemove(const string &in name)",FH_SCRIPT_PTR_FUNCTION(ServeRemove),cs,"Stops serving a map or shapes.");
    reg("void ServeHandler(const string &in name, ServeHandlerFunction@ f)",FH_SCRIPT_PTR_FUNCTION(ServeHandler),cs,"A function that answers /api/<name> (GET or POST) with the body and query of the request; it returns the answer (JSON, HTML or text). It runs while the script waits in ServeWait.");
    reg("int ServeWait(double hours = 0)",FH_SCRIPT_PTR_FUNCTION(ServeWait),cs,"Answers the requests of handlers and dashboard controls and runs the schedules, until the hours have passed (0: until the script is stopped); returns the number of requests and runs.");
    const char * cd = "Server/Dashboards";
    reg("void Dashboard(const string &in id, const string &in title)",FH_SCRIPT_PTR_FUNCTION(Dashboard),cd,"A dashboard at /dash/<id> of the server: its parts are added and changed by the functions Dashboard...; open pages show changes within a second.");
    reg("void DashboardValue(const string &in id, const string &in name, const string &in value, const string &in options = \"\")",FH_SCRIPT_PTR_FUNCTION(DashboardValue),cd,"A value (a number or text) on a dashboard. Options: unit=; color=#rrggbb; width=1 to 4.");
    reg("void DashboardText(const string &in id, const string &in name, const string &in text, const string &in options = \"\")",FH_SCRIPT_PTR_FUNCTION(DashboardText),cd,"Text on a dashboard.");
    reg("void DashboardChart(const string &in id, const string &in name, const string &in csv, const string &in options = \"\")",FH_SCRIPT_PTR_FUNCTION(DashboardChart),cd,"A chart of CSV (the first column x, the others series). Options: type=line or bar; logx; xlabel=; width=.");
    reg("void DashboardTable(const string &in id, const string &in name, const string &in csv, const string &in options = \"\")",FH_SCRIPT_PTR_FUNCTION(DashboardTable),cd,"A table of CSV.");
    reg("void DashboardMap(const string &in id, const string &in name, const string &in layers, const string &in options = \"\")",FH_SCRIPT_PTR_FUNCTION(DashboardMap),cd,"A map of served maps and shapes (names separated by commas) over OpenStreetMap (basemap=none: without). The page needs the internet for the map library (Leaflet) and the basemap.");
    reg("void DashboardSlider(const string &in id, const string &in name, double min, double max, double value, double step, DashboardControlFunction@ f)",FH_SCRIPT_PTR_FUNCTION(DashboardSlider),cd,"A slider; f(name, value) runs (in ServeWait) when it is moved.");
    reg("void DashboardButton(const string &in id, const string &in name, const string &in label, DashboardControlFunction@ f)",FH_SCRIPT_PTR_FUNCTION(DashboardButton),cd,"A button; f(name, \"1\") runs when it is pressed.");
    reg("void DashboardSelect(const string &in id, const string &in name, const string &in choices, const string &in value, DashboardControlFunction@ f)",FH_SCRIPT_PTR_FUNCTION(DashboardSelect),cd,"A choice of texts (separated by commas); f(name, choice) runs when it changes.");
    reg("bool DashboardRemove(const string &in id, const string &in name)",FH_SCRIPT_PTR_FUNCTION(DashboardRemove),cd,"Removes a part of a dashboard.");
    reg("string DashboardUrl(const string &in id)",FH_SCRIPT_PTR_FUNCTION(DashboardUrl),cd,"The address of a dashboard.");
}

#endif // FHSERVERSCRIPT_H
