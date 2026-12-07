#ifndef FHVECTORSOURCE_H
#define FHVECTORSOURCE_H

/*
 * Vector data that stays on disk. Files up to some megabytes are read into memory whole (ShapeFile), as they always were;
 * a larger file (a GeoPackage of a gigabyte with millions of buildings) is opened as a fhvec::Source and only the parts
 * that are needed are read:
 *  - the features of a region (ReadRegion), of a list of feature ids (ReadFids), of a place (FidsAt), of a filter
 *    (ReadWhere) or a chunk of the file (ReadChunk), each as a small ShapeFile in which every feature keeps its feature id
 *    (Feature::GetSourceID), so changes can be written back to the same feature,
 *  - the values of an attribute for a list of features (Values) and the range of an attribute (Range), for the colors,
 *  - pages of the attribute table (Count, Page), sorted and filtered by the data source itself (SQL),
 *  - changes (Apply): updates, new features and deletions in one transaction where the format has transactions.
 * The data source keeps a few open handles of GDAL (one per thread at a time: GDAL datasets are not thread safe), so the
 * drawing threads, the interface and the tools can read at the same time.
 * Formats with a spatial index (GeoPackage, FlatGeobuf, Shapefile with .qix, (Geo)Parquet, SQLite, file geodatabases,
 * PostGIS) are read directly. Formats that GDAL reads into memory whole on opening (GeoJSON, KML, GML, CSV and the like)
 * are converted once to a GeoPackage in the cache (Convert), and that copy is read; changes can then not be written to
 * the original file, only saved as a new file.
 */

#include <algorithm>
#include <concepts>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <limits>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>
#include "gdal_priv.h"
#include "gdal_utils.h"
#include "ogrsf_frmts.h"
#include "ogr_api.h"
#include "cpl_vsi.h"
#include "cpl_string.h"
#include "shapefile.h"
#include "shapelayer.h"
#include "feature.h"

namespace fhvec
{

// files (with their side files) of more bytes than this are opened from disk; smaller ones are read into memory
constexpr uint64_t LARGE_BYTES = 10ull * 1024ull * 1024ull;

// --- small helpers -----------------------------------------------------------------------------------------------------

// a rectangle in the coordinates of the data (empty when maxx < minx)
struct Box
{
    double minx = 0.0, miny = 0.0, maxx = -1.0, maxy = -1.0;

