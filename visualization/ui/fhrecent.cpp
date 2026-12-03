// Recent projects and files with their pictures, and the last session (fhrecent.h)
#include "fhrecent.h"
#include <mutex>
#include <fstream>
#include <filesystem>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <set>
#include "json/json.hpp"
#include "gdal_priv.h"
#include "ogrsf_frmts.h"
#include "../../util/platform/executablepath.h"
#include "../../util/platform/generalsettingsmanager.h"
#include "../../common/registry/clitools.h"
#include "../../common/threading/background.h"
#include "../../external/nanovg/stb_image_write.h"

namespace fs = std::filesystem;

namespace
{

const size_t kMaxRecent = 16;
const int kThumbSide = 320;

std::mutex & RecentMutex()
{
    static std::mutex m;
    return m;
}

fs::path RecentFile()
{
    return fs::path(getExecutableDirectory()) / "recent.json";
}

nlohmann::json ReadRecent()
{
    std::ifstream f(RecentFile(),std::ios::binary);
    nlohmann::json j = nlohmann::json::object();
    if(f.good())
    {
        try { f >> j; } catch(...) { j = nlohmann::json::object(); }
    }
    if(!j.is_object()) j = nlohmann::json::object();
    return j;
}

void WriteRecent(const nlohmann::json & j)
{
    std::error_code ec;
    fs::path p = RecentFile(), t = p;
    t += ".tmp";
    {
        std::ofstream f(t,std::ios::binary | std::ios::trunc);
        if(!f.good()) return;
        f << j.dump(1);
    }
    fs::rename(t,p,ec);
}

long long Now()
{
    return (long long)(std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count());
}

std::string Normal(const std::string & path)
{
    std::error_code ec;
    fs::path p = fs::absolute(fs::path(path),ec);
    return (ec? fs::path(path) : p).lexically_normal().generic_string();
}

// is a path inside a folder
bool Inside(const std::string & path, const std::string & dir)
{
    if(dir.empty()) return false;
    std::string a = Normal(path), b = Normal(dir);
#if defined(_WIN32)
    std::transform(a.begin(),a.end(),a.begin(),::tolower);
    std::transform(b.begin(),b.end(),b.begin(),::tolower);
#endif
    if(!b.empty() && b.back() != '/') b += '/';
    return a.rfind(b,0) == 0;
}

// --- the pictures of files --------------------------------------------------------------------------------------------

struct Canvas
{
    int w = 0, h = 0;
    std::vector<unsigned char> px;    // RGBA
    void Init(int ww, int hh, unsigned char r, unsigned char g, unsigned char b, unsigned char a)
    {
        w = ww; h = hh;
        px.assign((size_t)(w) * h * 4,0);
        for(size_t i = 0; i < (size_t)(w) * h; i++) { px[i * 4] = r; px[i * 4 + 1] = g; px[i * 4 + 2] = b; px[i * 4 + 3] = a; }
    }
    void Dot(int x, int y, unsigned char r, unsigned char g, unsigned char b)
    {
        if(x < 0 || y < 0 || x >= w || y >= h) return;
        unsigned char * q = &px[((size_t)(y) * w + x) * 4];
        q[0] = r; q[1] = g; q[2] = b; q[3] = 255;
    }
    void Line(double x0, double y0, double x1, double y1, unsigned char r, unsigned char g, unsigned char b)
    {
        int n = (int)(std::ceil(std::max(std::fabs(x1 - x0),std::fabs(y1 - y0)))) + 1;
        if(n > 4 * (w + h)) n = 4 * (w + h);
        for(int i = 0; i <= n; i++)
        {
            double t = n > 0? (double)(i) / n : 0.0;
            Dot((int)(x0 + (x1 - x0) * t),(int)(y0 + (y1 - y0) * t),r,g,b);
        }
    }
};

// a colour ramp for one band (from low, dark green, to high, light)
void Ramp(double t, unsigned char & r, unsigned char & g, unsigned char & b)
{
    static const double stops[][3] = {{38,84,124},{42,157,143},{138,177,125},{233,196,106},{244,162,97},{231,111,81}};
    t = std::clamp(t,0.0,1.0) * 5.0;
    int i = std::min(4,(int)(t));
    double f = t - i;
    r = (unsigned char)(stops[i][0] + (stops[i + 1][0] - stops[i][0]) * f);
    g = (unsigned char)(stops[i][1] + (stops[i + 1][1] - stops[i][1]) * f);
    b = (unsigned char)(stops[i][2] + (stops[i + 1][2] - stops[i][2]) * f);
}

bool RasterThumbnail(GDALDataset * ds, Canvas & cv)
{
    int W = ds->GetRasterXSize(), H = ds->GetRasterYSize(), nb = ds->GetRasterCount();
    if(W <= 0 || H <= 0 || nb <= 0) return false;
    double sc = (double)(kThumbSide) / std::max(W,H);
    int w = std::max(1,(int)(W * std::min(1.0,sc))), h = std::max(1,(int)(H * std::min(1.0,sc)));
    cv.Init(w,h,0,0,0,0);
    bool rgb = nb >= 3 && ds->GetRasterBand(1)->GetRasterDataType() == GDT_Byte;
    if(rgb)
    {
        std::vector<unsigned char> band((size_t)(w) * h);
        for(int k = 0; k < 3; k++)
        {
            if(ds->GetRasterBand(k + 1)->RasterIO(GF_Read,0,0,W,H,band.data(),w,h,GDT_Byte,0,0) != CE_None) return false;
            for(size_t i = 0; i < band.size(); i++) { cv.px[i * 4 + k] = band[i]; cv.px[i * 4 + 3] = 255; }
        }
        return true;
    }
    GDALRasterBand * b = ds->GetRasterBand(1);
    std::vector<float> v((size_t)(w) * h);
    if(b->RasterIO(GF_Read,0,0,W,H,v.data(),w,h,GDT_Float32,0,0) != CE_None) return false;
    int has_nd = 0;
    double nd = b->GetNoDataValue(&has_nd);
    std::vector<float> ok;
    ok.reserve(v.size());
    auto valid = [&](float x) { return std::isfinite(x) && !(has_nd && (double)(x) == (double)((float)(nd))) && x > -1e30f && x < 1e30f; };
    for(float x : v) if(valid(x)) ok.push_back(x);
    if(ok.empty()) return false;
    std::sort(ok.begin(),ok.end());
    double lo = ok[(size_t)(0.02 * (ok.size() - 1))], hi = ok[(size_t)(0.98 * (ok.size() - 1))];
    if(hi <= lo) { lo = ok.front(); hi = ok.back(); }
    if(hi <= lo) hi = lo + 1.0;
    //(the colour, with a light relief from the differences of the values: rasters are mostly elevations and depths)
    for(int y = 0; y < h; y++) for(int x = 0; x < w; x++)
    {
        size_t i = (size_t)(y) * w + x;
        if(!valid(v[i])) continue;
        unsigned char r, g, bb;
        Ramp((v[i] - lo) / (hi - lo),r,g,bb);
        double sh = 0.0;
        if(x > 0 && y > 0 && valid(v[i - 1]) && valid(v[i - w])) sh = std::clamp(((v[i] - v[i - 1]) + (v[i] - v[i - w])) / (hi - lo) * 6.0,-0.25,0.25);
        cv.px[i * 4] = (unsigned char)(std::clamp(r * (1.0 + sh),0.0,255.0));
        cv.px[i * 4 + 1] = (unsigned char)(std::clamp(g * (1.0 + sh),0.0,255.0));
        cv.px[i * 4 + 2] = (unsigned char)(std::clamp(bb * (1.0 + sh),0.0,255.0));
        cv.px[i * 4 + 3] = 255;
    }
    return true;
}

void DrawGeometry(const OGRGeometry * g, Canvas & cv, const OGREnvelope & e, double s, double ox, double oy)
{
    if(g == nullptr) return;
    auto X = [&](double x) { return ox + (x - e.MinX) * s; };
    auto Y = [&](double y) { return oy + (e.MaxY - y) * s; };
    const unsigned char r = 37, gg = 99, b = 235;
    switch(wkbFlatten(g->getGeometryType()))
    {
        case wkbPoint:
        {
            const OGRPoint * p = g->toPoint();
            int px = (int)(X(p->getX())), py = (int)(Y(p->getY()));
            for(int dy = -1; dy <= 1; dy++) for(int dx = -1; dx <= 1; dx++) cv.Dot(px + dx,py + dy,r,gg,b);
            break;
        }
        case wkbLineString:
        case wkbLinearRing:
        {
            const OGRLineString * l = g->toLineString();
            for(int i = 1; i < l->getNumPoints(); i++) cv.Line(X(l->getX(i - 1)),Y(l->getY(i - 1)),X(l->getX(i)),Y(l->getY(i)),r,gg,b);
            break;
        }
        case wkbPolygon:
        {
            const OGRPolygon * p = g->toPolygon();
            DrawGeometry(p->getExteriorRing(),cv,e,s,ox,oy);
            for(int i = 0; i < p->getNumInteriorRings(); i++) DrawGeometry(p->getInteriorRing(i),cv,e,s,ox,oy);
            break;
        }
        case wkbMultiPoint:
        case wkbMultiLineString:
        case wkbMultiPolygon:
        case wkbGeometryCollection:
        {
            const OGRGeometryCollection * c = g->toGeometryCollection();
            for(int i = 0; i < c->getNumGeometries(); i++) DrawGeometry(c->getGeometryRef(i),cv,e,s,ox,oy);
            break;
        }
        default:
            break;
    }
}

bool VectorThumbnail(GDALDataset * ds, Canvas & cv)
{
    OGREnvelope e;
    bool any = false;
    for(int i = 0; i < ds->GetLayerCount(); i++)
    {
        OGREnvelope le;
        if(ds->GetLayer(i)->GetExtent(&le,TRUE) == OGRERR_NONE) { if(!any) e = le; else e.Merge(le); any = true; }
    }
    if(!any) return false;
    double dw = std::max(e.MaxX - e.MinX,1e-12), dh = std::max(e.MaxY - e.MinY,1e-12);
    int w = kThumbSide, h = (int)(kThumbSide * 0.625);
    double s = 0.9 * std::min(w / dw,h / dh);
    double ox = (w - dw * s) * 0.5, oy = (h - dh * s) * 0.5;
    cv.Init(w,h,241,245,249,255);
    size_t n = 0;
    for(int i = 0; i < ds->GetLayerCount() && n < 100000; i++)
    {
        OGRLayer * l = ds->GetLayer(i);
        l->ResetReading();
        OGRFeature * f;
        while((f = l->GetNextFeature()) != nullptr && n < 100000)
        {
            DrawGeometry(f->GetGeometryRef(),cv,e,s,ox,oy);
            OGRFeature::DestroyFeature(f);
            n++;
        }
    }
    return true;
}

// makes the picture of a file (in the background)
void MakeFileThumbnail(const std::string & path, const std::string & out)
{
    GDALDataset * ds = (GDALDataset *)(GDALOpenEx(path.c_str(),GDAL_OF_RASTER | GDAL_OF_VECTOR | GDAL_OF_READONLY,nullptr,nullptr,nullptr));
    if(ds == nullptr) return;
    Canvas cv;
    bool ok = false;
    try
    {
        ok = ds->GetRasterCount() > 0? RasterThumbnail(ds,cv) : VectorThumbnail(ds,cv);
    }catch(...)
    {
        ok = false;
    }
    GDALClose(ds);
    if(!ok || cv.w <= 0) return;
    std::error_code ec;
    fs::create_directories(fs::path(out).parent_path(),ec);
    std::string tmp = out + ".tmp.png";
    if(stbi_write_png(tmp.c_str(),cv.w,cv.h,4,cv.px.data(),cv.w * 4) != 0)
    {
        fs::rename(tmp,out,ec);
    }
}

}

