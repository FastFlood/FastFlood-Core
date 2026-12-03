#ifndef PMTILESWRITER_H
#define PMTILESWRITER_H

/*
 * Writing PMTiles archives (version 3, https://github.com/protomaps/PMTiles/blob/main/spec/v3/spec.md): a single file of
 * map tiles that is read with range requests (a static file server or object storage is enough).
 *  - FHPMTilesWriter: tiles are added in any order (z, x, y and the bytes of the tile: PNG, JPEG, WEBP or vector tiles);
 *    identical tiles (oceans, empty land) are stored once; the directories are made when the archive is finished, with
 *    leaf directories when there are many tiles (the header and the root directory stay in the first 16 KB, as readers
 *    expect). The tile data is streamed to the file, so archives far larger than the memory can be made.
 *  - FHMBTilesToPMTiles: the tiles of MBTiles files (made by GDAL) into an archive, each file for a range of zoom levels
 *    (so lower levels can come from other data than higher levels)
 * Only zlib (bundled with GDAL and curl) and GDAL (to read MBTiles, which are SQLite) are used.
 */

#include <string>
#include <vector>
#include <unordered_map>
#include <fstream>
#include <cstdint>
#include <cstring>
#include <algorithm>
#include <functional>
#include <cmath>
#include <zlib.h>
#include <gdal_priv.h>
#include <ogrsf_frmts.h>
#include "pmtiles.h"

namespace fhpm
{

inline void PutVarint(std::string & out, uint64_t v)
{
    while(v >= 0x80)
    {
        out.push_back((char)((v & 0x7f) | 0x80));
        v >>= 7;
    }
    out.push_back((char)(v));
}

inline void PutU64(std::string & out, uint64_t v) { for(int i = 0; i < 8; i++) out.push_back((char)((v >> (8 * i)) & 0xff)); }
inline void PutI32(std::string & out, int32_t v) { uint32_t u = (uint32_t)(v); for(int i = 0; i < 4; i++) out.push_back((char)((u >> (8 * i)) & 0xff)); }

// gzip of bytes (directories and metadata of the archive)
inline std::string Gzip(const std::string & in)
{
    z_stream zs;
    std::memset(&zs,0,sizeof(zs));
    if(deflateInit2(&zs,Z_BEST_COMPRESSION,Z_DEFLATED,15 + 16,8,Z_DEFAULT_STRATEGY) != Z_OK) return in;
    zs.next_in = (Bytef *)(in.data());
    zs.avail_in = (uInt)(in.size());
    std::string out;
    char buf[32768];
    int ret = Z_OK;
    do
    {
        zs.next_out = (Bytef *)(buf);
        zs.avail_out = sizeof(buf);
        ret = deflate(&zs,Z_FINISH);
        out.append(buf,sizeof(buf) - zs.avail_out);
    }while(ret == Z_OK);
    deflateEnd(&zs);
    return out;
}

struct Entry
{
    uint64_t id = 0;
    uint64_t offset = 0;
    uint32_t length = 0;
    uint32_t run = 1;
};

// a directory as bytes (before compression)
inline std::string SerializeDirectory(const std::vector<Entry> & e, size_t from, size_t to)
{
    std::string out;
    PutVarint(out,to - from);
    uint64_t last = 0;
    for(size_t i = from; i < to; i++) { PutVarint(out,e[i].id - last); last = e[i].id; }
    for(size_t i = from; i < to; i++) PutVarint(out,e[i].run);
    for(size_t i = from; i < to; i++) PutVarint(out,e[i].length);
    for(size_t i = from; i < to; i++)
    {
        if(i > from && e[i].offset == e[i - 1].offset + e[i - 1].length) PutVarint(out,0);
        else PutVarint(out,e[i].offset + 1);
    }
    return out;
}

} // namespace fhpm

// tile types of PMTiles
enum class FHTileType : uint8_t { Unknown = 0, MVT = 1, PNG = 2, JPEG = 3, WEBP = 4, AVIF = 5 };

class FHPMTilesWriter
{
public:
    ~FHPMTilesWriter() { if(m_File.is_open()) m_File.close(); }

    bool Open(const std::string & path, std::string & err)
    {
        m_Path = path;
        m_File.open(path,std::ios::binary | std::ios::trunc);
        if(!m_File.good())
        {
            err = "Could not write " + path;
            return false;
        }
        //(the header and the root directory are written here when the archive is finished)
        std::string zeros(kRootSpace,'\0');
        m_File.write(zeros.data(),(std::streamsize)(zeros.size()));
        m_DataOffset = kRootSpace;
        m_DataEnd = 0;
        return true;
    }

