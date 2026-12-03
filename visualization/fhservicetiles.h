#ifndef FHSERVICETILES_H
#define FHSERVICETILES_H

/*
 * Image layers of services in another coordinate system than web mercator (EPSG:3857): a WMS that offers only its own
 * systems (national grids such as EPSG:28992), or a WMTS whose tile matrix sets are not web mercator. The map draws tiles
 * of web mercator (and reprojects them to the coordinate system of the map); here every such tile is made from the
 * service: the area of the tile in the coordinate system of the service is requested (a WMS GetMap of that area, or the
 * WMTS tiles of the best level that cover it, put together), and the image is reprojected cell by cell to the tile.
 *
 * A source is described by JSON (kept in the address of the layer as "fhservice:<json>", so projects keep it):
 *   {"kind":"wms","crs":"EPSG:28992","getmap":"https://.../wms?...&CRS=EPSG:28992&BBOX={bbox}&WIDTH={width}&HEIGHT={height}",
 *    "axis_latlon":false}
 *   {"kind":"wmts","crs":"EPSG:28992","template":"https://.../{TileMatrix}/{TileCol}/{TileRow}.png",
 *    "matrices":[{"id":"00","scale":12288000,"x0":-285401.92,"y0":903401.92,"tw":256,"th":256,"mw":1,"mh":1}, ...]}
 */

#include <string>
#include <vector>
#include <memory>
#include <map>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <algorithm>
#include <nlohmann/json.hpp>
#include "fhwebservices.h"
#include "../util/Image.h"
#include "../geospatial/geoprojection.h"
#include "../geospatial/geocoordtransform.h"
#include "../external/nanovg/stb_image.h"

struct FHServiceTileMatrix
{
    std::string id;
    double scale = 1.0;            // scale denominator
    double x0 = 0.0, y0 = 0.0;     // the top left corner (x east, y north, in the units of the system)
    int tw = 256, th = 256;        // tile size (pixels)
    int mw = 1, mh = 1;            // tiles in the matrix
};

struct FHServiceTileSource
{
    std::string kind;              // wms or wmts
    std::string crs;               // the system of the service ("EPSG:28992")
    std::string getmap;            // wms: the address with {bbox}, {width} and {height}
    bool axis_latlon = false;      // wms 1.3 in a geographic system: the bbox as latitude, longitude
    std::string tmpl;              // wmts: the address with {TileMatrix}, {TileRow} and {TileCol}
    std::vector<FHServiceTileMatrix> matrices;
    double meters_per_unit = 1.0;  // wmts: 111319.49 for degrees

    nlohmann::json ToJson() const
    {
        nlohmann::json j = {{"kind",kind},{"crs",crs},{"getmap",getmap},{"axis_latlon",axis_latlon},{"template",tmpl},{"mpu",meters_per_unit}};
        nlohmann::json m = nlohmann::json::array();
        for(const FHServiceTileMatrix & t : matrices) m.push_back({{"id",t.id},{"scale",t.scale},{"x0",t.x0},{"y0",t.y0},{"tw",t.tw},{"th",t.th},{"mw",t.mw},{"mh",t.mh}});
        j["matrices"] = m;
        return j;
    }
    static bool FromJson(const std::string & text, FHServiceTileSource & s)
    {
        nlohmann::json j = nlohmann::json::parse(text,nullptr,false);
        if(j.is_discarded() || !j.is_object()) return false;
        s.kind = j.value("kind",std::string());
        s.crs = j.value("crs",std::string());
        s.getmap = j.value("getmap",std::string());
        s.axis_latlon = j.value("axis_latlon",false);
        s.tmpl = j.value("template",std::string());
        s.meters_per_unit = j.value("mpu",1.0);
        for(const auto & m : j.value("matrices",nlohmann::json::array()))
        {
            FHServiceTileMatrix t;
            t.id = m.value("id",std::string());
            t.scale = m.value("scale",1.0);
            t.x0 = m.value("x0",0.0);
            t.y0 = m.value("y0",0.0);
            t.tw = m.value("tw",256);
            t.th = m.value("th",256);
            t.mw = m.value("mw",1);
            t.mh = m.value("mh",1);
            s.matrices.push_back(t);
        }
        return !s.crs.empty() && (s.kind == "wms"? !s.getmap.empty() : (!s.tmpl.empty() && !s.matrices.empty()));
    }
    std::string Address() const { return "fhservice:" + ToJson().dump(); }
};

