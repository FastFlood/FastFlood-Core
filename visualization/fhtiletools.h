#ifndef FHTILETOOLS_H
#define FHTILETOOLS_H

/*
 * Tools for cloud optimized GeoTIFFs and PMTiles (Tools tab, Tiles; also script functions with their parameters):
 *  - CreateCOG: one cloud optimized GeoTIFF of many files (a mosaic of tiles of a large area, at full resolution, or
 *    each file as a band), of hundreds of gigabytes when needed (BigTIFF, streamed by GDAL), with progress and
 *    cancelling. Compression (DEFLATE, ZSTD, LZW, LERC, WEBP, JPEG, none) with level and predictor, block size,
 *    overviews and their resampling and compression, a target coordinate system, the Google Maps compatible tiling
 *    scheme, data type, bands, no data value and resolution. "staged" first writes a tiled GeoTIFF (by default
 *    uncompressed, quick) with its overviews and then compresses it into the COG in one pass.
 *  - COGInfo: the layout, size, bands, compression, blocks and overviews of a GeoTIFF, and whether it is a valid COG
 *  - CreatePMTiles: vector tiles (MVT) in a PMTiles archive from vector files, each file or layer with its own zoom
 *    range and layer name (so a detailed file can serve the high zoom levels and a generalized one the low levels)
 *  - CreateRasterPMTiles: image tiles (PNG, JPEG, WEBP) in a PMTiles archive from rasters, as they are (8-bit), in grey,
 *    in colors of a gradient, or as Terrarium elevation tiles (RGB-encoded heights for terrain), every source for a
 *    range of zoom levels
 * Inputs are files, folders (every raster or vector file in them), patterns (such as *.tif in a folder) or names of data in the
 * catalog, separated by ; or new lines.
 */

#include <string>
#include <vector>
#include <filesystem>
#include <sstream>
#include <fstream>
#include <regex>
#include <chrono>
#include <gdal_priv.h>
#include <gdal_utils.h>
#include <ogrsf_frmts.h>
#include <cpl_string.h>
#include <nlohmann/json.hpp>
#include "../common/registry/toolregistry.h"
#include "../common/registry/datacatalog.h"
#include "../io/pmtileswriter.h"
#include "../util/textnumber.h"

