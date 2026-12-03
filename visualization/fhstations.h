#ifndef FHSTATIONS_H
#define FHSTATIONS_H

/*
 * The measuring stations of FastFlood (as on the website): rainfall stations with GEV and IDF statistics, river
 * discharge stations with return periods and their bounds, heat stations (extreme temperatures, days above thresholds)
 * and wind stations (extremes for 12 directions). They are PMTiles archives of points; the tool reads the tiles of an
 * area and adds the stations as a vector layer. A click on a station shows its card with charts (ui/fhprobe.cpp).
 */

#include <string>
#include <vector>
#include <map>
#include <set>
#include <cmath>
#include <cstdlib>
#include <mutex>
#include <thread>
#include <atomic>
#include <algorithm>
#include "../common/registry/toolregistry.h"
#include "../io/pmtiles.h"
#include "../geospatial/shape/shapefile.h"

struct FHStationSet
{
    std::string id;          // rain, discharge, heat, wind
    std::string name;        // shown
    std::string url;
    std::string description;
};

inline const std::vector<FHStationSet> & FHStationSets()
{
    static const std::vector<FHStationSet> s = {
        {"rain","Rainfall stations","https://pmtilesgr.fastflood.org/stations_final_gev.pmtiles","Hourly rainfall stations (GHCNh) with GEV fits and IDF curves for durations of 1 to 48 hours"},
        {"discharge","Discharge stations","https://pmtilesgr.fastflood.org/stations_q.pmtiles","River discharge stations (GRDC) with return period discharges and their lower and upper bounds"},
        {"heat","Heat stations","https://pmtilesgr.fastflood.org/ghcnh_stations_gev_summary.pmtiles","Temperature stations (GHCNh) with extreme temperatures and days above thresholds for return periods"},
        {"wind","Wind stations","https://pmtilesgr.fastflood.org/ghcnh_directional_wind.pmtiles","Wind stations (GHCNh) with extreme wind speeds for 12 directions"}};
    return s;
}

