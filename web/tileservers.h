#ifndef TILESERVERS_H
#define TILESERVERS_H

#include <string>
#include <vector>
#include "../geospatial/geoprojection.h"
#include "../geospatial/shape/boundingbox.h"
#include "../geospatial/map/map.h"
#include "../util/Image.h"
#include "../util/interval.h"

typedef struct TileServerZoomLevel
{
    int zoomlevel;
    int pixwidth;
    int pixheight;
    int matrixwidth;
    int matrixheight;
    double tilesizex;
    double tilesizey;
    double extenttlx;
    double extenttly;
    double extentbrx;
    double extentbry;
    bool flipy =false;

}TileServerZoomLevel;

class TileServerInfo
{
private:
    std::string m_Name;
    std::string m_Url;
    GeoProjection m_Projection;
    std::vector<TileServerZoomLevel> m_Data;
    BoundingBox m_Box;
    std::string m_Attribution;
    int m_BackupLevel = 0;
    bool m_IsTiff = false;
    bool m_IsSingleBand = false;
    float m_max = 1.0f;
    float m_min = 0.0f;
    int m_cache_size = 200;
    int m_MaxZoomLevel = 0;
    std::function<std::vector<std::shared_ptr<GeoMapf>>(int z, int x, int y)> m_CustomTileFetcher;
    // an image tile made by the program (for example of a service in another coordinate system, reprojected)
    std::function<std::shared_ptr<Image>(int z, int x, int y)> m_CustomImageFetcher;

public:
    inline GeoProjection GetProjection()
    {
        return m_Projection;
    }
    inline BoundingBox GetBoundingBox()
    {
        return m_Box;
    }
    inline void SetProjection(GeoProjection p)
    {
        m_Projection = p;
    }

    inline void SetName(std::string name)
    {
        m_Name = name;
    }

    inline void SetUrl(std::string url)
    {
        //an ArcGIS tile service (the Esri background maps) answers a tile it does not have with a "Map data not yet
        //available" picture; with blankTile=false it answers 404, so the map shows the closest coarser tile instead
        if((url.find("/MapServer/tile/") != std::string::npos || url.find("/ImageServer/tile/") != std::string::npos) && url.find("blankTile") == std::string::npos)
        {
            url += url.find('?') == std::string::npos? "?blankTile=false" : "&blankTile=false";
        }
        m_Url = url;
    }

    inline void SetIsTiff(bool istiff)
    {
        m_IsTiff = istiff;
    }
    inline void SetIsSingleBand(bool singleband)
    {
        m_IsSingleBand = singleband;
    }
    inline bool IsSingleBand() const
    {
        return m_IsSingleBand;
    }
    inline void SetCustomTileFetcher(std::function<std::vector<std::shared_ptr<GeoMapf>>(int z, int x, int y)> fetcher)
    {
        m_CustomTileFetcher = std::move(fetcher);
    }
    inline void SetCustomImageFetcher(std::function<std::shared_ptr<Image>(int z, int x, int y)> fetcher)
    {
        m_CustomImageFetcher = std::move(fetcher);
    }
    inline void SetAttribution(std::string attrib)
    {
        m_Attribution = attrib;
    }

    inline void SetCacheSize(int x)
    {
        m_cache_size = x;
    }

    inline void SetMinMax(float min, float max)
    {
        m_min = min;
        m_max = max;
    }
    inline Interval GetDataInterval()
    {
        return Interval(m_min,m_max);
    }
    inline void SetBoundingBox(BoundingBox b)
    {
        m_Box = b;
    }
    inline void SetOutOfBoundBackupLevel(int l)
    {
        m_BackupLevel = l;
    }

