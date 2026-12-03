#ifndef FHALG_CLASSIFY_H
#define FHALG_CLASSIFY_H

/*
 * Classification of cells by the values of several bands:
 *  - Gaussian mixtures (unsupervised, as i.gensigset and i.cluster): k Gaussians with full covariances fitted by
 *    expectation maximization on a sample (seeded by k-means++), then every cell gets its most probable component and
 *    the probability of it
 *  - contextual classification (supervised, in the spirit of i.smap): the classes are Gaussians of the training cells;
 *    the labels are solved on a pyramid, from coarse to fine, with a prior that neighbours share a class (a Potts model
 *    solved by iterated conditional modes), so a class needs support from its surroundings: no salt and pepper
 * Bands: a vector of grids of the same size; a cell with a missing band gets no class.
 */

#include <vector>
#include <cmath>
#include <random>
#include <algorithm>
#include <numeric>
#include <limits>
#include <string>
#include "../grid.h"

namespace fhalg
{

struct Gaussian
{
    std::vector<double> mean;
    std::vector<double> inv;          // the inverse covariance (b x b)
    double logdet = 0.0;
    double weight = 1.0;
};

// the Cholesky factor of a symmetric matrix (lower, in place); false: not positive definite
inline bool Cholesky(std::vector<double> & a, int n)
{
    for(int j = 0; j < n; j++)
    {
        double s = a[(size_t)(j) * n + j];
        for(int k = 0; k < j; k++) s -= a[(size_t)(j) * n + k] * a[(size_t)(j) * n + k];
        if(s <= 0.0) return false;
        double d = std::sqrt(s);
        a[(size_t)(j) * n + j] = d;
        for(int i = j + 1; i < n; i++)
        {
            double t = a[(size_t)(i) * n + j];
            for(int k = 0; k < j; k++) t -= a[(size_t)(i) * n + k] * a[(size_t)(j) * n + k];
            a[(size_t)(i) * n + j] = t / d;
        }
        for(int k = j + 1; k < n; k++) a[(size_t)(j) * n + k] = 0.0;
    }
    return true;
}

// a Gaussian from a covariance (regularized when nearly singular)
inline void SetCovariance(Gaussian & g, std::vector<double> cov, int b)
{
    double tr = 0.0;
    for(int i = 0; i < b; i++) tr += cov[(size_t)(i) * b + i];
    double eps = 1e-6 * (tr / std::max(1,b) + 1e-12);
    std::vector<double> L;
    for(int tries = 0; tries < 8; tries++)
    {
        L = cov;
        for(int i = 0; i < b; i++) L[(size_t)(i) * b + i] += eps;
        if(Cholesky(L,b)) break;
        eps *= 10.0;
    }
    g.logdet = 0.0;
    for(int i = 0; i < b; i++) g.logdet += 2.0 * std::log(std::max(1e-300,L[(size_t)(i) * b + i]));
    //the inverse from the Cholesky factor
    std::vector<double> Li((size_t)(b) * b,0.0);
    for(int i = 0; i < b; i++)
    {
        Li[(size_t)(i) * b + i] = 1.0 / L[(size_t)(i) * b + i];
        for(int j = 0; j < i; j++)
        {
            double s = 0.0;
            for(int k = j; k < i; k++) s -= L[(size_t)(i) * b + k] * Li[(size_t)(k) * b + j];
            Li[(size_t)(i) * b + j] = s / L[(size_t)(i) * b + i];
        }
    }
    g.inv.assign((size_t)(b) * b,0.0);
    for(int i = 0; i < b; i++) for(int j = 0; j < b; j++)
    {
        double s = 0.0;
        for(int k = std::max(i,j); k < b; k++) s += Li[(size_t)(k) * b + i] * Li[(size_t)(k) * b + j];
        g.inv[(size_t)(i) * b + j] = s;
    }
}

// the log of the density of a Gaussian at x
inline double LogDensity(const Gaussian & g, const double * x, int b)
{
    double q = 0.0;
    for(int i = 0; i < b; i++)
    {
        double di = x[i] - g.mean[(size_t)i];
        double t = 0.0;
        for(int j = 0; j < b; j++) t += g.inv[(size_t)(i) * b + j] * (x[j] - g.mean[(size_t)j]);
        q += di * t;
    }
    return -0.5 * (q + g.logdet + b * 1.8378770664093453);
}

// the values of the bands of a cell (false: one is missing)
inline bool CellValues(const std::vector<const Grid *> & bands, size_t k, double * x)
{
    for(size_t i = 0; i < bands.size(); i++) { float v = bands[i]->v[k]; if(!std::isfinite(v)) return false; x[i] = v; }
    return true;
}

// a Gaussian mixture of k components fitted to a sample of the cells; class: 1..k by the mean of the first band,
// probability: of that component
inline bool GaussianMixture(const std::vector<const Grid *> & bands, int k, Grid & cls, Grid & prob, std::vector<Gaussian> & comps, int iterations = 100, size_t sample = 50000, unsigned seed = 1)
{
    if(bands.empty() || k < 1) return false;
    int b = (int)(bands.size());
    const Grid & g0 = *bands[0];
    std::vector<size_t> valid;
    std::vector<double> x((size_t)(b));
    for(size_t i = 0; i < g0.size(); i++) if(CellValues(bands,i,x.data())) valid.push_back(i);
    if((int)(valid.size()) < k * (b + 2)) return false;
    std::mt19937 rng(seed);
    std::shuffle(valid.begin(),valid.end(),rng);
    size_t n = std::min(sample,valid.size());
    std::vector<double> X(n * b);
    for(size_t i = 0; i < n; i++) CellValues(bands,valid[i],&X[i * b]);
    //seeds: k-means++
    comps.assign((size_t)(k),Gaussian());
    std::vector<double> centres;
    std::uniform_int_distribution<size_t> pick(0,n - 1);
    size_t f = pick(rng);
    centres.insert(centres.end(),&X[f * b],&X[f * b] + b);
    std::vector<double> d2(n,1e300);
    for(int c = 1; c < k; c++)
    {
        double tot = 0;
        for(size_t i = 0; i < n; i++)
        {
            double d = 0;
            for(int j = 0; j < b; j++) { double t = X[i * b + j] - centres[(size_t)(c - 1) * b + j]; d += t * t; }
            d2[i] = std::min(d2[i],d);
            tot += d2[i];
        }
        std::uniform_real_distribution<double> u(0,tot);
        double t = u(rng), acc = 0;
        size_t s = n - 1;
        for(size_t i = 0; i < n; i++) { acc += d2[i]; if(acc >= t) { s = i; break; } }
        centres.insert(centres.end(),&X[s * b],&X[s * b] + b);
    }
    //the global covariance as the start of every component
    std::vector<double> mean((size_t)(b),0.0), cov((size_t)(b) * b,0.0);
    for(size_t i = 0; i < n; i++) for(int j = 0; j < b; j++) mean[(size_t)j] += X[i * b + j] / n;
    for(size_t i = 0; i < n; i++) for(int p = 0; p < b; p++) for(int q = 0; q < b; q++) cov[(size_t)(p) * b + q] += (X[i * b + p] - mean[(size_t)p]) * (X[i * b + q] - mean[(size_t)q]) / n;
    for(int c = 0; c < k; c++)
    {
        comps[(size_t)c].mean.assign(&centres[(size_t)(c) * b],&centres[(size_t)(c) * b] + b);
        comps[(size_t)c].weight = 1.0 / k;
        std::vector<double> cv = cov;
        for(double & v : cv) v /= std::max(1,k);
        SetCovariance(comps[(size_t)c],cv,b);
    }
    //expectation maximization
    std::vector<double> resp(n * k);
    double last = -1e300;
    for(int it = 0; it < iterations; it++)
    {
        double ll = 0.0;
        #pragma omp parallel for reduction(+:ll)
        for(long long i = 0; i < (long long)(n); i++)
        {
            double mx = -1e300;
            std::vector<double> lp((size_t)(k));
            for(int c = 0; c < k; c++) { lp[(size_t)c] = std::log(std::max(1e-300,comps[(size_t)c].weight)) + LogDensity(comps[(size_t)c],&X[(size_t)(i) * b],b); mx = std::max(mx,lp[(size_t)c]); }
            double s = 0;
            for(int c = 0; c < k; c++) { lp[(size_t)c] = std::exp(lp[(size_t)c] - mx); s += lp[(size_t)c]; }
            for(int c = 0; c < k; c++) resp[(size_t)(i) * k + c] = lp[(size_t)c] / s;
            ll += mx + std::log(s);
        }
        for(int c = 0; c < k; c++)
        {
            double nk = 0;
            std::vector<double> m((size_t)(b),0.0), cv((size_t)(b) * b,0.0);
            for(size_t i = 0; i < n; i++) { double r = resp[i * k + c]; nk += r; for(int j = 0; j < b; j++) m[(size_t)j] += r * X[i * b + j]; }
            if(nk < 1e-9) continue;
            for(double & v : m) v /= nk;
            for(size_t i = 0; i < n; i++)
            {
                double r = resp[i * k + c];
                if(r < 1e-12) continue;
                for(int p = 0; p < b; p++) for(int q = p; q < b; q++) cv[(size_t)(p) * b + q] += r * (X[i * b + p] - m[(size_t)p]) * (X[i * b + q] - m[(size_t)q]);
            }
            for(int p = 0; p < b; p++) for(int q = p; q < b; q++) { cv[(size_t)(p) * b + q] /= nk; cv[(size_t)(q) * b + p] = cv[(size_t)(p) * b + q]; }
            comps[(size_t)c].mean = m;
            comps[(size_t)c].weight = nk / n;
            SetCovariance(comps[(size_t)c],cv,b);
        }
        if(std::fabs(ll - last) < 1e-6 * std::fabs(ll)) break;
        last = ll;
    }
    //the components ordered by the mean of the first band
    std::sort(comps.begin(),comps.end(),[](const Gaussian & a, const Gaussian & c) { return a.mean[0] < c.mean[0]; });
    cls = g0.like(); prob = g0.like();
    #pragma omp parallel for
    for(long long i = 0; i < (long long)(g0.size()); i++)
    {
        std::vector<double> xv((size_t)(b));
        if(!CellValues(bands,(size_t)i,xv.data())) continue;
        double mx = -1e300, s = 0;
        int best = 0;
        std::vector<double> lp((size_t)(k));
        for(int c = 0; c < k; c++) { lp[(size_t)c] = std::log(std::max(1e-300,comps[(size_t)c].weight)) + LogDensity(comps[(size_t)c],xv.data(),b); if(lp[(size_t)c] > mx) { mx = lp[(size_t)c]; best = c; } }
        for(int c = 0; c < k; c++) s += std::exp(lp[(size_t)c] - mx);
        cls.v[(size_t)i] = (float)(best + 1);
        prob.v[(size_t)i] = (float)(1.0 / s);
    }
    return true;
}

// contextual classification: training codes > 0 (the classes), beta: the strength of the neighbourhood (0: maximum
// likelihood per cell); levels: the depth of the pyramid. class: the code, prob: the posterior of the class of the cell
inline bool ContextualClassify(const std::vector<const Grid *> & bands, const Grid & training, double beta, int levels, Grid & cls, Grid & prob, std::string & err)
{
    int b = (int)(bands.size());
    const Grid & g0 = *bands[0];
    int R = g0.rows, C = g0.cols;
    //the classes and their Gaussians from the training cells
    std::vector<int> codes;
    for(float v : training.v) if(std::isfinite(v) && v > 0) { int c = (int)(std::lround(v)); if(std::find(codes.begin(),codes.end(),c) == codes.end()) codes.push_back(c); }
    std::sort(codes.begin(),codes.end());
    int K = (int)(codes.size());
    if(K < 2) { err = "The training map needs at least 2 classes (codes above 0)"; return false; }
    std::vector<Gaussian> G((size_t)(K));
    std::vector<double> x((size_t)(b));
    for(int k = 0; k < K; k++)
    {
        std::vector<double> m((size_t)(b),0.0), cv((size_t)(b) * b,0.0);
        std::vector<size_t> cells;
        for(size_t i = 0; i < training.size(); i++) if(std::isfinite(training.v[i]) && (int)(std::lround(training.v[i])) == codes[(size_t)k] && CellValues(bands,i,x.data())) cells.push_back(i);
        if((int)(cells.size()) < b + 2) { err = "Class " + std::to_string(codes[(size_t)k]) + " has too few training cells with all bands (" + std::to_string(cells.size()) + ")"; return false; }
        for(size_t i : cells) { CellValues(bands,i,x.data()); for(int j = 0; j < b; j++) m[(size_t)j] += x[(size_t)j] / cells.size(); }
        for(size_t i : cells) { CellValues(bands,i,x.data()); for(int p = 0; p < b; p++) for(int q = 0; q < b; q++) cv[(size_t)(p) * b + q] += (x[(size_t)p] - m[(size_t)p]) * (x[(size_t)q] - m[(size_t)q]) / cells.size(); }
        G[(size_t)k].mean = m;
        SetCovariance(G[(size_t)k],cv,b);
    }
    //the log likelihoods of the classes per cell (level 0), then summed over 2 x 2 blocks for the coarser levels
    struct Level { int R, C; std::vector<double> ll; std::vector<char> valid; };
    std::vector<Level> P(1);
    P[0].R = R; P[0].C = C;
    P[0].ll.assign((size_t)(R) * C * K,0.0);
    P[0].valid.assign((size_t)(R) * C,0);
    #pragma omp parallel for
    for(long long i = 0; i < (long long)(R) * C; i++)
    {
        std::vector<double> xv((size_t)(b));
        if(!CellValues(bands,(size_t)i,xv.data())) continue;
        P[0].valid[(size_t)i] = 1;
        for(int k = 0; k < K; k++) P[0].ll[(size_t)(i) * K + k] = LogDensity(G[(size_t)k],xv.data(),b);
    }
    for(int L = 1; L < std::max(1,levels); L++)
    {
        const Level & f = P.back();
        if(f.R < 4 || f.C < 4) break;
        Level c;
        c.R = (f.R + 1) / 2; c.C = (f.C + 1) / 2;
        c.ll.assign((size_t)(c.R) * c.C * K,0.0);
        c.valid.assign((size_t)(c.R) * c.C,0);
        for(int r = 0; r < f.R; r++) for(int cc = 0; cc < f.C; cc++)
        {
            size_t fi = (size_t)(r) * f.C + cc;
            if(!f.valid[fi]) continue;
            size_t ci = (size_t)(r / 2) * c.C + cc / 2;
            c.valid[ci] = 1;
            for(int k = 0; k < K; k++) c.ll[ci * K + k] += f.ll[fi * K + k];
        }
        P.push_back(c);
    }
    //coarse to fine: the labels of the coarser level as the start, then iterated conditional modes with the Potts prior
    std::vector<int> lab;
    for(int L = (int)(P.size()) - 1; L >= 0; L--)
    {
        const Level & l = P[(size_t)L];
        std::vector<int> cur((size_t)(l.R) * l.C,-1);
        for(int r = 0; r < l.R; r++) for(int c = 0; c < l.C; c++)
        {
            size_t i = (size_t)(r) * l.C + c;
            if(!l.valid[i]) continue;
            if(!lab.empty()) { int pc = P[(size_t)(L + 1)].C; cur[i] = lab[(size_t)(r / 2) * pc + c / 2]; }
            if(cur[i] < 0) { int best = 0; for(int k = 1; k < K; k++) if(l.ll[i * K + k] > l.ll[i * K + best]) best = k; cur[i] = best; }
        }
        //(the weight of the likelihood of a coarse cell grows with its cells: the prior keeps its strength)
        double scale = std::pow(4.0,L);
        for(int it = 0; it < 6; it++)
        {
            int changed = 0;
            for(int parity = 0; parity < 2; parity++)
            {
                #pragma omp parallel for reduction(+:changed)
                for(int r = 0; r < l.R; r++) for(int c = (r + parity) % 2; c < l.C; c += 2)
                {
                    size_t i = (size_t)(r) * l.C + c;
                    if(!l.valid[i]) continue;
                    int best = cur[i];
                    double bestv = -1e300;
                    for(int k = 0; k < K; k++)
                    {
                        int same = 0;
                        for(int n = 0; n < 8; n++)
                        {
                            int rr = r + N8R[n], cc = c + N8C[n];
                            if(rr < 0 || cc < 0 || rr >= l.R || cc >= l.C) continue;
                            int q = cur[(size_t)(rr) * l.C + cc];
                            if(q >= 0 && q == k) same++;
                        }
                        double v = l.ll[i * K + k] / scale + beta * same;
                        if(v > bestv) { bestv = v; best = k; }
                    }
                    if(best != cur[i]) { cur[i] = best; changed++; }
                }
            }
            if(changed == 0) break;
        }
        lab = cur;
    }
    cls = g0.like(); prob = g0.like();
    for(size_t i = 0; i < g0.size(); i++)
    {
        if(lab[i] < 0) continue;
        cls.v[i] = (float)(codes[(size_t)(lab[i])]);
        double mx = -1e300, s = 0;
        for(int k = 0; k < K; k++) mx = std::max(mx,P[0].ll[i * K + k]);
        for(int k = 0; k < K; k++) s += std::exp(P[0].ll[i * K + k] - mx);
        prob.v[i] = (float)(std::exp(P[0].ll[i * K + lab[i]] - mx) / s);
    }
    return true;
}

}

#endif
