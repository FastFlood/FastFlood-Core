#ifndef MAPWEBTILELAYER_H
#define MAPWEBTILELAYER_H


#include "../common/defines.h"
#if FF_HAS_VISUAL

#include "../maplayerstyle.h"
#include "../mapdrawstate.h"
#include "mapgeolayer.h"
#include "maprasterdataprovider.h"
#include "rasterlayerbuffer.h"
#include "../geospatial/map/map.h"
#include "..//web/tileservers.h"
#include <list>
#include "../web/tileservers.h"
#include <functional>
#include <map>
#include <thread>
#include <condition_variable>
#include "../util/Image.h"

struct WebTileBuffer
{
    bool is_in;
    bool is_in_current = false;
    int x;
    int y;
    int z;
    int xf;
    int yf;
    int zf;
    bool is_downloaddone = false;
    bool is_downloading = false;
    BoundingBox m_TileExtent;
    bool is_done = false;
    //(the type is qualified, the member has the same name)
    std::shared_ptr<::Image> Image = nullptr;
    std::shared_ptr<GeoMapf> TifMapR = nullptr;
    std::shared_ptr<GeoMapf> TifMapG = nullptr;
    std::shared_ptr<GeoMapf> TifMapB = nullptr;
    std::shared_ptr<GeoMapf> TifMapA = nullptr;
    bool is_gl_created = false;

    bool is_used_prev = true;
    bool is_used_cache = false;
    bool is_used_current = false;

    bool do_draw = false;
    int pixx = 0;
    int pixy = 0;
    BoundingBox m_BoundingBox;
    double dx = 1.0;
    double dy = 1.0;
    std::shared_ptr<GLTexture> T_R= nullptr;
    std::shared_ptr<GLTexture> T_G= nullptr;
    std::shared_ptr<GLTexture> T_B= nullptr;
    std::shared_ptr<GLTexture> T_A= nullptr;

    inline BoundingBox GetCurrentMapExtent()
    {
        return m_BoundingBox;
    }
    inline BoundingBox GetCurrentBufferExtent()
    {
        return m_BoundingBox;
    }
    inline int GetCurrentOriginalCols()
    {
        return pixx;
    }
    inline int GetCurrentOriginalRows(){
        return pixy;
    }
    inline double GetCurrentOriginalDX()
    {
        return dx;
    }
    inline double GetCurrentOriginalDY()
    {
        return dy;
    }
    inline std::shared_ptr<GLTexture>  GetGLRTexture(){

        return T_R;
    }
    inline std::shared_ptr<GLTexture>  GetGLGTexture(){

        return T_G;
    }
    inline std::shared_ptr<GLTexture>  GetGLBTexture(){

        return T_B;
    }
    inline bool IsRGB()
    {
        return (T_R && T_G && T_B);
    }
    inline bool IsR32()
    {
        return (T_R && !T_G && !T_B);
    }

};

#define WEBTILE_MAX_CACHE_COUNT 600

/*
 * The tiles of a tile server: downloaded in the background (the tiles near the center of the view first, tiles that are
 * no longer needed are not downloaded), uploaded to the gpu on the drawing thread, and kept until the cache is full
 * (the least recently used go first). While a tile is not there yet, the closest coarser tile that is there is drawn
 * in its place, so the map never shows holes or tiles of the wrong place.
 */
class WebTileBufferCache
{
    // states of a tile
    static constexpr int TILE_QUEUED = 0;
    static constexpr int TILE_DOWNLOADING = 1;
    static constexpr int TILE_DOWNLOADED = 2;
    static constexpr int TILE_READY = 3;
    static constexpr int TILE_FAILED = 4;

    struct Entry
    {
        std::shared_ptr<WebTileBuffer> tile;
        int state = TILE_QUEUED;
        uint64_t last_used = 0;
    };