    Box() = default;
    Box(double x0, double y0, double x1, double y1) : minx(std::min(x0,x1)), miny(std::min(y0,y1)), maxx(std::max(x0,x1)), maxy(std::max(y0,y1)) {}
    bool Valid() const { return maxx >= minx && maxy >= miny && std::isfinite(minx) && std::isfinite(maxx) && std::isfinite(miny) && std::isfinite(maxy); }
    double Width() const { return maxx - minx; }
    double Height() const { return maxy - miny; }
    double CenterX() const { return 0.5 * (minx + maxx); }
    double CenterY() const { return 0.5 * (miny + maxy); }
    bool Intersects(const Box & o) const { return Valid() && o.Valid() && minx <= o.maxx && o.minx <= maxx && miny <= o.maxy && o.miny <= maxy; }
    bool Contains(const Box & o) const { return Valid() && o.Valid() && minx <= o.minx && maxx >= o.maxx && miny <= o.miny && maxy >= o.maxy; }
    void Add(double x, double y)
    {
        if(!Valid()) { minx = maxx = x; miny = maxy = y; return; }
        minx = std::min(minx,x); maxx = std::max(maxx,x);
        miny = std::min(miny,y); maxy = std::max(maxy,y);
    }
    void Add(const Box & o)
    {
        if(!o.Valid()) return;
        Add(o.minx,o.miny);
        Add(o.maxx,o.maxy);
    }
    static Box Of(const OGREnvelope & e) { return Box(e.MinX,e.MinY,e.MaxX,e.MaxY); }
};

// size and time of the last change of a file (with the side files of a shapefile): a cache made from the file is valid
// as long as this does not change
struct FileStamp
{
    uint64_t size = 0;
    int64_t mtime = 0;
    bool operator==(const FileStamp & o) const { return size == o.size && mtime == o.mtime; }
    bool operator!=(const FileStamp & o) const { return !(*this == o); }
};

inline std::string LowerExt(const std::string & path)
{
    size_t d = path.find_last_of('.');
    size_t s = path.find_last_of("/\\");
    if(d == std::string::npos || (s != std::string::npos && d < s)) return "";
    std::string e = path.substr(d + 1);
    std::transform(e.begin(),e.end(),e.begin(),[](unsigned char c){ return (char)(std::tolower(c)); });
    return e;
}

// the files that hold the data (a shapefile: .shp, .dbf and .shx; the rest: the file itself)
inline std::vector<std::string> DataFiles(const std::string & path)
{
    std::vector<std::string> ret{path};
    if(LowerExt(path) == "shp")
    {
        std::string base = path.substr(0,path.size() - 3);
        for(const char * e : {"dbf","shx","DBF","SHX"})
        {
            VSIStatBufL st;
            if(VSIStatL((base + e).c_str(),&st) == 0) ret.push_back(base + e);
        }
    }
    return ret;
}

inline FileStamp StampOf(const std::string & path)
{
    FileStamp s;
    for(const std::string & f : DataFiles(path))
    {
        VSIStatBufL st;
        if(VSIStatL(f.c_str(),&st) == 0)
        {
            s.size += (uint64_t)(st.st_size);
            s.mtime = std::max<int64_t>(s.mtime,(int64_t)(st.st_mtime));
        }
    }
    return s;
}

// the bytes of the data of a file (0 when it is not a local file, such as a database connection)
inline uint64_t DataBytes(const std::string & path)
{
    return StampOf(path).size;
}

// drivers that read a part of a file without reading the whole file (a spatial index, random access by feature id)
inline bool IsStreamableDriver(const std::string & driver)
{
    static const char * ok[] = {"GPKG","ESRI Shapefile","FlatGeobuf","Parquet","Arrow","SQLite","PostgreSQL","OpenFileGDB","FileGDB","MapInfo File","PMTiles"};
    for(const char * d : ok)
    {
        if(driver == d) return true;
    }
    return false;
}

// "name" quoted for SQL (double quotes inside doubled)
inline std::string QuoteId(const std::string & s)
{
    std::string r = "\"";
    for(char c : s) { r += c; if(c == '"') r += '"'; }
    return r + "\"";
}

// 'text' quoted for SQL
inline std::string QuoteText(const std::string & s)
{
    std::string r = "'";
    for(char c : s) { r += c; if(c == '\'') r += '\''; }
    return r + "'";
}

// an attribute value as text, numbers with all their digits (so a value read and written again does not change)
inline std::string AttributeText(AttributeList * al, int i)
{
    if(al == nullptr || i < 0) return "";
    char b[64];
    switch(al->m_type)
    {
        case ATTRIBUTE_TYPE_INT32: return (size_t)(i) < al->m_ListInt32.size()? std::to_string(al->m_ListInt32[(size_t)(i)]) : "";
        case ATTRIBUTE_TYPE_INT64: return (size_t)(i) < al->m_ListInt64.size()? std::to_string(al->m_ListInt64[(size_t)(i)]) : "";
        case ATTRIBUTE_TYPE_FLOAT64:
            if((size_t)(i) >= al->m_ListFloat64.size()) return "";
            std::snprintf(b,sizeof(b),"%.17g",al->m_ListFloat64[(size_t)(i)]);
            return b;
        case ATTRIBUTE_TYPE_BOOL: return (size_t)(i) < al->m_ListBool.size()? (al->m_ListBool[(size_t)(i)]? "1" : "0") : "";
        default: return (size_t)(i) < al->m_ListString.size()? al->m_ListString[(size_t)(i)] : "";
    }
}

// the geometry of a feature for GDAL (several shapes: a collection of them), forced to the type of the layer
// OGRGeometryFactory::forceTo: newer GDAL takes and gives a std::unique_ptr (the variant with raw pointers is deprecated
// there), older GDAL has only the raw pointers. The one this GDAL has is chosen when the template is compiled.
template<typename Factory = OGRGeometryFactory>
inline std::unique_ptr<OGRGeometry> ForceGeometryTo(std::unique_ptr<OGRGeometry> g, OGRwkbGeometryType type)
{
    if constexpr(requires(std::unique_ptr<OGRGeometry> p) { { Factory::forceTo(std::move(p),OGRwkbGeometryType{}) } -> std::convertible_to<std::unique_ptr<OGRGeometry>>; })
    {
        return Factory::forceTo(std::move(g),type);
    }else
    {
        return std::unique_ptr<OGRGeometry>(Factory::forceTo(g.release(),type));
    }
}

inline std::unique_ptr<OGRGeometry> GeometryOf(Feature * f, OGRwkbGeometryType layer_type)
{
    if(f == nullptr || f->GetShapeCount() == 0) return nullptr;
    std::unique_ptr<OGRGeometry> g;
    if(f->GetShapeCount() == 1)
    {
        g.reset(ToGDALShape(f->GetShape(0)));
    }else
    {
        auto c = std::make_unique<OGRGeometryCollection>();
        for(int i = 0; i < f->GetShapeCount(); i++)
        {
            if(OGRGeometry * p = ToGDALShape(f->GetShape(i))) c->addGeometryDirectly(p);
        }
        g = std::move(c);
    }
    if(!g) return nullptr;
    OGRwkbGeometryType flat = wkbFlatten(layer_type);
    if(flat != wkbUnknown && flat != wkbNone && wkbFlatten(g->getGeometryType()) != flat)
    {
        //(a polygon into a layer of multipolygons and the like; forceTo takes the geometry and gives another)
        g = ForceGeometryTo(std::move(g),layer_type);
    }
    return g;
}

// --- the data source -----------------------------------------------------------------------------------------------------

struct Field
{
    std::string name;
    OGRFieldType type = OFTString;
    bool numeric = false;
};

struct Info
{
    std::string path;              // the file that is read (for a converted file: the copy in the cache)
    std::string original;          // the file that was opened
    std::string driver;
    std::string layer;
    std::string fid_column;        // the name of the feature id ("fid" in a GeoPackage, empty when the format has none)
    std::vector<Field> fields;
    Box extent;
    std::string wkt;               // the coordinate system
    OGRwkbGeometryType geometry = wkbUnknown;
    int64_t features = 0;
    bool converted = false;        // read from a copy in the cache (the original can not be read in parts)
};

// a page of the attribute table
struct PageRows
{
    std::vector<int64_t> fids;
    std::vector<std::vector<std::string>> values;   // per row, in the order of Info().fields
};

// a change to write: a new feature (fid < 0), or an update of an existing one
struct EditFeature
{
    int64_t fid = -1;
    std::unique_ptr<OGRGeometry> geometry;      // set: the new geometry
    bool set_geometry = false;
    std::vector<std::pair<std::string,std::string>> fields;   // the fields that changed (name, value as text)
};

struct EditBatch
{
    std::vector<EditFeature> inserts;
    std::vector<EditFeature> updates;
    std::vector<int64_t> deletes;
    bool Empty() const { return inserts.empty() && updates.empty() && deletes.empty(); }
};

class Source
{
    struct Handle
    {
        GDALDataset * ds = nullptr;
        OGRLayer * layer = nullptr;
        int generation = 0;
    };

