#ifndef FHHISTOGRAM_H
#define FHHISTOGRAM_H

/*
 * Histograms of values (the cells of a map, optionally only those in a view, or a numeric attribute of shapes) and the
 * ranges for the colors from them: the full range or percentiles (2 to 98 %, 5 to 95 %), which leave out outliers.
 * Large maps are sampled (at most about a million cells), so this is quick enough for the interface.
 */

#include <vector>
#include <string>
#include <cmath>
#include <algorithm>
#include <limits>
#include <cstdlib>
#include "../../geospatial/map/map.h"
#include "../../geospatial/shape/shapefile.h"
#include "../../geospatial/geocoordtransform.h"

struct FHHistogram
{
    std::vector<float> counts;       // per bin
    double mn = 0.0, mx = 0.0;       // the range of the values (the bins span it)
    size_t n = 0;                    // values counted (sampled)
    double mean = 0.0;
    std::vector<float> sorted;       // a sorted sample, for percentiles
    bool valid = false;

    // the value at a percentile (0 to 100)
    double Percentile(double p) const
    {
        if(sorted.empty()) return 0.0;
        double f = std::clamp(p/100.0,0.0,1.0) * (double)(sorted.size() - 1);
        size_t i = (size_t)(std::floor(f));
        size_t j = std::min(sorted.size() - 1,i + 1);
        return sorted[i] + (sorted[j] - sorted[i]) * (f - (double)(i));
    }
};

// the histogram of values (any order, non finite values left out)
inline FHHistogram FHHistogramOf(std::vector<float> v, int bins = 64)
{
    FHHistogram h;
    v.erase(std::remove_if(v.begin(),v.end(),[](float x){ return !std::isfinite(x); }),v.end());
    if(v.empty()) return h;
    bins = std::clamp(bins,2,1024);
    //(a sample for the percentiles: at most 200000 values)
    if(v.size() > 200000)
    {
        size_t step = v.size()/200000 + 1;
        for(size_t i = 0; i < v.size(); i += step) h.sorted.push_back(v[i]);
    }else
    {
        h.sorted = v;
    }
    std::sort(h.sorted.begin(),h.sorted.end());
    double s = 0.0;
    h.mn = 1e300;
    h.mx = -1e300;
    for(float x : v)
    {
        h.mn = std::min(h.mn,(double)(x));
        h.mx = std::max(h.mx,(double)(x));
        s += x;
    }
    h.n = v.size();
    h.mean = s/(double)(h.n);
    h.counts.assign((size_t)(bins),0.0f);
    double w = h.mx > h.mn? (h.mx - h.mn)/bins : 1.0;
    for(float x : v)
    {
        int b = h.mx > h.mn? (int)((x - h.mn)/w) : 0;
        h.counts[(size_t)(std::clamp(b,0,bins - 1))] += 1.0f;
    }
    h.valid = true;
    return h;
}

// the histogram of a map; view (optional, in the coordinates of the map): only the cells in it
inline FHHistogram FHHistogramOfMap(GeoMapf * m, int bins = 64, const BoundingBox * view = nullptr)
{
    FHHistogram h;
    if(m == nullptr || m->nrRows() < 1 || m->nrCols() < 1) return h;
    int r0 = 0, r1 = m->nrRows() - 1, c0 = 0, c1 = m->nrCols() - 1;
    if(view != nullptr)
    {
        double ra = (view->GetMaxY() - m->north())/m->cellSizeY(), rb = (view->GetMinY() - m->north())/m->cellSizeY();
        double ca = (view->GetMinX() - m->west())/m->cellSizeX(), cb = (view->GetMaxX() - m->west())/m->cellSizeX();
        r0 = std::max(r0,(int)(std::floor(std::min(ra,rb))));
        r1 = std::min(r1,(int)(std::ceil(std::max(ra,rb))));
        c0 = std::max(c0,(int)(std::floor(std::min(ca,cb))));
        c1 = std::min(c1,(int)(std::ceil(std::max(ca,cb))));
        if(r1 < r0 || c1 < c0) return h;
    }
    //(sampled: at most about a million cells)
    double cells = (double)(r1 - r0 + 1) * (double)(c1 - c0 + 1);
    int step = std::max(1,(int)(std::ceil(std::sqrt(cells/1.0e6))));
    std::vector<float> v;
    v.reserve((size_t)(cells/((double)(step) * step)) + 16);
    for(int r = r0; r <= r1; r += step)
    {
        for(int c = c0; c <= c1; c += step)
        {
            float x = m->data[r][c];
            if(!pcr::isMV(x) && std::isfinite(x)) v.push_back(x);
        }
    }
    return FHHistogramOf(std::move(v),bins);
}

