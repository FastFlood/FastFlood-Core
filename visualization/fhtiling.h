#ifndef FHTILING_H
#define FHTILING_H

/*
 * Tiled runs
 *
 * A model or a function runs on overlapping tiles of a large area, and the results of the tiles are blended into one map
 * per output (written as cloud optimized geotiffs as well):
 *  - single: one grid of tiles of size_km, neighbouring tiles overlap by a fraction of the tile size (overlap),
 *  - ab: two grids, grid B shifted by half the distance between the tiles, so the edges of the tiles of one grid lie in
 *    the middle of the tiles of the other. The tiles of each grid are blended, then the two grids are combined (the
 *    maximum where both have a value, or their weighted mean).
 * Within a grid a tile has a weight that goes smoothly (smoothstep) from the edge of the tile to 1 over the overlap
 * distance, so there are no seams where tiles meet.
 *
 * Tiles are made for an area (longitude and latitude: the tiles and the mosaic are in web mercator, the tile size in
 * kilometers on the ground), or for input maps (the tiles are cut from the maps, the mosaic is on the grid of the first
 * map). A tile can give any number of output maps; the outputs are matched by name over the tiles, so a flood run with
 * water height, velocity and discharge gives three blended maps.
 *
 * Any tool can run tiled when it has an area (the automatic hazard models) or a map as input (filters, terrain tools,
 * script functions that take and give maps), see FHToolTileKind and FHRunToolTiled. A tiling is described by a short
 * text, for example "ab", "single; size=10" or "ab; size=25; overlap=0.1; blend=smooth; combine=max".
 */

#include <string>
#include <vector>
#include <map>
#include <memory>
#include <mutex>
#include <thread>
#include <atomic>
#include <functional>
#include <filesystem>
#include <algorithm>
#include <sstream>
#include <cmath>
#include <cstdio>
#include <cctype>
#include <chrono>
#include "ogr_spatialref.h"
#include "../geospatial/map/map.h"
#include "../geospatial/geoprojection.h"
#include "../geospatial/shape/boundingbox.h"
#include "../io/iogdal.h"
#include "../common/registry/toolregistry.h"
#include "../common/registry/clitools.h"
#include "../scripting/extensions/scriptregistry.h"

constexpr double FH_TILE_PI = 3.14159265358979323846;

// --- the settings of a tiled run ------------------------------------------------------------------------------------------

struct FHTiling
{
    std::string mode = "ab";            // none, single or ab
    double size_km = 25.0;              // size of a tile (km on the ground)
    double overlap = 0.10;              // overlap of neighbouring tiles, and the width of the blending (fraction of a tile)
    double offset = 0.5;                // shift of grid B (fraction of the distance between tiles)
    std::string blend = "smooth";       // smooth, linear, or none (the value of the tile with the largest weight)
    std::string combine = "max";        // the two grids: max (maximum where both have a value) or mean
    std::string resample = "bilinear";  // sampling of tiles in another projection: bilinear or nearest
    std::string folder;                 // folder for the blended geotiffs (empty: a new folder in the runs folder)
    double resolution = 0.0;            // cell size of the mosaic (meters of the mosaic crs, 0: from the tiles)
    double min_weight = 0.01;           // smallest weight within a tile
    bool cog = true;                    // write the blended maps as cloud optimized geotiffs
    int parallel = 1;                   // tiles that run at the same time

    bool Enabled() const { return mode == "single" || mode == "ab"; }

    static std::string Lower(std::string s)
    {
        std::transform(s.begin(),s.end(),s.begin(),[](unsigned char c){ return (char)(std::tolower(c)); });
        return s;
    }
    static std::string Trim(const std::string & s)
    {
        size_t b = s.find_first_not_of(" \t\r\n");
        size_t e = s.find_last_not_of(" \t\r\n");
        return b == std::string::npos? std::string() : s.substr(b,e - b + 1);
    }

    // one setting (name and value, the name without the tile_ prefix), false when the name is unknown
    bool Set(std::string name, const std::string & value, std::string & err)
    {
        name = Lower(Trim(name));
        if(name.rfind("tile_",0) == 0)
        {
            name = name.substr(5);
        }
        std::string v = Trim(value);
        std::string lv = Lower(v);
        auto number = [&](double & d) -> bool
        {
            try
            {
                size_t n = 0;
                d = std::stod(v,&n);
                return true;
            }catch(...)
            {
                err = "Not a number for the tiling option " + name + ": " + v;
                return false;
            }
        };
        if(name == "mode" || name == "tiles" || name == "tiling" || name == "tiled")
        {
            if(lv == "ab" || lv == "a-b" || lv == "a/b" || lv == "staggered" || lv == "double" || lv == "true" || lv == "on" || lv == "yes")
            {
                mode = "ab";
            }else if(lv == "single" || lv == "a" || lv == "one")
            {
                mode = "single";
            }else if(lv == "none" || lv == "off" || lv == "false" || lv == "no" || lv.empty())
            {
                mode = "none";
            }else
            {
                err = "Tiling is none, single or ab (not " + v + ")";
            }
        }else if(name == "size" || name == "size_km" || name == "km")
        {
            double d = 0.0;
            if(number(d))
            {
                if(d <= 0.0) err = "The tile size must be larger than 0";
                else size_km = d;
            }
        }else if(name == "overlap")
        {
            double d = 0.0;
            if(number(d))
            {
                if(d >= 1.0) d /= 100.0;   //given in percent
                if(d < 0.0 || d > 0.5) err = "The overlap is a fraction of a tile between 0 and 0.5 (or a percentage)";
                else overlap = d;
            }
        }else if(name == "offset")
        {
            double d = 0.0;
            if(number(d)) offset = std::max(0.0,std::min(1.0,d));
        }else if(name == "blend")
        {
            if(lv == "smooth" || lv == "linear" || lv == "none") blend = lv;
            else err = "Blending is smooth, linear or none (not " + v + ")";
        }else if(name == "combine")
        {
            if(lv == "max" || lv == "mean") combine = lv;
            else if(lv == "blend" || lv == "average") combine = "mean";
            else err = "Combining the grids is max or mean (not " + v + ")";
        }else if(name == "resample")
        {
            if(lv == "bilinear" || lv == "nearest") resample = lv;
            else err = "Resampling is bilinear or nearest (not " + v + ")";
        }else if(name == "folder" || name == "out" || name == "output")
        {
            folder = v;
        }else if(name == "resolution" || name == "res")
        {
            double d = 0.0;
            if(number(d)) resolution = std::max(0.0,d);
        }else if(name == "min_weight")
        {
            double d = 0.0;
            if(number(d)) min_weight = std::max(0.0,std::min(1.0,d));
        }else if(name == "cog")
        {
            cog = !(lv == "false" || lv == "0" || lv == "no" || lv == "off");
        }else if(name == "parallel" || name == "threads")
        {
            double d = 1.0;
            if(number(d)) parallel = std::max(1,std::min(64,(int)(d)));
        }else
        {
            return false;
        }
        return true;
    }

