#ifndef ELEVATIONBUILD_H
#define ELEVATIONBUILD_H

/*
 * The FastFlood elevation model for an area: the global model (Copernicus 30 m by default; another source such as
 * GEM15 by its name) at a resolution that suits the size of the area, national lidar elevation blended in seamlessly
 * where it exists, gaps filled, and optionally:
 *  - the terrain filter (vegetation and buildings removed with downloaded canopy and building heights)
 *  - river enforcement (river beds of the global river network made to fall monotonically: bridges and other
 *    obstacles removed from the beds)
 *  - the hydrological cut (channels opened through roads and embankments)
 *  - the hydrological fill (depressions filled so every cell drains)
 * Each step is a function of its own, used by the elevation programs, the preparation of the flood model and
 * the Elevation tool of the interface (FFBuildElevation runs them in order).
 */

#include <string>
#include <vector>
#include <memory>
#include <functional>
#include <cmath>
#include "map/map.h"
#include "../../geospatial/shape/shapefile.h"
#include "../../geospatial/projtools.h"
#include "datasource.h"
#include "nationaldem.h"
#include "inputhelpers.h"
#include "demprepare.h"
#include "bathymetry.h"
#include "../../algorithms/rasteralgorithms/rasterblend.h"
#include "../../algorithms/rasteralgorithms/datafill.h"
#include "../../algorithms/rasteralgorithms/spread.h"
#include "../../geospatial/map/algorithms.h"
#include "../../web/cogtif/cogtif.h"
#include <set>

//the data fusion terrain filter (an inline function: every unit that uses it includes it)
#include "../../algorithms/filter/dtmfilter.h"

struct FFElevationOptions
{
    double ulx = 0.0, uly = 0.0, brx = 0.0, bry = 0.0;  // longitude and latitude
    std::string detail = "medium";                       // low, medium, high, veryhigh, or a resolution such as 10m
    std::string source = "cop30";                        // the global elevation (cop30; gem15 when it is available)
    bool national = true;                                // blend in national elevation models (resolutions below 35 m)
    bool use_gem15 = true;                               // blend GEM15 COG elevation layer when available
    bool fill_gaps = true;
    int fill_gaps_size = 10;                             // largest gap filled (cells)
    bool dtm = false;                                    // terrain filter
    double dtm_sensitivity = 1.0;
    int dtm_iterations = 200;
    bool rivers = false;                                 // river enforcement
    int river_iterations = 3;
    bool hydrocut = false;
    int hydrocut_iterations = 15;
    bool hydrofill = false;
    bool bathymetry = true;                              // river bathymetry estimate (bathymetry.h)
    double bath_mult = 1.0;                              // multiplier of its depth
    std::string token;
    std::string customurl;
    std::function<void(double, const std::string &)> progress;  // fraction done, what happens now
};

// the resolution for the detail and the size of the area (as fastdem -autodem)
inline void FFElevationResolution(const FFElevationOptions & o, std::string & resolution, float & resolution_size)
{
    resolution = "2.5m";
    resolution_size = 2.5f;
    double factor = 0.6;
    if(o.detail == "veryhigh") factor = 4.0;
    else if(o.detail == "high") factor = 1.5;
    else if(o.detail == "medium") factor = 0.6;
    else if(o.detail == "low") factor = 0.3;
    else
    {
        //a resolution in meters
        resolution = o.detail;
        FFResolutionSizeFromString(resolution,resolution_size);
        return;
    }
    double km = FFDomainSizeKm(nullptr,o.ulx,o.uly,o.brx,o.bry);
    FFSelectDemResolution(km,factor,resolution,resolution_size);
}

