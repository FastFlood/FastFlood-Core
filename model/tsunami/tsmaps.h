#ifndef TSMAPS_H
#define TSMAPS_H

/*
 * The tsunami model (tsmodel.h) on maps: the elevation model is the coastal grid; the bathymetry is merged into it
 * (tsbathy.h); when the source is outside it, or far from it, an ocean grid around both carries the waves to it (in
 * the coordinate system of the elevation model, coarser). Results as maps on the grids of the elevation model and of
 * the ocean grid, frames during the run.
 *
 * The bathymetry comes from a function that fills a map on a grid (fill_bathy: a file or the tiles of ETOPO warped
 * onto it, app/ft_cli/ftbathy.h), or from a constant depth for checks and places without data.
 *
 * A grid in degrees (an elevation model in WGS84) is run in meters of a local equirectangular projection around its
 * centre: a few percent off over a thousand kilometers, which is within what such a screening run is for.
 */

#include "tsmodel.h"
#include "tsbathy.h"
#include "map/map.h"
#include "map/algorithms.h"
#include "geocoordtransform.h"
#include "geoprojection.h"
#include <memory>
#include <string>
#include <functional>

namespace ts
{

struct MapInputs
{
    GeoMapf * dem = nullptr;                               // the elevation of the land (and of the sea, where known)
    std::function<bool(GeoMapf &, std::string &)> fill_bathy;   // fills a map (its grid) with bathymetry, MV where none
    double constant_depth = 0.0;                           // > 0: the sea is this deep beyond the coast (no bathymetry)
    double min_depth = 0.5, blend_m = 0.0;
    Source src;
    GeoMapf * displacement = nullptr;                      // a map of the vertical change of the sea floor (m), for kind Displacement
    Settings st;                                           // duration <= 0: from the travel time
    int nest = -1;                                         // -1: when the source needs it, 0: never, 1: always
    double ocean_cell = 0.0;                               // m (0: from the size of the ocean grid)
    double ocean_margin_km = 0.0;                          // around the source and the coastal grid (0: auto)
};

struct MapResults
{
    std::unique_ptr<GeoMapf> wave_max, inundation, speed_max, arrival, initial, elevation, floor;
    std::unique_ptr<GeoMapf> ocean_wave_max, ocean_arrival, ocean_elevation;
    Results res;
    std::string error, log;
    bool ok = false;
};

namespace detail
{
// the frame of the model: map coordinates to meters, longitude and latitude to the map
struct Frame
{
    bool geo = false;
    double lon0 = 0, lat0 = 0, kx = 1, ky = 1;
    std::shared_ptr<GeoCoordTransformer> to_map;      // WGS84 to the map (projected maps)
    std::shared_ptr<GeoCoordTransformer> to_wgs;      // the map to WGS84
    void ToMap(double lon, double lat, double & x, double & y) const
    {
        if(geo) { x = lon; y = lat; return; }
        double a = lon, b = lat;
        if(to_map) to_map->Transform(1,&a,&b);
        x = a; y = b;
    }
    void ToWgs(double x, double y, double & lon, double & lat) const
    {
        if(geo) { lon = x; lat = y; return; }
        double a = x, b = y;
        if(to_wgs) to_wgs->Transform(1,&a,&b);
        lon = a; lat = b;
    }
    // map coordinates to the meters of the model
    double MX(double x) const { return geo? (x - lon0) * kx : x; }
    double MY(double y) const { return geo? (y - lat0) * ky : y; }
    Grid GridOf(const GeoMapf & m) const
    {
        Grid g;
        g.nr = m.nrRows(); g.nc = m.nrCols();
        g.x0 = MX(m.west()); g.y0 = MY(m.north());
        g.dx = m.cellSizeX() * (geo? kx : 1.0); g.dy = m.cellSizeY() * (geo? ky : 1.0);
        Frame f = *this;
        g.to_grid = [f](double lon, double lat, double & x, double & y) { double a, b; f.ToMap(lon,lat,a,b); x = f.MX(a); y = f.MY(b); };
        return g;
    }
};

inline bool Ok(float v) { return !pcr::isMV(v) && std::isfinite(v) && v > -1e10f && v < 1e10f; }

inline std::vector<float> Values(const GeoMapf & m)
{
    std::vector<float> v((size_t)(m.nrRows()) * m.nrCols(),NAN);
    for(int r = 0; r < m.nrRows(); r++) for(int c = 0; c < m.nrCols(); c++) { float x = m.data[r][c]; if(Ok(x)) v[(size_t)(r) * m.nrCols() + c] = x; }
    return v;
}

inline std::unique_ptr<GeoMapf> MapOf(const GeoMapf & ref, const std::vector<float> & v)
{
    std::unique_ptr<GeoMapf> m(ref.GetCopy0());
    for(int r = 0; r < m->nrRows(); r++) for(int c = 0; c < m->nrCols(); c++)
    {
        float x = v.empty()? NAN : v[(size_t)(r) * m->nrCols() + c];
        if(std::isfinite(x)) m->data[r][c] = x; else pcr::setMV(m->data[r][c]);
    }
    return m;
}
inline std::unique_ptr<GeoMapf> MapOf(const GeoMapf & ref, const std::vector<double> & v)
{
    std::vector<float> f(v.begin(),v.end());
    return MapOf(ref,f);
}

// an empty map (all MV) in the coordinate system of ref
inline std::unique_ptr<GeoMapf> EmptyMap(const GeoMapf & ref, int nr, int nc, double west, double north, double cx, double cy)
{
    std::unique_ptr<GeoMapf> m(new GeoMapf(nullptr,nc,nr,(float)(north),(float)(west),(float)(cx),(float)(cy),ref.projectionstring()));
    m->setnorth(north); m->setwest(west);
    m->setcellSizeX(cx); m->setcellSizeY(cy);
    for(int r = 0; r < nr; r++) for(int c = 0; c < nc; c++) pcr::setMV(m->data[r][c]);
    return m;
}

// the merged elevation of a grid: land of the map dem (or warped onto it), bathymetry from the inputs
inline bool MergeOnGrid(const MapInputs & in, const GeoMapf & grid, const std::vector<float> & land, double cell_m,
                        std::vector<double> & z, std::string & log, std::string & err)
{
    int nr = grid.nrRows(), nc = grid.nrCols();
    std::vector<float> bathy((size_t)(nr) * nc,NAN);
    bool have = false;
    if(in.fill_bathy)
    {
        std::unique_ptr<GeoMapf> b(grid.GetCopy0());
        for(int r = 0; r < nr; r++) for(int c = 0; c < nc; c++) pcr::setMV(b->data[r][c]);
        std::string e;
        if(in.fill_bathy(*b,e))
        {
            bathy = Values(*b);
            long n = 0;
            for(float v : bathy) if(std::isfinite(v)) n++;
            have = n > 0;
            log += "bathymetry: " + std::to_string(n) + " of " + std::to_string(bathy.size()) + " cells; ";
        }else log += "bathymetry: " + e + "; ";
    }
    if(!have && in.constant_depth > 0.0)
    {
        // a constant depth: the sea of the elevation model, and where it has no value, at that depth
        for(size_t i = 0; i < bathy.size(); i++) if(!std::isfinite(land[i]) || land[i] <= 0.0f) bathy[i] = (float)(-in.constant_depth);
        have = true;
        log += "a sea of " + std::to_string((int)(in.constant_depth)) + " m (no bathymetry); ";
    }
    if(!have)
    {
        // the elevation model may have its own sea floor: a few meters below the sea at least
        float lo = 0.0f;
        for(float v : land) if(std::isfinite(v)) lo = std::min(lo,v);
        if(lo > -5.0f) { err = "No bathymetry: give -bathy (a file or a depth in m) or -d_bathy, or an elevation model with the sea floor"; return false; }
        log += "the sea floor of the elevation model; ";
    }
    MergeReport rep = MergeBathymetry(nr,nc,cell_m,land,bathy,z,in.min_depth,in.blend_m > 0.0? in.blend_m : 4.0 * cell_m);
    log += "merged: " + std::to_string(rep.land) + " land, " + std::to_string(rep.sea + rep.bathy_only) + " sea cells (" + std::to_string(rep.coast_band) + " eased along the coast)";
    if(rep.left_out > 0) log += ", " + std::to_string(rep.left_out) + " without data left out";
    log += "; ";
    return true;
}
}

// the grid of a map in the meters of the model (a map in degrees: a local equirectangular projection around its centre),
// with the place of longitudes and latitudes on it
inline Grid GridOfMap(GeoMapf & m)
{
    detail::Frame fr;
    GeoProjection proj = m.GetProjection();
    fr.geo = !proj.IsValid() || proj.IsGeneric() || !proj.IsProjected();
    if(fr.geo)
    {
        fr.lon0 = m.west() + 0.5 * m.nrCols() * m.cellSizeX(); fr.lat0 = m.north() + 0.5 * m.nrRows() * m.cellSizeY();
        fr.kx = 111320.0 * std::cos(fr.lat0 * TS_DEG); fr.ky = 110540.0;
    }else
    {
        GeoProjection wgs = GeoProjection::GetFromEPSG(4326);
        fr.to_map = GeoCoordTransformer::GetCoordTransformerSP(wgs,proj);
        fr.to_wgs = GeoCoordTransformer::GetCoordTransformerSP(proj,wgs);
    }
    return fr.GridOf(m);
}

inline MapResults RunOnMaps(MapInputs in, const std::function<bool(double, const std::string &)> & progress = nullptr,
                            const std::function<void(double, int, const mp::MPSolver &, const GeoMapf &)> & frame = nullptr)
{
    MapResults out;
    if(in.dem == nullptr) { out.error = "No elevation model"; return out; }
    GeoMapf & dem = *in.dem;
    //the frame
    detail::Frame fr;
    GeoProjection proj = dem.GetProjection();
    fr.geo = !proj.IsValid() || proj.IsGeneric() || !proj.IsProjected();
    if(fr.geo && (std::fabs(dem.west()) > 360.0 || std::fabs(dem.north()) > 90.0)) { out.error = "The elevation model has no coordinate system (or is not in WGS84 degrees)"; return out; }
    double cxm = dem.west() + 0.5 * dem.nrCols() * dem.cellSizeX(), cym = dem.north() + 0.5 * dem.nrRows() * dem.cellSizeY();
    if(fr.geo)
    {
        fr.lon0 = cxm; fr.lat0 = cym;
        fr.kx = 111320.0 * std::cos(cym * TS_DEG); fr.ky = 110540.0;
    }else
    {
        GeoProjection wgs = GeoProjection::GetFromEPSG(4326);
        fr.to_map = GeoCoordTransformer::GetCoordTransformerSP(wgs,proj);
        fr.to_wgs = GeoCoordTransformer::GetCoordTransformerSP(proj,wgs);
    }
    //the coastal grid
    ModelGrid coast;
    coast.g = fr.GridOf(dem);
    double cell = std::fabs(coast.g.dx);
    std::vector<float> land = detail::Values(dem);
    std::string err;
    if(!detail::MergeOnGrid(in,dem,land,cell,coast.z,out.log,err)) { out.error = err; return out; }
    //the source and whether it needs an ocean grid
    double slon, slat;
    in.src.Place(slon,slat);
    double sx, sy;
    coast.g.to_grid(slon,slat,sx,sy);
    double reach = 0.0;      // m: the size of the source
    if(in.src.kind == SourceKind::Earthquake) { Quake q = in.src.quake; q.Complete(); reach = 0.5 * std::max(q.length_km,q.width_km) * 1e3; }
    else if(in.src.kind == SourceKind::Crater) reach = 3.0 * in.src.crater.radius;
    else if(in.src.kind == SourceKind::Landslide) reach = 2.0 * in.src.slide.radius;
    else if(in.src.kind == SourceKind::Displacement && in.displacement != nullptr)
    {
        // a map of the displacement: the source is the area it covers
        GeoMapf & d = *in.displacement;
        GeoProjection dp = d.GetProjection();
        detail::Frame df;
        df.geo = !dp.IsValid() || dp.IsGeneric() || !dp.IsProjected();
        if(!df.geo) df.to_wgs = GeoCoordTransformer::GetCoordTransformerSP(dp,GeoProjection::GetFromEPSG(4326));
        double x0 = 1e300, x1 = -1e300, y0 = 1e300, y1 = -1e300;
        for(int k = 0; k < 4; k++)
        {
            double lon, lat, x, y;
            df.ToWgs(d.west() + (k % 2) * d.nrCols() * d.cellSizeX(),d.north() + (k / 2) * d.nrRows() * d.cellSizeY(),lon,lat);
            coast.g.to_grid(lon,lat,x,y);
            x0 = std::min(x0,x); x1 = std::max(x1,x); y0 = std::min(y0,y); y1 = std::max(y1,y);
        }
        sx = 0.5 * (x0 + x1); sy = 0.5 * (y0 + y1);
        reach = 0.5 * std::max(x1 - x0,y1 - y0);
    }
    double gx0 = coast.g.x0, gx1 = coast.g.x0 + coast.g.nc * coast.g.dx, gy0 = coast.g.y0 + coast.g.nr * coast.g.dy, gy1 = coast.g.y0;
    if(gx0 > gx1) std::swap(gx0,gx1);
    if(gy0 > gy1) std::swap(gy0,gy1);
    //(a source with its middle in the coastal grid runs there: its open edges let the waves out; a source outside it,
    // or one much larger than it, needs the ocean grid)
    bool inside = sx >= gx0 && sx <= gx1 && sy >= gy0 && sy <= gy1 && 2.0 * reach < 1.5 * std::max(gx1 - gx0,gy1 - gy0);
    bool nest = in.nest == 1 || (in.nest < 0 && !inside && in.src.kind != SourceKind::Displacement);
    //the duration: the travel time at the speed of 2 km of water, and an hour of waves after it
    double dist = std::hypot(std::clamp(sx,gx0,gx1) - sx,std::clamp(sy,gy0,gy1) - sy);
    if(in.st.duration <= 0.0) in.st.duration = std::clamp(dist / std::sqrt(9.81 * 2000.0) + 3600.0,1800.0,6.0 * 3600.0);
    ModelGrid ocean;
    std::unique_ptr<GeoMapf> omap;
    if(nest)
    {
        double margin = in.ocean_margin_km > 0.0? in.ocean_margin_km * 1e3 : std::max(50e3,0.25 * std::hypot(gx1 - gx0,gy1 - gy0));
        double ox0 = std::min(gx0,sx - reach) - margin, ox1 = std::max(gx1,sx + reach) + margin;
        double oy0 = std::min(gy0,sy - reach) - margin, oy1 = std::max(gy1,sy + reach) + margin;
        double ext = std::max(ox1 - ox0,oy1 - oy0);
        double oc = in.ocean_cell > 0.0? in.ocean_cell : std::max(2.0 * cell,ext / 600.0);
        oc = std::max(oc,2.0 * cell);
        int onc = std::max(8,(int)(std::ceil((ox1 - ox0) / oc))), onr = std::max(8,(int)(std::ceil((oy1 - oy0) / oc)));
        // in map units
        double sxm = fr.geo? 1.0 / fr.kx : 1.0, sym = fr.geo? 1.0 / fr.ky : 1.0;
        double west = fr.geo? fr.lon0 + ox0 * sxm : ox0, north = fr.geo? fr.lat0 + oy1 * sym : oy1;
        omap = detail::EmptyMap(dem,onr,onc,west,north,oc * sxm,-oc * sym);
        // the land of the elevation model on it: the mean of its cells
        std::unique_ptr<GeoMapf> dw(RasterWarpGetCopy(omap.get(),in.dem,"average"));
        std::vector<float> oland = detail::Values(*dw);
        ocean.g = fr.GridOf(*omap);
        if(!detail::MergeOnGrid(in,*omap,oland,oc,ocean.z,out.log,err)) { out.error = "ocean grid: " + err; return out; }
        char b[200];
        std::snprintf(b,sizeof(b),"ocean grid %d x %d of %.0f m, the coastal grid %d x %d of %.0f m; ",onr,onc,oc,coast.g.nr,coast.g.nc,cell);
        out.log += b;
    }
    //a map of the displacement: on the grids (bilinear), the source takes the values of the grid it is run on
    std::vector<float> disp_coast, disp_ocean;
    if(in.src.kind == SourceKind::Displacement)
    {
        if(in.displacement == nullptr) { out.error = "No displacement map"; return out; }
        auto onto = [&](GeoMapf & grid)
        {
            std::unique_ptr<GeoMapf> t(grid.GetCopy0());
            for(int r = 0; r < t->nrRows(); r++) for(int c = 0; c < t->nrCols(); c++) pcr::setMV(t->data[r][c]);
            std::unique_ptr<GeoMapf> w(RasterWarpGetCopy(t.get(),in.displacement,"bilinear"));
            std::vector<float> v = detail::Values(*w);
            for(float & x : v) if(!std::isfinite(x)) x = 0.0f;
            return v;
        };
        disp_coast = onto(dem);
        if(nest) disp_ocean = onto(*omap);
        int cnr = coast.g.nr, cnc = coast.g.nc;
        in.src.displacement = [&disp_coast,&disp_ocean,cnr,cnc](const Grid & g, int r, int c)
        {
            const std::vector<float> & v = (g.nr == cnr && g.nc == cnc)? disp_coast : disp_ocean;
            size_t i = (size_t)(r) * g.nc + c;
            return i < v.size()? (double)(v[i]) : 0.0;
        };
    }
    auto fr_cb = [&](double t, int which, const mp::MPSolver & s) { if(frame) frame(t,which,s,which == 1 && omap? *omap : dem); };
    out.res = Run(coast,nest? &ocean : nullptr,in.src,in.st,progress,frame? std::function<void(double, int, const mp::MPSolver &)>(fr_cb) : nullptr);
    if(!out.res.error.empty()) { out.error = out.res.error; return out; }
    out.wave_max = detail::MapOf(dem,out.res.wave_max);
    out.inundation = detail::MapOf(dem,out.res.inundation);
    out.speed_max = detail::MapOf(dem,out.res.speed_max);
    out.arrival = detail::MapOf(dem,out.res.arrival);
    out.initial = detail::MapOf(dem,out.res.initial);
    out.elevation = detail::MapOf(dem,coast.z);
    out.floor = detail::MapOf(dem,out.res.floor);
    if(nest)
    {
        std::vector<float> oa = out.res.ocean_arrival;
        for(float & v : oa) if(std::isfinite(v)) v /= 60.0f;
        out.ocean_wave_max = detail::MapOf(*omap,out.res.ocean_wave_max);
        out.ocean_arrival = detail::MapOf(*omap,oa);
        out.ocean_elevation = detail::MapOf(*omap,ocean.z);
    }
    out.ok = true;
    return out;
}

}

#endif
