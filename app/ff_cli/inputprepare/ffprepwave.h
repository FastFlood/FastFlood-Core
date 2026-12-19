#ifndef FFPREPWAVE_H
#define FFPREPWAVE_H

#include "ffprepcontext.h"
#include "../../../common/defines.h"
#include "../../ft_cli/ftbathy.h"
#include "../../../model/fastflood/windwaves.h"
#include "../../../model/fastmodeldata/fastmodelwind.h"

#include <array>
#include <cmath>
#include <memory>
#include <optional>

/*
 * Flood model input preparation: the waves raised by the wind at the coast (FastWave).
 *
 * -d_wave: the wind of the return period of the storm (ERA5-Land extremes, for the 12 directions it comes from), over the
 * fetch and depth of the sea measured on the global bathymetry (ETOPO 2022) around the area. The direction with the highest
 * waves is the storm. -wavewind, -wavedir, -wavefetch and -wavedepth set the wind, its direction, the fetch or its depth
 * by hand (with -wavewind and -wavefetch nothing is downloaded). The waves break on the depth where they enter the model;
 * what is left enters with the decay of the waves over the land (-wave), and the broken waves raise the sea (wave setup,
 * added to the level of the sea). -wave sets the waves themselves and replaces all of this.
 */

// what the main thread hands to the worker: the grid of the model, coarse, so the worker does not read the elevation
// model while other steps change it
struct FFWaveJob
{
    std::shared_ptr<GeoMapf> grid;   // the elevation of the model on at most 400 x 400 cells
    double return_period = 100.0;
    std::string token, customurl, bathyurl;
    std::optional<double> wind_ms, from_deg, fetch_km, depth_m;
};

inline bool FFPrepWantsWaves(ArgParser & g_parser)
{
    return !g_parser.IsArgSet("wave") && (g_parser.IsArgSet("d_wave") || g_parser.IsArgSet("wavewind"));
}

// the coarse copy of the elevation model (main thread)
inline std::shared_ptr<GeoMapf> FFWaveCoarseGrid(const GeoMapf & dem, int max_cells = 400)
{
    const int f = std::max(1,(int)(std::ceil(std::max(dem.nrRows(),dem.nrCols()) / (double)(max_cells))));
    const int nr = (dem.nrRows() + f - 1) / f, nc = (dem.nrCols() + f - 1) / f;
    auto m = std::make_shared<GeoMapf>(nullptr,nc,nr,(float)(dem.north()),(float)(dem.west()),(float)(dem.cellSizeX() * f),(float)(dem.cellSizeY() * f),dem.projectionstring());
    m->setnorth(dem.north());
    m->setwest(dem.west());
    m->setcellSizeX(dem.cellSizeX() * f);
    m->setcellSizeY(dem.cellSizeY() * f);
    for(int r = 0; r < nr; r++) for(int c = 0; c < nc; c++)
    {
        m->data[r][c] = dem.data[std::min(dem.nrRows() - 1,r * f + f / 2)][std::min(dem.nrCols() - 1,c * f + f / 2)];
    }
    return m;
}

inline std::shared_ptr<FFWaveJob> FFPrepWaveJob(FFPrepContext & ctx)
{
    ArgParser & g_parser = ctx.g_parser;
    FFInputs & g_input = ctx.g_input;
    if(!FFPrepWantsWaves(g_parser) || !g_input.DEM) return nullptr;
    auto job = std::make_shared<FFWaveJob>();
    job->grid = FFWaveCoarseGrid(*g_input.DEM);
    // the storm of the return period of the sea level (-d_ocean), else of the automatic setup
    if(g_parser.IsArgSet("d_ocean")) job->return_period = g_parser.GetValueD("d_ocean",0);
    else if(g_parser.IsArgSet("autohazard")) job->return_period = g_parser.GetValueD("autohazard",5);
    job->return_period = std::clamp(job->return_period,2.0,1000.0);
    job->token = g_input.ff_input_token;
    job->customurl = ctx.customurl;
    if(g_parser.IsArgSet("bathyurl")) job->bathyurl = g_parser.GetValue("bathyurl",0);
    if(g_parser.IsArgSet("wavewind")) job->wind_ms = g_parser.GetValueD("wavewind",0);
    if(g_parser.IsArgSet("wavedir")) job->from_deg = std::fmod(std::fmod(g_parser.GetValueD("wavedir",0),360.0) + 360.0,360.0);
    if(g_parser.IsArgSet("wavefetch")) job->fetch_km = g_parser.GetValueD("wavefetch",0);
    if(g_parser.IsArgSet("wavedepth")) job->depth_m = g_parser.GetValueD("wavedepth",0);
    return job;
}