    // a tiling from a text: "ab", "single; size=10", "ab; size=25; overlap=10%; combine=mean", ...
    static bool Parse(const std::string & text, FHTiling & t, std::string & err)
    {
        std::string s = text;
        for(char & c : s)
        {
            if(c == ',' || c == '\n')
            {
                c = ';';
            }
        }
        std::stringstream ss(s);
        std::string part;
        while(std::getline(ss,part,';'))
        {
            part = Trim(part);
            if(part.empty())
            {
                continue;
            }
            if(!part.empty() && part.back() == '%')
            {
                part.pop_back();
            }
            size_t eq = part.find('=');
            bool known = eq == std::string::npos? t.Set("mode",part,err) : t.Set(part.substr(0,eq),part.substr(eq + 1),err);
            if(!known)
            {
                err = "Unknown tiling option " + part + " (mode, size, overlap, offset, blend, combine, resample, folder, resolution, cog, parallel)";
            }
            if(!err.empty())
            {
                return false;
            }
        }
        return true;
    }

    // takes the tiling options out of the options of a model (tiles=ab; tile_size=25; tile_overlap=0.1; ...), found is
    // true when there was one
    static bool Extract(std::string & options, FHTiling & t, bool & found, std::string & err)
    {
        found = false;
        std::string rest;
        std::stringstream ss(options);
        std::string part;
        while(std::getline(ss,part,';'))
        {
            size_t eq = part.find('=');
            std::string k = Lower(Trim(eq == std::string::npos? part : part.substr(0,eq)));
            std::string v = eq == std::string::npos? std::string() : Trim(part.substr(eq + 1));
            if(k == "tiles" || k == "tiling" || k == "tiled" || k.rfind("tile_",0) == 0)
            {
                std::string name = (k == "tiles" || k == "tiling" || k == "tiled")? "mode" : k.substr(5);
                if(!v.empty() && v.back() == '%')
                {
                    v.pop_back();
                }
                if(!t.Set(name,v,err))
                {
                    err = "Unknown tiling option " + k;
                }
                if(!err.empty())
                {
                    return false;
                }
                found = true;
                continue;
            }
            if(!Trim(part).empty())
            {
                rest += (rest.empty()? "" : ";") + part;
            }
        }
        options = rest;
        return true;
    }

    std::string Text() const
    {
        std::ostringstream o;
        o << mode << "; size=" << size_km << "; overlap=" << overlap << "; blend=" << blend;
        if(mode == "ab")
        {
            o << "; combine=" << combine;
        }
        if(!folder.empty())
        {
            o << "; folder=" << folder;
        }
        if(resolution > 0.0)
        {
            o << "; resolution=" << resolution;
        }
        if(parallel > 1)
        {
            o << "; parallel=" << parallel;
        }
        if(!cog)
        {
            o << "; cog=false";
        }
        return o.str();
    }
};

// --- tiles ----------------------------------------------------------------------------------------------------------------

struct FHTile
{
    int grid = 0;                       // 0: A, 1: B
    int row = 0, col = 0;
    double x0 = 0.0, y0 = 0.0, x1 = 0.0, y1 = 0.0;   // extent in the crs of the mosaic (x0 < x1, y0 < y1)

    std::string Name() const
    {
        char buf[64];
        std::snprintf(buf,sizeof(buf),"%s_r%03d_c%03d",grid == 0? "A" : "B",row,col);
        return buf;
    }
};

// the starts of the tiles along an axis: regular windows that overlap, and windows aligned to both edges
inline std::vector<double> FHAxisStarts(double length, double tile, double stride, double shift)
{
    if(tile >= length)
    {
        return {0.0};
    }
    std::vector<double> s;
    double x = std::max(0.0,shift);
    while(x + tile <= length + 1e-9 * length)
    {
        s.push_back(x);
        x += stride;
    }
    s.push_back(0.0);
    s.push_back(length - tile);
    std::sort(s.begin(),s.end());
    std::vector<double> u;
    for(double v : s)
    {
        if(u.empty() || v - u.back() > 0.01 * stride)
        {
            u.push_back(v);
        }
    }
    return u;
}

