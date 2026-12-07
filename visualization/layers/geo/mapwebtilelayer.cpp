
#include "mapwebtilelayer.h"
#include "rasterlayerdrawutils.h"
#include <set>
#include <algorithm>

MapWebTileLayer::~MapWebTileLayer()
{

}

WebTileBufferCache::~WebTileBufferCache()
{
    {
        std::lock_guard<std::mutex> lock(m_TileBufferMutex);
        m_Stop = true;
        m_Queue.clear();
    }
    m_Wake.notify_all();
    for(std::thread & t : m_threads)
    {
        if(t.joinable())
        {
            t.join();
        }
    }
}

void WebTileBufferCache::Request(const std::vector<std::tuple<int,int,int>> & tiles)
{
    std::lock_guard<std::mutex> lock(m_TileBufferMutex);
    m_Frame++;
    //only the tiles of this view are downloaded (tiles queued for an earlier view are dropped)
    for(int64_t k : m_Queue)
    {
        auto it = m_Tiles.find(k);
        if(it != m_Tiles.end() && it->second.state == TILE_QUEUED)
        {
            m_Tiles.erase(it);
        }
    }
    m_Queue.clear();
    //a tile the server does not have (zoomed in beyond its data, a 404): its closest coarser tile instead, which is
    //drawn enlarged; the failed tile is kept (not asked again while it is in the cache)
    std::vector<std::tuple<int,int,int>> wanted;
    {
        std::set<int64_t> seen;
        for(const auto & t : tiles)
        {
            int z = std::get<0>(t), x = std::get<1>(t), y = std::get<2>(t);
            while(z > 0)
            {
                auto it = m_Tiles.find(Key(z,x,y));
                if(it == m_Tiles.end() || it->second.state != TILE_FAILED) break;
                it->second.last_used = m_Frame;
                z--;
                x /= 2;
                y /= 2;
            }
            if(seen.insert(Key(z,x,y)).second) wanted.push_back({z,x,y});
        }
    }
    for(const auto & t : wanted)
    {
        int z = std::get<0>(t), x = std::get<1>(t), y = std::get<2>(t);
        int64_t k = Key(z,x,y);
        auto it = m_Tiles.find(k);
        if(it == m_Tiles.end())
        {
            Entry e;
            e.tile = std::make_shared<WebTileBuffer>();
            e.tile->x = e.tile->xf = x;
            e.tile->y = e.tile->yf = y;
            e.tile->z = e.tile->zf = z;
            e.state = TILE_QUEUED;
            e.last_used = m_Frame;
            m_Tiles[k] = e;
            m_Queue.push_back(k);
        }else
        {
            it->second.last_used = m_Frame;
        }
    }
    if(!m_Queue.empty())
    {
        //(workers that each take the next most important tile: a slow tile does not hold up the others)
        if(m_threads.empty())
        {
            for(int i = 0; i < 8; i++)
            {
                m_threads.emplace_back(&WebTileBufferCache::Worker,this);
            }
        }
        m_Wake.notify_all();
    }
}

