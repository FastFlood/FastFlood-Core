#ifndef FF_DATASOURCE_H
#define FF_DATASOURCE_H

#include "../../common/ffrunasync.h"
#include <string>
#include <vector>
#include <map>
#include <memory>
#include <mutex>
#include <future>
#include <thread>
#include <sstream>
#include <functional>
#include <chrono>
#include <cmath>
#include <algorithm>
#include "map/map.h"
#include "../../geospatial/shape/shapefile.h"
#include "../../web/glbdownload.h"
#include "../../web/gendownload.h"
#include "../../web/demdownload.h"

/*
 * Unified access to downloaded input data
 *
 * Every download of input data is described by a FFDataRequest: what kind of source (global tiled dataset, rendered tile
 * map, vector tiles, elevation model), the dataset name, the reference area and the options. FFFetchRasters, FFFetchVector
 * and FFFetchDEMMap do the actual download through the existing download functions (web/), so the data itself does not
 * change. The FFFetch... functions with the same arguments as the original download functions can replace them one to one.
 *
 * Each request has a key (FFDataRequest::Key) that identifies the data independent of where it is used. That allows:
 * - a data session (FFDataSessionScope): during a model setup, a dataset that is requested more than once is downloaded
 *   only once, also when several threads ask for it at the same time, and a dataset can be requested in advance
 *   (FFPrefetch...) so the download runs while other work is done.
 * - a persistent cache (FFDataCache): not used yet, but any cache (local drive, a separate data server) can be plugged in
 *   with SetFFDataCache, without changes to the model setup code.
 * Without a session and without a cache, the FFFetch functions simply call the download functions.
 */

enum FFDataSourceKind
{
    FF_DATA_GLOBALTILED = 0,     //DownloadAndParseGlobalTiled
    FF_DATA_GLOBALTILEDALT = 1,  //DownloadAndParseGlobalTiledAlt
    FF_DATA_RTMAP = 2,           //GetAndWarpRTMap
    FF_DATA_PMTILES = 3,         //DownloadAndParseGlobalPMTiles
    FF_DATA_DEM = 4              //DownloadAndParseDEM
};

struct FFDataRequest
{
    FFDataSourceKind kind = FF_DATA_GLOBALTILED;
    std::string name;                   //dataset name (url template for vector tiles)
    GeoMapf * ref = nullptr;             //reference area (the geometry is used, not the values)
    std::shared_ptr<GeoMapf> ref_keep;   //keeps the reference alive for requests that run in the background
    std::string token;
    std::string customurl;

    //global tiled datasets
    int n_tiles_global = 20;
    double ratio_area = 1.0;
    std::vector<std::string> add_props;
    std::vector<std::string> add_vals;
    float min_km_size = 0.0;

    //tile map and vector tile datasets
    std::vector<int> levels;
    std::string resample = "cubic";
    bool do_linefix = true;
    double crit = 1e-30;
    bool do_linefixclass = false;
    double ratio_zl = 1.0;

    //elevation model by bounding box
    std::string res;
    double ulx = 0.0;
    double uly = 0.0;
    double brx = 0.0;
    double bry = 0.0;

    //within a session: true if the data is kept for all following requests (each gets a copy), false if the first request
    //takes the data (no copy) and a later request downloads again (for large data that is used once)
    bool keep = true;

    //unique description of the data, without the access token
    inline std::string Key() const
    {
        std::ostringstream k;
        k.precision(17);
        k << (int)kind << "|" << name << "|" << customurl;
        if(ref != nullptr)
        {
            k << "|ref:" << ref->nrRows() << "," << ref->nrCols() << "," << ref->north() << "," << ref->west() << "," << ref->cellSizeX() << "," << ref->cellSizeY() << "," << std::hash<std::string>()(ref->projectionstring());
        }
        switch(kind)
        {
        case FF_DATA_GLOBALTILED:
        case FF_DATA_GLOBALTILEDALT:
            k << "|n:" << n_tiles_global << "|ra:" << ratio_area << "|mk:" << min_km_size;
            for(size_t i = 0; i < add_props.size(); i++) k << "|p:" << add_props[i];
            for(size_t i = 0; i < add_vals.size(); i++) k << "|v:" << add_vals[i];
            break;
        case FF_DATA_RTMAP:
            k << "|rs:" << resample << "|lf:" << do_linefix << "|cr:" << crit << "|lfc:" << do_linefixclass;
            for(size_t i = 0; i < levels.size(); i++) k << "|l:" << levels[i];
            break;
        case FF_DATA_PMTILES:
            k << "|ra:" << ratio_area << "|zl:" << ratio_zl;
            for(size_t i = 0; i < levels.size(); i++) k << "|l:" << levels[i];
            break;
        case FF_DATA_DEM:
            k << "|res:" << res << "|" << ulx << "," << uly << "," << brx << "," << bry;
            break;
        }
        return k.str();
    }
};