    Info m_Info;
    int m_LayerIndex = 0;
    mutable std::mutex m_Mutex;
    mutable std::vector<Handle> m_Free;
    mutable std::atomic<int> m_Generation{0};
    bool m_CanUpdate = false;

    // a handle of GDAL for the duration of a read, back to the pool after (closed when the data changed meanwhile)
    class Lease
    {
        const Source * m_Src = nullptr;
        Handle m_H;
    public:
        Lease(const Source * s, Handle h) : m_Src(s), m_H(h) {}
        Lease(const Lease &) = delete;
        Lease & operator=(const Lease &) = delete;
        ~Lease() { if(m_Src) m_Src->Release(m_H); }
        OGRLayer * Layer() const { return m_H.layer; }
        GDALDataset * Dataset() const { return m_H.ds; }
        bool Ok() const { return m_H.ds != nullptr && m_H.layer != nullptr; }
    };

    Handle OpenHandle(bool update) const
    {
        Handle h;
        unsigned int flags = GDAL_OF_VECTOR | (update? GDAL_OF_UPDATE : GDAL_OF_READONLY);
        h.ds = GDALDataset::Open(m_Info.path.c_str(),flags);
        if(h.ds != nullptr)
        {
            h.layer = m_Info.layer.empty()? h.ds->GetLayer(m_LayerIndex) : h.ds->GetLayerByName(m_Info.layer.c_str());
            if(h.layer == nullptr)
            {
                GDALClose(h.ds);
                h.ds = nullptr;
            }
        }
        h.generation = m_Generation.load();
        return h;
    }

    void Release(Handle h) const
    {
        if(h.ds == nullptr) return;
        if(h.layer != nullptr)
        {
            h.layer->SetSpatialFilter(nullptr);
            h.layer->SetAttributeFilter(nullptr);
            h.layer->SetIgnoredFields(nullptr);
        }
        std::lock_guard<std::mutex> lock(m_Mutex);
        if(h.generation != m_Generation.load() || m_Free.size() >= 8)
        {
            GDALClose(h.ds);
            return;
        }
        m_Free.push_back(h);
    }

    std::unique_ptr<Lease> Acquire() const
    {
        Handle h;
        {
            std::lock_guard<std::mutex> lock(m_Mutex);
            while(!m_Free.empty())
            {
                h = m_Free.back();
                m_Free.pop_back();
                if(h.generation == m_Generation.load()) break;
                GDALClose(h.ds);
                h = Handle();
            }
        }
        if(h.ds == nullptr) h = OpenHandle(false);
        return std::make_unique<Lease>(this,h);
    }

    // the SQL dialect of the data source itself where it has one (SQLite for GeoPackages), else that of OGR
    const char * Dialect() const
    {
        if(m_Info.driver == "GPKG" || m_Info.driver == "SQLite") return "SQLITE";
        if(m_Info.driver == "PostgreSQL") return nullptr;
        return "OGRSQL";
    }