// the tiles of an extent, tile_x and tile_y the size of a tile in the units of the extent
inline std::vector<FHTile> FHMakeTiles(double x0, double y0, double x1, double y1, double tile_x, double tile_y, const FHTiling & t)
{
    std::vector<FHTile> tiles;
    if(!t.Enabled())
    {
        //no tiling: one tile with everything
        FHTile tl;
        tl.x0 = x0; tl.y0 = y0; tl.x1 = x1; tl.y1 = y1;
        tiles.push_back(tl);
        return tiles;
    }
    double w = x1 - x0, h = y1 - y0;
    double sx = std::max(1e-9,tile_x * (1.0 - t.overlap)), sy = std::max(1e-9,tile_y * (1.0 - t.overlap));
    int grids = t.mode == "ab"? 2 : 1;
    for(int g = 0; g < grids; g++)
    {
        std::vector<double> xs = FHAxisStarts(w,tile_x,sx,g == 0? 0.0 : sx * t.offset);
        std::vector<double> ys = FHAxisStarts(h,tile_y,sy,g == 0? 0.0 : sy * t.offset);
        for(size_t r = 0; r < ys.size(); r++)
        {
            for(size_t c = 0; c < xs.size(); c++)
            {
                FHTile tl;
                tl.grid = g;
                tl.row = (int)(ys.size() - 1 - r);   //rows counted from the north
                tl.col = (int)(c);
                tl.x0 = x0 + xs[c];
                tl.x1 = std::min(x1,tl.x0 + tile_x);
                tl.y0 = y0 + ys[r];
                tl.y1 = std::min(y1,tl.y0 + tile_y);
                if(tl.x1 > tl.x0 && tl.y1 > tl.y0)
                {
                    tiles.push_back(tl);
                }
            }
        }
    }
    return tiles;
}

// web mercator and longitude, latitude
inline void FHLonLatToMercator(double lon, double lat, double & x, double & y)
{
    const double r = 6378137.0;
    lat = std::max(-85.05112878,std::min(85.05112878,lat));
    x = r * lon * FH_TILE_PI/180.0;
    y = r * std::log(std::tan(FH_TILE_PI/4.0 + lat * FH_TILE_PI/360.0));
}
inline void FHMercatorToLonLat(double x, double y, double & lon, double & lat)
{
    const double r = 6378137.0;
    lon = x/r * 180.0/FH_TILE_PI;
    lat = (2.0 * std::atan(std::exp(y/r)) - FH_TILE_PI/2.0) * 180.0/FH_TILE_PI;
}

// --- sampling of a map in another projection -----------------------------------------------------------------------------

class FHSampler
{
    GeoMapf * m_Map = nullptr;
    OGRCoordinateTransformation * m_Transform = nullptr;
    bool m_Nearest = false;

public:
    // samples map at coordinates of the projection wkt (empty or equal: the coordinates of the map)
    FHSampler(GeoMapf * map, const std::string & wkt, bool nearest) : m_Map(map), m_Nearest(nearest)
    {
        std::string mw = map->projectionstring();
        if(!wkt.empty() && !mw.empty() && wkt != mw)
        {
            OGRSpatialReference a, b;
            if(a.importFromWkt(wkt.c_str()) == OGRERR_NONE && b.importFromWkt(mw.c_str()) == OGRERR_NONE && !a.IsSame(&b))
            {
                a.SetAxisMappingStrategy(OAMS_TRADITIONAL_GIS_ORDER);
                b.SetAxisMappingStrategy(OAMS_TRADITIONAL_GIS_ORDER);
                m_Transform = OGRCreateCoordinateTransformation(&a,&b);
            }
        }
    }
    ~FHSampler()
    {
        if(m_Transform != nullptr)
        {
            OGRCoordinateTransformation::DestroyCT(m_Transform);
        }
    }
    FHSampler(const FHSampler &) = delete;
    FHSampler & operator=(const FHSampler &) = delete;

    // values at n points (x and y are changed to the coordinates of the map), false for no value
    void Sample(int n, double * x, double * y, float * v, bool * ok)
    {
        if(m_Transform != nullptr)
        {
            std::vector<int> success(n,1);
            m_Transform->Transform(n,x,y,nullptr,success.data());
            for(int i = 0; i < n; i++)
            {
                if(!success[i])
                {
                    x[i] = std::nan("");
                }
            }
        }
        double w = m_Map->west(), no = m_Map->north(), dx = m_Map->cellSizeX(), dy = m_Map->cellSizeY();
        int rows = m_Map->nrRows(), cols = m_Map->nrCols();
        for(int i = 0; i < n; i++)
        {
            ok[i] = false;
            if(!std::isfinite(x[i]) || !std::isfinite(y[i]))
            {
                continue;
            }
            double fc = (x[i] - w)/dx, fr = (y[i] - no)/dy;
            if(fc < 0.0 || fr < 0.0 || fc >= cols || fr >= rows)
            {
                continue;
            }
            int c = (int)(fc), r = (int)(fr);
            float vn = m_Map->data[r][c];
            if(pcr::isMV(vn) || !std::isfinite(vn))
            {
                continue;
            }
            if(m_Nearest)
            {
                v[i] = vn;
                ok[i] = true;
                continue;
            }
            //bilinear between the centers of the cells, nearest where a neighbour has no value
            double gc = fc - 0.5, gr = fr - 0.5;
            int c0 = std::max(0,std::min(cols - 1,(int)(std::floor(gc)))), r0 = std::max(0,std::min(rows - 1,(int)(std::floor(gr))));
            int c1 = std::min(cols - 1,c0 + 1), r1 = std::min(rows - 1,r0 + 1);
            double tc = std::max(0.0,std::min(1.0,gc - c0)), tr = std::max(0.0,std::min(1.0,gr - r0));
            float a = m_Map->data[r0][c0], b = m_Map->data[r0][c1], c2 = m_Map->data[r1][c0], d = m_Map->data[r1][c1];
            if(pcr::isMV(a) || pcr::isMV(b) || pcr::isMV(c2) || pcr::isMV(d) || !std::isfinite(a + b + c2 + d))
            {
                v[i] = vn;
            }else
            {
                v[i] = (float)((a * (1.0 - tc) + b * tc) * (1.0 - tr) + (c2 * (1.0 - tc) + d * tc) * tr);
            }
            ok[i] = true;
        }
    }
};

