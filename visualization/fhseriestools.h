#ifndef FHSERIESTOOLS_H
#define FHSERIESTOOLS_H

/*
 * Stacks of maps and decisions:
 *  - SeriesStatistics:  per cell statistics of a series of maps (as r.series): average, median, minimum, maximum,
 *                       range, stddev, sum, count, the trend (slope, offset, r2 of a line through the values), the
 *                       number of maps above a threshold, the first map above it, the map of the minimum or maximum,
 *                       a quantile, and growing degree days (r.series.accumulate)
 *  - FuzzyMembership:   a map to 0..1 membership with a linear, sigmoid, J shaped or Gaussian shape (as r.fuzzy)
 *  - MultiCriteria:     weighted overlay of criteria with weights given or from pairwise comparisons (the analytic
 *                       hierarchy process of Saaty, with the consistency ratio; as r.mcda.ahp)
 *  - RandomPoints:      random points in a map (all cells, classes in proportion or equal numbers per class, a
 *                       distance between points; as r.random and v.random)
 */

#include "fhgisutil.h"

namespace fhseries
{

// the statistic of the values (x: the positions of the maps for the trend; empty: 1, 2, ...)
inline double Statistic(const std::vector<double> & v, const std::vector<double> & x, const std::string & m, double threshold, double upper, double q)
{
    std::vector<double> ok;
    std::vector<double> xs;
    for(size_t i = 0; i < v.size(); i++) if(std::isfinite(v[i])) { ok.push_back(v[i]); xs.push_back(x.empty()? (double)(i + 1) : x[i]); }
    if(m == "count") return (double)(ok.size());
    if(ok.empty()) return std::nan("");
    if(m == "average") { double s = 0; for(double a : ok) s += a; return s / ok.size(); }
    if(m == "sum") { double s = 0; for(double a : ok) s += a; return s; }
    if(m == "minimum") return *std::min_element(ok.begin(),ok.end());
    if(m == "maximum") return *std::max_element(ok.begin(),ok.end());
    if(m == "range") return *std::max_element(ok.begin(),ok.end()) - *std::min_element(ok.begin(),ok.end());
    if(m == "stddev" || m == "variance")
    {
        double s = 0, ss = 0;
        for(double a : ok) { s += a; ss += a * a; }
        double mean = s / ok.size(), var = ok.size() > 1? (ss - ok.size() * mean * mean) / (ok.size() - 1) : 0.0;
        return m == "stddev"? std::sqrt(std::max(0.0,var)) : var;
    }
    if(m == "median" || m == "quantile")
    {
        std::sort(ok.begin(),ok.end());
        double p = (m == "median"? 0.5 : std::clamp(q,0.0,1.0)) * (ok.size() - 1);
        size_t lo = (size_t)(std::floor(p));
        return ok[lo] + (p - lo) * (ok[std::min(lo + 1,ok.size() - 1)] - ok[lo]);
    }
    if(m == "slope" || m == "offset" || m == "r2")
    {
        if(ok.size() < 2) return std::nan("");
        double sx = 0, sy = 0, sxx = 0, sxy = 0, syy = 0, n = (double)(ok.size());
        for(size_t i = 0; i < ok.size(); i++) { sx += xs[i]; sy += ok[i]; sxx += xs[i] * xs[i]; sxy += xs[i] * ok[i]; syy += ok[i] * ok[i]; }
        double d = n * sxx - sx * sx;
        if(std::fabs(d) < 1e-300) return std::nan("");
        double b = (n * sxy - sx * sy) / d, a = (sy - b * sx) / n;
        if(m == "slope") return b;
        if(m == "offset") return a;
        double sst = syy - sy * sy / n;
        double sse = 0;
        for(size_t i = 0; i < ok.size(); i++) { double e = ok[i] - (a + b * xs[i]); sse += e * e; }
        return sst > 0? 1.0 - sse / sst : 1.0;
    }
    if(m == "count_above") { int c = 0; for(double a : ok) if(a > threshold) c++; return c; }
    if(m == "first_above") { for(size_t i = 0; i < v.size(); i++) if(std::isfinite(v[i]) && v[i] > threshold) return (double)(i + 1); return 0.0; }
    if(m == "min_index" || m == "max_index")
    {
        int best = -1;
        for(size_t i = 0; i < v.size(); i++) if(std::isfinite(v[i]) && (best < 0 || (m == "min_index"? v[i] < v[(size_t)(best)] : v[i] > v[(size_t)(best)]))) best = (int)(i);
        return best + 1.0;
    }
    if(m == "gdd")
    {
        //(the degrees above the base, limited at the upper temperature)
        double s = 0;
        for(double a : ok) s += std::max(0.0,std::min(a,upper) - threshold);
        return s;
    }
    return std::nan("");
}

inline GeoMapf * Series(const std::vector<const GeoMapf *> & maps, const std::string & method, const std::vector<double> & x, double threshold, double upper, double q)
{
    const GeoMapf * like = maps[0];
    GeoMapf * out = fhgis::NewMV(like);
    fhgis::ParallelRows(like->nrRows(),[&](int r)
    {
        std::vector<double> v(maps.size());
        for(int c = 0; c < like->nrCols(); c++)
        {
            for(size_t k = 0; k < maps.size(); k++) { float a = maps[k]->data[r][c]; v[k] = fhgis::IsMV(a)? std::nan("") : a; }
            double s = Statistic(v,x,method,threshold,upper,q);
            if(std::isfinite(s)) out->data[r][c] = (float)(s);
        }
    });
    return out;
}

// membership: linear (0 below a, 1 from b to c, 0 above d; a ramp when only a < b), sigmoid (around b, width (c - a)),
// jshaped, gaussian (around b, width c)
inline double Fuzzy(double v, const std::string & shape, double a, double b, double c, double d, const std::string & side)
{
    if(!std::isfinite(v)) return std::nan("");
    auto ramp = [&](double x, double lo, double hi)
    {
        if(hi <= lo) return x >= hi? 1.0 : 0.0;
        double t = std::clamp((x - lo) / (hi - lo),0.0,1.0);
        if(shape == "linear") return t;
        if(shape == "sigmoid") return std::pow(std::sin(t * 3.14159265358979 / 2.0),2.0);
        if(shape == "jshaped") { double w = hi - lo; double z = std::max(0.0,hi - x) / w; return 1.0 / (1.0 + z * z * 10.0); }
        return t;
    };
    if(shape == "gaussian") return std::exp(-0.5 * (v - b) * (v - b) / std::max(1e-300,c * c));
    double up = ramp(v,a,b);
    double down = 1.0 - ramp(v,c,d);
    if(side == "increasing") return up;
    if(side == "decreasing") return 1.0 - ramp(v,a,b);
    return std::min(up,down);
}

// the weights of a pairwise comparison matrix (the principal eigenvector, power iteration) and the consistency ratio
inline std::vector<double> Ahp(const std::vector<std::vector<double>> & m, double & cr)
{
    size_t n = m.size();
    std::vector<double> w(n,1.0 / n);
    double lambda = 0;
    for(int it = 0; it < 1000; it++)
    {
        std::vector<double> v(n,0.0);
        for(size_t i = 0; i < n; i++) for(size_t j = 0; j < n; j++) v[i] += m[i][j] * w[j];
        double s = 0;
        for(double a : v) s += a;
        lambda = 0;
        for(size_t i = 0; i < n; i++) lambda += v[i] / w[i];
        lambda /= n;
        for(double & a : v) a /= s;
        double diff = 0;
        for(size_t i = 0; i < n; i++) diff += std::fabs(v[i] - w[i]);
        w = v;
        if(diff < 1e-14) break;
    }
    static const double ri[16] = {0,0,0,0.58,0.90,1.12,1.24,1.32,1.41,1.45,1.49,1.51,1.48,1.56,1.57,1.59};
    double ci = n > 1? (lambda - n) / (n - 1) : 0.0;
    cr = n >= 3 && n < 16? ci / ri[n] : 0.0;
    return w;
}

// random cells: in all cells with a value (and not 0 when nonzero), per class (proportional or equal), at least
// min_dist (m) apart
struct Sample { int r, c; double v; int stratum; };
inline std::vector<Sample> Random(const GeoMapf * m, int count, const std::string & strat, double min_dist, bool nonzero, unsigned seed)
{
    std::mt19937 rng(seed);
    std::map<int,std::vector<int>> cells;
    int R = m->nrRows(), C = m->nrCols();
    for(int r = 0; r < R; r++) for(int c = 0; c < C; c++)
    {
        float v = m->data[r][c];
        if(fhgis::IsMV(v) || (nonzero && v == 0.0f)) continue;
        cells[strat == "none"? 0 : (int)(std::lround(v))].push_back(r * C + c);
    }
    size_t total = 0;
    for(auto & kv : cells) total += kv.second.size();
    std::vector<Sample> out;
    if(total == 0) return out;
    double dx, dy;
    fhgis::CellMeters(m,dx,dy);
    //(a grid of the chosen points for the distance)
    double gc = std::max(min_dist,std::max(dx,dy));
    std::map<std::pair<int,int>,std::vector<int>> grid;
    auto far_enough = [&](int r, int c)
    {
        if(min_dist <= 0) return true;
        double x = c * dx, y = r * dy;
        int gx = (int)(x / gc), gy = (int)(y / gc);
        for(int a = gx - 1; a <= gx + 1; a++) for(int b = gy - 1; b <= gy + 1; b++)
        {
            auto it = grid.find({a,b});
            if(it == grid.end()) continue;
            for(int k : it->second) if(std::hypot(out[(size_t)(k)].c * dx - x,out[(size_t)(k)].r * dy - y) < min_dist) return false;
        }
        return true;
    };
    for(auto & kv : cells)
    {
        int want = strat == "equal"? (int)(std::ceil((double)(count) / cells.size())) : (int)(std::lround((double)(count) * kv.second.size() / total));
        if(strat == "none") want = count;
        std::vector<int> v = kv.second;
        std::shuffle(v.begin(),v.end(),rng);
        int got = 0;
        for(int i : v)
        {
            if(got >= want) break;
            int r = i / C, c = i % C;
            if(!far_enough(r,c)) continue;
            out.push_back({r,c,m->data[r][c],kv.first});
            grid[{(int)(c * dx / gc),(int)(r * dy / gc)}].push_back((int)(out.size()) - 1);
            got++;
        }
    }
    return out;
}

} // namespace fhseries

// (defined in fhseriestools.cpp: the tools are registered in one file, not compiled in every file that includes
// this one)
void FHRegisterSeriesTools();

#endif // FHSERIESTOOLS_H
