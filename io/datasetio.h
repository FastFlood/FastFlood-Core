#ifndef DATASETIO_H
#define DATASETIO_H

/*
 * Data types of the data catalog (see datacatalog.h): loading, saving and describing maps (rasters), shapes (vector
 * layers), tables and text, and saving and loading the whole catalog as a project.
 *
 * The file formats of rasters and vector layers are the drivers of GDAL that are available at run time (every driver that
 * can create files can be saved to, every driver can be read from), so the formats follow the GDAL build.
 * RegisterDefaultDataTypes registers the types, call it once after GDAL has been initialized.
 */

#include <string>
#include <vector>
#include <fstream>
#include <sstream>
#include <filesystem>
#include "../common/registry/datacatalog.h"
#include "../geospatial/map/map.h"
#include "../geospatial/shape/shapefile.h"
#include "../util/table.h"
#include "iogdal.h"
#include "iogdalshape.h"
#include "../geospatial/shape/fhlargevector.h"
#include "json/json.hpp"

// a text dataset (scripts, logs, json, csv kept as text)
struct TextData
{
    std::string text;
};

template<> struct DataTypeDefaultName<GeoMapf> { static const char * Name() { return "Map"; } static DataKind Kind() { return DataKind::Raster; } };
template<> struct DataTypeDefaultName<ShapeFile> { static const char * Name() { return "Shapes"; } static DataKind Kind() { return DataKind::Vector; } };
template<> struct DataTypeDefaultName<fhvec::LargeShapes> { static const char * Name() { return "LargeShapes"; } static DataKind Kind() { return DataKind::Vector; } };
template<> struct DataTypeDefaultName<Table> { static const char * Name() { return "Table"; } static DataKind Kind() { return DataKind::Table; } };
template<> struct DataTypeDefaultName<TextData> { static const char * Name() { return "Text"; } static DataKind Kind() { return DataKind::Text; } };

// --- GDAL formats ------------------------------------------------------------------------------------------------------

// the formats of the GDAL drivers for rasters (raster = true) or vector layers, every driver that can be read
inline std::vector<DataFormat> GetGDALFormats(bool raster)
{
    std::vector<DataFormat> ret;
    if(GDALGetDriverCount() == 0)
    {
        GDALAllRegister();
    }
    for(int i = 0; i < GDALGetDriverCount(); i++)
    {
        GDALDriverH d = GDALGetDriver(i);
        if(d == nullptr)
        {
            continue;
        }
        CSLConstList md = GDALGetMetadata(d,nullptr);
        if(CSLFetchBoolean(md,raster? GDAL_DCAP_RASTER : GDAL_DCAP_VECTOR,FALSE) == FALSE)
        {
            continue;
        }
        DataFormat f;
        f.driver = GDALGetDriverShortName(d);
        const char * ln = GDALGetDriverLongName(d);
        f.name = ln != nullptr? ln : f.driver;
        const char * ext = CSLFetchNameValue(md,GDAL_DMD_EXTENSION);
        f.extension = ext != nullptr? ext : "";
        f.can_read = true;
        f.can_write = CSLFetchBoolean(md,GDAL_DCAP_CREATE,FALSE) != FALSE || CSLFetchBoolean(md,GDAL_DCAP_CREATECOPY,FALSE) != FALSE;
        ret.push_back(f);
    }
    if(raster)
    {
        //cloud optimized geotiff is written by the model code itself
        bool has_cog = false;
        for(const DataFormat & f : ret)
        {
            has_cog = has_cog || f.driver == "COG";
        }
        if(!has_cog)
        {
            ret.push_back(DataFormat{"COG","Cloud Optimized GeoTIFF","tif",true,true});
        }
    }
    return ret;
}

inline std::string DataFileExtension(const std::string & path)
{
    std::string ext = std::filesystem::path(path).extension().string();
    if(!ext.empty() && ext[0] == '.')
    {
        ext = ext.substr(1);
    }
    std::transform(ext.begin(),ext.end(),ext.begin(),[](unsigned char c){ return (char)(std::tolower(c)); });
    return ext;
}

