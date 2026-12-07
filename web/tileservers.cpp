#include "tileservers.h"
#include "../common/defines.h"
#include "../common/fferror.h"
#include "../web/download.h"
#include <tuple>
#include <thread>
#include <atomic>
#include <filesystem>
#include <fstream>
#include <chrono>
#include <algorithm>
#include <functional>
#include <curl/curl.h>
#include "../io/iogdal.h"

#include "../external/nanovg/stb_image.h"
#include "../util/Image.h"
#include "../common/threading/background.h"
#include "../common/fhcache.h"


int TileServerInfo::GetAppropriateZLevel(BoundingBox region, int pixels_width, int pixels_height)
{
    //pixels_width /=2;
    //pixels_height /=2;
    //pixel size (in CRS units) for the request
    float res_x = std::fabs((region.GetSizeX())/((double)pixels_width));
    float res_y = std::fabs((region.GetSizeY())/((double)pixels_height));

    //take the minimum required
    float res_target =std::min(res_x,res_y);

    //check all levels to find the closest available
    int level_select = -1;
    double ratio_smallest = 1e30;
    for(int i = 0; i < m_Data.size(); i++)
    {
        double pixelsize =( std::fabs(m_Data[i].extentbrx - m_Data[i].extenttlx)/((double)std::max(1,m_Data[i].matrixwidth)))/((double)(m_Data[i].pixwidth));
        double ratio = std::max(res_target/pixelsize,pixelsize/res_target);
        if(ratio < ratio_smallest)
        {
            ratio_smallest = ratio;
            level_select = i;
        }

    }
    if(level_select < 0)
    {
        return 0;
    }
    return m_Data[level_select].zoomlevel;
}

//some assumptions of pseudo-mercator in here?
//ymax and ymin go from top left to bottom right?
std::vector<std::tuple<int,int,int>> TileServerInfo::GetAppropriateTiles(BoundingBox region, int pixels_width, int pixels_height)
{
    //pixels_width /=2;
    //pixels_height /=2;
    //pixel size (in CRS units) for the request
    float res_x = std::fabs((region.GetSizeX())/((double)pixels_width));
    float res_y = std::fabs((region.GetSizeY())/((double)pixels_height));

    //take the minimum required
    float res_target =std::min(res_x,res_y);

    //check all levels to find the closest available
    int level_select = -1;
    double ratio_smallest = 1e30;
    for(int i = 0; i < m_Data.size(); i++)
    {
        double pixelsize =( std::fabs(m_Data[i].extentbrx - m_Data[i].extenttlx)/((double)std::max(1,m_Data[i].matrixwidth)))/((double)(m_Data[i].pixwidth));
        double ratio = std::max(res_target/pixelsize,pixelsize/res_target);
        if(ratio < ratio_smallest)
        {
            ratio_smallest = ratio;
            level_select = i;
        }

    }
    if(level_select < 0)
    {
        FF_ERROR("Not appropriate zoom level found for pixel size: " + to_string<float>(res_target));
        return {};
    }

    double coord_min_x= m_Data[level_select].extenttlx;
    double coord_max_x= m_Data[level_select].extentbrx;
    double coord_min_y= m_Data[level_select].extentbry;
    double coord_max_y= m_Data[level_select].extenttly;
    if(coord_min_y > coord_max_y)
    {
        double temp = coord_min_y;
        coord_min_y = coord_max_y;
        coord_max_y = temp;
    }
    if(coord_min_x > coord_max_x)
    {
        double temp = coord_min_x;
        coord_min_x = coord_max_x;
        coord_max_x = temp;
    }


    double coord_range_x= std::fabs(coord_max_x - coord_min_x);
    double coord_range_y= std::fabs(coord_max_y - coord_min_y);

    int tile_res = m_Data[level_select].pixwidth;

    int res_level = m_Data[level_select].zoomlevel;

    double xmin_demd = region.GetMinX();
    double ymin_demd = region.GetMinY();
    double xmax_demd = region.GetMaxX();
    double ymax_demd = region.GetMaxY();

    double sizex = xmax_demd-xmin_demd;
    double sizey = ymax_demd-ymin_demd;

    double cellsizex = ( std::fabs(m_Data[level_select].extentbrx - m_Data[level_select].extenttlx)/((double)std::max(1,m_Data[level_select].matrixwidth)))/((double)(m_Data[level_select].pixwidth));
    double cellsizey = ( std::fabs(m_Data[level_select].extentbry - m_Data[level_select].extenttly)/((double)std::max(1,m_Data[level_select].matrixheight)))/((double)(m_Data[level_select].pixheight));
    int pixelsx = std::round(sizex/cellsizex);
    int pixelsy = std::round(sizey/cellsizey);

    int tile_tl_xi;
    int tile_tl_yi;
    int tile_br_xi;
    int tile_br_yi;

    int tile_ntiles_x = m_Data[level_select].matrixwidth;
    int tile_ntiles_y = m_Data[level_select].matrixheight;

    tile_tl_xi = std::max(0,(int)std::floor((region.GetMinX() - coord_min_x)/(coord_range_x/tile_ntiles_x)));
    tile_tl_yi = std::max(0,(int)(tile_ntiles_y - 1 - std::floor((region.GetMaxY() - coord_min_y)/(coord_range_y/tile_ntiles_y))));
    tile_br_xi = std::max(0,(int)std::floor((region.GetMaxX() - coord_min_y)/(coord_range_x/tile_ntiles_x)));
    tile_br_yi = std::max(0,(int)(tile_ntiles_y -1 - std::floor((region.GetMinY() - coord_min_y)/(coord_range_y/tile_ntiles_y))));

    tile_br_xi += 1;
    //tile_tl_yi += 1;
    //tile_br_xi += 1;
    tile_br_yi += 1;

    int nr_tiles = std::max(1,1+std::abs(tile_tl_xi - tile_br_xi))*std::max(1,1+std::abs(tile_tl_yi - tile_br_yi));

    //first get all url's
    std::vector<std::tuple<int,int,int>> ret;
    for(int j = tile_tl_xi; j < tile_br_xi+1; j++)
    {
        for(int k = tile_tl_yi; k < tile_br_yi+1; k++)
        {
            int x = j;
            int y = k;
            int z = res_level;

            ret.push_back(std::make_tuple<int,int,int>(std::move(z),std::move(x),std::move(y)));
        }
    }

    return ret;


}