//requests with the same arguments (and defaults) as the original download functions

inline FFDataRequest FFRequestGlobalTiled(const std::string &name, int n_tiles_global, GeoMapf * ref, std::string ff_input_token, double ratio_area = 1.0,std::string customurl = "", std::vector<std::string> add_props = {}, std::vector<std::string> add_vals={})
{
    FFDataRequest req;
    req.kind = FF_DATA_GLOBALTILED;
    req.name = name;
    req.n_tiles_global = n_tiles_global;
    req.ref = ref;
    req.token = ff_input_token;
    req.ratio_area = ratio_area;
    req.customurl = customurl;
    req.add_props = add_props;
    req.add_vals = add_vals;
    return req;
}

inline FFDataRequest FFRequestGlobalTiledAlt(const std::string &name, int n_tiles_global, GeoMapf * ref, std::string ff_input_token, double ratio_area =1.0, std::string customurl = "", std::vector<std::string> add_props = {}, std::vector<std::string> add_vals={}, float min_km_size = 0.0)
{
    FFDataRequest req = FFRequestGlobalTiled(name,n_tiles_global,ref,ff_input_token,ratio_area,customurl,add_props,add_vals);
    req.kind = FF_DATA_GLOBALTILEDALT;
    req.min_km_size = min_km_size;
    return req;
}

inline FFDataRequest FFRequestRTMap(GeoMapf * ref, const std::string &name, std::vector<int> available_levels, std::string ff_input_token,std::string resample = "cubic", bool do_linefix = true, double crit = 1e-30, std::string customurl ="", bool do_linefixclass = false)
{
    FFDataRequest req;
    req.kind = FF_DATA_RTMAP;
    req.name = name;
    req.ref = ref;
    req.levels = available_levels;
    req.token = ff_input_token;
    req.resample = resample;
    req.do_linefix = do_linefix;
    req.crit = crit;
    req.customurl = customurl;
    req.do_linefixclass = do_linefixclass;
    //maps at the resolution of the model domain, only kept until they are used
    req.keep = false;
    return req;
}

// the zoom level of vector tiles of lines and areas (water areas, rivers, coast lines) for a grid with cells of cell_m
// meters: the coarsest zoom whose coordinates are finer than a cell (a tile has 4096 units across: 9.8 m at zoom 10,
// 4.9 m at zoom 11, ...), plus safety levels; then the nearest available level at or above it (else the finest one).
// Roads and buildings are left out of the lower zoom levels: this is for water and rivers only.
inline int FFVectorZoomForCell(double cell_m, const std::vector<int> & available, int safety = 1)
{
    if(available.empty())
    {
        return 15;
    }
    int lo = *std::min_element(available.begin(),available.end()), hi = *std::max_element(available.begin(),available.end());
    if(!(cell_m > 0.0) || !std::isfinite(cell_m))
    {
        return hi;
    }
    int need = (int)(std::ceil(std::log2(40075016.6856/(4096.0 * cell_m)) - 1e-9)) + safety;
    int best = hi;
    for(int z : available)
    {
        if(z >= need && z < best) best = z;
    }
    return std::max(lo,best);
}

// the same as a list of one level (the levels argument of the PMTiles requests), for the cells of a grid
inline std::vector<int> FFVectorLevelsForGrid(GeoMapf * ref, const std::vector<int> & available, int safety = 1)
{
    double cell = ref != nullptr? ref->CellSizeXApproximateMeters() : 0.0;
    return {FFVectorZoomForCell(cell,available,safety)};
}

inline FFDataRequest FFRequestPMTiles(GeoMapf * ref,std::string url, std::vector<int> available_levels,std::string ff_input_token ="", double area_ratio = 2.0, double ratio_zl = 1.0)
{
    FFDataRequest req;
    req.kind = FF_DATA_PMTILES;
    req.name = url;
    req.ref = ref;
    req.levels = available_levels;
    req.token = ff_input_token;
    req.ratio_area = area_ratio;
    req.ratio_zl = ratio_zl;
    //vector data can be large, only kept until it is used
    req.keep = false;
    return req;
}