// a new map on a grid, all cells without value (north is the top edge, dy negative)
inline GeoMapf * FHNewMap(int rows, int cols, double north, double west, double dx, double dy, const std::string & wkt)
{
    MaskedRaster<float> raster(rows,cols,north,west,dx,dy);
    GeoMapf * m = new GeoMapf(std::move(raster),wkt,"");
    m->setprojectionstring(wkt);
    for(int r = 0; r < rows; r++)
    {
        for(int c = 0; c < cols; c++)
        {
            pcr::setMV(m->data[r][c]);
        }
    }
    return m;
}

// --- blending of tiles ----------------------------------------------------------------------------------------------------

class FHMosaic
{
    struct Layer
    {
        std::vector<float> sum[2];      // sum of weight * value (blend none: the value)
        std::vector<float> weight[2];   // sum of the weights (blend none: the largest weight)
    };
    double m_West = 0.0, m_North = 0.0, m_DX = 0.0, m_DY = 0.0;
    int m_Cols = 0, m_Rows = 0;
    std::string m_WKT;
    bool m_Setup = false;
    std::map<std::string,Layer> m_Layers;
    std::vector<std::string> m_Order;
    std::mutex m_Mutex;

    // the weight of a position within a tile (u, v from 0 to 1 over the tile)
    static double Weight(double u, double v, const FHTiling & t)
    {
        double f = std::max(1e-9,t.overlap);
        double wx = std::max(0.0,std::min(1.0,std::min(u,1.0 - u)/f));
        double wy = std::max(0.0,std::min(1.0,std::min(v,1.0 - v)/f));
        if(t.blend == "smooth")
        {
            wx = wx * wx * (3.0 - 2.0 * wx);
            wy = wy * wy * (3.0 - 2.0 * wy);
        }
        return std::max(wx * wy,t.min_weight);
    }

public:
    bool IsSetup() const { return m_Setup; }
    const std::string & WKT() const { return m_WKT; }
    double CellSize() const { return m_DX; }
    size_t Cells() const { return (size_t)(m_Cols) * m_Rows; }

    // the grid of the mosaic: an extent and a cell size (in the units of wkt), aligned to multiples of the cell size
    void Setup(double x0, double y0, double x1, double y1, double dx, const std::string & wkt, bool align = true)
    {
        m_DX = dx;
        m_DY = -dx;
        m_West = align? std::floor(x0/dx) * dx : x0;
        m_North = align? std::ceil(y1/dx) * dx : y1;
        m_Cols = std::max(1,(int)(std::ceil((x1 - m_West)/dx - 1e-6)));
        m_Rows = std::max(1,(int)(std::ceil((m_North - y0)/dx - 1e-6)));
        m_WKT = wkt;
        m_Setup = true;
    }
    // the grid of a map
    void SetupLike(GeoMapf * m)
    {
        m_West = m->west();
        m_North = m->north();
        m_DX = m->cellSizeX();
        m_DY = m->cellSizeY();
        m_Cols = m->nrCols();
        m_Rows = m->nrRows();
        m_WKT = m->projectionstring();
        m_Setup = true;
    }

    std::vector<std::string> Names() const { return m_Order; }

    // adds an output of a tile (any projection and resolution) to the output with this name
    void Add(const std::string & name, const FHTile & tile, GeoMapf * map, const FHTiling & t)
    {
        if(map == nullptr || !m_Setup)
        {
            return;
        }
        //the cells of the mosaic in the tile
        double ady = std::fabs(m_DY);
        int c0 = std::max(0,(int)(std::floor((tile.x0 - m_West)/m_DX)));
        int c1 = std::min(m_Cols,(int)(std::ceil((tile.x1 - m_West)/m_DX)));
        int r0 = std::max(0,(int)(std::floor((m_North - tile.y1)/ady)));
        int r1 = std::min(m_Rows,(int)(std::ceil((m_North - tile.y0)/ady)));
        if(c1 <= c0 || r1 <= r0)
        {
            return;
        }
        //the same grid: the values of the cells, otherwise sampled
        std::string mw = map->projectionstring();
        bool same = (mw == m_WKT || mw.empty() || m_WKT.empty()) && std::fabs(map->cellSizeX() - m_DX) < 1e-6 * m_DX;
        FHSampler sampler(map,m_WKT,same || t.resample == "nearest" || t.blend == "none");
        int n = c1 - c0;
        std::vector<double> xs(n), ys(n);
        std::vector<float> vals(n);
        std::unique_ptr<bool[]> ok(new bool[n]);
        std::vector<float> wrow(n);
        double tw = tile.x1 - tile.x0, th = tile.y1 - tile.y0;

        std::lock_guard<std::mutex> lock(m_Mutex);
        if(m_Layers.find(name) == m_Layers.end())
        {
            m_Order.push_back(name);
        }
        Layer & l = m_Layers[name];
        int g = std::max(0,std::min(1,tile.grid));
        if(l.sum[g].empty())
        {
            l.sum[g].assign(Cells(),0.0f);
            l.weight[g].assign(Cells(),0.0f);
        }
        for(int r = r0; r < r1; r++)
        {
            double y = m_North + (r + 0.5) * m_DY;
            double v = (y - tile.y0)/th;
            if(v < 0.0 || v > 1.0)
            {
                continue;
            }
            for(int c = c0; c < c1; c++)
            {
                xs[c - c0] = m_West + (c + 0.5) * m_DX;
                ys[c - c0] = y;
            }
            for(int c = c0; c < c1; c++)
            {
                double u = (xs[c - c0] - tile.x0)/tw;
                wrow[c - c0] = (u < 0.0 || u > 1.0)? 0.0f : (float)(Weight(u,v,t));
            }
            sampler.Sample(n,xs.data(),ys.data(),vals.data(),ok.get());
            for(int c = c0; c < c1; c++)
            {
                int i = c - c0;
                float w = wrow[i];
                if(!ok[i] || w <= 0.0f)
                {
                    continue;
                }
                size_t k = (size_t)(r) * m_Cols + c;
                if(t.blend == "none")
                {
                    if(w > l.weight[g][k])
                    {
                        l.weight[g][k] = w;
                        l.sum[g][k] = vals[i];
                    }
                }else
                {
                    l.sum[g][k] += w * vals[i];
                    l.weight[g][k] += w;
                }
            }
        }
    }