    // the features of a layer (with its filters set) as a ShapeFile; every feature keeps its id
    std::unique_ptr<ShapeFile> Collect(OGRLayer * layer, size_t max_features, bool & complete, const std::function<bool()> & cancel = {}) const
    {
        auto sf = std::make_unique<ShapeFile>();
        ShapeLayer * sl = NewLayer();
        sf->AddLayer(sl);
        sf->SetProjection(GeoProjection::FromString(m_Info.wkt));
        complete = true;
        layer->ResetReading();
        size_t n = 0;
        for(OGRFeatureUniquePtr f(layer->GetNextFeature()); f; f.reset(layer->GetNextFeature()))
        {
            if(n >= max_features || (cancel && cancel()))
            {
                complete = false;
                break;
            }
            if(AddFeature(sl,*f)) n++;
        }
        return sf;
    }

public:
    // opens a layer of a file (layer: its name, or empty for the layer with the index)
    static std::shared_ptr<Source> Open(const std::string & path, const std::string & layer, int layer_index, std::string & err, const std::string & original = "")
    {
        auto s = std::shared_ptr<Source>(new Source());
        s->m_Info.path = path;
        s->m_Info.original = original.empty()? path : original;
        s->m_Info.converted = !original.empty() && original != path;
        s->m_Info.layer = layer;
        s->m_LayerIndex = layer_index;
        Handle h = s->OpenHandle(false);
        if(h.ds == nullptr)
        {
            err = "Could not open the vector data: " + path + (CPLGetLastErrorMsg()[0] != 0? std::string(" (") + CPLGetLastErrorMsg() + ")" : std::string());
            return nullptr;
        }
        Info & in = s->m_Info;
        in.driver = h.ds->GetDriver() != nullptr? h.ds->GetDriver()->GetDescription() : "";
        in.layer = h.layer->GetName();
        in.fid_column = h.layer->GetFIDColumn() != nullptr? h.layer->GetFIDColumn() : "";
        in.geometry = h.layer->GetGeomType();
        OGRFeatureDefn * defn = h.layer->GetLayerDefn();
        for(int i = 0; i < defn->GetFieldCount(); i++)
        {
            OGRFieldDefn * fd = defn->GetFieldDefn(i);
            Field f;
            f.name = fd->GetNameRef();
            f.type = fd->GetType();
            f.numeric = f.type == OFTInteger || f.type == OFTInteger64 || f.type == OFTReal;
            in.fields.push_back(f);
        }
        OGREnvelope env;
        if(h.layer->GetExtent(&env,TRUE) == OGRERR_NONE) in.extent = Box::Of(env);
        in.features = h.layer->GetFeatureCount(TRUE);
        if(const OGRSpatialReference * sr = h.layer->GetSpatialRef())
        {
            char * wkt = nullptr;
            if(sr->exportToWkt(&wkt) == OGRERR_NONE && wkt != nullptr) in.wkt = wkt;
            CPLFree(wkt);
        }
        //(changes go back into the file: a format that updates features in place, and the file is not a copy; whether the
        //file can be written is known when it is opened for writing)
        static const char * updatable[] = {"GPKG","ESRI Shapefile","SQLite","PostgreSQL","OpenFileGDB","MapInfo File"};
        s->m_CanUpdate = false;
        for(const char * d : updatable) s->m_CanUpdate = s->m_CanUpdate || (!in.converted && in.driver == d);
        s->Release(h);
        return s;
    }

    ~Source()
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        for(Handle & h : m_Free) GDALClose(h.ds);
        m_Free.clear();
    }

    const Info & GetInfo() const { return m_Info; }
    bool CanUpdate() const { return m_CanUpdate; }

    // whether a region is read without reading the whole file (a spatial index)
    bool HasFastSpatialFilter() const
    {
        auto l = Acquire();
        return l->Ok() && l->Layer()->TestCapability(OLCFastSpatialFilter);
    }

    // a layer with the attributes of the data (types as LoadVector makes them)
    ShapeLayer * NewLayer() const
    {
        ShapeLayer * sl = new ShapeLayer();
        for(const Field & f : m_Info.fields)
        {
            int t = ATTRIBUTE_TYPE_STRING;
            if(f.type == OFTInteger) t = ATTRIBUTE_TYPE_INT32;
            else if(f.type == OFTInteger64) t = ATTRIBUTE_TYPE_INT64;
            else if(f.type == OFTReal) t = ATTRIBUTE_TYPE_FLOAT64;
            sl->AddAttribute(f.name,t);
        }
        return sl;
    }

