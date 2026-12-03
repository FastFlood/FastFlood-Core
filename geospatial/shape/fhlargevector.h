#ifndef FHLARGEVECTOR_H
#define FHLARGEVECTOR_H

/*
 * A large vector layer: the data stays on disk (fhvec::Source), the map draws it from a display cache of tiles
 * (fhvectortiles.h), and the features that the user works with are in memory, as for small layers:
 *
 *  - preparing (in the background when the layer is opened): a format that can not be read in parts is converted to a
 *    GeoPackage in the cache folder; the display cache is opened, or built when it is missing or the file changed,
 *  - the working set: the features around the view, read from the file when the view holds at most WORK_FEATURES of
 *    them (RequestView, in the background), or those of a region or a place on request (EnsureRegion, EnsureAt: the
 *    selection, the cards of features). It is a normal ShapeFile in which every feature knows its feature id
 *    (Feature::GetSourceID), so all tools that work on the shapes of a layer (selection, cards, editing, copies of the
 *    selection) work on it as they do on a small layer. While it is in use (editing, a selection: Pin) features are only
 *    added to it, never taken away, so the indices of its features stay valid,
 *  - editing: the working set is edited; its features are hidden in the tiles and drawn from memory (Overlay). Saving
 *    (SaveEdits) compares every feature with how it was read and writes only what changed: the changed fields and
 *    geometries, new features and deletions, in one transaction. The ids of the changed features go into the journal
 *    (a file next to the cache): their tiles are out of date, so the tiles hide them and they are drawn from the file
 *    until the cache is built again (after many changes, in the background),
 *  - the colors from an attribute: the range of the attribute (computed once in the background) and the values of the
 *    features of a tile (fhvec::Source::Values).
 * Everything here is used from the thread of the interface, except where said; the work that takes time runs on threads
 * of its own and is picked up by Poll.
 */

#include <condition_variable>
#include <deque>
#include <filesystem>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include "fhvectorsource.h"
#include "fhvectortiles.h"
#include "../../common/fhcache.h"

namespace fhvec
{

// the most features in the working set read for a view (larger views are drawn from the tiles only)
constexpr size_t WORK_FEATURES = 20000;
// after this many changed features the cache is built again (the journal draws them from the file until then)
constexpr size_t JOURNAL_REBUILD = 20000;

inline std::string PathUtf8(const std::filesystem::path & p)
{
    std::u8string u = p.u8string();
    return std::string(u.begin(),u.end());
}

// the folder of the display caches (in the temporary folder: they can be thrown away, they are made again; see
// fhcache.h for their size and clearing)
inline std::string CacheFolder()
{
    return PathUtf8(fhcache::VectorCacheDir());
}

inline std::string HashText(const std::string & s)
{
    uint64_t h = 1469598103934665603ull;
    for(unsigned char c : s) { h ^= c; h *= 1099511628211ull; }
    char b[24];
    std::snprintf(b,sizeof(b),"%016llx",(unsigned long long)(h));
    return b;
}

// whether a file is opened as a large layer (bigger than LARGE_BYTES, with a vector driver of GDAL)
inline bool IsLargeVectorFile(const std::string & path)
{
    if(path.find("://") != std::string::npos) return false;
    if(DataBytes(path) <= LARGE_BYTES) return false;
    GDALDriverH d = GDALIdentifyDriverEx(path.c_str(),GDAL_OF_VECTOR,nullptr,nullptr);
    return d != nullptr;
}

// a thread that runs the last job given to it (an older job that has not started yet is dropped)
class LatestJob
{
    std::thread m_Thread;
    std::mutex m_Mutex;
    std::condition_variable m_Cv;
    std::function<void()> m_Job;
    bool m_Stop = false;
    std::atomic<bool> m_Busy{false};
public:
    LatestJob()
    {
        m_Thread = std::thread([this]()
        {
            for(;;)
            {
                std::function<void()> job;
                {
                    std::unique_lock<std::mutex> l(m_Mutex);
                    m_Cv.wait(l,[this]{ return m_Stop || m_Job; });
                    if(m_Stop) return;
                    job = std::move(m_Job);
                    m_Job = nullptr;
                    m_Busy = true;
                }
                try { job(); } catch(...) {}
                m_Busy = false;
            }
        });
    }
    ~LatestJob() { Stop(); }
    // waits for the running job and ends the thread (no new jobs after)
    void Stop()
    {
        {
            std::lock_guard<std::mutex> l(m_Mutex);
            m_Stop = true;
            m_Job = nullptr;
        }
        m_Cv.notify_all();
        if(m_Thread.joinable()) m_Thread.join();
    }
    void Post(std::function<void()> f)
    {
        {
            std::lock_guard<std::mutex> l(m_Mutex);
            m_Job = std::move(f);
        }
        m_Cv.notify_all();
    }
    bool Busy() { std::lock_guard<std::mutex> l(m_Mutex); return m_Busy || m_Job != nullptr; }
};

// how a feature was when it was read (to find what changed)
struct Baseline
{
    size_t geometry = 0;
    std::vector<std::string> fields;
};

inline size_t GeometryHash(Feature * f)
{
    std::string all;
    for(int i = 0; i < f->GetShapeCount(); i++)
    {
        std::unique_ptr<OGRGeometry> g(ToGDALShape(f->GetShape(i)));
        if(!g) continue;
        std::string w((size_t)(g->WkbSize()),'\0');
        g->exportToWkb(wkbNDR,(unsigned char *)(w.data()));
        all += w;
        all += '|';
    }
    return std::hash<std::string_view>()(all);
}

// the state of the preparation of a large layer, for the interface
struct Status
{
    enum State { Preparing, Ready, Failed };
    State state = Preparing;
    double progress = 0.0;
    std::string message;
    bool rebuilding = false;     // the cache is built again in the background (the old one is used meanwhile)
};

class LargeVector
{
    std::string m_Path, m_LayerName;
    std::string m_CachePath;
    std::vector<std::string> m_InUse;              // files of the cache that may not be cleared while open (fhcache.h)