// --- a cache of web tiles on disk, and one kept connection per thread --------------------------------------------------
//the tiles of the basemaps and web layers are kept on disk for two weeks (<home>/FastHazard/cache/tiles, within the limit
//of the tile cache, fhcache.h: the oldest go first), so a place seen before shows at once; a download reuses the connection of its thread
static std::filesystem::path FHTileCacheDir()
{
    static std::filesystem::path dir = []()
    {
        //(the folder is shared with the Storage section of the settings, fhcache.h)
        std::filesystem::path d = fhcache::TileDir();
        //(the cache is kept within its limit by fhcache::Trim, at the start, every few minutes and on closing)
        return d;
    }();
    return dir;
}

static std::filesystem::path FHTileCachePath(const std::string & url)
{
    char b[32];
    std::snprintf(b,sizeof(b),"%016llx",(unsigned long long)(std::hash<std::string>{}(url)));
    return FHTileCacheDir() / (std::string(b) + ".tile");
}

static bool FHTileCacheRead(const std::string & url, std::vector<unsigned char> & data)
{
    try
    {
        std::filesystem::path p = FHTileCachePath(url);
        std::error_code ec;
        if(!std::filesystem::exists(p,ec)) return false;
        auto age = std::filesystem::file_time_type::clock::now() - std::filesystem::last_write_time(p,ec);
        if(ec || age > std::chrono::hours(24 * 14)) return false;
        std::ifstream f(p,std::ios::binary);
        data.assign(std::istreambuf_iterator<char>(f),std::istreambuf_iterator<char>());
        return !data.empty();
    }catch(...)
    {
        return false;
    }
}

static void FHTileCacheWrite(const std::string & url, const std::vector<unsigned char> & data)
{
    try
    {
        std::filesystem::path p = FHTileCachePath(url);
        std::filesystem::path tmp = p.string() + ".part";
        {
            std::ofstream f(tmp,std::ios::binary);
            f.write((const char *)(data.data()),(std::streamsize)(data.size()));
            if(!f.good()) return;
        }
        std::error_code ec;
        std::filesystem::rename(tmp,p,ec);
    }catch(...)
    {
    }
}

// the headers of a tile: an ArcGIS server says "blank-tile: true" for a tile it has no data for (a placeholder picture)
static size_t FHTileHeader(char * buf, size_t size, size_t n, void * user)
{
    std::string h(buf,size * n);
    for(char & ch : h) ch = (char)(std::tolower((unsigned char)(ch)));
    if(h.rfind("blank-tile:",0) == 0 && h.find("true") != std::string::npos) *(bool *)(user) = true;
    return size * n;
}

static size_t FHTileWrite(void * ptr, size_t size, size_t n, void * user)
{
    std::vector<unsigned char> * out = (std::vector<unsigned char> *)(user);
    out->insert(out->end(),(unsigned char *)(ptr),(unsigned char *)(ptr) + size * n);
    return size * n;
}

