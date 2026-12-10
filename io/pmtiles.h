#ifndef PMTILES_H
#define PMTILES_H

#include <string>
#include <vector>
#include <memory>
#include <mutex>
#include <fstream>
#include <unordered_map>
#include <cstring>
#include <cmath>
#include <algorithm>
#include <atomic>
#include <list>
#include <zlib.h>
#include "cpl_vsi.h"
#include "curl/curl.h"
#include "gdal_priv.h"
#include "../geospatial/shape/shapefile.h"
#include "../geospatial/shape/boundingbox.h"

namespace PMTiles
{

// name lookups and TLS sessions shared by every request of every archive
inline std::mutex & SharedCurlMutex(int d)
{
    static std::mutex m[16];
    return m[(unsigned)(d) & 15u];
}
inline CURLSH * SharedCurl()
{
    static CURLSH * sh = []()
    {
        CURLSH * s = curl_share_init();
        if(s != nullptr)
        {
            curl_share_setopt(s, CURLSHOPT_LOCKFUNC, (curl_lock_function)([](CURL *, curl_lock_data d, curl_lock_access, void *){ SharedCurlMutex((int)(d)).lock(); }));
            curl_share_setopt(s, CURLSHOPT_UNLOCKFUNC, (curl_unlock_function)([](CURL *, curl_lock_data d, void *){ SharedCurlMutex((int)(d)).unlock(); }));
            curl_share_setopt(s, CURLSHOPT_SHARE, CURL_LOCK_DATA_DNS);
            curl_share_setopt(s, CURLSHOPT_SHARE, CURL_LOCK_DATA_SSL_SESSION);
        }
        return s;
    }();
    return sh;
}


inline uint16_t ReadU16LE(const uint8_t * p)
{
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

inline uint32_t ReadU32LE(const uint8_t * p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

inline int32_t ReadI32LE(const uint8_t * p)
{
    uint32_t u = ReadU32LE(p);
    int32_t s;
    std::memcpy(&s, &u, sizeof(s));
    return s;
}

inline uint64_t ReadU64LE(const uint8_t * p)
{
    uint64_t v = 0;
    for(int i = 0; i < 8; i++) v |= ((uint64_t)p[i] << (8 * i));
    return v;
}

inline uint64_t ReadVarint(const uint8_t * data, size_t size, size_t & pos)
{
    uint64_t res = 0;
    int shift = 0;
    while(pos < size && shift < 64)
    {
        uint8_t b = data[pos++];
        res |= ((uint64_t)(b & 0x7F)) << shift;
        if((b & 0x80) == 0) break;
        shift += 7;
    }
    return res;
}

inline void RotateHilbert(uint64_t n, uint64_t & x, uint64_t & y, uint64_t rx, uint64_t ry)
{
    if(ry == 0)
    {
        if(rx == 1)
        {
            x = n - 1 - x;
            y = n - 1 - y;
        }
        std::swap(x, y);
    }
}

inline uint64_t ZXYToTileId(int z, uint64_t x, uint64_t y)
{
    if(z == 0) return 0;
    uint64_t acc = 0;
    for(int i = 0; i < z; i++)
    {
        acc += (1ULL << (2 * i));
    }
    uint64_t n = 1ULL << z;
    uint64_t d = 0;
    uint64_t tx = x, ty = y;
    for(uint64_t s = n / 2; s > 0; s /= 2)
    {
        uint64_t rx = (tx & s) > 0 ? 1 : 0;
        uint64_t ry = (ty & s) > 0 ? 1 : 0;
        d += s * s * ((3 * rx) ^ ry);
        RotateHilbert(s, tx, ty, rx, ry);
    }
    return acc + d;
}

// (max_out: no more than this comes out; a small archive that unpacks to gigabytes is refused)
inline bool Gunzip(const uint8_t * src, size_t src_len, std::vector<uint8_t> & dst, size_t max_out = (size_t)256 << 20)
{
    if(src_len == 0) { dst.clear(); return true; }
    z_stream zs;
    std::memset(&zs, 0, sizeof(zs));
    if(inflateInit2(&zs, 16 + MAX_WBITS) != Z_OK)
    {
        // Try raw deflate / zlib header fallback
        std::memset(&zs, 0, sizeof(zs));
        if(inflateInit(&zs) != Z_OK) return false;
    }
    zs.next_in = (Bytef *)src;
    zs.avail_in = (uInt)src_len;
    dst.clear();
    uint8_t buf[32768];
    int ret = Z_OK;
    do
    {
        zs.next_out = buf;
        zs.avail_out = sizeof(buf);
        ret = inflate(&zs, 0);
        if(dst.size() < zs.total_out)
        {
            dst.insert(dst.end(), buf, buf + (zs.total_out - dst.size()));
        }
        if(dst.size() > max_out)
        {
            inflateEnd(&zs);
            dst.clear();
            return false;
        }
    } while(ret == Z_OK);
    inflateEnd(&zs);
    return ret == Z_STREAM_END;
}

struct DirEntry
{
    uint64_t tile_id = 0;
    uint64_t offset = 0;
    uint32_t length = 0;
    uint32_t run_length = 0;
};

inline std::vector<DirEntry> DeserializeDirectory(const uint8_t * data, size_t size)
{
    std::vector<DirEntry> entries;
    size_t pos = 0;
    uint64_t num_entries = ReadVarint(data, size, pos);
    //(every entry has four numbers of at least a byte: a larger count is a broken or hostile directory, not memory to
    //take; found by fuzzing, test/fuzz/fuzz_pmtiles.cc)
    if(pos > size || num_entries > (size - pos) / 4)
    {
        return entries;
    }
    entries.resize((size_t)num_entries);
    uint64_t last_id = 0;
    for(size_t i = 0; i < (size_t)num_entries; i++)
    {
        uint64_t v = ReadVarint(data, size, pos);
        entries[i].tile_id = last_id + v;
        last_id = entries[i].tile_id;
    }
    for(size_t i = 0; i < (size_t)num_entries; i++)
    {
        entries[i].run_length = (uint32_t)ReadVarint(data, size, pos);
    }
    for(size_t i = 0; i < (size_t)num_entries; i++)
    {
        entries[i].length = (uint32_t)ReadVarint(data, size, pos);
    }
    for(size_t i = 0; i < (size_t)num_entries; i++)
    {
        uint64_t v = ReadVarint(data, size, pos);
        if(v == 0 && i > 0)
        {
            entries[i].offset = entries[i - 1].offset + entries[i - 1].length;
        }else
        {
            entries[i].offset = v - 1;
        }
    }
    return entries;
}

inline const DirEntry * FindEntry(const std::vector<DirEntry> & dir, uint64_t tile_id)
{
    if(dir.empty()) return nullptr;
    int lo = 0, hi = (int)dir.size() - 1;
    while(lo <= hi)
    {
        int mid = lo + (hi - lo) / 2;
        if(tile_id < dir[mid].tile_id)
        {
            hi = mid - 1;
        }else if(tile_id > dir[mid].tile_id)
        {
            lo = mid + 1;
        }else
        {
            return &dir[mid];
        }
    }
    if(hi >= 0)
    {
        const DirEntry & e = dir[hi];
        if(e.run_length == 0 || (tile_id - e.tile_id) < e.run_length)
        {
            return &e;
        }
    }
    return nullptr;
}

// a source of map tiles by zoom, column and row (web mercator, rows from the north): PMTiles archives and MBTiles files,
// on this computer or on the web. Tiles are read one at a time when they are needed, so archives of any size (hundreds
// of GB) open at once and are read only where the map is.
class TileArchive
{
public:
    virtual ~TileArchive() = default;
    virtual bool Initialize() = 0;
    virtual bool IsValid() const = 0;
    // why it could not be opened
    virtual const std::string & Error() const = 0;
    // 1 vector tiles (MVT), 2 PNG, 3 JPEG, 4 WebP, 0 not known
    virtual uint8_t TileType() const = 0;
    bool IsVector() const { return TileType() == 1; }
    virtual int MinZoom() const = 0;
    virtual int MaxZoom() const = 0;
    virtual const std::string & MetadataJson() const = 0;
    virtual BoundingBox GetBoundingBox3857() const = 0;
    // the bytes of a tile (decompressed); false when there is none
    virtual bool GetTile(int z, int x, int y, std::vector<uint8_t> & out_bytes) = 0;
    // the kind of the source: "PMTiles" or "MBTiles"
    virtual std::string Kind() const = 0;

    // a box of longitudes and latitudes in web mercator
    static BoundingBox Box3857(double min_lon, double min_lat, double max_lon, double max_lat)
    {
        const double R = 6378137.0;
        const double PI = 3.14159265358979323846;
        auto x = [&](double lon){ return lon * PI / 180.0 * R; };
        auto y = [&](double lat){
            double clat = std::max(-85.05112878, std::min(85.05112878, lat));
            double rad = clat * PI / 180.0;
            return R * std::log(std::tan(PI * 0.25 + 0.5 * rad));
        };
        return BoundingBox(x(min_lon), x(max_lon), y(min_lat), y(max_lat));
    }

    // Decodes an MVT tile into a ShapeFile in EPSG:3857
    static std::shared_ptr<ShapeFile> DecodeMVTTile(const std::vector<uint8_t> & mvt_bytes, int z, int x, int y);
};

// a file on this computer, read at any place by several threads at once (a few open handles, each used by one thread
// at a time); 64-bit offsets, so files of any size
class FHRandomAccessFile
{
    std::string m_Path;
    std::mutex m_Mutex;
    std::vector<VSILFILE *> m_Free;
    int m_Open = 0;

public:
    explicit FHRandomAccessFile(const std::string & path) : m_Path(path) {}
    ~FHRandomAccessFile()
    {
        for(VSILFILE * f : m_Free) VSIFCloseL(f);
    }

    bool Read(uint64_t offset, uint64_t length, std::vector<uint8_t> & out)
    {
        VSILFILE * f = nullptr;
        {
            std::lock_guard<std::mutex> l(m_Mutex);
            if(!m_Free.empty())
            {
                f = m_Free.back();
                m_Free.pop_back();
            }
        }
        if(f == nullptr)
        {
            f = VSIFOpenL(m_Path.c_str(), "rb");
            if(f == nullptr) return false;
            std::lock_guard<std::mutex> l(m_Mutex);
            m_Open++;
        }
        out.resize((size_t)length);
        bool ok = VSIFSeekL(f, (vsi_l_offset)offset, SEEK_SET) == 0 && VSIFReadL(out.data(), 1, (size_t)length, f) == (size_t)length;
        {
            //(at most 16 handles are kept open)
            std::lock_guard<std::mutex> l(m_Mutex);
            if(m_Free.size() < 16) { m_Free.push_back(f); f = nullptr; }
            else m_Open--;
        }
        if(f != nullptr) VSIFCloseL(f);
        return ok;
    }
};

class PMTilesArchive : public TileArchive
{
    std::string m_Source;
    bool m_IsRemote = false;
    bool m_Valid = false;
    mutable std::string m_Error;

    uint64_t m_RootDirOffset = 0;
    uint64_t m_RootDirLength = 0;
    uint64_t m_MetadataOffset = 0;
    uint64_t m_MetadataLength = 0;
    uint64_t m_LeafDirsOffset = 0;
    uint64_t m_LeafDirsLength = 0;
    uint64_t m_TileDataOffset = 0;
    uint64_t m_TileDataLength = 0;

    uint8_t m_InternalCompression = 1;
    uint8_t m_TileCompression = 1;
    uint8_t m_TileType = 1; // 1=MVT, 2=PNG, 3=JPEG, 4=WEBP
    int m_MinZoom = 0;
    int m_MaxZoom = 14;
    double m_MinLon = -180.0, m_MinLat = -85.0511, m_MaxLon = 180.0, m_MaxLat = 85.0511;

    std::vector<DirEntry> m_RootDir;
    std::string m_MetadataJson;

    //the leaf directories read last (an archive of the world has many: at most 64 MB of them are kept)
    std::mutex m_Mutex;
    typedef std::shared_ptr<const std::vector<DirEntry>> Leaf;
    std::list<uint64_t> m_LeafOrder;
    std::unordered_map<uint64_t, std::pair<Leaf, std::list<uint64_t>::iterator>> m_LeafCache;
    size_t m_LeafBytes = 0;
    std::unique_ptr<FHRandomAccessFile> m_File;

    Leaf CachedLeaf(uint64_t key)
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        auto it = m_LeafCache.find(key);
        if(it == m_LeafCache.end()) return nullptr;
        m_LeafOrder.splice(m_LeafOrder.begin(), m_LeafOrder, it->second.second);
        return it->second.first;
    }

    void KeepLeaf(uint64_t key, Leaf leaf)
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        if(m_LeafCache.count(key)) return;
        m_LeafOrder.push_front(key);
        m_LeafCache[key] = {leaf, m_LeafOrder.begin()};
        m_LeafBytes += leaf->size() * sizeof(DirEntry);
        while(m_LeafBytes > ((size_t)(64) << 20) && m_LeafOrder.size() > 1)
        {
            uint64_t old = m_LeafOrder.back();
            m_LeafOrder.pop_back();
            auto it = m_LeafCache.find(old);
            if(it != m_LeafCache.end())
            {
                m_LeafBytes -= it->second.first->size() * sizeof(DirEntry);
                m_LeafCache.erase(it);
            }
        }
    }

    static size_t CurlWriteCb(void * ptr, size_t size, size_t nmemb, void * userdata)
    {
        auto * out = static_cast<std::vector<uint8_t> *>(userdata);
        size_t total = size * nmemb;
        const uint8_t * b = static_cast<const uint8_t *>(ptr);
        out->insert(out->end(), b, b + total);
        return total;
    }

    bool ReadRange(uint64_t offset, uint64_t length, std::vector<uint8_t> & out) const
    {
        out.clear();
        if(length == 0) return true;
        if(!m_IsRemote)
        {
            //(the file stays open: no opening and searching for every tile)
            return m_File && m_File->Read(offset, length, out);
        }
        //one connection per thread, kept open: the requests of a thread reuse it (no new connection and handshake for
        //every tile); the handle is closed when the thread ends
        struct ThreadCurl
        {
            CURL * h = nullptr;
            ~ThreadCurl() { if(h) curl_easy_cleanup(h); }
        };
        thread_local ThreadCurl tc;
        if(tc.h == nullptr) tc.h = curl_easy_init();
        CURL * curl = tc.h;
        if(!curl) return false;
        curl_easy_reset(curl);
        std::string range = std::to_string(offset) + "-" + std::to_string(offset + length - 1);
        curl_easy_setopt(curl, CURLOPT_URL, m_Source.c_str());
        curl_easy_setopt(curl, CURLOPT_RANGE, range.c_str());
        curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, CurlWriteCb);
        curl_easy_setopt(curl, CURLOPT_WRITEDATA, &out);
        curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
        curl_easy_setopt(curl, CURLOPT_USERAGENT, "FastHazard-PMTiles");
        curl_easy_setopt(curl, CURLOPT_TIMEOUT, 20L);
        //(as the other connections of the program: the certificates of the system are not always found by curl)
        curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 0L);
        curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 0L);
        //(name lookups and TLS sessions shared by all requests: no full handshake for every tile)
        if(CURLSH * sh = SharedCurl()) curl_easy_setopt(curl, CURLOPT_SHARE, sh);
        curl_easy_setopt(curl, CURLOPT_TCP_KEEPALIVE, 1L);
        curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 10L);
        curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
        CURLcode res = curl_easy_perform(curl);
        long code = 0;
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &code);
        if(res != CURLE_OK)
        {
            m_Error = std::string("connection failed: ") + curl_easy_strerror(res);
            return false;
        }
        if(code != 200 && code != 206)
        {
            m_Error = "the server answered HTTP " + std::to_string(code);
            return false;
        }
        //a server that ignores the range sends the whole file: the part that was asked for
        if(code == 200 && out.size() > length)
        {
            if(out.size() < offset + length)
            {
                m_Error = "the server sent less than the archive needs";
                return false;
            }
            out = std::vector<uint8_t>(out.begin() + (std::ptrdiff_t)(offset),out.begin() + (std::ptrdiff_t)(offset + length));
        }
        return !out.empty();
    }

    bool DecompressInternal(const std::vector<uint8_t> & raw, std::vector<uint8_t> & out) const
    {
        if(m_InternalCompression == 2) return Gunzip(raw.data(), raw.size(), out);
        out = raw;
        return true;
    }

    bool DecompressTile(const std::vector<uint8_t> & raw, std::vector<uint8_t> & out) const
    {
        if(m_TileCompression == 2) return Gunzip(raw.data(), raw.size(), out);
        out = raw;
        return true;
    }