    // shared with the threads (under m_Mutex)
    mutable std::mutex m_Mutex;
    std::shared_ptr<Source> m_Src;
    std::shared_ptr<const Cache> m_Cache;
    Status m_Status;
    std::shared_ptr<BuildState> m_Build;
    bool m_JournalReady = false;                   // Prepare read the journal: Poll loads its features
    std::unique_ptr<ShapeFile> m_ReadyWork;        // a working set read in the background, waiting for Poll
    std::unordered_map<int64_t,Baseline> m_ReadyBase;
    bool m_ReadyTooMany = false;
    std::map<std::string,std::pair<double,double>> m_Ranges;
    std::set<std::string> m_RangeAsked;

    // the journal: ids of the features whose tiles are out of date (changed, deleted or new since the cache was built)
    std::unordered_set<int64_t> m_Journal;
    std::shared_ptr<const std::unordered_set<int64_t>> m_Hidden = std::make_shared<std::unordered_set<int64_t>>();
    uint64_t m_HiddenVersion = 1;
    std::unique_ptr<ShapeFile> m_JournalShapes;    // the current state of the journal features (read from the file)
    std::unique_ptr<ShapeFile> m_Overlay;          // the journal features that are not in the working set while editing
    uint64_t m_OverlaySerial = 1, m_OverlayBuilt = 0;

    // the working set
    std::unique_ptr<ShapeFile> m_Work;
    std::unordered_map<int64_t,Baseline> m_Base;
    uint64_t m_WorkVersion = 1;
    bool m_Editing = false;
    int m_Pins = 0;
    Box m_WorkView;                                // the view of the last request

    // the threads (last: they end first, before the members they use)
    std::atomic<bool> m_Closing{false};
    std::atomic<bool> m_RebuildDone{false};
    std::atomic<bool> m_RebuildRunning{false};
    std::thread m_Prepare;
    std::thread m_Rebuild;
    LatestJob m_WorkJob;
    LatestJob m_RangeJob;

    std::string JournalPath() const { return m_CachePath + ".journal"; }

    ShapeFile * EmptyShapes() const
    {
        ShapeFile * sf = new ShapeFile();
        std::shared_ptr<Source> s = GetSource();
        sf->AddLayer(s? s->NewLayer() : new ShapeLayer());
        if(s) sf->SetProjection(GeoProjection::FromString(s->GetInfo().wkt));
        return sf;
    }

    static void Baselines(ShapeFile * sf, std::unordered_map<int64_t,Baseline> & out)
    {
        if(sf == nullptr || sf->GetLayerCount() == 0) return;
        ShapeLayer * sl = sf->GetLayer(0);
        for(int i = 0; i < sl->GetFeatureCount(); i++)
        {
            Feature * f = sl->GetFeature(i);
            if(f == nullptr || f->GetSourceID() < 0) continue;
            Baseline b;
            b.geometry = GeometryHash(f);
            for(int a = 0; a < sl->GetNumberOfAttributes(); a++) b.fields.push_back(AttributeText(sl->GetAttributeList(a),i));
            out[f->GetSourceID()] = std::move(b);
        }
    }

    // appends the features of src that are not in dst yet (by feature id); with their baselines
    static size_t Append(ShapeFile * dst, ShapeFile * src)
    {
        if(dst == nullptr || src == nullptr || dst->GetLayerCount() == 0 || src->GetLayerCount() == 0) return 0;
        ShapeLayer * d = dst->GetLayer(0), * s = src->GetLayer(0);
        std::unordered_set<int64_t> have;
        for(int i = 0; i < d->GetFeatureCount(); i++) if(Feature * f = d->GetFeature(i)) have.insert(f->GetSourceID());
        size_t n = 0;
        for(int i = 0; i < s->GetFeatureCount(); i++)
        {
            Feature * f = s->GetFeature(i);
            if(f == nullptr || have.count(f->GetSourceID())) continue;
            int idx = d->AddFeature(f->Copy());
            for(int a = 0; a < s->GetNumberOfAttributes() && a < d->GetNumberOfAttributes(); a++)
            {
                d->SetFeatureAttribute(idx,a,AttributeText(s->GetAttributeList(a),i));
            }
            n++;
        }
        if(n > 0) dst->GetAndCalcBoundingBox();
        return n;
    }

