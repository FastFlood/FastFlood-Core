// FastHazard in the browser: the scripting language, the tools and the data catalog of the program, compiled to
// WebAssembly (wasm/CMakeLists.txt). The page (wasm/web) runs this module in a worker of its own and calls it with
// the commands below; text comes and goes as JSON.
//
//   init                       once: PROJ (proj.db in /proj), GDAL, the data types, tools and script functions
//   run (code, wd)             compiles and runs a script; {ok, output, errors, log, seconds}
//   problems                   registrations the script engine refused (empty when all is well)
//   tools                      every tool: id, name, category, description, parameters, outputs
//   catalog                    the datasets of the data catalog: name, type, category, description
//   raster (path, band, max)   a band of a raster file for the viewer: size, bounds, no data, statistics; the values
//                              (float32, NaN for no data) come along as the data of the answer
//   vector (path, max)         the features of a vector file as GeoJSON (in the coordinates of the file)
//   info (path)                what a file is: raster or vectors, size, layers, coordinate system (into .zip too)
//   export (path, format|out)  written as GeoTIFF, COG, GeoPackage, GeoJSON or a zipped shapefile
//   files (folder)             the files of a folder of the file system of the module
//
// raster and vector take the coordinate system of the map (b: WKT or EPSG:n) and reproject when the data have another.
// While a command runs, Module.fhEvent(kind, text, value) gets "print" (the lines of a script) and "progress" (of the
// tools and of exports); fh_cancel() stops it.
//
// The page calls them through fh_post(id, command, ...): the command runs on a thread of its own (the engine) and the
// answer comes back to Module.fhAnswer(id, text, data, bytes) on the thread of the page's worker. That thread has to
// stay free: Emscripten gives the threads that end back to the pool, and frees their memory, there; a call that
// waits on it for a tool that starts and joins threads (most do, many times) runs out of threads and memory.
//
// The file system is that of Emscripten (in memory): the page puts the example data and the files of the user in
// /work, and takes results from there. The network goes through the fetch of the browser (fhwebnet.cpp).

#include <emscripten/emscripten.h>
#include <emscripten/em_asm.h>

#include "../common/defines.h"
#include "../io/iogdal.h"
#include "../io/datasetio.h"
#include "../common/registry/toolregistry.h"
#include "../common/registry/datacatalog.h"
#include "../common/registry/clitools.h"
#include "scriptmanager.h"
#include "../app/glbuiscript.h"
#include "../app/fh/hazardmodels.h"
#if FF_HAS_MODEL
#include "../model/fullflood/fullfloodsimulation.h"
#endif

#include "gdal_priv.h"
#include "gdal_utils.h"
#include "cpl_vsi.h"
#include "ogrsf_frmts.h"
#include "proj.h"
#include <nlohmann/json.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <functional>
#include <cmath>
#include <filesystem>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#if defined(_OPENMP)
#include <omp.h>
#endif