std::vector<FHRecentEntry> FHRecent(const std::string & kind)
{
    std::lock_guard<std::mutex> lock(RecentMutex());
    nlohmann::json j = ReadRecent();
    std::vector<FHRecentEntry> v;
    if(j.contains(kind) && j[kind].is_array())
    {
        for(const auto & e : j[kind])
        {
            if(!e.is_object() || !e.contains("path") || !e["path"].is_string()) continue;
            FHRecentEntry r;
            r.path = e["path"].get<std::string>();
            r.time = e.value("time",0LL);
            v.push_back(r);
        }
    }
    std::sort(v.begin(),v.end(),[](const FHRecentEntry & a, const FHRecentEntry & b) { return a.time > b.time; });
    return v;
}

void FHRecentAdd(const std::string & kind, const std::string & path)
{
    if(path.empty()) return;
    std::string p = Normal(path);
    std::lock_guard<std::mutex> lock(RecentMutex());
    nlohmann::json j = ReadRecent();
    nlohmann::json list = nlohmann::json::array();
    list.push_back({{"path",p},{"time",Now()}});
    if(j.contains(kind) && j[kind].is_array())
    {
        for(const auto & e : j[kind])
        {
            if(list.size() >= kMaxRecent) break;
            if(e.is_object() && e.value("path",std::string()) != p) list.push_back(e);
        }
    }
    j[kind] = list;
    WriteRecent(j);
}