    void SetHidden()
    {
        auto h = std::make_shared<std::unordered_set<int64_t>>(m_Journal);
        if(m_Editing && m_Work && m_Work->GetLayerCount() > 0)
        {
            ShapeLayer * sl = m_Work->GetLayer(0);
            for(int i = 0; i < sl->GetFeatureCount(); i++) if(Feature * f = sl->GetFeature(i)) if(f->GetSourceID() >= 0) h->insert(f->GetSourceID());
            for(auto & kv : m_Base) h->insert(kv.first);     // (deleted ones as well)
        }
        m_Hidden = h;
        m_HiddenVersion++;
        m_OverlaySerial++;
    }

    bool ReadJournal(const FileStamp & stamp)
    {
        m_Journal.clear();
        VSILFILE * f = VSIFOpenL(JournalPath().c_str(),"rb");
        if(f == nullptr) return false;
        uint64_t size = 0, n = 0;
        int64_t mtime = 0;
        bool ok = VSIFReadL(&size,8,1,f) == 1 && VSIFReadL(&mtime,8,1,f) == 1 && VSIFReadL(&n,8,1,f) == 1 && n < (1ull << 32);
        std::vector<int64_t> fids((size_t)(ok? n : 0));
        ok = ok && (n == 0 || VSIFReadL(fids.data(),8,(size_t)(n),f) == n);
        VSIFCloseL(f);
        if(!ok || size != stamp.size || mtime != stamp.mtime) return false;
        m_Journal.insert(fids.begin(),fids.end());
        return true;
    }

    bool WriteJournal()
    {
        std::shared_ptr<Source> s = GetSource();
        if(!s) return false;
        FileStamp st = StampOf(s->GetInfo().path);
        std::string tmp = JournalPath() + ".part";
        VSILFILE * f = VSIFOpenL(tmp.c_str(),"wb");
        if(f == nullptr) return false;
        uint64_t n = m_Journal.size();
        std::vector<int64_t> fids(m_Journal.begin(),m_Journal.end());
        bool ok = VSIFWriteL(&st.size,8,1,f) == 1 && VSIFWriteL(&st.mtime,8,1,f) == 1 && VSIFWriteL(&n,8,1,f) == 1 &&
                  (n == 0 || VSIFWriteL(fids.data(),8,(size_t)(n),f) == n);
        ok = VSIFCloseL(f) == 0 && ok;
        if(ok) { VSIUnlink(JournalPath().c_str()); ok = VSIRename(tmp.c_str(),JournalPath().c_str()) == 0; }
        return ok;
    }

    void ReloadJournalShapes()
    {
        std::shared_ptr<Source> s = GetSource();
        std::vector<int64_t> fids(m_Journal.begin(),m_Journal.end());
        std::sort(fids.begin(),fids.end());
        m_JournalShapes = s? s->ReadFids(fids) : nullptr;
        m_OverlaySerial++;
    }

    // whether the file can be read in parts as it is (else it is converted first)
    bool IsStreamable() const
    {
        GDALDriverH d = GDALIdentifyDriverEx(m_Path.c_str(),GDAL_OF_VECTOR,nullptr,nullptr);
        return d != nullptr && IsStreamableDriver(GDALGetDriverShortName(d));
    }

    // opens the data (path: the file, or its converted copy)
    bool OpenSource(const std::string & path, std::string & err)
    {
        std::shared_ptr<Source> src = Source::Open(path,path == m_Path? m_LayerName : std::string(),0,err,m_Path);
        if(!src) return false;
        std::lock_guard<std::mutex> l(m_Mutex);
        m_Src = src;
        m_CachePath = CacheFolder() + "/" + HashText(m_Path + "|" + src->GetInfo().layer) + ".fhvx";
        //(the cache, its journal, its parts while it is made, and a converted copy are in use while this layer is open)
        fhcache::MarkInUse(m_CachePath);
        m_InUse.push_back(m_CachePath);
        return true;
    }