namespace ffwavedetail
{
// the bathymetry (depth of the sea, > 0) on a grid in degrees around the area, cells of about cell_km
inline bool SeaAround(const GeoMapf & grid, const std::string & bathyurl, double radius_deg, double cell_km, ffwave::DepthGrid & out,
                      double & west, double & north, double & cdeg_x, double & cdeg_y, std::string & err)
{
    double w, s, e, n;
    GeoMapf & g = const_cast<GeoMapf &>(grid);
    if(!FTExtentWGS84(g,w,s,e,n)) { err = "the area has no coordinates in degrees"; return false; }
    const double lat = std::clamp(0.5 * (s + n),-80.0,80.0), lon = 0.5 * (w + e);
    cdeg_y = cell_km / 111.32;
    cdeg_x = cdeg_y / std::cos(lat * 3.14159265358979323846 / 180.0);
    // as many cells from west to east as from north to south: a square of 2 radius_deg of latitude
    const int nr = (int)(std::ceil(2.0 * radius_deg / cdeg_y)), nc = nr;
    north = lat + radius_deg;
    west = lon - 0.5 * nc * cdeg_x;
    GeoMapf m(nullptr,nc,nr,(float)(north),(float)(west),(float)(cdeg_x),(float)(-cdeg_y),GeoProjection::GetFromEPSG(4326).GetWKT());
    m.setnorth(north); m.setwest(west); m.setcellSizeX(cdeg_x); m.setcellSizeY(-cdeg_y);
    for(int r = 0; r < nr; r++) for(int c = 0; c < nc; c++) pcr::setMV(m.data[r][c]);
    std::vector<std::string> paths = FTEtopoPaths(m,bathyurl);
    if(paths.empty()) { err = "no bathymetry tiles for the area"; return false; }
    if(!FTWarpFiles(m,paths,err,"average")) return false;
    out.nr = nr; out.nc = nc; out.cell_m = cell_km * 1000.0;
    out.depth.assign((size_t)(nr) * nc,NAN);
    for(int r = 0; r < nr; r++) for(int c = 0; c < nc; c++)
    {
        float z = m.data[r][c];
        if(!pcr::isMV(z) && std::isfinite(z) && z < 0.0f) out.depth[(size_t)(r) * nc + c] = -z;
    }
    return true;
}

// the depth where the waves enter the model: the median depth of the sea on the edge of the grid (cells that are sea in
// the bathymetry and not land in the elevation model), 0 when the edge has no sea
inline double EntryDepth(const GeoMapf & grid, const std::string & bathyurl)
{
    std::unique_ptr<GeoMapf> mp(grid.GetCopy0());
    GeoMapf & m = *mp;
    for(int r = 0; r < m.nrRows(); r++) for(int c = 0; c < m.nrCols(); c++) pcr::setMV(m.data[r][c]);
    std::vector<std::string> paths = FTEtopoPaths(m,bathyurl);
    std::string err;
    if(paths.empty() || !FTWarpFiles(m,paths,err,"bilinear")) return 0.0;
    std::vector<double> d;
    const int nr = m.nrRows(), nc = m.nrCols();
    for(int r = 0; r < nr; r++) for(int c = 0; c < nc; c++)
    {
        if(r > 1 && c > 1 && r < nr - 2 && c < nc - 2) continue;
        float z = m.data[r][c], land = grid.data[r][c];
        bool sea_here = pcr::isMV(land) || !std::isfinite(land) || land <= 0.0f;
        if(sea_here && !pcr::isMV(z) && std::isfinite(z) && z < 0.0f) d.push_back(-z);
    }
    if(d.empty()) return 0.0;
    std::nth_element(d.begin(),d.begin() + d.size() / 2,d.end());
    return d[d.size() / 2];
}

// the mean wind of a map (cells with a value)
inline double MeanOf(const GeoMapf * m)
{
    if(m == nullptr) return 0.0;
    double s = 0.0, n = 0.0;
    for(int r = 0; r < m->nrRows(); r++) for(int c = 0; c < m->nrCols(); c++)
    {
        float v = m->data[r][c];
        if(!pcr::isMV(v) && std::isfinite(v) && v > 0.0f) { s += v; n += 1.0; }
    }
    return n > 0.0? s / n : 0.0;
}
} // namespace ffwavedetail

// the downloaded extreme winds are winds over the land (ERA5-Land, at 10 m): over the open sea the same storm blows about
// 10 % stronger (less roughness)
constexpr double FF_WAVE_LAND_TO_SEA = 1.1;