    // a feature of GDAL into a layer made by NewLayer (false: no geometry that can be drawn)
    bool AddFeature(ShapeLayer * sl, OGRFeature & of) const
    {
        Feature * f = FromGDALFeature(&of);
        if(f == nullptr) return false;
        if(f->GetShapeCount() == 0)
        {
            f->Destroy();
            delete f;
            return false;
        }
        f->SetSourceID(of.GetFID());
        int idx = sl->AddFeature(f);
        for(int a = 0; a < (int)(m_Info.fields.size()) && a < of.GetFieldCount(); a++)
        {
            if(!of.IsFieldSetAndNotNull(a)) continue;
            AttributeList * al = sl->GetAttributeList(a);
            switch(al->m_type)
            {
                case ATTRIBUTE_TYPE_INT32: al->m_ListInt32[(size_t)(idx)] = of.GetFieldAsInteger(a); break;
                case ATTRIBUTE_TYPE_INT64: al->m_ListInt64[(size_t)(idx)] = of.GetFieldAsInteger64(a); break;
                case ATTRIBUTE_TYPE_FLOAT64: al->m_ListFloat64[(size_t)(idx)] = of.GetFieldAsDouble(a); break;
                default: al->m_ListString[(size_t)(idx)] = of.GetFieldAsString(a); break;
            }
        }
        return true;
    }

    // the features whose bounding box touches a region (at most max_features; complete: all of them)
    std::unique_ptr<ShapeFile> ReadRegion(const Box & b, size_t max_features, bool & complete, const std::function<bool()> & cancel = {}) const
    {
        auto l = Acquire();
        if(!l->Ok()) { complete = false; return nullptr; }
        l->Layer()->SetSpatialFilterRect(b.minx,b.miny,b.maxx,b.maxy);
        return Collect(l->Layer(),max_features,complete,cancel);
    }

    // the features with these ids (those that exist)
    std::unique_ptr<ShapeFile> ReadFids(const std::vector<int64_t> & fids) const
    {
        auto l = Acquire();
        auto sf = std::make_unique<ShapeFile>();
        ShapeLayer * sl = NewLayer();
        sf->AddLayer(sl);
        sf->SetProjection(GeoProjection::FromString(m_Info.wkt));
        if(!l->Ok()) return sf;
        for(int64_t fid : fids)
        {
            OGRFeatureUniquePtr f(l->Layer()->GetFeature(fid));
            if(f) AddFeature(sl,*f);
        }
        return sf;
    }

    // count features from the start of the file (in the order of the file; start: the number of features to skip)
    std::unique_ptr<ShapeFile> ReadChunk(int64_t start, int64_t count) const
    {
        auto l = Acquire();
        if(!l->Ok()) return nullptr;
        l->Layer()->ResetReading();
        if(start > 0 && l->Layer()->SetNextByIndex(start) != OGRERR_NONE)
        {
            //(formats without random access: skip the features one by one)
            l->Layer()->ResetReading();
            for(int64_t i = 0; i < start; i++)
            {
                OGRFeatureUniquePtr f(l->Layer()->GetNextFeature());
                if(!f) break;
            }
        }
        auto sf = std::make_unique<ShapeFile>();
        ShapeLayer * sl = NewLayer();
        sf->AddLayer(sl);
        sf->SetProjection(GeoProjection::FromString(m_Info.wkt));
        for(int64_t i = 0; i < count; i++)
        {
            OGRFeatureUniquePtr f(l->Layer()->GetNextFeature());
            if(!f) break;
            AddFeature(sl,*f);
        }
        return sf;
    }

    // the features that match an attribute filter (an SQL WHERE clause, such as "height > 10")
    std::unique_ptr<ShapeFile> ReadWhere(const std::string & where, size_t max_features, bool & complete, std::string & err) const
    {
        auto l = Acquire();
        if(!l->Ok()) { complete = false; return nullptr; }
        if(!where.empty() && l->Layer()->SetAttributeFilter(where.c_str()) != OGRERR_NONE)
        {
            err = std::string("The filter is not valid: ") + CPLGetLastErrorMsg();
            complete = false;
            return nullptr;
        }
        return Collect(l->Layer(),max_features,complete);
    }

    // every feature (or those of a region and a filter) in turn, without keeping them; fn returns false to stop
    bool ForEach(const Box * region, const std::string & where, const std::function<bool(OGRFeature &)> & fn, bool skip_geometry = false) const
    {
        auto l = Acquire();
        if(!l->Ok()) return false;
        OGRLayer * layer = l->Layer();
        if(region != nullptr) layer->SetSpatialFilterRect(region->minx,region->miny,region->maxx,region->maxy);
        if(!where.empty() && layer->SetAttributeFilter(where.c_str()) != OGRERR_NONE) return false;
        if(skip_geometry)
        {
            const char * ign[] = {"OGR_GEOMETRY",nullptr};
            layer->SetIgnoredFields(ign);
        }
        layer->ResetReading();
        for(OGRFeatureUniquePtr f(layer->GetNextFeature()); f; f.reset(layer->GetNextFeature()))
        {
            if(!fn(*f)) break;
        }
        return true;
    }