    // the background preparation: convert, open, check or build the cache
    void Prepare()
    {
        auto fail = [&](const std::string & m)
        {
            std::lock_guard<std::mutex> l(m_Mutex);
            m_Status.state = Status::Failed;
            m_Status.message = m;
        };
        auto say = [&](const std::string & m, double p)
        {
            std::lock_guard<std::mutex> l(m_Mutex);
            m_Status.message = m;
            m_Status.progress = p;
        };
        std::string err;
        std::shared_ptr<Source> src = GetSource();
        if(!src)
        {
            std::string path = m_Path;
            //(a format that is read whole on opening: a GeoPackage copy in the cache, made again when the file changes)
            if(!IsStreamable())
            {
                FileStamp st = StampOf(m_Path);
                std::string conv = CacheFolder() + "/" + HashText(m_Path + "|" + m_LayerName + "|" + std::to_string(st.size) + "|" + std::to_string(st.mtime)) + ".gpkg";
                //(the copy, and its part while it is made, may not be cleared)
                fhcache::MarkInUse(conv);
                m_InUse.push_back(conv);
                VSIStatBufL sb;
                if(VSIStatL(conv.c_str(),&sb) != 0)
                {
                    say("Converting to a GeoPackage (the format is read whole otherwise)",0.0);
                    std::string tmp = conv + ".part.gpkg";
                    bool ok = Source::Translate(m_Path,m_LayerName,tmp,"GPKG",[&](double p){ say("Converting to a GeoPackage",p); return !m_Closing.load(); },err);
                    if(!ok || VSIRename(tmp.c_str(),conv.c_str()) != 0)
                    {
                        VSIUnlink(tmp.c_str());
                        fail(m_Closing? std::string("Stopped") : "The file could not be converted: " + err);
                        return;
                    }
                }
                path = conv;
            }
            if(!OpenSource(path,err)) { fail(err); return; }
            src = GetSource();
        }
        //(the cache: valid when made from this version of the file, or from an earlier one that only this program
        //changed since (the journal))
        FileStamp stamp = StampOf(src->GetInfo().path);
        auto cache = std::make_shared<Cache>();
        bool valid = cache->Open(m_CachePath,err);
        if(valid && cache->Header().stamp != stamp)
        {
            valid = ReadJournal(stamp);
        }else if(valid)
        {
            VSIUnlink(JournalPath().c_str());
        }
        if(!valid)
        {
            VSIUnlink(JournalPath().c_str());
            m_Journal.clear();
            if(!BuildCache(src,false)) return;
            cache = std::make_shared<Cache>();
            if(!cache->Open(m_CachePath,err)) { fail("The display cache could not be read: " + err); return; }
        }
        //(used now: the trim of old caches goes by the time of the last use)
        {
            std::error_code ec;
            std::filesystem::last_write_time(fhcache::FromUtf8(m_CachePath),std::filesystem::file_time_type::clock::now(),ec);
        }
        std::lock_guard<std::mutex> l(m_Mutex);
        m_Cache = cache;
        m_Status.state = Status::Ready;
        m_Status.progress = 1.0;
        m_Status.message.clear();
        m_JournalReady = true;
    }
    bool BuildCache(std::shared_ptr<Source> src, bool rebuild)
    {
        auto bs = std::make_shared<BuildState>();
        {
            std::lock_guard<std::mutex> l(m_Mutex);
            m_Build = bs;
            m_Status.rebuilding = rebuild;
        }
        std::string target = rebuild? m_CachePath + ".new" : m_CachePath;
        Builder b(src,target,*bs);
        bool ok = b.Run();
        std::lock_guard<std::mutex> l(m_Mutex);
        m_Status.rebuilding = false;
        if(!ok)
        {
            if(!rebuild)
            {
                m_Status.state = Status::Failed;
                m_Status.message = "The display cache could not be built: " + bs->Message();
            }
            return false;
        }
        return true;
    }

public:
    LargeVector(const std::string & path, const std::string & layer = "") : m_Path(path), m_LayerName(layer) {}
    LargeVector(const LargeVector &) = delete;
    LargeVector & operator=(const LargeVector &) = delete;

    ~LargeVector()
    {
        m_Closing = true;
        {
            std::lock_guard<std::mutex> l(m_Mutex);
            if(m_Build) m_Build->cancel = true;
        }
        m_WorkJob.Stop();
        m_RangeJob.Stop();
        if(m_Prepare.joinable()) m_Prepare.join();
        if(m_Rebuild.joinable()) m_Rebuild.join();
        for(const std::string & p : m_InUse) fhcache::Release(p);
        //(the display caches beyond their limit go now that this one is no longer in use; in the background)
        if(!m_InUse.empty()) fhcache::RequestTrim();
    }

    // opens the file now, on this thread, when it can be read in parts (its coordinate system, extent and attributes are
    // then known); a file that must be converted first is opened by the preparation. Call it from a thread of work, not
    // from the thread of the interface.
    bool OpenNow(std::string & err)
    {
        if(GetSource()) return true;
        if(!IsStreamable()) return false;
        return OpenSource(m_Path,err);
    }

    // starts the preparation in the background (once): opening (when OpenNow did not), converting, the display cache
    void Start()
    {
        if(m_Prepare.joinable()) return;
        m_Prepare = std::thread([this]()
        {
            try { Prepare(); }
            catch(const std::exception & e)
            {
                std::lock_guard<std::mutex> l(m_Mutex);
                m_Status.state = Status::Failed;
                m_Status.message = e.what();
            }
        });
    }

    // prepares on this thread (scripts, tests)
    bool PrepareNow(std::string & err)
    {
        Prepare();
        Poll();
        Status s = GetStatus();
        err = s.message;
        return s.state == Status::Ready;
    }

