#ifndef COGTIF_H
#define COGTIF_H

#include <string>
#include "../../common/ffrun.h"
#include "../../io/gdalinit.h"
#include "../../common/fferror.h"
#include <vector>
#include <memory>
#include <cmath>
#include <iostream>
#include <algorithm>
#include <map>
#include <cstring>
#include <mutex>
#include <optional>
#include <functional>
#include <thread>
#include <future>

#include "curl/curl.h"
#include "gdal_priv.h"
#include "ogr_spatialref.h"
#include "../geospatial/map/map.h"

// Ensure we don't conflict with other includes
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace COG {

// Helper for endianness
inline bool IsSystemLittleEndian() {
    int num = 1;
    return (*(char*)&num == 1);
}

inline void Swap2Bytes(void* ptr) {
    unsigned char* b = (unsigned char*)ptr;
    std::swap(b[0], b[1]);
}

inline void Swap4Bytes(void* ptr) {
    unsigned char* b = (unsigned char*)ptr;
    std::swap(b[0], b[3]);
    std::swap(b[1], b[2]);
}

inline void Swap8Bytes(void* ptr) {
    unsigned char* b = (unsigned char*)ptr;
    std::swap(b[0], b[7]);
    std::swap(b[1], b[6]);
    std::swap(b[2], b[5]);
    std::swap(b[3], b[4]);
}

struct Range {
    uint64_t start;
    uint64_t length;
    size_t id; // To map back to request
};

struct RangeResult {
    size_t id = 0;
    std::vector<uint8_t> data;
    bool success = false;
};

class COGTiff {
public:
    struct IFD {
        int width = 0;
        int height = 0;
        int tileWidth = 256;
        int tileHeight = 256;
        int samplesPerPixel = 1;
        int bitsPerSample = 8;
        int compression = 1;
        int photometric = 1;
        int planarConfig = 1;
        int sampleFormat = 1; // 1 = uint, 2 = int, 3 = float
        int predictor = 1;

        std::vector<uint64_t> tileOffsets;
        std::vector<uint64_t> tileByteCounts;

        // Raw tags storage for copying to mini-tiff
        // We store the entry info to reconstruct the IFD
        struct Entry {
            uint16_t tag;
            uint16_t type;
            uint64_t count;
            std::vector<uint8_t> data; // The value(s) or offset
        };
        std::vector<Entry> entries;

        // Geo info (usually only in the first IFD)
        std::vector<double> modelPixelScale;
        std::vector<double> modelTiepoint;
        std::vector<uint8_t> geoKeyDirectory;
        std::vector<double> geoDoubleParams;
        std::string geoAsciiParams;

        bool is_valid = false;
        uint64_t offset = 0;
    };

private:
    std::string m_url;
    std::string m_token;
    bool m_isLittleEndian = true;
    bool m_isBigTiff = false;

    std::vector<IFD> m_ifds;
    std::string m_projection;
    bool m_hasNodata = false;
    double m_nodata = 0.0;
    double m_geoTransform[6] = {0.0, 1.0, 0.0, 0.0, 0.0, 1.0};

    // Cache for header/initial bytes
    std::vector<uint8_t> m_headerCache;
    std::mutex m_mutex;

    // the blocks downloaded before (by their place in the file), the least recently used go first: map tiles next to
    // each other and the levels of a view share blocks, which are then not downloaded again
    struct CachedBlock
    {
        std::vector<uint8_t> data;
        uint64_t last_used = 0;
    };
    std::map<uint64_t,CachedBlock> m_BlockCache;
    size_t m_BlockCacheBytes = 0;
    uint64_t m_BlockUse = 0;
    std::mutex m_BlockMutex;
    static constexpr size_t BLOCK_CACHE_MAX = 128u * 1024u * 1024u;

    void CacheBlock(uint64_t offset, const std::vector<uint8_t> & data)
    {
        std::lock_guard<std::mutex> lock(m_BlockMutex);
        if(m_BlockCache.count(offset)) return;
        m_BlockCache[offset] = CachedBlock{data,++m_BlockUse};
        m_BlockCacheBytes += data.size();
        if(m_BlockCacheBytes > BLOCK_CACHE_MAX)
        {
            //drop the oldest until three quarters are left
            std::vector<std::pair<uint64_t,uint64_t>> age;
            for(const auto & kv : m_BlockCache) age.push_back({kv.second.last_used,kv.first});
            std::sort(age.begin(),age.end());
            for(const auto & a : age)
            {
                if(m_BlockCacheBytes <= BLOCK_CACHE_MAX * 3 / 4) break;
                auto it = m_BlockCache.find(a.second);
                m_BlockCacheBytes -= it->second.data.size();
                m_BlockCache.erase(it);
            }
        }
    }

    bool CachedBlockData(uint64_t offset, std::vector<uint8_t> & out)
    {
        std::lock_guard<std::mutex> lock(m_BlockMutex);
        auto it = m_BlockCache.find(offset);
        if(it == m_BlockCache.end()) return false;
        it->second.last_used = ++m_BlockUse;
        out = it->second.data;
        return true;
    }

    // connections, TLS sessions and name lookups shared by every request (no new handshake for every block), HTTP/2
    // where the server has it
    static std::mutex & ShareMutex(int d)
    {
        static std::mutex m[16];
        return m[(unsigned)(d) & 15u];
    }
    static void ShareLock(CURL *, curl_lock_data d, curl_lock_access, void *) { ShareMutex((int)(d)).lock(); }
    static void ShareUnlock(CURL *, curl_lock_data d, void *) { ShareMutex((int)(d)).unlock(); }
    static CURLSH * Share()
    {
        static CURLSH * sh = []()
        {
            CURLSH * s = curl_share_init();
            if(s != nullptr)
            {
                curl_share_setopt(s,CURLSHOPT_LOCKFUNC,ShareLock);
                curl_share_setopt(s,CURLSHOPT_UNLOCKFUNC,ShareUnlock);
                curl_share_setopt(s,CURLSHOPT_SHARE,CURL_LOCK_DATA_DNS);
                curl_share_setopt(s,CURLSHOPT_SHARE,CURL_LOCK_DATA_SSL_SESSION);
                // connections themselves are not shared between threads: that is fragile in curl and lost requests
            }
            return s;
        }();
        return sh;
    }
    static void ShareConnections(CURL * curl)
    {
        if(Share() != nullptr) curl_easy_setopt(curl, CURLOPT_SHARE, Share());
        curl_easy_setopt(curl, CURLOPT_HTTP_VERSION, (long)(CURL_HTTP_VERSION_2TLS));
        curl_easy_setopt(curl, CURLOPT_TCP_KEEPALIVE, 1L);
    }

    static size_t WriteCallback(void* contents, size_t size, size_t nmemb, void* userp) {
        size_t realsize = size * nmemb;
        auto* mem = (std::vector<uint8_t>*)userp;
        size_t old_size = mem->size();
        mem->resize(old_size + realsize);
        std::memcpy(mem->data() + old_size, contents, realsize);
        return realsize;
    }

    std::vector<uint8_t> FetchRange(uint64_t start, uint64_t length) {
        // Fast in-memory cache hit if requested range is within the initial header cache
        if (!m_headerCache.empty() && (start + length <= m_headerCache.size())) {
            return std::vector<uint8_t>(m_headerCache.begin() + start, m_headerCache.begin() + start + length);
        }

        CURL* curl = curl_easy_init();
        std::vector<uint8_t> buffer;
        struct curl_slist *headers = NULL;
        if (curl) {
            curl_easy_setopt(curl, CURLOPT_URL, m_url.c_str());
            std::string range = std::to_string(start) + "-" + std::to_string(start + length - 1);
            curl_easy_setopt(curl, CURLOPT_RANGE, range.c_str());
            curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, WriteCallback);
            curl_easy_setopt(curl, CURLOPT_WRITEDATA, &buffer);
            curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
            curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 0L);
            curl_easy_setopt(curl, CURLOPT_TIMEOUT, 30L);
            curl_easy_setopt(curl, CURLOPT_USERAGENT, "FastFlood-COGTiff");
            ShareConnections(curl);

            if(!m_token.empty()) {
                 headers = curl_slist_append(headers, ("Authorization: Bearer " + m_token).c_str());
                 curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
            }

            CURLcode res = curl_easy_perform(curl);
            long http_code = 0;
            curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &http_code);
            if (res != CURLE_OK) {
                FF::coutE << "curl_easy_perform() failed: " << curl_easy_strerror(res) << " URL: " << m_url << " Range: " << range << std::endl;
                buffer.clear();
            } else if (http_code >= 400) {
                buffer.clear();
            }

            if(headers) curl_slist_free_all(headers);
            curl_easy_cleanup(curl);
        }
        return buffer;
    }

    // Helper to read values from buffer
    template<typename T>
    T ReadValue(const uint8_t* buf, size_t offset) {
        T val;
        if (offset + sizeof(T) > 1024*1024*100) return 0; // Sanity check
        std::memcpy(&val, buf + offset, sizeof(T));
        if (m_isLittleEndian != IsSystemLittleEndian()) {
            if (sizeof(T) == 2) Swap2Bytes(&val);
            else if (sizeof(T) == 4) Swap4Bytes(&val);
            else if (sizeof(T) == 8) Swap8Bytes(&val);
        }
        return val;
    }

    // Read array of values
    template<typename T>
    std::vector<T> ReadArray(const uint8_t* buf, size_t offset, size_t count) {
        std::vector<T> res(count);
        for(size_t i=0; i<count; ++i) {
            res[i] = ReadValue<T>(buf, offset + i*sizeof(T));
        }
        return res;
    }

    size_t GetTypeSize(uint16_t type) {
        switch(type) {
            case 1: return 1; // BYTE
            case 2: return 1; // ASCII
            case 3: return 2; // SHORT
            case 4: return 4; // LONG
            case 5: return 8; // RATIONAL
            case 6: return 1; // SBYTE
            case 7: return 1; // UNDEFINED
            case 8: return 2; // SSHORT
            case 9: return 4; // SLONG
            case 10: return 8; // SRATIONAL
            case 11: return 4; // FLOAT
            case 12: return 8; // DOUBLE
            case 13: return 4; // IFD
            case 16: return 8; // LONG8
            case 17: return 8; // SLONG8
            case 18: return 8; // IFD8
            default: return 1;
        }
    }

    template<typename T>
    T ReadValueFromBytes(const std::vector<uint8_t>& data, uint16_t type) {
        if(data.empty()) return 0;
        if (type == 1) return (T)ReadValue<uint8_t>(data.data(), 0);
        if (type == 3) return (T)ReadValue<uint16_t>(data.data(), 0);
        if (type == 4 || type == 13) return (T)ReadValue<uint32_t>(data.data(), 0);
        if (type == 11) return (T)ReadValue<float>(data.data(), 0);
        if (type == 12) return (T)ReadValue<double>(data.data(), 0);
        if (type == 16 || type == 18) return (T)ReadValue<uint64_t>(data.data(), 0);
        return (T)ReadValue<T>(data.data(), 0);
    }

    template<typename T>
    std::vector<T> ReadArrayFromBytes(const std::vector<uint8_t>& data, uint16_t type, size_t count) {
        std::vector<T> res;
        size_t tSize = GetTypeSize(type);
        if(data.size() < count * tSize) return res;

        for(size_t i=0; i<count; ++i) {
            if (type == 1) res.push_back((T)ReadValue<uint8_t>(data.data(), i*tSize));
            else if (type == 3) res.push_back((T)ReadValue<uint16_t>(data.data(), i*tSize));
            else if (type == 4 || type == 13) res.push_back((T)ReadValue<uint32_t>(data.data(), i*tSize));
            else if (type == 11) res.push_back((T)ReadValue<float>(data.data(), i*tSize));
            else if (type == 12) res.push_back((T)ReadValue<double>(data.data(), i*tSize));
            else if (type == 16 || type == 18) res.push_back((T)ReadValue<uint64_t>(data.data(), i*tSize));
            else res.push_back(ReadValue<T>(data.data(), i*tSize));
        }
        return res;
    }

    // Fetch and parse IFD
    void ParseIFD(uint64_t offset, IFD& ifd) {
        ifd.offset = offset;

        size_t countSize = m_isBigTiff ? 8 : 2;
        std::vector<uint8_t> countBuf = FetchRange(offset, countSize);
        if(countBuf.size() < countSize) return;

        uint64_t numEntries = m_isBigTiff ? ReadValue<uint64_t>(countBuf.data(), 0) : ReadValue<uint16_t>(countBuf.data(), 0);

        size_t entrySize = m_isBigTiff ? 20 : 12;
        size_t ifdSize = numEntries * entrySize + (m_isBigTiff ? 8 : 4);

        std::vector<uint8_t> ifdBuf = FetchRange(offset + countSize, ifdSize);
        if(ifdBuf.size() < ifdSize) return;

        for(uint64_t i=0; i<numEntries; ++i) {
            size_t entryOffset = i * entrySize;
            uint16_t tag = ReadValue<uint16_t>(ifdBuf.data(), entryOffset);
            uint16_t type = ReadValue<uint16_t>(ifdBuf.data(), entryOffset + 2);
            uint64_t count = m_isBigTiff ? ReadValue<uint64_t>(ifdBuf.data(), entryOffset + 4) : ReadValue<uint32_t>(ifdBuf.data(), entryOffset + 4);

            size_t typeSize = GetTypeSize(type);
            size_t dataSize = count * typeSize;

            std::vector<uint8_t> tagData;

            if (dataSize <= (m_isBigTiff ? 8 : 4)) {
                size_t valOffset = entryOffset + (m_isBigTiff ? 12 : 8);
                tagData.resize(dataSize);
                std::memcpy(tagData.data(), ifdBuf.data() + valOffset, dataSize);
            } else {
                uint64_t dataOffset = m_isBigTiff ? ReadValue<uint64_t>(ifdBuf.data(), entryOffset + 12) : ReadValue<uint32_t>(ifdBuf.data(), entryOffset + 8);
                tagData = FetchRange(dataOffset, dataSize);
            }

            ifd.entries.push_back({tag, type, count, tagData});

            if (tag == 256) ifd.width = ReadValueFromBytes<uint32_t>(tagData, type);
            else if (tag == 257) ifd.height = ReadValueFromBytes<uint32_t>(tagData, type);
            else if (tag == 322) ifd.tileWidth = ReadValueFromBytes<uint32_t>(tagData, type);
            else if (tag == 323) ifd.tileHeight = ReadValueFromBytes<uint32_t>(tagData, type);
            else if (tag == 258) ifd.bitsPerSample = ReadValueFromBytes<uint16_t>(tagData, type);
            else if (tag == 259) ifd.compression = ReadValueFromBytes<uint16_t>(tagData, type);
            else if (tag == 262) ifd.photometric = ReadValueFromBytes<uint16_t>(tagData, type);
            else if (tag == 277) ifd.samplesPerPixel = ReadValueFromBytes<uint16_t>(tagData, type);
            else if (tag == 339) ifd.sampleFormat = ReadValueFromBytes<uint16_t>(tagData, type);
            else if (tag == 317) ifd.predictor = ReadValueFromBytes<uint16_t>(tagData, type);
            else if (tag == 324) ifd.tileOffsets = ReadArrayFromBytes<uint64_t>(tagData, type, count);
            else if (tag == 325) ifd.tileByteCounts = ReadArrayFromBytes<uint64_t>(tagData, type, count);
            else if (tag == 33550) ifd.modelPixelScale = ReadArrayFromBytes<double>(tagData, type, count);
            else if (tag == 33922) ifd.modelTiepoint = ReadArrayFromBytes<double>(tagData, type, count);
            else if (tag == 34735) ifd.geoKeyDirectory = tagData;
            else if (tag == 34736) ifd.geoDoubleParams = ReadArrayFromBytes<double>(tagData, type, count);
            else if (tag == 42113) {
                //GDAL_NODATA: the value of cells without data, as text
                std::string t(tagData.begin(), tagData.end());
                while(!t.empty() && (t.back() == 0 || t.back() == ' ')) t.pop_back();
                char * end = nullptr;
                double v = std::strtod(t.c_str(), &end);
                if(!t.empty() && end != t.c_str()) { m_hasNodata = true; m_nodata = v; }
            }
            else if (tag == 34737) {
                ifd.geoAsciiParams.resize(tagData.size());
                std::memcpy(ifd.geoAsciiParams.data(), tagData.data(), tagData.size());
            }
            else if (tag == 330) {
                std::vector<uint64_t> subIfdOffsets = ReadArrayFromBytes<uint64_t>(tagData, type, count);
                for(auto off : subIfdOffsets) {
                    IFD subIfd;
                    ParseIFD(off, subIfd);
                    if(subIfd.is_valid) m_ifds.push_back(subIfd);
                }
            }
        }

        ifd.is_valid = true;
    }

    // Construct a mini-TIFF in memory for a single tile
    std::vector<uint8_t> CreateMiniTiff(const IFD& ifd, const std::vector<uint8_t>& tileData, int overrideSamples = -1) {
        // Create a Classic TIFF
        std::vector<uint8_t> tiff;
        bool le = IsSystemLittleEndian();
        if(le) { tiff.push_back(0x49); tiff.push_back(0x49); }
        else   { tiff.push_back(0x4D); tiff.push_back(0x4D); }

        uint16_t magic = 42;
        tiff.resize(4);
        std::memcpy(tiff.data() + 2, &magic, 2);
        if(!le) Swap2Bytes(tiff.data() + 2);

        uint32_t ifdOffset = 8;
        tiff.resize(8);
        std::memcpy(tiff.data() + 4, &ifdOffset, 4);
        if(!le) Swap4Bytes(tiff.data() + 4);

        // Filter tags
        std::vector<IFD::Entry> tags;
        for(const auto& e : ifd.entries) {
            // Skip tile/strip offsets/counts, width, height, subifds
            if (e.tag == 324 || e.tag == 325 || e.tag == 273 || e.tag == 279 ||
                e.tag == 256 || e.tag == 257 || e.tag == 330 || e.tag == 322 || e.tag == 323) continue;

            if (overrideSamples != -1) {
                if (e.tag == 277) continue; // SamplesPerPixel
                if (e.tag == 284) continue; // PlanarConfig
                if (e.tag == 262) continue; // Photometric
            }
            tags.push_back(e);
        }

        // Add ImageWidth, ImageLength, RowsPerStrip
        auto addTag = [&](uint16_t t, uint16_t type, uint32_t count, uint32_t val) {
            std::vector<uint8_t> d(4, 0);
            if (type == 3) { // SHORT
                uint16_t v = (uint16_t)val;
                std::memcpy(d.data(), &v, 2);
                if(!le) Swap2Bytes(d.data());
            } else { // LONG
                std::memcpy(d.data(), &val, 4);
                if(!le) Swap4Bytes(d.data());
            }
            tags.push_back({t, type, count, d});
        };

        addTag(256, 4, 1, ifd.tileWidth);
        addTag(257, 4, 1, ifd.tileHeight);
        addTag(278, 4, 1, ifd.tileHeight); // RowsPerStrip

        if (overrideSamples != -1) {
             addTag(277, 3, 1, overrideSamples);
             addTag(284, 3, 1, 1);
             addTag(262, 3, 1, 1); // MinIsBlack
        }

        // Precompute out-of-line data size to determine exact StripOffsets
        size_t outOfLineBytes = 0;
        for (const auto& e : tags) {
            if (e.data.size() > 4) {
                size_t s = e.data.size();
                if (s % 2 != 0) s++;
                outOfLineBytes += s;
            }
        }

        uint16_t numEntries = tags.size() + 2; // + StripOffsets + StripByteCounts
        size_t ifdSize = 2 + numEntries * 12 + 4;
        uint32_t stripOffset = 8 + ifdSize + outOfLineBytes;

        addTag(273, 4, 1, stripOffset);        // StripOffsets
        addTag(279, 4, 1, tileData.size());    // StripByteCounts

        // Sort tags in ascending order by tag ID (required by TIFF specification)
        std::sort(tags.begin(), tags.end(), [](const auto& a, const auto& b) {
            return a.tag < b.tag;
        });

        size_t currentOffset = 8;
        tiff.resize(currentOffset + ifdSize);

        std::memcpy(tiff.data() + currentOffset, &numEntries, 2);
        if(!le) Swap2Bytes(tiff.data() + currentOffset);

        size_t entryPtr = currentOffset + 2;
        size_t valuePtr = currentOffset + ifdSize;

        // Write tags in sorted order
        for(const auto& e : tags) {
            std::memcpy(tiff.data() + entryPtr, &e.tag, 2);
            if(!le) Swap2Bytes(tiff.data() + entryPtr);

            std::memcpy(tiff.data() + entryPtr + 2, &e.type, 2);
            if(!le) Swap2Bytes(tiff.data() + entryPtr + 2);

            uint32_t cnt = (uint32_t)e.count;
            std::memcpy(tiff.data() + entryPtr + 4, &cnt, 4);
            if(!le) Swap4Bytes(tiff.data() + entryPtr + 4);

            if (e.data.size() <= 4) {
                std::memcpy(tiff.data() + entryPtr + 8, e.data.data(), e.data.size());
                // Pad with zeros
                if(e.data.size() < 4) std::memset(tiff.data() + entryPtr + 8 + e.data.size(), 0, 4 - e.data.size());
            } else {
                uint32_t off = valuePtr;
                std::memcpy(tiff.data() + entryPtr + 8, &off, 4);
                if(!le) Swap4Bytes(tiff.data() + entryPtr + 8);

                size_t oldSize = tiff.size();
                size_t newSize = std::max(oldSize, valuePtr + e.data.size());
                if (newSize % 2 != 0) newSize++; // Word align
                tiff.resize(newSize);
                std::memcpy(tiff.data() + valuePtr, e.data.data(), e.data.size());
                valuePtr = tiff.size();
            }
            entryPtr += 12;
        }

        // NextIFD = 0
        uint32_t nextIfd = 0;
        std::memcpy(tiff.data() + entryPtr, &nextIfd, 4);

        // Append Tile Data at stripOffset
        tiff.resize(stripOffset + tileData.size());
        std::memcpy(tiff.data() + stripOffset, tileData.data(), tileData.size());

        return tiff;
    }

    // Parallel fetch
    std::vector<RangeResult> FetchRanges(const std::vector<Range>& ranges) {
        std::vector<RangeResult> results(ranges.size());
        CURLM* multi_handle = curl_multi_init();
        std::vector<CURL*> handles;
        std::vector<std::vector<uint8_t>> buffers(ranges.size());
        std::vector<struct curl_slist*> all_headers;

        for(size_t i=0; i<ranges.size(); ++i) {
            CURL* curl = curl_easy_init();
            if(curl) {
                curl_easy_setopt(curl, CURLOPT_URL, m_url.c_str());
                std::string range = std::to_string(ranges[i].start) + "-" + std::to_string(ranges[i].start + ranges[i].length - 1);
                curl_easy_setopt(curl, CURLOPT_RANGE, range.c_str());
                curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, WriteCallback);
                curl_easy_setopt(curl, CURLOPT_WRITEDATA, &buffers[i]);
                curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
                curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 0L);
                curl_easy_setopt(curl, CURLOPT_TIMEOUT, 30L);
                curl_easy_setopt(curl, CURLOPT_USERAGENT, "FastFlood-COGTiff");
                ShareConnections(curl);
                curl_easy_setopt(curl, CURLOPT_PIPEWAIT, 1L);
                curl_easy_setopt(curl, CURLOPT_PRIVATE, (void*)i);

                if(!m_token.empty()) {
                     struct curl_slist *headers = NULL;
                     headers = curl_slist_append(headers, ("Authorization: Bearer " + m_token).c_str());
                     curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
                     all_headers.push_back(headers);
                }

                curl_multi_add_handle(multi_handle, curl);
                handles.push_back(curl);
            }
        }

        int still_running = 1;
        while(still_running && !FFRunStopped()) {
            curl_multi_perform(multi_handle, &still_running);
            if(still_running) curl_multi_poll(multi_handle, NULL, 0, 1000, NULL);
        }

        CURLMsg* msg;
        int msgs_left;
        while((msg = curl_multi_info_read(multi_handle, &msgs_left))) {
            if(msg->msg == CURLMSG_DONE) {
                CURL* h = msg->easy_handle;
                void* userp;
                curl_easy_getinfo(h, CURLINFO_PRIVATE, &userp);
                size_t idx = (size_t)userp;

                results[idx].id = ranges[idx].id;
                results[idx].success = (msg->data.result == CURLE_OK);
                if(results[idx].success) {
                    results[idx].data = std::move(buffers[idx]);
                }
            }
        }

        for(auto h : handles) {
            curl_multi_remove_handle(multi_handle, h);
            curl_easy_cleanup(h);
        }
        curl_multi_cleanup(multi_handle);
        for(auto h : all_headers) curl_slist_free_all(h);

        return results;
    }

