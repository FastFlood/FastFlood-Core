#ifndef FHTERRAIN_H
#define FHTERRAIN_H

/*
 * Terrain heights for the 3D view
 *  - open terrain tiles (AWS Terrain Tiles, Terrarium encoding: height = R * 256 + G + B / 256 - 32768 m, global,
 *    from SRTM, GMTED, ETOPO and national elevation data; the tiles MapLibre examples use, no key),
 *  - or the Copernicus 30 m elevation of FastHazard (with the account),
 * as one grid of heights over an extent (web mercator), fetched on a thread for the area of the 3D view; the view
 * raises its surface by it and projects points with it (FHTerrain::HeightAt).
 */

#include <string>
#include <vector>
#include <map>
#include <mutex>
#include <thread>
#include <atomic>
#include <cmath>
#include <functional>
#include "../geospatial/shape/boundingbox.h"
#include "../util/session.h"
#include "../external/nanovg/stb_image.h"

struct FHTerrainGrid
{
    BoundingBox ext;                 // web mercator
    int w = 0, h = 0;
    std::vector<float> z;            // row 0 at the north
    bool Valid() const { return w > 1 && h > 1 && (int)(z.size()) == w * h; }
};

class FHTerrain
{
public:
    enum Source { Off = 0, Open = 1, Copernicus = 2, Layer = 3 };

    int source = Open;
    // the source was not chosen: the Copernicus 30 m heights when signed in, the open terrain otherwise (the program
    // switches it when the account changes)
    bool source_auto = false;
    // the 3D view also draws the land beyond the detailed area, at less detail (a second, wider drawing of the layers;
    // the setting Terrain3DWide, on by default)
    bool wide_area = true;
    float exaggeration = 1.0f;
    // the elevation of FastHazard for an extent (set by the program: the data source of the account)
    std::function<bool(const BoundingBox &, int, FHTerrainGrid &)> copernicus;
    // source Layer: a raster of the data (an elevation model of the user) as the heights; the program gives the
    // function that resamples it. Invalidate() when the raster changed (an edit): the heights are made again
    std::string layer;
    std::function<bool(const std::string &, const BoundingBox &, int, FHTerrainGrid &)> from_layer;
    void Invalidate() { m_Dirty = true; }

    ~FHTerrain()
    {
        m_Stop = true;
        if(m_Thread.joinable())
        {
            m_Thread.join();
        }
    }

    // the heights for an extent (web mercator) are wanted; fetched on a thread when the extent changed enough
    void Request(const BoundingBox & ext)
    {
        if(source == Off || m_Busy)
        {
            return;
        }
        std::string lname = layer;
        bool dirty = m_Dirty.load();
        {
            std::lock_guard<std::mutex> lock(m_Mutex);
            //(another raster as the heights, or the raster changed: made again)
            bool same = !dirty && (source != Layer || m_GridLayer == lname);
            //the same area failed just now: not again every frame (after moving the view it tries again)
            if(same && m_FailedSource == source && m_Failed.GetSizeX() > 0.0 && m_Failed.GetMinX() <= ext.GetMinX() && m_Failed.GetMaxX() >= ext.GetMaxX() &&
               m_Failed.GetMinY() <= ext.GetMinY() && m_Failed.GetMaxY() >= ext.GetMaxY())
            {
                return;
            }
            //the current grid covers it at about the same detail
            if(same && m_Grid.Valid() && m_GridSource == source && m_Grid.ext.GetMinX() <= ext.GetMinX() && m_Grid.ext.GetMaxX() >= ext.GetMaxX() &&
               m_Grid.ext.GetMinY() <= ext.GetMinY() && m_Grid.ext.GetMaxY() >= ext.GetMaxY() && m_Grid.ext.GetSizeX() < 3.0 * ext.GetSizeX())
            {
                return;
            }
        }
        if(m_Thread.joinable())
        {
            m_Thread.join();
        }
        m_Busy = true;
        m_Dirty = false;
        int src = source;
        //a margin around the view
        BoundingBox want(ext.GetMinX() - 0.25 * ext.GetSizeX(),ext.GetMaxX() + 0.25 * ext.GetSizeX(),ext.GetMinY() - 0.25 * ext.GetSizeY(),ext.GetMaxY() + 0.25 * ext.GetSizeY());
        m_Thread = std::thread([this, want, src, lname]()
        {
            FHTerrainGrid g;
            std::string err;
            bool ok = false;
            if(src == Layer)
            {
                ok = from_layer && !lname.empty() && from_layer(lname,want,512,g);
                if(!ok) err = "No heights from the layer " + lname + " (not a raster, or no longer in the data)";
            }else if(src == Copernicus)
            {
                ok = copernicus && copernicus(want,512,g);
                if(!ok) err = "Copernicus heights not available (sign in, or no connection)";
            }else
            {
                ok = FetchOpen(want,g,err);
            }
            {
                std::lock_guard<std::mutex> lock(m_Mutex);
                if(ok && g.Valid())
                {
                    m_Grid = g;
                    m_GridSource = src;
                    m_GridLayer = lname;
                    m_Version++;
                    m_Error.clear();
                }else
                {
                    m_Error = err.empty()? std::string("No heights for this area") : err;
                    m_Failed = want;
                    m_FailedSource = src;
                }
            }
            m_Busy = false;
        });
    }