    const std::string & Path() const { return m_Path; }

    Status GetStatus() const
    {
        std::lock_guard<std::mutex> l(m_Mutex);
        Status s = m_Status;
        if(m_Build && (s.state == Status::Preparing || s.rebuilding))
        {
            s.progress = m_Build->progress.load();
            std::string m = m_Build->Message();
            if(!m.empty()) s.message = (s.rebuilding? "Updating the display cache: " : "Building the display cache: ") + m;
        }
        return s;
    }

    std::shared_ptr<Source> GetSource() const { std::lock_guard<std::mutex> l(m_Mutex); return m_Src; }
    std::shared_ptr<const Cache> GetCache() const { std::lock_guard<std::mutex> l(m_Mutex); return m_Cache; }

    // the ids hidden in the tiles (journal, and the working set while editing), and its version
    std::shared_ptr<const std::unordered_set<int64_t>> Hidden() const { return m_Hidden; }
    uint64_t HiddenVersion() const { return m_HiddenVersion; }

    // picks up what the threads finished (call every frame)
    void Poll()
    {
        bool journal = false, swapped = false;
        {
            std::lock_guard<std::mutex> l(m_Mutex);
            journal = m_JournalReady;
            m_JournalReady = false;
        }
        if(journal)
        {
            ReloadJournalShapes();
            SetHidden();
        }
        //(a rebuilt cache replaces the old one; the journal is kept when the file changed meanwhile)
        if(m_RebuildDone.exchange(false))
        {
            std::string err;
            auto c = std::make_shared<Cache>();
            std::string fresh = m_CachePath + ".new";
            if(c->Open(fresh,err))
            {
                std::shared_ptr<Source> s = GetSource();
                bool same = s && c->Header().stamp == StampOf(s->GetInfo().path);
                VSIUnlink(m_CachePath.c_str());
                VSIRename(fresh.c_str(),m_CachePath.c_str());
                c = std::make_shared<Cache>();
                if(c->Open(m_CachePath,err))
                {
                    std::lock_guard<std::mutex> l(m_Mutex);
                    m_Cache = c;
                }
                if(same)
                {
                    m_Journal.clear();
                    VSIUnlink(JournalPath().c_str());
                }else
                {
                    WriteJournal();
                }
                ReloadJournalShapes();
                SetHidden();
            }
        }
        {
            std::lock_guard<std::mutex> l(m_Mutex);
            if(m_ReadyWork || m_ReadyTooMany)
            {
                bool keep = m_Editing || m_Pins > 0;
                if(m_ReadyTooMany)
                {
                    if(!keep && m_Work && m_Work->GetFeatureCount() > 0)
                    {
                        m_Work.reset(EmptyShapesLocked());
                        m_Base.clear();
                        swapped = true;
                    }
                }else if(keep)
                {
                    if(m_Work && Append(m_Work.get(),m_ReadyWork.get()) > 0)
                    {
                        for(auto & kv : m_ReadyBase) m_Base.insert(kv);
                        swapped = true;
                    }
                }else
                {
                    m_Work = std::move(m_ReadyWork);
                    m_Base = std::move(m_ReadyBase);
                    swapped = true;
                }
                m_ReadyWork.reset();
                m_ReadyBase.clear();
                m_ReadyTooMany = false;
            }
        }
        if(swapped)
        {
            m_WorkVersion++;
            if(m_Editing) SetHidden();
        }
    }

    // --- the working set ---

    ShapeFile * GetWorkingSet()
    {
        if(!m_Work) m_Work.reset(EmptyShapes());
        return m_Work.get();
    }
    uint64_t WorkingSetVersion() const { return m_WorkVersion; }

    // the view changed: read its features in the background when there are not too many (view in the coordinates of
    // the data)
    void RequestView(const Box & view)
    {
        std::shared_ptr<const Cache> c = GetCache();
        std::shared_ptr<Source> s = GetSource();
        if(!s || !view.Valid()) return;
        //(only when the view changed noticeably)
        if(m_WorkView.Valid())
        {
            double tol = 0.05 * std::max(view.Width(),view.Height());
            if(std::fabs(view.minx - m_WorkView.minx) < tol && std::fabs(view.maxx - m_WorkView.maxx) < tol &&
               std::fabs(view.miny - m_WorkView.miny) < tol && std::fabs(view.maxy - m_WorkView.maxy) < tol) return;
        }
        m_WorkView = view;
        if(c && c->EstimateCount(view) > 4 * WORK_FEATURES)
        {
            std::lock_guard<std::mutex> l(m_Mutex);
            m_ReadyTooMany = true;
            return;
        }
        m_WorkJob.Post([this,s,view]()
        {
            bool complete = false;
            std::unique_ptr<ShapeFile> sf = s->ReadRegion(view,WORK_FEATURES,complete,[this]{ return m_Closing.load(); });
            std::unordered_map<int64_t,Baseline> base;
            if(sf && complete) Baselines(sf.get(),base);
            std::lock_guard<std::mutex> l(m_Mutex);
            if(sf && complete)
            {
                m_ReadyWork = std::move(sf);
                m_ReadyBase = std::move(base);
                        m_ReadyTooMany = false;
            }else
            {
                m_ReadyTooMany = true;
            }
        });
    }