    // the features with these ids in turn (as GDAL features, with their geometry); fn returns false to stop
    void ForFids(const std::vector<int64_t> & fids, const std::function<bool(OGRFeature &)> & fn) const
    {
        auto l = Acquire();
        if(!l->Ok()) return;
        for(int64_t fid : fids)
        {
            OGRFeatureUniquePtr f(l->Layer()->GetFeature(fid));
            if(f && !fn(*f)) break;
        }
    }

    // the ids of the features at a place (within tol of their shapes), nearest first is not guaranteed
    std::vector<int64_t> FidsAt(double x, double y, double tol, size_t max_features) const
    {
        std::vector<int64_t> ret;
        auto l = Acquire();
        if(!l->Ok()) return ret;
        l->Layer()->SetSpatialFilterRect(x - tol,y - tol,x + tol,y + tol);
        l->Layer()->ResetReading();
        LSMVector2 p((float)(x),(float)(y));
        for(OGRFeatureUniquePtr f(l->Layer()->GetNextFeature()); f && ret.size() < max_features; f.reset(l->Layer()->GetNextFeature()))
        {
            std::unique_ptr<Feature> lf(FromGDALFeature(f.get()));
            if(!lf) continue;
            bool hit = false;
            for(int i = 0; i < lf->GetShapeCount() && !hit; i++)
            {
                LSMShape * s = lf->GetShape(i);
                hit = s != nullptr && s->Contains(p,tol);
            }
            lf->Destroy();
            if(hit) ret.push_back(f->GetFID());
        }
        return ret;
    }

    int FieldIndex(const std::string & name) const
    {
        for(size_t i = 0; i < m_Info.fields.size(); i++)
        {
            if(m_Info.fields[i].name == name) return (int)(i);
        }
        return -1;
    }

    // the values of a numeric attribute for features (NaN where there is no value)
    bool Values(const std::string & field, const std::vector<int64_t> & fids, std::vector<float> & out) const
    {
        out.assign(fids.size(),std::numeric_limits<float>::quiet_NaN());
        int fi = FieldIndex(field);
        if(fi < 0) return false;
        auto l = Acquire();
        if(!l->Ok()) return false;
        //(only the field is read: the geometry and the other fields are skipped)
        std::vector<std::string> ign{"OGR_GEOMETRY"};
        for(const Field & f : m_Info.fields)
        {
            if(f.name != field) ign.push_back(f.name);
        }
        std::vector<const char *> ignp;
        for(const std::string & s : ign) ignp.push_back(s.c_str());
        ignp.push_back(nullptr);
        l->Layer()->SetIgnoredFields(ignp.data());
        int idx = l->Layer()->GetLayerDefn()->GetFieldIndex(field.c_str());
        for(size_t i = 0; i < fids.size(); i++)
        {
            if(fids[i] < 0) continue;
            OGRFeatureUniquePtr f(l->Layer()->GetFeature(fids[i]));
            if(f && idx >= 0 && f->IsFieldSetAndNotNull(idx)) out[i] = (float)(f->GetFieldAsDouble(idx));
        }
        return true;
    }

    // the smallest and largest value of a numeric attribute (the source computes it, with an index where it has one)
    bool Range(const std::string & field, double & mn, double & mx) const
    {
        if(FieldIndex(field) < 0) return false;
        auto l = Acquire();
        if(!l->Ok()) return false;
        std::string sql = "SELECT MIN(" + QuoteId(field) + "), MAX(" + QuoteId(field) + ") FROM " + QuoteId(m_Info.layer);
        OGRLayer * r = l->Dataset()->ExecuteSQL(sql.c_str(),nullptr,Dialect());
        bool ok = false;
        if(r != nullptr)
        {
            OGRFeatureUniquePtr f(r->GetNextFeature());
            if(f && f->GetFieldCount() >= 2 && f->IsFieldSetAndNotNull(0) && f->IsFieldSetAndNotNull(1))
            {
                mn = f->GetFieldAsDouble(0);
                mx = f->GetFieldAsDouble(1);
                ok = std::isfinite(mn) && std::isfinite(mx);
            }
            l->Dataset()->ReleaseResultSet(r);
        }
        return ok;
    }

    // a filter (SQL WHERE) for the rows that contain a text in any attribute (empty text: no filter)
    std::string WhereContains(const std::string & text) const
    {
        if(text.empty() || m_Info.fields.empty()) return "";
        bool sqlite = Dialect() != nullptr && std::string(Dialect()) == "SQLITE";
        std::string like = QuoteText("%" + text + "%");
        std::string w;
        for(const Field & f : m_Info.fields)
        {
            if(!w.empty()) w += " OR ";
            if(f.type == OFTString) w += QuoteId(f.name) + " LIKE " + like;
            else w += "CAST(" + QuoteId(f.name) + (sqlite? " AS TEXT)" : " AS CHARACTER)") + " LIKE " + like;
        }
        return w;
    }