    // a tile; the bytes as they are served (gzipped for vector tiles when tile_compression is gzip)
    void AddTile(int z, int x, int y, const std::string & bytes)
    {
        if(bytes.empty()) return;
        uint64_t id = PMTiles::ZXYToTileId(z,(uint64_t)(x),(uint64_t)(y));
        //(identical tiles are stored once: the hash and the length, then the bytes compared)
        uint64_t h = std::hash<std::string>()(bytes) ^ ((uint64_t)(bytes.size()) << 1);
        auto it = m_Seen.find(h);
        fhpm::Entry e;
        e.id = id;
        e.length = (uint32_t)(bytes.size());
        if(it != m_Seen.end() && it->second.second == bytes.size())
        {
            e.offset = it->second.first;
        }else
        {
            e.offset = m_DataEnd;
            m_File.write(bytes.data(),(std::streamsize)(bytes.size()));
            m_DataEnd += bytes.size();
            m_Seen[h] = {e.offset,bytes.size()};
            m_Contents++;
        }
        m_Entries.push_back(e);
        m_MinZoom = std::min(m_MinZoom,z);
        m_MaxZoom = std::max(m_MaxZoom,z);
    }

    size_t TileCount() const { return m_Entries.size(); }

    // finishes the archive: tile type and compression of the tiles (1 none, 2 gzip), bounds (longitude, latitude),
    // metadata (JSON: name, description, attribution, vector_layers, ...)
    bool Finish(FHTileType type, int tile_compression, double west, double south, double east, double north, const std::string & metadata, std::string & err)
    {
        if(m_Entries.empty())
        {
            err = "No tiles";
            return false;
        }
        std::stable_sort(m_Entries.begin(),m_Entries.end(),[](const fhpm::Entry & a, const fhpm::Entry & b){ return a.id < b.id; });
        //(the same tile id twice: the last one, so a later input replaces the tiles of an earlier one)
        std::vector<fhpm::Entry> en;
        en.reserve(m_Entries.size());
        for(const fhpm::Entry & e : m_Entries)
        {
            if(!en.empty() && en.back().id == e.id) en.back() = e;
            else en.push_back(e);
        }
        //runs: consecutive tiles with the same bytes
        std::vector<fhpm::Entry> runs;
        for(const fhpm::Entry & e : en)
        {
            if(!runs.empty() && runs.back().offset == e.offset && runs.back().length == e.length && runs.back().id + runs.back().run == e.id) runs.back().run++;
            else runs.push_back(e);
        }
        bool clustered = true;
        for(size_t i = 1; i < runs.size(); i++) if(runs[i].offset < runs[i - 1].offset) { clustered = false; break; }
        //the directories: everything in the root when it fits, else leaves
        std::string root, leaves;
        std::string all = fhpm::Gzip(fhpm::SerializeDirectory(runs,0,runs.size()));
        if(all.size() <= kRootSpace - 127)
        {
            root = all;
        }else
        {
            size_t leaf = 4096;
            while(true)
            {
                std::vector<fhpm::Entry> rootent;
                leaves.clear();
                for(size_t i = 0; i < runs.size(); i += leaf)
                {
                    size_t to = std::min(runs.size(),i + leaf);
                    std::string d = fhpm::Gzip(fhpm::SerializeDirectory(runs,i,to));
                    fhpm::Entry r;
                    r.id = runs[i].id;
                    r.offset = leaves.size();
                    r.length = (uint32_t)(d.size());
                    r.run = 0;
                    rootent.push_back(r);
                    leaves += d;
                }
                root = fhpm::Gzip(fhpm::SerializeDirectory(rootent,0,rootent.size()));
                if(root.size() <= kRootSpace - 127) break;
                leaf *= 2;
            }
        }
        std::string meta = fhpm::Gzip(metadata.empty()? std::string("{}") : metadata);
        //after the tile data: the metadata and the leaves
        uint64_t meta_off = m_DataOffset + m_DataEnd;
        m_File.write(meta.data(),(std::streamsize)(meta.size()));
        uint64_t leaf_off = meta_off + meta.size();
        m_File.write(leaves.data(),(std::streamsize)(leaves.size()));
        //the header and the root at the start
        std::string h = "PMTiles";
        h.push_back((char)(3));
        fhpm::PutU64(h,127);
        fhpm::PutU64(h,root.size());
        fhpm::PutU64(h,meta_off);
        fhpm::PutU64(h,meta.size());
        fhpm::PutU64(h,leaf_off);
        fhpm::PutU64(h,leaves.size());
        fhpm::PutU64(h,m_DataOffset);
        fhpm::PutU64(h,m_DataEnd);
        fhpm::PutU64(h,en.size());
        fhpm::PutU64(h,runs.size());
        fhpm::PutU64(h,m_Contents);
        h.push_back((char)(clustered? 1 : 0));
        h.push_back((char)(2));                       //(directories and metadata: gzip)
        h.push_back((char)(tile_compression));
        h.push_back((char)(type));
        h.push_back((char)(m_MinZoom));
        h.push_back((char)(m_MaxZoom));
        fhpm::PutI32(h,(int32_t)(std::lround(west * 1e7)));
        fhpm::PutI32(h,(int32_t)(std::lround(south * 1e7)));
        fhpm::PutI32(h,(int32_t)(std::lround(east * 1e7)));
        fhpm::PutI32(h,(int32_t)(std::lround(north * 1e7)));
        h.push_back((char)((m_MinZoom + m_MaxZoom) / 2));
        fhpm::PutI32(h,(int32_t)(std::lround((west + east) * 0.5e7)));
        fhpm::PutI32(h,(int32_t)(std::lround((south + north) * 0.5e7)));
        m_File.seekp(0);
        m_File.write(h.data(),(std::streamsize)(h.size()));
        m_File.write(root.data(),(std::streamsize)(root.size()));
        m_File.close();
        if(!m_File)
        {
            err = "Could not finish " + m_Path;
            return false;
        }
        return true;
    }

private:
    static const size_t kRootSpace = 16384;
    std::string m_Path;
    std::ofstream m_File;
    uint64_t m_DataOffset = 0, m_DataEnd = 0, m_Contents = 0;
    std::vector<fhpm::Entry> m_Entries;
    std::unordered_map<uint64_t,std::pair<uint64_t,size_t>> m_Seen;
    int m_MinZoom = 99, m_MaxZoom = 0;
};