    // adds the features of a region to the working set now (false: more than max_features there)
    bool EnsureRegion(const Box & b, size_t max_features, std::string & err)
    {
        std::shared_ptr<Source> s = GetSource();
        if(!s) { err = "The data is not ready yet"; return false; }
        bool complete = false;
        std::unique_ptr<ShapeFile> sf = s->ReadRegion(b,max_features,complete);
        if(!sf || !complete)
        {
            err = "There are more than " + std::to_string(max_features) + " features in this area; zoom in";
            return false;
        }
        std::unordered_map<int64_t,Baseline> base;
        Baselines(sf.get(),base);
        if(Append(GetWorkingSet(),sf.get()) > 0)
        {
            for(auto & kv : base) m_Base.insert(kv);
            m_WorkVersion++;
            if(m_Editing) SetHidden();
        }
        return true;
    }

    // adds the features at a place (within tol) to the working set now
    void EnsureAt(double x, double y, double tol)
    {
        std::shared_ptr<Source> s = GetSource();
        if(!s) return;
        std::vector<int64_t> fids = s->FidsAt(x,y,tol,16);
        if(fids.empty()) return;
        std::unique_ptr<ShapeFile> sf = s->ReadFids(fids);
        std::unordered_map<int64_t,Baseline> base;
        Baselines(sf.get(),base);
        if(Append(GetWorkingSet(),sf.get()) > 0)
        {
            for(auto & kv : base) m_Base.insert(kv);
            m_WorkVersion++;
            if(m_Editing) SetHidden();
        }
    }

    // keeps the working set as it is (features are only added): while a selection uses its indices
    void Pin() { m_Pins++; }
    void Unpin() { m_Pins = std::max(0,m_Pins - 1); }

    // --- editing ---

    bool IsEditing() const { return m_Editing; }

    // starts editing the features of a region (the view): they are read into the working set
    bool BeginEdit(const Box & region, std::string & err)
    {
        if(GetStatus().state != Status::Ready) { err = "The data is not ready yet (the display cache is being made)"; return false; }
        if(!EnsureRegion(region,WORK_FEATURES,err)) return false;
        m_Editing = true;
        SetHidden();
        m_OverlaySerial++;
        return true;
    }

    // the changes of the working set compared with how its features were read
    EditBatch Changes(std::vector<int> & inserted_index) const
    {
        EditBatch b;
        inserted_index.clear();
        std::shared_ptr<Source> s = GetSource();
        if(!s || !m_Work || m_Work->GetLayerCount() == 0) return b;
        ShapeLayer * sl = m_Work->GetLayer(0);
        OGRwkbGeometryType gt = s->GetInfo().geometry;
        const std::vector<Field> & fields = s->GetInfo().fields;
        std::unordered_set<int64_t> seen;
        for(int i = 0; i < sl->GetFeatureCount(); i++)
        {
            Feature * f = sl->GetFeature(i);
            if(f == nullptr) continue;
            int64_t id = f->GetSourceID();
            auto base = m_Base.find(id);
            bool is_new = id < 0 || seen.count(id) || base == m_Base.end();
            EditFeature e;
            e.fid = is_new? -1 : id;
            size_t gh = GeometryHash(f);
            if(is_new || gh != base->second.geometry)
            {
                e.geometry = GeometryOf(f,gt);
                e.set_geometry = true;
            }
            for(size_t a = 0; a < fields.size(); a++)
            {
                int ai = sl->GetAttributeListIndex(fields[a].name);
                if(ai < 0) continue;
                std::string v = AttributeText(sl->GetAttributeList(ai),i);
                if(is_new)
                {
                    //(the empty values of a new feature stay empty in the file)
                    bool blank = v.empty() || v == " ";
                    if(!blank) e.fields.emplace_back(fields[a].name,v);
                }else if((size_t)(ai) >= base->second.fields.size() || v != base->second.fields[(size_t)(ai)])
                {
                    e.fields.emplace_back(fields[a].name,v);
                }
            }
            if(is_new)
            {
                inserted_index.push_back(i);
                b.inserts.push_back(std::move(e));
            }else
            {
                seen.insert(id);
                if(e.set_geometry || !e.fields.empty()) b.updates.push_back(std::move(e));
            }
        }
        for(auto & kv : m_Base)
        {
            if(!seen.count(kv.first)) b.deletes.push_back(kv.first);
        }
        std::sort(b.deletes.begin(),b.deletes.end());
        return b;
    }

    bool HasChanges() const
    {
        std::vector<int> ins;
        return !Changes(ins).Empty();
    }