    // the number of rows that match a filter
    int64_t Count(const std::string & where) const
    {
        if(where.empty()) return m_Info.features;
        auto l = Acquire();
        if(!l->Ok()) return 0;
        std::string sql = "SELECT COUNT(*) FROM " + QuoteId(m_Info.layer) + " WHERE " + where;
        OGRLayer * r = l->Dataset()->ExecuteSQL(sql.c_str(),nullptr,Dialect());
        int64_t n = 0;
        if(r != nullptr)
        {
            OGRFeatureUniquePtr f(r->GetNextFeature());
            if(f && f->GetFieldCount() > 0) n = f->GetFieldAsInteger64(0);
            l->Dataset()->ReleaseResultSet(r);
        }
        return n;
    }

    // a page of the attribute table: rows offset to offset + count of those that match where, sorted by a field
    bool Page(const std::string & where, const std::string & order_field, bool descending, int64_t offset, int64_t count, PageRows & out, std::string & err) const
    {
        out = PageRows();
        auto l = Acquire();
        if(!l->Ok()) { err = "The data can not be read"; return false; }
        std::string fidcol = m_Info.fid_column.empty()? std::string("FID") : QuoteId(m_Info.fid_column);
        //(the id first under its own name, so it is there whatever the dialect does with the id column)
        std::string sql = "SELECT " + fidcol + " AS fh_row_id";
        for(const Field & f : m_Info.fields) sql += ", " + QuoteId(f.name);
        sql += " FROM " + QuoteId(m_Info.layer);
        if(!where.empty()) sql += " WHERE " + where;
        sql += " ORDER BY " + (order_field.empty()? fidcol : QuoteId(order_field)) + (descending? " DESC" : " ASC");
        sql += " LIMIT " + std::to_string(std::max<int64_t>(0,count)) + " OFFSET " + std::to_string(std::max<int64_t>(0,offset));
        OGRLayer * r = l->Dataset()->ExecuteSQL(sql.c_str(),nullptr,Dialect());
        if(r == nullptr)
        {
            err = std::string("The table could not be read: ") + CPLGetLastErrorMsg();
            return false;
        }
        //(the columns by name: a dialect may take the id column as the id of the result instead of a field)
        OGRFeatureDefn * rd = r->GetLayerDefn();
        int idcol = rd->GetFieldIndex("fh_row_id");
        std::vector<int> cols;
        for(const Field & f : m_Info.fields) cols.push_back(rd->GetFieldIndex(f.name.c_str()));
        for(OGRFeatureUniquePtr f(r->GetNextFeature()); f; f.reset(r->GetNextFeature()))
        {
            out.fids.push_back(idcol >= 0 && f->IsFieldSetAndNotNull(idcol)? f->GetFieldAsInteger64(idcol) : f->GetFID());
            std::vector<std::string> row;
            row.reserve(cols.size());
            for(int c : cols) row.push_back(c >= 0 && f->IsFieldSetAndNotNull(c)? std::string(f->GetFieldAsString(c)) : std::string());
            out.values.push_back(std::move(row));
        }
        l->Dataset()->ReleaseResultSet(r);
        return true;
    }

