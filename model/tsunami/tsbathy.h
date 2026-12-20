#ifndef TSBATHY_H
#define TSBATHY_H

/*
 * The sea floor of a tsunami model: global bathymetry merged with the elevation of the land.
 *
 *  - ETOPO 2022 (NOAA NCEI, 15 arc seconds, bedrock and ice surface relief of land and sea, GeoTIFF tiles of 15 x 15
 *    degrees named by their north-west corner): the tiles of an area are read over the network as windows (the blocks
 *    of the cloud optimized GeoTIFFs over the area, nothing else is downloaded) and warped onto the grid of the model. The address can be another
 *    copy of the tiles (a mirror, a folder): -bathyurl with {NS}{lat}{EW}{lon}, or any raster (GEBCO, a survey) with
 *    -bathy
 *  - the merge with the elevation of the land (one's own model, a downloaded one): where the elevation is a value above
 *    the sea it stays; the sea is where it has no value, or is at or below the sea level and connected to the open sea
 *    through such cells (lakes and polders stay). There the bathymetry is used, never above -min_depth, and within a
 *    band along the coast (a few cells, at least blend_m) its depth is eased from the coast, so the coast of the
 *    elevation model is the coast of the model and no step or wall is made where the two meet
 *  - where neither has a value: the bathymetry, else the cell is left out of the model
 *
 * Elevations positive up, relative to the still water level of the model (0 m); a vertical datum: both EGM2008 here.
 */

#include <vector>
#include <string>
#include <cmath>
#include <algorithm>
#include <cstdio>
#include <queue>
#include <cstdint>