// format a 1x1 degree COG tile URL from an NDEM cog_url_template
// (GEM15 uses p/m for +10/-10 deg blocks and w<west_edge>s<south_edge> for the SW corner of the 1x1 deg tile)
inline std::string FFFormatCogTileUrl(const std::string & tmpl, double lon, double lat)
{
    int lon1 = (int)std::floor(lon);
    int lat1 = (int)std::floor(lat);
    int lon10 = (int)std::floor(lon / 10.0) * 10;
    int lat10 = (int)std::floor(lat / 10.0) * 10;
    std::string lat_sign = (lat10 < 0) ? "m" : "p";
    std::string lon_sign = (lon10 < 0) ? "m" : "p";

    std::string out = tmpl;
    auto replaceAll = [&](const std::string & key, const std::string & val)
    {
        size_t pos = 0;
        while((pos = out.find(key, pos)) != std::string::npos)
        {
            out.replace(pos, key.size(), val);
            pos += val.size();
        }
    };
    replaceAll("{lat_sign}", lat_sign);
    replaceAll("{lon_sign}", lon_sign);
    replaceAll("{lat10}", std::to_string(std::abs(lat10)));
    replaceAll("{lon10}", std::to_string(std::abs(lon10)));
    replaceAll("{lon1}", std::to_string(lon1));
    replaceAll("{lat1}", std::to_string(lat1));
    return out;
}

// fetch and mosaic 1x1 degree COG tiles (e.g. GEM15) onto dem's exact grid; returns nullptr if no tiles exist for this area
inline std::shared_ptr<GeoMapf> FFFetchCOGNationalDEM(GeoMapf * dem, const NDEM & d, const std::string & token)
{
    if(dem == nullptr || d.cog_url_template.empty()) return nullptr;

    double ulx = dem->west();
    double uly = dem->north();
    double brx = ulx + (double)dem->nrCols() * dem->cellSizeX();
    double bry = uly + (double)dem->nrRows() * dem->cellSizeY();

    GeoProjection src_crs = dem->GetProjection();
    GeoProjection wgs84 = GeoProjection::GetFromEPSG(4326);
    std::shared_ptr<GeoCoordTransformer> to_wgs = GeoCoordTransformer::GetCoordTransformerSP(src_crs, wgs84);

    double cx[4] = {ulx, brx, ulx, brx};
    double cy[4] = {uly, uly, bry, bry};
    double lon_min = 1e300, lon_max = -1e300, lat_min = 1e300, lat_max = -1e300;
    for(int i = 0; i < 4; i++)
    {
        if(to_wgs)
        {
            LSMVector2 p = to_wgs->Transform(LSMVector2(cx[i], cy[i]));
            cx[i] = p.x;
            cy[i] = p.y;
        }
        lon_min = std::min(lon_min, cx[i]);
        lon_max = std::max(lon_max, cx[i]);
        lat_min = std::min(lat_min, cy[i]);
        lat_max = std::max(lat_max, cy[i]);
    }
    if(!(lon_max > lon_min && lat_max > lat_min)) return nullptr;

    // enumerate candidate 1x1 deg tiles overlapping the domain
    std::set<std::string> urls;
    for(double lon = lon_min; ; lon += 0.5)
    {
        double cl = std::min(lon, lon_max);
        for(double lat = lat_min; ; lat += 0.5)
        {
            double ca = std::min(lat, lat_max);
            urls.insert(FFFormatCogTileUrl(d.cog_url_template, cl, ca));
            if(lat >= lat_max) break;
        }
        if(lon >= lon_max) break;
    }

    FF::coutI << "Checking COG national elevation: " << d.name << " (" << urls.size() << " candidate tile(s))" << std::endl;
    std::vector<std::shared_ptr<GeoMapf>> tile_holders;
    std::vector<GeoMapf *> tile_ptrs;

    for(const std::string & url : urls)
    {
        auto cog = std::make_shared<COG::COGTiff>(url, token);
        if(!cog->Initialize())
        {
            // tile not available (ocean, missing country, etc.) -> skip quietly
            continue;
        }
        FF::coutI << "Loaded COG national elevation tile (" << d.name << "): " << url << std::endl;
        GeoProjection cog_crs = GeoProjection::FromString(cog->GetProjection());
        if(!cog_crs.IsValid()) cog_crs = wgs84;
        std::shared_ptr<GeoCoordTransformer> to_cog = GeoCoordTransformer::GetCoordTransformerSP(src_crs, cog_crs);

        double tx[4] = {ulx, brx, ulx, brx};
        double ty[4] = {uly, uly, bry, bry};
        double dx_min = 1e300, dx_max = -1e300, dy_min = 1e300, dy_max = -1e300;
        for(int i = 0; i < 4; i++)
        {
            if(to_cog)
            {
                LSMVector2 p = to_cog->Transform(LSMVector2(tx[i], ty[i]));
                tx[i] = p.x;
                ty[i] = p.y;
            }
            dx_min = std::min(dx_min, tx[i]);
            dx_max = std::max(dx_max, tx[i]);
            dy_min = std::min(dy_min, ty[i]);
            dy_max = std::max(dy_max, ty[i]);
        }

        double gx0 = cog->GetOriginX();
        double gx1 = gx0 + (double)cog->GetWidth() * cog->GetDx();
        double gy0 = cog->GetOriginY();
        double gy1 = gy0 + (double)cog->GetHeight() * cog->GetDy();
        double tile_xmin = std::min(gx0, gx1), tile_xmax = std::max(gx0, gx1);
        double tile_ymin = std::min(gy0, gy1), tile_ymax = std::max(gy0, gy1);

        double ix_min = std::max(dx_min, tile_xmin);
        double ix_max = std::min(dx_max, tile_xmax);
        double iy_min = std::max(dy_min, tile_ymin);
        double iy_max = std::min(dy_max, tile_ymax);
        if(!(ix_max > ix_min && iy_max > iy_min)) continue;

        double frac_x = (ix_max - ix_min) / std::max(1e-12, dx_max - dx_min);
        double frac_y = (iy_max - iy_min) / std::max(1e-12, dy_max - dy_min);
        int out_w = std::max(4, (int)std::ceil((double)dem->nrCols() * frac_x * 1.25));
        int out_h = std::max(4, (int)std::ceil((double)dem->nrRows() * frac_y * 1.25));

        std::shared_ptr<GeoMapf> reg = cog->GetRegion(ix_min, iy_max, ix_max, iy_min, out_w, out_h, -1, 1);
        if(reg)
        {
            tile_holders.push_back(reg);
            tile_ptrs.push_back(reg.get());
        }
    }

    if(tile_ptrs.empty())
    {
        FF::coutI << "COG national elevation " << d.name << ": no tiles available for this area (skipped)" << std::endl;
        return nullptr;
    }

    std::shared_ptr<GeoMapf> nat(dem->GetCopy());
    nat->setAllMV();
    RasterWarp(nat.get(), tile_ptrs, "bilinear");
    return nat;
}