// the GDAL driver for a file name, from its extension (def when none fits)
inline std::string GDALDriverForPath(const std::string & path, bool raster, const std::string & def)
{
    std::string ext = DataFileExtension(path);
    if(ext.empty())
    {
        return def;
    }
    if(raster && (ext == "tif" || ext == "tiff"))
    {
        return "GTiff";
    }
    if(!raster && ext == "shp")
    {
        return "ESRI Shapefile";
    }
    for(const DataFormat & f : GetGDALFormats(raster))
    {
        if(f.can_write && f.extension == ext)
        {
            return f.driver;
        }
    }
    return def;
}

inline bool GDALCanOpen(const std::string & path, bool raster)
{
    if(GDALGetDriverCount() == 0)
    {
        GDALAllRegister();
    }
    CPLPushErrorHandler(CPLQuietErrorHandler);
    GDALDatasetH ds = GDALOpenEx(path.c_str(),(raster? GDAL_OF_RASTER : GDAL_OF_VECTOR) | GDAL_OF_READONLY,nullptr,nullptr,nullptr);
    CPLPopErrorHandler();
    if(ds == nullptr)
    {
        return false;
    }
    GDALClose(ds);
    return true;
}

// --- descriptions ------------------------------------------------------------------------------------------------------

inline std::string DescribeMap(GeoMapf * m)
{
    if(m == nullptr)
    {
        return "";
    }
    double vmin = 1e300, vmax = -1e300, sum = 0.0;
    size_t n = 0, nmv = 0;
    for(int r = 0; r < m->nrRows(); r++)
    {
        for(int c = 0; c < m->nrCols(); c++)
        {
            float v = m->data[r][c];
            if(pcr::isMV(v) || !std::isfinite(v))
            {
                nmv++;
                continue;
            }
            vmin = std::min(vmin,(double)(v));
            vmax = std::max(vmax,(double)(v));
            sum += v;
            n++;
        }
    }
    std::ostringstream o;
    o << m->nrCols() << " x " << m->nrRows() << " cells, cell size " << m->cellSizeX();
    o << "\nextent " << m->west() << ", " << (m->north() + m->cellSizeY() * m->nrRows()) << " to " << (m->west() + m->cellSizeX() * m->nrCols()) << ", " << m->north();
    if(n > 0)
    {
        o << "\nmin " << vmin << ", max " << vmax << ", mean " << sum/((double)(n));
    }
    if(nmv > 0)
    {
        o << "\n" << nmv << " cells without value";
    }
    std::string crs = m->GetProjection().GetName();
    if(!crs.empty())
    {
        o << "\nprojection " << crs;
    }
    return o.str();
}

inline std::string DescribeShapes(ShapeFile * s)
{
    if(s == nullptr)
    {
        return "";
    }
    std::ostringstream o;
    o << s->GetLayerCount() << " layer(s), " << s->GetShapeCount() << " shapes";
    BoundingBox b = s->GetBoundingBox();
    o << "\nextent " << b.GetMinX() << ", " << b.GetMinY() << " to " << b.GetMaxX() << ", " << b.GetMaxY();
    std::string crs = s->GetProjection().GetName();
    if(!crs.empty())
    {
        o << "\nprojection " << crs;
    }
    return o.str();
}

// --- registration ------------------------------------------------------------------------------------------------------