namespace ts
{

// the tiles of ETOPO 2022 (15 arc seconds, surface) that cover an area: their addresses
inline std::vector<std::string> EtopoTiles(double west, double south, double east, double north,
                                           const std::string & tmpl = "https://www.ngdc.noaa.gov/mgg/global/relief/ETOPO2022/data/15s/15s_surface_elev_gtif/ETOPO_2022_v1_15s_{NW}_surface.tif")
{
    std::vector<std::string> urls;
    auto fl = [](double v) { return (int)(std::floor(v / 15.0)) * 15; };
    int lat_top0 = fl(north) + 15, lat_top1 = fl(south) + 15;
    for(int lt = std::min(90,lat_top0); lt >= std::max(-75,lat_top1); lt -= 15)
    {
        for(int ln = fl(west); ln <= fl(east); ln += 15)
        {
            int lon = ln;
            while(lon < -180) lon += 360;
            while(lon >= 180) lon -= 360;
            char nw[16];
            std::snprintf(nw,sizeof(nw),"%c%02d%c%03d",lt >= 0? 'N' : 'S',std::abs(lt),lon >= 0? 'E' : 'W',std::abs(lon));
            std::string u = tmpl;
            size_t p = u.find("{NW}");
            if(p != std::string::npos) u.replace(p,4,nw);
            urls.push_back(u);
        }
    }
    return urls;
}

struct MergeReport { long sea = 0, land = 0, bathy_only = 0, left_out = 0, coast_band = 0; };

// merges the elevation of the land (land, NaN where it has no value) with the bathymetry (bathy, NaN where none), both
// on the grid nr x nc with cells of cell meters, into z (NaN: outside the model)
inline MergeReport MergeBathymetry(int nr, int nc, double cell, const std::vector<float> & land, const std::vector<float> & bathy,
                                   std::vector<double> & z, double min_depth = 0.5, double blend_m = 0.0)
{
    MergeReport rep;
    size_t n = (size_t)(nr) * nc;
    z.assign(n,NAN);
    auto ok = [](float v) { return std::isfinite(v) && v > -1e10f && v < 1e10f; };
    //the sea of the elevation model: no value, or at or below 0 and connected to the edge of the grid (or to a cell
    //without value) through such cells
    std::vector<uint8_t> sea(n,0);
    std::queue<size_t> q;
    // a cell is low when its elevation, or without one its bathymetry, is at or below the sea level; a cell with
    // neither is sea when it has no value at all, so the open sea outside both still connects
    auto low = [&](size_t i) { return ok(land[i])? land[i] <= 0.0f : (!ok(bathy[i]) || bathy[i] <= 0.0f); };
    for(int r = 0; r < nr; r++) for(int c = 0; c < nc; c++)
    {
        size_t i = (size_t)(r) * nc + c;
        bool edge = r == 0 || c == 0 || r == nr - 1 || c == nc - 1;
        if((!ok(land[i]) && low(i)) || (edge && low(i))) { sea[i] = 1; q.push(i); }
    }
    while(!q.empty())
    {
        size_t i = q.front(); q.pop();
        int r = (int)(i / nc), c = (int)(i % nc);
        const int dr[4] = {1,-1,0,0}, dc[4] = {0,0,1,-1};
        for(int k = 0; k < 4; k++)
        {
            int rr = r + dr[k], cc = c + dc[k];
            if(rr < 0 || cc < 0 || rr >= nr || cc >= nc) continue;
            size_t j = (size_t)(rr) * nc + cc;
            if(!sea[j] && low(j)) { sea[j] = 1; q.push(j); }
        }
    }
    //the distance (cells) of the sea to the land of the elevation model (a two-pass chamfer distance)
    std::vector<float> dist(n,1e9f);
    for(size_t i = 0; i < n; i++) if(!sea[i] && ok(land[i])) dist[i] = 0.0f;
    const float d1 = 1.0f, d2 = 1.41421f;
    for(int r = 0; r < nr; r++) for(int c = 0; c < nc; c++)
    {
        size_t i = (size_t)(r) * nc + c;
        if(c > 0) dist[i] = std::min(dist[i],dist[i - 1] + d1);
        if(r > 0) { dist[i] = std::min(dist[i],dist[i - nc] + d1); if(c > 0) dist[i] = std::min(dist[i],dist[i - nc - 1] + d2); if(c < nc - 1) dist[i] = std::min(dist[i],dist[i - nc + 1] + d2); }
    }
    for(int r = nr - 1; r >= 0; r--) for(int c = nc - 1; c >= 0; c--)
    {
        size_t i = (size_t)(r) * nc + c;
        if(c < nc - 1) dist[i] = std::min(dist[i],dist[i + 1] + d1);
        if(r < nr - 1) { dist[i] = std::min(dist[i],dist[i + nc] + d1); if(c < nc - 1) dist[i] = std::min(dist[i],dist[i + nc + 1] + d2); if(c > 0) dist[i] = std::min(dist[i],dist[i + nc - 1] + d2); }
    }
    double band = std::max(blend_m / std::max(1e-9,cell),4.0);   // cells
    bool any_land = false;
    for(size_t i = 0; i < n; i++) if(!sea[i]) { any_land = true; break; }
    for(size_t i = 0; i < n; i++)
    {
        bool hb = ok(bathy[i]);
        if(!sea[i])
        {
            // land: the elevation model, else the land of the bathymetry; inland water stays as it is
            if(ok(land[i])) { z[i] = land[i]; rep.land++; }
            else if(hb) { z[i] = bathy[i]; rep.land++; }
            else rep.left_out++;
            continue;
        }
        if(!hb)
        {
            // the sea of the elevation model without bathymetry: a flat floor at the sea level minus the minimum depth
            if(ok(land[i])) { z[i] = std::min((double)(land[i]),-min_depth); rep.sea++; }
            else rep.left_out++;
            continue;
        }
        double b = std::min((double)(bathy[i]),-min_depth);
        // near the coast of the elevation model: from min_depth at the coast to the bathymetry over the band, never
        // shallower than the elevation model says the sea is
        if(any_land && dist[i] < band)
        {
            double f = std::clamp((double)(dist[i]) / band,0.0,1.0);
            f = f * f * (3.0 - 2.0 * f);
            double coast = ok(land[i])? std::min((double)(land[i]),-min_depth) : -min_depth;
            b = std::min(coast,(1.0 - f) * coast + f * b);
            rep.coast_band++;
        }
        z[i] = b;
        if(ok(land[i])) rep.sea++; else rep.bathy_only++;
    }
    return rep;
}

}

#endif