void FHRecentForget(const std::string & kind, const std::string & path)
{
    std::lock_guard<std::mutex> lock(RecentMutex());
    nlohmann::json j = ReadRecent();
    if(!j.contains(kind) || !j[kind].is_array()) return;
    nlohmann::json list = nlohmann::json::array();
    for(const auto & e : j[kind]) if(e.is_object() && e.value("path",std::string()) != path) list.push_back(e);
    j[kind] = list;
    WriteRecent(j);
}

bool FHIsTemporaryOutput(const std::string & path)
{
    std::error_code ec;
    if(Inside(path,fs::temp_directory_path(ec).string())) return true;
    if(Inside(path,CLIRunRoot())) return true;
    if(Inside(path,GeneralSettingsManager::getInstance().getSetting<std::string>("RunsFolder",""))) return true;
    if(Inside(path,GetCommandLineSettings().run_dir)) return true;
    //(the folders of the program itself: its data and the session)
    if(Inside(path,(fs::path(getExecutableDirectory()) / "session").string())) return true;
    return false;
}

std::string FHThumbnailPath(const std::string & path)
{
    //(FNV-1a of the normalized path: the same file always has the same picture)
    std::string p = Normal(path);
#if defined(_WIN32)
    std::transform(p.begin(),p.end(),p.begin(),::tolower);
#endif
    unsigned long long h = 1469598103934665603ULL;
    for(unsigned char c : p) { h ^= c; h *= 1099511628211ULL; }
    char b[32];
    std::snprintf(b,sizeof(b),"%016llx.png",h);
    return (fs::path(getExecutableDirectory()) / "thumbnails" / b).string();
}

void FHRecentFileOpened(const std::string & path)
{
    if(path.empty() || path.find("://") != std::string::npos || path.rfind("fhservice:",0) == 0) return;
    std::error_code ec;
    if(!fs::is_regular_file(fs::path(path),ec) || FHIsTemporaryOutput(path)) return;
    FHRecentAdd("files",path);
    //the picture, when there is none or the file is newer
    std::string out = FHThumbnailPath(path);
    bool make = !fs::exists(out,ec);
    if(!make)
    {
        auto tf = fs::last_write_time(path,ec), tt = fs::last_write_time(out,ec);
        make = !ec && tf > tt;
    }
    if(make)
    {
        std::string p = path;
        FHRunInBackground([p, out]() { MakeFileThumbnail(p,out); },"a picture of a recent file");
    }
}

std::string FHSessionFile()
{
    return (fs::path(getExecutableDirectory()) / "session" / "last_session.fhproj").string();
}

std::string FHSessionThumbnail()
{
    return (fs::path(getExecutableDirectory()) / "session" / "last_session.png").string();
}
