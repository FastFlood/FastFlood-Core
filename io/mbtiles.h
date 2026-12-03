#ifndef MBTILES_H
#define MBTILES_H

/*
 * MBTiles files (an SQLite database of tiles: vector tiles, PNG, JPEG or WebP) as a source of map tiles, like PMTiles
 * archives (pmtiles.h)
 *
 *  - read with the SQLite driver of GDAL, one tile at a time by its index (zoom_level, tile_column, tile_row), so files
 *    of any size open at once; a few connections, each used by one thread at a time, so tiles are read in parallel,
 *  - on the web too (http, https): GDAL reads the parts of the database it needs (/vsicurl/), slower than PMTiles,
 *  - rows are counted from the south in MBTiles (TMS): GetTile takes rows from the north, as all tiles of the map,
 *  - the kind of the tiles, the zoom levels and the area come from the metadata table (format, minzoom, maxzoom,
 *    bounds), else from the tiles; vector tiles compressed with gzip are decompressed.
 */

#include <string>
#include <vector>
#include <mutex>
#include <cstdio>
#include <cstdlib>
#include <cctype>
#include <cstring>
#include <sstream>
#include "gdal.h"
#include "ogr_api.h"
#include "pmtiles.h"

namespace PMTiles
{

class MBTilesArchive : public TileArchive
{
    std::string m_Source;          // the path or the address
    std::string m_GdalPath;        // as GDAL opens it (/vsicurl/ for the web)
    bool m_Valid = false;
    mutable std::string m_Error;
    uint8_t m_TileType = 0;
    int m_MinZoom = 0, m_MaxZoom = 14;
    double m_MinLon = -180.0, m_MinLat = -85.0511, m_MaxLon = 180.0, m_MaxLat = 85.0511;
    std::string m_MetadataJson;

    std::mutex m_Mutex;
    std::vector<GDALDatasetH> m_Free;   // connections not in use

    GDALDatasetH Acquire()
    {
        {
            std::lock_guard<std::mutex> l(m_Mutex);
            if(!m_Free.empty())
            {
                GDALDatasetH d = m_Free.back();
                m_Free.pop_back();
                return d;
            }
        }
        const char * allowed[] = {"SQLite", nullptr};
        return GDALOpenEx(m_GdalPath.c_str(), GDAL_OF_VECTOR | GDAL_OF_READONLY, allowed, nullptr, nullptr);
    }

    void Release(GDALDatasetH d)
    {
        if(d == nullptr) return;
        std::lock_guard<std::mutex> l(m_Mutex);
        if(m_Free.size() < 16) m_Free.push_back(d);
        else GDALClose(d);
    }

    // the first row of a query, as texts (empty: no row)
    static std::vector<std::string> Row(GDALDatasetH d, const std::string & sql)
    {
        std::vector<std::string> out;
        OGRLayerH l = GDALDatasetExecuteSQL(d, sql.c_str(), nullptr, nullptr);
        if(l == nullptr) return out;
        if(OGRFeatureH f = OGR_L_GetNextFeature(l))
        {
            for(int i = 0; i < OGR_F_GetFieldCount(f); i++)
            {
                out.push_back(OGR_F_IsFieldSetAndNotNull(f, i)? OGR_F_GetFieldAsString(f, i) : "");
            }
            OGR_F_Destroy(f);
        }
        GDALDatasetReleaseResultSet(d, l);
        return out;
    }

    static std::string JsonText(const std::string & s)
    {
        std::string o = "\"";
        for(char c : s)
        {
            if(c == '"' || c == '\\') { o += '\\'; o += c; }
            else if((unsigned char)(c) < 32) { char b[8]; std::snprintf(b, sizeof(b), "\\u%04x", (unsigned)(unsigned char)(c)); o += b; }
            else o += c;
        }
        return o + "\"";
    }

    static uint8_t TypeOfFormat(const std::string & f)
    {
        if(f == "pbf" || f == "mvt") return 1;
        if(f == "png") return 2;
        if(f == "jpg" || f == "jpeg") return 3;
        if(f == "webp") return 4;
        return 0;
    }