    inline BoundingBox GetBoundBoxForTile(int z, int x, int y)
    {
        for(int i = 0; i < m_Data.size() ; i++){
            if(m_Data[i].zoomlevel == z)
            {

                return BoundingBox(m_Data[i].extenttlx + ((double)(x)) * m_Data[i].tilesizex,
                                   m_Data[i].extenttlx + ((double)(x+1)) * m_Data[i].tilesizex,
                                   m_Data[i].extentbry - ((double)(y)) * m_Data[i].tilesizey,
                                   m_Data[i].extentbry - ((double)(y+1)) * m_Data[i].tilesizey
                                   );
            }
        }
        return BoundingBox();

    }
    inline int GetTilePixX(int z){
        for(int i = 0; i < m_Data.size() ; i++){
            if(m_Data[i].zoomlevel == z)
            {
                return m_Data[i].pixwidth;
            }
        }
        return 1;

    }
    inline int GetTilePixY(int z){
        for(int i = 0; i < m_Data.size() ; i++){
            if(m_Data[i].zoomlevel == z)
            {
                return m_Data[i].pixheight;
            }
        }
        return 1;

    }

    inline void AddZoomLevel(int zoom, int pixwidth, int pixheight, int matrixw, int matrixh, double top, double left, double bottom, double right)
    {
        TileServerZoomLevel l;
        l.zoomlevel =zoom;
        l.pixwidth = pixwidth;
        l.pixheight = pixheight;
        l.matrixwidth = matrixw;
        l.matrixheight = matrixh;
        l.tilesizex = fabs(right-left)/((double)(matrixw));
        l.tilesizey = fabs(bottom-top)/((double)(matrixh));
        l.extentbrx = right;
        l.extentbry = bottom;
        l.extenttlx = left;
        l.extenttly = top;
        m_Data.push_back(l);

        m_MaxZoomLevel = std::max(zoom,m_MaxZoomLevel);
    }

    inline void AddZoomLevels(std::vector<std::string> l)
    {
        for(int i = 0; i < l.size(); i++)
        {
            std::vector<std::string> zl = string_split(l[i],';');
            if(zl.size() == 9)
            {
                bool error = false;
                for(int j= 0; j < zl.size(); j++)
                {
                    bool ok = true;
                    StringToDouble(zl[j], &ok);
                    if(!ok)
                    {
                        error = true;
                        break;
                    }
                }
                if(!error)
                {
                    AddZoomLevel(StringToInt(zl[0]),StringToInt(zl[1]),StringToInt(zl[2]),StringToInt(zl[3]),StringToInt(zl[4]),StringToDouble(zl[5]),StringToDouble(zl[6]),StringToDouble(zl[7]),StringToDouble(zl[8]));
                }
            }
        }
    }

    inline std::vector<std::string> GetZoomLevels()
    {
        std::vector<std::string> l;

        for(int i = 0; i < m_Data.size(); i++)
        {
            TileServerZoomLevel zl;
            zl = m_Data.at(i);
            l.push_back(to_string<int>(zl.zoomlevel) + ";" +
                     to_string<int>(zl.pixwidth) + ";" +
                     to_string<int>(zl.pixheight) + ";" +
                     to_string<int>(zl.matrixwidth) + ";" +
                     to_string<int>(zl.matrixheight) + ";" +
                     to_string<double>(zl.extentbrx) + ";" +
                     to_string<double>(zl.extentbry) + ";" +
                     to_string<double>(zl.extenttlx) + ";" +
                     to_string<double>(zl.extenttly) );
        }
        return l;
    }

    inline std::string GenerateUrl(int z, int x, int y)
    {
        std::string url = m_Url;
        //a WMS (as in web maps): the extent of the tile in web mercator, minx,miny,maxx,maxy
        if(url.find("{bbox-epsg-3857}") != std::string::npos)
        {
            const double e = 20037508.342789;
            double ts = 2.0 * e/(double)(1 << z);
            char b[160];
            std::snprintf(b,sizeof(b),"%.6f,%.6f,%.6f,%.6f",-e + x * ts,e - (y + 1) * ts,-e + (x + 1) * ts,e - y * ts);
            url = string_replace(url,"{bbox-epsg-3857}",b);
        }
        //rows from the south (TMS)
        url = string_replace(url,"{-y}",to_string<int>((1 << z) - 1 - y));
        //a server of several (a, b or c)
        if(url.find("{s}") != std::string::npos)
        {
            const char * sub[3] = {"a","b","c"};
            url = string_replace(url,"{s}",sub[(x + y) % 3]);
        }
        //a quadkey (Bing)
        if(url.find("{q}") != std::string::npos)
        {
            std::string q;
            for(int i = z; i > 0; i--)
            {
                int d = 0, m = 1 << (i - 1);
                if(x & m) d += 1;
                if(y & m) d += 2;
                q += (char)('0' + d);
            }
            url = string_replace(url,"{q}",q);
        }
        url = string_replace(url,"{z}",to_string<int>(z));
        url = string_replace(url,"{x}",to_string<int>(x));
        url = string_replace(url,"{y}",to_string<int>(y));

        return url;
    }