    // writes changes (one transaction where the format has them); new_fids: the ids of the inserted features, in order
    bool Apply(EditBatch & batch, std::vector<int64_t> & new_fids, std::string & err)
    {
        new_fids.clear();
        if(!m_CanUpdate)
        {
            err = m_Info.converted? "The data is read from a copy (the format can not be read in parts); save the changes as a new file"
                                  : "The format of this file can not be changed in place; save the changes as a new file";
            return false;
        }
        if(batch.Empty()) return true;
        //(the handles that read keep a view of the file from before: they are closed when they come back)
        {
            std::lock_guard<std::mutex> lock(m_Mutex);
            for(Handle & h : m_Free) GDALClose(h.ds);
            m_Free.clear();
        }
        Handle h = OpenHandle(true);
        if(h.ds == nullptr)
        {
            err = "The file can not be opened for writing (is it open in another program, or read-only?)";
            return false;
        }
        OGRLayer * layer = h.layer;
        OGRFeatureDefn * defn = layer->GetLayerDefn();
        bool tr = h.ds->TestCapability(ODsCTransactions) && h.ds->StartTransaction() == OGRERR_NONE;
        bool ok = true;
        auto set_fields = [&](OGRFeature & of, const EditFeature & e)
        {
            for(const auto & kv : e.fields)
            {
                int i = defn->GetFieldIndex(kv.first.c_str());
                if(i >= 0) of.SetField(i,kv.second.c_str());
            }
            if(e.set_geometry) of.SetGeometry(e.geometry.get());
        };
        for(EditFeature & e : batch.updates)
        {
            OGRFeatureUniquePtr of(layer->GetFeature(e.fid));
            if(!of) { err = "Feature " + std::to_string(e.fid) + " is not in the file any more"; ok = false; break; }
            set_fields(*of,e);
            if(layer->SetFeature(of.get()) != OGRERR_NONE) { err = std::string("Feature ") + std::to_string(e.fid) + ": " + CPLGetLastErrorMsg(); ok = false; break; }
        }
        for(size_t i = 0; ok && i < batch.inserts.size(); i++)
        {
            OGRFeatureUniquePtr of(OGRFeature::CreateFeature(defn));
            set_fields(*of,batch.inserts[i]);
            if(layer->CreateFeature(of.get()) != OGRERR_NONE) { err = std::string("A new feature: ") + CPLGetLastErrorMsg(); ok = false; break; }
            new_fids.push_back(of->GetFID());
        }
        for(size_t i = 0; ok && i < batch.deletes.size(); i++)
        {
            if(layer->DeleteFeature(batch.deletes[i]) != OGRERR_NONE) { err = std::string("Deleting feature ") + std::to_string(batch.deletes[i]) + ": " + CPLGetLastErrorMsg(); ok = false; }
        }
        if(tr)
        {
            if(ok) ok = h.ds->CommitTransaction() == OGRERR_NONE;
            else h.ds->RollbackTransaction();
            if(!ok && err.empty()) err = std::string("The changes could not be written: ") + CPLGetLastErrorMsg();
        }else if(!ok)
        {
            err += " (this format has no transactions: the changes before this one are written)";
        }
        layer->SyncToDisk();
        GDALClose(h.ds);
        m_Generation++;
        //(the extent and the count after the change)
        Handle r = OpenHandle(false);
        if(r.ds != nullptr)
        {
            OGREnvelope env;
            if(r.layer->GetExtent(&env,TRUE) == OGRERR_NONE) m_Info.extent = Box::Of(env);
            m_Info.features = r.layer->GetFeatureCount(TRUE);
            Release(r);
        }
        if(!ok) new_fids.clear();
        return ok;
    }

    // a copy of all features to another file (driver empty: from the extension); progress 0 to 1, false to stop
    bool CopyTo(const std::string & target, const std::string & driver, const std::function<bool(double)> & progress, std::string & err) const
    {
        return Translate(m_Info.path,m_Info.layer,target,driver.empty()? DriverFor(target) : driver,progress,err);
    }

    static std::string DriverFor(const std::string & path)
    {
        std::string e = LowerExt(path);
        if(e == "shp") return "ESRI Shapefile";
        if(e == "fgb") return "FlatGeobuf";
        if(e == "geojson" || e == "json") return "GeoJSON";
        if(e == "parquet") return "Parquet";
        if(e == "kml") return "KML";
        if(e == "csv") return "CSV";
        if(e == "sqlite") return "SQLite";
        return "GPKG";
    }

    // GDALVectorTranslate of one layer (with a spatial index in the target)
    // (preserve_fid: the features keep their ids, for a copy that stands in for the original)
    static bool Translate(const std::string & src, const std::string & layer, const std::string & target, const std::string & driver, const std::function<bool(double)> & progress, std::string & err, bool preserve_fid = false)
    {
        GDALDatasetH in = GDALOpenEx(src.c_str(),GDAL_OF_VECTOR | GDAL_OF_READONLY,nullptr,nullptr,nullptr);
        if(in == nullptr) { err = "Could not open " + src; return false; }
        CPLStringList args;
        args.AddString("-f");
        args.AddString(driver.c_str());
        args.AddString("-overwrite");
        if(preserve_fid) args.AddString("-preserve_fid");
        if(driver == "GPKG")
        {
            args.AddString("-lco");
            args.AddString("SPATIAL_INDEX=YES");
            args.AddString("-gt");
            args.AddString("65536");
        }
        if(!layer.empty()) args.AddString(layer.c_str());
        GDALVectorTranslateOptions * o = GDALVectorTranslateOptionsNew(args.List(),nullptr);
        struct P { const std::function<bool(double)> * f; };
        P p{&progress};
        if(progress)
        {
            GDALVectorTranslateOptionsSetProgress(o,[](double c, const char *, void * d) -> int {
                P * pp = (P *)(d);
                return (*pp->f)(c)? TRUE : FALSE;
            },&p);
        }
        VSIUnlink(target.c_str());
        int usage = 0;
        GDALDatasetH out = GDALVectorTranslate(target.c_str(),nullptr,1,&in,o,&usage);
        GDALVectorTranslateOptionsFree(o);
        GDALClose(in);
        if(out == nullptr || usage != 0)
        {
            err = std::string("Could not write ") + target + ": " + CPLGetLastErrorMsg();
            if(out != nullptr) GDALClose(out);
            VSIUnlink(target.c_str());
            return false;
        }
        GDALClose(out);
        return true;
    }

private:
    Source() = default;
};

} // namespace fhvec

#endif // FHVECTORSOURCE_H