void WebTileBufferCache::Worker()
{
    while(true)
    {
        std::vector<std::tuple<int,int,int>> batch;
        std::vector<std::shared_ptr<WebTileBuffer>> targets;
        {
            std::unique_lock<std::mutex> lock(m_TileBufferMutex);
            m_Wake.wait(lock,[this](){ return m_Stop || !m_Queue.empty(); });
            if(m_Stop)
            {
                return;
            }
            //one tile at a time per worker, the most important first, so a new view is served quickly
            size_t n = std::min<size_t>(1,m_Queue.size());
            for(size_t i = 0; i < n; i++)
            {
                auto it = m_Tiles.find(m_Queue[i]);
                if(it != m_Tiles.end() && it->second.state == TILE_QUEUED)
                {
                    it->second.state = TILE_DOWNLOADING;
                    batch.push_back({it->second.tile->z,it->second.tile->x,it->second.tile->y});
                    targets.push_back(it->second.tile);
                }
            }
            m_Queue.erase(m_Queue.begin(),m_Queue.begin() + n);
        }
        if(batch.empty())
        {
            continue;
        }
        std::vector<char> got(batch.size(),0);
        m_TileServerInfo.DownloadWebTiles(1,batch,(int)(batch.size()),[this,&targets,&got](int i, std::vector<std::shared_ptr<GeoMapf>> databands, std::shared_ptr<Image> image)
        {
            if(i < 0 || i >= (int)(targets.size()))
            {
                return;
            }
            std::lock_guard<std::mutex> lock(m_TileBufferMutex);
            std::shared_ptr<WebTileBuffer> t = targets[i];
            t->Image = nullptr;
            t->TifMapR = databands.size() > 0? databands[0] : nullptr;
            t->TifMapG = databands.size() > 1? databands[1] : nullptr;
            t->TifMapB = databands.size() > 2? databands[2] : nullptr;
            if(image && *image)
            {
                t->Image = image;
            }
            auto it = m_Tiles.find(Key(t->z,t->x,t->y));
            if(it != m_Tiles.end() && it->second.tile == t)
            {
                bool ok = t->Image || t->TifMapR;
                if(ok)
                {
                    it->second.state = TILE_DOWNLOADED;
                    m_Tries.erase(it->first);
                }else if(++m_Tries[it->first] < 3)
                {
                    //(a failed download is asked again when the view needs it, at most 3 times)
                    m_Tiles.erase(it);
                }else
                {
                    it->second.state = TILE_FAILED;
                }
            }
            got[i] = 1;
        });
        //tiles without an answer can be asked again later
        std::lock_guard<std::mutex> lock(m_TileBufferMutex);
        for(size_t i = 0; i < targets.size(); i++)
        {
            if(!got[i])
            {
                std::shared_ptr<WebTileBuffer> t = targets[i];
                auto it = m_Tiles.find(Key(t->z,t->x,t->y));
                if(it != m_Tiles.end() && it->second.tile == t)
                {
                    m_Tiles.erase(it);
                }
            }
        }
    }
}

void WebTileBufferCache::Process(std::shared_ptr<GraphicsResourceManager> rm)
{
    std::lock_guard<std::mutex> lock(m_TileBufferMutex);
    //upload a limited number per frame, so a frame never takes long
    int uploads = 0;
    for(auto & kv : m_Tiles)
    {
        Entry & e = kv.second;
        if(e.state != TILE_DOWNLOADED || uploads >= 24)
        {
            continue;
        }
        uploads++;
        std::shared_ptr<WebTileBuffer> t = e.tile;
        t->m_BoundingBox = m_TileServerInfo.GetBoundBoxForTile(t->z,t->x,t->y);
        t->pixx = m_TileServerInfo.GetTilePixX(t->z);
        t->pixy = m_TileServerInfo.GetTilePixY(t->z);
        t->dx = t->m_BoundingBox.GetSizeX()/((double)(std::max(1,t->pixx)));
        t->dy = t->m_BoundingBox.GetSizeY()/((double)(std::max(1,t->pixy)));
        if(t->Image)
        {
            t->T_R = rm->GetTextureRGBA8FromImage(t->Image);
            t->Image = nullptr;
        }else
        {
            if(t->TifMapR) t->T_R = rm->GetTextureR32FromMap(t->TifMapR);
            if(t->TifMapG) t->T_G = rm->GetTextureR32FromMap(t->TifMapG);
            if(t->TifMapB) t->T_B = rm->GetTextureR32FromMap(t->TifMapB);
        }
        t->is_done = true;
        t->is_gl_created = true;
        e.state = t->T_R? TILE_READY : TILE_FAILED;
    }
    //the least recently used tiles go when the cache is full
    if(m_Tiles.size() > WEBTILE_MAX_CACHE_COUNT)
    {
        std::vector<std::pair<uint64_t,int64_t>> old;
        for(auto & kv : m_Tiles)
        {
            if(kv.second.state != TILE_DOWNLOADING && kv.second.state != TILE_QUEUED && kv.second.last_used + 2 < m_Frame)
            {
                old.push_back({kv.second.last_used,kv.first});
            }
        }
        std::sort(old.begin(),old.end());
        size_t remove = std::min(old.size(),m_Tiles.size() - WEBTILE_MAX_CACHE_COUNT);
        for(size_t i = 0; i < remove; i++)
        {
            m_Tiles.erase(old[i].second);
        }
    }
}