    // a copy of the grid when it changed since the last call
    bool Take(FHTerrainGrid & out, size_t & seen)
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        if(m_Version == seen || !m_Grid.Valid())
        {
            return false;
        }
        seen = m_Version;
        out = m_Grid;
        return true;
    }

    // the height at a point (web mercator), bilinear; NaN without heights there
    float HeightAt(double x, double y) const
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        if(source == Off || !m_Grid.Valid() || m_GridSource != source)
        {
            return std::nanf("");
        }
        const FHTerrainGrid & g = m_Grid;
        double fx = (x - g.ext.GetMinX())/g.ext.GetSizeX() * g.w - 0.5;
        double fy = (g.ext.GetMaxY() - y)/g.ext.GetSizeY() * g.h - 0.5;
        if(fx < -0.5 || fy < -0.5 || fx > g.w - 0.5 || fy > g.h - 0.5)
        {
            return std::nanf("");
        }
        int x0 = std::max(0,std::min(g.w - 2,(int)(std::floor(fx))));
        int y0 = std::max(0,std::min(g.h - 2,(int)(std::floor(fy))));
        double tx = std::max(0.0,std::min(1.0,fx - x0)), ty = std::max(0.0,std::min(1.0,fy - y0));
        double a = g.z[(size_t)(y0) * g.w + x0], b = g.z[(size_t)(y0) * g.w + x0 + 1];
        double c = g.z[(size_t)(y0 + 1) * g.w + x0], d = g.z[(size_t)(y0 + 1) * g.w + x0 + 1];
        return (float)((a * (1 - tx) + b * tx) * (1 - ty) + (c * (1 - tx) + d * tx) * ty);
    }

    bool Has() const
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        return source != Off && m_Grid.Valid() && m_GridSource == source;
    }

    // what happened with the last fetch (for the settings): empty when fine
    std::string Status() const
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        if(source == Off)
        {
            return "";
        }
        if(m_Busy)
        {
            return "Loading heights...";
        }
        return m_Error;
    }