    // the blended map of an output (a new map, nullptr when there is no such output)
    GeoMapf * Result(const std::string & name, const FHTiling & t)
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        auto it = m_Layers.find(name);
        if(it == m_Layers.end())
        {
            return nullptr;
        }
        Layer & l = it->second;
        GeoMapf * m = FHNewMap(m_Rows,m_Cols,m_North,m_West,m_DX,m_DY,m_WKT);
        bool none = t.blend == "none";
        for(int r = 0; r < m_Rows; r++)
        {
            for(int c = 0; c < m_Cols; c++)
            {
                size_t k = (size_t)(r) * m_Cols + c;
                bool has[2] = {false,false};
                double val[2] = {0.0,0.0}, wt[2] = {0.0,0.0};
                for(int g = 0; g < 2; g++)
                {
                    if(!l.weight[g].empty() && l.weight[g][k] > 0.0f)
                    {
                        has[g] = true;
                        wt[g] = l.weight[g][k];
                        val[g] = none? l.sum[g][k] : l.sum[g][k]/l.weight[g][k];
                    }
                }
                if(has[0] && has[1])
                {
                    if(t.combine == "max")
                    {
                        m->data[r][c] = (float)(std::max(val[0],val[1]));
                    }else if(none)
                    {
                        m->data[r][c] = (float)(wt[0] >= wt[1]? val[0] : val[1]);
                    }else
                    {
                        m->data[r][c] = (float)((l.sum[0][k] + l.sum[1][k])/(wt[0] + wt[1]));
                    }
                }else if(has[0] || has[1])
                {
                    m->data[r][c] = (float)(has[0]? val[0] : val[1]);
                }
            }
        }
        return m;
    }

    // frees the buffers of an output
    void Release(const std::string & name)
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        m_Layers.erase(name);
    }
};

// --- running tiles --------------------------------------------------------------------------------------------------------

// a tile to compute
struct FHTileJob
{
    FHTile tile;
    BoundingBox lonlat;                 // the tile in longitude and latitude (west, east, south, north)
    std::vector<GeoMapf *> inputs;       // for tiles of maps: the input maps cut to the tile
    ToolContext * parent = nullptr;     // the tiled run (for cancelling and the log)
};

// the outputs of a tile: named maps, kept alive by hold until they are blended
struct FHTileOutputs
{
    std::vector<std::string> names;
    std::vector<GeoMapf *> maps;
    std::vector<std::shared_ptr<void>> hold;

    void Add(const std::string & name, GeoMapf * map, std::shared_ptr<void> keep = nullptr)
    {
        if(map == nullptr)
        {
            return;
        }
        names.push_back(name);
        maps.push_back(map);
        if(keep)
        {
            hold.push_back(keep);
        }
    }
};

using FHTileFunction = std::function<bool(const FHTileJob &, FHTileOutputs &, std::string &)>;

struct FHTiledResult
{
    std::vector<std::string> names;     // the blended maps in the data catalog
    std::vector<std::string> files;     // and their files
    std::string folder;
    int tiles = 0, failed = 0;
};

// the folder for the blended maps
inline std::string FHTiledFolder(const FHTiling & t, const std::string & id)
{
    if(!t.folder.empty())
    {
        std::error_code ec;
        std::filesystem::create_directories(t.folder,ec);
        return t.folder;
    }
    return CLINewRunDir("tiled_" + id);
}

// a name for a file
inline std::string FHFileSafe(std::string s)
{
    for(char & c : s)
    {
        if(!(std::isalnum((unsigned char)(c)) || c == '_' || c == '-' || c == '.'))
        {
            c = '_';
        }
    }
    return s.empty()? std::string("output") : s;
}