    // writes the changes to the file; summary: what was written
    bool SaveEdits(std::string & summary, std::string & err)
    {
        std::shared_ptr<Source> s = GetSource();
        if(!s || GetStatus().state != Status::Ready) { err = "The data is not ready yet"; return false; }
        std::vector<int> ins;
        EditBatch b = Changes(ins);
        if(b.Empty()) { summary = "No changes"; return true; }
        size_t nu = b.updates.size(), ni = b.inserts.size(), nd = b.deletes.size();
        std::vector<int64_t> changed;
        for(const EditFeature & e : b.updates) changed.push_back(e.fid);
        changed.insert(changed.end(),b.deletes.begin(),b.deletes.end());
        std::vector<int64_t> new_fids;
        if(!s->Apply(b,new_fids,err)) return false;
        ShapeLayer * sl = m_Work->GetLayer(0);
        for(size_t i = 0; i < ins.size() && i < new_fids.size(); i++)
        {
            if(Feature * f = sl->GetFeature(ins[i])) f->SetSourceID(new_fids[i]);
        }
        changed.insert(changed.end(),new_fids.begin(),new_fids.end());
        m_Journal.insert(changed.begin(),changed.end());
        WriteJournal();
        m_Base.clear();
        Baselines(m_Work.get(),m_Base);
        ReloadJournalShapes();
        SetHidden();
        m_WorkVersion++;
        summary = std::to_string(nu) + " changed, " + std::to_string(ni) + " new, " + std::to_string(nd) + " deleted";
        if(m_Journal.size() > JOURNAL_REBUILD) Rebuild();
        return true;
    }

    // stops editing; unsaved changes are thrown away (the features are read again)
    void EndEdit()
    {
        if(!m_Editing) return;
        m_Editing = false;
        std::shared_ptr<Source> s = GetSource();
        if(s && HasChanges())
        {
            std::vector<int64_t> fids;
            for(auto & kv : m_Base) fids.push_back(kv.first);
            std::sort(fids.begin(),fids.end());
            m_Work = s->ReadFids(fids);
            m_Base.clear();
            Baselines(m_Work.get(),m_Base);
        }
        m_WorkView = Box();
        m_WorkVersion++;
        SetHidden();
        m_OverlaySerial++;
    }

    // builds the cache again in the background (the old one is drawn meanwhile)
    void Rebuild()
    {
        std::shared_ptr<Source> s = GetSource();
        if(!s || m_RebuildRunning.load()) return;
        if(m_Rebuild.joinable()) m_Rebuild.join();
        m_RebuildRunning = true;
        m_Rebuild = std::thread([this,s]()
        {
            if(BuildCache(s,true)) m_RebuildDone = true;
            m_RebuildRunning = false;
        });
    }

    // --- drawing on top of the tiles ---

    // the features drawn from memory on top of the tiles, besides the working set while editing: the features changed
    // since the cache was built (version: changes when the list changes)
    ShapeFile * JournalOverlay(uint64_t & version)
    {
        if(!m_Overlay || m_OverlayBuilt != m_OverlaySerial)
        {
            m_Overlay.reset(EmptyShapes());
            ShapeLayer * js = m_JournalShapes && m_JournalShapes->GetLayerCount() > 0? m_JournalShapes->GetLayer(0) : nullptr;
            ShapeLayer * os = m_Overlay->GetLayer(0);
            for(int i = 0; js != nullptr && i < js->GetFeatureCount(); i++)
            {
                Feature * f = js->GetFeature(i);
                //(while editing, the features of the working set are drawn from it)
                if(f == nullptr || (m_Editing && m_Base.count(f->GetSourceID()))) continue;
                int idx = os->AddFeature(f->Copy());
                for(int a = 0; a < js->GetNumberOfAttributes() && a < os->GetNumberOfAttributes(); a++) os->SetFeatureAttribute(idx,a,AttributeText(js->GetAttributeList(a),i));
            }
            m_Overlay->GetAndCalcBoundingBox();
            m_OverlayBuilt = m_OverlaySerial;
        }
        version = m_OverlayBuilt;
        return m_Overlay.get();
    }

    // --- attributes ---

