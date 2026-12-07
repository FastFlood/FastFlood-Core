#ifndef FHSTATSTOOLS_H
#define FHSTATSTOOLS_H

/*
 * Statistics tools (Statistics in the Tools ribbon):
 *  - Statistics: summary of the cells of a map or a number attribute of shapes (count, missing, min, max, mean, median,
 *    standard deviation, skewness, kurtosis, sum, percentiles) and a histogram, in the log of the run
 *  - Correlation and errors: two maps on one grid (or two attributes of shapes): Pearson and Spearman correlation,
 *    linear regression, RMSE, MAE, bias, Nash-Sutcliffe efficiency; the difference as a map
 *  - Zonal statistics: the statistics of a map per zone (a map of zone numbers, or polygons), per zone in the log and as a map
 *  - Standardize: a map rescaled (z-score, 0 to 1 between min and max or between percentiles)
 */

#include <string>
#include <vector>
#include <map>
#include <cmath>
#include <algorithm>
#include <sstream>
#include <cstdio>
#include <functional>
#include <memory>
#include "../common/registry/toolregistry.h"
#include "../geospatial/map/map.h"
#include "../geospatial/shape/shapefile.h"
#include "../algorithms/rasteralgorithms/rasterize.h"

namespace fhstats
{

// shows a chart (title, csv, options as ChartShow) in the Charts panel of the interface; set by the interface
inline std::function<void(const std::string &, const std::string &, const std::string &)> & ChartHook()
{
    static std::function<void(const std::string &, const std::string &, const std::string &)> f;
    return f;
}
inline void ShowChart(const std::string & title, const std::string & csv, const std::string & options)
{
    if(ChartHook()) ChartHook()(title,csv,options);
}

struct Summary
{
    size_t n = 0, missing = 0;
    double mn = 0, mx = 0, mean = 0, sd = 0, skew = 0, kurt = 0, sum = 0;
    std::vector<double> sorted;
    double Q(double p) const
    {
        if(sorted.empty()) return NAN;
        double f = std::clamp(p/100.0,0.0,1.0) * (double)(sorted.size() - 1);
        size_t i = (size_t)(f), j = std::min(sorted.size() - 1,i + 1);
        return sorted[i] + (sorted[j] - sorted[i]) * (f - (double)(i));
    }
};

inline Summary Summarize(std::vector<double> v, size_t missing = 0)
{
    Summary s;
    s.missing = missing;
    v.erase(std::remove_if(v.begin(),v.end(),[&](double x){ return !std::isfinite(x); }),v.end());
    s.n = v.size();
    if(v.empty()) return s;
    std::sort(v.begin(),v.end());
    s.mn = v.front();
    s.mx = v.back();
    for(double x : v) s.sum += x;
    s.mean = s.sum/(double)(s.n);
    double m2 = 0, m3 = 0, m4 = 0;
    for(double x : v) { double d = x - s.mean; m2 += d * d; m3 += d * d * d; m4 += d * d * d * d; }
    m2 /= (double)(s.n); m3 /= (double)(s.n); m4 /= (double)(s.n);
    s.sd = s.n > 1? std::sqrt(m2 * (double)(s.n)/(double)(s.n - 1)) : 0.0;
    s.skew = m2 > 0? m3/std::pow(m2,1.5) : 0.0;
    s.kurt = m2 > 0? m4/(m2 * m2) - 3.0 : 0.0;
    s.sorted = std::move(v);
    return s;
}

// a statistic of a summary by its name: mean, sum, min, max, median, sd, count (not a number without values, but count)
inline double Statistic(const Summary & s, const std::string & name)
{
    if(name == "count") return (double)(s.n);
    if(s.n == 0) return NAN;
    if(name == "sum") return s.sum;
    if(name == "min") return s.mn;
    if(name == "max") return s.mx;
    if(name == "median") return s.Q(50);
    if(name == "sd") return s.sd;
    return s.mean;
}

inline std::vector<double> MapValues(GeoMapf * m, size_t & missing)
{
    std::vector<double> v;
    missing = 0;
    v.reserve((size_t)(m->nrRows()) * m->nrCols());
    for(int r = 0; r < m->nrRows(); r++)
        for(int c = 0; c < m->nrCols(); c++)
        {
            float x = m->data[r][c];
            if(pcr::isMV(x) || !std::isfinite(x)) missing++;
            else v.push_back(x);
        }
    return v;
}

inline bool AttributeValues(ShapeFile * sf, const std::string & attr, std::vector<double> & v, size_t & missing, std::string & err)
{
    bool found = false;
    missing = 0;
    for(int li = 0; li < sf->GetLayerCount(); li++)
    {
        ShapeLayer * l = sf->GetLayer(li);
        if(l == nullptr) continue;
        int a = l->GetAttributeIndex(attr);
        if(a < 0) continue;
        found = true;
        for(int fi = 0; fi < l->GetFeatureCount(); fi++)
        {
            std::string s = l->GetAttributeValue(a,fi);
            char * e = nullptr;
            double d = std::strtod(s.c_str(),&e);
            if(e == s.c_str() || !std::isfinite(d)) missing++;
            else v.push_back(d);
        }
    }
    if(!found) err = "The shapes have no attribute " + attr;
    return found;
}

inline std::string Num(double x)
{
    char b[64];
    std::snprintf(b,sizeof(b),"%.6g",x);
    return b;
}

// the summary as lines for the log, with a histogram drawn with characters
inline void LogSummary(ToolContext & ctx, const Summary & s, const std::string & what, int bins = 20)
{
    ctx.Log("Statistics of " + what);
    ctx.Log("  count " + std::to_string(s.n) + ", missing " + std::to_string(s.missing));
    if(s.n == 0) return;
    ctx.Log("  min " + Num(s.mn) + ", max " + Num(s.mx) + ", range " + Num(s.mx - s.mn));
    ctx.Log("  mean " + Num(s.mean) + ", median " + Num(s.Q(50)) + ", standard deviation " + Num(s.sd) + ", sum " + Num(s.sum));
    ctx.Log("  skewness " + Num(s.skew) + ", excess kurtosis " + Num(s.kurt) + ", coefficient of variation " + Num(s.mean != 0.0? s.sd/std::fabs(s.mean) : NAN));
    std::string q = "  percentiles:";
    for(double p : {1.0,2.0,5.0,10.0,25.0,50.0,75.0,90.0,95.0,98.0,99.0}) q += " " + Num(p) + "%=" + Num(s.Q(p));
    ctx.Log(q);
    if(s.mx > s.mn)
    {
        std::vector<size_t> h((size_t)(bins),0);
        for(double x : s.sorted) h[(size_t)(std::clamp((int)((x - s.mn)/(s.mx - s.mn) * bins),0,bins - 1))]++;
        size_t hm = *std::max_element(h.begin(),h.end());
        ctx.Log("  histogram:");
        for(int b = 0; b < bins; b++)
        {
            double a0 = s.mn + (s.mx - s.mn) * b/bins, a1 = s.mn + (s.mx - s.mn) * (b + 1)/bins;
            int w = hm > 0? (int)(std::lround(40.0 * h[(size_t)(b)]/hm)) : 0;
            char line[160];
            std::snprintf(line,sizeof(line),"  %12.5g - %-12.5g %8zu %s",a0,a1,h[(size_t)(b)],std::string((size_t)(w),'#').c_str());
            ctx.Log(line);
        }
    }
}

// the ranks of values (ties: the mean rank)
inline std::vector<double> Ranks(const std::vector<double> & v)
{
    std::vector<size_t> idx(v.size());
    for(size_t i = 0; i < idx.size(); i++) idx[i] = i;
    std::sort(idx.begin(),idx.end(),[&](size_t a, size_t b){ return v[a] < v[b]; });
    std::vector<double> r(v.size());
    for(size_t i = 0; i < idx.size();)
    {
        size_t j = i;
        while(j + 1 < idx.size() && v[idx[j + 1]] == v[idx[i]]) j++;
        double rk = 0.5 * (double)(i + j) + 1.0;
        for(size_t k = i; k <= j; k++) r[idx[k]] = rk;
        i = j + 1;
    }
    return r;
}

inline double Pearson(const std::vector<double> & a, const std::vector<double> & b)
{
    size_t n = a.size();
    if(n < 2) return NAN;
    double ma = 0, mb = 0;
    for(size_t i = 0; i < n; i++) { ma += a[i]; mb += b[i]; }
    ma /= (double)(n); mb /= (double)(n);
    double sab = 0, saa = 0, sbb = 0;
    for(size_t i = 0; i < n; i++) { sab += (a[i] - ma) * (b[i] - mb); saa += (a[i] - ma) * (a[i] - ma); sbb += (b[i] - mb) * (b[i] - mb); }
    return (saa > 0 && sbb > 0)? sab/std::sqrt(saa * sbb) : NAN;
}

} // namespace fhstats

// (defined in fhstatstools.cpp: the tools are registered in one file, not compiled in every file that includes
// this one)
void FHRegisterStatisticsTools();

#endif // FHSTATSTOOLS_H