inline FFDataRequest FFRequestDEM(const std::string &name, std::string res, double ulx, double uly, double brx, double bry, std::string ff_input_token, std::string customurl = "")
{
    FFDataRequest req;
    req.kind = FF_DATA_DEM;
    req.name = name;
    req.res = res;
    req.ulx = ulx;
    req.uly = uly;
    req.brx = brx;
    req.bry = bry;
    req.token = ff_input_token;
    req.customurl = customurl;
    req.keep = false;
    return req;
}

//the result of a request: rasters (owned by the result until they are taken), a vector dataset or an elevation model
struct FFDataResult
{
    std::vector<GeoMapf*> rasters;       //can contain nullptr, as returned by the download
    ShapeFile * vector = nullptr;
    std::shared_ptr<GeoMapf> dem;

    FFDataResult() = default;
    FFDataResult(const FFDataResult &) = delete;
    FFDataResult & operator=(const FFDataResult &) = delete;
    inline ~FFDataResult()
    {
        for(size_t i = 0; i < rasters.size(); i++)
        {
            if(rasters[i] != nullptr)
            {
                delete rasters[i];
            }
        }
        rasters.clear();
        if(vector != nullptr)
        {
            delete vector;
            vector = nullptr;
        }
    }
};

//true when a download gave nothing (failed), such a result is not kept so a later request tries again
inline bool FFDataResultEmpty(const FFDataResult &r)
{
    if(r.vector != nullptr || r.dem != nullptr)
    {
        return false;
    }
    for(size_t i = 0; i < r.rasters.size(); i++)
    {
        if(r.rasters[i] != nullptr)
        {
            return false;
        }
    }
    return true;
}

/*
 * @brief
 * Interface for a persistent cache of downloaded data (for example on a local drive, or a separate data server).
 * Get returns the data for this key (or nullptr when it is not available), Put stores a copy of it.
 */
class FFDataCache
{
public:
    virtual ~FFDataCache() = default;
    virtual std::shared_ptr<FFDataResult> Get(const FFDataRequest &req, const std::string &key) = 0;
    virtual void Put(const FFDataRequest &req, const std::string &key, const FFDataResult &result) = 0;
};

inline std::shared_ptr<FFDataCache> & GetFFDataCacheRef()
{
    static std::shared_ptr<FFDataCache> cache;
    return cache;
}
inline std::mutex & GetFFDataCacheMutex()
{
    static std::mutex m;
    return m;
}
//set (or remove with nullptr) the persistent cache used by all requests
inline void SetFFDataCache(std::shared_ptr<FFDataCache> cache)
{
    std::lock_guard<std::mutex> lock(GetFFDataCacheMutex());
    GetFFDataCacheRef() = cache;
}
inline std::shared_ptr<FFDataCache> GetFFDataCache()
{
    std::lock_guard<std::mutex> lock(GetFFDataCacheMutex());
    return GetFFDataCacheRef();
}

//the download itself, through the original functions
inline std::shared_ptr<FFDataResult> FFDownload(const FFDataRequest &req)
{
    std::shared_ptr<FFDataResult> res = std::make_shared<FFDataResult>();
    if(req.kind == FF_DATA_GLOBALTILED)
    {
        res->rasters = DownloadAndParseGlobalTiled(req.name,req.n_tiles_global,req.ref,req.token,req.ratio_area,req.customurl,req.add_props,req.add_vals);
    }else if(req.kind == FF_DATA_GLOBALTILEDALT)
    {
        res->rasters = DownloadAndParseGlobalTiledAlt(req.name,req.n_tiles_global,req.ref,req.token,req.ratio_area,req.customurl,req.add_props,req.add_vals,req.min_km_size);
    }else if(req.kind == FF_DATA_RTMAP)
    {
        res->rasters = GetAndWarpRTMap(req.ref,req.name,req.levels,req.token,req.resample,req.do_linefix,req.crit,req.customurl,req.do_linefixclass);
    }else if(req.kind == FF_DATA_PMTILES)
    {
        res->vector = DownloadAndParseGlobalPMTiles(req.ref,req.name,req.levels,req.token,req.ratio_area,req.ratio_zl);
    }else if(req.kind == FF_DATA_DEM)
    {
        res->dem = DownloadAndParseDEM(req.name,req.res,req.ulx,req.uly,req.brx,req.bry,req.token,req.customurl);
    }
    return res;
}