// runs the tiles (in parallel when asked) and blends their outputs; mosaic is set up before, or from the first output
// with setup (for tiles of an area, of which the resolution follows from the model)
inline bool FHRunTiles(const std::string & id, std::vector<FHTileJob> & jobs, FHMosaic & mosaic, const FHTiling & t, const FHTileFunction & f,
                       std::function<bool(GeoMapf *)> setup, ToolContext & ctx, FHTiledResult & res)
{
    res.tiles = (int)(jobs.size());
    ctx.Log("Tiled run: " + std::to_string(jobs.size()) + " tiles (" + t.Text() + ")");
    std::atomic<int> next{0}, done{0}, failed{0};
    std::mutex setup_mutex, log_mutex;
    std::string first_error;
    auto worker = [&]()
    {
        while(!ctx.Cancelled())
        {
            int i = next++;
            if(i >= (int)(jobs.size()))
            {
                return;
            }
            FHTileJob & job = jobs[i];
            job.parent = &ctx;
            FHTileOutputs out;
            std::string err;
            bool ok = false;
            try
            {
                ok = f(job,out,err);
            }catch(...)
            {
                ok = false;
                err = "the tile failed";
            }
            if(ok && !out.maps.empty())
            {
                {
                    std::lock_guard<std::mutex> lock(setup_mutex);
                    if(!mosaic.IsSetup() && setup)
                    {
                        if(!setup(out.maps[0]))
                        {
                            ok = false;
                            err = "could not set up the grid of the mosaic";
                        }
                    }
                }
                if(ok)
                {
                    for(size_t k = 0; k < out.maps.size(); k++)
                    {
                        mosaic.Add(out.names[k],job.tile,out.maps[k],t);
                    }
                }
            }else if(ok)
            {
                ok = false;
                err = "the tile gave no maps";
            }
            int d = ++done;
            {
                std::lock_guard<std::mutex> lock(log_mutex);
                if(!ok)
                {
                    failed++;
                    if(first_error.empty())
                    {
                        first_error = err;
                    }
                    ctx.Log("Tile " + job.tile.Name() + " failed: " + err);
                }else
                {
                    ctx.Log("Tile " + job.tile.Name() + " done (" + std::to_string(d) + "/" + std::to_string(jobs.size()) + ")");
                }
                ctx.Progress(0.95 * d/std::max<size_t>(1,jobs.size()),"Tile " + std::to_string(d) + " of " + std::to_string(jobs.size()));
            }
        }
    };
    int n = std::max(1,std::min(t.parallel,(int)(jobs.size())));
    if(n == 1)
    {
        worker();
    }else
    {
        std::vector<std::thread> threads;
        for(int i = 0; i < n; i++)
        {
            threads.emplace_back(worker);
        }
        for(std::thread & th : threads)
        {
            th.join();
        }
    }
    res.failed = failed;
    if(ctx.Cancelled())
    {
        ctx.error = "Cancelled";
        return false;
    }
    if(!mosaic.IsSetup() || mosaic.Names().empty())
    {
        ctx.error = "No tile gave results" + (first_error.empty()? std::string() : ": " + first_error);
        return false;
    }

    //the blended maps: in the catalog, and as files
    ctx.Progress(0.96,"Blending");
    if(t.cog)
    {
        res.folder = FHTiledFolder(t,id);
    }
    for(const std::string & name : mosaic.Names())
    {
        GeoMapf * m = mosaic.Result(name,t);
        mosaic.Release(name);
        if(m == nullptr)
        {
            continue;
        }
        std::string file;
        if(t.cog)
        {
            file = (std::filesystem::path(res.folder) / (FHFileSafe(name) + ".tif")).string();
            if(writeRaster(*m,file,"COG") != 0)
            {
                ctx.Log("Could not write " + file);
                file.clear();
            }else
            {
                res.files.push_back(file);
                ctx.Log("Wrote " + file);
            }
        }
        std::shared_ptr<DataItem> item = ctx.Output(m,name,"Blended from " + std::to_string(res.tiles - res.failed) + " tiles (" + t.Text() + ")",id);
        if(item)
        {
            item->SetMeta("tiling",t.Text());
            if(!file.empty())
            {
                item->SetMeta("file",file);
            }
            item->AddTag("tiled");
            res.names.push_back(item->Name());
        }
    }
    if(res.failed > 0)
    {
        ctx.Log(std::to_string(res.failed) + " of " + std::to_string(res.tiles) + " tiles failed, the maps have no values there");
    }
    ctx.Progress(1.0,"Done");
    return true;
}

// tiles of an area (longitude and latitude): the mosaic is in web mercator, its resolution from the first tile
inline bool FHRunTiledArea(const std::string & id, const BoundingBox & area, const FHTiling & t, const FHTileFunction & f, ToolContext & ctx, FHTiledResult & res)
{
    double x0, y0, x1, y1;
    FHLonLatToMercator(area.GetMinX(),area.GetMinY(),x0,y0);
    FHLonLatToMercator(area.GetMaxX(),area.GetMaxY(),x1,y1);
    if(!(x1 > x0 && y1 > y0))
    {
        ctx.error = "The area is empty";
        return false;
    }
    //the tile size on the ground: web mercator meters are longer by 1/cos(latitude)
    double lat = 0.5 * (area.GetMinY() + area.GetMaxY());
    double k = 1.0/std::max(0.05,std::cos(lat * FH_TILE_PI/180.0));
    double size = t.size_km * 1000.0 * k;
    std::vector<FHTile> tiles = FHMakeTiles(x0,y0,x1,y1,size,size,t);
    std::vector<FHTileJob> jobs;
    for(const FHTile & tl : tiles)
    {
        FHTileJob j;
        j.tile = tl;
        double w, s, e, n;
        FHMercatorToLonLat(tl.x0,tl.y0,w,s);
        FHMercatorToLonLat(tl.x1,tl.y1,e,n);
        j.lonlat = BoundingBox(w,e,s,n);
        jobs.push_back(j);
    }
    std::string wkt = GeoProjection::GetFromEPSG(3857).GetWKT();
    FHMosaic mosaic;
    auto setup = [&](GeoMapf * m) -> bool
    {
        double dx = t.resolution;
        if(dx <= 0.0)
        {
            //the resolution of the tile in web mercator meters
            GeoProjection p = GeoProjection::GetFromWKT(m->projectionstring());
            OGRSpatialReference a, b;
            bool merc = false;
            if(a.importFromWkt(m->projectionstring().c_str()) == OGRERR_NONE && b.importFromEPSG(3857) == OGRERR_NONE)
            {
                merc = a.IsSame(&b);
            }
            if(merc)
            {
                dx = m->cellSizeX();
            }else if(!p.IsProjected())
            {
                dx = m->cellSizeX() * 20037508.342789244/180.0;
            }else
            {
                dx = m->cellSizeX() * k;
            }
        }
        if(!(dx > 0.0))
        {
            return false;
        }
        mosaic.Setup(x0,y0,x1,y1,dx,wkt);
        double gb = mosaic.Cells() * 4.0 * 4.0/1e9;
        if(gb > 2.0)
        {
            ctx.Log("The mosaic needs about " + std::to_string((int)(gb + 0.5)) + " GB of memory per output");
        }
        return true;
    };
    return FHRunTiles(id,jobs,mosaic,t,f,setup,ctx,res);
}

