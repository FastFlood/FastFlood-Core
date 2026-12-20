//
// FastTsunami: bathymetry onto the grids of the model, from files or the tiles of ETOPO 2022 read over the network
//

#ifndef FTBATHY_H
#define FTBATHY_H

#include "map/map.h"
#include "../io/iogdal.h"
#include "../../model/tsunami/tsbathy.h"
#include "../../web/cogtif/cogtif.h"
#include "../../web/download.h"
#include "gdal_utils.h"
#include "gdal_priv.h"
#include <cfloat>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

// the extent of a map in the coordinates of projection to (a map without a coordinate system is in degrees)
inline bool FTExtentIn(GeoMapf & m, GeoProjection to, double & west, double & south, double & east, double & north)
{
    GeoProjection p = m.GetProjection();
    if(!p.IsValid() || p.IsGeneric()) p = GeoProjection::GetFromEPSG(4326);
    double xs[4] = {m.west(),m.west() + m.nrCols() * m.cellSizeX(),m.west(),m.west() + m.nrCols() * m.cellSizeX()};
    double ys[4] = {m.north(),m.north(),m.north() + m.nrRows() * m.cellSizeY(),m.north() + m.nrRows() * m.cellSizeY()};
    if(to.IsValid() && !to.IsGeneric() && !p.IsEqualTo(to))
    {
        std::shared_ptr<GeoCoordTransformer> t = GeoCoordTransformer::GetCoordTransformerSP(p,to);
        if(!t) return false;
        t->Transform(4,xs,ys);
    }
    west = std::min({xs[0],xs[1],xs[2],xs[3]}); east = std::max({xs[0],xs[1],xs[2],xs[3]});
    south = std::min({ys[0],ys[1],ys[2],ys[3]}); north = std::max({ys[0],ys[1],ys[2],ys[3]});
    return std::isfinite(west) && std::isfinite(east) && std::isfinite(south) && std::isfinite(north);
}

// the extent of a map in WGS84 degrees
inline bool FTExtentWGS84(GeoMapf & m, double & west, double & south, double & east, double & north)
{
    return FTExtentIn(m,GeoProjection::GetFromEPSG(4326),west,south,east,north);
}

// a raster on the web, read with the curl of the program and not that of GDAL (GDAL is not built with curl everywhere:
// the bundled GDAL of the Windows release has none): of a cloud optimized GeoTIFF only the blocks over target (with a
// margin of cells for the interpolation), of any other raster the whole file. A dataset in memory, nullptr with why
inline GDALDatasetH FTOpenWebRaster(const std::string & url, GeoMapf & target, std::string & why)
{
    GDALDriver * mem = GetGDALDriverManager()->GetDriverByName("MEM");
    if(mem == nullptr) { why = "no MEM driver"; return nullptr; }
    COG::COGTiff cog(url);
    if(cog.Initialize() && cog.GetWidth() > 0 && cog.GetHeight() > 0)
    {
        double w, s, e, n;
        if(!FTExtentIn(target,GeoProjection::FromString(cog.GetProjection()),w,s,e,n))
        {
            why = "the area can not be put in the coordinates of the raster";
            return nullptr;
        }
        // the window on the grid of the raster (a copy of its cells, no resampling)
        const double x0 = cog.GetOriginX(), y0 = cog.GetOriginY(), dx = cog.GetDx(), dy = cog.GetDy();
        const int margin = 3;
        const int c0 = std::max(0,(int)(std::floor((std::min(w,e) - x0) / dx)) - margin);
        const int c1 = std::min(cog.GetWidth(),(int)(std::ceil((std::max(w,e) - x0) / dx)) + margin);
        const int r0 = std::max(0,(int)(std::floor((std::max(s,n) - y0) / dy)) - margin);
        const int r1 = std::min(cog.GetHeight(),(int)(std::ceil((std::min(s,n) - y0) / dy)) + margin);
        if(c0 >= c1 || r0 >= r1) { why = "the raster does not cover the area"; return nullptr; }
        const int nc = c1 - c0, nr = r1 - r0;
        if((double)(nc) * nr > 268435456.0) { why = "the window of the raster is too large (" + std::to_string(nc) + " x " + std::to_string(nr) + " cells)"; return nullptr; }
        std::shared_ptr<GeoMapf> part = cog.GetRegion(x0 + c0 * dx,y0 + r0 * dy,x0 + c1 * dx,y0 + r1 * dy,nc,nr,0,1);
        if(!part) { why = "the blocks of the raster could not be read"; return nullptr; }
        GDALDataset * d = mem->Create("",nc,nr,1,GDT_Float32,nullptr);
        if(d == nullptr) { why = "no memory for the raster"; return nullptr; }
        double gt[6] = {x0 + c0 * dx,dx,0.0,y0 + r0 * dy,0.0,dy};
        d->SetGeoTransform(gt);
        d->SetProjection(cog.GetProjection().c_str());
        std::vector<float> buf((size_t)(nr) * nc);
        for(int r = 0; r < nr; r++) for(int c = 0; c < nc; c++)
        {
            float v = part->data[r][c];
            buf[(size_t)(r) * nc + c] = pcr::isMV(v) || !std::isfinite(v)? -FLT_MAX : v;
        }
        GDALRasterBand * band = d->GetRasterBand(1);
        band->SetNoDataValue(-FLT_MAX);
        if(band->RasterIO(GF_Write,0,0,nc,nr,buf.data(),nc,nr,GDT_Float32,0,0) != CE_None)
        {
            GDALClose(GDALDataset::ToHandle(d));
            why = "the raster could not be written to memory";
            return nullptr;
        }
        return GDALDataset::ToHandle(d);
    }
    // not a cloud optimized GeoTIFF: the whole file
    fhdownload::Options o;
    o.user_agent = "FastHazard";
    std::vector<std::optional<std::string>> got = fhdownload::Range({url},{},0,1,o);
    if(got.empty() || !got[0] || got[0]->empty()) { why = "no answer (check the address in a browser, and the connection)"; return nullptr; }
    const std::string name = "/vsimem/ftbathy_" + std::to_string((uintptr_t)(&got)) + ".bin";
    VSILFILE * f = VSIFileFromMemBuffer(name.c_str(),reinterpret_cast<GByte *>(got[0]->data()),(vsi_l_offset)(got[0]->size()),FALSE);
    if(f == nullptr) { why = "the raster could not be put in memory"; return nullptr; }
    VSIFCloseL(f);
    GDALDatasetH h = GDALOpenEx(name.c_str(),GDAL_OF_RASTER | GDAL_OF_READONLY,nullptr,nullptr,nullptr);
    GDALDataset * copy = h == nullptr? nullptr : mem->CreateCopy("",GDALDataset::FromHandle(h),FALSE,nullptr,nullptr,nullptr);
    if(h != nullptr) GDALClose(h);
    VSIUnlink(name.c_str());
    if(copy == nullptr) why = "the server answers, but not with a raster GDAL can read";
    return GDALDataset::ToHandle(copy);
}