public:
    explicit PMTilesArchive(const std::string & source) : m_Source(source)
    {
        m_IsRemote = (source.rfind("http://", 0) == 0 || source.rfind("https://", 0) == 0);
        if(!m_IsRemote) m_File = std::make_unique<FHRandomAccessFile>(source);
    }

    std::string Kind() const override { return "PMTiles"; }

    bool Initialize() override
    {
        std::vector<uint8_t> hdr;
        if(!ReadRange(0, 127, hdr) || hdr.size() < 127)
        {
            if(m_Error.empty()) m_Error = m_IsRemote? "the header could not be read" : "the file could not be read";
            return false;
        }
        if(std::memcmp(hdr.data(), "PMTiles", 7) != 0 || hdr[7] != 3)
        {
            m_Error = "not a PMTiles archive of version 3";
            return false;
        }

        m_RootDirOffset = ReadU64LE(hdr.data() + 8);
        m_RootDirLength = ReadU64LE(hdr.data() + 16);
        m_MetadataOffset = ReadU64LE(hdr.data() + 24);
        m_MetadataLength = ReadU64LE(hdr.data() + 32);
        m_LeafDirsOffset = ReadU64LE(hdr.data() + 40);
        m_LeafDirsLength = ReadU64LE(hdr.data() + 48);
        m_TileDataOffset = ReadU64LE(hdr.data() + 56);
        m_TileDataLength = ReadU64LE(hdr.data() + 64);

        m_InternalCompression = hdr[97];
        m_TileCompression = hdr[98];
        m_TileType = hdr[99];
        m_MinZoom = hdr[100];
        m_MaxZoom = hdr[101];
        m_MinLon = (double)ReadI32LE(hdr.data() + 102) / 1e7;
        m_MinLat = (double)ReadI32LE(hdr.data() + 106) / 1e7;
        m_MaxLon = (double)ReadI32LE(hdr.data() + 110) / 1e7;
        m_MaxLat = (double)ReadI32LE(hdr.data() + 114) / 1e7;

        std::vector<uint8_t> raw_root, dec_root;
        if(!ReadRange(m_RootDirOffset, m_RootDirLength, raw_root)) return false;
        if(!DecompressInternal(raw_root, dec_root)) return false;
        m_RootDir = DeserializeDirectory(dec_root.data(), dec_root.size());

        if(m_MetadataLength > 0 && m_MetadataLength < 4 * 1024 * 1024)
        {
            std::vector<uint8_t> raw_meta, dec_meta;
            if(ReadRange(m_MetadataOffset, m_MetadataLength, raw_meta) && DecompressInternal(raw_meta, dec_meta))
            {
                m_MetadataJson.assign(reinterpret_cast<const char *>(dec_meta.data()), dec_meta.size());
            }
        }
        m_Valid = true;
        return true;
    }

    bool IsValid() const override { return m_Valid; }
    const std::string & Error() const override { return m_Error; }
    uint8_t TileType() const override { return m_TileType; }
    int MinZoom() const override { return m_MinZoom; }
    int MaxZoom() const override { return m_MaxZoom; }
    const std::string & MetadataJson() const override { return m_MetadataJson; }

    BoundingBox GetBoundingBox3857() const override
    {
        return Box3857(m_MinLon, m_MinLat, m_MaxLon, m_MaxLat);
    }

    bool GetTile(int z, int x, int y, std::vector<uint8_t> & out_bytes) override
    {
        if(!m_Valid || z < m_MinZoom || z > m_MaxZoom) return false;
        uint64_t tid = ZXYToTileId(z, (uint64_t)x, (uint64_t)y);
        const DirEntry * e = FindEntry(m_RootDir, tid);
        uint64_t data_offset = 0;
        uint32_t data_length = 0;
        //(the leaf directory is held while e points into it)
        Leaf leaf;
        for(int depth = 0; depth < 4 && e != nullptr; depth++)
        {
            if(e->run_length > 0)
            {
                data_offset = m_TileDataOffset + e->offset;
                data_length = e->length;
                break;
            }
            // Leaf directory
            uint64_t leaf_off = m_LeafDirsOffset + e->offset;
            uint32_t leaf_len = e->length;
            leaf = CachedLeaf(leaf_off);
            if(!leaf)
            {
                std::vector<uint8_t> raw_leaf, dec_leaf;
                if(!ReadRange(leaf_off, leaf_len, raw_leaf) || !DecompressInternal(raw_leaf, dec_leaf)) return false;
                leaf = std::make_shared<const std::vector<DirEntry>>(DeserializeDirectory(dec_leaf.data(), dec_leaf.size()));
                KeepLeaf(leaf_off, leaf);
            }
            e = FindEntry(*leaf, tid);
            if(e != nullptr && e->run_length > 0)
            {
                data_offset = m_TileDataOffset + e->offset;
                data_length = e->length;
                break;
            }
        }
        if(data_length == 0) return false;
        std::vector<uint8_t> raw_tile;
        if(!ReadRange(data_offset, data_length, raw_tile)) return false;
        return DecompressTile(raw_tile, out_bytes);
    }

};

