//
// FastTsunami: bathymetry onto the grids of the model, from files or the tiles of ETOPO 2022 read over the network
//

#ifndef FTBATHY_H
#define FTBATHY_H

#include "map/map.h"
#include "../io/iogdal.h"
#include "../../model/tsunami/tsbathy.h"
#include "../../util/platform/fhcurltls.h"
#include "gdal_utils.h"
#include "gdal_priv.h"
#include "gdal_version.h"
#include "cpl_conv.h"
#include "cpl_vsi_error.h"
#include "cpl_http.h"
#include <string>
#include <vector>

// why an address on the web can not be read: the first bytes asked with the curl of GDAL (the same settings, the same
// certificates as the open): the error of curl, the answer of the server, or that it answers with something that is not
// a raster
inline std::string FTWhyNoAnswer(const std::string & url)
{
    char ** opt = CSLAddString(nullptr,"HEADERS=Range: bytes=0-1023");
    opt = CSLAddString(opt,"TIMEOUT=60");
    CPLErrorReset();
    CPLHTTPResult * r = CPLHTTPFetch(url.c_str(),opt);
    CSLDestroy(opt);
    std::string why;
    if(r == nullptr) why = CPLGetLastErrorMsg();
    else
    {
        if(r->pszErrBuf != nullptr && r->pszErrBuf[0] != '\0') why = r->pszErrBuf;
        else if(r->nStatus != 0) why = "curl error " + std::to_string(r->nStatus);
        else if(r->nDataLen <= 0) why = "the server sent nothing";
        else why = "the server answers, but not with a raster GDAL can read";
        CPLHTTPDestroyResult(r);
    }
    return why.empty()? std::string("no answer (check the address in a browser, and the connection)") : why;
}

// warps the rasters at paths (files, /vsicurl/ addresses) onto target (its cells keep their value where none covers
// them); false with err when none could be read
inline bool FTWarpFiles(GeoMapf & target, const std::vector<std::string> & paths, std::string & err, const char * method = "bilinear")
{
    // tiles on the web (/vsicurl/): GDAL opens only the file itself (by default it first reads the listing of the folder
    // on the server, and takes a file that is not in it, or a listing it can not read, as missing: the open then fails
    // without a message), names the program to the server, and tries again after a refused or failed request. Only for
    // this thread and these opens.
    CPLConfigOptionSetter readdir("GDAL_DISABLE_READDIR_ON_OPEN","EMPTY_DIR",true);
    CPLConfigOptionSetter agent("GDAL_HTTP_USERAGENT","FastHazard (GDAL " GDAL_RELEASE_NAME ")",true);
    CPLConfigOptionSetter retry("GDAL_HTTP_MAX_RETRY","3",true);
    CPLConfigOptionSetter delay("GDAL_HTTP_RETRY_DELAY","2",true);
    CPLConfigOptionSetter timeout("GDAL_HTTP_TIMEOUT","120",true);
    // the trusted certificates for https: GDAL has its own curl, which on Windows does not find those of the system
    // (util/platform/fhcurltls.h); a bundle named by the user (CURL_CA_BUNDLE) stays
    const std::string bundle = CPLGetConfigOption("CURL_CA_BUNDLE",nullptr) == nullptr? FHCurlCertificateBundle() : std::string();
    CPLConfigOptionSetter ca("CURL_CA_BUNDLE",bundle.empty()? CPLGetConfigOption("CURL_CA_BUNDLE",nullptr) : bundle.c_str(),true);
    std::vector<GDALDatasetH> src;
    std::string why;
    for(const std::string & p : paths)
    {
        CPLErrorReset();
        VSIErrorReset();
        GDALDatasetH h = GDALOpenEx(p.c_str(),GDAL_OF_RASTER | GDAL_OF_READONLY,nullptr,nullptr,nullptr);
        if(h != nullptr) { src.push_back(h); continue; }
        // why: the answer of the server or of curl (a certificate, a refused request), else what GDAL says
        std::string w = VSIGetLastErrorMsg();
        if(w.empty()) w = CPLGetLastErrorMsg();
        if(w.empty() && p.rfind("/vsicurl/",0) == 0) w = FTWhyNoAnswer(p.substr(9));
        FF::coutI << "Could not open " << p << (w.empty()? "" : ": " + w) << std::endl;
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

// the extent of a map in WGS84 degrees
inline bool FTExtentWGS84(GeoMapf & m, double & west, double & south, double & east, double & north)
{
    GeoProjection p = m.GetProjection();
    double xs[4] = {m.west(),m.west() + m.nrCols() * m.cellSizeX(),m.west(),m.west() + m.nrCols() * m.cellSizeX()};
    double ys[4] = {m.north(),m.north(),m.north() + m.nrRows() * m.cellSizeY(),m.north() + m.nrRows() * m.cellSizeY()};
    if(p.IsValid() && !p.IsGeneric() && p.IsProjected())
    {
        std::shared_ptr<GeoCoordTransformer> t = GeoCoordTransformer::GetCoordTransformerSP(p,GeoProjection::GetFromEPSG(4326));
        if(!t) return false;
        t->Transform(4,xs,ys);
    }
    west = std::min({xs[0],xs[1],xs[2],xs[3]}); east = std::max({xs[0],xs[1],xs[2],xs[3]});
    south = std::min({ys[0],ys[1],ys[2],ys[3]}); north = std::max({ys[0],ys[1],ys[2],ys[3]});
    return std::isfinite(west) && std::isfinite(north);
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
    for(std::string & u : urls) if(u.rfind("http",0) == 0) u = "/vsicurl/" + u;
    return urls;
}

#endif //FTBATHY_H