// one tile: from the cache, else downloaded with the kept connection of this thread (cached by the caller once it could
// be read)
static bool FHFetchTile(const std::string & url, std::vector<unsigned char> & data, bool & cached)
{
    data.clear();
    cached = FHTileCacheRead(url,data);
    if(cached) return true;
    struct ThreadCurl
    {
        CURL * h = nullptr;
        ~ThreadCurl() { if(h) curl_easy_cleanup(h); }
    };
    thread_local ThreadCurl tc;
    if(tc.h == nullptr) tc.h = curl_easy_init();
    if(tc.h == nullptr) return false;
    CURL * curl = tc.h;
    curl_easy_reset(curl);
    curl_easy_setopt(curl,CURLOPT_URL,url.c_str());
    curl_easy_setopt(curl,CURLOPT_WRITEFUNCTION,FHTileWrite);
    curl_easy_setopt(curl,CURLOPT_WRITEDATA,&data);
    bool blank = false;
    curl_easy_setopt(curl,CURLOPT_HEADERFUNCTION,FHTileHeader);
    curl_easy_setopt(curl,CURLOPT_HEADERDATA,&blank);
    curl_easy_setopt(curl,CURLOPT_USERAGENT,"FastFloodApp");
    curl_easy_setopt(curl,CURLOPT_FOLLOWLOCATION,1L);
    curl_easy_setopt(curl,CURLOPT_SSL_VERIFYPEER,0L);
    curl_easy_setopt(curl,CURLOPT_SSL_VERIFYHOST,0L);
    curl_easy_setopt(curl,CURLOPT_TIMEOUT,30L);
    curl_easy_setopt(curl,CURLOPT_CONNECTTIMEOUT,10L);
    curl_easy_setopt(curl,CURLOPT_NOSIGNAL,1L);
    curl_easy_setopt(curl,CURLOPT_TCP_KEEPALIVE,1L);
    curl_easy_setopt(curl,CURLOPT_ACCEPT_ENCODING,"");
    CURLcode res = curl_easy_perform(curl);
    long code = 0;
    curl_easy_getinfo(curl,CURLINFO_RESPONSE_CODE,&code);
    //(a placeholder tile is no tile: the closest coarser one is shown)
    if(res != CURLE_OK || code != 200 || data.empty() || blank)
    {
        data.clear();
        return false;
    }
    return true;
}

void TileServerInfo::DownloadWebTiles(int multi, std::vector<std::tuple<int,int,int>> tiles, int max_count, std::function<void(int, std::vector<std::shared_ptr<GeoMapf>>,std::shared_ptr<Image>)> callback)
{
    if(g_doprint_debug)
    {
        std::cout << "download tiles: "<< tiles.size() << std::endl;
    }
    if(m_CustomTileFetcher || m_CustomImageFetcher)
    {
        int n = (int)std::min(tiles.size(),(size_t)max_count);
        std::vector<std::thread> workers;
        std::atomic<int> next{0};
        int nthreads = std::max(1, std::min(multi, n));
        for(int t = 0; t < nthreads; t++)
        {
            workers.emplace_back([&]()
            {
                while(true)
                {
                    int idx = next.fetch_add(1);
                    if(idx >= n) break;
                    int z = std::get<0>(tiles[idx]);
                    int x = std::get<1>(tiles[idx]);
                    int y = std::get<2>(tiles[idx]);
                    if(m_CustomImageFetcher)
                    {
                        callback(idx, {}, m_CustomImageFetcher(z, x, y));
                        continue;
                    }
                    std::vector<std::shared_ptr<GeoMapf>> ret = m_CustomTileFetcher(z, x, y);
                    callback(idx, std::move(ret), nullptr);
                }
            });
        }
        for(auto & w : workers) w.join();
        return;
    }
    //a single tile (the workers of the layers ask one at a time): the cache, or the kept connection of this thread
    if(std::min(tiles.size(),(size_t)max_count) == 1)
    {
        std::string url = this->GenerateUrl(std::get<0>(tiles[0]),std::get<1>(tiles[0]),std::get<2>(tiles[0]));
        std::vector<unsigned char> data;
        bool cached = false;
        if(!FHFetchTile(url,data,cached))
        {
            callback(0,{},nullptr);
            return;
        }
        if(m_IsTiff)
        {
            std::vector<std::shared_ptr<GeoMapf>> maps = GetRasterListFromByteArray(data);
            if(!maps.empty() && !cached) FHTileCacheWrite(url,data);
            callback(0,maps,nullptr);
        }else
        {
            std::shared_ptr<Image> img(new Image(data));
            if(img && *img && !cached) FHTileCacheWrite(url,data);
            callback(0,{},img);
        }
        return;
    }
    std::vector<std::string> urls;
    //generate url's
    for(size_t i = 0; i < std::min(tiles.size(),(size_t)max_count); i++)
    {
        //z,x,y
        std::string url = this->GenerateUrl(std::get<0>(tiles[i]),std::get<1>(tiles[i]),std::get<2>(tiles[i]));
        urls.push_back(url);
    }

    //do the download function
    DownloadFileBytesAndWait(urls,multi,{},[callback,this](int i, std::vector<unsigned char> &data)
    {
        std::vector<std::shared_ptr<GeoMapf>> ret;
        //parse the bytes coming in
        if(m_IsTiff)
        {
            //read as geotiff with GDAL
            ret = GetRasterListFromByteArray(data);

            callback(i,ret,nullptr);
        }else
        {
            callback(i,{},std::shared_ptr<Image>(new Image(data)));

        }
    });

}