// warps the rasters at paths (files, addresses on the web) onto target (its cells keep their value where none covers
// them); false with err when none could be read
inline bool FTWarpFiles(GeoMapf & target, const std::vector<std::string> & paths, std::string & err, const char * method = "bilinear")
{
    std::vector<GDALDatasetH> src;
    std::string why;
    for(const std::string & p : paths)
    {
        // an address on the web (also when written for GDAL as /vsicurl/)
        const std::string url = p.rfind("/vsicurl/",0) == 0? p.substr(9) : p;
        const bool web = url.rfind("http://",0) == 0 || url.rfind("https://",0) == 0;
        std::string w;
        GDALDatasetH h = nullptr;
        if(web)
        {
            h = FTOpenWebRaster(url,target,w);
        }else
        {
            CPLErrorReset();
            h = GDALOpenEx(p.c_str(),GDAL_OF_RASTER | GDAL_OF_READONLY,nullptr,nullptr,nullptr);
            if(h == nullptr) w = CPLGetLastErrorMsg();
        }
        if(h != nullptr) { src.push_back(h); continue; }
        FF::coutI << "Could not open " << url << (w.empty()? "" : ": " + w) << std::endl;
        if(why.empty()) why = w;
    }
    if(src.empty())
    {
        err = "none of the bathymetry could be read (" + std::to_string(paths.size()) + " files)" + (why.empty()? "" : ": " + why);
        return false;
    }
    GDALDriver * mem = GetGDALDriverManager()->GetDriverByName("MEM");
    if(mem == nullptr) { err = "no MEM driver"; for(auto h : src) GDALClose(h); return false; }
    int nr = target.nrRows(), nc = target.nrCols();
    GDALDataset * d = mem->Create("ftbathy",nc,nr,1,GDT_Float32,nullptr);
    ToGDALDataset(d,&target);
    CPLStringList args;
    args.AddString("-r"); args.AddString(method);
    args.AddString("-dstnodata"); args.AddString("-3.402823466e+38");
    GDALWarpAppOptions * opt = GDALWarpAppOptionsNew(args.List(),nullptr);
    int e = 0;
    GDALDatasetH out = GDALWarp(nullptr,GDALDataset::ToHandle(d),(int)(src.size()),src.data(),opt,&e);
    GDALWarpAppOptionsFree(opt);
    bool ok = out != nullptr;
    if(ok)
    {
        std::vector<float> buf((size_t)(nr) * nc);
        if(d->GetRasterBand(1)->RasterIO(GF_Read,0,0,nc,nr,buf.data(),nc,nr,GDT_Float32,0,0) != CE_None) ok = false;
        else for(int r = 0; r < nr; r++) for(int c = 0; c < nc; c++)
        {
            float v = buf[(size_t)(r) * nc + c];
            if(v < -1e30f || !std::isfinite(v)) pcr::setMV(target.data[r][c]); else target.data[r][c] = v;
        }
    }
    GDALClose(GDALDataset::ToHandle(d));
    for(auto h : src) GDALClose(h);
    if(!ok) err = "the warp of the bathymetry failed";
    return ok;
}

// the tiles of ETOPO 2022 over a map (a template with {NW}: another copy; a folder: local files)
inline std::vector<std::string> FTEtopoPaths(GeoMapf & m, const std::string & tmpl)
{
    double w, s, e, n;
    if(!FTExtentWGS84(m,w,s,e,n)) return {};
    std::string t = tmpl;
    if(!t.empty() && t.find("{NW}") == std::string::npos)
    {
        // a folder of the tiles as NOAA names them
        if(t.back() != '/' && t.back() != '\\') t += "/";
        t += "ETOPO_2022_v1_15s_{NW}_surface.tif";
    }
    std::vector<std::string> urls = t.empty()? ts::EtopoTiles(w - 0.01,s - 0.01,e + 0.01,n + 0.01) : ts::EtopoTiles(w - 0.01,s - 0.01,e + 0.01,n + 0.01,t);
    return urls;
}

#endif //FTBATHY_H