//download, or get from the persistent cache if there is one
inline std::shared_ptr<FFDataResult> FFDownloadCached(const FFDataRequest &req, const std::string &key)
{
    std::shared_ptr<FFDataCache> cache = GetFFDataCache();
    if(cache)
    {
        std::shared_ptr<FFDataResult> res = cache->Get(req,key);
        if(res)
        {
            return res;
        }
    }
    std::shared_ptr<FFDataResult> res = FFDownload(req);
    if(cache)
    {
        cache->Put(req,key,*res);
    }
    return res;
}

/*
 * Data session: shares downloads within one model setup (see FFDataSessionScope)
 *
 * Each key has one entry with the (future) result. The first request for a key does the download, all other requests for
 * the same key wait for that result. Background requests (FFPrefetch) run in their own thread and are finished before the
 * session ends.
 */
struct FFDataSessionEntry
{
    std::shared_future<std::shared_ptr<FFDataResult>> result;
    bool keep = true;
};

struct FFDataSession
{
    std::mutex m;
    std::map<std::string,FFDataSessionEntry> entries;
    std::vector<std::future<void>> background;
};

inline std::shared_ptr<FFDataSession> & GetFFDataSessionRef()
{
    static std::shared_ptr<FFDataSession> session;
    return session;
}
inline std::mutex & GetFFDataSessionMutex()
{
    static std::mutex m;
    return m;
}
inline std::shared_ptr<FFDataSession> GetFFDataSession()
{
    std::lock_guard<std::mutex> lock(GetFFDataSessionMutex());
    return GetFFDataSessionRef();
}

/*
 * @brief
 * Data session for the lifetime of this object: within it, data requested more than once is downloaded once, and
 * prefetched data is shared. At the end, background downloads are finished and all data is released.
 */
class FFDataSessionScope
{
public:
    inline FFDataSessionScope()
    {
        std::lock_guard<std::mutex> lock(GetFFDataSessionMutex());
        if(!GetFFDataSessionRef())
        {
            GetFFDataSessionRef() = std::make_shared<FFDataSession>();
            m_Owner = true;
        }
    }
    inline ~FFDataSessionScope()
    {
        if(!m_Owner)
        {
            return;
        }
        std::shared_ptr<FFDataSession> s = GetFFDataSession();
        if(s)
        {
            std::vector<std::future<void>> bg;
            {
                std::lock_guard<std::mutex> lock(s->m);
                bg.swap(s->background);
            }
            for(size_t i = 0; i < bg.size(); i++)
            {
                if(bg[i].valid())
                {
                    bg[i].wait();
                }
            }
        }
        std::lock_guard<std::mutex> lock(GetFFDataSessionMutex());
        GetFFDataSessionRef().reset();
    }
    FFDataSessionScope(const FFDataSessionScope &) = delete;
    FFDataSessionScope & operator=(const FFDataSessionScope &) = delete;
private:
    bool m_Owner = false;
};