// the tiles of an MBTiles file (rows are counted from the south there) for zoom levels minz to maxz into an archive;
// progress: fraction done, false to stop
inline bool FHMBTilesAddTo(const std::string & mbtiles, int minz, int maxz, FHPMTilesWriter & w, std::string & err,
                           const std::function<bool(double)> & progress = nullptr)
{
    const char * allowed[] = {"SQLite",nullptr};
    GDALDatasetH ds = GDALOpenEx(mbtiles.c_str(),GDAL_OF_VECTOR | GDAL_OF_READONLY,allowed,nullptr,nullptr);
    if(ds == nullptr)
    {
        err = "Could not read the tiles of " + mbtiles;
        return false;
    }
    GDALDataset * d = GDALDataset::FromHandle(ds);
    long long total = 1;
    if(OGRLayer * c = d->ExecuteSQL(("SELECT COUNT(*) FROM tiles WHERE zoom_level >= " + std::to_string(minz) + " AND zoom_level <= " + std::to_string(maxz)).c_str(),nullptr,nullptr))
    {
        if(OGRFeature * f = c->GetNextFeature()) { total = std::max<long long>(1,f->GetFieldAsInteger64(0)); OGRFeature::DestroyFeature(f); }
        d->ReleaseResultSet(c);
    }
    OGRLayer * l = d->ExecuteSQL(("SELECT zoom_level, tile_column, tile_row, tile_data FROM tiles WHERE zoom_level >= " + std::to_string(minz) +
                                  " AND zoom_level <= " + std::to_string(maxz)).c_str(),nullptr,nullptr);
    if(l == nullptr)
    {
        GDALClose(ds);
        err = "No tiles in " + mbtiles;
        return false;
    }
    long long n = 0;
    OGRFeature * f = nullptr;
    bool ok = true;
    while((f = l->GetNextFeature()) != nullptr)
    {
        int z = f->GetFieldAsInteger(0), x = f->GetFieldAsInteger(1), row = f->GetFieldAsInteger(2);
        int len = 0;
        const GByte * b = f->GetFieldAsBinary(3,&len);
        if(b != nullptr && len > 0)
        {
            int y = (1 << z) - 1 - row;
            w.AddTile(z,x,y,std::string((const char *)(b),(size_t)(len)));
        }
        OGRFeature::DestroyFeature(f);
        if((++n % 2000) == 0 && progress && !progress((double)(n) / (double)(total)))
        {
            ok = false;
            err = "Stopped";
            break;
        }
    }
    d->ReleaseResultSet(l);
    GDALClose(ds);
    return ok;
}

#endif // PMTILESWRITER_H