// tiles of maps: the tiles are cut from the maps (the other maps sampled on the grid of the first), the mosaic is on the
// grid of the first map
inline bool FHRunTiledMaps(const std::string & id, const std::vector<GeoMapf *> & inputs, const FHTiling & t, const FHTileFunction & f, ToolContext & ctx, FHTiledResult & res)
{
    if(inputs.empty() || inputs[0] == nullptr)
    {
        ctx.error = "No map to tile";
        return false;
    }
    GeoMapf * m0 = inputs[0];
    double dx = m0->cellSizeX(), dy = std::fabs(m0->cellSizeY());
    double x0 = m0->west(), y1 = m0->north();
    double x1 = x0 + dx * m0->nrCols(), y0 = y1 - dy * m0->nrRows();
    //the tile size in the units of the map
    GeoProjection p = GeoProjection::GetFromWKT(m0->projectionstring());
    double sx = t.size_km * 1000.0, sy = sx;
    if(!m0->projectionstring().empty() && !p.IsProjected())
    {
        double lat = 0.5 * (y0 + y1);
        sy = t.size_km/111.32;
        sx = sy/std::max(0.05,std::cos(lat * FH_TILE_PI/180.0));
    }
    //whole cells
    sx = std::max(1.0,std::round(sx/dx)) * dx;
    sy = std::max(1.0,std::round(sy/dy)) * dy;
    std::vector<FHTile> tiles = FHMakeTiles(x0,y0,x1,y1,sx,sy,t);
    std::vector<FHTileJob> jobs;
    for(FHTile tl : tiles)
    {
        //snap to the cells of the first map
        tl.x0 = x0 + std::round((tl.x0 - x0)/dx) * dx;
        tl.x1 = x0 + std::round((tl.x1 - x0)/dx) * dx;
        tl.y0 = y0 + std::round((tl.y0 - y0)/dy) * dy;
        tl.y1 = y0 + std::round((tl.y1 - y0)/dy) * dy;
        if(tl.x1 <= tl.x0 || tl.y1 <= tl.y0)
        {
            continue;
        }
        FHTileJob j;
        j.tile = tl;
        j.lonlat = BoundingBox(tl.x0,tl.x1,tl.y0,tl.y1);
        jobs.push_back(j);
    }
    FHMosaic mosaic;
    mosaic.SetupLike(m0);
    //the inputs are cut when the tile runs (so only the tiles that run are in memory)
    std::vector<GeoMapf *> ins = inputs;
    FHTileFunction cut = [ins, m0, f, dx, dy, x0, y1](const FHTileJob & job, FHTileOutputs & out, std::string & err) -> bool
    {
        int c0 = (int)(std::round((job.tile.x0 - x0)/dx)), c1 = (int)(std::round((job.tile.x1 - x0)/dx));
        int r0 = (int)(std::round((y1 - job.tile.y1)/dy)), r1 = (int)(std::round((y1 - job.tile.y0)/dy));
        c0 = std::max(0,c0); r0 = std::max(0,r0);
        c1 = std::min(m0->nrCols(),c1); r1 = std::min(m0->nrRows(),r1);
        if(c1 <= c0 || r1 <= r0)
        {
            err = "empty tile";
            return false;
        }
        std::vector<Ref<GeoMapf>> pieces;
        FHTileJob j = job;
        j.inputs.clear();
        for(GeoMapf * in : ins)
        {
            GeoMapf * m = FHNewMap(r1 - r0,c1 - c0,y1 - r0 * dy,x0 + c0 * dx,dx,m0->cellSizeY(),m0->projectionstring());
            if(in == m0)
            {
                for(int r = r0; r < r1; r++)
                {
                    for(int c = c0; c < c1; c++)
                    {
                        m->data[r - r0][c - c0] = in->data[r][c];
                    }
                }
            }else if(in != nullptr)
            {
                FHSampler s(in,m0->projectionstring(),false);
                int n = c1 - c0;
                std::vector<double> xs(n), ys(n);
                std::vector<float> v(n);
                std::unique_ptr<bool[]> ok(new bool[n]);
                for(int r = r0; r < r1; r++)
                {
                    for(int c = c0; c < c1; c++)
                    {
                        xs[c - c0] = x0 + (c + 0.5) * dx;
                        ys[c - c0] = y1 - (r + 0.5) * dy;
                    }
                    s.Sample(n,xs.data(),ys.data(),v.data(),ok.get());
                    for(int c = 0; c < n; c++)
                    {
                        if(ok[c])
                        {
                            m->data[r - r0][c] = v[c];
                        }
                    }
                }
            }
            pieces.push_back(Ref<GeoMapf>(m));
            j.inputs.push_back(m);
        }
        bool ok = f(j,out,err);
        //the pieces stay alive as long as an output may be one of them
        for(const Ref<GeoMapf> & p : pieces)
        {
            out.hold.push_back(std::make_shared<Ref<GeoMapf>>(p));
        }
        return ok;
    };
    return FHRunTiles(id,jobs,mosaic,t,cut,nullptr,ctx,res);
}

// --- tools that can run tiled ---------------------------------------------------------------------------------------------

enum class FHTileKind
{
    None = 0,
    Area = 1,       // the tool has an area in longitude and latitude (the automatic hazard models)
    Maps = 2        // the tool takes maps and gives maps
};