//the result for a request within a session; take is set when the caller gets the stored data itself (no copy needed)
inline std::shared_ptr<FFDataResult> FFSessionGet(std::shared_ptr<FFDataSession> s, const FFDataRequest &req, bool &take)
{
    std::string key = req.Key();
    std::shared_future<std::shared_ptr<FFDataResult>> f;
    std::shared_ptr<std::promise<std::shared_ptr<FFDataResult>>> p;
    take = false;
    {
        std::lock_guard<std::mutex> lock(s->m);
        auto it = s->entries.find(key);
        if(it != s->entries.end())
        {
            f = it->second.result;
            if(!it->second.keep)
            {
                //data that is used once: whoever gets it takes it, a later request downloads again
                s->entries.erase(it);
                take = true;
            }
        }else
        {
            p = std::make_shared<std::promise<std::shared_ptr<FFDataResult>>>();
            f = p->get_future().share();
            if(req.keep)
            {
                FFDataSessionEntry e;
                e.result = f;
                e.keep = true;
                s->entries[key] = e;
            }else
            {
                take = true;
            }
        }
    }
    if(p)
    {
        bool failed = false;
        try
        {
            std::shared_ptr<FFDataResult> r = FFDownloadCached(req,key);
            failed = !r || FFDataResultEmpty(*r);
            p->set_value(r);
        }catch(...)
        {
            //the requester gets the same exception as from the download itself
            failed = true;
            p->set_exception(std::current_exception());
        }
        if(failed && req.keep)
        {
            //a later request downloads again, as without a session
            std::lock_guard<std::mutex> lock(s->m);
            auto it = s->entries.find(key);
            if(it != s->entries.end() && it->second.result.valid() && it->second.result.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
            {
                s->entries.erase(it);
            }
        }
    }
    return f.get();
}

/*
 * @brief
 * Start downloading this data in the background (only within a session, otherwise nothing happens). A later request with
 * the same key gets this data. The reference raster must stay valid until the download is done (use ref_keep).
 */
inline void FFPrefetch(FFDataRequest req)
{
    std::shared_ptr<FFDataSession> s = GetFFDataSession();
    if(!s)
    {
        return;
    }
    std::string key = req.Key();
    std::shared_ptr<std::promise<std::shared_ptr<FFDataResult>>> p;
    {
        std::lock_guard<std::mutex> lock(s->m);
        if(s->entries.find(key) != s->entries.end())
        {
            return;
        }
        p = std::make_shared<std::promise<std::shared_ptr<FFDataResult>>>();
        FFDataSessionEntry e;
        e.result = p->get_future().share();
        e.keep = req.keep;
        s->entries[key] = e;
    }
    //(started without the lock: the download takes it when it fails, and it can run on this thread, FFRunAsync)
    std::weak_ptr<FFDataSession> sw = s;
    auto background = FFRunAsync([req,key,p,sw]()
        {
            bool failed = false;
            try
            {
                std::shared_ptr<FFDataResult> r = FFDownloadCached(req,key);
                failed = !r || FFDataResultEmpty(*r);
                p->set_value(r);
            }catch(...)
            {
                failed = true;
                p->set_exception(std::current_exception());
            }
            //a failed download is only given to the first request, a later request downloads again
            std::shared_ptr<FFDataSession> sl = sw.lock();
            if(failed && sl)
            {
                std::lock_guard<std::mutex> lock(sl->m);
                auto it = sl->entries.find(key);
                if(it != sl->entries.end())
                {
                    it->second.keep = false;
                }
            }
        });
    std::lock_guard<std::mutex> lock(s->m);
    s->background.push_back(std::move(background));
}

//the result of a request: within a session shared (take tells if this caller is the only user), otherwise downloaded
inline std::shared_ptr<FFDataResult> FFGetResult(const FFDataRequest &req, bool &take)
{
    std::shared_ptr<FFDataSession> s = GetFFDataSession();
    if(s)
    {
        return FFSessionGet(s,req,take);
    }
    take = true;
    return FFDownloadCached(req,req.Key());
}

//the raster data of a request, owned by the caller (as the download functions return it)
inline std::vector<GeoMapf*> FFFetchRasters(const FFDataRequest &req)
{
    bool take = false;
    std::shared_ptr<FFDataResult> r = FFGetResult(req,take);
    std::vector<GeoMapf*> maps;
    if(!r)
    {
        return maps;
    }
    for(size_t i = 0; i < r->rasters.size(); i++)
    {
        if(r->rasters[i] == nullptr)
        {
            maps.push_back(nullptr);
        }else if(take)
        {
            //nobody else uses this result, hand over the map itself
            maps.push_back(r->rasters[i]);
            r->rasters[i] = nullptr;
        }else
        {
            maps.push_back(r->rasters[i]->GetCopy());
        }
    }
    return maps;
}

//the vector data of a request, owned by the caller (as DownloadAndParseGlobalPMTiles returns it)
inline ShapeFile * FFFetchVector(const FFDataRequest &req)
{
    bool take = false;
    std::shared_ptr<FFDataResult> r = FFGetResult(req,take);
    if(!r || r->vector == nullptr)
    {
        return nullptr;
    }
    if(take)
    {
        ShapeFile * s = r->vector;
        r->vector = nullptr;
        return s;
    }
    return r->vector->GetCopy();
}

//an elevation model (shared, as DownloadAndParseDEM returns it)
inline std::shared_ptr<GeoMapf> FFFetchDEMMap(const FFDataRequest &req)
{
    bool take = false;
    std::shared_ptr<FFDataResult> r = FFGetResult(req,take);
    if(!r || r->dem == nullptr)
    {
        return nullptr;
    }
    if(take)
    {
        return r->dem;
    }
    return std::shared_ptr<GeoMapf>(r->dem->GetCopy());
}

//the same arguments as the original download functions

inline std::vector<GeoMapf*> FFFetchGlobalTiled(const std::string &name, int n_tiles_global, GeoMapf * ref, std::string ff_input_token, double ratio_area = 1.0,std::string customurl = "", std::vector<std::string> add_props = {}, std::vector<std::string> add_vals={})
{
    return FFFetchRasters(FFRequestGlobalTiled(name,n_tiles_global,ref,ff_input_token,ratio_area,customurl,add_props,add_vals));
}

inline std::vector<GeoMapf*> FFFetchGlobalTiledAlt(const std::string &name, int n_tiles_global, GeoMapf * ref, std::string ff_input_token, double ratio_area =1.0, std::string customurl = "", std::vector<std::string> add_props = {}, std::vector<std::string> add_vals={}, float min_km_size = 0.0)
{
    return FFFetchRasters(FFRequestGlobalTiledAlt(name,n_tiles_global,ref,ff_input_token,ratio_area,customurl,add_props,add_vals,min_km_size));
}

inline std::vector<GeoMapf *> FFFetchRTMap(GeoMapf * ref, const std::string &name, std::vector<int> available_levels, std::string ff_input_token,std::string resample = "cubic", bool do_linefix = true, double crit = 1e-30, std::string customurl ="", bool do_linefixclass = false)
{
    return FFFetchRasters(FFRequestRTMap(ref,name,available_levels,ff_input_token,resample,do_linefix,crit,customurl,do_linefixclass));
}

inline ShapeFile* FFFetchPMTiles(GeoMapf * ref,std::string url, std::vector<int> available_levels,std::string ff_input_token ="", double area_ratio = 2.0, double ratio_zl = 1.0)
{
    return FFFetchVector(FFRequestPMTiles(ref,url,available_levels,ff_input_token,area_ratio,ratio_zl));
}

inline std::shared_ptr<GeoMapf> FFFetchDEM(const std::string &name, std::string res, double ulx, double uly, double brx, double bry, std::string ff_input_token, std::string customurl = "")
{
    return FFFetchDEMMap(FFRequestDEM(name,res,ulx,uly,brx,bry,ff_input_token,customurl));
}

//request in advance (see FFPrefetch), the reference raster is kept alive by ref
inline void FFPrefetchGlobalTiled(const std::string &name, int n_tiles_global, std::shared_ptr<GeoMapf> ref, std::string ff_input_token, double ratio_area = 1.0,std::string customurl = "", std::vector<std::string> add_props = {}, std::vector<std::string> add_vals={})
{
    if(!ref) return;
    FFDataRequest req = FFRequestGlobalTiled(name,n_tiles_global,ref.get(),ff_input_token,ratio_area,customurl,add_props,add_vals);
    req.ref_keep = ref;
    FFPrefetch(req);
}
inline void FFPrefetchGlobalTiledAlt(const std::string &name, int n_tiles_global, std::shared_ptr<GeoMapf> ref, std::string ff_input_token, double ratio_area =1.0, std::string customurl = "", std::vector<std::string> add_props = {}, std::vector<std::string> add_vals={}, float min_km_size = 0.0)
{
    if(!ref) return;
    FFDataRequest req = FFRequestGlobalTiledAlt(name,n_tiles_global,ref.get(),ff_input_token,ratio_area,customurl,add_props,add_vals,min_km_size);
    req.ref_keep = ref;
    FFPrefetch(req);
}
inline void FFPrefetchRTMap(std::shared_ptr<GeoMapf> ref, const std::string &name, std::vector<int> available_levels, std::string ff_input_token,std::string resample = "cubic", bool do_linefix = true, double crit = 1e-30, std::string customurl ="", bool do_linefixclass = false)
{
    if(!ref) return;
    FFDataRequest req = FFRequestRTMap(ref.get(),name,available_levels,ff_input_token,resample,do_linefix,crit,customurl,do_linefixclass);
    req.ref_keep = ref;
    FFPrefetch(req);
}
inline void FFPrefetchPMTiles(std::shared_ptr<GeoMapf> ref,std::string url, std::vector<int> available_levels,std::string ff_input_token ="", double area_ratio = 2.0, double ratio_zl = 1.0)
{
    if(!ref) return;
    FFDataRequest req = FFRequestPMTiles(ref.get(),url,available_levels,ff_input_token,area_ratio,ratio_zl);
    req.ref_keep = ref;
    FFPrefetch(req);
}

#endif // FF_DATASOURCE_H
