#ifndef FHSCRIPTWEB_H
#define FHSCRIPTWEB_H

/*
 * Downloads and web requests in scripts (libcurl: http, https, ftp, ftps, sftp where curl supports it):
 *  - Download (to a file), DownloadText, HttpRequest (GET, POST, PUT, PATCH, DELETE, HEAD with a body and headers)
 *  - DownloadMap and DownloadShapes: a raster or vector file from the web into a map or shapes (kept in a cache, so a
 *    second call reads the copy; zip files of shapefiles are read inside the zip)
 *  - DownloadAsync with DownloadProgress, DownloadState, DownloadResult, DownloadWait and DownloadCancel: downloads in
 *    the background while the script goes on
 * Headers are "Name: value" texts (for example "Authorization: Bearer ..."). Certificates are always checked here
 * (the data services of the open data window may retry public data without the check; scripts may send secrets).
 * Stopping the script stops its downloads.
 */

#include <string>
#include <vector>
#include <map>
#include <mutex>
#include <thread>
#include <atomic>
#include <memory>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <functional>
#include "fhopendata.h"
#include "fhgisanalysis.h"
#include "fhparallel.h"
#include "../scripting/extensions/scriptvector.h"
#include "fhscriptcall.h"

namespace fhweb
{

namespace fs = std::filesystem;

inline std::vector<std::string> Strings(const CScriptArray * a)
{
    std::vector<std::string> v;
    if(a == nullptr) return v;
    for(asUINT i = 0; i < a->GetSize(); i++) v.push_back(*(const std::string *)(a->At(i)));
    return v;
}
inline CScriptArray * StringArray(const std::vector<std::string> & v)
{
    asIScriptContext * ctx = asGetActiveContext();
    if(ctx == nullptr) return nullptr;
    CScriptArray * a = CScriptArray::Create(ctx->GetEngine()->GetTypeInfoByDecl("array<string>"),(asUINT)(v.size()));
    for(size_t i = 0; i < v.size(); i++) *(std::string *)(a->At((asUINT)(i))) = v[i];
    return a;
}

// a file name for a url in the cache (the name of the file of the url, after a hash of the whole url)
inline fs::path CachePath(const std::string & url)
{
    std::string path = url;
    size_t q = path.find_first_of("?#");
    if(q != std::string::npos) path = path.substr(0,q);
    std::string name = path.substr(path.find_last_of('/') + 1);
    std::string safe;
    for(char c : name) safe += (std::isalnum((unsigned char)(c)) || c == '.' || c == '-' || c == '_')? c : '_';
    if(safe.empty() || safe == "." || safe == "..") safe = "download";
    if(safe.size() > 80) safe = safe.substr(safe.size() - 80);
    char h[24];
    std::snprintf(h,sizeof(h),"%016llx_",(unsigned long long)(std::hash<std::string>()(url)));
    std::error_code ec;
    fs::path dir = fhod::CacheDir().parent_path() / "downloads";
    fs::create_directories(dir,ec);
    return dir / (std::string(h) + safe);
}

// the target of a download: the file given (relative to the working folder), or one in the cache
inline std::string Target(const std::string & url, const std::string & file)
{
    if(file.empty()) return CachePath(url).string();
    std::string p = fhgisapi::ScriptPath(file);
    std::error_code ec;
    //(a folder: the name of the file of the url in it)
    if(fs::is_directory(fhutf8::U8Path(p),ec) || (!p.empty() && (p.back() == '/' || p.back() == '\\')))
    {
        std::string name = CachePath(url).filename().string();
        name = name.substr(name.find('_') + 1);
        return fhutf8::PathText(fhutf8::U8Path(p) / fhutf8::U8Path(name));
    }
    return p;
}

// a request with headers; the script can stop it
inline bool Fetch(const std::string & method, const std::string & url, const std::string & body, const std::vector<std::string> & headers, std::string * out,
                  const std::string & file, std::string & err, long * status = nullptr, const std::function<bool(double,double)> & progress = nullptr)
{
    if(url.empty()) { err = "No address"; return false; }
    fhod::Http h;
    h.method = method;
    h.body = body;
    h.headers = headers;
    h.timeout = 3600;
    h.allow_insecure = false;
    h.progress = [progress](double now, double total)
    {
        if(fhpar::StopRequested()) return false;
        return progress? progress(now,total) : true;
    };
    return fhod::Request(url,h,out,file,err,status);
}

// --- script functions --------------------------------------------------------------------------------------------------

inline std::string Download(const std::string & url, const std::string & file, const CScriptArray * headers)
{
    std::string target = Target(url,file), err;
    if(!Fetch("GET",url,"",Strings(headers),nullptr,target,err)) { ScriptSetException(err); return ""; }
    return target;
}

inline std::string DownloadText(const std::string & url, const CScriptArray * headers)
{
    std::string out, err;
    if(!Fetch("GET",url,"",Strings(headers),&out,"",err)) { ScriptSetException(err); return ""; }
    return out;
}

inline std::string HttpRequest(const std::string & method, const std::string & url, const std::string & body, const CScriptArray * headers)
{
    std::string m = method;
    for(char & c : m) c = (char)(std::toupper((unsigned char)(c)));
    static const std::vector<std::string> ok = {"GET","POST","PUT","PATCH","DELETE","HEAD"};
    if(std::find(ok.begin(),ok.end(),m) == ok.end()) { ScriptSetException("The method is GET, POST, PUT, PATCH, DELETE or HEAD"); return ""; }
    std::string out, err;
    if(!Fetch(m,url,body,Strings(headers),&out,"",err)) { ScriptSetException(err); return ""; }
    return out;
}

// a file of the web in the cache (downloaded once; refresh: again)
inline std::string Cached(const std::string & url, bool refresh, std::string & err)
{
    fs::path p = CachePath(url);
    std::error_code ec;
    if(!refresh && fs::exists(p,ec) && fs::file_size(p,ec) > 0) return fhutf8::PathText(p);
    std::string tmp = fhutf8::PathText(p) + ".part";
    if(!Fetch("GET",url,"",{},nullptr,tmp,err)) return "";
    fs::rename(fhutf8::U8Path(tmp),p,ec);
    if(ec) { err = "Could not keep the download: " + ec.message(); return ""; }
    return fhutf8::PathText(p);
}

// a path that GDAL reads: zip files inside the zip
inline std::string GdalPath(const std::string & file)
{
    std::string low = file;
    for(char & c : low) c = (char)(std::tolower((unsigned char)(c)));
    if(low.size() > 4 && low.substr(low.size() - 4) == ".zip") return "/vsizip/" + file;
    return file;
}

inline GeoMapf * DownloadMap(const std::string & url, int band, bool refresh)
{
    std::string err;
    std::string f = Cached(url,refresh,err);
    if(f.empty()) { ScriptSetException(err); return nullptr; }
    GeoMapf * m = nullptr;
    try { m = readRaster(GdalPath(f),std::max(0,band - 1)); } catch(...) { m = nullptr; }
    if(m == nullptr) ScriptSetException("The download is not a raster that can be read (band " + std::to_string(band) + "): " + url.substr(0,200));
    return m;
}

inline ShapeFile * DownloadShapes(const std::string & url, bool refresh)
{
    std::string err;
    std::string f = Cached(url,refresh,err);
    if(f.empty()) { ScriptSetException(err); return nullptr; }
    ShapeFile * s = nullptr;
    try { s = LoadVector(GdalPath(f)); } catch(...) { s = nullptr; }
    if(s == nullptr) ScriptSetException("The download is not a vector file that can be read: " + url.substr(0,200));
    return s;
}

// --- downloads in the background ---------------------------------------------------------------------------------------

struct Job
{
    std::string url, file;
    std::vector<std::string> headers;
    std::atomic<double> now{0.0}, total{0.0};
    std::atomic<int> state{0};          // 0 running, 1 done, 2 failed, 3 cancelled
    std::atomic<bool> cancel{false};
    std::string error;
    std::thread thread;
};

inline std::mutex & JobsMutex() { static std::mutex m; return m; }
inline std::map<uint64_t,std::shared_ptr<Job>> & Jobs() { static std::map<uint64_t,std::shared_ptr<Job>> j; return j; }

inline std::shared_ptr<Job> JobOf(uint64_t id)
{
    std::lock_guard<std::mutex> l(JobsMutex());
    auto it = Jobs().find(id);
    return it == Jobs().end()? nullptr : it->second;
}

inline uint64_t DownloadAsync(const std::string & url, const std::string & file, const CScriptArray * headers)
{
    static std::atomic<uint64_t> next{1};
    std::shared_ptr<Job> j = std::make_shared<Job>();
    j->url = url;
    j->file = Target(url,file);
    j->headers = Strings(headers);
    uint64_t id = next++;
    {
        std::lock_guard<std::mutex> l(JobsMutex());
        Jobs()[id] = j;
    }
    j->thread = std::thread([j]()
    {
        fhod::Http h;
        h.headers = j->headers;
        h.timeout = 24 * 3600;
        h.allow_insecure = false;
        h.progress = [j](double now, double total) { j->now = now; j->total = total; return !j->cancel.load(); };
        std::string err;
        bool ok = fhod::Request(j->url,h,nullptr,j->file,err);
        j->error = err;
        j->state = ok? 1 : (j->cancel? 3 : 2);
    });
    return id;
}

inline double DownloadProgress(uint64_t id)
{
    std::shared_ptr<Job> j = JobOf(id);
    if(!j) return -1.0;
    if(j->state == 1) return 1.0;
    double t = j->total;
    return t > 0? std::min(1.0,j->now / t) : -1.0;
}
inline std::string DownloadState(uint64_t id)
{
    std::shared_ptr<Job> j = JobOf(id);
    if(!j) return "unknown";
    static const char * s[] = {"running","done","failed","cancelled"};
    return s[std::max(0,std::min(3,j->state.load()))];
}
// the file when it is done, else the error
inline std::string DownloadResult(uint64_t id)
{
    std::shared_ptr<Job> j = JobOf(id);
    if(!j) return "";
    return j->state == 1? j->file : j->error;
}
// the text of a download that is done (at most max_mb megabytes; a script exception for a failed one)
inline std::string DownloadResultText(uint64_t id, double max_mb)
{
    std::shared_ptr<Job> j = JobOf(id);
    if(!j) { ScriptSetException("No download " + std::to_string(id)); return ""; }
    if(j->state != 1) { ScriptSetException(j->state == 0? "The download is still running (DownloadWait first)" : "The download failed: " + j->error); return ""; }
    std::ifstream f(fhutf8::U8Path(j->file),std::ios::binary);
    if(!f) { ScriptSetException("Can not read " + j->file); return ""; }
    std::string t;
    size_t limit = (size_t)(std::max(0.001,max_mb) * 1048576.0);
    t.resize(limit);
    f.read(&t[0],(std::streamsize)(limit));
    t.resize((size_t)(f.gcount()));
    return t;
}
// waits until the download ends (seconds < 0: as long as it takes); true when it is done
inline bool DownloadWait(uint64_t id, double seconds)
{
    std::shared_ptr<Job> j = JobOf(id);
    if(!j) { ScriptSetException("No download " + std::to_string(id)); return false; }
    auto t0 = std::chrono::steady_clock::now();
    while(j->state == 0)
    {
        if(fhpar::StopRequested()) { j->cancel = true; break; }
        if(seconds >= 0 && std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() > seconds) return false;
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    if(j->thread.joinable()) j->thread.join();
    return j->state == 1;
}
inline void DownloadCancel(uint64_t id)
{
    std::shared_ptr<Job> j = JobOf(id);
    if(j) j->cancel = true;
}

// the downloads in the background are stopped and their threads joined when the program ends
struct JobsGuard
{
    ~JobsGuard()
    {
        std::lock_guard<std::mutex> l(JobsMutex());
        for(auto & kv : Jobs()) { kv.second->cancel = true; if(kv.second->thread.joinable()) kv.second->thread.join(); }
    }
};
inline JobsGuard & Guard() { static JobsGuard g; return g; }

} // namespace fhweb

inline void FHRegisterWebScripting(const FHScriptReg & reg)
{
    using namespace fhweb;
    Guard();
    const char * cat = "Data/Web";
    reg("string Download(const string &in url, const string &in file = \"\", const array<string> &in headers = array<string>())",FH_SCRIPT_PTR_FUNCTION(Download),cat,"Downloads a file (http, https, ftp, ...) to a file or folder (empty: a cache) and returns the file. Headers: \"Name: value\", for example \"Authorization: Bearer ...\".");
    reg("string DownloadText(const string &in url, const array<string> &in headers = array<string>())",FH_SCRIPT_PTR_FUNCTION(DownloadText),cat,"The text at an address (a web page, JSON, CSV).");
    reg("string HttpRequest(const string &in method, const string &in url, const string &in body = \"\", const array<string> &in headers = array<string>())",FH_SCRIPT_PTR_FUNCTION(HttpRequest),cat,"A web request (GET, POST, PUT, PATCH, DELETE, HEAD) with a body and headers (for example \"Content-Type: application/json\"); returns the answer. Fails on answers 400 and above.");
    reg("Map@+ DownloadMap(const string &in url, int band = 1, bool refresh = false)",FH_SCRIPT_PTR_FUNCTION(DownloadMap),cat,"A raster file of the web as a map (GeoTIFF, COG, NetCDF, ... any GDAL format, also in a zip). Kept in a cache: a second call reads the copy unless refresh is true.");
    reg("Shapes@+ DownloadShapes(const string &in url, bool refresh = false)",FH_SCRIPT_PTR_FUNCTION(DownloadShapes),cat,"A vector file of the web as shapes (GeoJSON, GeoPackage, KML, a zipped shapefile, ...). Kept in a cache as DownloadMap.");
    reg("uint64 DownloadAsync(const string &in url, const string &in file = \"\", const array<string> &in headers = array<string>())",FH_SCRIPT_PTR_FUNCTION(DownloadAsync),cat,"Starts a download in the background and returns its number (see DownloadProgress, DownloadState, DownloadWait, DownloadResult, DownloadCancel).");
    reg("double DownloadProgress(uint64 download)",FH_SCRIPT_PTR_FUNCTION(DownloadProgress),cat,"The part of a download that arrived (0 to 1; -1 when the size is not known).");
    reg("string DownloadState(uint64 download)",FH_SCRIPT_PTR_FUNCTION(DownloadState),cat,"running, done, failed or cancelled.");
    reg("string DownloadResult(uint64 download)",FH_SCRIPT_PTR_FUNCTION(DownloadResult),cat,"The file of a download that is done, else the reason it failed.");
    reg("string DownloadResultText(uint64 download, double max_mb = 16)",FH_SCRIPT_PTR_FUNCTION(DownloadResultText),cat,"The text of a download that is done (an answer of a web service; at most max_mb megabytes).");
    reg("bool DownloadWait(uint64 download, double seconds = -1)",FH_SCRIPT_PTR_FUNCTION(DownloadWait),cat,"Waits until a download ends (at most seconds; -1: as long as it takes); true when it is done.");
    reg("void DownloadCancel(uint64 download)",FH_SCRIPT_PTR_FUNCTION(DownloadCancel),cat,"Stops a download.");
}

#endif // FHSCRIPTWEB_H