    // the range of a numeric attribute (false: not known yet, it is computed in the background)
    bool AttributeRange(const std::string & field, double & mn, double & mx)
    {
        {
            std::lock_guard<std::mutex> l(m_Mutex);
            auto it = m_Ranges.find(field);
            if(it != m_Ranges.end()) { mn = it->second.first; mx = it->second.second; return true; }
            if(m_RangeAsked.count(field)) return false;
            m_RangeAsked.insert(field);
        }
        std::shared_ptr<Source> s = GetSource();
        if(!s) return false;
        m_RangeJob.Post([this,s,field]()
        {
            double a = 0.0, b = 1.0;
            if(!s->Range(field,a,b)) { a = 0.0; b = 1.0; }
            std::lock_guard<std::mutex> l(m_Mutex);
            m_Ranges[field] = {a,b};
        });
        return false;
    }

private:
    ShapeFile * EmptyShapesLocked() const
    {
        ShapeFile * sf = new ShapeFile();
        sf->AddLayer(m_Src? m_Src->NewLayer() : new ShapeLayer());
        if(m_Src) sf->SetProjection(GeoProjection::FromString(m_Src->GetInfo().wkt));
        return sf;
    }
};

// a large layer in the data catalog (the catalog keeps this handle; layers and tools share the layer through it)
struct LargeShapes
{
    std::shared_ptr<LargeVector> data;
};

// --- pages of the attribute table ----------------------------------------------------------------------------------------

// the rows of the attribute table of a large layer, read a page at a time in the background (the interface asks for
// rows as it draws them, and shows the ones that are not there yet as empty)
class AttributePager
{
public:
    static constexpr int64_t PAGE = 256;
private:
    std::shared_ptr<Source> m_Src;
    std::string m_Where, m_Order;
    bool m_Desc = false;
    int64_t m_Count = -1;
    uint64_t m_Query = 0;            // changes with the filter and the order: older answers are dropped
    std::mutex m_Mutex;
    std::map<int64_t,PageRows> m_Pages;
    std::set<int64_t> m_Asked;
    std::deque<std::pair<uint64_t,int64_t>> m_Queue;
    std::condition_variable m_Cv;
    std::thread m_Thread;
    bool m_Stop = false;
    std::string m_Error;

public:
    explicit AttributePager(std::shared_ptr<Source> src) : m_Src(std::move(src))
    {
        m_Thread = std::thread([this]()
        {
            for(;;)
            {
                std::pair<uint64_t,int64_t> job;
                std::string where, order;
                bool desc = false;
                bool count = false;
                {
                    std::unique_lock<std::mutex> l(m_Mutex);
                    m_Cv.wait(l,[this]{ return m_Stop || !m_Queue.empty(); });
                    if(m_Stop) return;
                    job = m_Queue.front();
                    m_Queue.pop_front();
                    if(job.first != m_Query) continue;
                    where = m_Where;
                    order = m_Order;
                    desc = m_Desc;
                    count = job.second < 0;
                }
                if(count)
                {
                    int64_t n = m_Src->Count(where);
                    std::lock_guard<std::mutex> l(m_Mutex);
                    if(job.first == m_Query) m_Count = n;
                    continue;
                }
                PageRows rows;
                std::string err;
                bool ok = m_Src->Page(where,order,desc,job.second * PAGE,PAGE,rows,err);
                std::lock_guard<std::mutex> l(m_Mutex);
                if(job.first != m_Query) continue;
                if(ok) m_Pages[job.second] = std::move(rows);
                else m_Error = err;
                //(a few pages are kept; the ones far away are dropped)
                while(m_Pages.size() > 64)
                {
                    auto farthest = std::max_element(m_Pages.begin(),m_Pages.end(),[&](const auto & a, const auto & b)
                    {
                        return std::llabs(a.first - job.second) < std::llabs(b.first - job.second);
                    });
                    m_Asked.erase(farthest->first);
                    m_Pages.erase(farthest);
                }
            }
        });
        SetQuery("","",false);
    }
    ~AttributePager()
    {
        {
            std::lock_guard<std::mutex> l(m_Mutex);
            m_Stop = true;
        }
        m_Cv.notify_all();
        if(m_Thread.joinable()) m_Thread.join();
    }

    const Info & GetInfo() const { return m_Src->GetInfo(); }

    // a filter (text in any attribute) and an order (a field, or empty: the feature id)
    void SetQuery(const std::string & contains, const std::string & order, bool desc)
    {
        std::lock_guard<std::mutex> l(m_Mutex);
        m_Where = m_Src->WhereContains(contains);
        m_Order = order;
        m_Desc = desc;
        m_Query++;
        m_Pages.clear();
        m_Asked.clear();
        m_Queue.clear();
        m_Error.clear();
        m_Count = m_Where.empty()? m_Src->GetInfo().features : -1;
        if(m_Count < 0) m_Queue.push_back({m_Query,-1});
        m_Cv.notify_all();
    }

    // the number of rows (-1: still counting)
    int64_t Count() { std::lock_guard<std::mutex> l(m_Mutex); return m_Count; }
    std::string Error() { std::lock_guard<std::mutex> l(m_Mutex); return m_Error; }

    // a row (false: not read yet; it is asked for)
    bool Row(int64_t r, int64_t & fid, std::vector<std::string> & values)
    {
        int64_t p = r / PAGE;
        std::lock_guard<std::mutex> l(m_Mutex);
        auto it = m_Pages.find(p);
        if(it == m_Pages.end())
        {
            if(!m_Asked.count(p))
            {
                m_Asked.insert(p);
                m_Queue.push_back({m_Query,p});
                m_Cv.notify_all();
            }
            return false;
        }
        size_t i = (size_t)(r - p * PAGE);
        if(i >= it->second.fids.size()) return false;
        fid = it->second.fids[i];
        values = it->second.values[i];
        return true;
    }

    // the rows that were read since the last call need the window drawn again
    bool Busy() { std::lock_guard<std::mutex> l(m_Mutex); return !m_Queue.empty(); }
};

} // namespace fhvec

#endif // FHLARGEVECTOR_H