// an image (RGBA) with its extent in the coordinate system of the service
struct FHServiceImage
{
    int w = 0, h = 0;
    std::vector<unsigned char> rgba;
    double x0 = 0.0, x1 = 0.0, y0 = 0.0, y1 = 0.0;     // west, east, south, north
};

// decodes a PNG or JPEG answer into RGBA; false when it is not an image (a service error in XML)
inline bool FHDecodeImage(const std::string & bytes, std::vector<unsigned char> & rgba, int & w, int & h)
{
    int n = 0;
    unsigned char * d = stbi_load_from_memory((const unsigned char *)(bytes.data()),(int)(bytes.size()),&w,&h,&n,4);
    if(d == nullptr) return false;
    rgba.assign(d,d + (size_t)(w) * h * 4);
    stbi_image_free(d);
    return true;
}

// the transformer of this thread between two systems (making one takes milliseconds; the tiles are made on threads)
inline std::shared_ptr<GeoCoordTransformer> FHThreadTransformer(const std::string & from, const std::string & to)
{
    thread_local std::map<std::string,std::shared_ptr<GeoCoordTransformer>> cache;
    std::string key = from + "|" + to;
    auto it = cache.find(key);
    if(it != cache.end()) return it->second;
    if(cache.size() > 32) cache.clear();
    std::shared_ptr<GeoCoordTransformer> t = GeoCoordTransformer::GetCoordTransformerSP(GeoProjection::FromUserInput(from),GeoProjection::FromUserInput(to));
    cache[key] = t;
    return t;
}

// the image of an area of the service (x0..x1, y0..y1 in its system) at about px pixels across
inline bool FHServiceArea(const FHServiceTileSource & s, double x0, double y0, double x1, double y1, int px, FHServiceImage & out)
{
    std::string err;
    if(s.kind == "wms")
    {
        int w = std::max(16,px);
        int h = std::max(16,(int)(std::round(px * (y1 - y0) / std::max(1e-12,x1 - x0))));
        if(h > 2048) { w = std::max(16,(int)(w * 2048.0 / h)); h = 2048; }
        char bb[256];
        if(s.axis_latlon) std::snprintf(bb,sizeof(bb),"%.10g,%.10g,%.10g,%.10g",y0,x0,y1,x1);
        else std::snprintf(bb,sizeof(bb),"%.10g,%.10g,%.10g,%.10g",x0,y0,x1,y1);
        std::string url = s.getmap;
        auto rep = [&url](const std::string & a, const std::string & b){ size_t p = url.find(a); if(p != std::string::npos) url.replace(p,a.size(),b); };
        rep("{bbox}",bb);
        rep("{width}",std::to_string(w));
        rep("{height}",std::to_string(h));
        std::string bytes;
        if(!FHHttpGet(url,bytes,err)) return false;
        int iw = 0, ih = 0;
        if(!FHDecodeImage(bytes,out.rgba,iw,ih)) return false;
        out.w = iw;
        out.h = ih;
        out.x0 = x0; out.x1 = x1; out.y0 = y0; out.y1 = y1;
        return true;
    }
    //wmts: the level whose cells are about the size asked for (or finer), and its tiles over the area
    double want = (x1 - x0) / std::max(1,px);
    const FHServiceTileMatrix * best = nullptr;
    for(const FHServiceTileMatrix & m : s.matrices)
    {
        double res = m.scale * 0.00028 / s.meters_per_unit;
        if(best == nullptr) { best = &m; continue; }
        double bres = best->scale * 0.00028 / s.meters_per_unit;
        //(the coarsest level that is still at least as fine as asked, else the finest)
        bool ok = res <= want * 1.01, bok = bres <= want * 1.01;
        if((ok && (!bok || res > bres)) || (!ok && !bok && res < bres)) best = &m;
    }
    if(best == nullptr) return false;
    double res = best->scale * 0.00028 / s.meters_per_unit;
    double tw = best->tw * res, th = best->th * res;
    int c0 = std::max(0,(int)(std::floor((x0 - best->x0) / tw))), c1 = std::min(best->mw - 1,(int)(std::floor((x1 - best->x0) / tw)));
    int r0 = std::max(0,(int)(std::floor((best->y0 - y1) / th))), r1 = std::min(best->mh - 1,(int)(std::floor((best->y0 - y0) / th)));
    if(c1 < c0 || r1 < r0 || (c1 - c0 + 1) * (r1 - r0 + 1) > 25) return false;
    out.w = (c1 - c0 + 1) * best->tw;
    out.h = (r1 - r0 + 1) * best->th;
    out.rgba.assign((size_t)(out.w) * out.h * 4,0);
    out.x0 = best->x0 + c0 * tw;
    out.x1 = best->x0 + (c1 + 1) * tw;
    out.y1 = best->y0 - r0 * th;
    out.y0 = best->y0 - (r1 + 1) * th;
    bool any = false;
    for(int r = r0; r <= r1; r++)
        for(int c = c0; c <= c1; c++)
        {
            std::string url = s.tmpl;
            auto rep = [&url](const std::string & a, const std::string & b){ for(size_t p = url.find(a); p != std::string::npos; p = url.find(a,p + b.size())) url.replace(p,a.size(),b); };
            rep("{TileMatrix}",best->id);
            rep("{TileRow}",std::to_string(r));
            rep("{TileCol}",std::to_string(c));
            std::string bytes;
            std::vector<unsigned char> px;
            int iw = 0, ih = 0;
            if(!FHHttpGet(url,bytes,err) || !FHDecodeImage(bytes,px,iw,ih)) continue;
            any = true;
            int ox = (c - c0) * best->tw, oy = (r - r0) * best->th;
            for(int y = 0; y < std::min(ih,best->th); y++)
                std::memcpy(&out.rgba[((size_t)(oy + y) * out.w + ox) * 4],&px[(size_t)(y) * iw * 4],(size_t)(std::min(iw,best->tw)) * 4);
        }
    return any;
}