    static uint8_t TypeOfBytes(const std::vector<uint8_t> & b)
    {
        if(b.size() >= 8 && b[0] == 0x89 && b[1] == 'P' && b[2] == 'N' && b[3] == 'G') return 2;
        if(b.size() >= 3 && b[0] == 0xFF && b[1] == 0xD8) return 3;
        if(b.size() >= 12 && std::memcmp(b.data(), "RIFF", 4) == 0 && std::memcmp(b.data() + 8, "WEBP", 4) == 0) return 4;
        return 1;
    }

    // the bytes of a tile as stored (rows from the south)
    bool Stored(int z, int x, int row, std::vector<uint8_t> & out)
    {
        out.clear();
        GDALDatasetH d = Acquire();
        if(d == nullptr) return false;
        char sql[160];
        std::snprintf(sql, sizeof(sql), "SELECT tile_data FROM tiles WHERE zoom_level = %d AND tile_column = %d AND tile_row = %d", z, x, row);
        OGRLayerH l = GDALDatasetExecuteSQL(d, sql, nullptr, nullptr);
        bool found = false;
        if(l != nullptr)
        {
            if(OGRFeatureH f = OGR_L_GetNextFeature(l))
            {
                int n = 0;
                const GByte * b = OGR_F_GetFieldAsBinary(f, 0, &n);
                if(b != nullptr && n > 0)
                {
                    out.assign(b, b + n);
                    found = true;
                }
                OGR_F_Destroy(f);
            }
            GDALDatasetReleaseResultSet(d, l);
        }
        Release(d);
        return found;
    }

public:
    explicit MBTilesArchive(const std::string & source) : m_Source(source)
    {
        bool web = source.rfind("http://", 0) == 0 || source.rfind("https://", 0) == 0;
        m_GdalPath = web? "/vsicurl/" + source : source;
    }

    ~MBTilesArchive() override
    {
        for(GDALDatasetH d : m_Free) GDALClose(d);
    }

    std::string Kind() const override { return "MBTiles"; }

    bool Initialize() override
    {
        GDALDatasetH d = Acquire();
        if(d == nullptr)
        {
            m_Error = "not an MBTiles file (an SQLite database with a table of tiles)";
            return false;
        }
        //the metadata: also kept as JSON (with the json entry of vector tiles: their layers)
        std::string format;
        std::ostringstream meta;
        meta << "{";
        bool any = false, have_min = false, have_max = false;
        if(OGRLayerH l = GDALDatasetExecuteSQL(d, "SELECT name, value FROM metadata", nullptr, nullptr))
        {
            while(OGRFeatureH f = OGR_L_GetNextFeature(l))
            {
                std::string k = OGR_F_GetFieldAsString(f, 0), v = OGR_F_GetFieldAsString(f, 1);
                OGR_F_Destroy(f);
                if(k == "format") format = v;
                else if(k == "minzoom") { m_MinZoom = std::atoi(v.c_str()); have_min = true; }
                else if(k == "maxzoom") { m_MaxZoom = std::atoi(v.c_str()); have_max = true; }
                else if(k == "bounds")
                {
                    double w, s, e, n;
                    if(std::sscanf(v.c_str(), "%lf,%lf,%lf,%lf", &w, &s, &e, &n) == 4 && w < e && s < n)
                    {
                        m_MinLon = w; m_MinLat = s; m_MaxLon = e; m_MaxLat = n;
                    }
                }
                if(k == "json")
                {
                    //(the vector layers of the tiles, as in the metadata of PMTiles)
                    std::string j = v;
                    size_t a = j.find_first_not_of(" \t\r\n");
                    if(a != std::string::npos && j[a] == '{' && j.find_last_of('}') != std::string::npos)
                    {
                        std::string inner = j.substr(a + 1, j.find_last_of('}') - a - 1);
                        if(inner.find_first_not_of(" \t\r\n") != std::string::npos)
                        {
                            meta << (any? "," : "") << inner;
                            any = true;
                        }
                    }
                    continue;
                }
                meta << (any? "," : "") << JsonText(k) << ":" << JsonText(v);
                any = true;
            }
            GDALDatasetReleaseResultSet(d, l);
        }
        meta << "}";
        m_MetadataJson = meta.str();
        //no zoom levels in the metadata: those of the tiles
        if(!have_min || !have_max)
        {
            std::vector<std::string> r = Row(d, "SELECT MIN(zoom_level), MAX(zoom_level) FROM tiles");
            if(r.size() == 2 && !r[0].empty())
            {
                if(!have_min) m_MinZoom = std::atoi(r[0].c_str());
                if(!have_max) m_MaxZoom = std::atoi(r[1].c_str());
            }else if(r.empty())
            {
                Release(d);
                m_Error = "no table of tiles in it";
                return false;
            }
        }
        m_MinZoom = std::max(0, std::min(30, m_MinZoom));
        m_MaxZoom = std::max(m_MinZoom, std::min(30, m_MaxZoom));
        m_TileType = TypeOfFormat(format);
        //no format: from the bytes of a tile
        if(m_TileType == 0)
        {
            std::vector<std::string> r = Row(d, "SELECT zoom_level, tile_column, tile_row FROM tiles LIMIT 1");
            Release(d);
            d = nullptr;
            std::vector<uint8_t> b;
            if(r.size() == 3 && Stored(std::atoi(r[0].c_str()), std::atoi(r[1].c_str()), std::atoi(r[2].c_str()), b))
            {
                m_TileType = TypeOfBytes(b);
            }else
            {
                m_TileType = 1;
            }
        }
        Release(d);
        m_Valid = true;
        return true;
    }