// national elevation models of the countries in the area, blended into the global one (every country can have two)
inline void FFElevationBlendNational(std::shared_ptr<GeoMapf> dem, const std::string & token, const std::string & customurl, std::vector<std::string> * warnings = nullptr, bool use_gem15 = true)
{
    // 1. Generic COG-style national layers (e.g. GEM15) blended first, before country-specific LiDAR DEMs
    for(const NDEM & d : g_dem_list)
    {
        if(d.country_id != -1 || d.source_type != NDEMSourceType::COGTiles) continue;
        if(d.name == "gem15" && !use_gem15)
        {
            FF::coutI << "Skipping COG national elevation " << d.name << " (-nogem15)" << std::endl;
            continue;
        }
        std::shared_ptr<GeoMapf> nat = FFFetchCOGNationalDEM(dem.get(), d, token);
        if(!nat) continue;
        size_t valid = 0;
        for(int r = 0; r < nat->nrRows(); r++)
        {
            for(int c = 0; c < nat->nrCols(); c++)
            {
                float v = nat->data[r][c];
                if(!pcr::isMV(v) && std::isfinite(v) && v != 0.0f) valid++;
            }
        }
        if(valid > 0)
        {
            FF::coutI << "national elevation " << d.name << ": " << (100.0 * valid/std::max<size_t>(1,(size_t)(nat->nrRows()) * nat->nrCols())) << "% of the area" << std::endl;
            FF::coutI << "merge data seamlessly for ndem: " << d.name << std::endl;
            BlendNationalDEMIntoGlobalDEM(dem.get(), nat.get());
        }
    }

    // 2. Country-specific national elevation models blended afterwards (highest priority)
    std::vector<int> countries = GetPossibleCountryIDS(dem);
    for(int country : countries)
    {
        std::vector<NDEM> found;
        for(const NDEM & d : g_dem_list)
        {
            if(d.country_id == country && found.size() < 2) found.push_back(d);
        }
        for(const NDEM & d : found)
        {
            FF::coutI << "Fetch elevation data for: " << d.name << " , resolution: " << d.highest_res << " meter " << std::endl;
            std::vector<GeoMapf *> nat = FFFetchRTMap(dem.get(),d.name,d.available_levels,token,"bicubic",false,1e-30,customurl,false);
            //(a download without any value is a failed one: usually the token)
            size_t valid = 0;
            if(!nat.empty() && nat[0] != nullptr)
            {
                for(int r = 0; r < nat[0]->nrRows(); r++)
                {
                    for(int c = 0; c < nat[0]->nrCols(); c++)
                    {
                        float v = nat[0]->data[r][c];
                        if(!pcr::isMV(v) && std::isfinite(v) && v != 0.0f) valid++;
                    }
                }
            }
            if(!nat.empty() && nat[0] != nullptr && valid == 0)
            {
                std::string w = "The national elevation " + d.name + " came back without values for this area (check the key, or the area is outside its coverage)";
                FF::coutI << w << std::endl;
                if(warnings) warnings->push_back(w);
            }else if(!nat.empty() && nat[0] != nullptr)
            {
                FF::coutI << "national elevation " << d.name << ": " << (100.0 * valid/std::max<size_t>(1,(size_t)(nat[0]->nrRows()) * nat[0]->nrCols())) << "% of the area" << std::endl;
                FF::coutI << "merge data seamlessly for ndem: " << d.name << std::endl;
                BlendNationalDEMIntoGlobalDEM(dem.get(),nat[0]);
            }else
            {
                //(said, not silently left out: usually a missing or wrong key)
                std::string w = "The national elevation " + d.name + " could not be downloaded" + (token.empty()? std::string(" (no key: sign in or set the API key)") : std::string(" (check the key and the connection)"));
                FF::coutI << w << std::endl;
                if(warnings) warnings->push_back(w);
            }
            Safe_Delete_MapVector(nat);
        }
    }
    FFSetNonNormalToMV(dem.get());
}

