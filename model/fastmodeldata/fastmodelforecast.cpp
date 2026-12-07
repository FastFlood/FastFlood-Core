#include "fastmodelforecast.h"
#include <cmath>
#include <cstdio>
#include <algorithm>
#include <sstream>
#include "../../algorithms/rasteralgorithms/derivatives.h"
#include "../../io/iogdal.h"
#include "../../geospatial/map/map.h"
#include "../../geospatial/map/algorithms.h"
#include "../../web/cogtif/cogtif.h"
#include "../../common/globalffdataconstants.h"
#include "../../algorithms/rasteralgorithms/datafill.h"
#include "fastmodelclimate.h"
#include "gdal_priv.h"
#include <filesystem>

namespace FFForecast
{

std::string Run::Day() const { char b[16]; std::snprintf(b,sizeof(b),"%04d_%02d_%02d",year,month,day); return b; }
std::string Run::Label() const { char b[32]; std::snprintf(b,sizeof(b),"%04d-%02d-%02d %02d UTC",year,month,day,Hour()); return b; }

static std::time_t TimeGm(int y, int m, int d, int h)
{
    //(days from 1970 by the civil calendar, without the time zone of the computer)
    y -= m <= 2;
    long era = (y >= 0? y : y - 399) / 400;
    long yoe = y - era * 400;
    long doy = (153 * (m + (m > 2? -3 : 9)) + 2) / 5 + d - 1;
    long doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    long days = era * 146097 + doe - 719468;
    return (std::time_t)(days) * 86400 + h * 3600;
}

std::time_t Run::BaseUtc() const { return TimeGm(year,month,day,Hour()); }

static void CivilOf(std::time_t t, int & y, int & m, int & d, int & h)
{
    long days = (long)(std::floor((double)(t) / 86400.0));
    h = (int)((t - (std::time_t)(days) * 86400) / 3600);
    days += 719468;
    long era = (days >= 0? days : days - 146096) / 146097;
    long doe = days - era * 146097;
    long yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    long doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    long mp = (5 * doy + 2) / 153;
    d = (int)(doy - (153 * mp + 2) / 5 + 1);
    m = (int)(mp < 10? mp + 3 : mp - 9);
    y = (int)(yoe + era * 400 + (m <= 2));
}

bool ParseRun(const std::string & text, Run & run)
{
    std::string s;
    for(char ch : text) s.push_back(std::isdigit((unsigned char)(ch))? ch : ' ');
    std::istringstream in(s);
    std::vector<std::string> parts;
    std::string p;
    while(in >> p) parts.push_back(p);
    Run r;
    size_t k = 0;
    if(!parts.empty() && parts[0].size() == 8) { r.year = std::stoi(parts[0].substr(0,4)); r.month = std::stoi(parts[0].substr(4,2)); r.day = std::stoi(parts[0].substr(6,2)); k = 1; }
    else if(parts.size() >= 3 && parts[0].size() == 4) { r.year = std::stoi(parts[0]); r.month = std::stoi(parts[1]); r.day = std::stoi(parts[2]); k = 3; }
    else return false;
    if(k < parts.size())
    {
        int v = std::stoi(parts[k]);
        if(v == 1 || v == 2) r.run = v;
        else if(v == 0) r.run = 1;
        else if(v == 12) r.run = 2;
        else return false;
    }
    if(!r.Valid()) return false;
    run = r;
    return true;
}

std::vector<Run> RunsBefore(std::time_t t, int count)
{
    std::vector<Run> v;
    int y, m, d, h;
    CivilOf(t,y,m,d,h);
    std::time_t day0 = TimeGm(y,m,d,0);
    for(int k = 0; (int)(v.size()) < count && k < count + 2; k++)
    {
        for(int run : {2,1})
        {
            std::time_t base = day0 - (std::time_t)(k) * 86400 + (run == 2? 12 * 3600 : 0);
            if(base > t) continue;
            Run r;
            int hh;
            CivilOf(base,r.year,r.month,r.day,hh);
            r.run = run;
            v.push_back(r);
            if((int)(v.size()) >= count) break;
        }
    }
    return v;
}

const std::vector<std::string> & Variables()
{
    static const std::vector<std::string> v = {"u10","v10","speed","direction","t2m","rain","rain_acc","rain_24h"};
    return v;
}
bool IsVariable(const std::string & var) { const auto & v = Variables(); return std::find(v.begin(),v.end(),var) != v.end(); }
std::string Unit(const std::string & var)
{
    if(var == "u10" || var == "v10" || var == "speed") return "m/s";
    if(var == "direction") return "degrees (from)";
    if(var == "t2m") return "C";
    if(var == "rain") return "mm/h";
    return "mm";
}

static bool IsRain(const std::string & var) { return var.rfind("rain",0) == 0; }

std::string RelPath(const Run & run, const std::string & var)
{
    std::string base = "forecast/";
    std::string tail = run.Day() + "/" + std::to_string(run.run) + "/";
    if(var == "u10") return base + "wind/" + tail + "ecmwf_wind_10u_cog.tif";
    if(var == "v10") return base + "wind/" + tail + "ecmwf_wind_10v_cog.tif";
    if(var == "t2m") return base + "temp/" + tail + "ecmwf_temp_2m_cog.tif";
    if(IsRain(var)) return base + "ensq/" + tail + "ecmwf_ensq_cog.tif";
    return "";
}

const std::vector<double> & BandHours(const std::string & var)
{
    static const std::vector<double> six = {0,6,12,18,24,30,36,42,48,54,60,66,72};
    static const std::vector<double> ens = {0,3,6,9,12,15,18,21,24,27,30,33,36,39,42,45,48,51,54,57,60,63,66,69,72,75,78,81,84,87,90,93,96,99,
                                            102,105,108,111,114,117,120,123,126,129,132,135,138,141,144,150,156,162,168,174,180,192,204,210,216,222,228,234,240};
    return IsRain(var)? ens : six;
}

int Band(const std::string & var, size_t step) { return IsRain(var)? (int)(step) * 3 + 2 : (int)(step) + 1; }

RegionReader CogReader(const std::string & token, const std::string & customurl)
{
    return [token,customurl](const std::string & path, int band, double x0, double y0, double x1, double y1, std::string & err) -> std::shared_ptr<GeoMapf>
    {
        auto read = [&](const std::string & url, const std::string & tok) -> std::shared_ptr<GeoMapf>
        {
            COG::COGTiff cog(url,tok);
            if(!cog.Initialize()) return nullptr;
            double dx = std::abs(cog.GetDx()), dy = std::abs(cog.GetDy());
            if(dx <= 0.0) dx = 0.25;
            if(dy <= 0.0) dy = 0.25;
            int w = std::max(2,(int)(std::ceil((x1 - x0) / dx))), h = std::max(2,(int)(std::ceil((y1 - y0) / dy)));
            std::shared_ptr<GeoMapf> m = cog.GetRegion(x0,y1,x1,y0,w,h,0,band);
            if(m && m->projectionstring().empty()) m->SetProjection(GeoProjection::GetFromEPSG(4326));
            return m;
        };
        std::shared_ptr<GeoMapf> m;
        try
        {
            if(path.rfind("http",0) == 0) m = read(path,"");
            else m = read(FFCogUrl(g_cog_base_url,customurl,path,token),token);
            //(the rain: also the public copy of the website, DD_MM_YYYY_0R.tif)
            if(!m && path.find("forecast/ensq/") == 0)
            {
                int y = 0, mo = 0, d = 0, r = 0;
                if(std::sscanf(path.c_str(),"forecast/ensq/%d_%d_%d/%d/",&y,&mo,&d,&r) == 4)
                {
                    char u[160];
                    std::snprintf(u,sizeof(u),"https://ensq-cogtif.fastflood.org/%02d_%02d_%04d_%02d.tif",d,mo,y,r);
                    m = read(u,"");
                }
            }
        }catch(...)
        {
            m = nullptr;
        }
        if(!m) err = "Could not read " + path + " (band " + std::to_string(band) + "): not there yet, no connection, or no access (data token)";
        return m;
    };
}

RegionReader FolderReader(const std::string & folder)
{
    return [folder](const std::string & path, int band, double x0, double y0, double x1, double y1, std::string & err) -> std::shared_ptr<GeoMapf>
    {
        std::string rel = path.rfind("forecast/",0) == 0? path.substr(9) : path;
        std::string file = (std::filesystem::path(folder) / rel).string();
        GDALDataset * ds = (GDALDataset *)(GDALOpen(file.c_str(),GA_ReadOnly));
        if(ds == nullptr) { err = "No file " + file; return nullptr; }
        std::shared_ptr<GeoMapf> out;
        double gt[6];
        if(ds->GetGeoTransform(gt) == CE_None && band >= 1 && band <= ds->GetRasterCount())
        {
            int W = ds->GetRasterXSize(), H = ds->GetRasterYSize();
            int c0 = std::clamp((int)(std::floor((x0 - gt[0]) / gt[1])),0,W - 1), c1 = std::clamp((int)(std::ceil((x1 - gt[0]) / gt[1])),0,W - 1);
            int r0 = std::clamp((int)(std::floor((y1 - gt[3]) / gt[5])),0,H - 1), r1 = std::clamp((int)(std::ceil((y0 - gt[3]) / gt[5])),0,H - 1);
            int w = c1 - c0 + 1, h = r1 - r0 + 1;
            std::vector<float> buf((size_t)(w) * h);
            GDALRasterBand * b = ds->GetRasterBand(band);
            int has = 0;
            double nd = b->GetNoDataValue(&has);
            if(b->RasterIO(GF_Read,c0,r0,w,h,buf.data(),w,h,GDT_Float32,0,0) == CE_None)
            {
                out = std::make_shared<GeoMapf>(MaskedRaster<float>(h,w,gt[3] + r0 * gt[5],gt[0] + c0 * gt[1],gt[1],gt[5]),GeoProjection::GetFromEPSG(4326).GetWKT(),"");
                for(int r = 0; r < h; r++) for(int c = 0; c < w; c++)
                {
                    float v = buf[(size_t)(r) * w + c];
                    if((has && v == (float)(nd)) || !std::isfinite(v)) pcr::setMV(out->data[r][c]); else out->data[r][c] = v;
                }
            }
        }
        GDALClose(ds);
        if(!out) err = "Could not read band " + std::to_string(band) + " of " + file;
        return out;
    };
}

// a band of the region of the reference map (with a margin), warped to its grid
static std::shared_ptr<GeoMapf> BandOn(GeoMapf * ref, const std::string & path, int band, const RegionReader & reader, std::string & err)
{
    FFLngLatBox b = MapLngLatBox(*ref,0.5);
    double m = 0.5;
    std::shared_ptr<GeoMapf> r = reader(path,band,std::max(-180.0,b.min_lng - m),std::max(-90.0,b.min_lat - m),std::min(180.0,b.max_lng + m),std::min(90.0,b.max_lat + m),err);
    if(!r) return nullptr;
    for(int i = 0; i < r->nrRows(); i++) for(int j = 0; j < r->nrCols(); j++) { float v = r->data[i][j]; if(!std::isfinite(v) || v < -1e20f || v > 1e20f) pcr::setMV(r->data[i][j]); }
    MapDataFill(r.get(),std::max(r->nrRows(),r->nrCols()),10,false);
    std::shared_ptr<GeoMapf> w(RasterWarpGetCopy(ref,r.get(),"bilinear"));
    if(!w) { err = "Could not warp " + path + " to the grid"; return nullptr; }
    MapDataFill(w.get(),std::max(w->nrRows(),w->nrCols()),10,false);
    return w;
}

// a variable that is in a file, linear between its bands
static std::shared_ptr<GeoMapf> Interpolated(GeoMapf * ref, const Run & run, const std::string & var, double hour, const RegionReader & reader, std::string & err)
{
    const std::vector<double> & hs = BandHours(var);
    double h = std::clamp(hour,hs.front(),hs.back());
    size_t i = 0;
    while(i + 1 < hs.size() && hs[i + 1] < h) i++;
    size_t j = std::min(i + 1,hs.size() - 1);
    double w = j == i || hs[j] <= hs[i]? 0.0 : (h - hs[i]) / (hs[j] - hs[i]);
    if(w <= 1e-9) j = i;
    if(w >= 1.0 - 1e-9) { i = j; w = 0.0; }
    std::string path = RelPath(run,var);
    std::shared_ptr<GeoMapf> a = BandOn(ref,path,Band(var,i),reader,err);
    if(!a) return nullptr;
    if(j == i) return a;
    std::shared_ptr<GeoMapf> b = BandOn(ref,path,Band(var,j),reader,err);
    if(!b) return nullptr;
    for(int r = 0; r < a->nrRows(); r++) for(int c = 0; c < a->nrCols(); c++)
    {
        float x = a->data[r][c], y = b->data[r][c];
        if(pcr::isMV(x) || pcr::isMV(y)) { pcr::setMV(a->data[r][c]); continue; }
        a->data[r][c] = (float)((1.0 - w) * x + w * y);
    }
    return a;
}

std::shared_ptr<GeoMapf> Field(GeoMapf * ref, const Run & run, const std::string & var, double hour, const RegionReader & reader, std::string & err)
{
    if(ref == nullptr) { err = "No grid for the forecast"; return nullptr; }
    if(!IsVariable(var)) { err = "No forecast variable " + var + " (u10, v10, speed, direction, t2m, rain, rain_acc, rain_24h)"; return nullptr; }
    if(var == "speed" || var == "direction")
    {
        std::shared_ptr<GeoMapf> u = Interpolated(ref,run,"u10",hour,reader,err);
        std::shared_ptr<GeoMapf> v = u? Interpolated(ref,run,"v10",hour,reader,err) : nullptr;
        if(!u || !v) return nullptr;
        for(int r = 0; r < u->nrRows(); r++) for(int c = 0; c < u->nrCols(); c++)
        {
            float a = u->data[r][c], b = v->data[r][c];
            if(pcr::isMV(a) || pcr::isMV(b)) { pcr::setMV(u->data[r][c]); continue; }
            if(var == "speed") u->data[r][c] = std::sqrt(a * a + b * b);
            else
            {
                //(the direction the wind comes from, clockwise from the north)
                double d = std::atan2(-a,-b) * 180.0 / 3.14159265358979;
                u->data[r][c] = (float)(d < 0? d + 360.0 : d);
            }
        }
        return u;
    }
    if(!IsRain(var)) return Interpolated(ref,run,var,hour,reader,err);
    //(the rain: the median accumulation in m, to mm; never decreasing)
    auto acc = [&](double h) -> std::shared_ptr<GeoMapf>
    {
        if(h <= 0.0) { std::shared_ptr<GeoMapf> z(ref->GetCopy0()); return z; }
        std::shared_ptr<GeoMapf> m = Interpolated(ref,run,var,h,reader,err);
        if(m) for(int r = 0; r < m->nrRows(); r++) for(int c = 0; c < m->nrCols(); c++) if(!pcr::isMV(m->data[r][c])) m->data[r][c] = std::max(0.0f,m->data[r][c] * 1000.0f);
        return m;
    };
    const std::vector<double> & hs = BandHours(var);
    double h0 = hour, h1 = hour;
    if(var == "rain_acc") h0 = 0.0;
    else if(var == "rain_24h") h0 = std::max(0.0,hour - 24.0);
    else
    {
        //(the step that holds the hour)
        double hh = std::clamp(hour,hs.front(),hs.back());
        size_t i = 0;
        while(i + 1 < hs.size() && hs[i + 1] <= hh) i++;
        if(i + 1 >= hs.size()) i = hs.size() - 2;
        h0 = hs[i]; h1 = hs[i + 1];
    }
    std::shared_ptr<GeoMapf> b = acc(h1);
    if(!b) return nullptr;
    std::shared_ptr<GeoMapf> a = acc(h0);
    if(!a) return nullptr;
    double len = var == "rain"? std::max(1e-6,h1 - h0) : 1.0;
    for(int r = 0; r < b->nrRows(); r++) for(int c = 0; c < b->nrCols(); c++)
    {
        float x = a->data[r][c], y = b->data[r][c];
        if(pcr::isMV(x) || pcr::isMV(y)) { pcr::setMV(b->data[r][c]); continue; }
        b->data[r][c] = (float)(std::max(0.0,(double)(y) - x) / len);
    }
    return b;
}

bool LatestRun(const RegionReader & reader, Run & run, std::string & err, std::time_t now, double lng, double lat)
{
    if(now == 0) now = std::time(nullptr);
    //(a run is there some hours after its time)
    for(const Run & r : RunsBefore(now,8))
    {
        std::string e;
        std::shared_ptr<GeoMapf> m = reader(RelPath(r,"u10"),1,lng - 0.5,lat - 0.5,lng + 0.5,lat + 0.5,e);
        if(m) { run = r; return true; }
    }
    err = "No ECMWF forecast run found in the last days (check the connection and the data token)";
    return false;
}

bool ResolveRun(const std::string & text, const RegionReader & reader, Run & run, std::string & err, double lng, double lat)
{
    std::string t;
    for(char ch : text) if(!std::isspace((unsigned char)(ch))) t.push_back((char)(std::tolower((unsigned char)(ch))));
    if(t.empty() || t == "latest" || t == "last" || t == "now") return LatestRun(reader,run,err,0,lng,lat);
    if(!ParseRun(text,run)) { err = "Not a forecast run: " + text + " (latest, or a date with the run: 2026_11_23/1, 2026-11-23T12)"; return false; }
    return true;
}

std::vector<double> ParseHours(const std::string & text)
{
    std::vector<double> v;
    std::string s = text;
    double a = 0, b = 0, st = 0;
    if(std::sscanf(s.c_str(),"%lf-%lf:%lf",&a,&b,&st) == 3 && st > 0)
    {
        for(double h = a; h <= b + 1e-9; h += st) v.push_back(h);
        return v;
    }
    std::replace(s.begin(),s.end(),',',' ');
    std::replace(s.begin(),s.end(),';',' ');
    std::istringstream in(s);
    double x;
    while(in >> x) v.push_back(x);
    return v;
}

}