    bool IsValid() const override { return m_Valid; }
    const std::string & Error() const override { return m_Error; }
    uint8_t TileType() const override { return m_TileType; }
    int MinZoom() const override { return m_MinZoom; }
    int MaxZoom() const override { return m_MaxZoom; }
    const std::string & MetadataJson() const override { return m_MetadataJson; }
    BoundingBox GetBoundingBox3857() const override { return Box3857(m_MinLon, m_MinLat, m_MaxLon, m_MaxLat); }

    bool GetTile(int z, int x, int y, std::vector<uint8_t> & out_bytes) override
    {
        if(!m_Valid || z < m_MinZoom || z > m_MaxZoom || z > 30 || x < 0 || y < 0) return false;
        int n = 1 << z;
        if(x >= n || y >= n) return false;
        std::vector<uint8_t> raw;
        if(!Stored(z, x, n - 1 - y, raw)) return false;
        //(vector tiles are mostly compressed with gzip)
        if(raw.size() >= 2 && raw[0] == 0x1F && raw[1] == 0x8B)
        {
            return Gunzip(raw.data(), raw.size(), out_bytes);
        }
        out_bytes.swap(raw);
        return true;
    }
};

// the source of the tiles of a file or an address: an MBTiles file (by its name or its first bytes) or a PMTiles archive
inline std::shared_ptr<TileArchive> OpenTileArchive(const std::string & source)
{
    std::string low = source;
    for(char & c : low) c = (char)(std::tolower((unsigned char)(c)));
    size_t q = low.find('?');
    std::string path = q == std::string::npos? low : low.substr(0, q);
    bool mb = path.size() > 8 && path.compare(path.size() - 8, 8, ".mbtiles") == 0;
    bool web = low.rfind("http://", 0) == 0 || low.rfind("https://", 0) == 0;
    if(!mb && !web)
    {
        //(a file without the extension: an SQLite database is MBTiles)
        if(VSILFILE * f = VSIFOpenL(source.c_str(), "rb"))
        {
            char head[16] = {0};
            VSIFReadL(head, 1, 16, f);
            VSIFCloseL(f);
            mb = std::memcmp(head, "SQLite format 3", 15) == 0;
        }
    }
    if(mb) return std::make_shared<MBTilesArchive>(source);
    return std::make_shared<PMTilesArchive>(source);
}

} // namespace PMTiles

#endif // MBTILES_H