void WebTileBufferCache::DoForUsefullTiles(const std::vector<std::tuple<int,int,int>> & tiles, std::function<void(const std::shared_ptr<WebTileBuffer>&)> callback)
{
    std::vector<std::shared_ptr<WebTileBuffer>> draw;
    {
        std::lock_guard<std::mutex> lock(m_TileBufferMutex);
        std::set<int64_t> added;
        for(const auto & t : tiles)
        {
            int z = std::get<0>(t), x = std::get<1>(t), y = std::get<2>(t);
            //the tile itself, or the closest coarser tile that is there
            for(int level = 0; level < 8 && z >= 0; level++)
            {
                int64_t k = Key(z,x,y);
                auto it = m_Tiles.find(k);
                if(it != m_Tiles.end() && it->second.state == TILE_READY)
                {
                    it->second.last_used = m_Frame;
                    if(added.insert(k).second)
                    {
                        draw.push_back(it->second.tile);
                    }
                    break;
                }
                z--;
                x /= 2;
                y /= 2;
                if(z < 0 || m_TileServerInfo.GetTilePixX(z) <= 1)
                {
                    break;
                }
            }
        }
    }
    //coarse tiles first, the fine tiles are drawn over them
    std::stable_sort(draw.begin(),draw.end(),[](const std::shared_ptr<WebTileBuffer> & a, const std::shared_ptr<WebTileBuffer> & b){ return a->z < b->z; });
    for(const auto & t : draw)
    {
        callback(t);
    }
}

void MapWebTileLayer::ProcessCache(std::shared_ptr<GraphicsResourceManager> rm)
{
    m_TileCache.Process( rm);
}
void MapWebTileLayer::StartCacheUpdates(GeoWindowState s,BoundingBox screen)
{

    //get the width and height in pixels
    //get a list of all tiles that would be required for this extent, with a certain number of pixels width and height of screen
    m_Needed = m_TileServerInfo.GetAppropriateTiles(screen,s.map_scr_pixwidth,s.map_scr_pixheight);
    //the tiles near the center first
    double cx = 0.5 * (screen.GetMinX() + screen.GetMaxX()), cy = 0.5 * (screen.GetMinY() + screen.GetMaxY());
    std::vector<std::pair<double,std::tuple<int,int,int>>> order;
    BoundingBox world = m_TileServerInfo.GetBoundingBox();
    for(const auto & t : m_Needed)
    {
        //only tiles that exist (no tiles beyond the edge of the world)
        int tz = std::get<0>(t), tx = std::get<1>(t), ty = std::get<2>(t);
        if(tx < 0 || ty < 0)
        {
            continue;
        }
        BoundingBox b = m_TileServerInfo.GetBoundBoxForTile(tz,tx,ty);
        double mx = 0.5 * (b.GetMinX() + b.GetMaxX()), my = 0.5 * (b.GetMinY() + b.GetMaxY());
        if(mx < world.GetMinX() || mx > world.GetMaxX() || my < world.GetMinY() || my > world.GetMaxY())
        {
            continue;
        }
        double dx = 0.5 * (b.GetMinX() + b.GetMaxX()) - cx, dy = 0.5 * (b.GetMinY() + b.GetMaxY()) - cy;
        order.push_back({dx * dx + dy * dy,t});
    }
    std::sort(order.begin(),order.end(),[](const auto & a, const auto & b){ return a.first < b.first; });
    m_Needed.clear();
    for(const auto & o : order)
    {
        m_Needed.push_back(o.second);
    }
    //(the tiles of the wide outer drawing of the 3D view of this frame after them)
    if(m_OuterFresh)
    {
        std::vector<std::tuple<int,int,int>> all = m_Needed;
        for(const auto & t : m_NeededOuter)
        {
            if(std::get<1>(t) >= 0 && std::get<2>(t) >= 0) all.push_back(t);
        }
        m_OuterFresh = false;
        m_TileCache.Request(all);
        return;
    }
    m_TileCache.Request(m_Needed);

}