namespace
{

std::string g_text;                 // the last text returned (valid until the next call)
std::vector<float> g_raster;        // the values of the last raster read

const char * Out(const nlohmann::json & j)
{
    g_text = j.dump();
    return g_text.c_str();
}

// what the tools and models write to std::cout, collected for the page
struct CollectBuffer : public std::streambuf
{
    std::string text;
    std::mutex mtx;
    int overflow(int c) override
    {
        if(c != EOF)
        {
            std::lock_guard<std::mutex> l(mtx);
            text.push_back((char)(c));
        }
        return c;
    }
    std::streamsize xsputn(const char * s, std::streamsize n) override
    {
        std::lock_guard<std::mutex> l(mtx);
        text.append(s,(size_t)(n));
        return n;
    }
    std::string Take()
    {
        std::lock_guard<std::mutex> l(mtx);
        std::string t;
        t.swap(text);
        return t;
    }
};
CollectBuffer g_log;

// --- the engine: the commands of the page, one after the other, on a thread of their own --------------------------------

struct Command
{
    int id = 0;
    std::string cmd, a, b;
    int n = 0, m = 0;
};

std::mutex g_queue_mtx;
std::condition_variable g_queue_cv;
std::deque<Command> g_queue;

const char * Dispatch(const Command & c);

// events for the page while a command runs: "print" (a line of the script), "progress" (value 0..1 of a tool, its
// status as text); at most every 100 ms for progress, as they come for prints
void Event(const char * kind, const std::string & text, double value)
{
    size_t n = text.size();
    char * t = (char *)(std::malloc(n + 1));
    std::memcpy(t,text.c_str(),n + 1);
    char * k = (char *)(std::malloc(std::strlen(kind) + 1));
    std::strcpy(k,kind);
    MAIN_THREAD_ASYNC_EM_ASM({ if(Module['fhEvent']) Module['fhEvent'](UTF8ToString($0), UTF8ToString($1), $2); _free($0); _free($1); }, k, t, value);
}

std::atomic<bool> g_cancel{false};

void OnToolProgress(double fraction, const char * status)
{
    static std::mutex mtx;
    static std::chrono::steady_clock::time_point last;
    static std::string last_status;
    std::lock_guard<std::mutex> l(mtx);
    auto now = std::chrono::steady_clock::now();
    std::string st = status? status : "";
    if(st == last_status && fraction < 1.0 && now - last < std::chrono::milliseconds(100)) return;
    last = now;
    last_status = st;
    Event("progress",st,fraction);
}

int GDALProgressToPage(double fraction, const char * msg, void *)
{
    OnToolProgress(fraction,msg && msg[0]? msg : "Writing");
    return g_cancel? FALSE : TRUE;
}

char * Copy(const char * t)
{
    size_t n = std::strlen(t);
    char * out = (char *)(std::malloc(n + 1));
    std::memcpy(out,t,n + 1);
    return out;
}

void Engine()
{
    while(true)
    {
        Command c;
        {
            std::unique_lock<std::mutex> l(g_queue_mtx);
            g_queue_cv.wait(l,[]() { return !g_queue.empty(); });
            c = std::move(g_queue.front());
            g_queue.pop_front();
        }
        std::string text;
        g_cancel = false;
        GetToolObserver().cancel_all = false;
        try
        {
            text = Dispatch(c);
        }catch(const std::exception & e)
        {
            text = nlohmann::json({{"error",std::string("exception: ") + e.what()}}).dump();
        }catch(...)
        {
            text = nlohmann::json({{"error","exception"}}).dump();
        }
        //(the values of a raster go along, in memory of their own: the page copies them and frees both)
        void * data = nullptr;
        int bytes = 0;
        if(c.cmd == "raster" && !g_raster.empty())
        {
            bytes = (int)(g_raster.size() * sizeof(float));
            data = std::malloc((size_t)(bytes));
            std::memcpy(data,g_raster.data(),(size_t)(bytes));
            g_raster.clear();
            g_raster.shrink_to_fit();
        }
        char * t = Copy(text.c_str());
        MAIN_THREAD_ASYNC_EM_ASM({ Module['fhAnswer']($0, $1, $2, $3); }, c.id, t, data, bytes);
    }
}

} // namespace