inline void RegisterDefaultDataTypes()
{
    //tables first: csv files can also be opened by GDAL as vector layers, as a table they are more useful
    DataTypeInfo table = MakeDataTypeInfo<Table>("Table",DataKind::Table);
    table.formats = [](){
        return std::vector<DataFormat>{{"CSV","Comma separated values","csv",true,true},{"TSV","Tab separated values","tsv",true,true}};
    };
    table.load = [](const std::string & path) -> std::shared_ptr<DataItem> {
        std::string ext = DataFileExtension(path);
        if(ext != "csv" && ext != "tsv")
        {
            return nullptr;
        }
        auto t = std::make_shared<Table>();
        if(!t->LoadFromFile(path,ext == "tsv"? "\t" : ","))
        {
            return nullptr;
        }
        auto item = std::make_shared<TypedDataItem<Table>>(DataHolder<Table>(t),"Table",DataKind::Table);
        item->SetName(std::filesystem::path(path).stem().string());
        return item;
    };
    table.save = [](const DataItem & item, const std::string & path, const std::string & driver){
        Table * t = item.As<Table>();
        if(t == nullptr)
        {
            return false;
        }
        bool tab = driver == "TSV" || (driver.empty() && DataFileExtension(path) == "tsv");
        return t->SaveToFile(path,tab? "\t" : ",");
    };
    table.describe = [](const DataItem & item){
        Table * t = item.As<Table>();
        if(t == nullptr)
        {
            return std::string();
        }
        return std::to_string(t->GetNumberOfRows()) + " rows, " + std::to_string(t->GetNumberOfCols()) + " columns";
    };
    DataTypeRegistry::Get().Register(table);

    DataTypeInfo map = MakeDataTypeInfo<GeoMapf>("Map",DataKind::Raster);
    map.formats = [](){ return GetGDALFormats(true); };
    map.load = [](const std::string & path) -> std::shared_ptr<DataItem> {
        if(!GDALCanOpen(path,true))
        {
            return nullptr;
        }
        GeoMapf * m = readRaster(path,0);
        if(m == nullptr)
        {
            return nullptr;
        }
        auto item = std::make_shared<TypedDataItem<GeoMapf>>(DataHolder<GeoMapf>(m),"Map",DataKind::Raster);
        item->SetName(std::filesystem::path(path).stem().string());
        return item;
    };
    map.save = [](const DataItem & item, const std::string & path, const std::string & driver){
        GeoMapf * m = item.As<GeoMapf>();
        if(m == nullptr)
        {
            return false;
        }
        return writeRaster(*m,path,driver.empty()? GDALDriverForPath(path,true,"GTiff") : driver) >= 0;
    };
    map.describe = [](const DataItem & item){ return DescribeMap(item.As<GeoMapf>()); };
    //(many algorithms make their result with the size and cells of an input but not its coordinate system)
    map.inherit_reference = [](void * out, const void * like) {
        GeoMapf * o = static_cast<GeoMapf *>(out);
        const GeoMapf * l = static_cast<const GeoMapf *>(like);
        if(!o->projectionstring().empty() || l->projectionstring().empty()) return false;
        auto same = [](double a, double b) { return std::fabs(a - b) <= 1e-6 * std::max(1.0,std::fabs(a)); };
        if(o->nrRows() != l->nrRows() || o->nrCols() != l->nrCols() || !same(o->cellSizeX(),l->cellSizeX()) ||
           !same(o->cellSizeY(),l->cellSizeY()) || !same(o->west(),l->west()) || !same(o->north(),l->north())) return false;
        o->setprojectionstring(l->projectionstring());
        return true;
    };
    DataTypeRegistry::Get().Register(map);

    //large vector files before the others: they stay on disk and are drawn from a display cache (fhlargevector.h); the
    //smaller ones are read into memory as Shapes
    DataTypeInfo large = MakeDataTypeInfo<fhvec::LargeShapes>("LargeShapes",DataKind::Vector);
    large.formats = [](){ return GetGDALFormats(false); };
    large.load = [](const std::string & path) -> std::shared_ptr<DataItem> {
        if(!fhvec::IsLargeVectorFile(path))
        {
            return nullptr;
        }
        auto h = std::make_shared<fhvec::LargeShapes>();
        h->data = std::make_shared<fhvec::LargeVector>(path);
        h->data->Start();
        auto item = std::make_shared<TypedDataItem<fhvec::LargeShapes>>(DataHolder<fhvec::LargeShapes>(h),"LargeShapes",DataKind::Vector);
        item->SetName(std::filesystem::path(path).stem().string());
        return item;
    };
    large.save = [](const DataItem & item, const std::string & path, const std::string & driver){
        fhvec::LargeShapes * h = item.As<fhvec::LargeShapes>();
        std::shared_ptr<fhvec::Source> src = h != nullptr && h->data? h->data->GetSource() : nullptr;
        if(!src)
        {
            return false;
        }
        std::string err;
        return src->CopyTo(path,driver.empty()? GDALDriverForPath(path,false,"GPKG") : driver,nullptr,err);
    };
    large.describe = [](const DataItem & item){
        fhvec::LargeShapes * h = item.As<fhvec::LargeShapes>();
        std::shared_ptr<fhvec::Source> src = h != nullptr && h->data? h->data->GetSource() : nullptr;
        if(!src)
        {
            return std::string("Large vector file (being opened)");
        }
        const fhvec::Info & in = src->GetInfo();
        std::ostringstream o;
        o << in.features << " features (large file: read from disk as needed)";
        o << "\nextent " << in.extent.minx << ", " << in.extent.miny << " to " << in.extent.maxx << ", " << in.extent.maxy;
        return o.str();
    };
    DataTypeRegistry::Get().Register(large);

    DataTypeInfo shapes = MakeDataTypeInfo<ShapeFile>("Shapes",DataKind::Vector);
    shapes.formats = [](){ return GetGDALFormats(false); };
    shapes.load = [](const std::string & path) -> std::shared_ptr<DataItem> {
        if(!GDALCanOpen(path,false))
        {
            return nullptr;
        }
        ShapeFile * s = LoadVector(path);
        if(s == nullptr)
        {
            return nullptr;
        }
        auto item = std::make_shared<TypedDataItem<ShapeFile>>(DataHolder<ShapeFile>(s),"Shapes",DataKind::Vector);
        item->SetName(std::filesystem::path(path).stem().string());
        return item;
    };
    shapes.save = [](const DataItem & item, const std::string & path, const std::string & driver){
        ShapeFile * s = item.As<ShapeFile>();
        if(s == nullptr)
        {
            return false;
        }
        SaveVector(s,path,driver.empty()? GDALDriverForPath(path,false,"GPKG") : driver);
        return std::filesystem::exists(path);
    };
    shapes.describe = [](const DataItem & item){ return DescribeShapes(item.As<ShapeFile>()); };
    DataTypeRegistry::Get().Register(shapes);

    DataTypeInfo text = MakeDataTypeInfo<TextData>("Text",DataKind::Text);
    text.formats = [](){
        return std::vector<DataFormat>{{"TXT","Text","txt",true,true},{"JSON","JSON","json",true,true},{"AS","Script","as",true,true}};
    };
    text.load = [](const std::string & path) -> std::shared_ptr<DataItem> {
        std::string ext = DataFileExtension(path);
        if(ext != "txt" && ext != "json" && ext != "as" && ext != "log" && ext != "md")
        {
            return nullptr;
        }
        std::ifstream f(path);
        if(!f)
        {
            return nullptr;
        }
        auto t = std::make_shared<TextData>();
        std::stringstream ss;
        ss << f.rdbuf();
        t->text = ss.str();
        auto item = std::make_shared<TypedDataItem<TextData>>(DataHolder<TextData>(t),"Text",DataKind::Text);
        item->SetName(std::filesystem::path(path).filename().string());
        return item;
    };
    text.save = [](const DataItem & item, const std::string & path, const std::string &){
        TextData * t = item.As<TextData>();
        if(t == nullptr)
        {
            return false;
        }
        std::ofstream f(path);
        f << t->text;
        return (bool)(f);
    };
    text.describe = [](const DataItem & item){
        TextData * t = item.As<TextData>();
        return t == nullptr? std::string() : std::to_string(t->text.size()) + " characters";
    };
    DataTypeRegistry::Get().Register(text);
}