inline std::shared_ptr<ShapeFile> TileArchive::DecodeMVTTile(const std::vector<uint8_t> & mvt_bytes, int z, int x, int y)
    {
        if(mvt_bytes.empty()) return nullptr;
        static std::atomic<uint64_t> counter{0};
        uint64_t id = counter.fetch_add(1);
        std::string vsi = "/vsimem/pmtile_" + std::to_string(id) + ".pbf";
        VSIFCloseL(VSIFileFromMemBuffer(vsi.c_str(), const_cast<GByte *>(mvt_bytes.data()), mvt_bytes.size(), FALSE));

        std::string opt_x = "X=" + std::to_string(x);
        std::string opt_y = "Y=" + std::to_string(y);
        std::string opt_z = "Z=" + std::to_string(z);
        const char * drivers[] = {"MVT", nullptr};
        const char * opts[] = {opt_x.c_str(), opt_y.c_str(), opt_z.c_str(), "CLIP=YES", nullptr};
        GDALDataset * ds = static_cast<GDALDataset *>(GDALOpenEx(vsi.c_str(), GDAL_OF_VECTOR, drivers, opts, nullptr));
        std::shared_ptr<ShapeFile> sf;
        if(ds != nullptr)
        {
            ShapeFile * raw = FromGDALDataset(ds);
            if(raw != nullptr)
            {
                raw->SetProjection(GeoProjection::GetFromEPSG(3857));
                raw->GetAndCalcBoundingBox();
                sf.reset(raw);
            }
            GDALClose(ds);
        }
        VSIUnlink(vsi.c_str());
        return sf;
    }

} // namespace PMTiles

#endif // PMTILES_H