namespace
{
// the coordinate system of a dataset as WKT and EPSG code (empty, 0 when it has none)
std::pair<std::string,int> CrsOf(const OGRSpatialReference * srs)
{
    if(srs == nullptr || srs->IsEmpty()) return {"",0};
    char * wkt = nullptr;
    srs->exportToWkt(&wkt);
    std::string w = wkt? wkt : "";
    CPLFree(wkt);
    OGRSpatialReference c(*srs);
    c.AutoIdentifyEPSG();
    const char * code = c.GetAuthorityCode(nullptr);
    return {w,code? std::atoi(code) : 0};
}

// a coordinate system given by the page (WKT, or EPSG:n): null when none or when it is the one of the data
std::unique_ptr<OGRSpatialReference> ViewCrs(const char * view, const OGRSpatialReference * data)
{
    if(view == nullptr || view[0] == 0 || data == nullptr || data->IsEmpty()) return nullptr;
    auto v = std::make_unique<OGRSpatialReference>();
    if(v->SetFromUserInput(view) != OGRERR_NONE) return nullptr;
    v->SetAxisMappingStrategy(OAMS_TRADITIONAL_GIS_ORDER);
    if(v->IsSame(data)) return nullptr;
    return v;
}

} // namespace

extern "C"
{
EMSCRIPTEN_KEEPALIVE const char * fh_init_sync();
EMSCRIPTEN_KEEPALIVE const char * fh_run_script(const char * code, const char * wd);
EMSCRIPTEN_KEEPALIVE const char * fh_problems();
EMSCRIPTEN_KEEPALIVE const char * fh_tools();
EMSCRIPTEN_KEEPALIVE const char * fh_catalog();
EMSCRIPTEN_KEEPALIVE const char * fh_raster(const char * path, int band, int max_size, const char * view_crs);
EMSCRIPTEN_KEEPALIVE const char * fh_vector(const char * path, int max_features, const char * view_crs);
EMSCRIPTEN_KEEPALIVE const char * fh_info(const char * path);
EMSCRIPTEN_KEEPALIVE const char * fh_export(const char * path, const char * format_and_out);
EMSCRIPTEN_KEEPALIVE const char * fh_files(const char * folder);

// stops what runs: the tools (that ask), the script (at its next line), the writing of an export
EMSCRIPTEN_KEEPALIVE void fh_cancel()
{
    g_cancel = true;
    GetToolObserver().cancel_all = true;
}

// a command for the engine (init, run, problems, tools, catalog, raster, vector, info, export, files); returns at once
EMSCRIPTEN_KEEPALIVE void fh_post(int id, const char * cmd, const char * a, const char * b, int n, int m)
{
    static std::once_flag started;
    std::call_once(started,[]() { std::thread(Engine).detach(); });
    Command c;
    c.id = id;
    c.cmd = cmd? cmd : "";
    c.a = a? a : "";
    c.b = b? b : "";
    c.n = n;
    c.m = m;
    {
        std::lock_guard<std::mutex> l(g_queue_mtx);
        g_queue.push_back(std::move(c));
    }
    g_queue_cv.notify_one();
}
}

namespace
{
const char * Dispatch(const Command & c)
{
    if(c.cmd == "init") return fh_init_sync();
    if(c.cmd == "run") return fh_run_script(c.a.c_str(),c.b.c_str());
    if(c.cmd == "problems") return fh_problems();
    if(c.cmd == "tools") return fh_tools();
    if(c.cmd == "catalog") return fh_catalog();
    if(c.cmd == "raster") return fh_raster(c.a.c_str(),c.n,c.m,c.b.c_str());
    if(c.cmd == "vector") return fh_vector(c.a.c_str(),c.n,c.b.c_str());
    if(c.cmd == "info") return fh_info(c.a.c_str());
    if(c.cmd == "export") return fh_export(c.a.c_str(),c.b.c_str());
    if(c.cmd == "files") return fh_files(c.a.c_str());
    g_text = nlohmann::json({{"error","unknown command " + c.cmd}}).dump();
    return g_text.c_str();
}

} // namespace