    TileServerInfo m_TileServerInfo;
    std::mutex m_TileBufferMutex;
    std::map<int64_t,Entry> m_Tiles;
    std::vector<int64_t> m_Queue;            // tiles to download, the most important first
    std::map<int64_t,int> m_Tries;           // failed downloads of a tile
    std::vector<std::thread> m_threads;     // the downloads: several at once, each worker one tile at a time
    std::condition_variable m_Wake;
    bool m_Stop = false;
    uint64_t m_Frame = 0;

    static inline int64_t Key(int z, int x, int y) { return ((int64_t)(z) << 48) | ((int64_t)(x) << 24) | (int64_t)(y); }
    void Worker();

public:

    inline WebTileBufferCache(TileServerInfo info) : m_TileServerInfo(info) {  }
    ~WebTileBufferCache();

    //uploads finished downloads to the gpu and removes old tiles (on the drawing thread)
    void Process(std::shared_ptr<GraphicsResourceManager> rm);
    //the tiles that are needed now (z, x, y), the closest to the center first; starts their downloads
    void Request(const std::vector<std::tuple<int,int,int>> & tiles);
    //calls the callback for the tiles to draw for the needed tiles, coarse tiles first
    void DoForUsefullTiles(const std::vector<std::tuple<int,int,int>> & tiles, std::function<void(const std::shared_ptr<WebTileBuffer> &)> callback);
};

//layer that handles the visualization of the georaster data
class MapWebTileLayer : public MapGeoLayer
{
    TileServerInfo m_TileServerInfo;
    WebTileBufferCache m_TileCache;
    std::vector<std::tuple<int,int,int>> m_Needed;      // the tiles of the current view
    std::vector<std::tuple<int,int,int>> m_NeededOuter; // the tiles of the wide outer drawing of the 3D view
    bool m_OuterFresh = false;                          // (asked for in this frame)

public:

    inline MapWebTileLayer(TileServerInfo info): MapGeoLayer(info.GetProjection(),info.GetBoundingBox()), m_TileServerInfo(info), m_TileCache(info)
    {
    }

    virtual ~MapWebTileLayer();


    void ProcessCache(std::shared_ptr<GraphicsResourceManager> rm);
    void StartCacheUpdates(GeoWindowState s,BoundingBox Screen);
    inline virtual std::string GetTypeName() override{ return "webrasterlayer";}
    virtual void OnDraw(GeoWindowState s,std::shared_ptr<WorldGLTransformManager> crsmanager,std::shared_ptr<GraphicsResourceManager> rm ) override;
    virtual void OnDraw3D(GeoWindowState s,std::shared_ptr<WorldGLTransformManager> crsmanager,std::shared_ptr<GraphicsResourceManager> rm ) override ;
    virtual void OnDrawGeo(std::shared_ptr<GLMSAARenderTarget> RenderTargetMain2D,GeoWindowState s,std::shared_ptr<WorldGLTransformManager> crsmanager,std::shared_ptr<GraphicsResourceManager> rm )  override;
    virtual void OnDrawGeoElevation(GeoWindowState s,std::shared_ptr<WorldGLTransformManager> crsmanager,std::shared_ptr<GraphicsResourceManager> rm )  override;
    virtual void OnDraw3DTransparantLayer(GeoWindowState s,std::shared_ptr<WorldGLTransformManager> crsmanager,std::shared_ptr<GraphicsResourceManager> rm )  override;
    virtual void OnPrepare(std::shared_ptr<WorldGLTransformManager> crsmanager,std::shared_ptr<GraphicsResourceManager> rm )  override;
    virtual void OnDestroy(GeoWindowState s,std::shared_ptr<WorldGLTransformManager> crsmanager,std::shared_ptr<GraphicsResourceManager> rm )  override;
    virtual void OnDrawLegend(GeoWindowState s,std::shared_ptr<WorldGLTransformManager> crsmanager,std::shared_ptr<GraphicsResourceManager> rm )  override;
    virtual void OnCRSChanged(GeoWindowState s,std::shared_ptr<WorldGLTransformManager> crsmanager,std::shared_ptr<GraphicsResourceManager> rm )  override;


};

#endif

#endif
