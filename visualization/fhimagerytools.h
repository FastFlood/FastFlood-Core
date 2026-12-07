#ifndef FHIMAGERYTOOLS_H
#define FHIMAGERYTOOLS_H

/*
 * Images (bands of Sentinel-2, Landsat, ... from the STAC client):
 *  - VegetationIndex:       NDVI, EVI, SAVI, NDWI, MNDWI, NBR, ... from the bands (as i.vi)
 *  - Segmentation:          objects of similar cells grown from the cells (as i.segment)
 *  - KMeansClusters:        unsupervised classes (k-means++, as i.cluster)
 *  - MaximumLikelihood:     supervised classes from training areas (Gaussian classes, as i.maxlik)
 *  - PrincipalComponents:   the principal components of bands (as i.pca)
 * The bands are the names of maps in the data, separated by commas (in scripts also arrays of maps).
 */

#include "fhgisutil.h"

namespace fhimg
{

// a vegetation or water index of reflectances (0 to 1; scale multiplies the values first, 0: automatic, 1/10000
// when values are above 2)
inline GeoMapf * Index(const std::string & index, const GeoMapf * red, const GeoMapf * nir, const GeoMapf * blue, const GeoMapf * green, const GeoMapf * swir1, const GeoMapf * swir2, const GeoMapf * rededge, double scale, double L, std::string & err)
{
    struct Need { const char * name; const GeoMapf * m; };
    std::map<std::string,std::vector<Need>> need = {
        {"ndvi",{{"red",red},{"nir",nir}}},{"evi",{{"red",red},{"nir",nir},{"blue",blue}}},{"evi2",{{"red",red},{"nir",nir}}},{"savi",{{"red",red},{"nir",nir}}},
        {"msavi",{{"red",red},{"nir",nir}}},{"ndwi",{{"green",green},{"nir",nir}}},{"mndwi",{{"green",green},{"swir1",swir1}}},{"nbr",{{"nir",nir},{"swir2",swir2}}},
        {"ndbi",{{"swir1",swir1},{"nir",nir}}},{"ndmi",{{"nir",nir},{"swir1",swir1}}},{"gndvi",{{"green",green},{"nir",nir}}},{"ndre",{{"rededge",rededge},{"nir",nir}}},
        {"arvi",{{"red",red},{"nir",nir},{"blue",blue}}},{"bsi",{{"red",red},{"nir",nir},{"blue",blue},{"swir1",swir1}}}};
    auto it = need.find(index);
    if(it == need.end()) { err = "Unknown index " + index; return nullptr; }
    const GeoMapf * like = nullptr;
    for(auto & n : it->second)
    {
        if(n.m == nullptr) { err = std::string("The index ") + index + " needs the " + n.name + " band"; return nullptr; }
        if(like && !fhgis::SameGrid(like,n.m)) { err = "The bands need the same rows and columns"; return nullptr; }
        like = n.m;
    }
    if(scale <= 0)
    {
        double mx = 0;
        for(auto & n : it->second) for(int r = 0; r < n.m->nrRows(); r++) for(int c = 0; c < n.m->nrCols(); c++) { float v = n.m->data[r][c]; if(!fhgis::IsMV(v)) mx = std::max(mx,(double)(v)); }
        scale = mx > 2.0? 1.0 / 10000.0 : 1.0;
    }
    GeoMapf * out = fhgis::NewMV(like);
    auto at = [&](const GeoMapf * m, int r, int c) { if(!m) return std::nan(""); float v = m->data[r][c]; return fhgis::IsMV(v)? std::nan("") : v * scale; };
    auto nd = [](double a, double b) { return a + b == 0? std::nan("") : (a - b) / (a + b); };
    for(int r = 0; r < like->nrRows(); r++) for(int c = 0; c < like->nrCols(); c++)
    {
        double R = at(red,r,c), N = at(nir,r,c), B = at(blue,r,c), G = at(green,r,c), S1 = at(swir1,r,c), S2 = at(swir2,r,c), RE = at(rededge,r,c);
        double v = std::nan("");
        if(index == "ndvi") v = nd(N,R);
        else if(index == "evi") v = 2.5 * (N - R) / (N + 6 * R - 7.5 * B + 1);
        else if(index == "evi2") v = 2.5 * (N - R) / (N + 2.4 * R + 1);
        else if(index == "savi") v = (1 + L) * (N - R) / (N + R + L);
        else if(index == "msavi") v = (2 * N + 1 - std::sqrt(std::max(0.0,(2 * N + 1) * (2 * N + 1) - 8 * (N - R)))) / 2;
        else if(index == "ndwi") v = nd(G,N);
        else if(index == "mndwi") v = nd(G,S1);
        else if(index == "nbr") v = nd(N,S2);
        else if(index == "ndbi") v = nd(S1,N);
        else if(index == "ndmi") v = nd(N,S1);
        else if(index == "gndvi") v = nd(N,G);
        else if(index == "ndre") v = nd(N,RE);
        else if(index == "arvi") { double rb = R - (B - R); v = nd(N,rb); }
        else if(index == "bsi") v = ((S1 + R) - (N + B)) / ((S1 + R) + (N + B));
        if(std::isfinite(v)) out->data[r][c] = (float)(v);
    }
    return out;
}

// the bands as rows of values (standardized when wanted); cells with a missing value in a band are left out
struct Pixels { std::vector<std::vector<float>> x; std::vector<int> cell; std::vector<double> mean, sd; };
inline bool PixelsOf(const std::vector<const GeoMapf *> & bands, bool standardize, Pixels & p, std::string & err)
{
    if(bands.empty()) { err = "No bands"; return false; }
    for(auto * b : bands) if(!fhgis::SameGrid(b,bands[0])) { err = "The bands need the same rows and columns"; return false; }
    int R = bands[0]->nrRows(), C = bands[0]->nrCols();
    size_t nb = bands.size();
    p.mean.assign(nb,0.0);
    p.sd.assign(nb,1.0);
    for(int r = 0; r < R; r++) for(int c = 0; c < C; c++)
    {
        std::vector<float> v(nb);
        bool ok = true;
        for(size_t b = 0; b < nb && ok; b++) { v[b] = bands[b]->data[r][c]; ok = !fhgis::IsMV(v[b]); }
        if(!ok) continue;
        p.x.push_back(v);
        p.cell.push_back(r * C + c);
    }
    if(p.x.empty()) { err = "No cells with a value in all bands"; return false; }
    for(size_t b = 0; b < nb; b++)
    {
        double s = 0, ss = 0;
        for(auto & v : p.x) { s += v[b]; ss += (double)(v[b]) * v[b]; }
        p.mean[b] = s / p.x.size();
        p.sd[b] = std::sqrt(std::max(1e-24,ss / p.x.size() - p.mean[b] * p.mean[b]));
        if(standardize) for(auto & v : p.x) v[b] = (float)((v[b] - p.mean[b]) / p.sd[b]);
    }
    return true;
}

inline double Dist2(const std::vector<float> & a, const std::vector<double> & b)
{
    double s = 0;
    for(size_t k = 0; k < a.size(); k++) s += (a[k] - b[k]) * (a[k] - b[k]);
    return s;
}

// k-means with the seeds of k-means++ (on a sample), then all cells; returns the class (1..k) of every pixel
inline std::vector<int> KMeans(const Pixels & p, int k, int iterations, size_t sample, unsigned seed, std::vector<std::vector<double>> & centers, double & inertia)
{
    std::mt19937 rng(seed);
    size_t n = p.x.size(), nb = p.x[0].size();
    std::vector<size_t> idx(n);
    std::iota(idx.begin(),idx.end(),0);
    if(sample > 0 && sample < n) { std::shuffle(idx.begin(),idx.end(),rng); idx.resize(sample); }
    k = std::max(1,std::min(k,(int)(idx.size())));
    centers.clear();
    std::uniform_int_distribution<size_t> U(0,idx.size() - 1);
    {
        size_t first = idx[U(rng)];
        centers.push_back(std::vector<double>(p.x[first].begin(),p.x[first].end()));
    }
    std::vector<double> d(idx.size(),1e300);
    while((int)(centers.size()) < k)
    {
        double tot = 0;
        for(size_t i = 0; i < idx.size(); i++) { d[i] = std::min(d[i],Dist2(p.x[idx[i]],centers.back())); tot += d[i]; }
        std::uniform_real_distribution<double> V(0,tot);
        double t = V(rng), acc = 0;
        size_t pick = idx.size() - 1;
        for(size_t i = 0; i < idx.size(); i++) { acc += d[i]; if(acc >= t) { pick = i; break; } }
        centers.push_back(std::vector<double>(p.x[idx[pick]].begin(),p.x[idx[pick]].end()));
    }
    std::vector<int> cls(n,0);
    for(int it = 0; it < iterations; it++)
    {
        bool changed = false;
        fhgis::ParallelRows((int)((n + 4095) / 4096),[&](int blk)
        {
            for(size_t i = (size_t)(blk) * 4096; i < std::min(n,(size_t)(blk + 1) * 4096); i++)
            {
                int best = 0;
                double bd = 1e300;
                for(int c = 0; c < k; c++) { double e = Dist2(p.x[i],centers[(size_t)(c)]); if(e < bd) { bd = e; best = c; } }
                if(cls[i] != best + 1) { cls[i] = best + 1; changed = true; }
            }
        });
        std::vector<std::vector<double>> s((size_t)(k),std::vector<double>(nb,0.0));
        std::vector<size_t> cnt((size_t)(k),0);
        for(size_t i = 0; i < n; i++) { for(size_t b = 0; b < nb; b++) s[(size_t)(cls[i] - 1)][b] += p.x[i][b]; cnt[(size_t)(cls[i] - 1)]++; }
        for(int c = 0; c < k; c++) if(cnt[(size_t)(c)] > 0) for(size_t b = 0; b < nb; b++) centers[(size_t)(c)][b] = s[(size_t)(c)][b] / cnt[(size_t)(c)];
        if(!changed && it > 0) break;
    }
    //(the classes ordered by the first band of their centre)
    std::vector<int> ord((size_t)(k));
    std::iota(ord.begin(),ord.end(),0);
    std::sort(ord.begin(),ord.end(),[&](int a, int b){ return centers[(size_t)(a)][0] < centers[(size_t)(b)][0]; });
    std::vector<int> rank((size_t)(k));
    for(int c = 0; c < k; c++) rank[(size_t)(ord[(size_t)(c)])] = c + 1;
    std::vector<std::vector<double>> c2;
    for(int c = 0; c < k; c++) c2.push_back(centers[(size_t)(ord[(size_t)(c)])]);
    centers = c2;
    inertia = 0;
    for(size_t i = 0; i < n; i++) { cls[i] = rank[(size_t)(cls[i] - 1)]; inertia += Dist2(p.x[i],centers[(size_t)(cls[i] - 1)]); }
    return cls;
}

// the symmetric eigen decomposition (Jacobi): values descending, vectors as columns
inline void Eigen(std::vector<std::vector<double>> a, std::vector<double> & val, std::vector<std::vector<double>> & vec)
{
    size_t n = a.size();
    vec.assign(n,std::vector<double>(n,0.0));
    for(size_t i = 0; i < n; i++) vec[i][i] = 1.0;
    for(int sweep = 0; sweep < 100; sweep++)
    {
        double off = 0;
        for(size_t i = 0; i < n; i++) for(size_t j = i + 1; j < n; j++) off += a[i][j] * a[i][j];
        if(off < 1e-22) break;
        for(size_t p = 0; p < n; p++) for(size_t q = p + 1; q < n; q++)
        {
            if(std::fabs(a[p][q]) < 1e-300) continue;
            double th = 0.5 * std::atan2(2 * a[p][q],a[q][q] - a[p][p]);
            double c = std::cos(th), s = std::sin(th);
            for(size_t k = 0; k < n; k++)
            {
                double akp = a[k][p], akq = a[k][q];
                a[k][p] = c * akp - s * akq;
                a[k][q] = s * akp + c * akq;
            }
            for(size_t k = 0; k < n; k++)
            {
                double apk = a[p][k], aqk = a[q][k];
                a[p][k] = c * apk - s * aqk;
                a[q][k] = s * apk + c * aqk;
            }
            for(size_t k = 0; k < n; k++)
            {
                double vkp = vec[k][p], vkq = vec[k][q];
                vec[k][p] = c * vkp - s * vkq;
                vec[k][q] = s * vkp + c * vkq;
            }
        }
    }
    std::vector<size_t> o(n);
    std::iota(o.begin(),o.end(),0);
    std::sort(o.begin(),o.end(),[&](size_t x, size_t y){ return a[x][x] > a[y][y]; });
    val.clear();
    std::vector<std::vector<double>> v2(n,std::vector<double>(n));
    for(size_t k = 0; k < n; k++)
    {
        val.push_back(a[o[k]][o[k]]);
        //(the sign: the largest part positive)
        double big = 0;
        for(size_t i = 0; i < n; i++) if(std::fabs(vec[i][o[k]]) > std::fabs(big)) big = vec[i][o[k]];
        double sg = big < 0? -1.0 : 1.0;
        for(size_t i = 0; i < n; i++) v2[i][k] = sg * vec[i][o[k]];
    }
    vec = v2;
}

// Gaussian classes from training cells (labels > 0): the class of the largest likelihood and its posterior
inline bool MaxLikelihood(const Pixels & p, const std::vector<int> & label, std::vector<int> & cls, std::vector<float> & post, std::vector<int> & codes, std::string & err)
{
    size_t nb = p.x[0].size();
    std::map<int,std::vector<size_t>> members;
    for(size_t i = 0; i < p.x.size(); i++) if(label[i] > 0) members[label[i]].push_back(i);
    if(members.size() < 2) { err = "At least 2 classes in the training map"; return false; }
    struct G { std::vector<double> mu; std::vector<double> inv; double logdet, prior; };
    std::vector<G> g;
    size_t total = 0;
    for(auto & kv : members) total += kv.second.size();
    for(auto & kv : members)
    {
        if(kv.second.size() < 2) { err = "Class " + std::to_string(kv.first) + " has fewer than 2 training cells"; return false; }
        G c;
        c.mu.assign(nb,0.0);
        for(size_t i : kv.second) for(size_t b = 0; b < nb; b++) c.mu[b] += p.x[i][b];
        for(double & m : c.mu) m /= kv.second.size();
        std::vector<double> cov(nb * nb,0.0);
        for(size_t i : kv.second) for(size_t a = 0; a < nb; a++) for(size_t b = 0; b < nb; b++) cov[a * nb + b] += (p.x[i][a] - c.mu[a]) * (p.x[i][b] - c.mu[b]);
        double tr = 0;
        for(size_t a = 0; a < nb; a++) tr += cov[a * nb + a];
        for(double & v : cov) v /= (kv.second.size() - 1);
        //(regularized: a little of the diagonal)
        for(size_t a = 0; a < nb; a++) cov[a * nb + a] += 1e-6 * (tr / nb / (kv.second.size() - 1)) + 1e-12;
        //(the inverse and the determinant by Gauss-Jordan)
        std::vector<double> m = cov, inv(nb * nb,0.0);
        for(size_t a = 0; a < nb; a++) inv[a * nb + a] = 1.0;
        double logdet = 0;
        for(size_t k = 0; k < nb; k++)
        {
            size_t piv = k;
            for(size_t i = k + 1; i < nb; i++) if(std::fabs(m[i * nb + k]) > std::fabs(m[piv * nb + k])) piv = i;
            if(std::fabs(m[piv * nb + k]) < 1e-300) { err = "The bands of class " + std::to_string(kv.first) + " do not vary"; return false; }
            if(piv != k) for(size_t j = 0; j < nb; j++) { std::swap(m[k * nb + j],m[piv * nb + j]); std::swap(inv[k * nb + j],inv[piv * nb + j]); }
            double d = m[k * nb + k];
            logdet += std::log(std::fabs(d));
            for(size_t j = 0; j < nb; j++) { m[k * nb + j] /= d; inv[k * nb + j] /= d; }
            for(size_t i = 0; i < nb; i++)
            {
                if(i == k) continue;
                double f = m[i * nb + k];
                for(size_t j = 0; j < nb; j++) { m[i * nb + j] -= f * m[k * nb + j]; inv[i * nb + j] -= f * inv[k * nb + j]; }
            }
        }
        c.inv = inv;
        c.logdet = logdet;
        c.prior = (double)(kv.second.size()) / total;
        g.push_back(c);
        codes.push_back(kv.first);
    }
    cls.assign(p.x.size(),0);
    post.assign(p.x.size(),0.0f);
    fhgis::ParallelRows((int)((p.x.size() + 4095) / 4096),[&](int blk)
    {
        std::vector<double> ll(g.size());
        for(size_t i = (size_t)(blk) * 4096; i < std::min(p.x.size(),(size_t)(blk + 1) * 4096); i++)
        {
            double best = -1e300;
            int bk = 0;
            for(size_t k = 0; k < g.size(); k++)
            {
                double q = 0;
                for(size_t a = 0; a < nb; a++) for(size_t b = 0; b < nb; b++) q += (p.x[i][a] - g[k].mu[a]) * g[k].inv[a * nb + b] * (p.x[i][b] - g[k].mu[b]);
                ll[k] = std::log(g[k].prior) - 0.5 * g[k].logdet - 0.5 * q;
                if(ll[k] > best) { best = ll[k]; bk = (int)(k); }
            }
            double s = 0;
            for(double v : ll) s += std::exp(v - best);
            cls[i] = codes[(size_t)(bk)];
            post[i] = (float)(1.0 / s);
        }
    });
    return true;
}

// segments: every cell starts as an object; objects merge with their most similar neighbour when both are each
// other's best and the distance of their means (standardized bands) is below the threshold; then objects smaller
// than min_size join their most similar neighbour
inline std::vector<int> Segment(const Pixels & p, int R, int C, double threshold, int min_size, int passes, int & count)
{
    size_t n = p.x.size(), nb = p.x[0].size();
    std::vector<int> at((size_t)(R) * C,-1);
    for(size_t i = 0; i < n; i++) at[(size_t)(p.cell[i])] = (int)(i);
    std::vector<int> par(n);
    std::iota(par.begin(),par.end(),0);
    std::function<int(int)> find = [&](int x) { while(par[(size_t)(x)] != x) { par[(size_t)(x)] = par[(size_t)(par[(size_t)(x)])]; x = par[(size_t)(x)]; } return x; };
    std::vector<std::vector<double>> sum(n,std::vector<double>(nb));
    std::vector<int> size(n,1);
    for(size_t i = 0; i < n; i++) for(size_t b = 0; b < nb; b++) sum[i][b] = p.x[i][b];
    auto dist = [&](int a, int b)
    {
        double s = 0;
        for(size_t k = 0; k < nb; k++) { double d = sum[(size_t)(a)][k] / size[(size_t)(a)] - sum[(size_t)(b)][k] / size[(size_t)(b)]; s += d * d; }
        return std::sqrt(s / nb);
    };
    auto merge = [&](int a, int b)
    {
        a = find(a); b = find(b);
        if(a == b) return;
        if(size[(size_t)(a)] < size[(size_t)(b)]) std::swap(a,b);
        par[(size_t)(b)] = a;
        size[(size_t)(a)] += size[(size_t)(b)];
        for(size_t k = 0; k < nb; k++) sum[(size_t)(a)][k] += sum[(size_t)(b)][k];
    };
    auto neighbours = [&](std::map<int,std::set<int>> & nbm)
    {
        nbm.clear();
        for(int r = 0; r < R; r++) for(int c = 0; c < C; c++)
        {
            int i = at[(size_t)(r) * C + c];
            if(i < 0) continue;
            int a = find(i);
            if(c + 1 < C) { int j = at[(size_t)(r) * C + c + 1]; if(j >= 0) { int b = find(j); if(a != b) { nbm[a].insert(b); nbm[b].insert(a); } } }
            if(r + 1 < R) { int j = at[(size_t)(r + 1) * C + c]; if(j >= 0) { int b = find(j); if(a != b) { nbm[a].insert(b); nbm[b].insert(a); } } }
        }
    };
    std::map<int,std::set<int>> nbm;
    for(int pass = 0; pass < passes; pass++)
    {
        neighbours(nbm);
        std::map<int,std::pair<int,double>> best;
        for(auto & kv : nbm)
        {
            int bj = -1;
            double bd = 1e300;
            for(int j : kv.second) { double d = dist(kv.first,j); if(d < bd || (d == bd && j < bj)) { bd = d; bj = j; } }
            best[kv.first] = {bj,bd};
        }
        int merged = 0;
        for(auto & kv : best)
        {
            int a = kv.first, b = kv.second.first;
            if(b < 0 || kv.second.second > threshold) continue;
            auto bb = best.find(b);
            if(bb == best.end() || bb->second.first != a || a > b) continue;
            merge(a,b);
            merged++;
        }
        if(merged == 0) break;
    }
    for(int pass = 0; pass < 20 && min_size > 1; pass++)
    {
        neighbours(nbm);
        int merged = 0;
        for(auto & kv : nbm)
        {
            int a = find(kv.first);
            if(size[(size_t)(a)] >= min_size) continue;
            int bj = -1;
            double bd = 1e300;
            for(int j : kv.second) { int b = find(j); if(b == a) continue; double d = dist(a,b); if(d < bd) { bd = d; bj = b; } }
            if(bj >= 0) { merge(a,bj); merged++; }
        }
        if(merged == 0) break;
    }
    std::map<int,int> id;
    std::vector<int> out(n,0);
    for(size_t i = 0; i < n; i++)
    {
        int a = find((int)(i));
        auto it = id.find(a);
        if(it == id.end()) it = id.insert({a,(int)(id.size()) + 1}).first;
        out[i] = it->second;
    }
    count = (int)(id.size());
    return out;
}

inline GeoMapf * ToMap(const GeoMapf * like, const Pixels & p, const std::vector<int> & v)
{
    GeoMapf * m = fhgis::NewMV(like);
    for(size_t i = 0; i < p.cell.size(); i++) if(v[i] > 0) m->data[p.cell[i] / like->nrCols()][p.cell[i] % like->nrCols()] = (float)(v[i]);
    return m;
}
inline GeoMapf * ToMapF(const GeoMapf * like, const Pixels & p, const std::vector<float> & v)
{
    GeoMapf * m = fhgis::NewMV(like);
    for(size_t i = 0; i < p.cell.size(); i++) m->data[p.cell[i] / like->nrCols()][p.cell[i] % like->nrCols()] = v[i];
    return m;
}

// principal components: maps of the first n components, and the explained variance in the report
inline std::vector<GeoMapf *> Pca(const std::vector<const GeoMapf *> & bands, int n, bool standardize, std::string & report, std::string & err)
{
    Pixels p;
    if(!PixelsOf(bands,true,p,err)) return {};
    size_t nb = bands.size();
    if(!standardize) for(auto & v : p.x) for(size_t b = 0; b < nb; b++) v[b] = (float)(v[b] * p.sd[b]);
    std::vector<std::vector<double>> cov(nb,std::vector<double>(nb,0.0));
    for(auto & v : p.x) for(size_t a = 0; a < nb; a++) for(size_t b = 0; b < nb; b++) cov[a][b] += (double)(v[a]) * v[b];
    for(auto & r : cov) for(double & x : r) x /= std::max<size_t>(1,p.x.size() - 1);
    std::vector<double> val;
    std::vector<std::vector<double>> vec;
    Eigen(cov,val,vec);
    n = std::max(1,std::min(n,(int)(nb)));
    double tot = 0;
    for(double v : val) tot += std::max(0.0,v);
    std::ostringstream o;
    std::vector<GeoMapf *> out;
    for(int k = 0; k < n; k++)
    {
        std::vector<float> s(p.x.size());
        for(size_t i = 0; i < p.x.size(); i++) { double v = 0; for(size_t b = 0; b < nb; b++) v += p.x[i][b] * vec[b][(size_t)(k)]; s[i] = (float)(v); }
        out.push_back(ToMapF(bands[0],p,s));
        o << "component " << k + 1 << ": " << 100.0 * std::max(0.0,val[(size_t)(k)]) / tot << "% of the variance, loadings";
        for(size_t b = 0; b < nb; b++) o << " " << vec[b][(size_t)(k)];
        o << "\n";
    }
    report = o.str();
    return out;
}

} // namespace fhimg

// (defined in fhimagerytools.cpp: the tools are registered in one file, not compiled in every file that includes
// this one)
void FHRegisterImageryTools();

#endif // FHIMAGERYTOOLS_H