    void DownloadWebTiles(int multi, std::vector<std::tuple<int,int,int>> tiles, int max_count, std::function<void(int, std::vector<std::shared_ptr<GeoMapf>>, std::shared_ptr<Image>)> callback);

    int GetAppropriateZLevel(BoundingBox region, int pixels_width, int pixels_height);

    //create a list of required tiles for a certain region and pixel resolution
    //format is z/x/y in the returned tuples
    std::vector<std::tuple<int,int,int>> GetAppropriateTiles(BoundingBox region, int pixels_width, int pixels_height);

    static inline TileServerInfo GetCogTileServer(const std::string & name,
                                                  std::function<std::vector<std::shared_ptr<GeoMapf>>(int z, int x, int y)> fetcher,
                                                  const BoundingBox & bbox3857 = BoundingBox(-20037508.342789,20037508.342789,-20037508.342789,20037508.342789),
                                                  int max_zoom = 16)
    {
        TileServerInfo i;
        i.SetName(name);
        i.SetIsTiff(true);
        i.SetIsSingleBand(true);
        i.SetCustomTileFetcher(std::move(fetcher));
        i.SetMinMax(0.0f, 0.0f);
        i.SetProjection(GeoProjection::GetFromEPSG(3857));
        i.SetBoundingBox(bbox3857);
        for(int z = 0; z <= std::max(0, std::min(18, max_zoom)); z++)
        {
            int n = 1 << z;
            i.AddZoomLevel(z, 256, 256, n, n, -20037508.342789, -20037508.342789, 20037508.342789, 20037508.342789);
        }
        return i;
    }
};