// the histogram of a numeric attribute of the shapes (all layers that have it)
inline FHHistogram FHHistogramOfAttribute(ShapeFile * sf, const std::string & attribute, int bins = 64)
{
    std::vector<float> v;
    if(sf == nullptr) return FHHistogram();
    for(int li = 0; li < sf->GetLayerCount(); li++)
    {
        ShapeLayer * l = sf->GetLayer(li);
        if(l == nullptr) continue;
        int a = l->GetAttributeIndex(attribute);
        if(a < 0) continue;
        for(int fi = 0; fi < l->GetFeatureCount(); fi++)
        {
            std::string s = l->GetAttributeValue(a,fi);
            char * e = nullptr;
            double d = std::strtod(s.c_str(),&e);
            if(e != s.c_str() && std::isfinite(d)) v.push_back((float)(d));
        }
    }
    return FHHistogramOf(std::move(v),bins);
}

// a region in longitude and latitude in the coordinates of a map (its corners and edge midpoints transformed)
inline bool FHViewInMap(GeoMapf * m, const BoundingBox & wgs84, BoundingBox & out)
{
    if(m == nullptr) return false;
    GeoProjection to = GeoProjection::FromString(m->projectionstring());
    GeoProjection from = GeoProjection::GetFromEPSG(4326);
    std::shared_ptr<GeoCoordTransformer> tr;
    if(to.IsValid() && !to.IsGeneric() && !from.IsEqualTo(to))
    {
        tr = GeoCoordTransformer::GetCoordTransformerSP(from,to);
    }
    double x0 = 1e300, x1 = -1e300, y0 = 1e300, y1 = -1e300;
    for(int i = 0; i <= 2; i++)
    {
        for(int j = 0; j <= 2; j++)
        {
            LSMVector2 p(wgs84.GetMinX() + (wgs84.GetMaxX() - wgs84.GetMinX()) * i * 0.5,wgs84.GetMinY() + (wgs84.GetMaxY() - wgs84.GetMinY()) * j * 0.5);
            if(tr) p = tr->Transform(p);
            if(!std::isfinite(p.x) || !std::isfinite(p.y)) continue;
            x0 = std::min(x0,(double)(p.x)); x1 = std::max(x1,(double)(p.x));
            y0 = std::min(y0,(double)(p.y)); y1 = std::max(y1,(double)(p.y));
        }
    }
    if(!(x1 > x0) || !(y1 > y0)) return false;
    out = BoundingBox(x0,x1,y0,y1);
    return true;
}

// the range for the colors from a histogram: low and high percentile (0 and 100: the full range)
inline bool FHRangeFromHistogram(const FHHistogram & h, double plow, double phigh, double & mn, double & mx)
{
    if(!h.valid) return false;
    if(plow <= 0.0 && phigh >= 100.0)
    {
        mn = h.mn;
        mx = h.mx;
    }else
    {
        mn = h.Percentile(plow);
        mx = h.Percentile(phigh);
    }
    if(!(mx > mn)) mx = mn + std::max(1e-6,std::fabs(mn) * 1e-6);
    return true;
}

#endif // FHHISTOGRAM_H