namespace fhtiles
{

namespace fs = std::filesystem;

// GDAL progress into the progress of a tool (between lo and hi); returns 0 to stop when the run is cancelled
struct Progress
{
    ToolContext * ctx = nullptr;
    double lo = 0.0, hi = 1.0;
    std::string what;
    int last_logged = -1;
};

inline int CPL_STDCALL ProgressFn(double f, const char *, void * data)
{
    Progress * p = (Progress *)(data);
    if(p == nullptr || p->ctx == nullptr) return 1;
    double v = p->lo + (p->hi - p->lo) * std::max(0.0,std::min(1.0,f));
    p->ctx->Progress(v,p->what);
    int pct = (int)(v * 100.0);
    if(pct / 5 != p->last_logged / 5)
    {
        p->last_logged = pct;
        p->ctx->Log(std::to_string(pct) + "%  " + p->what);
    }
    return p->ctx->Cancelled()? 0 : 1;
}

inline std::string Lower(std::string s)
{
    std::transform(s.begin(),s.end(),s.begin(),[](unsigned char c){ return (char)(std::tolower(c)); });
    return s;
}

inline std::string Trim(std::string s)
{
    while(!s.empty() && std::isspace((unsigned char)(s.back()))) s.pop_back();
    while(!s.empty() && std::isspace((unsigned char)(s.front()))) s.erase(s.begin());
    return s;
}

// the parts of a list separated by ; and new lines
inline std::vector<std::string> Split(const std::string & text, char extra = ';')
{
    std::vector<std::string> out;
    std::string cur;
    for(char c : text + "\n")
    {
        if(c == extra || c == '\n' || c == '\r')
        {
            cur = Trim(cur);
            if(!cur.empty()) out.push_back(cur);
            cur.clear();
        }else
        {
            cur.push_back(c);
        }
    }
    return out;
}

inline bool IsRasterFile(const fs::path & p)
{
    std::string e = Lower(p.extension().string());
    return e == ".tif" || e == ".tiff" || e == ".vrt" || e == ".img" || e == ".asc" || e == ".nc" || e == ".jp2" || e == ".png" || e == ".jpg" || e == ".map" || e == ".hgt" || e == ".bil";
}

inline bool IsVectorFile(const fs::path & p)
{
    std::string e = Lower(p.extension().string());
    return e == ".shp" || e == ".gpkg" || e == ".geojson" || e == ".json" || e == ".fgb" || e == ".kml" || e == ".gml" || e == ".parquet" || e == ".csv";
}

// the files of an input: a file, a folder (its raster or vector files), a pattern (folder/*.tif), or data of the catalog
// (written to a temporary file); temporaries: files to remove afterwards
inline bool ResolveInput(const std::string & in, bool raster, std::vector<std::string> & files, std::vector<std::string> & temporaries, std::string & err)
{
    std::error_code ec;
    fs::path p(in);
    if(fs::is_regular_file(p,ec) || in.rfind("/vsi",0) == 0 || in.rfind("http",0) == 0)
    {
        files.push_back(in);
        return true;
    }
    if(fs::is_directory(p,ec))
    {
        std::vector<std::string> found;
        for(fs::recursive_directory_iterator it(p,fs::directory_options::skip_permission_denied,ec), end; !ec && it != end; it.increment(ec))
        {
            if(it->is_regular_file(ec) && (raster? IsRasterFile(it->path()) : IsVectorFile(it->path()))) found.push_back(it->path().string());
        }
        std::sort(found.begin(),found.end());
        if(found.empty())
        {
            err = "No " + std::string(raster? "raster" : "vector") + " files in " + in;
            return false;
        }
        files.insert(files.end(),found.begin(),found.end());
        return true;
    }
    if(in.find('*') != std::string::npos || in.find('?') != std::string::npos)
    {
        fs::path dir = p.parent_path().empty()? fs::path(".") : p.parent_path();
        std::string pat = p.filename().string(), rx;
        for(char c : pat)
        {
            if(c == '*') rx += ".*";
            else if(c == '?') rx += ".";
            else if(std::string(".^$+()[]{}|\\").find(c) != std::string::npos) { rx += '\\'; rx += c; }
            else rx += c;
        }
        std::regex re(rx,std::regex::icase);
        std::vector<std::string> found;
        for(fs::directory_iterator it(dir,ec), end; !ec && it != end; it.increment(ec))
        {
            if(it->is_regular_file(ec) && std::regex_match(it->path().filename().string(),re)) found.push_back(it->path().string());
        }
        std::sort(found.begin(),found.end());
        if(found.empty())
        {
            err = "No files match " + in;
            return false;
        }
        files.insert(files.end(),found.begin(),found.end());
        return true;
    }
    //data of the catalog
    std::shared_ptr<DataItem> item = GetDataCatalog().Find(in);
    if(item)
    {
        if(!item->IsModified() && !item->Source().empty() && fs::is_regular_file(fs::path(item->Source()),ec))
        {
            files.push_back(item->Source());
            return true;
        }
        fs::path tmp = fs::temp_directory_path(ec) / "fasthazard";
        fs::create_directories(tmp,ec);
        std::string safe;
        for(char c : in) safe.push_back(std::isalnum((unsigned char)(c))? c : '_');
        fs::path f = tmp / (safe + "_" + std::to_string((long long)(std::chrono::steady_clock::now().time_since_epoch().count() % 1000000000LL)) + (raster? ".tif" : ".gpkg"));
        if(!GetDataCatalog().Save(in,f.string()))
        {
            err = "Could not write the data " + in;
            return false;
        }
        files.push_back(f.string());
        temporaries.push_back(f.string());
        return true;
    }
    err = "Not a file, folder, pattern or data: " + in;
    return false;
}

// argv of GDAL utilities
struct Args
{
    std::vector<std::string> a;
    void Add(const std::string & s) { a.push_back(s); }
    void Add(const std::string & k, const std::string & v) { a.push_back(k); a.push_back(v); }
    void Co(const std::string & k, const std::string & v) { a.push_back("-co"); a.push_back(k + "=" + v); }
    std::vector<char *> Argv()
    {
        std::vector<char *> v;
        for(std::string & s : a) v.push_back(s.data());
        v.push_back(nullptr);
        return v;
    }
};

inline void RemoveFiles(const std::vector<std::string> & files)
{
    std::error_code ec;
    for(const std::string & f : files) fs::remove(fs::path(f),ec);
}

// a VRT of the inputs (a mosaic, or the inputs as bands), or the single input itself
inline std::string Mosaic(const std::vector<std::string> & files, bool separate, const std::string & vrt, std::string & err, ToolContext * ctx)
{
    if(files.size() == 1 && !separate) return files[0];
    Args a;
    if(separate) a.Add("-separate");
    a.Add("-resolution","highest");
    std::vector<char *> argv = a.Argv();
    GDALBuildVRTOptions * o = GDALBuildVRTOptionsNew(argv.data(),nullptr);
    Progress pr{ctx,0.0,0.02,"Mosaic of " + std::to_string(files.size()) + " files"};
    GDALBuildVRTOptionsSetProgress(o,ProgressFn,&pr);
    std::vector<const char *> names;
    for(const std::string & f : files) names.push_back(f.c_str());
    int usage = 0;
    GDALDatasetH d = GDALBuildVRT(vrt.c_str(),(int)(names.size()),nullptr,names.data(),o,&usage);
    GDALBuildVRTOptionsFree(o);
    if(d == nullptr)
    {
        err = std::string("The mosaic failed: ") + CPLGetLastErrorMsg();
        return "";
    }
    GDALClose(d);
    return vrt;
}

inline std::string HumanSize(double bytes)
{
    char b[64];
    if(bytes > 1e9) std::snprintf(b,sizeof(b),"%.2f GB",bytes / 1e9);
    else std::snprintf(b,sizeof(b),"%.1f MB",bytes / 1e6);
    return b;
}

// a description of a GeoTIFF: size, bands, compression, blocks, overviews and the COG layout
inline std::string CogInfo(const std::string & file)
{
    GDALDatasetH h = GDALOpenEx(file.c_str(),GDAL_OF_RASTER | GDAL_OF_READONLY,nullptr,nullptr,nullptr);
    if(h == nullptr) return "Could not open " + file;
    GDALDataset * d = GDALDataset::FromHandle(h);
    std::ostringstream o;
    std::error_code ec;
    uintmax_t sz = fs::file_size(fs::path(file),ec);
    o << file << "\n";
    o << "size: " << d->GetRasterXSize() << " x " << d->GetRasterYSize() << " cells, " << d->GetRasterCount() << " band(s)";
    if(!ec) o << ", " << HumanSize((double)(sz));
    o << "\n";
    const char * layout = d->GetMetadataItem("LAYOUT","IMAGE_STRUCTURE");
    const char * comp = d->GetMetadataItem("COMPRESSION","IMAGE_STRUCTURE");
    o << "layout: " << (layout? layout : "not COG") << ", compression: " << (comp? comp : "none") << "\n";
    if(d->GetRasterCount() > 0)
    {
        GDALRasterBand * b = d->GetRasterBand(1);
        int bx = 0, by = 0;
        b->GetBlockSize(&bx,&by);
        o << "type: " << GDALGetDataTypeName(b->GetRasterDataType()) << ", blocks " << bx << " x " << by << ", overviews: " << b->GetOverviewCount() << "\n";
    }
    double gt[6];
    if(d->GetGeoTransform(gt) == CE_None) o << "cell: " << gt[1] << " x " << std::fabs(gt[5]) << "\n";
    const OGRSpatialReference * s = d->GetSpatialRef();
    if(s) o << "coordinate system: " << (s->GetName()? s->GetName() : "") << "\n";
    GDALClose(h);
    return o.str();
}

// a color table for color-relief from a gradient name (from the lowest to the highest value, missing transparent)
inline std::string ColorTable(const std::string & gradient)
{
    std::string g = Lower(gradient);
    std::vector<std::string> stops;
    if(g == "elevation" || g == "terrain") stops = {"0% 37 98 49","25% 120 169 79","50% 233 220 145","75% 160 112 73","100% 250 250 250"};
    else if(g == "blues" || g == "water") stops = {"0% 222 235 247","50% 107 174 214","100% 8 48 107"};
    else if(g == "reds" || g == "heat") stops = {"0% 255 245 240","50% 251 106 74","100% 103 0 13"};
    else if(g == "greys" || g == "grey") stops = {"0% 20 20 20","100% 245 245 245"};
    else if(g == "spectral") stops = {"0% 158 1 66","25% 244 109 67","50% 255 255 191","75% 102 194 165","100% 94 79 162"};
    else stops = {"0% 68 1 84","25% 59 82 139","50% 33 145 140","75% 94 201 98","100% 253 231 37"};      //(viridis)
    std::string t = "nv 0 0 0 0\n";
    for(const std::string & s : stops) t += s + " 255\n";
    return t;
}

} // namespace fhtiles

// (defined in fhtiletools.cpp: the tools are registered in one file, not compiled in every file that includes
// this one)
void FHRegisterTileTools();

#endif // FHTILETOOLS_H
