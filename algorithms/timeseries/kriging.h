#ifndef FHTS_KRIGING_H
#define FHTS_KRIGING_H

/*
 * Kriging of points (x, y, value) with its uncertainty:
 *  - the experimental variogram (pairs binned by distance, a sample of the pairs for many points) and its fit:
 *    spherical, exponential, gaussian or linear with a nugget (weighted least squares over a range of ranges)
 *  - ordinary kriging with a local neighbourhood (the n nearest points from a bucket grid, so a grid of millions of
 *    cells takes seconds): the estimate and the kriging variance
 *  - collocated simple cokriging (Markov model 1): a sparse primary variable and a dense secondary one (a map that is
 *    known everywhere, for example the elevation for temperature), correlated; the secondary at the point itself
 *    corrects the estimate of the primary, the uncertainty shrinks where the correlation is strong
 * 1D series are points with y = 0.
 */

#include <vector>
#include <string>
#include <cmath>
#include <algorithm>
#include <numeric>
#include <random>
#include <map>

namespace fhts
{

struct Variogram
{
    std::string model = "spherical";     // spherical, exponential, gaussian, linear
    double nugget = 0.0, sill = 1.0, range = 1.0;   // sill: the partial sill (above the nugget)
    double Gamma(double h) const
    {
        if(h <= 0.0) return 0.0;
        double r = std::max(range,1e-12), u = h / r, f;
        if(model == "exponential") f = 1.0 - std::exp(-3.0 * u);
        else if(model == "gaussian") f = 1.0 - std::exp(-3.0 * u * u);
        else if(model == "linear") f = std::min(1.0,u);
        else f = u >= 1.0? 1.0 : 1.5 * u - 0.5 * u * u * u;
        return nugget + sill * f;
    }
    double Total() const { return nugget + sill; }
};

struct Points
{
    std::vector<double> x, y, v;
};

// equal coordinates averaged (they would make the kriging system singular), missing values left out
inline Points CleanPoints(const Points & p)
{
    std::map<std::pair<double,double>,std::pair<double,int>> m;
    for(size_t i = 0; i < p.v.size(); i++)
    {
        if(!std::isfinite(p.x[i]) || !std::isfinite(p.y[i]) || !std::isfinite(p.v[i])) continue;
        auto & e = m[{p.x[i],p.y[i]}];
        e.first += p.v[i];
        e.second++;
    }
    Points q;
    for(const auto & kv : m) { q.x.push_back(kv.first.first); q.y.push_back(kv.first.second); q.v.push_back(kv.second.first / kv.second.second); }
    return q;
}

struct VariogramBins
{
    std::vector<double> lag, gamma;
    std::vector<size_t> pairs;
};

// the experimental variogram in bins of distance up to max_lag (0: a third of the diagonal of the points)
inline VariogramBins Experimental(const Points & p, int bins = 15, double max_lag = 0.0, unsigned seed = 1)
{
    size_t n = p.v.size();
    VariogramBins b;
    if(n < 3) return b;
    double x0 = *std::min_element(p.x.begin(),p.x.end()), x1 = *std::max_element(p.x.begin(),p.x.end());
    double y0 = *std::min_element(p.y.begin(),p.y.end()), y1 = *std::max_element(p.y.begin(),p.y.end());
    if(max_lag <= 0.0) max_lag = std::hypot(x1 - x0,y1 - y0) / 3.0;
    if(max_lag <= 0.0) return b;
    std::vector<double> sum(bins,0.0), dist(bins,0.0);
    std::vector<size_t> cnt(bins,0);
    auto add = [&](size_t i, size_t j)
    {
        double h = std::hypot(p.x[i] - p.x[j],p.y[i] - p.y[j]);
        if(h <= 0.0 || h > max_lag) return;
        int k = std::min(bins - 1,(int)(h / max_lag * bins));
        double d = p.v[i] - p.v[j];
        sum[k] += 0.5 * d * d; dist[k] += h; cnt[k]++;
    };
    size_t all = n * (n - 1) / 2;
    if(all <= 2000000)
    {
        for(size_t i = 0; i < n; i++) for(size_t j = i + 1; j < n; j++) add(i,j);
    }else
    {
        std::mt19937 rng(seed);
        std::uniform_int_distribution<size_t> u(0,n - 1);
        for(size_t k = 0; k < 2000000; k++) { size_t i = u(rng), j = u(rng); if(i != j) add(i,j); }
    }
    for(int k = 0; k < bins; k++) if(cnt[k] > 0) { b.lag.push_back(dist[k] / cnt[k]); b.gamma.push_back(sum[k] / cnt[k]); b.pairs.push_back(cnt[k]); }
    return b;
}

// the fit of a model to the experimental variogram: for every range of a series the nugget and sill by weighted least
// squares (weights: pairs / lag^2, the near lags count most), the best range; model "auto": the best of the four
inline Variogram FitVariogram(const VariogramBins & b, const std::string & model = "auto", double variance = 1.0)
{
    Variogram best;
    best.model = model == "auto"? "spherical" : model;
    if(b.lag.empty()) { best.sill = std::max(variance,1e-12); best.range = 1.0; return best; }
    double maxlag = b.lag.back();
    double best_err = 1e300;
    std::vector<std::string> models = model == "auto"? std::vector<std::string>{"spherical","exponential","gaussian","linear"} : std::vector<std::string>{model};
    for(const std::string & m : models)
    {
        for(int k = 0; k < 40; k++)
        {
            Variogram v;
            v.model = m;
            v.range = maxlag * std::pow(10.0,-1.3 + 1.6 * k / 39.0);
            //gamma = nugget + sill f(h): linear in nugget and sill
            double s11 = 0, s12 = 0, s22 = 0, t1 = 0, t2 = 0;
            for(size_t i = 0; i < b.lag.size(); i++)
            {
                v.nugget = 0.0; v.sill = 1.0;
                double f = v.Gamma(b.lag[i]);
                double w = (double)(b.pairs[i]) / std::max(1e-12,b.lag[i] * b.lag[i]);
                s11 += w; s12 += w * f; s22 += w * f * f; t1 += w * b.gamma[i]; t2 += w * f * b.gamma[i];
            }
            double det = s11 * s22 - s12 * s12, c0 = 0.0, c1 = 0.0;
            if(std::fabs(det) > 1e-300) { c0 = (s22 * t1 - s12 * t2) / det; c1 = (s11 * t2 - s12 * t1) / det; }
            if(c0 < 0.0 || std::fabs(det) <= 1e-300) { c0 = 0.0; c1 = s22 > 0? t2 / s22 : 0.0; }
            if(c1 < 0.0) { c1 = 0.0; c0 = s11 > 0? t1 / s11 : 0.0; }
            v.nugget = c0; v.sill = std::max(c1,1e-12 * std::max(variance,1e-12));
            double err = 0.0;
            for(size_t i = 0; i < b.lag.size(); i++) { double d = v.Gamma(b.lag[i]) - b.gamma[i]; err += (double)(b.pairs[i]) / std::max(1e-12,b.lag[i] * b.lag[i]) * d * d; }
            if(err < best_err) { best_err = err; best = v; }
        }
    }
    return best;
}

// the nearest points of a location: a grid of buckets of the points
class PointIndex
{
    const Points & m_P;
    double m_X0 = 0, m_Y0 = 0, m_Cell = 1;
    int m_NX = 1, m_NY = 1;
    std::vector<std::vector<int>> m_B;
public:
    explicit PointIndex(const Points & p) : m_P(p)
    {
        size_t n = p.v.size();
        if(n == 0) return;
        double x1 = *std::max_element(p.x.begin(),p.x.end()), y1 = *std::max_element(p.y.begin(),p.y.end());
        m_X0 = *std::min_element(p.x.begin(),p.x.end()); m_Y0 = *std::min_element(p.y.begin(),p.y.end());
        double area = std::max((x1 - m_X0) * (y1 - m_Y0),1e-12);
        m_Cell = std::max(std::sqrt(area / std::max<size_t>(1,n / 4)),1e-9);
        if(x1 - m_X0 <= 0 || y1 - m_Y0 <= 0) m_Cell = std::max(std::max(x1 - m_X0,y1 - m_Y0) / std::max<size_t>(1,n / 4),1e-9);
        m_NX = std::max(1,(int)((x1 - m_X0) / m_Cell) + 1); m_NY = std::max(1,(int)((y1 - m_Y0) / m_Cell) + 1);
        m_B.assign((size_t)(m_NX) * m_NY,{});
        for(size_t i = 0; i < n; i++) m_B[(size_t)(Cy(p.y[i])) * m_NX + Cx(p.x[i])].push_back((int)(i));
    }
    int Cx(double x) const { return std::clamp((int)((x - m_X0) / m_Cell),0,m_NX - 1); }
    int Cy(double y) const { return std::clamp((int)((y - m_Y0) / m_Cell),0,m_NY - 1); }
    // the k nearest points (rings of buckets until k are found and no nearer can be outside)
    void Nearest(double x, double y, size_t k, std::vector<int> & out) const
    {
        out.clear();
        size_t n = m_P.v.size();
        k = std::min(k,n);
        if(k == 0) return;
        // all points: no search
        if(k == n) { for(size_t i = 0; i < n; i++) out.push_back((int)(i)); return; }
        std::vector<std::pair<double,int>> cand;
        int cx = Cx(x), cy = Cy(y);
        for(int ring = 0;; ring++)
        {
            for(int j = cy - ring; j <= cy + ring; j++) for(int i = cx - ring; i <= cx + ring; i++)
            {
                if(std::max(std::abs(i - cx),std::abs(j - cy)) != ring) continue;
                if(i < 0 || j < 0 || i >= m_NX || j >= m_NY) continue;
                for(int q : m_B[(size_t)(j) * m_NX + i]) cand.push_back({std::hypot(m_P.x[(size_t)q] - x,m_P.y[(size_t)q] - y),q});
            }
            bool outside = cx - ring <= 0 && cy - ring <= 0 && cx + ring >= m_NX - 1 && cy + ring >= m_NY - 1;
            if(cand.size() >= k)
            {
                std::nth_element(cand.begin(),cand.begin() + (long)(k) - 1,cand.end());
                // a point in the next ring is at least ring * cell away
                if(cand[k - 1].first <= ring * m_Cell || outside) break;
            }
            if(outside) break;
        }
        std::partial_sort(cand.begin(),cand.begin() + (long)(std::min(k,cand.size())),cand.end());
        for(size_t i = 0; i < k && i < cand.size(); i++) out.push_back(cand[i].second);
    }
};

// solves a x = b (n x n, row major) by Gaussian elimination with partial pivoting (false: singular)
inline bool SolveDense(std::vector<double> a, std::vector<double> & b, int n)
{
    for(int c = 0; c < n; c++)
    {
        int p = c;
        for(int r = c + 1; r < n; r++) if(std::fabs(a[(size_t)(r) * n + c]) > std::fabs(a[(size_t)(p) * n + c])) p = r;
        if(std::fabs(a[(size_t)(p) * n + c]) < 1e-14) return false;
        if(p != c) { for(int k = 0; k < n; k++) std::swap(a[(size_t)(p) * n + k],a[(size_t)(c) * n + k]); std::swap(b[(size_t)(p)],b[(size_t)(c)]); }
        for(int r = c + 1; r < n; r++)
        {
            double f = a[(size_t)(r) * n + c] / a[(size_t)(c) * n + c];
            if(f == 0.0) continue;
            for(int k = c; k < n; k++) a[(size_t)(r) * n + k] -= f * a[(size_t)(c) * n + k];
            b[(size_t)(r)] -= f * b[(size_t)(c)];
        }
    }
    for(int r = n - 1; r >= 0; r--)
    {
        double s = b[(size_t)(r)];
        for(int k = r + 1; k < n; k++) s -= a[(size_t)(r) * n + k] * b[(size_t)(k)];
        b[(size_t)(r)] = s / a[(size_t)(r) * n + r];
    }
    return true;
}

// the inverse of a (n x n, row major) by Gauss-Jordan elimination with partial pivoting (false: singular)
inline bool InvertDense(std::vector<double> a, std::vector<double> & inv, int n)
{
    inv.assign((size_t)(n) * n,0.0);
    for(int i = 0; i < n; i++) inv[(size_t)(i) * n + i] = 1.0;
    for(int c = 0; c < n; c++)
    {
        int p = c;
        for(int r = c + 1; r < n; r++) if(std::fabs(a[(size_t)(r) * n + c]) > std::fabs(a[(size_t)(p) * n + c])) p = r;
        if(std::fabs(a[(size_t)(p) * n + c]) < 1e-14) return false;
        if(p != c) for(int k = 0; k < n; k++) { std::swap(a[(size_t)(p) * n + k],a[(size_t)(c) * n + k]); std::swap(inv[(size_t)(p) * n + k],inv[(size_t)(c) * n + k]); }
        double d = a[(size_t)(c) * n + c];
        for(int k = 0; k < n; k++) { a[(size_t)(c) * n + k] /= d; inv[(size_t)(c) * n + k] /= d; }
        for(int r = 0; r < n; r++)
        {
            if(r == c) continue;
            double f = a[(size_t)(r) * n + c];
            if(f == 0.0) continue;
            for(int k = 0; k < n; k++) { a[(size_t)(r) * n + k] -= f * a[(size_t)(c) * n + k]; inv[(size_t)(r) * n + k] -= f * inv[(size_t)(c) * n + k]; }
        }
    }
    return true;
}

// the kriging system of a set of neighbours, inverted once and kept while the next locations have the same
// neighbours (neighbouring cells of a grid nearly always do: then a location costs only n^2 operations)
struct KrigingCache
{
    std::vector<int> nb;
    std::vector<double> inv;
    bool ok = false;
};

// ordinary kriging at (x, y) from the neighbours: the estimate and the kriging variance
inline bool KrigeAt(const Points & p, const PointIndex & idx, const Variogram & vg, double x, double y, size_t neighbours, double & est, double & var, std::vector<int> & nb,
                    KrigingCache * cache = nullptr)
{
    idx.Nearest(x,y,neighbours,nb);
    int n = (int)(nb.size());
    if(n == 0) return false;
    if(n == 1) { est = p.v[(size_t)nb[0]]; var = vg.Gamma(std::hypot(p.x[(size_t)nb[0]] - x,p.y[(size_t)nb[0]] - y)) * 2.0; return true; }
    int m = n + 1;
    KrigingCache local;
    KrigingCache & kc = cache? *cache : local;
    // the same neighbours in any order: sorted for the comparison
    std::sort(nb.begin(),nb.end());
    if(kc.nb != nb)
    {
        std::vector<double> a((size_t)(m) * m,0.0);
        for(int i = 0; i < n; i++)
        {
            size_t pi = (size_t)nb[(size_t)i];
            for(int j = 0; j < n; j++)
            {
                size_t pj = (size_t)nb[(size_t)j];
                a[(size_t)(i) * m + j] = i == j? 0.0 : vg.Gamma(std::hypot(p.x[pi] - p.x[pj],p.y[pi] - p.y[pj]));
            }
            a[(size_t)(i) * m + n] = 1.0;
            a[(size_t)(n) * m + i] = 1.0;
        }
        kc.nb = nb;
        kc.ok = InvertDense(a,kc.inv,m);
    }
    if(!kc.ok)
    {
        // nearly equal points: the mean of the neighbours
        double s = 0.0;
        for(int i = 0; i < n; i++) s += p.v[(size_t)nb[(size_t)i]];
        est = s / n; var = vg.Total();
        return true;
    }
    std::vector<double> b((size_t)(m));
    for(int i = 0; i < n; i++) { size_t pi = (size_t)nb[(size_t)i]; b[(size_t)i] = vg.Gamma(std::hypot(p.x[pi] - x,p.y[pi] - y)); }
    b[(size_t)n] = 1.0;
    est = 0.0; var = 0.0;
    for(int i = 0; i < m; i++)
    {
        double w = 0.0;
        const double * row = &kc.inv[(size_t)(i) * m];
        for(int k = 0; k < m; k++) w += row[k] * b[(size_t)k];
        if(i < n) est += w * p.v[(size_t)nb[(size_t)i]];
        var += w * b[(size_t)i];
    }
    var = std::max(0.0,var);
    return true;
}

// collocated simple cokriging (Markov model 1) at (x, y): the primary points with the secondary at them (sec), the
// secondary at the location (s0); the correlation and the means and deviations of the two from the points
struct CoKrigingModel
{
    Variogram vg;                // of the standardized primary (sill + nugget = 1)
    double rho = 0.0;            // the correlation of primary and secondary
    double m1 = 0.0, s1 = 1.0, m2 = 0.0, s2 = 1.0;
};

inline bool CoKrigeAt(const Points & p, const PointIndex & idx, const CoKrigingModel & cm, double x, double y, double s0,
                      size_t neighbours, double & est, double & var, std::vector<int> & nb)
{
    idx.Nearest(x,y,neighbours,nb);
    int n = (int)(nb.size());
    if(n == 0 || !std::isfinite(s0)) return false;
    auto rho11 = [&](double h) { return 1.0 - cm.vg.Gamma(h) / std::max(1e-12,cm.vg.Total()); };
    int m = n + 1;
    std::vector<double> a((size_t)(m) * m,0.0), b((size_t)(m),0.0);
    for(int i = 0; i < n; i++)
    {
        size_t pi = (size_t)nb[(size_t)i];
        for(int j = 0; j < n; j++)
        {
            size_t pj = (size_t)nb[(size_t)j];
            a[(size_t)(i) * m + j] = i == j? 1.0 : rho11(std::hypot(p.x[pi] - p.x[pj],p.y[pi] - p.y[pj]));
        }
        double r0 = rho11(std::hypot(p.x[pi] - x,p.y[pi] - y));
        a[(size_t)(i) * m + n] = cm.rho * r0;
        a[(size_t)(n) * m + i] = cm.rho * r0;
        b[(size_t)i] = r0;
    }
    a[(size_t)(n) * m + n] = 1.0;
    b[(size_t)n] = cm.rho;
    std::vector<double> rhs = b;
    if(!SolveDense(a,b,m)) return false;
    double z = b[(size_t)n] * (s0 - cm.m2) / cm.s2, cov = b[(size_t)n] * rhs[(size_t)n];
    for(int i = 0; i < n; i++)
    {
        size_t pi = (size_t)nb[(size_t)i];
        z += b[(size_t)i] * (p.v[pi] - cm.m1) / cm.s1;
        cov += b[(size_t)i] * rhs[(size_t)i];
    }
    est = cm.m1 + cm.s1 * z;
    var = std::max(0.0,cm.s1 * cm.s1 * (1.0 - cov));
    return true;
}

// kriging of many locations at once (in parallel): est and var get a value per location (NaN where none)
inline void KrigeMany(const Points & p, const Variogram & vg, const std::vector<double> & x, const std::vector<double> & y, size_t neighbours,
                      std::vector<double> & est, std::vector<double> & var)
{
    PointIndex idx(p);
    est.assign(x.size(),std::nan(""));
    var.assign(x.size(),std::nan(""));
    #pragma omp parallel
    {
        std::vector<int> nb;
        KrigingCache kc;
        #pragma omp for schedule(monotonic:dynamic,256)
        for(long long i = 0; i < (long long)(x.size()); i++)
        {
            double e, v;
            if(KrigeAt(p,idx,vg,x[(size_t)i],y[(size_t)i],neighbours,e,v,nb,&kc)) { est[(size_t)i] = e; var[(size_t)i] = v; }
        }
    }
}

// the model of collocated cokriging from the points and the secondary at them: the correlation, the means and
// deviations, and the variogram of the standardized primary
inline CoKrigingModel FitCoKriging(const Points & p, const std::vector<double> & sec, const std::string & model = "auto")
{
    CoKrigingModel cm;
    size_t n = p.v.size();
    double a = 0, b = 0, aa = 0, bb = 0, ab = 0;
    size_t k = 0;
    for(size_t i = 0; i < n; i++)
    {
        if(!std::isfinite(sec[i])) continue;
        a += p.v[i]; b += sec[i]; aa += p.v[i] * p.v[i]; bb += sec[i] * sec[i]; ab += p.v[i] * sec[i]; k++;
    }
    if(k < 3) return cm;
    cm.m1 = a / k; cm.m2 = b / k;
    double v1 = aa / k - cm.m1 * cm.m1, v2 = bb / k - cm.m2 * cm.m2;
    cm.s1 = std::sqrt(std::max(v1,1e-24)); cm.s2 = std::sqrt(std::max(v2,1e-24));
    cm.rho = std::clamp((ab / k - cm.m1 * cm.m2) / (cm.s1 * cm.s2),-0.99,0.99);
    Points z = p;
    for(double & v : z.v) v = (v - cm.m1) / cm.s1;
    cm.vg = FitVariogram(Experimental(z),model,1.0);
    // the standardized variable has a variance of 1: the model scaled to it
    double t = cm.vg.Total();
    if(t > 0.0) { cm.vg.nugget /= t; cm.vg.sill /= t; }
    return cm;
}

// collocated cokriging of many locations; s0: the secondary at the locations
inline void CoKrigeMany(const Points & p, const CoKrigingModel & cm, const std::vector<double> & x, const std::vector<double> & y, const std::vector<double> & s0,
                        size_t neighbours, std::vector<double> & est, std::vector<double> & var)
{
    PointIndex idx(p);
    est.assign(x.size(),std::nan(""));
    var.assign(x.size(),std::nan(""));
    #pragma omp parallel
    {
        std::vector<int> nb;
        #pragma omp for schedule(monotonic:dynamic,256)
        for(long long i = 0; i < (long long)(x.size()); i++)
        {
            double e, v;
            if(CoKrigeAt(p,idx,cm,x[(size_t)i],y[(size_t)i],s0[(size_t)i],neighbours,e,v,nb)) { est[(size_t)i] = e; var[(size_t)i] = v; }
        }
    }
}

// ordinary kriging of a series (x, value) at xi with a fitted variogram (model: auto or a model name); var: the
// kriging variance at xi (may be null)
inline std::vector<double> Krige1D(const std::vector<double> & x, const std::vector<double> & v, const std::vector<double> & xi, std::vector<double> * var = nullptr,
                                   const std::string & model = "auto", size_t neighbours = 16)
{
    Points p;
    for(size_t i = 0; i < x.size() && i < v.size(); i++) { p.x.push_back(x[i]); p.y.push_back(0.0); p.v.push_back(v[i]); }
    p = CleanPoints(p);
    std::vector<double> est, vr, yi(xi.size(),0.0);
    if(p.v.empty()) { if(var) var->assign(xi.size(),std::nan("")); return std::vector<double>(xi.size(),std::nan("")); }
    double m = std::accumulate(p.v.begin(),p.v.end(),0.0) / p.v.size(), s = 0.0;
    for(double a : p.v) s += (a - m) * (a - m);
    Variogram vg = FitVariogram(Experimental(p),model,s / std::max<size_t>(1,p.v.size() - 1));
    KrigeMany(p,vg,xi,yi,neighbours,est,vr);
    if(var) *var = vr;
    return est;
}

}

#endif
