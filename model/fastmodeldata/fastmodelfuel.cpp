#include "fastmodelfuel.h"
#include <cmath>
#include <algorithm>
#include <map>
#include <mutex>
#include <ctime>
#include "../../algorithms/rasteralgorithms/derivatives.h"
#include "../../io/iogdal.h"
#include "../../geospatial/map/map.h"
#include "../../geospatial/map/algorithms.h"
#include "../../web/cogtif/cogtif.h"
#include "../../common/globalffdataconstants.h"
#include "../../algorithms/rasteralgorithms/datafill.h"
#include "../../algorithms/fire/firespread.h"
#include "fastmodelclimate.h"

namespace FFFuel
{

bool FetchFuelClimate(const std::shared_ptr<GeoMapf> & ref, const std::string & token, const std::string & customurl,
                      std::shared_ptr<GeoMapf> & precip, std::shared_ptr<GeoMapf> & tmean, std::shared_ptr<GeoMapf> & dry_summer, std::string & err)
{
    if(!ref) { err = "No grid"; return false; }
    //(after a failure the data is not asked again for some minutes: no waiting on every run without a connection)
    static std::mutex mtx;
    static std::map<std::string,std::time_t> failed;
    std::string key = token + "|" + customurl;
    {
        std::lock_guard<std::mutex> l(mtx);
        auto it = failed.find(key);
        if(it != failed.end() && std::time(nullptr) - it->second < 600) { err = "The WorldClim normals could not be read a moment ago"; return false; }
    }
    auto fail = [&](const std::string & e) { std::lock_guard<std::mutex> l(mtx); failed[key] = std::time(nullptr); err = e; return false; };
    FFLngLatBox b = MapLngLatBox(*ref,0.5);
    double m = 0.05, x0 = b.min_lng - m, x1 = b.max_lng + m, y0 = b.min_lat - m, y1 = b.max_lat + m;
    //(the 12 months of a file, warped to the grid)
    auto months = [&](const std::string & rel, std::vector<std::shared_ptr<GeoMapf>> & out) -> bool
    {
        std::string url = FFCogUrl(g_cog_base_url,customurl,rel,token);
        //(one header, then the 12 bands: no connection fails at once)
        std::vector<std::shared_ptr<GeoMapf>> got;
        try
        {
            COG::COGTiff cog(url,token);
            if(!cog.Initialize()) return false;
            double dx = std::abs(cog.GetDx()), dy = std::abs(cog.GetDy());
            if(dx <= 0) dx = 1.0 / 120.0;
            if(dy <= 0) dy = 1.0 / 120.0;
            int w = std::max(2,(int)(std::ceil((x1 - x0) / dx))), h = std::max(2,(int)(std::ceil((y1 - y0) / dy)));
            double sc = std::max(1.0,std::max(w,h) / 1000.0);
            for(int band = 1; band <= 12; band++)
            {
                std::shared_ptr<GeoMapf> r = cog.GetRegion(x0,y1,x1,y0,std::max(2,(int)(w / sc)),std::max(2,(int)(h / sc)),-1,band);
                if(!r) return false;
                if(r->projectionstring().empty()) r->SetProjection(GeoProjection::GetFromEPSG(4326));
                got.push_back(r);
            }
        }catch(...) { return false; }
        for(auto & r : got)
        {
            for(int i = 0; i < r->nrRows(); i++) for(int j = 0; j < r->nrCols(); j++) { float v = r->data[i][j]; if(!std::isfinite(v) || v < -1e4f || v > 1e5f) pcr::setMV(r->data[i][j]); }
            MapDataFill(r.get(),std::max(r->nrRows(),r->nrCols()),10,false);
            std::shared_ptr<GeoMapf> w(RasterWarpGetCopy(ref.get(),r.get(),"bilinear"));
            if(!w) return false;
            MapDataFill(w.get(),std::max(w->nrRows(),w->nrCols()),10,false);
            out.push_back(w);
        }
        return true;
    };
    std::vector<std::shared_ptr<GeoMapf>> p, t;
    if(!months("worldclim/wc2.1_30s_prec_12m_cog.tif",p) || !months("worldclim/wc2.1_30s_tavg_12m_cog.tif",t))
    {
        return fail("Could not read the WorldClim monthly normals (check the connection and the data token)");
    }
    precip = std::shared_ptr<GeoMapf>(ref->GetCopy0());
    tmean = std::shared_ptr<GeoMapf>(ref->GetCopy0());
    dry_summer = std::shared_ptr<GeoMapf>(ref->GetCopy0());
    for(int r = 0; r < ref->nrRows(); r++) for(int c = 0; c < ref->nrCols(); c++)
    {
        double pm[12], tm[12];
        for(int k = 0; k < 12; k++) { float a = p[(size_t)k]->data[r][c], b = t[(size_t)k]->data[r][c]; pm[k] = pcr::isMV(a)? NAN : a; tm[k] = pcr::isMV(b)? NAN : b; }
        fhalg::FuelClimate k = fhalg::FuelClimateOf(pm,tm);
        if(!std::isfinite(k.precip)) { pcr::setMV(precip->data[r][c]); pcr::setMV(tmean->data[r][c]); pcr::setMV(dry_summer->data[r][c]); continue; }
        precip->data[r][c] = (float)(k.precip);
        tmean->data[r][c] = (float)(k.temp);
        dry_summer->data[r][c] = k.dry_summer? 1.0f : 0.0f;
    }
    return true;
}

std::shared_ptr<GeoMapf> FuelModelMap(const std::shared_ptr<GeoMapf> & lu, const std::shared_ptr<GeoMapf> & precip, const std::shared_ptr<GeoMapf> & tmean, const std::shared_ptr<GeoMapf> & dry)
{
    if(!lu) return nullptr;
    std::shared_ptr<GeoMapf> out(lu->GetCopy0());
    auto at = [](const std::shared_ptr<GeoMapf> & m, int r, int c) { if(!m || r >= m->nrRows() || c >= m->nrCols()) return (double)(NAN); float v = m->data[r][c]; return pcr::isMV(v)? (double)(NAN) : (double)(v); };
    for(int r = 0; r < lu->nrRows(); r++) for(int c = 0; c < lu->nrCols(); c++)
    {
        float v = lu->data[r][c];
        if(pcr::isMV(v)) { pcr::setMV(out->data[r][c]); continue; }
        fhalg::FuelClimate k;
        k.precip = at(precip,r,c); k.temp = at(tmean,r,c); k.dry_summer = at(dry,r,c) > 0.5;
        out->data[r][c] = (float)(fhalg::FuelOfLandCover((int)(std::lround(v)),k).code);
    }
    return out;
}

double FlammabilityOfFuel(int code, double curing)
{
    static const double ref = []()
    {
        //(the most intense model under the reference weather, cured)
        double mx = 1.0;
        fhalg::FireMoisture m;
        m.m1 = 0.06; m.m10 = 0.07; m.m100 = 0.08; m.herb = fhalg::HerbMoistureOfCuring(1.0); m.wood = 0.9;
        for(const std::string & id : fhalg::ScottBurganIds()) mx = std::max(mx,fhalg::HeadOf(fhalg::Rothermel(fhalg::ScottBurgan(id),m),5.0 * 0.44704,0,0,0).intensity);
        return mx;
    }();
    fhalg::FuelModel f = fhalg::ScottBurgan(fhalg::FuelIdOfCode(code));
    if(!f.Burns()) return 0.0;
    fhalg::FireMoisture m;
    m.m1 = 0.06; m.m10 = 0.07; m.m100 = 0.08; m.herb = fhalg::HerbMoistureOfCuring(curing); m.wood = 0.9;
    double i = fhalg::HeadOf(fhalg::Rothermel(f,m),5.0 * 0.44704,0,0,0).intensity;
    return std::clamp(std::log10(1.0 + i) / std::log10(1.0 + ref),0.01,1.0);
}

std::shared_ptr<GeoMapf> FlammabilityOfFuelModels(const std::shared_ptr<GeoMapf> & codes, const std::shared_ptr<GeoMapf> & curing_pct)
{
    if(!codes) return nullptr;
    std::shared_ptr<GeoMapf> out(codes->GetCopy0());
    for(int r = 0; r < codes->nrRows(); r++) for(int c = 0; c < codes->nrCols(); c++)
    {
        float v = codes->data[r][c];
        if(pcr::isMV(v)) { pcr::setMV(out->data[r][c]); continue; }
        double cur = 0.8;
        if(curing_pct && r < curing_pct->nrRows() && c < curing_pct->nrCols() && !pcr::isMV(curing_pct->data[r][c])) cur = curing_pct->data[r][c] / 100.0;
        out->data[r][c] = (float)(FlammabilityOfFuel((int)(std::lround(v)),cur));
    }
    return out;
}

}
