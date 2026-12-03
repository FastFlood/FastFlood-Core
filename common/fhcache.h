#ifndef FHCACHE_H
#define FHCACHE_H

/*
 * The files that the program keeps on disk for itself, by kind, for the Storage section of the settings:
 *  - display caches of large vector files (fhlargevector.h): tiles for drawing, journals of changes, GeoPackage copies of
 *    formats that can not be read in parts; made again when needed,
 *  - map tiles: the tiles of the background maps and web layers (kept two weeks, at most about 2 GB),
 *  - downloads: files of open data and of scripts that download,
 *  - temporary files: measurements, exports, screenshots for the agent, the work folders of ONNX and PyTorch.
 * Each kind can be measured (in the background: the tile cache can hold a hundred thousand files) and cleared. A file in
 * use is never cleared: the display caches of the large layers that are open register themselves (MarkInUse), and the
 * caller passes the files of the layers and the data that are open.
 * Every kind has a limit (default 350 MB map tiles, 350 MB display caches, 150 MB downloads, 150 MB temporary files: 1 GB
 * in all; the settings can change them). A kind can grow beyond its limit while its files are in use; the files beyond it
 * (the oldest first) and the old ones (display caches not used for 30 days, tiles and temporary files older than 14 days)
 * go when they are no longer needed: Trim runs in the background at the start, when a large vector file is closed and
 * every few minutes (RequestTrim, one trim at a time), and on closing for a moment at most (TrimOnExit), so it never holds
 * up the end of the program; what it did not reach goes the next time.
 */

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <system_error>
#include <thread>
#include <vector>
#include "threading/background.h"