public:
    COGTiff(const std::string& url, const std::string& token = "") : m_url(url), m_token(token) {}

    bool Initialize() {
        InitializeGDAL();

        m_headerCache = FetchRange(0, 65536);
        if (m_headerCache.size() < 8) return false;

        uint16_t ii = *(uint16_t*)m_headerCache.data();
        if (ii == 0x4949) m_isLittleEndian = true;
        else if (ii == 0x4D4D) m_isLittleEndian = false;
        else return false;

        uint16_t magic = ReadValue<uint16_t>(m_headerCache.data(), 2);
        if (magic == 42) m_isBigTiff = false;
        else if (magic == 43) m_isBigTiff = true;
        else return false;

        if (m_isBigTiff && m_headerCache.size() < 16) return false;

        uint64_t firstIFD = m_isBigTiff ? ReadValue<uint64_t>(m_headerCache.data(), 8) : ReadValue<uint32_t>(m_headerCache.data(), 4);

        IFD mainIfd;
        ParseIFD(firstIFD, mainIfd);
        if(!mainIfd.is_valid) return false;

        m_ifds.push_back(mainIfd);

        // Calculate GeoTransform
        if (!mainIfd.modelPixelScale.empty() && !mainIfd.modelTiepoint.empty()) {
            m_geoTransform[0] = mainIfd.modelTiepoint[3];
            m_geoTransform[1] = mainIfd.modelPixelScale[0];
            m_geoTransform[2] = 0.0;
            m_geoTransform[3] = mainIfd.modelTiepoint[4];
            m_geoTransform[4] = 0.0;
            m_geoTransform[5] = -mainIfd.modelPixelScale[1];
        }

        // Get Projection using GDAL on a dummy in-memory TIFF
        // We create a tiny TIFF with just the geo tags
        std::vector<uint8_t> dummyTiff = CreateMiniTiff(mainIfd, std::vector<uint8_t>(mainIfd.tileWidth * mainIfd.tileHeight * mainIfd.samplesPerPixel, 0));
        std::string vsiName = "/vsimem/cog_header_" + std::to_string((uint64_t)this) + ".tif";
        VSILFILE* fp = VSIFileFromMemBuffer(vsiName.c_str(), dummyTiff.data(), dummyTiff.size(), FALSE);
        VSIFCloseL(fp);

        static const char * const gtiff[] = {"GTiff", nullptr};
        GDALDataset* ds = (GDALDataset*)GDALOpenEx(vsiName.c_str(), GDAL_OF_RASTER | GDAL_OF_READONLY, gtiff, nullptr, nullptr);
        if(ds) {
            m_projection = ds->GetProjectionRef();
            GDALClose(ds);
        }
        VSIUnlink(vsiName.c_str());

        return true;
    }

    int GetWidth() const { return m_ifds.empty() ? 0 : m_ifds[0].width; }
    int GetHeight() const { return m_ifds.empty() ? 0 : m_ifds[0].height; }
    int GetBands() const { return m_ifds.empty() ? 0 : m_ifds[0].samplesPerPixel; }
    std::string GetProjection() const { return m_projection; }
    void GetGeoTransform(double* gt) const { std::memcpy(gt, m_geoTransform, 6 * sizeof(double)); }

    double GetOriginX() const { return m_geoTransform[0]; }
    double GetOriginY() const { return m_geoTransform[3]; }
    double GetDx() const { return m_geoTransform[1]; }
    double GetDy() const { return m_geoTransform[5]; }
    int GetOverviewCount() const { return m_ifds.size(); }

    int GetOverviewWidth(int i) const {
        if(i >= 0 && i < m_ifds.size()) return m_ifds[i].width;
        return 0;
    }
    int GetOverviewHeight(int i) const {
        if(i >= 0 && i < m_ifds.size()) return m_ifds[i].height;
        return 0;
    }

    std::shared_ptr<GeoMapf> GetRegion(double ulx, double uly, double brx, double bry, int out_w, int out_h, int overviewIdx = -1, int bandIdx = 1) {
        if(m_ifds.empty()) return nullptr;

        int level = overviewIdx;

        if (level < 0) {
            // Auto-select level
            double reqResX = std::abs(brx - ulx) / out_w;
            level = 0;
            for(int i=0; i<m_ifds.size(); ++i) {
                // Estimate resolution of this level
                // Assuming power of 2 pyramid
                double scale = (double)m_ifds[0].width / m_ifds[i].width;
                double res = m_geoTransform[1] * scale;

                // We want the level that is just higher resolution (smaller res value) than requested, or closest
                if (res < reqResX) {
                    level = i;
                } else {
                    break; // Found a level with lower resolution (larger res value), so previous was better
                }
            }
        }

        if (level >= m_ifds.size()) level = m_ifds.size() - 1;
        if (level < 0) level = 0;

        const IFD& ifd = m_ifds[level];

        if (bandIdx < 1) bandIdx = 1;
        if (bandIdx > ifd.samplesPerPixel) bandIdx = ifd.samplesPerPixel;

        double scale = (double)m_ifds[0].width / ifd.width;
        double level_dx = m_geoTransform[1] * scale;
        double level_dy = m_geoTransform[5] * scale;
        double level_ulx = m_geoTransform[0];
        double level_uly = m_geoTransform[3];

        // 2. Identify Tiles
        double req_min_x = std::min(ulx, brx);
        double req_max_x = std::max(ulx, brx);
        double req_min_y = std::min(uly, bry);
        double req_max_y = std::max(uly, bry);

        auto worldToPixel = [&](double wx, double wy) {
            double px = (wx - level_ulx) / level_dx;
            double py = (wy - level_uly) / level_dy;
            return std::make_pair(px, py);
        };

        auto p1 = worldToPixel(req_min_x, req_max_y);
        auto p2 = worldToPixel(req_max_x, req_min_y);

        int px_min = std::floor(std::min(p1.first, p2.first));
        int px_max = std::ceil(std::max(p1.first, p2.first));
        int py_min = std::floor(std::min(p1.second, p2.second));
        int py_max = std::ceil(std::max(p1.second, p2.second));

        px_min = std::max(0, px_min);
        py_min = std::max(0, py_min);
        px_max = std::min(ifd.width, px_max);
        py_max = std::min(ifd.height, py_max);

        if (px_min >= px_max || py_min >= py_max) return nullptr;

        int tW = ifd.tileWidth;
        int tH = ifd.tileHeight;
        int tilesAcross = (ifd.width + tW - 1) / tW;
        int tilesDown = (ifd.height + tH - 1) / tH;

        int tx_min = px_min / tW;
        int tx_max = (px_max + tW - 1) / tW;
        int ty_min = py_min / tH;
        int ty_max = (py_max + tH - 1) / tH;

        std::vector<Range> ranges;
        struct TileReq { int tx, ty; size_t id; };
        std::vector<TileReq> tileReqs;

        for(int ty = ty_min; ty < ty_max; ++ty) {
            for(int tx = tx_min; tx < tx_max; ++tx) {
                int tileIdx = ty * tilesAcross + tx;
                if (ifd.planarConfig == 2) {
                    tileIdx += (bandIdx - 1) * tilesAcross * tilesDown;
                }

                if (tileIdx < ifd.tileOffsets.size()) {
                    ranges.push_back({ifd.tileOffsets[tileIdx], ifd.tileByteCounts[tileIdx], ranges.size()});
                    tileReqs.push_back({tx, ty, ranges.size() - 1});
                }
            }
        }

        // 3. Fetch Tiles
        // blocks in the cache are not downloaded again
        std::vector<RangeResult> results(ranges.size());
        std::vector<Range> missing;
        for(size_t i = 0; i < ranges.size(); ++i) {
            results[i].id = ranges[i].id;
            results[i].success = false;
            if(CachedBlockData(ranges[i].start, results[i].data)) {
                results[i].success = true;
            } else {
                Range m = ranges[i];
                m.id = i;
                missing.push_back(m);
            }
        }
        if(!missing.empty()) {
            std::vector<RangeResult> got = FetchRanges(missing);
            //blocks that failed (a busy server, a dropped connection) are asked once more
            {
                std::vector<Range> again;
                std::vector<size_t> where;
                for(size_t k = 0; k < got.size() && k < missing.size(); ++k) {
                    if(!got[k].success || got[k].data.empty()) { again.push_back(missing[k]); where.push_back(k); }
                }
                if(!again.empty()) {
                    std::vector<RangeResult> got2 = FetchRanges(again);
                    for(size_t j = 0; j < got2.size() && j < where.size(); ++j) {
                        if(got2[j].success && !got2[j].data.empty()) got[where[j]] = std::move(got2[j]);
                    }
                }
            }
            for(size_t k = 0; k < got.size() && k < missing.size(); ++k) {
                size_t i = missing[k].id;
                results[i].success = got[k].success;
                if(got[k].success && !got[k].data.empty()) {
                    CacheBlock(ranges[i].start, got[k].data);
                    results[i].data = std::move(got[k].data);
                }
            }
        }

        // 4. Create Output
        double out_dx = (brx - ulx) / out_w;
        double out_dy = (bry - uly) / out_h;

        MaskedRaster<float> raster_data(out_h, out_w, uly, ulx, out_dx, out_dy);
        for(int r=0; r<out_h; ++r) for(int c=0; c<out_w; ++c) pcr::setMV(raster_data[r][c]);

        // 5. Process Tiles
        for(const auto& req : tileReqs) {
            const auto& res = results[req.id];
            if(!res.success || res.data.empty()) continue;

            // Decode Tile
            int overrideSamples = -1;
            if (ifd.planarConfig == 2) overrideSamples = 1;

            std::vector<uint8_t> miniTiff = CreateMiniTiff(ifd, res.data, overrideSamples);
            std::string vsiName = "/vsimem/tile_" + std::to_string((uint64_t)this) + "_" + std::to_string(req.id) + ".tif";
            VSILFILE* fp = VSIFileFromMemBuffer(vsiName.c_str(), miniTiff.data(), miniTiff.size(), FALSE);
            VSIFCloseL(fp);

            // only the GTiff driver: opening by probing every driver costs more than decoding the block
            static const char * const gtiff_drv[] = {"GTiff", nullptr};
            GDALDataset* ds = (GDALDataset*)GDALOpenEx(vsiName.c_str(), GDAL_OF_RASTER | GDAL_OF_READONLY, gtiff_drv, nullptr, nullptr);
            if(ds) {
                int readBand = bandIdx;
                if (ifd.planarConfig == 2) readBand = 1;

                if (readBand >= 1 && readBand <= ds->GetRasterCount()) {
                    GDALRasterBand* band = ds->GetRasterBand(readBand);
                    int bW = band->GetXSize();
                    int bH = band->GetYSize();
                    std::vector<float> buf(bW * bH);

                    if (band->RasterIO(GF_Read, 0, 0, bW, bH, buf.data(), bW, bH, GDT_Float32, 0, 0) == CE_None) {

                        int tile_px_x = req.tx * tW;
                        int tile_px_y = req.ty * tH;

                        double tile_wx_min = level_ulx + tile_px_x * level_dx;
                        double tile_wx_max = level_ulx + (tile_px_x + bW) * level_dx;
                        double tile_wy_min = level_uly + tile_px_y * level_dy;
                        double tile_wy_max = level_uly + (tile_px_y + bH) * level_dy;

                        if (tile_wx_min > tile_wx_max) std::swap(tile_wx_min, tile_wx_max);
                        if (tile_wy_min > tile_wy_max) std::swap(tile_wy_min, tile_wy_max);

                        double int_x_min = std::max(std::min(ulx, brx), tile_wx_min);
                        double int_x_max = std::min(std::max(ulx, brx), tile_wx_max);
                        double int_y_min = std::max(std::min(uly, bry), tile_wy_min);
                        double int_y_max = std::min(std::max(uly, bry), tile_wy_max);

                        if (int_x_min < int_x_max && int_y_min < int_y_max) {
                            double c1 = (int_x_min - ulx) / out_dx;
                            double c2 = (int_x_max - ulx) / out_dx;
                            double r1 = (int_y_min - uly) / out_dy;
                            double r2 = (int_y_max - uly) / out_dy;

                            int c_min = std::floor(std::min(c1, c2));
                            int c_max = std::ceil(std::max(c1, c2));
                            int r_min = std::floor(std::min(r1, r2));
                            int r_max = std::ceil(std::max(r1, r2));

                            c_min = std::max(0, c_min);
                            c_max = std::min(out_w, c_max);
                            r_min = std::max(0, r_min);
                            r_max = std::min(out_h, r_max);

                            for(int r = r_min; r < r_max; ++r) {
                                for(int c = c_min; c < c_max; ++c) {
                                    double wx = ulx + (c + 0.5) * out_dx;
                                    double wy = uly + (r + 0.5) * out_dy;

                                    int lx = (int)((wx - level_ulx) / level_dx);
                                    int ly = (int)((wy - level_uly) / level_dy);

                                    if (lx < 0 || lx >= ifd.width || ly < 0 || ly >= ifd.height) continue;

                                    int local_x = lx - tile_px_x;
                                    int local_y = ly - tile_px_y;

                                    if (local_x >= 0 && local_x < bW && local_y >= 0 && local_y < bH) {
                                        float v = buf[local_y * bW + local_x];
                                        // no data stays a missing value
                                        if (std::isfinite(v) && !(m_hasNodata && (double)v == (double)(float)m_nodata)) {
                                            raster_data[r][c] = v;
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
                GDALClose(ds);
            }
            VSIUnlink(vsiName.c_str());
        }

        return std::make_shared<GeoMapf>(std::move(raster_data), m_projection, "COGTiff");
    }

    std::shared_ptr<GeoMapf> GetPixel(double x, double y, int bandIdx = 1) {
        // Get 1x1 region
        // We need to determine a small window around x,y
        // But GetRegion takes ulx, uly, brx, bry.
        // We can just ask for a very small region, but we need to know the resolution to ask for.
        // If we want the highest resolution pixel:
        double dx = m_geoTransform[1];
        double dy = m_geoTransform[5];
        return GetRegion(x, y, x + dx, y + dy, 1, 1, 0, bandIdx);
    }
};

} // namespace COG

#endif // COGTIF_H