// how a tool can run tiled, param: the name of the area parameter (Area)
inline FHTileKind FHToolTileKind(const ToolInfo & t, std::string * param = nullptr)
{
    //runs of other tools, and interactive simulations (they run in time, not over an area)
    //(the live flood simulation can run on tiles too: then without the live view, to the end of every tile)
    if(t.id == "TiledRun" || (t.id.rfind("Simulate",0) == 0 && t.id != "SimulateFullFlood"))
    {
        return FHTileKind::None;
    }
    bool map_out = false;
    for(const ToolOutputInfo & o : t.outputs)
    {
        if(o.data_type == "Map")
        {
            map_out = true;
        }
    }
    if(t.id.rfind("AutoHazard",0) == 0 || t.id.rfind("AutoScenario",0) == 0 || t.id == "SimulateFullFlood")
    {
        for(const ToolParam & p : t.params)
        {
            if(p.type == ParamType::Region)
            {
                if(param != nullptr)
                {
                    *param = p.name;
                }
                return FHTileKind::Area;
            }
        }
    }
    if(!map_out)
    {
        return FHTileKind::None;
    }
    for(const ToolParam & p : t.params)
    {
        if(p.type == ParamType::Data && p.data_type == "Map")
        {
            return FHTileKind::Maps;
        }
    }
    return FHTileKind::None;
}

// the name of an output of a tile without the prefix of the run
inline std::string FHTileOutputName(const ToolContext & ctx, const std::string & name)
{
    if(!ctx.output_prefix.empty() && name.rfind(ctx.output_prefix,0) == 0)
    {
        return name.substr(ctx.output_prefix.size());
    }
    return name;
}

// a map as a data item (tools take their data as items)
inline std::shared_ptr<DataItem> FHMapItem(GeoMapf * m, const std::string & name)
{
    auto nk = DataTypeNameKind<GeoMapf>();
    auto item = std::make_shared<TypedDataItem<GeoMapf>>(DataHolder<GeoMapf>(m),nk.first,nk.second);
    item->SetName(name);
    return item;
}

// runs a tool for one tile with the arguments of ctx (changed by set), and gives its map outputs
inline bool FHRunToolForTile(const ToolInfo & t, const FHTileJob & job, const ToolArgs & args, std::function<void(ToolArgs &)> set, FHTileOutputs & out, std::string & err)
{
    ToolContext tc;
    tc.args = args;
    set(tc.args);
    tc.add_to_catalog = false;
    ToolContext * parent = job.parent;
    std::string tname = job.tile.Name();
    if(parent != nullptr)
    {
        tc.on_log = [parent, tname](const std::string & l){ parent->Log("[" + tname + "] " + l); };
    }
    //cancelling the tiled run cancels the tile
    std::atomic<bool> finished{false};
    std::thread watch([&]()
    {
        while(!finished)
        {
            if(parent != nullptr && parent->Cancelled())
            {
                tc.cancel = true;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
    });
    bool ok = false;
    try
    {
        ok = t.Run(tc);
    }catch(...)
    {
        ok = false;
        if(tc.error.empty())
        {
            tc.error = "the tool failed";
        }
    }
    finished = true;
    watch.join();
    for(const std::shared_ptr<DataItem> & item : tc.Outputs())
    {
        GeoMapf * m = item? item->As<GeoMapf>() : nullptr;
        if(m != nullptr)
        {
            out.Add(FHTileOutputName(tc,item->Name()),m,item);
        }
    }
    if(!ok && out.maps.empty())
    {
        err = tc.error.empty()? std::string("the tool failed") : tc.error;
        return false;
    }
    return true;
}

// runs a tool tiled: tools with an area run per tile of the area, tools with maps per tile of the maps
inline bool FHRunToolTiled(const ToolInfo & t, const ToolArgs & args, ToolContext & ctx, const FHTiling & tl, FHTiledResult & res)
{
    std::string param;
    FHTileKind kind = FHToolTileKind(t,&param);
    if(kind == FHTileKind::None)
    {
        ctx.error = t.id + " can not run tiled: it has no area or input map";
        return false;
    }
    if(ctx.output_category.empty())
    {
        ctx.output_category = "Results/Tiled/" + t.id;
    }
    FHTiling til = tl;
    if(t.origin != "Hazard model")
    {
        til.parallel = 1;   //functions of the scripting language run on one thread
    }
    if(kind == FHTileKind::Area)
    {
        double ulx, uly, brx, bry;
        if(!CLIRegionFromArgs(args,param,ulx,uly,brx,bry))
        {
            ctx.error = "Set the area for the tiled run";
            return false;
        }
        BoundingBox area(ulx,brx,bry,uly);
        FHTileFunction f = [&t, args, param](const FHTileJob & job, FHTileOutputs & out, std::string & err) -> bool
        {
            BoundingBox b = job.lonlat;
            return FHRunToolForTile(t,job,args,[&](ToolArgs & a){ a.Set(param,b); },out,err);
        };
        return FHRunTiledArea(t.id,area,til,f,ctx,res);
    }
    //the input maps (all map parameters that are set)
    std::vector<std::string> names;
    std::vector<GeoMapf *> maps;
    for(const ToolParam & p : t.params)
    {
        if(p.type == ParamType::Data && p.data_type == "Map")
        {
            GeoMapf * m = args.GetData<GeoMapf>(p.name);
            if(m != nullptr)
            {
                names.push_back(p.name);
                maps.push_back(m);
            }
        }
    }
    if(maps.empty())
    {
        ctx.error = "Set the input map for the tiled run";
        return false;
    }
    FHTileFunction f = [&t, args, names](const FHTileJob & job, FHTileOutputs & out, std::string & err) -> bool
    {
        return FHRunToolForTile(t,job,args,[&](ToolArgs & a)
        {
            for(size_t i = 0; i < names.size() && i < job.inputs.size(); i++)
            {
                a.Set(names[i],FHMapItem(job.inputs[i],names[i] + "_" + job.tile.Name()));
            }
        },out,err);
    };
    return FHRunTiledMaps(t.id,maps,til,f,ctx,res);
}

// the tool that runs another tool tiled (for the runs panel): tool, tiling and the arguments of the tool (as a text in
// arguments, or as the other arguments of the run)
// (defined in fhtiling.cpp: the tools are registered in one file, not compiled in every file that includes
// this one)
void FHRegisterTiledRunTool();

#endif // FHTILING_H