#define TILESERVER_GOOGLEEARTH 1
#define TILESERVER_GOOGLEELEVATION 2
#define TILESERVER_ESRIEARTH 3
#define TILESERVER_OSM 4
static TileServerInfo GetDefaultTileServer(int x)
{


    //if(x == TILESERVER_GOOGLEEARTH)
    if(x == TILESERVER_GOOGLEELEVATION)
    {
        TileServerInfo i;
        i.AddZoomLevel(0,512,512,1,1,           -20037508.342789, -20037508.342789,20037508.342789,20037508.342789);
        i.AddZoomLevel(1,512,512,2,2,           -20037508.342789, -20037508.342789,20037508.342789,20037508.342789);
        i.AddZoomLevel(2,512,512,4,4,           -20037508.342789, -20037508.342789,20037508.342789,20037508.342789);
        i.AddZoomLevel(3,512,512,8,8,           -20037508.342789, -20037508.342789,20037508.342789,20037508.342789);
        i.AddZoomLevel(4,512,512,16,16,         -20037508.342789, -20037508.342789,20037508.342789,20037508.342789);
        i.AddZoomLevel(5,512,512,32,32,         -20037508.342789, -20037508.342789,20037508.342789,20037508.342789);
        i.AddZoomLevel(6,512,512,64,64,         -20037508.342789, -20037508.342789,20037508.342789,20037508.342789);
        i.AddZoomLevel(7,512,512,128,128,       -20037508.342789, -20037508.342789,20037508.342789,20037508.342789);
        i.AddZoomLevel(8,512,512,256,256,       -20037508.342789, -20037508.342789,20037508.342789,20037508.342789);
        i.AddZoomLevel(9,512,512,512,512,       -20037508.342789, -20037508.342789,20037508.342789,20037508.342789);
        i.AddZoomLevel(10,512,512,1024,1024,    -20037508.342789, -20037508.342789,20037508.342789,20037508.342789);
        i.AddZoomLevel(11,512,512,2048,2048,    -20037508.342789, -20037508.342789,20037508.342789,20037508.342789);
        i.AddZoomLevel(12,512,512,4096,4096,    -20037508.342789, -20037508.342789,20037508.342789,20037508.342789);
        i.AddZoomLevel(13,512,512,8192,8192,    -20037508.342789, -20037508.342789,20037508.342789,20037508.342789);
        i.AddZoomLevel(14,512,512,16384,16384,  -20037508.342789, -20037508.342789,20037508.342789,20037508.342789);
        //i.AddZoomLevel(15,512,512,32768,32768,  -20037508.342789, -20037508.342789,20037508.342789,20037508.342789);
        //i.AddZoomLevel(16,512,512,65536,65536,  -20037508.342789, -20037508.342789,20037508.342789,20037508.342789);
        i.SetCacheSize(400);
        i.SetOutOfBoundBackupLevel(2);
        i.SetIsTiff(true);
        i.SetName("Google Elevation Layer");
        i.SetMinMax(-8000.0,8000.0);
        i.SetBoundingBox(BoundingBox(-20037508.3427892439067364,20037508.3427892439067364,-20037508.3427892550826073, 20037508.3427892439067364));
        i.SetUrl("https://s3.amazonaws.com/elevation-tiles-prod/geotiff/{z}/{x}/{y}.tif");
        i.SetProjection(GeoProjection::GetFromEPSG(3857));
        return i;

    }else    if(x == TILESERVER_ESRIEARTH)
    {
        TileServerInfo i;
        i.AddZoomLevel(0,256,256,1,1,           -20037508.342789, -20037508.342789,20037508.342789,20037508.342789);
        i.AddZoomLevel(1,256,256,2,2,           -20037508.342789, -20037508.342789,20037508.342789,20037508.342789);
        i.AddZoomLevel(2,256,256,4,4,           -20037508.342789, -20037508.342789,20037508.342789,20037508.342789);
        i.AddZoomLevel(3,256,256,8,8,           -20037508.342789, -20037508.342789,20037508.342789,20037508.342789);
        i.AddZoomLevel(4,256,256,16,16,         -20037508.342789, -20037508.342789,20037508.342789,20037508.342789);
        i.AddZoomLevel(5,256,256,32,32,         -20037508.342789, -20037508.342789,20037508.342789,20037508.342789);
        i.AddZoomLevel(6,256,256,64,64,         -20037508.342789, -20037508.342789,20037508.342789,20037508.342789);
        i.AddZoomLevel(7,256,256,128,128,       -20037508.342789, -20037508.342789,20037508.342789,20037508.342789);
        i.AddZoomLevel(8,256,256,256,256,       -20037508.342789, -20037508.342789,20037508.342789,20037508.342789);
        i.AddZoomLevel(9,256,256,512,512,       -20037508.342789, -20037508.342789,20037508.342789,20037508.342789);
        i.AddZoomLevel(10,256,256,1024,1024,    -20037508.342789, -20037508.342789,20037508.342789,20037508.342789);
        i.AddZoomLevel(11,256,256,2048,2048,    -20037508.342789, -20037508.342789,20037508.342789,20037508.342789);
        i.AddZoomLevel(12,256,256,4096,4096,    -20037508.342789, -20037508.342789,20037508.342789,20037508.342789);
        i.AddZoomLevel(13,256,256,8192,8192,    -20037508.342789, -20037508.342789,20037508.342789,20037508.342789);
        i.AddZoomLevel(14,256,256,16384,16384,  -20037508.342789, -20037508.342789,20037508.342789,20037508.342789);
        i.AddZoomLevel(15,256,256,32768,32768,  -20037508.342789, -20037508.342789,20037508.342789,20037508.342789);
        i.AddZoomLevel(16,256,256,65536,65536,  -20037508.342789, -20037508.342789,20037508.342789,20037508.342789);
        i.AddZoomLevel(17,256,256,131072,131072,-20037508.342789, -20037508.342789,20037508.342789,20037508.342789);
        i.AddZoomLevel(18,256,256,262144,262144,-20037508.342789, -20037508.342789,20037508.342789,20037508.342789);
        i.SetCacheSize(400);
        i.SetMinMax(0,1.0);
        i.SetOutOfBoundBackupLevel(2);
        i.SetIsTiff(false);
        i.SetAttribution("Maptiles © Esri");
        i.SetName("Esri imagery");
        i.SetMinMax(0,1);
        i.SetBoundingBox(BoundingBox(-20037508.3427892439067364,20037508.3427892439067364,-20037508.3427892550826073, 20037508.3427892439067364));
        i.SetUrl("https://server.arcgisonline.com/ArcGIS/rest/services/World_Imagery/MapServer/tile/{z}/{y}/{x}");
        i.SetProjection(GeoProjection::GetFromEPSG(3857));
        return i;

    }else if(x == TILESERVER_GOOGLEEARTH)
    {
        TileServerInfo i;
        i.AddZoomLevel(0,256,256,1,1,           -20037508.342789, -20037508.342789,20037508.342789,20037508.342789);
        i.AddZoomLevel(1,256,256,2,2,           -20037508.342789, -20037508.342789,20037508.342789,20037508.342789);
        i.AddZoomLevel(2,256,256,4,4,           -20037508.342789, -20037508.342789,20037508.342789,20037508.342789);
        i.AddZoomLevel(3,256,256,8,8,           -20037508.342789, -20037508.342789,20037508.342789,20037508.342789);
        i.AddZoomLevel(4,256,256,16,16,         -20037508.342789, -20037508.342789,20037508.342789,20037508.342789);
        i.AddZoomLevel(5,256,256,32,32,         -20037508.342789, -20037508.342789,20037508.342789,20037508.342789);
        i.AddZoomLevel(6,256,256,64,64,         -20037508.342789, -20037508.342789,20037508.342789,20037508.342789);
        i.AddZoomLevel(7,256,256,128,128,       -20037508.342789, -20037508.342789,20037508.342789,20037508.342789);
        i.AddZoomLevel(8,256,256,256,256,       -20037508.342789, -20037508.342789,20037508.342789,20037508.342789);
        i.AddZoomLevel(9,256,256,512,512,       -20037508.342789, -20037508.342789,20037508.342789,20037508.342789);
        i.AddZoomLevel(10,256,256,1024,1024,    -20037508.342789, -20037508.342789,20037508.342789,20037508.342789);
        i.AddZoomLevel(11,256,256,2048,2048,    -20037508.342789, -20037508.342789,20037508.342789,20037508.342789);
        i.AddZoomLevel(12,256,256,4096,4096,    -20037508.342789, -20037508.342789,20037508.342789,20037508.342789);
        i.AddZoomLevel(13,256,256,8192,8192,    -20037508.342789, -20037508.342789,20037508.342789,20037508.342789);
        i.AddZoomLevel(14,256,256,16384,16384,  -20037508.342789, -20037508.342789,20037508.342789,20037508.342789);
        i.AddZoomLevel(15,256,256,32768,32768,  -20037508.342789, -20037508.342789,20037508.342789,20037508.342789);
        i.AddZoomLevel(16,256,256,65536,65536,  -20037508.342789, -20037508.342789,20037508.342789,20037508.342789);
        i.AddZoomLevel(17,256,256,131072,131072,-20037508.342789, -20037508.342789,20037508.342789,20037508.342789);
        i.AddZoomLevel(18,256,256,262144,262144,-20037508.342789, -20037508.342789,20037508.342789,20037508.342789);
        i.SetCacheSize(400);
        i.SetMinMax(0,1.0);
        i.SetOutOfBoundBackupLevel(2);
        i.SetName("Google Sattelite Layer");
        i.SetBoundingBox(BoundingBox(-20037508.3427892439067364,20037508.3427892439067364,-20037508.3427892550826073, 20037508.3427892439067364));
        i.SetUrl("http://mt0.google.com/vt/lyrs=s&hl=en&x={x}&y={y}&z={z}");
        i.SetProjection(GeoProjection::GetFromEPSG(3857));
        return i;
    }else if(x == TILESERVER_OSM)
    {
        TileServerInfo i;
        i.AddZoomLevel(0,256,256,1,1,           -20037508.342789, -20037508.342789,20037508.342789,20037508.342789);
        i.AddZoomLevel(1,256,256,2,2,           -20037508.342789, -20037508.342789,20037508.342789,20037508.342789);
        i.AddZoomLevel(2,256,256,4,4,           -20037508.342789, -20037508.342789,20037508.342789,20037508.342789);
        i.AddZoomLevel(3,256,256,8,8,           -20037508.342789, -20037508.342789,20037508.342789,20037508.342789);
        i.AddZoomLevel(4,256,256,16,16,         -20037508.342789, -20037508.342789,20037508.342789,20037508.342789);
        i.AddZoomLevel(5,256,256,32,32,         -20037508.342789, -20037508.342789,20037508.342789,20037508.342789);
        i.AddZoomLevel(6,256,256,64,64,         -20037508.342789, -20037508.342789,20037508.342789,20037508.342789);
        i.AddZoomLevel(7,256,256,128,128,       -20037508.342789, -20037508.342789,20037508.342789,20037508.342789);
        i.AddZoomLevel(8,256,256,256,256,       -20037508.342789, -20037508.342789,20037508.342789,20037508.342789);
        i.AddZoomLevel(9,256,256,512,512,       -20037508.342789, -20037508.342789,20037508.342789,20037508.342789);
        i.AddZoomLevel(10,256,256,1024,1024,    -20037508.342789, -20037508.342789,20037508.342789,20037508.342789);
        i.AddZoomLevel(11,256,256,2048,2048,    -20037508.342789, -20037508.342789,20037508.342789,20037508.342789);
        i.AddZoomLevel(12,256,256,4096,4096,    -20037508.342789, -20037508.342789,20037508.342789,20037508.342789);
        i.AddZoomLevel(13,256,256,8192,8192,    -20037508.342789, -20037508.342789,20037508.342789,20037508.342789);
        i.AddZoomLevel(14,256,256,16384,16384,  -20037508.342789, -20037508.342789,20037508.342789,20037508.342789);
        i.AddZoomLevel(15,256,256,32768,32768,  -20037508.342789, -20037508.342789,20037508.342789,20037508.342789);
        i.AddZoomLevel(16,256,256,65536,65536,  -20037508.342789, -20037508.342789,20037508.342789,20037508.342789);
        i.AddZoomLevel(17,256,256,131072,131072,-20037508.342789, -20037508.342789,20037508.342789,20037508.342789);
        i.AddZoomLevel(18,256,256,262144,262144,-20037508.342789, -20037508.342789,20037508.342789,20037508.342789);
        i.SetCacheSize(400);
        i.SetMinMax(0,1.0);
        i.SetOutOfBoundBackupLevel(2);
        i.SetAttribution("© <a href=\"http://openstreetmap.org\">OpenStreetMap</a> contributors");
        i.SetName("OpenStreetMaps Layer");
        i.SetBoundingBox(BoundingBox(-20037508.3427892439067364,20037508.3427892439067364,-20037508.3427892550826073, 20037508.3427892439067364));
        i.SetUrl("https://tile.openstreetmap.org/{z}/{x}/{y}.png");
        i.SetProjection(GeoProjection::GetFromEPSG(3857));
        return i;
    }



    //i.SetUrl("http://mt1.google.com/vt/lyrs=s&x={x}&y={y}&z={z}");
    //i.SetUrl("https://basemap.nationalmap.gov/arcgis/rest/services/USGSShadedReliefOnly/MapServer/WMTS/tile/1.0.0/USGSShadedReliefOnly/Default/GoogleMapsCompatible/{z}/{y}/{x}");


    //https://basemap.nationalmap.gov/arcgis/rest/services/USGSShadedReliefOnly/MapServer/WMTS/tile/1.0.0/USGSShadedReliefOnly/Default/GoogleMapsCompatible/2/1/1
    //https://basemap.nationalmap.gov/arcgis/rest/services/USGSTopo/MapServer/WMTS/tile/1.0.0/USGSTopo/Default/GoogleMapsCompatible/2/1/1

    return TileServerInfo();
};


#endif // TILESERVERS_H