// the stations of a set in an area (longitude and latitude); nullptr and an error when they could not be read
inline ShapeFile * FHReadStations(const FHStationSet & set, const BoundingBox & area, std::string & err, int max_tiles = 256)
{
    PMTiles::PMTilesArchive arc(set.url);
    if(!arc.Initialize() || !arc.IsValid())
    {
        err = "Could not open " + set.url + (arc.Error().empty()? std::string() : " (" + arc.Error() + ")");
        return nullptr;
    }
    const double PI = 3.14159265358979323846;
    auto tx = [PI](double lon, int z){ return (int)(std::floor((lon + 180.0)/360.0 * (double)(1 << z))); };
    auto ty = [PI](double lat, int z)
    {
        double c = std::max(-85.0511,std::min(85.0511,lat)) * PI/180.0;
        return (int)(std::floor((1.0 - std::log(std::tan(c) + 1.0/std::cos(c))/PI)/2.0 * (double)(1 << z)));
    };
    //the deepest zoom (all points) with not too many tiles
    int z = arc.MaxZoom();
    while(z > arc.MinZoom())
    {
        long n = (long)(tx(area.GetMaxX(),z) - tx(area.GetMinX(),z) + 1) * (long)(ty(area.GetMinY(),z) - ty(area.GetMaxY(),z) + 1);
        if(n <= max_tiles) break;
        z--;
    }
    int n = 1 << z;
    int x0 = std::max(0,tx(area.GetMinX(),z)), x1 = std::min(n - 1,tx(area.GetMaxX(),z));
    int y0 = std::max(0,ty(area.GetMaxY(),z)), y1 = std::min(n - 1,ty(area.GetMinY(),z));

    struct Station { double lon, lat; std::map<std::string,std::string> attrs; };
    std::vector<Station> stations;
    std::vector<std::string> names;
    std::set<std::pair<long long,long long>> seen;
    std::mutex mutex;
    const double R = 6378137.0;
    //the tiles on a few threads (only the tiles that exist are downloaded)
    std::vector<std::pair<int,int>> tiles;
    for(int x = x0; x <= x1; x++) for(int y = y0; y <= y1; y++) tiles.push_back({x,y});
    std::atomic<size_t> next{0};
    auto work = [&]()
    {
        for(size_t ti = next++; ti < tiles.size(); ti = next++)
        {
            int x = tiles[ti].first, y = tiles[ti].second;
            std::vector<uint8_t> bytes;
            if(!arc.GetTile(z,x,y,bytes) || bytes.empty()) continue;
            std::shared_ptr<ShapeFile> sf = PMTiles::PMTilesArchive::DecodeMVTTile(bytes,z,x,y);
            if(!sf) continue;
            for(int li = 0; li < sf->GetLayerCount(); li++)
            {
                ShapeLayer * sl = sf->GetLayer(li);
                if(sl == nullptr) continue;
                for(int fi = 0; fi < sl->GetFeatureCount(); fi++)
                {
                    Feature * f = sl->GetFeature(fi);
                    if(f == nullptr || f->GetShapeCount() == 0 || f->GetShape(0) == nullptr) continue;
                    BoundingBox b = f->GetShape(0)->GetBoundingBox();
                    double mx = 0.5 * (b.GetMinX() + b.GetMaxX()), my = 0.5 * (b.GetMinY() + b.GetMaxY());
                    //(web mercator to longitude and latitude)
                    double lon = mx/R * 180.0/PI;
                    double lat = (2.0 * std::atan(std::exp(my/R)) - PI * 0.5) * 180.0/PI;
                    if(lon < area.GetMinX() || lon > area.GetMaxX() || lat < area.GetMinY() || lat > area.GetMaxY()) continue;
                    std::lock_guard<std::mutex> lock(mutex);
                    //(a station on the edge of two tiles once)
                    if(!seen.insert({(long long)(std::llround(lon * 1e5)),(long long)(std::llround(lat * 1e5))}).second) continue;
                    Station st;
                    st.lon = lon;
                    st.lat = lat;
                    for(int a = 0; a < sl->GetNumberOfAttributes(); a++)
                    {
                        std::string an = sl->GetAttributeName(a);
                        st.attrs[an] = sl->GetAttributeValue(a,fi);
                        if(std::find(names.begin(),names.end(),an) == names.end()) names.push_back(an);
                    }
                    stations.push_back(st);
                }
            }
        }
    };
    std::vector<std::thread> pool;
    for(int k = 0; k < 8; k++) pool.emplace_back(work);
    for(std::thread & th : pool) th.join();
    ShapeFile * out = new ShapeFile();
    out->SetProjection(GeoProjection::GetFromEPSG(4326));
    ShapeLayer * ol = new ShapeLayer();
    out->AddLayer(ol);
    //numbers as numbers (sorting in the attribute table), the rest as text
    std::map<std::string,bool> numeric;
    for(const std::string & an : names)
    {
        bool num = true;
        for(const Station & st : stations)
        {
            auto it = st.attrs.find(an);
            if(it == st.attrs.end() || it->second.empty()) continue;
            char * end = nullptr;
            std::strtod(it->second.c_str(),&end);
            if(end == it->second.c_str() || *end != 0) { num = false; break; }
        }
        numeric[an] = num;
        ol->AddAttribute(an,num? ATTRIBUTE_TYPE_FLOAT64 : ATTRIBUTE_TYPE_STRING);
    }
    for(const Station & st : stations)
    {
        Feature * f = new Feature();
        f->AddShape(new LSMPoint(st.lon,st.lat));
        int id = ol->AddFeature(f);
        for(const auto & kv : st.attrs)
        {
            if(numeric[kv.first])
            {
                double v = kv.second.empty()? std::nan("") : std::strtod(kv.second.c_str(),nullptr);
                ol->SetFeatureAttribute(id,kv.first,v);
            }else
            {
                ol->SetFeatureAttribute(id,kv.first,kv.second);
            }
        }
    }
    return out;
}

// (defined in fhstations.cpp: the tools are registered in one file, not compiled in every file that includes
// this one)
void FHRegisterStationTools();

#endif // FHSTATIONS_H