// the terrain filter (vegetation and buildings removed); false when the canopy or building heights could not be had
inline bool FFElevationDTMFilter(std::shared_ptr<GeoMapf> & dem, double sensitivity, int iterations, const std::string & token, const std::string & customurl)
{
    std::vector<GeoMapf *> bh = FFFetchRTMap(dem.get(),"lu_bh",{10,9},token,"bicubic",false,1e-30,customurl,false);
    std::vector<GeoMapf *> ch = FFFetchRTMap(dem.get(),"lu_ch",{10},token,"bicubic",false,1e-30,customurl,false);
    bool ok = bh.size() == 1 && ch.size() == 1 && bh[0] != nullptr && ch[0] != nullptr;
    if(ok)
    {
        GeoMapf * res = dem->GetCopy();
        do_algo_dtmfilter(dem->data[0],res->data[0],ch[0]->data[0],bh[0]->data[0],res->nrCols(),res->nrRows(),res->cellSizeX(),(float)(sensitivity),iterations);
        dem = std::shared_ptr<GeoMapf>(res);
    }
    Safe_Delete_MapVector(bh);
    Safe_Delete_MapVector(ch);
    return ok;
}

// the river beds of the global river network made to fall monotonically (obstacles in the beds removed); false when the
// rivers could not be had
inline bool FFElevationEnforceRivers(std::shared_ptr<GeoMapf> dem, int iterations, const std::string & token, float zl_ratio = 2.0f)
{
    ShapeFile * rivers = FFFetchPMTiles(dem.get(),"https://pmtiles.fastflood.workers.dev/rivers_v3.pmtiles/{z}/{x}/{y}.mvt",FFVectorLevelsForGrid(dem.get(),{6,7,8,9,10,11,12}),token,1.25,zl_ratio);
    if(rivers == nullptr)
    {
        return false;
    }
    std::shared_ptr<GeoMapf> ref = dem->GetCopySP();
    FFEnforceMonotonicRiverProfiles(dem.get(),ref.get(),rivers,iterations);
    rivers->Destroy();
    delete rivers;
    return true;
}