// --- projects ----------------------------------------------------------------------------------------------------------

inline std::string SafeFileName(const std::string & name)
{
    std::string s;
    for(char c : name)
    {
        s += (std::isalnum((unsigned char)(c)) || c == '-' || c == '_' || c == '.')? c : '_';
    }
    return s.empty()? std::string("data") : s;
}

// the default file format (driver and extension) of a type for projects
inline std::pair<std::string,std::string> ProjectFormat(DataKind kind)
{
    switch(kind)
    {
        case DataKind::Raster: return {"GTiff","tif"};
        case DataKind::Vector: return {"GPKG","gpkg"};
        case DataKind::Table: return {"CSV","csv"};
        default: return {"TXT","txt"};
    }
}

// save the catalog as a project: a json file with the properties of every item, data that came from a file and was not
// changed refers to that file, other data is written next to the project (in <project name>_data)
inline bool SaveProject(const std::string & path, std::string * error = nullptr)
{
    namespace fs = std::filesystem;
    fs::path p(path);
    fs::path data_dir = p.parent_path() / (p.stem().string() + "_data");
    nlohmann::json j;
    j["format"] = "fasthazard-project";
    j["version"] = 1;
    nlohmann::json items = nlohmann::json::array();
    for(const auto & item : GetDataCatalog().Items())
    {
        nlohmann::json ji;
        ji["name"] = item->Name();
        ji["category"] = item->Category();
        ji["description"] = item->Description();
        ji["type"] = item->TypeName();
        ji["tags"] = item->Tags();
        ji["meta"] = item->Meta();
        std::string file = item->Source();
        bool from_file = !file.empty() && !item->IsModified() && fs::exists(file);
        if(!from_file)
        {
            auto fmt = ProjectFormat(item->Kind());
            std::error_code ec;
            fs::create_directories(data_dir,ec);
            file = (data_dir / (SafeFileName(item->Name()) + "." + fmt.second)).string();
            const DataTypeInfo * t = DataTypeRegistry::Get().Find(item->Type());
            if(t == nullptr || !t->save || !t->save(*item,file,fmt.first))
            {
                //data that can not be saved is left out (for example a simulation state)
                continue;
            }
        }
        ji["file"] = file;
        items.push_back(ji);
    }
    j["items"] = items;
    std::ofstream f(path);
    if(!f)
    {
        if(error != nullptr)
        {
            *error = "Can not write " + path;
        }
        return false;
    }
    f << j.dump(2);
    return true;
}

// load a project into the catalog (added to what is there), returns the number of items loaded
inline int LoadProject(const std::string & path, std::string * error = nullptr)
{
    std::ifstream f(path);
    if(!f)
    {
        if(error != nullptr)
        {
            *error = "Can not read " + path;
        }
        return -1;
    }
    nlohmann::json j;
    try
    {
        f >> j;
    }catch(std::exception & e)
    {
        if(error != nullptr)
        {
            *error = std::string("Not a valid project: ") + e.what();
        }
        return -1;
    }
    int n = 0;
    for(const auto & ji : j.value("items",nlohmann::json::array()))
    {
        std::string file = ji.value("file","");
        std::shared_ptr<DataItem> item = GetDataCatalog().Load(file,ji.value("name",""),ji.value("category",""));
        if(!item)
        {
            continue;
        }
        GetDataCatalog().Update(item,[&](DataItem & d){
            d.SetDescription(ji.value("description",""));
            d.SetTags(ji.value("tags",std::vector<std::string>{}));
            for(auto & kv : ji.value("meta",std::map<std::string,std::string>{}))
            {
                d.SetMeta(kv.first,kv.second);
            }
        });
        n++;
    }
    return n;
}

#endif // DATASETIO_H