extern "C"
{

EMSCRIPTEN_KEEPALIVE const char * fh_init_sync()
{
    static bool done = false;
    if(done) return Out({{"ok",true}});
    done = true;
    std::cout.rdbuf(&g_log);
    //PROJ: its database in /proj (the page puts proj.db there); GDAL with its drivers
    const char * paths[1] = {"/proj"};
    proj_context_set_search_paths(PJ_DEFAULT_CTX,1,paths);
    setenv("PROJ_DATA","/proj",1);
    PreInitializeGDAL("/proj");
    InitializeGDAL();
    //the threads of the tools and models: those of the page (navigator.hardwareConcurrency, the pool of the module)
    int cores = (int)(std::max(1u,std::thread::hardware_concurrency()));
#if defined(_OPENMP)
    omp_set_dynamic(0);
    omp_set_num_threads(cores);
#endif
    GetCommandLineSettings().cores = cores;
    //the same functions and tools as in the program and in fhscript (those of the map do nothing without it)
    RegisterDefaultDataTypes();
    RegisterHazardModelTools();
#if FF_HAS_MODEL
    RegisterFullFloodSimulation();
#endif
    RegisterUIToScriptEngine(GetorInitGlobalScriptEngine().get());
    GetToolObserver().progress = &OnToolProgress;
    return Out({{"ok",true},{"threads",cores}});
}

EMSCRIPTEN_KEEPALIVE const char * fh_run_script(const char * code, const char * wd)
{
    static ScriptManager manager;
    std::mutex mtx;
    std::string output, errors;
    auto t0 = std::chrono::steady_clock::now();
    std::string folder = (wd != nullptr && wd[0] != 0)? wd : "/work";
    std::error_code ec;
    std::filesystem::create_directories(folder,ec);
    //(the files the tools open themselves, by a name without a folder, are in the working folder too)
    std::filesystem::current_path(folder,ec);
    g_log.Take();
    std::shared_ptr<Script> s = manager.LoadAndCompileFromString(code,folder + "/script.as",false,true,folder,"web",[&](const asSMessageInfo * msg)
    {
        std::lock_guard<std::mutex> l(mtx);
        if(msg->type == asMSGTYPE_ERROR || msg->type == asMSGTYPE_WARNING)
        {
            errors += std::string(msg->type == asMSGTYPE_ERROR? "error" : "warning") + " (line " + std::to_string(msg->row) + "): " + msg->message + "\n";
        }
    });
    bool good = false;
    if(s && s->compiled && !s->error)
    {
        std::atomic<bool> ok{false}, exception{false};
        s->SetCallBackPrint([&](std::string t) { { std::lock_guard<std::mutex> l(mtx); output += t + "\n"; } Event("print",t,0.0); });
        s->SetCallBackLine([](asIScriptContext * c) { if(g_cancel) c->Abort(); });
        s->SetCallBackDone([&](bool b) { ok = b; });
        s->SetCallBackException([&](asIScriptContext * c)
        {
            exception = true;
            std::lock_guard<std::mutex> l(mtx);
            if(c != nullptr && c->GetExceptionString() != nullptr)
            {
                errors += "exception (line " + std::to_string(c->GetExceptionLineNumber()) + "): " + c->GetExceptionString() + "\n";
            }
        });
        manager.RunScript(s,true);
        good = ok && !exception;
        if(g_cancel) errors += "stopped\n";
    }else if(errors.empty())
    {
        errors = "the script did not compile\n";
    }
    double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    return Out({{"ok",good},{"output",output},{"errors",errors},{"log",g_log.Take()},{"seconds",sec}});
}

// what went wrong at the start: registrations of functions that the script engine refused (empty: all is well)
EMSCRIPTEN_KEEPALIVE const char * fh_problems()
{
    std::lock_guard<std::mutex> l(ScriptRegistrationErrorsMutex());
    return Out(ScriptRegistrationErrors());
}

EMSCRIPTEN_KEEPALIVE const char * fh_tools()
{
    nlohmann::json all = nlohmann::json::array();
    for(const ToolInfo * t : GetToolRegistry().All())
    {
        nlohmann::json ps = nlohmann::json::array();
        for(const ToolParam & p : t->params)
        {
            ps.push_back({{"name",p.name},{"label",p.Label()},{"description",p.description},{"type",ParamTypeName(p.type)},
                          {"data_type",p.data_type},{"default",p.default_value},{"optional",p.optional},{"advanced",p.advanced},
                          {"unit",p.unit},{"choices",p.choices}});
        }
        nlohmann::json os = nlohmann::json::array();
        for(const ToolOutputInfo & o : t->outputs) os.push_back({{"name",o.name},{"type",o.data_type},{"description",o.description}});
        all.push_back({{"id",t->id},{"name",t->name},{"category",t->category},{"description",t->description},{"params",ps},{"outputs",os},
                       {"script",t->script_function}});
    }
    return Out(all);
}

EMSCRIPTEN_KEEPALIVE const char * fh_catalog()
{
    nlohmann::json all = nlohmann::json::array();
    for(const auto & it : GetDataCatalog().Items())
    {
        all.push_back({{"name",it->Name()},{"type",it->TypeName()},{"category",it->Category()},{"description",it->Description()}});
    }
    return Out(all);
}

EMSCRIPTEN_KEEPALIVE const char * fh_raster(const char * path, int band, int max_size, const char * view_crs)
{
    g_raster.clear();
    std::unique_ptr<GDALDataset> src((GDALDataset *)(GDALOpen(path,GA_ReadOnly)));
    if(!src) return Out({{"error",std::string("can not open ") + path}});
    //(in the coordinates of the map when they differ: warped by GDAL into memory, as float with NaN where there is no
    //data, and read like the file)
    std::unique_ptr<GDALDataset> warped;
    bool reprojected = false;
    if(auto v = ViewCrs(view_crs,src->GetSpatialRef()))
    {
        char * dst = nullptr;
        v->exportToWkt(&dst);
        std::vector<std::string> args = {"-of","MEM","-t_srs",dst? dst : "","-r","near","-ot","Float32","-dstnodata","nan"};
        CPLFree(dst);
        //(no larger than the viewer reads: a large raster is warped at the size it is shown)
        int sw = src->GetRasterXSize(), sh = src->GetRasterYSize();
        if(max_size > 0 && std::max(sw,sh) > max_size)
        {
            args.insert(args.end(),{"-ts",sw >= sh? std::to_string(max_size) : "0",sw >= sh? "0" : std::to_string(max_size)});
        }
        std::vector<char *> argv;
        for(auto & a : args) argv.push_back(a.data());
        argv.push_back(nullptr);
        GDALWarpAppOptions * o = GDALWarpAppOptionsNew(argv.data(),nullptr);
        GDALDatasetH in = src.get();
        int err = 0;
        GDALDatasetH w = GDALWarp("",nullptr,1,&in,o,&err);
        GDALWarpAppOptionsFree(o);
        if(w != nullptr && !err) { warped.reset((GDALDataset *)(w)); reprojected = true; }
        else if(w != nullptr) GDALClose(w);
    }
    GDALDataset * ds = warped? warped.get() : src.get();
    int bands = ds->GetRasterCount();
    if(band < 1 || band > bands) band = 1;
    GDALRasterBand * b = ds->GetRasterBand(band);
    if(b == nullptr) return Out({{"error","no band"}});
    int w = ds->GetRasterXSize(), h = ds->GetRasterYSize();
    //(large rasters are read at a lower resolution: the overview GDAL makes while reading)
    double scale = max_size > 0? std::min(1.0,(double)(max_size)/std::max(w,h)) : 1.0;
    int ow = std::max(1,(int)(std::lround(w * scale))), oh = std::max(1,(int)(std::lround(h * scale)));
    g_raster.resize((size_t)(ow) * oh);
    GDALRasterIOExtraArg arg;
    INIT_RASTERIO_EXTRA_ARG(arg);
    arg.eResampleAlg = scale < 1.0? GRIORA_Average : GRIORA_NearestNeighbour;
    if(b->RasterIO(GF_Read,0,0,w,h,g_raster.data(),ow,oh,GDT_Float32,0,0,&arg) != CE_None)
    {
        g_raster.clear();
        return Out({{"error","the values could not be read"}});
    }
    int has_nd = 0;
    double nd = b->GetNoDataValue(&has_nd);
    double lo = INFINITY, hi = -INFINITY, sum = 0.0;
    size_t n = 0;
    for(float & v : g_raster)
    {
        if(!std::isfinite(v) || (has_nd && (double)(v) == nd) || v <= -1e30f || v >= 1e30f) { v = NAN; continue; }
        lo = std::min(lo,(double)(v));
        hi = std::max(hi,(double)(v));
        sum += v;
        n++;
    }
    double gt[6] = {0,1,0,0,0,-1};
    bool georef = ds->GetGeoTransform(gt) == CE_None;
    nlohmann::json bounds = {gt[0],gt[3] + h * gt[5],gt[0] + w * gt[1],gt[3]};
    auto crs = CrsOf(src->GetSpatialRef());
    std::vector<std::string> names;
    for(int i = 1; i <= bands; i++)
    {
        const char * d = ds->GetRasterBand(i)->GetDescription();
        names.push_back(d != nullptr? d : "");
    }
    return Out({{"width",ow},{"height",oh},{"full_width",w},{"full_height",h},{"bands",bands},{"band",band},{"band_names",names},
                {"bounds",bounds},{"georeferenced",georef},{"crs",crs.first},{"epsg",crs.second},{"reprojected",reprojected},
                {"data_type",GDALGetDataTypeName(b->GetRasterDataType())},{"min",n? lo : 0.0},{"max",n? hi : 0.0},
                {"mean",n? sum/(double)(n) : 0.0},{"count",n}});
}


EMSCRIPTEN_KEEPALIVE const char * fh_vector(const char * path, int max_features, const char * view_crs)
{
    std::unique_ptr<GDALDataset> ds((GDALDataset *)(GDALOpenEx(path,GDAL_OF_VECTOR | GDAL_OF_READONLY,nullptr,nullptr,nullptr)));
    if(!ds) return Out({{"error",std::string("can not open ") + path}});
    std::string out = "{\"type\":\"FeatureCollection\",\"features\":[";
    int count = 0;
    bool first = true;
    std::pair<std::string,int> crs{"",0};
    bool reprojected = false;
    for(OGRLayer * layer : ds->GetLayers())
    {
        layer->ResetReading();
        const OGRSpatialReference * lsrs = layer->GetSpatialRef();
        if(crs.first.empty()) crs = CrsOf(lsrs);
        //(in the coordinates of the map when they differ)
        std::unique_ptr<OGRCoordinateTransformation> ct;
        std::unique_ptr<OGRSpatialReference> from;
        if(auto v = ViewCrs(view_crs,lsrs))
        {
            from = std::make_unique<OGRSpatialReference>(*lsrs);
            from->SetAxisMappingStrategy(OAMS_TRADITIONAL_GIS_ORDER);
            ct.reset(OGRCreateCoordinateTransformation(from.get(),v.get()));
            reprojected = ct != nullptr;
        }
        for(auto & f : *layer)
        {
            if(max_features > 0 && count >= max_features) break;
            OGRGeometry * g = f->GetGeometryRef();
            if(g == nullptr) continue;
            if(ct && g->transform(ct.get()) != OGRERR_NONE) continue;
            char * gj = g->exportToJson();
            nlohmann::json props = nlohmann::json::object();
            for(int i = 0; i < f->GetFieldCount(); i++)
            {
                OGRFieldDefn * d = f->GetFieldDefnRef(i);
                if(!f->IsFieldSetAndNotNull(i)) continue;
                switch(d->GetType())
                {
                    case OFTInteger: props[d->GetNameRef()] = f->GetFieldAsInteger(i); break;
                    case OFTInteger64: props[d->GetNameRef()] = (long long)(f->GetFieldAsInteger64(i)); break;
                    case OFTReal: props[d->GetNameRef()] = f->GetFieldAsDouble(i); break;
                    default: props[d->GetNameRef()] = f->GetFieldAsString(i); break;
                }
            }
            out += std::string(first? "" : ",") + "{\"type\":\"Feature\",\"geometry\":" + (gj != nullptr? gj : "null") + ",\"properties\":" + props.dump() + "}";
            CPLFree(gj);
            first = false;
            count++;
        }
    }
    out += "],\"crs_wkt\":" + nlohmann::json(crs.first).dump() + ",\"epsg\":" + std::to_string(crs.second) +
           ",\"reprojected\":" + (reprojected? "true" : "false") + "}";
    g_text = out;
    return g_text.c_str();
}

// what a file is: a raster (size, bands, coordinate system) or vectors (layers, features), or neither; a .zip is
// looked into (a shapefile in a zip, a GeoTIFF in a zip)
EMSCRIPTEN_KEEPALIVE const char * fh_info(const char * path_in)
{
    std::string path = path_in;
    std::vector<std::string> tries = {path};
    std::string low = path;
    std::transform(low.begin(),low.end(),low.begin(),::tolower);
    if(low.size() > 4 && low.substr(low.size() - 4) == ".zip")
    {
        tries = {"/vsizip/" + path};
        char ** files = VSIReadDirRecursive(("/vsizip/" + path).c_str());
        for(int i = 0; files && files[i]; i++)
        {
            std::string f = files[i], fl = f;
            std::transform(fl.begin(),fl.end(),fl.begin(),::tolower);
            for(const char * e : {".tif",".tiff",".shp",".gpkg",".geojson",".json",".asc",".fgb"})
            {
                if(fl.size() > std::strlen(e) && fl.substr(fl.size() - std::strlen(e)) == e) tries.push_back("/vsizip/" + path + "/" + f);
            }
        }
        CSLDestroy(files);
    }
    for(const std::string & p : tries)
    {
        std::unique_ptr<GDALDataset> ds((GDALDataset *)(GDALOpenEx(p.c_str(),GDAL_OF_RASTER | GDAL_OF_VECTOR | GDAL_OF_READONLY,nullptr,nullptr,nullptr)));
        if(!ds) continue;
        if(ds->GetRasterCount() > 0)
        {
            auto crs = CrsOf(ds->GetSpatialRef());
            return Out({{"kind","raster"},{"path",p},{"width",ds->GetRasterXSize()},{"height",ds->GetRasterYSize()},
                        {"bands",ds->GetRasterCount()},{"crs",crs.first},{"epsg",crs.second},{"driver",ds->GetDriverName()}});
        }
        if(ds->GetLayerCount() > 0)
        {
            nlohmann::json layers = nlohmann::json::array();
            std::pair<std::string,int> crs{"",0};
            for(OGRLayer * l : ds->GetLayers())
            {
                layers.push_back({{"name",l->GetName()},{"features",(double)(l->GetFeatureCount())},{"geometry",OGRGeometryTypeToName(l->GetGeomType())}});
                if(crs.first.empty()) crs = CrsOf(l->GetSpatialRef());
            }
            return Out({{"kind","vector"},{"path",p},{"layers",layers},{"crs",crs.first},{"epsg",crs.second},{"driver",ds->GetDriverName()}});
        }
    }
    return Out({{"kind","other"},{"path",path}});
}

// a dataset written in another format: "GTiff|out" (deflate, tiled), "COG|out" (cloud optimized GeoTIFF), "GPKG|out",
// "GeoJSON|out", "ESRI Shapefile|out.shp.zip" (a zipped shapefile); with the progress of GDAL
EMSCRIPTEN_KEEPALIVE const char * fh_export(const char * path, const char * format_and_out)
{
    std::string fo = format_and_out;
    size_t bar = fo.find('|');
    if(bar == std::string::npos) return Out({{"error","format|output expected"}});
    std::string format = fo.substr(0,bar), out = fo.substr(bar + 1);
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(out).parent_path(),ec);
    std::filesystem::remove(out,ec);
    std::unique_ptr<GDALDataset> ds((GDALDataset *)(GDALOpenEx(path,GDAL_OF_RASTER | GDAL_OF_VECTOR | GDAL_OF_READONLY,nullptr,nullptr,nullptr)));
    if(!ds) return Out({{"error",std::string("can not open ") + path}});
    int err = 0;
    GDALDatasetH res = nullptr;
    const bool raster = format == "GTiff" || format == "COG";
    if(raster)
    {
        if(ds->GetRasterCount() == 0) return Out({{"error","not a raster: export it as GeoPackage, GeoJSON or a shapefile"}});
        std::vector<std::string> args = {"-of",format,"-co","COMPRESS=DEFLATE"};
        if(format == "GTiff") { args.insert(args.end(),{"-co","TILED=YES","-co","PREDICTOR=" + std::string(GDALDataTypeIsFloating(ds->GetRasterBand(1)->GetRasterDataType())? "3" : "2"),"-co","BIGTIFF=IF_SAFER"}); }
        else { args.insert(args.end(),{"-co","OVERVIEWS=AUTO","-co","BIGTIFF=IF_SAFER"}); }
        std::vector<char *> argv;
        for(auto & a : args) argv.push_back(a.data());
        argv.push_back(nullptr);
        GDALTranslateOptions * o = GDALTranslateOptionsNew(argv.data(),nullptr);
        GDALTranslateOptionsSetProgress(o,GDALProgressToPage,nullptr);
        res = GDALTranslate(out.c_str(),ds.get(),o,&err);
        GDALTranslateOptionsFree(o);
    }else
    {
        if(ds->GetLayerCount() == 0) return Out({{"error","no vectors: export it as GeoTIFF or COG"}});
        std::vector<std::string> args = {"-f",format};
        if(format == "GeoJSON") { args.insert(args.end(),{"-t_srs","EPSG:4326","-lco","RFC7946=YES"}); }
        if(format == "ESRI Shapefile") { args.insert(args.end(),{"-lco","ENCODING=UTF-8"}); }
        std::vector<char *> argv;
        for(auto & a : args) argv.push_back(a.data());
        argv.push_back(nullptr);
        GDALVectorTranslateOptions * o = GDALVectorTranslateOptionsNew(argv.data(),nullptr);
        GDALVectorTranslateOptionsSetProgress(o,GDALProgressToPage,nullptr);
        GDALDatasetH src = ds.get();
        res = GDALVectorTranslate(out.c_str(),nullptr,1,&src,o,&err);
        GDALVectorTranslateOptionsFree(o);
    }
    if(res == nullptr || err)
    {
        if(res) GDALClose(res);
        return Out({{"error",g_cancel? std::string("stopped") : std::string("could not write: ") + CPLGetLastErrorMsg()}});
    }
    GDALClose(res);
    OnToolProgress(1.0,"Written");
    return Out({{"ok",true},{"path",out},{"size",(double)(std::filesystem::file_size(out,ec))}});
}

EMSCRIPTEN_KEEPALIVE const char * fh_files(const char * folder)
{
    nlohmann::json all = nlohmann::json::array();
    std::error_code ec;
    for(const auto & e : std::filesystem::recursive_directory_iterator(folder,ec))
    {
        if(!e.is_regular_file(ec)) continue;
        all.push_back({{"path",e.path().string()},{"size",(double)(e.file_size(ec))}});
    }
    return Out(all);
}

} // extern "C"

int main()
{
    // (the page calls fh_init; the runtime stays after main: -sEXIT_RUNTIME=0)
    return 0;
}