// a web mercator tile (z, x, y) of the service, reprojected; nullptr when there is nothing
inline std::shared_ptr<Image> FHServiceMercatorTile(const FHServiceTileSource & s, int z, int x, int y)
{
    const double e = 20037508.342789;
    const int N = 256;
    double size = 2.0 * e / (double)(1 << z);
    double mx0 = -e + x * size, my1 = e - y * size;
    //the centers of the cells of the tile in the system of the service
    std::vector<double> px((size_t)(N) * N), py((size_t)(N) * N);
    for(int r = 0; r < N; r++)
        for(int c = 0; c < N; c++)
        {
            px[(size_t)(r) * N + c] = mx0 + (c + 0.5) * size / N;
            py[(size_t)(r) * N + c] = my1 - (r + 0.5) * size / N;
        }
    std::shared_ptr<GeoCoordTransformer> tr = FHThreadTransformer("EPSG:3857",s.crs);
    if(tr) tr->Transform(N * N,px.data(),py.data());
    double x0 = 1e300, x1 = -1e300, y0 = 1e300, y1 = -1e300;
    for(size_t i = 0; i < px.size(); i++)
    {
        if(!std::isfinite(px[i]) || !std::isfinite(py[i]) || std::fabs(px[i]) > 1e15) continue;
        x0 = std::min(x0,px[i]); x1 = std::max(x1,px[i]); y0 = std::min(y0,py[i]); y1 = std::max(y1,py[i]);
    }
    if(!(x1 > x0) || !(y1 > y0)) return nullptr;
    double mx = (x1 - x0) * 0.02, my = (y1 - y0) * 0.02;
    FHServiceImage img;
    if(!FHServiceArea(s,x0 - mx,y0 - my,x1 + mx,y1 + my,N,img) || img.w < 1 || img.h < 1) return nullptr;
    unsigned char * out = (unsigned char *)(std::malloc((size_t)(N) * N * 4));
    if(out == nullptr) return nullptr;
    std::memset(out,0,(size_t)(N) * N * 4);
    for(size_t i = 0; i < px.size(); i++)
    {
        int c = (int)(std::floor((px[i] - img.x0) / (img.x1 - img.x0) * img.w));
        int r = (int)(std::floor((img.y1 - py[i]) / (img.y1 - img.y0) * img.h));
        if(c < 0 || r < 0 || c >= img.w || r >= img.h) continue;
        std::memcpy(out + i * 4,&img.rgba[((size_t)(r) * img.w + c) * 4],4);
    }
    return std::make_shared<Image>(out,4,N,N);
}

#endif // FHSERVICETILES_H