void MapWebTileLayer::OnDraw(GeoWindowState s,std::shared_ptr<WorldGLTransformManager> crsmanager,std::shared_ptr<GraphicsResourceManager> rm )
{
    ProcessCache(rm);

}
void MapWebTileLayer::OnDraw3D(GeoWindowState s,std::shared_ptr<WorldGLTransformManager> crsmanager,std::shared_ptr<GraphicsResourceManager> rm )
{


}
void MapWebTileLayer::OnDrawGeo(std::shared_ptr<GLMSAARenderTarget> RenderTargetMain2D,GeoWindowState s,std::shared_ptr<WorldGLTransformManager> crsmanager,std::shared_ptr<GraphicsResourceManager> rm )
{

    BoundingBox bbload = BoundingBox(s.map_crs_tlx,s.map_crs_brx,s.map_crs_bry,s.map_crs_tly);
    std::shared_ptr<WorldGLTransform> tf = crsmanager->Get(s.projection,GetProjection());
    if(tf)
    {
        if(!tf->IsGeneric() && tf->IsCreated())
        {
            bbload = tf->GetBoundingBoxTarget();
        }
    }

    //the wide outer drawing of the 3D view: its tiles are downloaded after those of the detailed view (that drawing
    //comes later in the frame and asks for both), and drawn as far as they are there
    std::vector<std::tuple<int,int,int>> outer;
    if(s.cascade)
    {
        outer = m_TileServerInfo.GetAppropriateTiles(bbload,s.map_scr_pixwidth,s.map_scr_pixheight);
        m_NeededOuter = outer;
        m_OuterFresh = true;
    }else
    {
        StartCacheUpdates(s,bbload);
    }
    const std::vector<std::tuple<int,int,int>> & tiles = s.cascade? outer : m_Needed;

    MapLayerStyle style = m_Style;
    bool single_band = m_TileServerInfo.IsSingleBand();
    style.m_IsRGB = !single_band;
    if(single_band && m_Style.m_Intervalb1.GetMax() <= m_Style.m_Intervalb1.GetMin())
    {
        float vmin = 1e30f, vmax = -1e30f;
        m_TileCache.DoForUsefullTiles(tiles, [&](const std::shared_ptr<WebTileBuffer> &Buffer){
            if(Buffer->TifMapR)
            {
                FOR_ROW_COL_MV(Buffer->TifMapR)
                {
                    float v = Buffer->TifMapR->data[r][c];
                    if(std::isfinite(v))
                    {
                        vmin = std::min(vmin, v);
                        vmax = std::max(vmax, v);
                    }
                }
            }
        });
        if(vmax > vmin)
        {
            m_Style.m_Intervalb1 = Interval(vmin, vmax);
            style.m_Intervalb1 = m_Style.m_Intervalb1;
        }
    }
    int drawn = 0;
    int drawns = 0;
    m_TileCache.DoForUsefullTiles(tiles, [&](const std::shared_ptr<WebTileBuffer> &Buffer){

        drawns ++;


        BoundingBox bbmaporg = Buffer->GetCurrentMapExtent();
        Interval buffermapdatainterval = single_band? style.m_Intervalb1 : m_TileServerInfo.GetDataInterval();
        std::shared_ptr<WorldGLTransform> gltransform =  crsmanager->Get(s.projection,this->GetProjection());
        if(Buffer->GetGLRTexture())
        {
            //draw the tile to screen

            DrawRasterBufferToScreen(
                    RenderTargetMain2D,Buffer->GetGLRTexture(),Buffer->GetCurrentBufferExtent(),
                    bbload,style,rm,buffermapdatainterval,bbmaporg,gltransform,
                    false,
                    Buffer->GetCurrentOriginalCols(),Buffer->GetCurrentOriginalRows(),
                    Buffer->GetCurrentOriginalDX(),Buffer->GetCurrentOriginalDY(),
                    s.map_scr_pixwidth, s.map_scr_pixheight,
                    BoundingBox(s.map_crs_tlx,s.map_crs_brx,s.map_crs_bry,s.map_crs_tly)
                    );
        }



    });


}
void MapWebTileLayer::OnDrawGeoElevation(GeoWindowState s,std::shared_ptr<WorldGLTransformManager> crsmanager,std::shared_ptr<GraphicsResourceManager> rm )
{


}
void MapWebTileLayer::OnDraw3DTransparantLayer(GeoWindowState s,std::shared_ptr<WorldGLTransformManager> crsmanager,std::shared_ptr<GraphicsResourceManager> rm )
{


}
void MapWebTileLayer::OnPrepare(std::shared_ptr<WorldGLTransformManager> crsmanager,std::shared_ptr<GraphicsResourceManager> rm )
{

    UILayer::OnPrepare(crsmanager,rm);

}
void MapWebTileLayer::OnDestroy(GeoWindowState s,std::shared_ptr<WorldGLTransformManager> crsmanager,std::shared_ptr<GraphicsResourceManager> rm )
{


}
void MapWebTileLayer::OnDrawLegend(GeoWindowState s,std::shared_ptr<WorldGLTransformManager> crsmanager,std::shared_ptr<GraphicsResourceManager> rm )
{


}
void MapWebTileLayer::OnCRSChanged(GeoWindowState s,std::shared_ptr<WorldGLTransformManager> crsmanager,std::shared_ptr<GraphicsResourceManager> rm )
{


}