private:
    mutable std::mutex m_Mutex;
    FHTerrainGrid m_Grid;
    int m_GridSource = -1;
    std::string m_GridLayer;
    std::atomic<bool> m_Dirty{false};
    size_t m_Version = 0;
    std::thread m_Thread;
    std::atomic<bool> m_Busy{false};
    std::atomic<bool> m_Stop{false};
    std::map<std::string,std::vector<float>> m_Tiles;   // cache of decoded tiles (256 x 256 heights)
    std::string m_Error;
    BoundingBox m_Failed;
    int m_FailedSource = -1;

    // the tiles of the open terrain over an extent, stitched into one grid
    bool FetchOpen(const BoundingBox & ext, FHTerrainGrid & g, std::string & err)
    {
        const double W = 40075016.685578, H0 = 20037508.342789;
        //a zoom with about 4 tiles over the extent, at most 6 x 6 tiles
        int z = (int)(std::floor(std::log2(W/std::max(1.0,ext.GetSizeX()/4.0))));
        z = std::max(0,std::min(14,z));
        int tx0 = 0, tx1 = 0, ty0 = 0, ty1 = 0;
        while(true)
        {
            double ts = W/(double)(1 << z);
            tx0 = (int)(std::floor((ext.GetMinX() + H0)/ts));
            tx1 = (int)(std::floor((ext.GetMaxX() + H0)/ts));
            ty0 = (int)(std::floor((H0 - ext.GetMaxY())/ts));
            ty1 = (int)(std::floor((H0 - ext.GetMinY())/ts));
            if((tx1 - tx0 + 1) * (ty1 - ty0 + 1) <= 36 || z == 0) break;
            z--;
        }
        int n = 1 << z;
        tx0 = std::max(0,tx0); ty0 = std::max(0,ty0);
        tx1 = std::min(n - 1,tx1); ty1 = std::min(n - 1,ty1);
        int nx = tx1 - tx0 + 1, ny = ty1 - ty0 + 1;
        g.w = nx * 256;
        g.h = ny * 256;
        g.z.assign((size_t)(g.w) * g.h,0.0f);
        double ts = W/(double)(n);
        g.ext = BoundingBox(-H0 + tx0 * ts,-H0 + (tx1 + 1) * ts,H0 - (ty1 + 1) * ts,H0 - ty0 * ts);
        int got = 0;
        for(int ty = ty0; ty <= ty1 && !m_Stop; ty++)
        {
            for(int tx = tx0; tx <= tx1 && !m_Stop; tx++)
            {
                std::string key = std::to_string(z) + "/" + std::to_string(tx) + "/" + std::to_string(ty);
                auto it = m_Tiles.find(key);
                if(it == m_Tiles.end())
                {
                    std::vector<float> t;
                    //the same tiles on two addresses of the bucket
                    HttpResult r = HttpGet("https://s3.amazonaws.com/elevation-tiles-prod/terrarium/" + key + ".png",20);
                    if(!r.Ok() || r.body.empty())
                    {
                        r = HttpGet("https://elevation-tiles-prod.s3.amazonaws.com/terrarium/" + key + ".png",20);
                    }
                    if(!r.Ok() || r.body.empty())
                    {
                        err = "Open terrain tiles could not be loaded (" + (r.error.empty()? "HTTP " + std::to_string(r.code) : r.error) + ")";
                    }else
                    {
                        int w = 0, h = 0, comp = 0;
                        unsigned char * px = stbi_load_from_memory((const unsigned char *)(r.body.data()),(int)(r.body.size()),&w,&h,&comp,3);
                        if(px != nullptr && w == 256 && h == 256)
                        {
                            t.resize(256 * 256);
                            for(int i = 0; i < 256 * 256; i++)
                            {
                                t[(size_t)(i)] = (float)(px[i * 3]) * 256.0f + (float)(px[i * 3 + 1]) + (float)(px[i * 3 + 2])/256.0f - 32768.0f;
                            }
                        }
                        if(px != nullptr) stbi_image_free(px);
                        if(t.empty()) err = "Open terrain tiles could not be read";
                    }
                    if(t.empty())
                    {
                        //not kept: tried again later
                        continue;
                    }
                    if(m_Tiles.size() > 400) m_Tiles.clear();
                    it = m_Tiles.insert({key,t}).first;
                }
                got++;
                for(int r = 0; r < 256; r++)
                {
                    for(int c = 0; c < 256; c++)
                    {
                        g.z[(size_t)((ty - ty0) * 256 + r) * g.w + (tx - tx0) * 256 + c] = std::max(-500.0f,it->second[(size_t)(r) * 256 + c]);
                    }
                }
            }
        }
        return got > 0;
    }
};

#endif // FHTERRAIN_H
