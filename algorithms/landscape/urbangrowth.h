#ifndef FHALG_URBANGROWTH_H
#define FHALG_URBANGROWTH_H

/*
 * Urban growth as patches (in the spirit of FUTURES, r.futures, written anew):
 *  - potential: the chance that an undeveloped cell is developed, a logistic model of predictors (maps: slope,
 *    distance to roads, to the centre, protected land, ...) and the development pressure (the developed cells around
 *    a cell, weighted by 1 / distance^gamma within a radius; it grows as the town grows); the coefficients fitted to
 *    a past change (developed at an earlier date and later: iteratively reweighted least squares) or given
 *  - demand: the cells to develop every step
 *  - patch growing: seeds drawn by their potential; from every seed a patch of a size drawn from a lognormal
 *    distribution grows into the neighbouring undeveloped cells with the highest potential (compactness: how much
 *    the potential decides, versus a random choice), until the demand of the step is met
 * Cells that can not be developed (water, protected): NaN in the potential, or 0.
 */

#include <vector>
#include <random>
#include <cmath>
#include <algorithm>
#include <numeric>
#include <string>
#include <functional>
#include "../grid.h"

namespace fhalg
{

struct LogisticModel { std::vector<double> coef; std::vector<double> mean, sd; double deviance = 0; int n = 0; };

// the development pressure: the developed cells within a radius (cells) weighted by 1 / d^gamma
inline Grid DevelopmentPressure(const Grid & dev, int radius, double gamma)
{
    Grid p = dev.like(0.0f);
    std::vector<std::pair<int,int>> off;
    std::vector<double> w;
    for(int a = -radius; a <= radius; a++) for(int b = -radius; b <= radius; b++)
    {
        double d = std::hypot(a,b);
        if(d == 0 || d > radius) continue;
        off.push_back({a,b});
        w.push_back(1.0 / std::pow(d,gamma));
    }
    #pragma omp parallel for
    for(int r = 0; r < dev.rows; r++) for(int c = 0; c < dev.cols; c++)
    {
        double s = 0;
        for(size_t k = 0; k < off.size(); k++) { int rr = r + off[k].first, cc = c + off[k].second; if(dev.in(rr,cc) && dev.at(rr,cc) > 0.5f) s += w[k]; }
        p.at(r,c) = (float)(s);
    }
    return p;
}

// a logistic model fitted by iteratively reweighted least squares (with a small ridge); x: rows of predictors
inline LogisticModel FitLogistic(const std::vector<std::vector<double>> & x, const std::vector<int> & y, int iterations = 30)
{
    LogisticModel m;
    size_t n = x.size();
    if(n == 0) return m;
    size_t p = x[0].size();
    m.mean.assign(p,0.0); m.sd.assign(p,1.0);
    for(size_t j = 0; j < p; j++)
    {
        double s = 0, s2 = 0;
        for(size_t i = 0; i < n; i++) { s += x[i][j]; s2 += x[i][j] * x[i][j]; }
        m.mean[j] = s / n;
        m.sd[j] = std::max(1e-9,std::sqrt(std::max(0.0,s2 / n - m.mean[j] * m.mean[j])));
    }
    size_t q = p + 1;
    std::vector<double> b(q,0.0);
    double ybar = 0;
    for(int v : y) ybar += v;
    ybar = std::clamp(ybar / n,1e-6,1 - 1e-6);
    b[0] = std::log(ybar / (1 - ybar));
    for(int it = 0; it < iterations; it++)
    {
        std::vector<double> H(q * q,0.0), g(q,0.0);
        for(size_t i = 0; i < n; i++)
        {
            double eta = b[0];
            std::vector<double> z(q,1.0);
            for(size_t j = 0; j < p; j++) { z[j + 1] = (x[i][j] - m.mean[j]) / m.sd[j]; eta += b[j + 1] * z[j + 1]; }
            double mu = 1.0 / (1.0 + std::exp(-eta)), w = std::max(1e-9,mu * (1 - mu));
            for(size_t a = 0; a < q; a++) { g[a] += (y[i] - mu) * z[a]; for(size_t c = 0; c < q; c++) H[a * q + c] += w * z[a] * z[c]; }
        }
        for(size_t a = 1; a < q; a++) { H[a * q + a] += 1e-3 * n; g[a] -= 1e-3 * n * b[a]; }
        //(solve H d = g by Gauss elimination)
        std::vector<double> A = H, d = g;
        for(size_t k = 0; k < q; k++)
        {
            size_t piv = k;
            for(size_t r = k + 1; r < q; r++) if(std::fabs(A[r * q + k]) > std::fabs(A[piv * q + k])) piv = r;
            if(std::fabs(A[piv * q + k]) < 1e-300) continue;
            for(size_t c = 0; c < q; c++) std::swap(A[k * q + c],A[piv * q + c]);
            std::swap(d[k],d[piv]);
            for(size_t r = k + 1; r < q; r++) { double f = A[r * q + k] / A[k * q + k]; for(size_t c = k; c < q; c++) A[r * q + c] -= f * A[k * q + c]; d[r] -= f * d[k]; }
        }
        for(long long k = (long long)(q) - 1; k >= 0; k--) { double s = d[(size_t)k]; for(size_t c = (size_t)(k) + 1; c < q; c++) s -= A[(size_t)(k) * q + c] * d[c]; d[(size_t)k] = std::fabs(A[(size_t)(k) * q + (size_t)k]) > 1e-300? s / A[(size_t)(k) * q + (size_t)k] : 0.0; }
        double step = 0;
        for(size_t a = 0; a < q; a++) { b[a] += d[a]; step = std::max(step,std::fabs(d[a])); }
        if(step < 1e-7) break;
    }
    m.coef = b;
    m.n = (int)(n);
    double dev = 0;
    for(size_t i = 0; i < n; i++)
    {
        double eta = b[0];
        for(size_t j = 0; j < p; j++) eta += b[j + 1] * (x[i][j] - m.mean[j]) / m.sd[j];
        double mu = std::clamp(1.0 / (1.0 + std::exp(-eta)),1e-12,1 - 1e-12);
        dev -= 2 * (y[i]? std::log(mu) : std::log(1 - mu));
    }
    m.deviance = dev;
    return m;
}

inline double Predict(const LogisticModel & m, const std::vector<double> & x)
{
    double eta = m.coef.empty()? 0.0 : m.coef[0];
    for(size_t j = 0; j < x.size() && j + 1 < m.coef.size(); j++) eta += m.coef[j + 1] * (x[j] - m.mean[j]) / m.sd[j];
    return 1.0 / (1.0 + std::exp(-eta));
}

struct UrbanOptions
{
    int steps = 10;
    long long demand = 100;              // cells per step
    double patch_mean = 20.0;            // mean patch size (cells), lognormal
    double patch_sd = 1.0;               // sd of the log of the size
    double compactness = 0.6;            // 0: random growth, 1: always the best neighbour
    int pressure_radius = 10;            // cells
    double pressure_gamma = 1.5;
    bool use_pressure = true;
    unsigned seed = 1;
};

struct UrbanResult { Grid step; Grid potential; LogisticModel model; long long developed = 0; };

// predictors: maps of the same grid; dev: developed 1 at the start; earlier: developed at an earlier date (to fit the
// model on the change from it to dev; null: the coefficients must be given); mask: NaN or 0 where nothing can be built
inline UrbanResult UrbanGrowth(const std::vector<const Grid *> & predictors, const Grid & dev, const Grid * earlier, const Grid * mask, const UrbanOptions & o,
                               const std::vector<double> & given = {}, std::string * err = nullptr, std::function<void(int,const Grid &)> on_step = nullptr)
{
    UrbanResult res;
    int R = dev.rows, C = dev.cols;
    size_t N = (size_t)(R) * C;
    Grid d = dev;
    for(float & v : d.v) v = std::isfinite(v) && v > 0.5f? 1.0f : 0.0f;
    auto ok = [&](size_t i) { if(mask && (!std::isfinite(mask->v[i]) || mask->v[i] <= 0)) return false; for(const Grid * g : predictors) if(!std::isfinite(g->v[i])) return false; return true; };
    auto features = [&](size_t i, const Grid & pressure) { std::vector<double> x; for(const Grid * g : predictors) x.push_back(g->v[i]); if(o.use_pressure) x.push_back(pressure.v[i]); return x; };
    //(the model: fitted to the change from the earlier date, or given)
    if(earlier)
    {
        Grid e = *earlier;
        for(float & v : e.v) v = std::isfinite(v) && v > 0.5f? 1.0f : 0.0f;
        Grid pe = o.use_pressure? DevelopmentPressure(e,o.pressure_radius,o.pressure_gamma) : e.like(0.0f);
        std::vector<std::vector<double>> X;
        std::vector<int> Y;
        //(all changed cells and a sample of the unchanged ones)
        std::mt19937 rng(o.seed);
        long long changed = 0, total = 0;
        for(size_t i = 0; i < N; i++) if(e.v[i] < 0.5f && ok(i)) { total++; if(d.v[i] > 0.5f) changed++; }
        double keep = changed > 0? std::min(1.0,5.0 * changed / std::max<long long>(1,total - changed)) : 1.0;
        std::uniform_real_distribution<double> u(0,1);
        for(size_t i = 0; i < N; i++)
        {
            if(e.v[i] > 0.5f || !ok(i)) continue;
            int y = d.v[i] > 0.5f;
            if(!y && u(rng) > keep) continue;
            X.push_back(features(i,pe));
            Y.push_back(y);
        }
        if(changed < 5) { if(err) *err = "Too little change between the earlier and the present development to fit the potential (" + std::to_string(changed) + " cells)"; return res; }
        res.model = FitLogistic(X,Y);
        //(the intercept back to the full population after the sampling of the unchanged cells)
        if(keep < 1.0) res.model.coef[0] += std::log(keep);
    }else
    {
        size_t p = predictors.size() + (o.use_pressure? 1 : 0);
        if(given.size() != p + 1) { if(err) *err = "Give " + std::to_string(p + 1) + " coefficients (intercept, the predictors" + std::string(o.use_pressure? ", the pressure" : "") + "), or an earlier development to fit them"; return res; }
        res.model.coef = given;
        res.model.mean.assign(p,0.0);
        res.model.sd.assign(p,1.0);
    }
    res.step = dev.like();
    for(size_t i = 0; i < N; i++) if(d.v[i] > 0.5f) res.step.v[i] = 0.0f;
    std::mt19937 rng(o.seed + 7);
    std::uniform_real_distribution<double> u(0,1);
    std::lognormal_distribution<double> ps(std::log(std::max(1.0,o.patch_mean)) - 0.5 * o.patch_sd * o.patch_sd,o.patch_sd);
    Grid pot = dev.like();
    for(int s = 1; s <= o.steps; s++)
    {
        Grid pr = o.use_pressure? DevelopmentPressure(d,o.pressure_radius,o.pressure_gamma) : d.like(0.0f);
        double pmax = 0;
        std::vector<size_t> cand;
        for(size_t i = 0; i < N; i++)
        {
            pot.v[i] = NaNf();
            if(d.v[i] > 0.5f || !ok(i)) continue;
            double p = Predict(res.model,features(i,pr));
            pot.v[i] = (float)(p);
            pmax = std::max(pmax,p);
            cand.push_back(i);
        }
        if(cand.empty() || pmax <= 0) break;
        long long need = o.demand, guard = 0;
        while(need > 0 && guard++ < 100000)
        {
            //(a seed: a candidate accepted by its potential relative to the highest)
            size_t i = cand[(size_t)(u(rng) * cand.size()) % cand.size()];
            if(d.v[i] > 0.5f || !(pot.v[i] > 0) || u(rng) > pot.v[i] / pmax) continue;
            long long size = std::max<long long>(1,std::min<long long>(need,(long long)(std::llround(ps(rng)))));
            std::vector<size_t> patch = {i}, front;
            d.v[i] = 1.0f; res.step.v[i] = (float)(s); need--; res.developed++;
            auto push = [&](size_t k) { int r = (int)(k / C), c = (int)(k % C); for(int n = 0; n < 8; n++) { int rr = r + N8R[n], cc = c + N8C[n]; if(!dev.in(rr,cc)) continue; size_t j = (size_t)(rr) * C + cc; if(d.v[j] < 0.5f && pot.v[j] > 0 && std::find(front.begin(),front.end(),j) == front.end()) front.push_back(j); } };
            push(i);
            while((long long)(patch.size()) < size && !front.empty() && need > 0)
            {
                //(the best of the front, or a random one: compactness)
                size_t pick = 0;
                if(u(rng) < o.compactness) { for(size_t k = 1; k < front.size(); k++) if(pot.v[front[k]] > pot.v[front[pick]]) pick = k; }
                else pick = (size_t)(u(rng) * front.size()) % front.size();
                size_t j = front[pick];
                front.erase(front.begin() + (long)(pick));
                if(d.v[j] > 0.5f) continue;
                d.v[j] = 1.0f; res.step.v[j] = (float)(s); need--; res.developed++;
                patch.push_back(j);
                push(j);
            }
        }
        if(on_step) on_step(s,d);
    }
    res.potential = pot;
    return res;
}

}

#endif