// all steps in order; nullptr and an error when the elevation could not be had
// (bathymetry: the depth the river bathymetry estimate cut out, when it did, and messages: what was done)
inline std::shared_ptr<GeoMapf> FFBuildElevation(const FFElevationOptions & o, std::string & err, std::vector<std::string> * warnings = nullptr,
                                                std::shared_ptr<GeoMapf> * bathymetry = nullptr, std::vector<std::string> * messages = nullptr)
{
    auto progress = [&o](double f, const std::string & what)
    {
        FF::coutI << what << std::endl;
        if(o.progress) o.progress(f,what);
    };
    auto warn = [warnings](const std::string & w)
    {
        FF::coutI << w << std::endl;
        if(warnings) warnings->push_back(w);
    };
    std::string resolution;
    float resolution_size = 30.0f;
    FFElevationResolution(o,resolution,resolution_size);
    progress(0.05,"Downloading " + o.source + " elevation at " + resolution);
    std::shared_ptr<GeoMapf> dem = FFFetchDEM(o.source,resolution,o.ulx,o.uly,o.brx,o.bry,o.token,o.customurl);
    if(dem == nullptr)
    {
        err = "The " + o.source + " elevation could not be downloaded for this area (sign in, check the connection, or try another source)";
        return nullptr;
    }
    if(o.national && resolution_size < 35.0f)
    {
        progress(0.3,"Blending national elevation models");
        //(the global elevation is still good when this fails, for example without the country map next to the program)
        try
        {
            FFElevationBlendNational(dem,o.token,o.customurl,warnings,o.use_gem15);
        }catch(const std::exception & e)
        {
            warn(std::string("The national elevation models were not blended in: ") + e.what());
        }catch(...)
        {
            warn("The national elevation models were not blended in (the country map country_compress_byte_v3.tif was not found next to the program)");
        }
    }
    if(o.dtm)
    {
        progress(0.45,"Terrain filter (vegetation and buildings)");
        if(!FFElevationDTMFilter(dem,o.dtm_sensitivity,o.dtm_iterations,o.token,o.customurl))
        {
            warn("The terrain filter was skipped: the canopy and building heights could not be downloaded");
        }
    }
    if(o.rivers)
    {
        progress(0.6,"River enforcement");
        if(!FFElevationEnforceRivers(dem,o.river_iterations,o.token))
        {
            warn("River enforcement was skipped: the river network could not be downloaded");
        }
    }
    if(o.hydrocut)
    {
        progress(0.75,"Hydrological cut");
        GeoMapf * cut = DEMFilterHydroCut(dem.get(),o.hydrocut_iterations);
        if(cut != nullptr) dem = std::shared_ptr<GeoMapf>(cut);
    }
    if(o.fill_gaps)
    {
        progress(0.85,"Filling gaps");
        MapDataFill(dem.get(),o.fill_gaps_size,10,true);
    }
    if(o.bathymetry && o.bath_mult > 0.0)
    {
        progress(0.88,"River bathymetry");
        FFBathyOptions bo;
        bo.mult = o.bath_mult;
        bo.token = o.token;
        std::string last;
        bo.log = [&](const std::string & s){ FF_INFO(s); last = s; if(messages) messages->push_back(s); };
        try
        {
            GeoMapf * depth = FFEstimateBathymetry(dem.get(),bo);
            if(depth != nullptr)
            {
                progress(0.9,last);
                if(bathymetry != nullptr) bathymetry->reset(depth);
                else delete depth;
            }else
            {
                //(said, not silently left out: no water polygons, no wide water, or no download)
                warn(last.empty()? std::string("Bathymetry: nothing estimated") : last);
            }
        }catch(...)
        {
            warn("The river bathymetry estimate failed, the elevation is unchanged there");
        }
    }
    if(o.hydrofill)
    {
        progress(0.92,"Hydrological fill");
        dem = std::shared_ptr<GeoMapf>(SpreadMonotonicReconstruct(dem.get(),0.0f,0));
    }
    progress(1.0,"Done");
    return dem;
}

#endif // ELEVATIONBUILD_H