// the worker: the wind, the fetch, the waves (writes g_input.waves, and the waves of -wave); false with a message when
// the waves could not be estimated (the run goes on without them)
inline bool FFPrepWaves(const FFWaveJob & job, FFInputs::Waves & out, std::string & err)
{
    using namespace ffwavedetail;
    out = FFInputs::Waves();
    // the directions: the one given, else the 12 directions of the downloaded winds
    std::vector<int> sectors;
    if(job.from_deg) sectors.push_back(GetWindSectorIndexFromAngle(*job.from_deg));
    else for(int i = 0; i < 12; i++) sectors.push_back(i);
    const bool need_wind = !job.wind_ms;
    const bool need_fetch = !job.fetch_km || !job.depth_m;
    if(!need_wind && !need_fetch && !job.from_deg) sectors = {-1};

    std::array<double,12> wind{};
    if(need_wind)
    {
        GetTPool().parallel_for(0,(int)(sectors.size()),[&](int k)
        {
            std::shared_ptr<GeoMapf> w = FetchERA5LGEVWindSpeed(job.grid,job.return_period,sectors[(size_t)(k)],job.token,job.customurl,true,false);
            wind[(size_t)(sectors[(size_t)(k)])] = FF_WAVE_LAND_TO_SEA * MeanOf(w.get());
        });
    }
    if(FFRunStopped()) { err = "stopped"; return false; }

    ffwave::DepthGrid sea;
    int r0 = 0, c0 = 0;
    if(need_fetch)
    {
        double west, north, cx, cy;
        if(!SeaAround(*job.grid,job.bathyurl,2.5,2.0,sea,west,north,cx,cy,err)) return false;
        double w, s, e, n;
        FTExtentWGS84(*job.grid,w,s,e,n);
        r0 = (int)((north - 0.5 * (s + n)) / cy);
        c0 = (int)((0.5 * (w + e) - west) / cx);
        if(!ffwave::NearestSea(sea,r0,c0)) { err = "there is no sea within 250 km of the area"; return false; }
    }

    for(int sector : sectors)
    {
        const double from = job.from_deg? *job.from_deg : (sector >= 0? sector * 30.0 + 15.0 : -1.0);
        const double u = job.wind_ms? *job.wind_ms : wind[(size_t)(std::max(0,sector))];
        ffwave::Fetch f;
        if(need_fetch) f = ffwave::FetchAt(sea,r0,c0,from);
        if(job.fetch_km) { f.fetch_m = *job.fetch_km * 1000.0; f.open = false; }
        if(job.depth_m) f.depth_m = *job.depth_m;
        ffwave::Waves wv = ffwave::WindWaves(u,f.fetch_m,f.depth_m);
        if(wv.height_m > out.offshore_h || !out.set)
        {
            out.set = true;
            out.wind_ms = u;
            out.from_deg = from;
            out.fetch_km = f.fetch_m / 1000.0;
            out.depth_m = f.depth_m;
            out.fetch_open = f.open;
            out.offshore_h = wv.height_m;
            out.period_s = wv.period_s;
        }
    }
    if(!out.set || out.offshore_h <= 0.0)
    {
        err = need_wind? "no wind data for the area" : "no fetch (give -wavefetch, or -d_wave for the bathymetry)";
        out.set = false;
        return false;
    }
    // breaking where the waves enter the model
    out.coast_depth_m = need_fetch || !job.bathyurl.empty()? EntryDepth(*job.grid,job.bathyurl) : 0.0;
    out.coast_h = ffwave::BreakingHeight(out.offshore_h,out.coast_depth_m);
    out.setup_m = ffwave::WaveSetup(out.coast_h);
    return true;
}

// -d_wave, -wavewind (worker thread)
inline int FFPrepWorkerWave(FFPrepContext & ctx, std::shared_ptr<FFWaveJob> job)
{
    if(!job) return 0;
    FFInputs::Waves w;
    std::string err;
    if(!FFPrepWaves(*job,w,err))
    {
        FF::coutE << "The waves of the wind could not be estimated (" << err << "), the run goes on without waves" << std::endl;
        return 0;
    }
    ctx.g_input.waves = w;
    FF::coutI << "Wind waves: wind " << w.wind_ms << " m/s from " << w.from_deg << " degrees over " << (w.fetch_open? "at least " : "") << w.fetch_km
              << " km of sea, " << w.depth_m << " m deep: waves of " << w.offshore_h << " m and " << w.period_s << " s; " << w.coast_h
              << " m where they enter the model (" << w.coast_depth_m << " m deep), raising the sea by " << w.setup_m << " m" << std::endl;
    return 0;
}

// after the workers: the waves enter the model (as -wave), and their setup raises the sea
inline int FFPrepWaveBoundary(FFPrepContext & ctx)
{
    FFInputs & g_input = ctx.g_input;
    if(!g_input.waves.set || ctx.g_parser.IsArgSet("wave")) return FF_PREP_CONTINUE;
    g_input.do_wave = true;
    g_input.wave_h = g_input.waves.coast_h;
    g_input.wave_freq = g_input.waves.period_s > 0.0? 1.0 / g_input.waves.period_s : 0.1;
    g_input.do_ocean_boundary = true;
    g_input.ocean_boundary_value += g_input.waves.setup_m;
    return FF_PREP_CONTINUE;
}

#endif // FFPREPWAVE_H