namespace fhcache
{

namespace fs = std::filesystem;

inline std::string Utf8(const fs::path & p)
{
    std::u8string u = p.u8string();
    return std::string(u.begin(),u.end());
}

inline fs::path FromUtf8(const std::string & s)
{
    return fs::path(std::u8string(s.begin(),s.end()));
}

// the folder of the temporary files of the program (in the temporary folder of the system)
inline fs::path TempRoot()
{
    std::error_code ec;
    fs::path p = fs::temp_directory_path(ec) / "fasthazard";
    fs::create_directories(p,ec);
    return p;
}

// the display caches of large vector files
inline fs::path VectorCacheDir()
{
    std::error_code ec;
    fs::path p = TempRoot() / "vectorcache";
    fs::create_directories(p,ec);
    return p;
}

// the tiles of the background maps (<home>/FastHazard/cache/tiles)
inline fs::path TileDir()
{
    const char * h = std::getenv("USERPROFILE");
    if(h == nullptr || *h == 0) h = std::getenv("HOME");
    fs::path d = fs::path(h != nullptr? h : ".") / "FastHazard" / "cache" / "tiles";
    std::error_code ec;
    fs::create_directories(d,ec);
    return d;
}

// --- files in use ------------------------------------------------------------------------------------------------------

// a path in one spelling (the separators of the system, no . or ..), so paths from different sources compare
inline std::string Norm(const std::string & path)
{
    return Utf8(FromUtf8(path).lexically_normal().make_preferred());
}

struct InUseSet
{
    std::mutex mutex;
    std::multiset<std::string> prefixes;    // a file whose path starts with one of these is in use
    static InUseSet & Get() { static InUseSet s; return s; }
};

// files whose path starts with prefix are in use (until Release with the same prefix)
inline void MarkInUse(const std::string & prefix)
{
    if(prefix.empty()) return;
    InUseSet & s = InUseSet::Get();
    std::lock_guard<std::mutex> l(s.mutex);
    s.prefixes.insert(Norm(prefix));
}

inline void Release(const std::string & prefix)
{
    if(prefix.empty()) return;
    InUseSet & s = InUseSet::Get();
    std::lock_guard<std::mutex> l(s.mutex);
    auto it = s.prefixes.find(Norm(prefix));
    if(it != s.prefixes.end()) s.prefixes.erase(it);
}

// (also: more paths in use, in the spelling of Norm)
inline bool IsInUse(const std::string & path_in, const std::set<std::string> & also)
{
    std::string path = Norm(path_in);
    if(also.count(path)) return true;
    InUseSet & s = InUseSet::Get();
    std::lock_guard<std::mutex> l(s.mutex);
    for(const std::string & p : s.prefixes)
    {
        if(path.compare(0,p.size(),p) == 0) return true;
    }
    return false;
}

// --- kinds -------------------------------------------------------------------------------------------------------------

struct Kind
{
    std::string key;
    std::string title;
    std::string about;
    std::vector<fs::path> folders;       // the files in these folders (and below them)
    std::vector<fs::path> top_files;     // only the files directly in these folders
    std::set<std::string> keep;          // names of files that are never cleared (made once per start of the program)
};

inline std::vector<Kind> Kinds()
{
    std::vector<Kind> k;
    k.push_back({"vector","Display caches of large vector files",
                 "Tiles for drawing large vector files (made once per file, again when the file changes), and GeoPackage copies of formats that can not be read in parts. Cleared caches are made again when the files are opened.",
                 {VectorCacheDir()},{},{}});
    k.push_back({"tiles","Map tiles",
                 "The tiles of the background maps and web layers, so places seen before show at once (kept two weeks, within the limit of the cache).",
                 {TileDir()},{},{}});
    k.push_back({"downloads","Downloads",
                 "Files of open data catalogs and of scripts that download, kept so they are not downloaded again.",
                 {TempRoot() / "opendata",TempRoot() / "downloads"},{},{}});
    k.push_back({"temp","Temporary files",
                 "Measurements and exports opened as layers, screenshots for the agent, and the work folders of ONNX and PyTorch.",
                 {TempRoot() / "onnx",TempRoot() / "torch"},{TempRoot()},{"ca-bundle.pem"}});
    return k;
}

struct Usage
{
    uint64_t bytes = 0;
    uint64_t files = 0;
};

// every file of a kind; fn returns false to stop
inline void ForEachFile(const Kind & k, const std::function<bool(const fs::directory_entry &)> & fn)
{
    std::error_code ec;
    for(const fs::path & d : k.folders)
    {
        if(!fs::is_directory(d,ec)) continue;
        for(fs::recursive_directory_iterator it(d,fs::directory_options::skip_permission_denied,ec), end; it != end; it.increment(ec))
        {
            if(ec) break;
            if(it->is_regular_file(ec) && !fn(*it)) return;
        }
    }
    for(const fs::path & d : k.top_files)
    {
        if(!fs::is_directory(d,ec)) continue;
        for(fs::directory_iterator it(d,ec), end; it != end; it.increment(ec))
        {
            if(ec) break;
            if(!it->is_regular_file(ec) || k.keep.count(Utf8(it->path().filename()))) continue;
            if(!fn(*it)) return;
        }
    }
}

inline Usage Measure(const Kind & k)
{
    Usage u;
    ForEachFile(k,[&](const fs::directory_entry & e)
    {
        std::error_code ec;
        u.bytes += e.file_size(ec);
        u.files++;
        return true;
    });
    return u;
}

// removes the files of a kind that are not in use (also: paths in use besides the registered ones); older_than: only
// files not changed for this many seconds (0: all); returns what was removed
inline Usage Clear(const Kind & k, const std::set<std::string> & also, double older_than = 0.0)
{
    Usage freed;
    std::vector<std::pair<fs::path,uint64_t>> go;
    auto now = fs::file_time_type::clock::now();
    ForEachFile(k,[&](const fs::directory_entry & e)
    {
        std::error_code ec;
        std::string p = Utf8(e.path());
        if(IsInUse(p,also)) return true;
        if(older_than > 0.0)
        {
            auto t = e.last_write_time(ec);
            if(ec || std::chrono::duration<double>(now - t).count() < older_than) return true;
        }
        go.push_back({e.path(),e.file_size(ec)});
        return true;
    });
    for(const auto & f : go)
    {
        std::error_code ec;
        //(a file that is open elsewhere stays: it can not be removed on Windows)
        if(fs::remove(f.first,ec))
        {
            freed.bytes += f.second;
            freed.files++;
        }
    }
    return freed;
}

// --- limits --------------------------------------------------------------------------------------------------------------

// the default limit of a kind in MB (1 GB in all)
inline uint64_t DefaultLimitMB(const std::string & key)
{
    if(key == "tiles" || key == "vector") return 350;
    return 150;
}

struct LimitSet
{
    std::mutex mutex;
    std::map<std::string,uint64_t> mb;
    static LimitSet & Get() { static LimitSet s; return s; }
};

inline uint64_t LimitMB(const std::string & key)
{
    LimitSet & s = LimitSet::Get();
    std::lock_guard<std::mutex> l(s.mutex);
    auto it = s.mb.find(key);
    return it != s.mb.end()? it->second : DefaultLimitMB(key);
}

// (at least 10 MB)
inline void SetLimitMB(const std::string & key, uint64_t mb)
{
    LimitSet & s = LimitSet::Get();
    std::lock_guard<std::mutex> l(s.mutex);
    s.mb[key] = std::max<uint64_t>(10,mb);
}

// the files the program has open now (layers, data), in the spelling of Norm: kept by the trims of the session
struct OpenFileSet
{
    std::mutex mutex;
    std::set<std::string> files;
    static OpenFileSet & Get() { static OpenFileSet s; return s; }
};

inline void SetOpenFiles(const std::set<std::string> & files)
{
    OpenFileSet & s = OpenFileSet::Get();
    std::lock_guard<std::mutex> l(s.mutex);
    s.files = files;
}

inline std::set<std::string> OpenFiles()
{
    OpenFileSet & s = OpenFileSet::Get();
    std::lock_guard<std::mutex> l(s.mutex);
    return s.files;
}

// --- trimming --------------------------------------------------------------------------------------------------------

struct TrimOptions
{
    std::function<bool()> stop;            // true: end now (between two files)
    bool in_use = true;                    // keep the files in use (false on closing: nothing is in use any more)
    double min_age = 0.0;                  // only files not changed for this many seconds (the trims of a session: new files stay)
    bool all = false;                      // everything that may go (clearing on closing), not only what is beyond the limit
    std::set<std::string> also;            // more paths in use
};

// removes the old files of a kind and, the oldest first, the files beyond its limit; returns what was removed
inline Usage TrimKind(const Kind & k, const TrimOptions & o)
{
    const double day = 86400.0;
    Usage freed;
    double max_age = k.key == "vector"? 30.0 * day : (k.key == "downloads"? 0.0 : 14.0 * day);
    struct F { fs::file_time_type t; fs::path p; uint64_t size; };
    std::vector<F> files;
    uint64_t total = 0;
    bool stopped = false;
    ForEachFile(k,[&](const fs::directory_entry & e)
    {
        if(o.stop && o.stop()) { stopped = true; return false; }
        std::error_code ec;
        F f{e.last_write_time(ec),e.path(),e.file_size(ec)};
        total += f.size;
        files.push_back(std::move(f));
        return true;
    });
    if(stopped) return freed;
    std::sort(files.begin(),files.end(),[](const F & a, const F & b){ return a.t < b.t; });
    const uint64_t limit = o.all? 0 : LimitMB(k.key) * 1024ull * 1024ull;
    auto now = fs::file_time_type::clock::now();
    for(const F & f : files)
    {
        if(o.stop && o.stop()) break;
        double age = std::chrono::duration<double>(now - f.t).count();
        bool old = max_age > 0.0 && age > max_age;
        //(the oldest first: once a file is neither old nor beyond the limit, the newer ones are not either)
        if(!old && total <= limit) break;
        if(age < o.min_age) continue;
        if(o.in_use && IsInUse(Utf8(f.p),o.also)) continue;
        std::error_code ec;
        //(a file that is open elsewhere stays: it can not be removed on Windows)
        if(fs::remove(f.p,ec))
        {
            total -= std::min(total,f.size);
            freed.bytes += f.size;
            freed.files++;
        }
    }
    return freed;
}

// keeps the caches in bounds (in the background; ends early when the program stops)
inline void Trim()
{
    TrimOptions o;
    o.stop = [](){ return FHBackgroundStopping(); };
    o.also = OpenFiles();
    //(files of the last ten minutes stay: just downloaded or written, perhaps about to be opened)
    o.min_age = 600.0;
    for(const Kind & k : Kinds())
    {
        if(o.stop()) return;
        TrimKind(k,o);
    }
}

struct TrimState
{
    std::atomic<bool> running{false};
    std::atomic<bool> again{false};
    static TrimState & Get() { static TrimState s; return s; }
};

// a trim in the background; one at a time (asked again while one runs: it runs once more after it)
inline void RequestTrim()
{
    TrimState & s = TrimState::Get();
    s.again = true;
    bool expected = false;
    if(!s.running.compare_exchange_strong(expected,true)) return;
    bool started = FHRunInBackground([]()
    {
        TrimState & t = TrimState::Get();
        while(t.again.exchange(false) && !FHBackgroundStopping()) Trim();
        t.running = false;
        //(asked between the last check and the end)
        if(t.again && !FHBackgroundStopping()) RequestTrim();
    },"trimming the caches");
    if(!started) s.running = false;
}

// on closing: trims (all: clears) on a thread of its own and waits for it at most seconds; what it did not reach goes the
// next time. The thread ends with the program.
inline void TrimOnExit(double seconds, bool all)
{
    struct Done { std::mutex m; std::condition_variable cv; bool done = false; };
    auto d = std::make_shared<Done>();
    auto deadline = std::chrono::steady_clock::now() + std::chrono::duration_cast<std::chrono::steady_clock::duration>(std::chrono::duration<double>(seconds));
    try
    {
        std::thread([d, deadline, all]()
        {
            TrimOptions o;
            o.stop = [deadline](){ return std::chrono::steady_clock::now() > deadline; };
            o.in_use = false;
            o.all = all;
            try
            {
                for(const Kind & k : Kinds())
                {
                    if(o.stop()) break;
                    TrimKind(k,o);
                }
            }catch(...)
            {
            }
            std::lock_guard<std::mutex> l(d->m);
            d->done = true;
            d->cv.notify_all();
        }).detach();
    }catch(...)
    {
        return;
    }
    std::unique_lock<std::mutex> l(d->m);
    d->cv.wait_until(l,deadline + std::chrono::milliseconds(20),[&d](){ return d->done; });
}

// "12.3 MB"
inline std::string SizeText(uint64_t bytes)
{
    char b[32];
    if(bytes >= 1024ull * 1024ull * 1024ull) std::snprintf(b,sizeof(b),"%.2f GB",bytes / 1073741824.0);
    else if(bytes >= 1024ull * 1024ull) std::snprintf(b,sizeof(b),"%.1f MB",bytes / 1048576.0);
    else if(bytes >= 1024ull) std::snprintf(b,sizeof(b),"%.0f kB",bytes / 1024.0);
    else std::snprintf(b,sizeof(b),"%llu bytes",(unsigned long long)(bytes));
    return b;
}

} // namespace fhcache

#endif // FHCACHE_H
